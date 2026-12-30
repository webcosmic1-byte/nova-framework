#include <nova/Http3/QuicTransport.hpp>

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <nova/Http3/Frame.hpp>
#include <nova/Http3/Message.hpp>
#include <nova/Http3/Qpack.hpp>

#if defined(NOVA_HAS_HTTP3)

// picoquic ke headers Windows par <Windows.h> khud include karte hain — uske
// min/max macro std::min/std::max ko tod dete hain, isliye pehle NOMINMAX.
#if defined(_WINDOWS) || defined(_WIN32)
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#endif

// picoquic + picotls ke headers sirf yahin (private) include hote hain.
// User ke public headers me inka naam bhi nahi aata.
#include <picoquic.h>
#include <picoquic_packet_loop.h>
#include <picoquic_utils.h>
#include <picosocks.h>

#if defined(_WINDOWS)
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif // _WINDOWS

#endif // NOVA_HAS_HTTP3

#if defined(NOVA_HAS_HTTP3) && (defined(_WINDOWS) || defined(_WIN32))
// picotls Windows par wincompat.h ke through gettimeofday ko wintimeofday par
// map karta hai, par wo function kahin define nahi hota (picoquic me sirf
// declaration hai) -> link par "unresolved external symbol wintimeofday" aata
// hai. Isliye yahan uski chhoti si definition de dete hain (Win32
// GetSystemTimeAsFileTime se microseconds).
extern "C" int wintimeofday(struct timeval* tv, struct timezone* tz)
{
    (void)tz;
    if (tv == nullptr) { return -1; }
    FILETIME ft;
    GetSystemTimeAsFileTime(&ft);
    const unsigned long long ticks =
            (static_cast<unsigned long long>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
    // 1601-01-01 se 100-ns ticks -> unix epoch (1970-01-01)
    const unsigned long long unixTicks = ticks - 116444736000000000ULL;
    tv->tv_sec = static_cast<long>(unixTicks / 10000000ULL);
    tv->tv_usec = static_cast<long>((unixTicks % 10000000ULL) / 10ULL);
    return 0;
}
#endif

namespace nova {
namespace Http3 {

namespace {

#if defined(NOVA_HAS_HTTP3)

// ALPN jo HTTP/3 ke liye hota hai (RFC 9114 §3.1).
const char* const kAlpn = "h3";

// Ek request-stream ke andar frame-padhne ka chhota helper — dono taraf
// (server aur client) wahi logic use karte hain.
struct StreamParse {
    FrameReader reader;
    std::vector<Qpack::Field> fields;
    std::string body;
    bool headersDone = false;
};

// Stream par aaye bytes se frames nikalo: HEADERS -> QPACK decode,
// DATA -> body me jodo.
void feedStream(StreamParse& parse, const std::string& data, Qpack::Decoder& decoder)
{
    parse.reader.feed(data);
    Frame frame;
    while (parse.reader.next(frame)) {
        if (frame.is(FrameType::Headers)) {
            std::vector<Qpack::Field> fields;
            if (!decoder.decode(frame.payload, fields)) {
                continue;
            }
            parse.fields = fields;
            parse.headersDone = true;
        } else if (frame.is(FrameType::Data)) {
            parse.body += frame.payload;
        }
    }
}

#endif // NOVA_HAS_HTTP3

} // namespace

#if defined(NOVA_HAS_HTTP3)

// Ephemeral UDP port maango (port=0 dene par server ko batana padta hai ki
// sunna kahan hai). Ek UDP socket bind karke uska port padh lete hain, phir
// band kar dete hain — picoquic apna socket usi port par kholta hai.
namespace {

#if defined(_WINDOWS)
class WinsockRuntime {
public:
    WinsockRuntime() : initialized_(WSAStartup(MAKEWORD(2, 2), &data_) == 0) {}
    ~WinsockRuntime()
    {
        if (initialized_) { WSACleanup(); }
    }

    bool initialized() const { return initialized_; }

private:
    WSADATA data_{};
    bool initialized_ = false;
};

WinsockRuntime& winsockRuntime()
{
    static WinsockRuntime runtime;
    return runtime;
}
#endif

bool pickEphemeralPort(std::uint16_t& outPort)
{
#if defined(_WINDOWS)
    const SOCKET fd = ::socket(AF_INET, SOCK_DGRAM, 0);
    if (fd == INVALID_SOCKET) {
        return false;
    }
#else
    const int fd = static_cast<int>(::socket(AF_INET, SOCK_DGRAM, 0));
    if (fd < 0) {
        return false;
    }
#endif
    struct sockaddr_in addr;
    std::memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = 0;

    bool ok = false;
    if (::bind(fd, reinterpret_cast<struct sockaddr*>(&addr), sizeof(addr)) == 0) {
        struct sockaddr_in bound;
        std::memset(&bound, 0, sizeof(bound));
        socklen_t len = sizeof(bound);
        if (::getsockname(fd, reinterpret_cast<struct sockaddr*>(&bound), &len) == 0) {
            outPort = ntohs(bound.sin_port);
            ok = outPort != 0;
        }
    }
#if defined(_WINDOWS)
    ::closesocket(fd);
#else
    ::close(fd);
#endif
    return ok;
}

} // namespace

// ============================================================
//  QuicServer::Impl — picoquic server + uski per-stream state
// ============================================================

struct QuicServer::Impl {
    picoquic_quic_t* quic = nullptr;
    QuicServer::Handler handler;
    std::string address = "127.0.0.1";
    std::uint16_t port = 0;
    std::atomic<bool> stopFlag { false };
    std::atomic<bool> isRunning { false };
    std::atomic<std::size_t> handled { 0 };
    std::string error;
    std::thread worker;

    // (connection, stream) -> ab tak ke bytes
    std::map<std::pair<const void*, std::uint64_t>, StreamParse> streams;
    std::mutex lock;

    ~Impl() { shutdown(); }

    void shutdown()
    {
        stopFlag.store(true);
        if (worker.joinable()) {
            worker.join();
        }
        if (quic != nullptr) {
            picoquic_free(quic);
            quic = nullptr;
        }
        isRunning.store(false);
    }

    // Ek request poora aa gaya — handler chalao aur response wapas bhejo.
    void dispatch(picoquic_cnx_t* cnx, std::uint64_t streamId, StreamParse& parse)
    {
        nova::Http::Request request;
        if (!Message::fieldsToRequest(parse.fields, request)) {
            request = nova::Http::Request::create("GET", "/");
        }
        request.setProtocol("HTTP/3");
        if (!parse.body.empty()) {
            request.setBody(parse.body);
        }

        nova::Http::Response response;
        if (handler) {
            response = handler(request);
        }

        // Response ke HEADERS (+ DATA) ek hi buffer me, ek hi fin ke saath.
        Qpack::Encoder encoder;
        const std::string block = encoder.encode(Message::responseToFields(response));
        std::string out = encodeHeadersFrame(block);
        if (!response.body().empty()) {
            out += encodeDataFrame(response.body());
        }

        picoquic_add_to_stream(cnx, streamId,
                               reinterpret_cast<const std::uint8_t*>(out.data()),
                               out.size(), 1);
        handled.fetch_add(1);
    }

    // picoquic ka application callback (server side).
    static int callback(picoquic_cnx_t* cnx, std::uint64_t streamId, std::uint8_t* bytes,
                        std::size_t length, picoquic_call_back_event_t event,
                        void* callbackCtx, void* streamCtx)
    {
        (void)streamCtx;
        Impl* impl = static_cast<Impl*>(callbackCtx);
        if (impl == nullptr || cnx == nullptr) {
            return 0;
        }

        switch (event) {
        case picoquic_callback_stream_data:
        case picoquic_callback_stream_fin: {
            // Sirf client-initiated bidirectional streams = request.
            // 0, 4, 8 ... (baaki control / qpack streams ignore).
            if ((streamId % 4) != 0) {
                break;
            }
            std::lock_guard<std::mutex> guard(impl->lock);
            StreamParse& parse = impl->streams[std::make_pair(static_cast<const void*>(cnx), streamId)];
            if (length > 0 && bytes != nullptr) {
                feedStream(parse, std::string(reinterpret_cast<const char*>(bytes), length),
                           impl->decoder);
            }
            if (event == picoquic_callback_stream_fin && parse.headersDone) {
                impl->dispatch(cnx, streamId, parse);
                impl->streams.erase(std::make_pair(static_cast<const void*>(cnx), streamId));
            }
            break;
        }
        case picoquic_callback_stream_reset:
        case picoquic_callback_stop_sending:
        case picoquic_callback_close:
        case picoquic_callback_application_close: {
            std::lock_guard<std::mutex> guard(impl->lock);
            impl->streams.erase(std::make_pair(static_cast<const void*>(cnx), streamId));
            break;
        }
        default:
            break;
        }
        return 0;
    }

    // packet loop ka callback — loop band karne ke liye time check use karte hain.
    static int loopCallback(picoquic_quic_t* /*quic*/, picoquic_packet_loop_cb_enum cbMode,
                            void* callbackCtx, void* callbackArg)
    {
        Impl* impl = static_cast<Impl*>(callbackCtx);
        if (impl == nullptr) {
            return PICOQUIC_ERROR_UNEXPECTED_ERROR;
        }
        if (cbMode == picoquic_packet_loop_ready) {
            // Har iteration me time check chahiye taaki stop() turant asar kare.
            if (callbackArg != nullptr) {
                picoquic_packet_loop_options_t* options =
                    static_cast<picoquic_packet_loop_options_t*>(callbackArg);
                options->do_time_check = 1;
            }
            return 0;
        }
        if (cbMode == picoquic_packet_loop_time_check) {
            if (impl->stopFlag.load()) {
                return PICOQUIC_NO_ERROR_TERMINATE_PACKET_LOOP;
            }
            return 0;
        }
        return 0;
    }

    void runLoop()
    {
        picoquic_packet_loop_param_t param;
        std::memset(&param, 0, sizeof(param));
        param.local_port = port;
        param.local_af = AF_INET;

        // 127.0.0.1 par hi bind karo (test loopback par hi rahe).
        struct sockaddr_storage bindAddr;
        std::memset(&bindAddr, 0, sizeof(bindAddr));
        int isName = 0;
        if (picoquic_get_server_address(address.c_str(), static_cast<int>(port), &bindAddr, &isName) == 0) {
            std::memcpy(&param.local_addr[0], &bindAddr, sizeof(bindAddr));
            param.local_af = static_cast<int>(bindAddr.ss_family);
        }

        (void)picoquic_packet_loop_v2(quic, &param, &Impl::loopCallback, this);
        isRunning.store(false);
    }

    // Qpack decoder sab connections ke liye ek (static-table only, state nahi).
    Qpack::Decoder decoder;
};

// ============================================================
//  QuicClient::Impl — ek connection, ek request/response
// ============================================================

struct QuicClient::Impl {
    bool verify = false;
    bool didConnect = false;
    bool done = false;
    std::string error;
    std::uint64_t deadline = 0;

    std::string requestBytes;
    StreamParse parse;
    Qpack::Decoder decoder;

    static int callback(picoquic_cnx_t* cnx, std::uint64_t streamId, std::uint8_t* bytes,
                        std::size_t length, picoquic_call_back_event_t event,
                        void* callbackCtx, void* streamCtx)
    {
        (void)streamCtx;
        Impl* impl = static_cast<Impl*>(callbackCtx);
        if (impl == nullptr || cnx == nullptr) {
            return 0;
        }
        switch (event) {
        case picoquic_callback_ready:
        case picoquic_callback_almost_ready: {
            if (!impl->didConnect) {
                impl->didConnect = true;
                // Pehla request stream 0 par, fin ke saath.
                picoquic_add_to_stream(
                    cnx, 0,
                    reinterpret_cast<const std::uint8_t*>(impl->requestBytes.data()),
                    impl->requestBytes.size(), 1);
            }
            break;
        }
        case picoquic_callback_stream_data:
        case picoquic_callback_stream_fin: {
            if (streamId != 0) {
                break;
            }
            if (length > 0 && bytes != nullptr) {
                feedStream(impl->parse, std::string(reinterpret_cast<const char*>(bytes), length),
                           impl->decoder);
            }
            if (event == picoquic_callback_stream_fin) {
                impl->done = true;
            }
            break;
        }
        case picoquic_callback_stream_reset:
        case picoquic_callback_stop_sending:
        case picoquic_callback_close:
        case picoquic_callback_application_close: {
            if (!impl->done) {
                impl->error = "connection band ho gaya (response aane se pehle)";
            }
            impl->done = true;
            break;
        }
        default:
            break;
        }
        return 0;
    }

    static int loopCallback(picoquic_quic_t* /*quic*/, picoquic_packet_loop_cb_enum cbMode,
                            void* callbackCtx, void* callbackArg)
    {
        Impl* impl = static_cast<Impl*>(callbackCtx);
        if (impl == nullptr) {
            return PICOQUIC_ERROR_UNEXPECTED_ERROR;
        }
        if (cbMode == picoquic_packet_loop_ready) {
            if (callbackArg != nullptr) {
                picoquic_packet_loop_options_t* options =
                    static_cast<picoquic_packet_loop_options_t*>(callbackArg);
                options->do_time_check = 1;
            }
            return 0;
        }
        if (cbMode == picoquic_packet_loop_time_check) {
            if (impl->done) {
                return PICOQUIC_NO_ERROR_TERMINATE_PACKET_LOOP;
            }
            packet_loop_time_check_arg_t* arg =
                static_cast<packet_loop_time_check_arg_t*>(callbackArg);
            if (arg != nullptr && arg->current_time > impl->deadline) {
                impl->error = "timeout: response time par nahi aaya";
                return PICOQUIC_NO_ERROR_TERMINATE_PACKET_LOOP;
            }
            return 0;
        }
        return 0;
    }
};

#else // !NOVA_HAS_HTTP3

// ---- stubs: picoquic ke bina build hua to yahi chalta hai ----
struct QuicServer::Impl {
    std::uint16_t port = 0;
    std::size_t handled = 0;
    std::string error;
};

struct QuicClient::Impl {
    bool verify = false;
    std::string error;
};

#endif // NOVA_HAS_HTTP3

// ============================================================
//  QuicServer
// ============================================================

QuicServer::QuicServer() : impl_(new Impl()) {}

QuicServer::~QuicServer() = default;

bool QuicServer::listen(const std::string& address, std::uint16_t port,
                        const std::string& certFile, const std::string& keyFile,
                        Handler handler)
{
#if defined(NOVA_HAS_HTTP3)
#if defined(_WINDOWS)
    if (!winsockRuntime().initialized()) {
        impl_->error = "Winsock initialize nahi hua";
        return false;
    }
#endif
    impl_->shutdown();
    impl_->handler = std::move(handler);
    impl_->address = address;
    impl_->error.clear();
    impl_->stopFlag.store(false);

    // port = 0 ho to OS se ek ephemeral port maang lo (UDP socket probe),
    // taaki caller ko pata chale ki sunna kahan hai.
    std::uint16_t usePort = port;
    if (usePort == 0 && !pickEphemeralPort(usePort)) {
        impl_->error = "ephemeral port nahi mila";
        return false;
    }

    const std::uint64_t now = picoquic_current_time();
    impl_->quic = picoquic_create(8, certFile.c_str(), keyFile.c_str(), nullptr, kAlpn,
                                  &Impl::callback, impl_.get(), nullptr, nullptr, nullptr,
                                  now, nullptr, nullptr, nullptr, 0);
    if (impl_->quic == nullptr) {
        impl_->error = "picoquic context nahi bana (cert/key padho: " + certFile + ", " + keyFile + ")";
        return false;
    }
    picoquic_set_default_idle_timeout(impl_->quic, 10000);
    impl_->port = usePort;
    return true;
#else
    (void)address;
    (void)port;
    (void)certFile;
    (void)keyFile;
    (void)handler;
    impl_->error = "is build me QUIC transport nahi hai (NOVA_ENABLE_HTTP3=OFF)";
    return false;
#endif
}

std::uint16_t QuicServer::port() const
{
    return impl_->port;
}

bool QuicServer::start()
{
#if defined(NOVA_HAS_HTTP3)
    if (impl_->quic == nullptr) {
        if (impl_->error.empty()) {
            impl_->error = "pehle listen() karo";
        }
        return false;
    }
    if (impl_->isRunning.load()) {
        return true;
    }
    impl_->stopFlag.store(false);
    impl_->isRunning.store(true);
    impl_->worker = std::thread([this]() { impl_->runLoop(); });
    return true;
#else
    return false;
#endif
}

void QuicServer::stop()
{
#if defined(NOVA_HAS_HTTP3)
    impl_->stopFlag.store(true);
    if (impl_->worker.joinable()) {
        impl_->worker.join();
    }
    impl_->isRunning.store(false);
#endif
}

bool QuicServer::running() const
{
#if defined(NOVA_HAS_HTTP3)
    return impl_->isRunning.load();
#else
    return false;
#endif
}

std::size_t QuicServer::requestsHandled() const
{
#if defined(NOVA_HAS_HTTP3)
    return impl_->handled.load();
#else
    return 0;
#endif
}

const std::string& QuicServer::lastError() const
{
    return impl_->error;
}

// ============================================================
//  QuicClient
// ============================================================

QuicClient::QuicClient() : impl_(new Impl()) {}

QuicClient::~QuicClient() = default;

void QuicClient::setVerify(bool verify)
{
    impl_->verify = verify;
}

bool QuicClient::connected() const
{
#if defined(NOVA_HAS_HTTP3)
    return impl_->didConnect;
#else
    return false;
#endif
}

const std::string& QuicClient::lastError() const
{
    return impl_->error;
}

bool QuicClient::request(const std::string& host, std::uint16_t port,
                         const nova::Http::Request& req, nova::Http::Response& out,
                         int timeoutMs)
{
#if defined(NOVA_HAS_HTTP3)
#if defined(_WINDOWS)
    if (!winsockRuntime().initialized()) {
        impl_->error = "Winsock initialize nahi hua";
        return false;
    }
#endif
    impl_->didConnect = false;
    impl_->done = false;
    impl_->error.clear();
    impl_->parse = StreamParse();
    impl_->decoder = Qpack::Decoder();

    // Request ko HEADERS (+ DATA) frames me badlo — wahi QPACK encoder jo
    // in-memory loopback me hota hai.
    {
        Qpack::Encoder encoder;
        const std::string block = encoder.encode(Message::requestToFields(req));
        impl_->requestBytes = encodeHeadersFrame(block);
        if (!req.body().empty()) {
            impl_->requestBytes += encodeDataFrame(req.body());
        }
    }

    struct sockaddr_storage serverAddr;
    std::memset(&serverAddr, 0, sizeof(serverAddr));
    int isName = 0;
    if (picoquic_get_server_address(host.c_str(), static_cast<int>(port), &serverAddr, &isName) != 0) {
        impl_->error = "host resolve nahi hua: " + host;
        return false;
    }

    const std::uint64_t now = picoquic_current_time();
    picoquic_quic_t* quic = picoquic_create(1, nullptr, nullptr, nullptr, kAlpn,
                                            &Impl::callback, impl_.get(), nullptr, nullptr,
                                            nullptr, now, nullptr, nullptr, nullptr, 0);
    if (quic == nullptr) {
        impl_->error = "picoquic context nahi bana";
        return false;
    }
    if (!impl_->verify) {
        // Loopback / self-signed ke liye: certificate verify mat karo.
        picoquic_set_null_verifier(quic);
    }
    picoquic_set_default_idle_timeout(quic, 10000);

    picoquic_cnx_t* cnx = picoquic_create_cnx(quic, picoquic_null_connection_id,
                                              picoquic_null_connection_id,
                                              reinterpret_cast<struct sockaddr*>(&serverAddr),
                                              now, 0, isName ? host.c_str() : nullptr,
                                              kAlpn, 1);
    if (cnx == nullptr) {
        impl_->error = "connection context nahi bana";
        picoquic_free(quic);
        return false;
    }
    picoquic_set_callback(cnx, &Impl::callback, impl_.get());

    impl_->deadline = now + static_cast<std::uint64_t>(timeoutMs > 0 ? timeoutMs : 5000) * 1000u;

    if (picoquic_start_client_cnx(cnx) != 0) {
        impl_->error = "client connection start nahi hua";
        picoquic_free(quic);
        return false;
    }

    picoquic_packet_loop_param_t param;
    std::memset(&param, 0, sizeof(param));
    param.local_port = 0;
    param.local_af = static_cast<int>(serverAddr.ss_family);
    (void)picoquic_packet_loop_v2(quic, &param, &Impl::loopCallback, impl_.get());

    picoquic_free(quic);

    if (!impl_->done || !impl_->parse.headersDone) {
        if (impl_->error.empty()) {
            impl_->error = "response nahi mila";
        }
        return false;
    }

    out = nova::Http::Response();
    if (!Message::fieldsToResponse(impl_->parse.fields, out)) {
        impl_->error = "response me :status nahi tha";
        return false;
    }
    if (!impl_->parse.body.empty()) {
        out.appendBody(impl_->parse.body);
    }
    return true;
#else
    (void)host;
    (void)port;
    (void)req;
    (void)out;
    (void)timeoutMs;
    impl_->error = "is build me QUIC transport nahi hai (NOVA_ENABLE_HTTP3=OFF)";
    return false;
#endif
}

bool quicAvailable()
{
#if defined(NOVA_HAS_HTTP3)
    return true;
#else
    return false;
#endif
}

} // namespace Http3
} // namespace nova

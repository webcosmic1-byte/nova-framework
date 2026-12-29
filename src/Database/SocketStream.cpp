// ============================================================
//  nova::SocketStream — blocking TCP socket (POSIX + Winsock)
// ============================================================

#include <nova/Database/SocketStream.hpp>

#include <nova/Database/DbError.hpp>

#include <cstring>

#ifdef _WIN32
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <winsock2.h>
#  include <ws2tcpip.h>
#else
#  include <cerrno>
#  include <fcntl.h>
#  include <netdb.h>
#  include <sys/select.h>
#  include <sys/socket.h>
#  include <sys/types.h>
#  include <unistd.h>
#endif

namespace nova {

#ifdef _WIN32
using NativeSocket = SOCKET;
static constexpr NativeSocket kInvalidSocket = INVALID_SOCKET;
#else
using NativeSocket = int;
static constexpr NativeSocket kInvalidSocket = -1;
#endif

namespace {

void closeNative(NativeSocket s)
{
#ifdef _WIN32
    closesocket(s);
#else
    ::close(s);
#endif
}

void setNonBlocking(NativeSocket s, bool on)
{
#ifdef _WIN32
    u_long mode = on ? 1 : 0;
    ioctlsocket(s, FIONBIO, &mode);
#else
    int flags = fcntl(s, F_GETFL, 0);
    if (flags < 0) return;
    if (on) flags |= O_NONBLOCK;
    else flags &= ~O_NONBLOCK;
    fcntl(s, F_SETFL, flags);
#endif
}

} // namespace

SocketStream::~SocketStream() { close(); }

bool SocketStream::isOpen() const
{
#ifdef _WIN32
    return handle_ != ~0ull;
#else
    return fd_ >= 0;
#endif
}

void SocketStream::close()
{
#ifdef _WIN32
    if (handle_ != ~0ull) {
        closeNative(static_cast<NativeSocket>(handle_));
        handle_ = ~0ull;
    }
#else
    if (fd_ >= 0) {
        closeNative(fd_);
        fd_ = -1;
    }
#endif
}

void SocketStream::connect(const std::string& host, int port, int timeoutMs)
{
    close();

    const std::string where = host + ":" + std::to_string(port);

#ifdef _WIN32
    static bool wsaReady = false;
    if (!wsaReady) {
        WSADATA data;
        if (WSAStartup(MAKEWORD(2, 2), &data) != 0)
            throw DbError("socket: WSAStartup failed");
        wsaReady = true;
    }
#endif

    struct addrinfo hints;
    std::memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;

    struct addrinfo* result = nullptr;
    const std::string portText = std::to_string(port);
    if (getaddrinfo(host.c_str(), portText.c_str(), &hints, &result) != 0 || result == nullptr)
        throw DbError("connect failed: cannot resolve host '" + where + "'");

    std::string lastError = "unknown error";
    NativeSocket connected = kInvalidSocket;

    for (struct addrinfo* entry = result; entry != nullptr; entry = entry->ai_next) {
        NativeSocket s = ::socket(entry->ai_family, entry->ai_socktype, entry->ai_protocol);
        if (s == kInvalidSocket) continue;

        setNonBlocking(s, true);
        int rc = ::connect(s, entry->ai_addr, static_cast<int>(entry->ai_addrlen));
        bool ok = (rc == 0);
        if (!ok) {
#ifdef _WIN32
            int err = WSAGetLastError();
            bool inProgress = (err == WSAEWOULDBLOCK || err == WSAEINPROGRESS || err == WSAEINVAL);
#else
            bool inProgress = (errno == EINPROGRESS);
#endif
            if (inProgress) {
                fd_set writable;
                FD_ZERO(&writable);
                FD_SET(s, &writable);
                struct timeval tv;
                tv.tv_sec = timeoutMs / 1000;
                tv.tv_usec = (timeoutMs % 1000) * 1000;
                int ready = ::select(static_cast<int>(s) + 1, nullptr, &writable, nullptr, &tv);
                if (ready > 0) {
                    int soError = 0;
                    socklen_t len = sizeof(soError);
                    if (getsockopt(s, SOL_SOCKET, SO_ERROR,
                                   reinterpret_cast<char*>(&soError), &len) == 0 && soError == 0) {
                        ok = true;
                    } else {
                        lastError = "connection refused";
                    }
                } else if (ready == 0) {
                    lastError = "timed out after " + std::to_string(timeoutMs) + " ms";
                } else {
                    lastError = "select failed";
                }
            } else {
                lastError = "connection refused";
            }
        }
        if (!ok) {
            closeNative(s);
            continue;
        }
        setNonBlocking(s, false);
        connected = s;
        break;
    }

    freeaddrinfo(result);

    if (connected == kInvalidSocket)
        throw DbError("connect failed: cannot connect to " + where + " (" + lastError + ")");

#ifdef _WIN32
    handle_ = static_cast<unsigned long long>(connected);
#else
    fd_ = connected;
#endif
}

void SocketStream::write(const void* data, std::size_t size)
{
    if (!isOpen()) throw DbError("socket: write on a closed connection");
    const char* bytes = static_cast<const char*>(data);
    std::size_t sent = 0;
    while (sent < size) {
#ifdef _WIN32
        int n = ::send(static_cast<NativeSocket>(handle_), bytes + sent,
                       static_cast<int>(size - sent), 0);
        if (n <= 0) throw DbError("socket: send failed (connection lost)");
#else
        ssize_t n = ::send(fd_, bytes + sent, size - sent, 0);
        if (n <= 0) {
            if (n < 0 && errno == EINTR) continue;
            throw DbError("socket: send failed (connection lost)");
        }
#endif
        sent += static_cast<std::size_t>(n);
    }
}

void SocketStream::readExact(void* data, std::size_t size)
{
    if (!isOpen()) throw DbError("socket: read on a closed connection");
    char* bytes = static_cast<char*>(data);
    std::size_t got = 0;
    while (got < size) {
#ifdef _WIN32
        int n = ::recv(static_cast<NativeSocket>(handle_), bytes + got,
                       static_cast<int>(size - got), 0);
        if (n <= 0) throw DbError("socket: connection closed by the server");
#else
        ssize_t n = ::recv(fd_, bytes + got, size - got, 0);
        if (n <= 0) {
            if (n < 0 && errno == EINTR) continue;
            throw DbError("socket: connection closed by the server");
        }
#endif
        got += static_cast<std::size_t>(n);
    }
}

std::string SocketStream::readExact(std::size_t size)
{
    std::string out(size, '\0');
    if (size > 0) readExact(&out[0], size);
    return out;
}

} // namespace nova

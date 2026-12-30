#include <nova/Http3/Transport.hpp>

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace nova {
namespace Http3 {

// ============================================================
//  InMemoryTransport — loopback (do sire ek queue se jude)
// ============================================================

void InMemoryTransport::send(std::uint64_t streamId, const std::string& data, bool fin)
{
    ++sentCount_;
    if (peer_ == nullptr) {
        return;
    }
    Packet packet;
    packet.streamId = streamId;
    packet.data = data;
    packet.fin = fin;
    peer_->inbox_.push_back(std::move(packet));
}

bool InMemoryTransport::receive(std::uint64_t& streamId, std::string& data, bool& fin)
{
    if (inbox_.empty()) {
        return false;
    }
    Packet packet = std::move(inbox_.front());
    inbox_.pop_front();
    streamId = packet.streamId;
    data = std::move(packet.data);
    fin = packet.fin;
    return true;
}

Loopback::Loopback()
{
    a_.setPeer(&b_);
    b_.setPeer(&a_);
}

// ============================================================
//  Client
// ============================================================

Client::Client(Transport& transport) : transport_(transport) {}

void Client::sendSettings(const Settings& settings)
{
    std::string payload;
    encodeVarint(static_cast<std::uint64_t>(StreamType::Control), payload);
    payload += encodeSettingsFrame(settings);
    transport_.send(kClientControlStream, payload, false);
}

std::uint64_t Client::send(const nova::Http::Request& request)
{
    const std::uint64_t streamId = nextStreamId_;
    nextStreamId_ += 4;      // client-initiated bidirectional: 0, 4, 8 ...
    return send(request, streamId);
}

std::uint64_t Client::send(const nova::Http::Request& request, std::uint64_t streamId)
{
    const std::vector<Qpack::Field> fields = Message::requestToFields(request);
    const std::string block = encoder_.encode(fields);

    const std::string& body = request.body();
    const bool hasBody = !body.empty();

    transport_.send(streamId, encodeHeadersFrame(block), !hasBody);
    if (hasBody) {
        transport_.send(streamId, encodeDataFrame(body), true);
    }

    streams_[streamId];      // stream ka state bana do (response yahin aayega)
    return streamId;
}

void Client::processControl(const std::string& data, bool /*fin*/)
{
    controlBuffer_ += data;
    if (!controlTypeRead_) {
        std::size_t pos = 0;
        std::uint64_t type = 0;
        if (!tryDecodeVarint(controlBuffer_, pos, type)) {
            return;      // stream type ka varint abhi adhura hai
        }
        controlTypeRead_ = true;
        controlReader_.feed(controlBuffer_.substr(pos));
        controlBuffer_.clear();
    } else {
        controlReader_.feed(controlBuffer_);
        controlBuffer_.clear();
    }

    Frame frame;
    while (controlReader_.next(frame)) {
        if (frame.is(FrameType::Settings)) {
            Settings parsed;
            if (decodeSettings(frame.payload, parsed)) {
                serverSettings_ = parsed;
                gotServerSettings_ = true;
            }
        }
    }
}

void Client::pump()
{
    std::uint64_t streamId = 0;
    std::string data;
    bool fin = false;

    while (transport_.receive(streamId, data, fin)) {
        if (streamId == kServerControlStream) {
            processControl(data, fin);
            continue;
        }
        if (streamId % 4 != 0) {
            continue;      // server push / qpack streams — is layer me ignore
        }

        StreamState& state = streams_[streamId];
        state.reader.feed(data);

        Frame frame;
        while (state.reader.next(frame)) {
            if (frame.is(FrameType::Headers)) {
                std::vector<Qpack::Field> fields;
                if (!decoder_.decode(frame.payload, fields)) {
                    continue;
                }
                Message::fieldsToResponse(fields, state.response);
                state.headersDone = true;
            } else if (frame.is(FrameType::Data)) {
                state.response.appendBody(frame.payload);
            }
        }

        if (fin && state.headersDone && !state.complete) {
            state.complete = true;
            completed_.emplace_back(streamId, state.response);
        }
    }
}

bool Client::receive(nova::Http::Response& out)
{
    pump();
    if (completed_.empty()) {
        return false;
    }
    out = completed_.front().second;
    completed_.pop_front();
    return true;
}

bool Client::receive(std::uint64_t streamId, nova::Http::Response& out)
{
    pump();
    for (auto it = completed_.begin(); it != completed_.end(); ++it) {
        if (it->first == streamId) {
            out = it->second;
            completed_.erase(it);
            return true;
        }
    }
    return false;
}

// ============================================================
//  Server
// ============================================================

Server::Server(Transport& transport, Handler handler)
    : transport_(transport), handler_(std::move(handler))
{
}

void Server::sendSettings(const Settings& settings)
{
    std::string payload;
    encodeVarint(static_cast<std::uint64_t>(StreamType::Control), payload);
    payload += encodeSettingsFrame(settings);
    transport_.send(kServerControlStream, payload, false);
    settingsSent_ = true;
}

void Server::processControl(const std::string& data)
{
    controlBuffer_ += data;
    if (!controlTypeRead_) {
        std::size_t pos = 0;
        std::uint64_t type = 0;
        if (!tryDecodeVarint(controlBuffer_, pos, type)) {
            return;
        }
        controlTypeRead_ = true;
        controlReader_.feed(controlBuffer_.substr(pos));
        controlBuffer_.clear();
    } else {
        controlReader_.feed(controlBuffer_);
        controlBuffer_.clear();
    }

    Frame frame;
    while (controlReader_.next(frame)) {
        if (frame.is(FrameType::Settings)) {
            Settings parsed;
            if (decodeSettings(frame.payload, parsed)) {
                clientSettings_ = parsed;
                gotClientSettings_ = true;
                // Client ne jo table capacity batayi, utni hi apne decoder ko do.
                decoder_.setMaxTableCapacity(
                    static_cast<std::size_t>(parsed.qpackMaxTableCapacity));
            }
        }
    }
}

void Server::dispatch(std::uint64_t streamId, StreamState& state)
{
    state.dispatched = true;

    nova::Http::Request request;
    if (!Message::fieldsToRequest(state.fields, request)) {
        request = nova::Http::Request::create("GET", "/");
        request.setProtocol("HTTP/3");
    }
    if (!state.body.empty()) {
        request.setBody(state.body);
    }

    nova::Http::Response response;
    if (handler_) {
        handler_(request, response);
    }

    const std::vector<Qpack::Field> fields = Message::responseToFields(response);
    const std::string block = encoder_.encode(fields);
    const std::string& body = response.body();
    const bool hasBody = !body.empty();

    transport_.send(streamId, encodeHeadersFrame(block), !hasBody);
    if (hasBody) {
        transport_.send(streamId, encodeDataFrame(body), true);
    }
    ++requestsHandled_;
}

std::size_t Server::poll()
{
    if (!settingsSent_) {
        sendSettings();
    }

    const std::size_t before = requestsHandled_;
    std::uint64_t streamId = 0;
    std::string data;
    bool fin = false;

    while (transport_.receive(streamId, data, fin)) {
        if (streamId == kClientControlStream) {
            processControl(data);
            continue;
        }
        if (streamId == kClientQpackEncoderStream) {
            decoder_.feedEncoderStream(data);
            continue;
        }
        if (streamId % 4 != 0) {
            continue;      // client push / qpack decoder stream — ignore
        }

        StreamState& state = streams_[streamId];
        state.reader.feed(data);

        Frame frame;
        while (state.reader.next(frame)) {
            if (frame.is(FrameType::Headers)) {
                std::vector<Qpack::Field> fields;
                if (!decoder_.decode(frame.payload, fields)) {
                    continue;
                }
                state.fields = fields;
                state.headersDone = true;
            } else if (frame.is(FrameType::Data)) {
                state.body += frame.payload;
            }
        }

        if (fin && state.headersDone && !state.dispatched) {
            dispatch(streamId, state);
        }
    }

    return requestsHandled_ - before;
}

} // namespace Http3
} // namespace nova

// ============================================================
//  src/Ai/Speech.cpp — /audio/transcriptions (STT) aur /audio/speech (TTS)
//
//  STT me audio multipart/form-data se jaata hai (body hum khud banate
//  hain, MultipartForm dekho). TTS me JSON body jaata hai aur jawab me
//  seedha audio bytes aate hain.
// ============================================================

#include <nova/Ai/Speech.hpp>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <random>
#include <string>

#include "MediaCommon.hpp"

namespace nova {
namespace Ai {

namespace {

const char* const kTranscriptionsPath = "/audio/transcriptions";
const char* const kSpeechPath = "/audio/speech";

const char* const kCrLf = "\r\n";

std::string lowerExtension(const std::string& filename)
{
    const std::size_t dot = filename.find_last_of('.');
    if (dot == std::string::npos) return "";
    std::string ext = filename.substr(dot);
    for (char& ch : ext) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return ext;
}

} // namespace

// ============================================================
//  MultipartForm
// ============================================================

MultipartForm::MultipartForm(std::string boundary)
    : boundary_(boundary.empty() ? makeBoundary() : std::move(boundary))
{
}

std::string MultipartForm::makeBoundary()
{
    // "----nova" + 16 hex — koi collision ka darr nahi
    std::uint64_t value = 0;
    try {
        std::random_device device;
        value = (static_cast<std::uint64_t>(device()) << 32) ^ static_cast<std::uint64_t>(device());
    } catch (...) {
        value = 0;
    }
    // random_device fail ho jaye to bhi boundary unique rahe
    value ^= static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count());

    static const char* hex = "0123456789abcdef";
    std::string out = "----nova";
    for (int i = 15; i >= 0; --i) out.push_back(hex[(value >> (i * 4)) & 0xF]);
    return out;
}

MultipartForm& MultipartForm::add(const std::string& name, const std::string& value)
{
    MultipartField field;
    field.name = name;
    field.value = value;
    fields_.push_back(std::move(field));
    return *this;
}

MultipartForm& MultipartForm::addFile(const std::string& name, const std::string& filename,
                                      const std::string& data, const std::string& contentType)
{
    MultipartField field;
    field.name = name;
    field.value = data;
    field.filename = filename;
    field.contentType = contentType.empty() ? "application/octet-stream" : contentType;
    fields_.push_back(std::move(field));
    return *this;
}

std::string MultipartForm::body() const
{
    std::string out;
    for (const MultipartField& field : fields_) {
        out += "--";
        out += boundary_;
        out += kCrLf;
        out += "Content-Disposition: form-data; name=\"" + field.name + "\"";
        if (!field.filename.empty()) {
            out += "; filename=\"" + field.filename + "\"";
            out += kCrLf;
            out += "Content-Type: " + field.contentType;
        }
        out += kCrLf;
        out += kCrLf;
        out += field.value;
        out += kCrLf;
    }
    out += "--";
    out += boundary_;
    out += "--";
    out += kCrLf;
    return out;
}

// ============================================================
//  construction / config
// ============================================================

SpeechClient::SpeechClient(AiConfig config) : config_(std::move(config))
{
    transport_ = std::make_shared<HttpTransport>();
}

SpeechClient& SpeechClient::setBaseUrl(const std::string& url)
{
    config_.baseUrl = url;
    return *this;
}

SpeechClient& SpeechClient::setApiKey(const std::string& key)
{
    config_.apiKey = key;
    return *this;
}

SpeechClient& SpeechClient::setTimeoutSeconds(int seconds)
{
    config_.timeoutSeconds = seconds;
    return *this;
}

SpeechClient& SpeechClient::setRetries(int count, int baseDelayMs)
{
    config_.maxRetries = count < 0 ? 0 : count;
    if (baseDelayMs >= 0) config_.retryBaseDelayMs = baseDelayMs;
    return *this;
}

SpeechClient& SpeechClient::setSttModel(const std::string& model)
{
    if (!model.empty()) sttModel_ = model;
    return *this;
}

SpeechClient& SpeechClient::setTtsModel(const std::string& model)
{
    if (!model.empty()) ttsModel_ = model;
    return *this;
}

SpeechClient& SpeechClient::setVoice(const std::string& voice)
{
    if (!voice.empty()) voice_ = voice;
    return *this;
}

SpeechClient& SpeechClient::setSttResponseFormat(const std::string& fmt)
{
    if (!fmt.empty()) sttResponseFormat_ = fmt;
    return *this;
}

SpeechClient& SpeechClient::setTtsFormat(const std::string& format)
{
    if (!format.empty()) ttsFormat_ = format;
    return *this;
}

SpeechClient& SpeechClient::setTransport(std::shared_ptr<Transport> transport)
{
    if (transport) transport_ = std::move(transport);
    return *this;
}

std::string SpeechClient::audioContentType(const std::string& filename)
{
    const std::string ext = lowerExtension(filename);
    if (ext == ".wav") return "audio/wav";
    if (ext == ".mp3") return "audio/mpeg";
    if (ext == ".ogg" || ext == ".oga") return "audio/ogg";
    if (ext == ".m4a") return "audio/mp4";
    if (ext == ".flac") return "audio/flac";
    if (ext == ".webm") return "audio/webm";
    if (ext == ".pcm") return "audio/pcm";
    if (ext == ".mp4") return "video/mp4";
    if (ext == ".mpeg" || ext == ".mpga") return "audio/mpeg";
    return "application/octet-stream";
}

// ============================================================
//  STT — audio bytes -> text
// ============================================================

TranscriptionResult SpeechClient::transcribe(const std::string& audioBytes,
                                             const std::string& filename,
                                             const std::string& language)
{
    if (audioBytes.empty()) throw AiError("transcribe: audio khali hai");

    const std::string name = filename.empty() ? "audio.wav" : filename;

    MultipartForm form;
    form.add("model", sttModel_);
    if (!language.empty()) form.add("language", language);
    if (!sttResponseFormat_.empty()) form.add("response_format", sttResponseFormat_);
    // file part sabse aakhir me — koi provider isse farq nahi karta
    form.addFile("file", name, audioBytes, audioContentType(name));

    const TransportRequest http =
        detail::mediaRequest(config_, kTranscriptionsPath, form.body(), form.contentType());

    const TransportResponse response =
        detail::mediaSend(config_, *transport_, http, &requestCount_, &retryCount_);

    // "text" / "srt" / "vtt" -> jawab plain text hota hai, JSON nahi
    const std::string format = sttResponseFormat_.empty() ? "json" : sttResponseFormat_;
    const bool jsonFormat = format.find("json") != std::string::npos;

    detail::mediaEnsureOk(response, jsonFormat);

    TranscriptionResult out;
    if (!jsonFormat) {
        out.text = response.body;
        return out;
    }

    const Json json = detail::mediaJson(response);
    out.raw = json;
    out.text = detail::mediaStr(json, "text");
    out.language = detail::mediaStr(json, "language");
    out.durationSeconds = detail::mediaNum(json, "duration", 0.0);
    out.model = detail::mediaStr(json, "model");
    return out;
}

std::string SpeechClient::transcribeText(const std::string& audioBytes,
                                         const std::string& filename,
                                         const std::string& language)
{
    return transcribe(audioBytes, filename, language).text;
}

// ============================================================
//  TTS — text -> audio bytes
// ============================================================

std::string SpeechClient::speak(const std::string& text, const std::string& voice,
                                const std::string& format)
{
    if (text.empty()) throw AiError("speak: text khali hai");

    Json body = Json::object();
    body["model"] = ttsModel_;
    body["input"] = text;
    body["voice"] = voice.empty() ? voice_ : voice;
    body["response_format"] = format.empty() ? ttsFormat_ : format;

    const TransportRequest http = detail::mediaJsonRequest(config_, kSpeechPath, body);

    const TransportResponse response =
        detail::mediaSend(config_, *transport_, http, &requestCount_, &retryCount_);

    // jawab binary audio hai — JSON check nahi, par error body JSON ho sakta hai
    detail::mediaEnsureOk(response, false);
    if (response.body.empty()) throw AiError("speak: provider ne khali audio bheja", response.status);
    return response.body;
}

} // namespace Ai
} // namespace nova

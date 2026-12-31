#pragma once

// ============================================================
//  nova::Ai::Speech — OpenAI-compatible audio endpoints
//
//  Do kaam:
//    STT  POST /audio/transcriptions   (multipart/form-data upload)
//    TTS  POST /audio/speech           (JSON body -> raw audio bytes)
//
//  Usage:
//      nova::Ai::AiConfig config;
//      config.apiKey = "sk-...";
//      nova::Ai::SpeechClient speech(config);
//
//      // ---- STT: audio bytes -> text ----
//      std::string wav = nova::File::readAll("sawaal.wav");
//      nova::Ai::TranscriptionResult tr = speech.transcribe(wav, "sawaal.wav", "hi");
//      std::cout << tr.text;                       // "namaste, mausam kaisa hai?"
//
//      // ---- TTS: text -> audio bytes ----
//      std::string mp3 = speech.speak("namaste duniya", "alloy", "mp3");
//      nova::File::writeAll("jawab.mp3", mp3);
//
//  Multipart body hum khud banate hain (MultipartForm) — koi third-party
//  dependency nahi. Boundary Content-Type header me hi jaata hai.
//
//  Default model: STT "whisper-1", TTS "tts-1". setSttModel/setTtsModel se
//  badal sakte hain; base URL / api key / retry / timeout AiConfig se aate
//  hain (AiClient wala hi config).
//
//  Transport pluggable hai (setTransport) -> tests bina internet ke chalte hain.
// ============================================================

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

#include <nova/Ai/Client.hpp>
#include <nova/Ai/Transport.hpp>
#include <nova/Ai/Types.hpp>

namespace nova {
namespace Ai {

// ============================================================
//  MultipartForm — multipart/form-data body ka chhota builder
//
//  add()     -> normal text field
//  addFile() -> file part (filename + Content-Type ke saath)
//
//  body() CRLF (\r\n) use karta hai, jaise HTTP maangta hai.
// ============================================================
struct MultipartField {
    std::string name;
    std::string value;            // file part me file ka data
    std::string filename;         // khali = normal field
    std::string contentType;      // file part ka Content-Type
};

class MultipartForm {
public:
    explicit MultipartForm(std::string boundary = "");

    MultipartForm& add(const std::string& name, const std::string& value);
    MultipartForm& addFile(const std::string& name, const std::string& filename,
                           const std::string& data,
                           const std::string& contentType = "application/octet-stream");

    const std::string& boundary() const { return boundary_; }
    std::string contentType() const { return "multipart/form-data; boundary=" + boundary_; }

    // poora body: --boundary CRLF ... --boundary-- CRLF
    std::string body() const;

    // naya random boundary ("----nova" + 16 hex)
    static std::string makeBoundary();

private:
    std::string boundary_;
    std::vector<MultipartField> fields_;
};

// ============================================================
//  TranscriptionResult — STT ka jawab
// ============================================================
struct TranscriptionResult {
    std::string text;
    std::string language;            // verbose_json me aata hai, warna khali
    double durationSeconds = 0.0;    // verbose_json me aata hai
    std::string model;
    Json raw;                        // provider ka poora JSON (text/srt me khali)
};

// ============================================================
//  SpeechClient
// ============================================================
class SpeechClient {
public:
    explicit SpeechClient(AiConfig config = AiConfig());

    // ---- config (AiClient wala hi AiConfig) ----
    const AiConfig& config() const { return config_; }
    AiConfig& config() { return config_; }

    SpeechClient& setBaseUrl(const std::string& url);
    SpeechClient& setApiKey(const std::string& key);
    SpeechClient& setTimeoutSeconds(int seconds);
    SpeechClient& setRetries(int count, int baseDelayMs = -1);

    // ---- model/voice setting ----
    SpeechClient& setSttModel(const std::string& model);        // default "whisper-1"
    SpeechClient& setTtsModel(const std::string& model);        // default "tts-1"
    SpeechClient& setVoice(const std::string& voice);           // default "alloy"
    SpeechClient& setSttResponseFormat(const std::string& fmt); // "json" (default) / "text" / "srt" / "vtt" / "verbose_json"
    SpeechClient& setTtsFormat(const std::string& format);      // default "mp3"

    const std::string& sttModel() const { return sttModel_; }
    const std::string& ttsModel() const { return ttsModel_; }
    const std::string& voice() const { return voice_; }
    const std::string& sttResponseFormat() const { return sttResponseFormat_; }
    const std::string& ttsFormat() const { return ttsFormat_; }

    // ---- transport (tests/mock ke liye) ----
    SpeechClient& setTransport(std::shared_ptr<Transport> transport);
    std::shared_ptr<Transport> transport() const { return transport_; }

    // ---- STT: audio bytes -> text ----
    // filename se file ka Content-Type guess hota hai (.wav -> audio/wav etc.)
    // language khali -> bhejo hi nahi (provider khud detect karega)
    TranscriptionResult transcribe(const std::string& audioBytes,
                                   const std::string& filename = "audio.wav",
                                   const std::string& language = "");

    // shortcut: sirf text chahiye
    std::string transcribeText(const std::string& audioBytes,
                               const std::string& filename = "audio.wav",
                               const std::string& language = "");

    // ---- TTS: text -> audio bytes ----
    // voice/format khali -> client ki default setting
    std::string speak(const std::string& text, const std::string& voice = "",
                      const std::string& format = "");

    // filename ke extension se audio ka Content-Type
    static std::string audioContentType(const std::string& filename);

    std::size_t requestCount() const { return requestCount_; }
    std::size_t retryCount() const { return retryCount_; }

private:
    AiConfig config_;
    std::shared_ptr<Transport> transport_;

    std::string sttModel_ = "whisper-1";
    std::string ttsModel_ = "tts-1";
    std::string voice_ = "alloy";
    std::string sttResponseFormat_ = "json";
    std::string ttsFormat_ = "mp3";

    std::size_t requestCount_ = 0;
    std::size_t retryCount_ = 0;
};

} // namespace Ai
} // namespace nova

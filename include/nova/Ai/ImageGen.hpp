#pragma once

// ============================================================
//  nova::Ai::ImageGen — OpenAI-compatible /images/generations client
//
//  Usage:
//      nova::Ai::AiConfig config;
//      config.apiKey = "sk-...";
//      nova::Ai::ImageGenClient images(config);
//
//      auto res = images.generate("ek chhota neela haathi, poster style");
//      res.images[0].url;                  // provider ne URL diya to
//      res.images[0].bytes;                // base64 decode karke asli image bytes
//      res.images[0].revisedPrompt;        // model ne prompt badla ho to
//
//      // size / count / model per call
//      auto big = images.generate("pahad par subah ki dhoop", "1024x1024", 2, "dall-e-3");
//
//  Request body:
//      {"model":"dall-e-3","prompt":"...","n":1,"size":"1024x1024",
//       "response_format":"b64_json"}
//
//  Jawab me provider ya "url" deta hai ya "b64_json" — dono support hain.
//  Base64 decode nova::Base64 se hota hai (Encoding module).
//
//  Default model "dall-e-3" hai (AiConfig.model chat model ke liye hota hai).
//  Base URL / api key / retry / timeout AiConfig se aate hain.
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
//  GeneratedImage — ek image
// ============================================================
struct GeneratedImage {
    std::string url;              // provider ne URL diya to
    std::string base64;           // provider ka raw b64_json text
    std::string bytes;            // base64 decode karke asli image bytes
    std::string revisedPrompt;    // model ne jo prompt likha (dall-e-3)

    bool hasUrl() const { return !url.empty(); }
    bool hasBytes() const { return !bytes.empty(); }
};

// ============================================================
//  ImageGenerationResponse
// ============================================================
struct ImageGenerationResponse {
    std::vector<GeneratedImage> images;
    std::string model;
    Json raw;                     // provider ka poora JSON

    std::size_t size() const { return images.size(); }
    bool empty() const { return images.empty(); }
};

// ============================================================
//  ImageGenClient
// ============================================================
class ImageGenClient {
public:
    explicit ImageGenClient(AiConfig config = AiConfig());

    // ---- config (AiClient wala hi AiConfig) ----
    const AiConfig& config() const { return config_; }
    AiConfig& config() { return config_; }

    ImageGenClient& setBaseUrl(const std::string& url);
    ImageGenClient& setApiKey(const std::string& key);
    ImageGenClient& setModel(const std::string& model);        // default "dall-e-3"
    ImageGenClient& setSize(const std::string& size);          // default "1024x1024"
    ImageGenClient& setCount(int n);                           // default 1
    ImageGenClient& setResponseFormat(const std::string& fmt); // "url" / "b64_json"; khali = provider default
    ImageGenClient& setTimeoutSeconds(int seconds);
    ImageGenClient& setRetries(int count, int baseDelayMs = -1);

    // ---- transport (tests/mock ke liye) ----
    ImageGenClient& setTransport(std::shared_ptr<Transport> transport);
    std::shared_ptr<Transport> transport() const { return transport_; }

    // ---- call ----
    // size/n khali/0 -> client ki default setting; model khali -> client ka model
    ImageGenerationResponse generate(const std::string& prompt, const std::string& size = "",
                                     int n = 0, const std::string& model = "");

    // shortcut: sirf image bytes (b64_json wale provider ke liye)
    std::vector<std::string> generateBytes(const std::string& prompt,
                                           const std::string& size = "", int n = 0);

    // base64 text -> bytes; galat base64 par AiError
    static std::string decodeBase64(const std::string& text);

    std::size_t requestCount() const { return requestCount_; }
    std::size_t retryCount() const { return retryCount_; }

private:
    AiConfig config_;
    std::shared_ptr<Transport> transport_;

    std::string model_ = "dall-e-3";
    std::string size_ = "1024x1024";
    int count_ = 1;
    std::string responseFormat_;       // khali = provider default

    std::size_t requestCount_ = 0;
    std::size_t retryCount_ = 0;
};

} // namespace Ai
} // namespace nova

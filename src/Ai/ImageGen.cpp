// ============================================================
//  src/Ai/ImageGen.cpp — /images/generations client
//
//  Prompt -> image. Provider ka jawab do tarah ka ho sakta hai: "url" ya
//  "b64_json". Dono parse karte hain; base64 ko nova::Base64 se bytes me
//  badalte hain (apna decoder likhne ki zaroorat nahi).
// ============================================================

#include <nova/Ai/ImageGen.hpp>

#include <string>
#include <vector>

#include <nova/Encoding/Base64.hpp>

#include "MediaCommon.hpp"

namespace nova {
namespace Ai {

namespace {

const char* const kImagesPath = "/images/generations";

Json buildBody(const std::string& prompt, const std::string& model, const std::string& size,
               int n, const std::string& responseFormat)
{
    Json body = Json::object();
    body["model"] = model;
    body["prompt"] = prompt;
    if (n > 0) body["n"] = n;
    if (!size.empty()) body["size"] = size;
    if (!responseFormat.empty()) body["response_format"] = responseFormat;
    return body;
}

} // namespace

// ============================================================
//  construction / config
// ============================================================

ImageGenClient::ImageGenClient(AiConfig config) : config_(std::move(config))
{
    transport_ = std::make_shared<HttpTransport>();
}

ImageGenClient& ImageGenClient::setBaseUrl(const std::string& url)
{
    config_.baseUrl = url;
    return *this;
}

ImageGenClient& ImageGenClient::setApiKey(const std::string& key)
{
    config_.apiKey = key;
    return *this;
}

ImageGenClient& ImageGenClient::setModel(const std::string& model)
{
    if (!model.empty()) model_ = model;
    return *this;
}

ImageGenClient& ImageGenClient::setSize(const std::string& size)
{
    if (!size.empty()) size_ = size;
    return *this;
}

ImageGenClient& ImageGenClient::setCount(int n)
{
    if (n > 0) count_ = n;
    return *this;
}

ImageGenClient& ImageGenClient::setResponseFormat(const std::string& fmt)
{
    responseFormat_ = fmt;
    return *this;
}

ImageGenClient& ImageGenClient::setTimeoutSeconds(int seconds)
{
    config_.timeoutSeconds = seconds;
    return *this;
}

ImageGenClient& ImageGenClient::setRetries(int count, int baseDelayMs)
{
    config_.maxRetries = count < 0 ? 0 : count;
    if (baseDelayMs >= 0) config_.retryBaseDelayMs = baseDelayMs;
    return *this;
}

ImageGenClient& ImageGenClient::setTransport(std::shared_ptr<Transport> transport)
{
    if (transport) transport_ = std::move(transport);
    return *this;
}

// ============================================================
//  base64 -> bytes (nova::Base64 ke upar patla wrapper)
// ============================================================

std::string ImageGenClient::decodeBase64(const std::string& text)
{
    std::string out;
    if (!Base64::tryDecode(text, out)) {
        throw AiError("images: provider ka b64_json galat base64 tha");
    }
    return out;
}

// ============================================================
//  call
// ============================================================

ImageGenerationResponse ImageGenClient::generate(const std::string& prompt, const std::string& size,
                                                 int n, const std::string& model)
{
    if (prompt.empty()) throw AiError("images: prompt khali hai");

    const std::string useModel = model.empty() ? model_ : model;
    const std::string useSize = size.empty() ? size_ : size;
    const int useCount = n > 0 ? n : count_;

    const Json body = buildBody(prompt, useModel, useSize, useCount, responseFormat_);
    const TransportRequest http = detail::mediaJsonRequest(config_, kImagesPath, body);

    const TransportResponse response =
        detail::mediaSend(config_, *transport_, http, &requestCount_, &retryCount_);
    detail::mediaEnsureOk(response, true);

    const Json json = detail::mediaJson(response);
    const Json data = json.value("data", Json::array());
    if (!data.isArray()) throw AiError("images: jawab me 'data' array nahi tha");

    ImageGenerationResponse out;
    out.raw = json;
    out.model = detail::mediaStr(json, "model", useModel);

    for (const Json& item : data) {
        if (!item.isObject()) continue;
        GeneratedImage image;
        image.url = detail::mediaStr(item, "url");
        image.base64 = detail::mediaStr(item, "b64_json");
        image.revisedPrompt = detail::mediaStr(item, "revised_prompt");
        if (!image.base64.empty()) image.bytes = decodeBase64(image.base64);
        out.images.push_back(std::move(image));
    }

    if (out.images.empty()) throw AiError("images: provider ne koi image nahi di", response.status);
    return out;
}

std::vector<std::string> ImageGenClient::generateBytes(const std::string& prompt,
                                                       const std::string& size, int n)
{
    const ImageGenerationResponse response = generate(prompt, size, n);
    std::vector<std::string> out;
    out.reserve(response.images.size());
    for (const GeneratedImage& image : response.images) {
        if (image.bytes.empty()) {
            throw AiError("images: provider ne b64_json nahi diya (response_format=\"b64_json\" lagao)");
        }
        out.push_back(image.bytes);
    }
    return out;
}

} // namespace Ai
} // namespace nova

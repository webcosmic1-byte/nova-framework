// ============================================================
//  examples/ai_media.cpp — nova::Ai ke media/data clients ka example
//
//  Build:
//      cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
//      cmake --build build --target example_ai_media
//
//  Chalao (OpenAI-compatible koi bhi endpoint chalega):
//      export NOVA_AI_KEY=sk-...
//      ./build/example_ai_media
//
//  Ollama (local, bina key) ke saath:
//      ./build/example_ai_media --base http://127.0.0.1:11434/v1
//
//  API key na ho to example koi network call nahi karta — bas request ka
//  shape (embeddings, speech, images, moderation) print kar ke chhod deta hai.
// ============================================================

#include <nova/Ai/Embeddings.hpp>
#include <nova/Ai/ImageGen.hpp>
#include <nova/Ai/Moderation.hpp>
#include <nova/Ai/Speech.hpp>
#include <nova/Config.hpp>

#include <iostream>
#include <string>
#include <vector>

namespace {

void showEmbeddings(const nova::Ai::AiConfig& config)
{
    std::cout << "---- 1. Embeddings ----\n";

    nova::Ai::EmbeddingsClient emb(config);
    const std::vector<std::string> texts = {"namaste duniya", "hello world", "namaste duniya!"};

    try {
        const nova::Ai::EmbeddingResponse res = emb.embeddings(texts);
        std::cout << "model: " << res.model << ", vectors: " << res.vectors.size()
                  << ", tokens: " << res.usage.totalTokens << "\n";
        if (res.vectors.size() >= 3) {
            // pehla aur teesra lagbhag same text hai -> cosine high
            std::cout << "cosine(0,1) = "
                      << nova::Ai::EmbeddingsClient::cosine(res.vectors[0], res.vectors[1]) << "\n";
            std::cout << "cosine(0,2) = "
                      << nova::Ai::EmbeddingsClient::cosine(res.vectors[0], res.vectors[2]) << "\n";
        }
    } catch (const nova::Ai::AiError& error) {
        std::cout << "embeddings fail: " << error.what() << " (status " << error.status() << ")\n";
    }
}

void showSpeech(const nova::Ai::AiConfig& config)
{
    std::cout << "\n---- 2. Speech (TTS + STT) ----\n";

    nova::Ai::SpeechClient speech(config);
    speech.setVoice("alloy").setTtsFormat("mp3");

    try {
        // TTS: text -> audio bytes
        const std::string mp3 = speech.speak("namaste, ye Nova ka speech example hai");
        std::cout << "TTS: " << mp3.size() << " bytes ka mp3 mila\n";

        // STT: wahi audio wapas text me (provider ke paas audio upload hota hai)
        const nova::Ai::TranscriptionResult tr = speech.transcribe(mp3, "jawab.mp3", "hi");
        std::cout << "STT: " << tr.text << "\n";
    } catch (const nova::Ai::AiError& error) {
        std::cout << "speech fail: " << error.what() << " (status " << error.status() << ")\n";
    }
}

void showImages(const nova::Ai::AiConfig& config)
{
    std::cout << "\n---- 3. Image generation ----\n";

    nova::Ai::ImageGenClient images(config);
    images.setResponseFormat("b64_json");           // seedha bytes chahiye

    try {
        const nova::Ai::ImageGenerationResponse res =
            images.generate("ek chhota neela haathi, poster style", "1024x1024", 1);
        const nova::Ai::GeneratedImage& image = res.images.front();
        std::cout << "images: " << res.images.size() << "\n";
        if (image.hasBytes()) {
            std::cout << "bytes: " << image.bytes.size() << "\n";
        } else {
            std::cout << "url: " << image.url << "\n";
        }
        if (!image.revisedPrompt.empty()) std::cout << "revised prompt: " << image.revisedPrompt << "\n";
    } catch (const nova::Ai::AiError& error) {
        std::cout << "images fail: " << error.what() << " (status " << error.status() << ")\n";
    }
}

void showModeration(const nova::Ai::AiConfig& config)
{
    std::cout << "\n---- 4. Moderation ----\n";

    nova::Ai::ModerationClient mod(config);

    try {
        const nova::Ai::ModerationResult r = mod.moderate("aaj mausam bahut accha hai");
        std::cout << "flagged: " << (r.flagged ? "haan" : "nahi") << "\n";
        std::cout << "top category: " << r.topCategory() << " (" << r.topScore() << ")\n";
        for (const auto& entry : r.categoryScores) {
            std::cout << "  " << entry.first << " = " << entry.second << "\n";
        }
    } catch (const nova::Ai::AiError& error) {
        std::cout << "moderation fail: " << error.what() << " (status " << error.status() << ")\n";
    }
}

// bina network ke dikhate hain ki request ka shape kya hota hai
void showOfflineShape()
{
    std::cout << "---- offline: request ka shape ----\n";

    nova::Ai::MultipartForm form("----nova-demo");
    form.add("model", "whisper-1").add("language", "hi");
    form.addFile("file", "sawaal.wav", "<audio bytes>", "audio/wav");
    std::cout << form.contentType() << "\n" << form.body() << "\n";

    std::cout << "base64 decode: " << nova::Ai::ImageGenClient::decodeBase64("SGVsbG8=") << "\n";
    std::cout << "cosine({1,0},{0,1}) = "
              << nova::Ai::EmbeddingsClient::cosine({1.0, 0.0}, {0.0, 1.0}) << "\n";
}

} // namespace

int main(int argc, char** argv)
{
    std::string baseUrl;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--base" && i + 1 < argc) {
            baseUrl = argv[++i];
        }
    }

    nova::Ai::AiConfig config;
    config.apiKey = nova::Config::env("NOVA_AI_KEY", "");
    if (!baseUrl.empty()) config.baseUrl = baseUrl;
    config.maxRetries = 2;
    config.timeoutSeconds = 120;

    if (config.apiKey.empty() && baseUrl.empty()) {
        std::cout << "NOVA_AI_KEY nahi mila — network call skip.\n\n";
        showOfflineShape();
        return 0;
    }

    showEmbeddings(config);
    showSpeech(config);
    showImages(config);
    showModeration(config);

    return 0;
}

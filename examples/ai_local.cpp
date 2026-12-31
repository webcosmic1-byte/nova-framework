// ============================================================
//  nova::Ai — local AI/ML layer ka chhota example (Section F part 2)
//
//  Tensor + matrix ops, BPE tokenizer, vector store, RAG context,
//  dataset loader, aur ek XOR seekhne wala chhota neural net.
//  Sab kuch offline — koi network call nahi.
//
//  Build: cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON && cmake --build build
//  Run:   ./build/example_ai_local
// ============================================================

#include <nova/Ai/Dataset.hpp>
#include <nova/Ai/Matrix.hpp>
#include <nova/Ai/NeuralNet.hpp>
#include <nova/Ai/OnnxRuntime.hpp>
#include <nova/Ai/Rag.hpp>
#include <nova/Ai/Tensor.hpp>
#include <nova/Ai/Tokenizer.hpp>
#include <nova/Ai/VectorStore.hpp>

#include <cctype>
#include <iostream>
#include <string>
#include <vector>

using namespace nova::Ai;

namespace {

// chhota deterministic embedder: 4 keyword counts (nova, framework, http, ai)
std::vector<double> embed(const std::string& text)
{
    const std::vector<std::string> keys = {"nova", "framework", "http", "ai"};
    std::vector<double> vec(keys.size(), 0.0);
    std::string lower;
    for (char c : text) lower += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    for (std::size_t i = 0; i < keys.size(); ++i) {
        std::size_t pos = 0;
        while ((pos = lower.find(keys[i], pos)) != std::string::npos) {
            vec[i] += 1.0;
            pos += keys[i].size();
        }
    }
    return vec;
}

} // namespace

int main()
{
    // ------------------------------------------------------------
    //  1. Tensor + matrix ops
    // ------------------------------------------------------------
    {
        Tensor a = Tensor::fromData({2, 2}, {1, 2, 3, 4});
        Tensor b = Tensor::fromData({2, 2}, {5, 6, 7, 8});
        Tensor c = Matrix::matmul(a, b);
        std::cout << "matmul     : " << c.toString() << "\n";

        Tensor logits = Tensor::fromData({3}, {1.0, 2.0, 3.0});
        Tensor probs = Matrix::softmax(logits);
        std::cout << "softmax    : " << probs.toString() << " (sum "
                  << probs.sum() << ")\n";

        Tensor rows = Tensor::fromData({2, 3}, {1, 5, 3, 9, 2, 0});
        std::cout << "argmax     : " << Matrix::argmax(rows) << " (flat)\n";

        Tensor inv = Matrix::inverse(a);
        std::cout << "inverse    : " << inv.toString() << "\n";

        Tensor shifted = a + Tensor::fromData({2}, {10, 20});   // row broadcast
        std::cout << "broadcast  : " << shifted.toString() << "\n";
        std::cout << "row sums   : " << a.sum(1).toString() << "\n";
    }

    // ------------------------------------------------------------
    //  2. BPE tokenizer
    // ------------------------------------------------------------
    {
        BpeTokenizer tok;
        tok.train("the cat sat on the mat. the cat sat on the mat. "
                  "the cat sat on the mat. the cat sat on the mat.",
                  60);

        Tokenized out = tok.encode("the cat sat on the mat");
        std::cout << "\ntokens     : " << out.size() << " -> ";
        for (const std::string& t : out.tokens) std::cout << "[" << t << "]";
        std::cout << "\nround-trip : " << tok.decode(out.ids) << "\n";
        std::cout << "vocab      : " << tok.vocabSize() << " tokens, "
                  << tok.mergeCount() << " merges\n";

        // JSON me save karke wapas
        BpeTokenizer again = BpeTokenizer::fromJson(tok.toJson());
        std::cout << "reloaded   : " << again.vocabSize() << " tokens\n";
    }

    // ------------------------------------------------------------
    //  3. Vector store
    // ------------------------------------------------------------
    {
        VectorStore store;
        store.add("doc1", {0.9, 0.1, 0.0}, {{"lang", "hi"}});
        store.add("doc2", {0.1, 0.9, 0.0}, {{"lang", "en"}});
        store.add("doc3", {0.0, 0.0, 1.0});

        auto hits = store.search({1.0, 0.0, 0.0}, 2);
        std::cout << "\nvector top-2:\n";
        for (const SearchResult& hit : hits) {
            std::cout << "  " << hit.id << "  score=" << hit.score << "\n";
        }

        // file me save karke wapas
        const std::string path = "/tmp/nova-ai-example.nvs";
        store.save(path);
        VectorStore loaded = VectorStore::load(path);
        std::cout << "reloaded   : " << loaded.size() << " vectors, dim "
                  << loaded.dimension() << "\n";
    }

    // ------------------------------------------------------------
    //  4. Embedding store + RAG context
    // ------------------------------------------------------------
    {
        ChunkConfig cfg;
        cfg.chunkSize = 90;
        cfg.overlap = 20;

        EmbeddingStore es(embed, cfg);
        es.indexDocument("intro", "Nova ek C++ framework hai. Ye HTTP server deta hai. "
                                  "AI layer bhi isme aata hai.");
        es.indexDocument("ai", "AI layer me tensor aur neural net hai. "
                               "Vector store search ke liye hai.");

        auto hits = es.search("HTTP server", 2);
        Rag::ContextBudget budget;
        budget.maxChars = 400;
        const std::string context = Rag::buildContext(hits, budget);

        std::cout << "\nchunks     : " << es.chunkCount() << ", docs "
                  << es.documentCount() << "\n";
        std::cout << "context    :\n" << context << "\n";
        std::cout << "prompt     :\n"
                  << Rag::buildPrompt("HTTP server kaun deta hai?", context) << "\n";
    }

    // ------------------------------------------------------------
    //  5. Dataset loader
    // ------------------------------------------------------------
    {
        Dataset ds = Dataset::fromCsv("name,age\nRam,20\nSita,21\nGeeta,19\n");
        std::cout << "\ndataset    : " << ds.size() << " rows, columns:";
        for (const std::string& c : ds.columns()) std::cout << " " << c;
        std::cout << "\n";
        std::cout << "row 0      : " << ds.getString(0, "name") << ", "
                  << ds.getDouble(0, "age") << "\n";

        Dataset train, test;
        ds.split(0.67, train, test, 42);
        std::cout << "split      : train=" << train.size() << " test=" << test.size() << "\n";

        for (const auto& batch : ds.batches(2, true, 42)) {
            std::cout << "batch      : " << batch.size() << " rows\n";
        }
    }

    // ------------------------------------------------------------
    //  6. Neural net — XOR seekhna
    // ------------------------------------------------------------
    {
        Sequential model;
        model.emplace<Dense>(2, 4, 7);
        model.emplace<Activation>(ActivationType::Tanh);
        model.emplace<Dense>(4, 1, 11);
        model.emplace<Activation>(ActivationType::Sigmoid);

        Tensor x = Tensor::fromData({4, 2}, {0.0, 0.0, 0.0, 1.0, 1.0, 0.0, 1.0, 1.0});
        Tensor y = Tensor::fromData({4, 1}, {0.0, 1.0, 1.0, 0.0});

        double loss = 0.0;
        for (int step = 0; step < 20000; ++step) {
            loss = model.trainStep(x, y, LossType::MSE, 0.5);
        }

        Tensor pred = model.predict(x);
        std::cout << "\nxor loss   : " << loss << "\n";
        std::cout << "xor pred   : " << pred.toString() << "\n";

        const std::string path = "/tmp/nova-ai-example-weights.json";
        model.save(path);
        Sequential loaded = Sequential::load(path);
        std::cout << "weights    : " << loaded.layerCount() << " layers, "
                  << loaded.parameterCount() << " params\n";
    }

    // ------------------------------------------------------------
    //  7. ONNX Runtime wrapper (optional)
    // ------------------------------------------------------------
    {
        std::cout << "\nonnx       : "
                  << (OnnxModel::runtimeAvailable() ? "available" : "not available") << "\n";
        std::cout << "onnx ver   : " << OnnxModel::runtimeVersion() << "\n";
        OnnxModel onnx;
        try {
            onnx.load("model.onnx");
        } catch (const std::exception& error) {
            std::cout << "onnx load  : " << error.what() << "\n";
        }
    }

    return 0;
}

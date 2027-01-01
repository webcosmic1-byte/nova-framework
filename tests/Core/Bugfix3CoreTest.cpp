// ============================================================
//  Core bug-fix regression tests (round 3 — 2027-01-01 report)
//
//  Har NOVA_CHECK yahan review ki ek finding ko cover karta hai:
//   1.  Session::regenerate() ka use-after-free (rekey ke baad freed node se id_ padhna)
//   26. Matrix::argmax(x, axis) ka transposed order (rank >= 3, axis != rank-1)
//   27. AiClient::chatStream()/complete() me client-level extraBody drop hona
//   31. StdioTransport::start() ka pipe fd leak (doosra pipe() fail par)
//   32. AssetManager::setHotReload(false) ka koi asar na hona
//
//  Sab kuch OFFLINE aur in-process hai — koi network, koi external binary nahi.
// ============================================================

#include <nova/Test.hpp>

#include <nova/Ai/Client.hpp>
#include <nova/Ai/Mcp.hpp>
#include <nova/Ai/Matrix.hpp>
#include <nova/Ai/Tensor.hpp>
#include <nova/Ai/Transport.hpp>
#include <nova/File/FileSystem.hpp>
#include <nova/File/TempFile.hpp>
#include <nova/Game/Assets.hpp>
#include <nova/Http/Session.hpp>
#include <nova/Json/Json.hpp>

#include <cstddef>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#if !defined(_WIN32)
#include <sys/resource.h>
#endif

using namespace nova;
using namespace nova::Ai;

namespace {

// ============================================================
//  FakeTransport — canned jawab, koi network nahi
// ============================================================
class FakeTransport : public Transport {
public:
    std::vector<TransportRequest> calls;
    std::vector<TransportResponse> replies;

    FakeTransport& replyJson(const std::string& body, int status = 200)
    {
        TransportResponse response;
        response.status = status;
        response.body = body;
        response.headers["Content-Type"] = "application/json";
        replies.push_back(response);
        return *this;
    }

    TransportResponse send(const TransportRequest& request) override
    {
        calls.push_back(request);
        if (replies.empty()) {
            TransportResponse none;
            none.status = 0;
            none.error = "FakeTransport: koi reply nahi diya gaya";
            return none;
        }
        if (replies.size() > 1) {
            TransportResponse out = replies.front();
            replies.erase(replies.begin());
            return out;
        }
        return replies.front();
    }

    std::string lastBody() const
    {
        return calls.empty() ? std::string() : calls.back().body;
    }
};

// ek chhota OpenAI chat jawab (chat() ke liye)
std::string chatOkBody(const std::string& text)
{
    Json message = Json::object();
    message["role"] = "assistant";
    message["content"] = text;

    Json choice = Json::object();
    choice["index"] = 0;
    choice["message"] = message;
    choice["finish_reason"] = "stop";

    Json choices = Json::array();
    choices.pushBack(choice);

    Json body = Json::object();
    body["id"] = "chatcmpl-bugfix3";
    body["model"] = "gpt-4o-mini";
    body["choices"] = choices;
    return body.dump();
}

// khuli hui fds ki ginti (/proc/self/fd se; Linux par hi)
std::size_t openFdCount()
{
#if defined(_WIN32)
    return 0;
#else
    std::error_code ec;
    const std::filesystem::path dir("/proc/self/fd");
    if (!std::filesystem::exists(dir, ec)) { return 0; }
    std::size_t count = 0;
    for (std::filesystem::directory_iterator it(dir, ec), end;
         !ec && it != end; it.increment(ec)) {
        ++count;
    }
    if (ec) { return 0; }
    return count;
#endif
}

} // namespace

NOVA_TEST_MAIN("nova core bugfix 3")

// ============================================================
//  1. Session::regenerate() — rekey ke baad freed node se id_ na padho
// ============================================================
{
    SessionStore store;

    std::string id = store.create().id();
    NOVA_CHECK_TRUE(Session::isValidId(id));
    NOVA_CHECK_EQ(store.count(), static_cast<std::size_t>(1));

    Session* first = store.find(id);
    NOVA_CHECK_TRUE(first != nullptr);
    first->set("user", "alice");

    // bahut baar regenerate: purane fix me har baar freed map node se id_ padha
    // jata tha, isliye naya id kachra/khaali aa sakta tha. Ab naya id local copy
    // se aata hai — non-empty, alag, aur store me resolve bhi karta hai.
    for (int round = 0; round < 200; ++round) {
        Session* current = store.find(id);
        NOVA_CHECK_TRUE(current != nullptr);
        if (current == nullptr) { break; }

        const std::string oldId = id;
        const std::string newId = current->regenerate();   // iske baad `current` dangling hai

        NOVA_CHECK_FALSE(newId.empty());
        NOVA_CHECK_TRUE(Session::isValidId(newId));
        NOVA_CHECK_TRUE(newId != oldId);
        NOVA_CHECK_FALSE(store.exists(oldId));            // purani key poori tarah hat gayi
        NOVA_CHECK_TRUE(store.exists(newId));
        NOVA_CHECK_EQ(store.count(), static_cast<std::size_t>(1));

        Session* fresh = store.find(newId);
        NOVA_CHECK_TRUE(fresh != nullptr);
        if (fresh == nullptr) { break; }
        NOVA_CHECK_STR_EQ(fresh->id(), newId);
        NOVA_CHECK_STR_EQ(fresh->get("user"), "alice");   // data saath chala

        id = newId;
    }

    // regenerate ke baad purani id se koi session nahi milna chahiye
    Session standalone("seed-id-1");
    standalone.set("k", "v");
    const std::string moved = standalone.regenerate();     // store me nahi hai -> sirf id badle
    NOVA_CHECK_TRUE(moved != "seed-id-1");
    NOVA_CHECK_TRUE(Session::isValidId(moved));
    NOVA_CHECK_STR_EQ(standalone.get("k"), "v");
}

// ============================================================
//  26. Matrix::argmax(x, axis) — rank 3 par squeezed order
// ============================================================
{
    // shape {2,3,4}, value 0.0; axis ke along ek hi jagah 1.0 rakh kar
    // haath se hisaab kiya hua expected argmax banate hain.
    Tensor x({2, 3, 4}, 0.0);
    for (std::size_t i = 0; i < 2; ++i) {
        for (std::size_t j = 0; j < 3; ++j) {
            for (std::size_t k = 0; k < 4; ++k) {
                const std::size_t t = (j * 4 + k) % 2;      // axis 0 ka expected argmax
                x(i, j, k) = (i == t) ? 1.0 : 0.0;
            }
        }
    }

    // axis 0 -> squeezed shape {3,4}, flat index j*4 + k
    const std::vector<std::size_t> along0 = Matrix::argmax(x, 0);
    NOVA_CHECK_EQ(along0.size(), static_cast<std::size_t>(12));
    for (std::size_t j = 0; j < 3 && along0.size() == 12; ++j) {
        for (std::size_t k = 0; k < 4; ++k) {
            NOVA_CHECK_EQ(along0[j * 4 + k], (j * 4 + k) % 2);
        }
    }

    // ab axis 1 ke liye dobara bharte hain -> squeezed shape {2,4}, index i*4 + k
    Tensor y({2, 3, 4}, 0.0);
    for (std::size_t i = 0; i < 2; ++i) {
        for (std::size_t j = 0; j < 3; ++j) {
            for (std::size_t k = 0; k < 4; ++k) {
                const std::size_t t = (i * 4 + k) % 3;
                y(i, j, k) = (j == t) ? 1.0 : 0.0;
            }
        }
    }
    const std::vector<std::size_t> along1 = Matrix::argmax(y, 1);
    NOVA_CHECK_EQ(along1.size(), static_cast<std::size_t>(8));
    for (std::size_t i = 0; i < 2 && along1.size() == 8; ++i) {
        for (std::size_t k = 0; k < 4; ++k) {
            NOVA_CHECK_EQ(along1[i * 4 + k], (i * 4 + k) % 3);
        }
    }

    // axis 2 (last axis) pehle bhi theek tha — wapas bhi theek rehna chahiye
    Tensor z({2, 3, 4}, 0.0);
    for (std::size_t i = 0; i < 2; ++i) {
        for (std::size_t j = 0; j < 3; ++j) {
            for (std::size_t k = 0; k < 4; ++k) {
                const std::size_t t = (i * 3 + j) % 4;
                z(i, j, k) = (k == t) ? 1.0 : 0.0;
            }
        }
    }
    const std::vector<std::size_t> along2 = Matrix::argmax(z, 2);
    NOVA_CHECK_EQ(along2.size(), static_cast<std::size_t>(6));
    for (std::size_t i = 0; i < 2 && along2.size() == 6; ++i) {
        for (std::size_t j = 0; j < 3; ++j) {
            NOVA_CHECK_EQ(along2[i * 3 + j], (i * 3 + j) % 4);
        }
    }

    // 2-D (jo pehle se tested tha) bhi theek hi rahe
    const Tensor rows = Tensor::fromData({2, 3}, {1, 5, 3, 9, 2, 0});
    const std::vector<std::size_t> alongCols = Matrix::argmax(rows, 1);
    NOVA_CHECK_EQ(alongCols.size(), static_cast<std::size_t>(2));
    if (alongCols.size() == 2) {
        NOVA_CHECK_EQ(alongCols[0], static_cast<std::size_t>(1));
        NOVA_CHECK_EQ(alongCols[1], static_cast<std::size_t>(0));
    }
    const std::vector<std::size_t> alongRows = Matrix::argmax(rows, 0);
    NOVA_CHECK_EQ(alongRows.size(), static_cast<std::size_t>(3));
    if (alongRows.size() == 3) {
        NOVA_CHECK_EQ(alongRows[0], static_cast<std::size_t>(1));
        NOVA_CHECK_EQ(alongRows[1], static_cast<std::size_t>(0));
        NOVA_CHECK_EQ(alongRows[2], static_cast<std::size_t>(0));
    }

    // galat axis -> throw
    NOVA_CHECK_THROWS(Matrix::argmax(rows, 5));
}

// ============================================================
//  27. client-level extraBody har path par (chat / chatStream / complete)
// ============================================================
{
    const std::string sse =
        "data: {\"model\":\"gpt-4o-mini\",\"choices\":[{\"delta\":{\"content\":\"Nam\"}}]}\n\n"
        "data: {\"choices\":[{\"delta\":{},\"finish_reason\":\"stop\"}]}\n\n"
        "data: [DONE]\n\n";

    auto fake = std::make_shared<FakeTransport>();
    fake->replyJson(chatOkBody("namaste"));
    fake->replyJson(sse, 200);
    fake->replyJson(R"({"id":"cmpl-1","model":"gpt-3.5-turbo-instruct",
        "choices":[{"index":0,"text":"ek kahani","finish_reason":"stop"}],
        "usage":{"prompt_tokens":3,"completion_tokens":4,"total_tokens":7}})");

    AiClient ai;
    ai.setTransport(fake).setApiKey("sk-1").setBaseUrl("http://127.0.0.1:9999/v1");

    Json extra = Json::object();
    extra["seed"] = 7;
    extra["reasoning_effort"] = "low";
    ai.setExtraBody(extra);

    // ---- chat(): request ki apni value config ko override karti hai ----
    ChatRequest request;
    request.withUser("namaste");
    Json reqExtra = Json::object();
    reqExtra["seed"] = 42;
    request.extraBody = reqExtra;
    ai.chat(request);

    const Json chatBody = Json::parse(fake->calls[0].body);
    NOVA_CHECK_EQ(chatBody["seed"].toInt(), 42);
    NOVA_CHECK_STR_EQ(chatBody["reasoning_effort"].asString(), "low");

    // ---- chatStream(): pehle config_.extraBody yahan drop ho jata tha ----
    std::string streamed;
    ai.chatStream(request, [&streamed](const std::string& delta) { streamed += delta; });

    NOVA_CHECK_STR_EQ(streamed, "Nam");
    const Json streamBody = Json::parse(fake->calls[1].body);
    NOVA_CHECK_TRUE(streamBody["stream"].toBool());
    NOVA_CHECK_EQ(streamBody["seed"].toInt(), 42);
    NOVA_CHECK_STR_EQ(streamBody["reasoning_effort"].asString(), "low");

    // request me extraBody na ho to bhi config ka extraBody jaye
    ChatRequest plain;
    plain.withUser("namaste");
    ai.chatStream(plain, nullptr);
    const Json plainBody = Json::parse(fake->calls[2].body);
    NOVA_CHECK_EQ(plainBody["seed"].toInt(), 7);
    NOVA_CHECK_STR_EQ(plainBody["reasoning_effort"].asString(), "low");

    // ---- complete(): legacy /completions par bhi config_.extraBody ----
    fake->calls.clear();
    ai.setModel("gpt-3.5-turbo-instruct");
    const ChatResponse completed = ai.complete("ek kahani sunao");
    NOVA_CHECK_STR_EQ(completed.text, "ek kahani");
    const Json completionBody = Json::parse(fake->lastBody());
    NOVA_CHECK_STR_EQ(completionBody["prompt"].asString(), "ek kahani sunao");
    NOVA_CHECK_EQ(completionBody["seed"].toInt(), 7);
    NOVA_CHECK_STR_EQ(completionBody["reasoning_effort"].asString(), "low");
}

// ============================================================
//  31. StdioTransport::start() — doosra pipe() fail par fd leak na ho
// ============================================================
{
#if defined(_WIN32)
    // Windows par handle leak ka deterministic test nahi banta (handle count
    // ka koi /proc jaisa hisaab nahi) — wahan sirf khali command par throw check.
    StdioTransport::Config emptyCfg;
    StdioTransport empty(emptyCfg);
    NOVA_CHECK_THROWS(empty.start());
#else
    StdioTransport::Config cfg;
    cfg.command = {"nova-aisa-koi-command-nahi-hai-bugfix3"};

    // spawn fail hone par bhi pipe ke ends band hone chahiye
    const std::size_t beforeSpawn = openFdCount();
    for (int i = 0; i < 10; ++i) {
        StdioTransport bad(cfg);
        bool threw = false;
        try {
            bad.start();
        } catch (const AiError&) {
            threw = true;
        }
        NOVA_CHECK_TRUE(threw);
    }
    if (beforeSpawn > 0) { NOVA_CHECK_EQ(openFdCount(), beforeSpawn); }

    // ab asli finding: pehla pipe() chal jaye par doosra EMFILE se fail ho.
    // FD limit ko "abhi khuli fds + 2" kar dete hain -> exactly do slot bache,
    // pehla pipe unhe kha jata hai, doosra fail. Fix ke bina pehle pipe ke
    // dono ends leak ho jate the.
    const std::size_t listed = openFdCount();     // isme directory_iterator ki fd bhi hai
    const std::size_t actual = listed > 0 ? listed - 1 : 0;

    rlimit oldLimit;
    if (actual > 0 && getrlimit(RLIMIT_NOFILE, &oldLimit) == 0) {
        rlimit tight = oldLimit;
        tight.rlim_cur = static_cast<rlim_t>(actual + 2);
        if (tight.rlim_cur <= oldLimit.rlim_max && setrlimit(RLIMIT_NOFILE, &tight) == 0) {
            bool threw = false;
            try {
                StdioTransport leaky(cfg);
                leaky.start();
            } catch (const AiError&) {
                threw = true;
            }
            // limit turant wapas, warna aage ke checks khud fail ho sakte hain
            setrlimit(RLIMIT_NOFILE, &oldLimit);

            NOVA_CHECK_TRUE(threw);
            NOVA_CHECK_EQ(openFdCount(), listed);     // koi fd leak nahi hua
        }
    }
#endif
}

// ============================================================
//  32. AssetManager::setHotReload(false) ka asar
// ============================================================
{
    const std::string dir = TempFile::uniquePath("nova-bugfix3-assets");
    FileSystem::createDirectories(dir);
    FileSystem::writeAll(FileSystem::join(dir, "a.txt"), "pehla");

    AssetManager assets(dir);
    NOVA_CHECK_FALSE(assets.hotReload());        // default off

    AssetHandle<std::string> handle = assets.loadText("a.txt");
    NOVA_CHECK_TRUE(handle.valid());
    NOVA_CHECK_STR_EQ(handle.get(), "pehla");

    // file badal do — par hot reload off hai, to reloadChanged() kuch nahi kare
    FileSystem::writeAll(FileSystem::join(dir, "a.txt"), "doosra (lamba)");
    NOVA_CHECK_EQ(assets.reloadChanged(), 0);
    NOVA_CHECK_STR_EQ(handle.get(), "pehla");    // purana data hi raha

    // ab on karo -> flag izzat mein aata hai aur reload hota hai
    assets.setHotReload(true);
    NOVA_CHECK_TRUE(assets.hotReload());
    NOVA_CHECK_EQ(assets.reloadChanged(), 1);
    NOVA_CHECK_STR_EQ(handle.get(), "doosra (lamba)");
    NOVA_CHECK_EQ(assets.reloadChanged(), 0);    // kuch aur nahi badla

    // wapas off -> phir se kuch nahi
    assets.setHotReload(false);
    FileSystem::writeAll(FileSystem::join(dir, "a.txt"), "teesra");
    NOVA_CHECK_EQ(assets.reloadChanged(), 0);
    NOVA_CHECK_STR_EQ(handle.get(), "doosra (lamba)");
}

NOVA_TEST_END();

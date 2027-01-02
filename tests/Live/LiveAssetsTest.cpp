// ============================================================
//  LiveAssetsTest — nova::Live::script() / scriptTag() / scriptUrl()
//
//  Kya check hota hai:
//    1. embedded JS khali nahi hai aur expected markers rakhta hai
//    2. scriptTag() usse <script>...</script> me lapet deta hai
//    3. embedded text resources/live.js ke byte-identical hai
//       (file na mile to size + FNV-1a hash se compare — CI me build dir
//        se test chalta hai, isliye __FILE__ se repo root nikalte hain)
//    4. scriptUrl() / setScriptUrl() / scriptSrcTag()
//
//  Ye test offline hai, koi network/port nahi.
// ============================================================

#include <nova/File/FileSystem.hpp>
#include <nova/Live/Assets.hpp>
#include <nova/Test.hpp>

#include <cstdint>
#include <string>

using namespace nova;

namespace {

// resources/live.js ka expected size + FNV-1a (64-bit) hash (LF-normalized).
// File padhi ja sake to ye fallback hai; file milne par poora byte-compare hota hai.
const std::size_t kExpectedJsBytes = 67157;
const unsigned long long kExpectedJsHash = 0x4675565e7b1f4c47ULL;

// Windows par fixture CRLF ke saath checkout ho sakti hai — compare se pehle
// dono taraf LF par le aate hain (ViewParityTest bhi yahi karta hai).
std::string toLf(const std::string& text)
{
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] != '\r') out.push_back(text[i]);
    }
    return out;
}

unsigned long long fnv1a64(const std::string& text)
{
    unsigned long long hash = 0xcbf29ce484222325ULL;
    for (std::size_t i = 0; i < text.size(); ++i) {
        hash ^= static_cast<unsigned char>(text[i]);
        hash *= 0x100000001b3ULL;
    }
    return hash;
}

bool contains(const std::string& haystack, const std::string& needle)
{
    return haystack.find(needle) != std::string::npos;
}

// "a/b/c/d.cpp" -> upar ke N folder (dono separator: / aur \)
std::string parentDir(const std::string& path, int levels)
{
    std::string out = path;
    for (int i = 0; i < levels; ++i) {
        const std::size_t pos = out.find_last_of("/\\");
        if (pos == std::string::npos) return std::string();
        out = out.substr(0, pos);
    }
    return out;
}

// resources/live.js kahan hai — pehle __FILE__ se repo root, phir cwd se
std::string readRepoJs()
{
    const std::string self = __FILE__;
    // tests/Live/LiveAssetsTest.cpp -> repo root
    const std::string root = parentDir(self, 3);

    std::string candidates[6];
    candidates[0] = root.empty() ? std::string() : (root + "/resources/live.js");
    candidates[1] = "resources/live.js";
    candidates[2] = "../resources/live.js";
    candidates[3] = "../../resources/live.js";
    candidates[4] = "../../../resources/live.js";
    candidates[5] = root.empty() ? std::string() : (root + "\\resources\\live.js");

    for (int i = 0; i < 6; ++i) {
        if (candidates[i].empty()) continue;
        const std::string text = FileSystem::readAll(candidates[i]);
        if (!text.empty()) return text;
    }
    return std::string();
}

} // namespace

NOVA_TEST_MAIN("nova::Live::Assets (browser runtime embed)")

    // ---- 1. script() non-empty + markers ----
    const std::string js = Live::script();
    NOVA_CHECK_FALSE(js.empty());
    NOVA_CHECK_GT(js.size(), static_cast<std::size_t>(10000));
    NOVA_CHECK_EQ(js.size(), Live::scriptSize());

    // runtime ke zaroori markers
    NOVA_CHECK(contains(js, "window.Live"));
    NOVA_CHECK(contains(js, "wire:click"));
    NOVA_CHECK(contains(js, "morph"));
    NOVA_CHECK(contains(js, "$wire"));
    NOVA_CHECK(contains(js, "defineDirective('model'"));
    NOVA_CHECK(contains(js, "defineDirective('click'"));
    NOVA_CHECK(contains(js, "WebSocket"));
    NOVA_CHECK(contains(js, "wire:navigate"));
    NOVA_CHECK(contains(js, "csrfToken"));
    // IIFE ke andar band hai (global leak nahi)
    NOVA_CHECK(contains(js, "(function () {"));
    NOVA_CHECK(contains(js, "})();"));
    // koi external library nahi
    NOVA_CHECK_FALSE(contains(js, "alpine"));
    NOVA_CHECK_FALSE(contains(js, "morphdom"));

    // do baar bulane par wahi text (cached)
    NOVA_CHECK_STR_EQ(Live::script(), js);

    // ---- 2. scriptTag() ----
    const std::string tag = Live::scriptTag();
    NOVA_CHECK(tag.size() > js.size() + 8);
    NOVA_CHECK(tag.compare(0, 8, "<script>") == 0);
    NOVA_CHECK(tag.compare(tag.size() - 9, 9, "</script>") == 0);
    // beech me poora JS hai
    NOVA_CHECK(tag.compare(8, js.size(), js) == 0);
    // tag ke andar JS me HTML ka script-close nahi hona chahiye (warna tag toot jaye)
    NOVA_CHECK_FALSE(contains(js, "</script"));

    // ---- 3. embedded text == resources/live.js ----
    const std::string onDisk = readRepoJs();
    if (!onDisk.empty()) {
        const std::string fileText = toLf(onDisk);
        NOVA_CHECK_STR_EQ(toLf(js), fileText);
        NOVA_CHECK_EQ(toLf(js).size(), fileText.size());
    } else {
        // file nahi mili (build dir se chala, __FILE__ bhi relative) — hash se pakdo
        NOVA_CHECK_EQ(js.size(), kExpectedJsBytes);
        NOVA_CHECK_EQ(fnv1a64(toLf(js)), kExpectedJsHash);
    }
    // embedded text me CRLF nahi (LF hi rehta hai, MSVC/gcc dono par same bytes)
    NOVA_CHECK_FALSE(contains(js, "\r"));
    // aur hash har haal me match kare (file milne par bhi)
    NOVA_CHECK_EQ(fnv1a64(toLf(js)), kExpectedJsHash);

    // ---- 4. scriptUrl() / setScriptUrl() / scriptSrcTag() ----
    Live::setScriptUrl("");
    NOVA_CHECK_STR_EQ(Live::scriptUrl(), "/live/live.js");
    NOVA_CHECK_STR_EQ(Live::scriptSrcTag(), "<script src=\"/live/live.js\"></script>");

    Live::setScriptUrl("/assets/live.js");
    NOVA_CHECK_STR_EQ(Live::scriptUrl(), "/assets/live.js");
    NOVA_CHECK_STR_EQ(Live::scriptSrcTag(), "<script src=\"/assets/live.js\"></script>");

    // wapas default par
    Live::setScriptUrl("");
    NOVA_CHECK_STR_EQ(Live::scriptUrl(), "/live/live.js");

    // ---- 5. JS me wahi wire protocol ke naam hain ----
    NOVA_CHECK(contains(js, "/live/message"));
    NOVA_CHECK(contains(js, "/live/upload"));
    NOVA_CHECK(contains(js, "/live/ws"));
    NOVA_CHECK(contains(js, "X-CSRF-Token"));
    NOVA_CHECK(contains(js, "same-origin"));
    NOVA_CHECK(contains(js, "components"));
    NOVA_CHECK(contains(js, "snapshot"));
    NOVA_CHECK(contains(js, "effects"));

NOVA_TEST_END();

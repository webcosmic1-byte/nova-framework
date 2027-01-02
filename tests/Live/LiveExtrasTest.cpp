// ============================================================
//  tests/Live/LiveExtrasTest.cpp — nova::Live extras
//
//  1. Upload      — TemporaryUpload, validateUpload, store, cleanup
//  2. Pagination  — WithPagination + links() (in-memory SQLite)
//  3. Url         — query string sync + history mode
//  4. Lazy        — renderLazy + __liveLoad
//  5. Authorize   — gates + 403 effect
//  6. Testing     — LiveTest fluent helper
// ============================================================

#include <nova/Database.hpp>
#include <nova/File/TempFile.hpp>
#include <nova/Http/Request.hpp>
#include <nova/Live/Authorize.hpp>
#include <nova/Live/Lazy.hpp>
#include <nova/Live/Pagination.hpp>
#include <nova/Live/Testing.hpp>
#include <nova/Live/Upload.hpp>
#include <nova/Live/Url.hpp>
#include <nova/Storage/Disk.hpp>
#include <nova/Test.hpp>

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

using namespace nova;
using nova::Live::LiveTest;

namespace {

// ============================================================
//  chhota PNG (magic + IHDR) — image validation ke liye
// ============================================================
std::string makePng(int width, int height)
{
    std::string out;
    const unsigned char magic[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    out.append(reinterpret_cast<const char*>(magic), 8);
    out += std::string("\x00\x00\x00\x0dIHDR", 8);
    const int values[4] = {width, height, 8, 2};
    for (int value : values) {
        out += static_cast<char>((value >> 24) & 0xFF);
        out += static_cast<char>((value >> 16) & 0xFF);
        out += static_cast<char>((value >> 8) & 0xFF);
        out += static_cast<char>(value & 0xFF);
    }
    out += std::string("\x00\x00\x00\x00", 4);
    return out;
}

// ============================================================
//  test components
// ============================================================

// ---- counter: count, dispatch, errors, redirect, return ----
class CounterComponent : public Live::Component {
public:
    CounterComponent()
    {
        addProperty("count", Json(0));
        addProperty("id", Json(0));

        addAction("increment", [this](const std::vector<Json>&) {
            set("count", Json(get("count").toInt() + 1));
            dispatch("counter:changed", get("count"));
            return Json(get("count").toInt());
        });

        addAction("fail", [this](const std::vector<Json>&) {
            addError("email", "Email chahiye");
            return Json("failed");
        });

        addAction("go", [this](const std::vector<Json>&) {
            redirectTo("/done");
            return Json("going");
        });
    }

    std::string render() override
    {
        return "<div>Count: " + std::to_string(get("count").toInt()) + "</div>";
    }
};

// ---- search: url sync + pagination ----
class SearchComponent : public Live::Component {
public:
    Live::WithPagination pagination{2};

    SearchComponent()
    {
        addProperty("search", Json(""));
        addProperty("sort", Json("id"));
        addProperty("page", Json(1));
    }

    void mount() override
    {
        Live::UrlBindings::bind(*this, "search", "q");
        Live::UrlBindings::bind(*this, "sort", "sort", true);
        Live::UrlBindings::bindPage(*this, pagination, "page");
    }

    std::string render() override
    {
        return "<div>search=" + get("search").asString() + "</div>";
    }
};

// ---- lazy: pehle placeholder, __liveLoad par asli html ----
class LazyComponent : public Live::Component {
public:
    LazyComponent()
    {
        addProperty("ready", Json(false));
        addAction("__liveLoad", [this](const std::vector<Json>&) {
            set("ready", true);
            return Json(Live::lazyLoadedHtml(*this));
        });
    }

    std::string render() override
    {
        if (get("ready").toBool()) return "<div class=\"real\">Asli content</div>";
        return Live::renderLazy(*this);
    }
};

// ---- lazy: sirf registerLazyLoadAction wala ----
class PlainLazyComponent : public Live::Component {
public:
    PlainLazyComponent() { Live::registerLazyLoadAction(*this); }
    std::string render() override { return "<p>asli</p>"; }
};

// ---- posts: gate wala action ----
class PostComponent : public Live::Component {
public:
    PostComponent()
    {
        addProperty("post", Json(0));

        addAction("delete", [this](const std::vector<Json>&) {
            if (!Live::authorize(*this, "can-delete", get("post"))) {
                return Live::Authorize::forbidden("Ye post delete nahi ho sakta.");
            }
            return Json("deleted");
        });
    }

    std::string render() override { return "<div>post</div>"; }
};

// ---- upload: ek property jisme descriptor aata hai ----
class UploadComponent : public Live::Component {
public:
    UploadComponent() { addProperty("photo", Json()); }
    std::string render() override { return "<div>upload</div>"; }
};

} // namespace

NOVA_TEST_MAIN("nova::Live extras")
{
    // ========================================================
    //  1. Upload
    // ========================================================
    {
        const std::string png = makePng(200, 120);
        TempFile file("nova-live-up");
        file.write(png);

        Live::TemporaryUpload upload;
        upload.name = "photo.png";
        upload.tmp = file.path();
        upload.size = static_cast<std::int64_t>(png.size());
        upload.mime = "image/png";

        // ---- descriptor JSON round-trip ----
        const Json descriptor = upload.toJson();
        NOVA_CHECK(descriptor.isObject());
        NOVA_CHECK(descriptor.contains("name"));
        NOVA_CHECK(descriptor.contains("tmp"));
        NOVA_CHECK(descriptor.contains("size"));
        NOVA_CHECK(descriptor.contains("mime"));
        NOVA_CHECK(descriptor.contains("error"));
        NOVA_CHECK(Live::isUpload(descriptor));
        NOVA_CHECK_FALSE(Live::isUpload(Json("photo.png")));
        NOVA_CHECK_FALSE(Live::isUpload(Json::object()));

        const Live::TemporaryUpload back = Live::TemporaryUpload::fromJson(descriptor);
        NOVA_CHECK_STR_EQ(back.name, "photo.png");
        NOVA_CHECK_STR_EQ(back.tmp, file.path());
        NOVA_CHECK_STR_EQ(back.mime, "image/png");
        NOVA_CHECK_EQ(back.size, upload.size);
        NOVA_CHECK_TRUE(back.ok());
        NOVA_CHECK_STR_EQ(back.toJson().dump(), descriptor.dump());
        NOVA_CHECK_STR_EQ(back.extension(), "png");

        // ---- validation: pass ----
        NOVA_CHECK_TRUE(Live::validateUpload(upload, "image|mimes:png|max:1024").ok);
        NOVA_CHECK_TRUE(Live::validateUpload(upload, "required|image").ok);
        NOVA_CHECK_TRUE(Live::validateUpload(upload, "").ok);
        NOVA_CHECK_TRUE(Live::validateUpload(upload, "dimensions:min_width=100,min_height=100").ok);

        // ---- validation: fail ----
        const Live::UploadValidation badMime = Live::validateUpload(upload, "mimes:jpg,gif");
        NOVA_CHECK_FALSE(badMime.ok);
        NOVA_CHECK_TRUE(badMime.has("mimes"));
        NOVA_CHECK(badMime.firstError().find("type") != std::string::npos);

        const Live::UploadValidation tooBig = Live::validateUpload(upload, "max:0");
        NOVA_CHECK_FALSE(tooBig.ok);
        NOVA_CHECK_TRUE(tooBig.has("max"));

        const Live::UploadValidation tooSmall = Live::validateUpload(upload, "min:10");
        NOVA_CHECK_FALSE(tooSmall.ok);
        NOVA_CHECK_TRUE(tooSmall.has("min"));

        const Live::UploadValidation badDims =
            Live::validateUpload(upload, "dimensions:min_width=400");
        NOVA_CHECK_FALSE(badDims.ok);
        NOVA_CHECK_TRUE(badDims.has("dimensions"));

        // text file image nahi hai
        TempFile text("nova-live-txt");
        text.write("ye text hai, image nahi");
        Live::TemporaryUpload notImage;
        notImage.name = "notes.txt";
        notImage.tmp = text.path();
        notImage.size = 23;
        const Live::UploadValidation imageFail = Live::validateUpload(notImage, "image");
        NOVA_CHECK_FALSE(imageFail.ok);
        NOVA_CHECK_TRUE(imageFail.has("image"));

        // transport ne error diya ho
        Live::TemporaryUpload broken = upload;
        broken.error = "file bahut badi hai";
        const Live::UploadValidation brokenResult = Live::validateUpload(broken, "image");
        NOVA_CHECK_FALSE(brokenResult.ok);
        NOVA_CHECK_TRUE(brokenResult.has("upload"));

        // khaali upload + required
        Live::TemporaryUpload nothing;
        NOVA_CHECK_TRUE(Live::validateUpload(nothing, "nullable").ok);
        const Live::UploadValidation requiredFail = Live::validateUpload(nothing, "required|image");
        NOVA_CHECK_FALSE(requiredFail.ok);
        NOVA_CHECK_TRUE(requiredFail.has("required"));

        // ---- store to a temp disk ----
        const std::string root = TempFile::uniquePath("nova-live-store");
        Storage::Disk disk(root);
        const std::string key = Live::store(upload, disk, "uploads");
        NOVA_CHECK(key.rfind("uploads/", 0) == 0);
        NOVA_CHECK_TRUE(disk.exists(key));
        NOVA_CHECK_STR_EQ(disk.get(key).value_or(""), png);
        NOVA_CHECK_STR_EQ(key.substr(key.size() - 4), ".png");

        // naya naam
        const std::string renamed = Live::store(upload, disk, "uploads", "cover.png");
        NOVA_CHECK(renamed.find("cover") != std::string::npos);
        NOVA_CHECK_TRUE(disk.exists(renamed));

        // ---- temporaryUrl ----
        const std::string plainUrl = Live::temporaryUrl(upload);
        NOVA_CHECK(plainUrl.find("/live/temp?path=") != std::string::npos);
        const std::string signedUrl = Live::temporaryUrl(upload, "/live/temp", "s3cr3t", 600);
        NOVA_CHECK(signedUrl.find("signature=") != std::string::npos);
        NOVA_CHECK(signedUrl.find("expires=") != std::string::npos);
        NOVA_CHECK_STR_EQ(Live::temporaryUrl(nothing), "");

        // ---- handleUploaded (UploadMixin-style) ----
        UploadComponent component;
        const Live::UploadValidation handled =
            Live::handleUploaded(component, "photo", descriptor, "image|max:1024");
        NOVA_CHECK_TRUE(handled.ok);
        NOVA_CHECK(Live::isUpload(component.get("photo")));
        NOVA_CHECK_STR_EQ(component.get("photo")["name"].asString(), "photo.png");

        const Live::UploadValidation handledFail =
            Live::handleUploaded(component, "photo", descriptor, "mimes:jpg");
        NOVA_CHECK_FALSE(handledFail.ok);
        NOVA_CHECK_TRUE(handledFail.has("mimes"));

        // ---- cleanup ----
        NOVA_CHECK_TRUE(Live::cleanup(upload));
        NOVA_CHECK_FALSE(std::filesystem::exists(file.path()));
        NOVA_CHECK_TRUE(Live::cleanup(upload));   // dobara -> bhi theek

        std::filesystem::remove_all(root);
    }

    // ========================================================
    //  2. Pagination (in-memory SQLite)
    // ========================================================
    {
        Connection db;
        db.open(":memory:");
        db.exec("CREATE TABLE posts (id INTEGER PRIMARY KEY, title TEXT)");
        for (int i = 1; i <= 25; ++i) {
            db.query("INSERT INTO posts (title) VALUES (?)",
                     {std::string("Post ") + std::to_string(i)});
        }

        Live::WithPagination pagination(10);
        NOVA_CHECK_EQ(pagination.perPage(), static_cast<std::size_t>(10));
        NOVA_CHECK_EQ(pagination.page(), static_cast<std::size_t>(1));
        NOVA_CHECK_STR_EQ(pagination.pageName(), "page");

        QueryBuilder query1 = db.table("posts").orderBy("id", "asc");
        const Live::PaginatedPage page1 = pagination.paginate(query1);
        NOVA_CHECK_EQ(page1.meta.total, static_cast<std::size_t>(25));
        NOVA_CHECK_EQ(page1.meta.lastPage, static_cast<std::size_t>(3));
        NOVA_CHECK_EQ(page1.meta.page, static_cast<std::size_t>(1));
        NOVA_CHECK_EQ(page1.meta.from, static_cast<std::size_t>(1));
        NOVA_CHECK_EQ(page1.meta.to, static_cast<std::size_t>(10));
        NOVA_CHECK_EQ(page1.rows.rowCount(), static_cast<std::size_t>(10));
        NOVA_CHECK_EQ(page1.rows.row(0).getInt("id"), 1LL);
        NOVA_CHECK_EQ(page1.rows.row(9).getInt("id"), 10LL);
        NOVA_CHECK_TRUE(page1.meta.hasPages());
        NOVA_CHECK_TRUE(page1.meta.hasMore());
        NOVA_CHECK_TRUE(page1.meta.onFirstPage());

        // ---- links() ----
        const std::string links1 = pagination.links();
        NOVA_CHECK(links1.find("<nav class=\"live-pagination\"") != std::string::npos);
        NOVA_CHECK(links1.find("wire:click=\"setPage(2)\"") != std::string::npos);
        NOVA_CHECK(links1.find("aria-current=\"page\"") != std::string::npos);
        NOVA_CHECK(links1.find("is-disabled") != std::string::npos);   // prev disabled
        NOVA_CHECK(links1.find("</nav>") != std::string::npos);

        // ---- page 2 ----
        pagination.setPage(2);
        QueryBuilder query2 = db.table("posts").orderBy("id", "asc");
        const Live::PaginatedPage page2 = pagination.paginate(query2);
        NOVA_CHECK_EQ(page2.meta.page, static_cast<std::size_t>(2));
        NOVA_CHECK_EQ(page2.meta.from, static_cast<std::size_t>(11));
        NOVA_CHECK_EQ(page2.meta.to, static_cast<std::size_t>(20));
        NOVA_CHECK_EQ(page2.rows.row(0).getInt("id"), 11LL);

        // ---- last page (5 rows) ----
        pagination.setPage(3);
        QueryBuilder query3 = db.table("posts").orderBy("id", "asc");
        const Live::PaginatedPage page3 = pagination.paginate(query3);
        NOVA_CHECK_EQ(page3.rows.rowCount(), static_cast<std::size_t>(5));
        NOVA_CHECK_EQ(page3.meta.from, static_cast<std::size_t>(21));
        NOVA_CHECK_EQ(page3.meta.to, static_cast<std::size_t>(25));
        NOVA_CHECK_TRUE(page3.meta.onLastPage());
        NOVA_CHECK_FALSE(page3.meta.hasMore());

        const std::string links3 = pagination.links();
        NOVA_CHECK(links3.find("wire:click=\"setPage(2)\"") != std::string::npos);
        NOVA_CHECK(links3.find("live-page-next is-disabled") != std::string::npos);

        // ---- clamping ----
        pagination.setPage(99);
        QueryBuilder query4 = db.table("posts").orderBy("id", "asc");
        const Live::PaginatedPage page4 = pagination.paginate(query4);
        NOVA_CHECK_EQ(page4.meta.page, static_cast<std::size_t>(3));

        pagination.setPage(0);
        NOVA_CHECK_EQ(pagination.page(), static_cast<std::size_t>(1));

        // ---- resetPage + perPage ----
        pagination.setPage(2);
        pagination.resetPage();
        NOVA_CHECK_EQ(pagination.page(), static_cast<std::size_t>(1));

        pagination.perPage(5);
        QueryBuilder query5 = db.table("posts").orderBy("id", "asc");
        const Live::PaginatedPage page5 = pagination.paginate(query5);
        NOVA_CHECK_EQ(page5.meta.lastPage, static_cast<std::size_t>(5));
        NOVA_CHECK_EQ(page5.rows.rowCount(), static_cast<std::size_t>(5));

        // ---- where ke saath (total filter ke baad ka) ----
        Live::WithPagination filtered(10);
        QueryBuilder query6 = db.table("posts").where("id", "<=", 7);
        const Live::PaginatedPage page6 = filtered.paginate(query6);
        NOVA_CHECK_EQ(page6.meta.total, static_cast<std::size_t>(7));
        NOVA_CHECK_EQ(page6.meta.lastPage, static_cast<std::size_t>(1));
        NOVA_CHECK_EQ(filtered.links(), std::string());   // ek hi page -> koi link nahi

        // ---- khaali table ----
        db.exec("CREATE TABLE empty_posts (id INTEGER PRIMARY KEY, title TEXT)");
        Live::WithPagination emptyPagination(10);
        QueryBuilder query7 = db.table("empty_posts");
        const Live::PaginatedPage page7 = emptyPagination.paginate(query7);
        NOVA_CHECK_EQ(page7.meta.total, static_cast<std::size_t>(0));
        NOVA_CHECK_EQ(page7.meta.lastPage, static_cast<std::size_t>(1));
        NOVA_CHECK_EQ(page7.meta.from, static_cast<std::size_t>(0));
        NOVA_CHECK_EQ(page7.meta.to, static_cast<std::size_t>(0));
        NOVA_CHECK_TRUE(page7.empty());

        // ---- meta JSON ----
        const Json metaJson = page1.meta.toJson();
        NOVA_CHECK_EQ(metaJson["total"].toInt(), 25);
        NOVA_CHECK_EQ(metaJson["lastPage"].toInt(), 3);

        // ---- action ka naam badalna ----
        Live::WithPagination custom(10);
        custom.action("gotoPage");
        QueryBuilder query8 = db.table("posts").orderBy("id", "asc");
        custom.paginate(query8);
        NOVA_CHECK(custom.links().find("wire:click=\"gotoPage(2)\"") != std::string::npos);
        NOVA_CHECK(custom.links("jumpTo").find("wire:click=\"jumpTo(2)\"") != std::string::npos);
    }

    // ========================================================
    //  3. URL / query-string sync
    // ========================================================
    {
        SearchComponent component;
        component.mount();

        NOVA_CHECK_EQ(Live::UrlBindings::boundProperties(component).size(), static_cast<std::size_t>(2));
        NOVA_CHECK_STR_EQ(Live::historyMode(component), "replace");
        NOVA_CHECK_STR_EQ(Live::UrlBindings::historyModeName(Live::UrlBindings::HistoryMode::Push), "push");

        // ---- applyQueryString ----
        const Http::Request request = Http::Request::create("GET", "/x?q=hello&page=2");
        Live::applyQueryString(component, request);
        NOVA_CHECK_STR_EQ(component.get("search").asString(), "hello");
        NOVA_CHECK_EQ(component.pagination.page(), static_cast<std::size_t>(2));

        // ---- queryString (default skip, keepDefault include, stable order) ----
        const std::string qs = Live::queryString(component);
        NOVA_CHECK_STR_EQ(qs, "?q=hello&sort=id&page=2");

        // default par wapas -> "q" skip
        component.set("search", "");
        component.pagination.resetPage();
        NOVA_CHECK_STR_EQ(Live::queryString(component), "?sort=id");

        // URL encoding
        component.set("search", "a b");
        const std::string encoded = Live::queryString(component);
        NOVA_CHECK(encoded.find("q=a") != std::string::npos);
        NOVA_CHECK(encoded.find(" b") == std::string::npos);

        // koi query param na ho -> kuch nahi badalta
        SearchComponent fresh;
        fresh.mount();
        const Http::Request noQuery = Http::Request::create("GET", "/x");
        Live::applyQueryString(fresh, noQuery);
        NOVA_CHECK_STR_EQ(fresh.get("search").asString(), "");
        NOVA_CHECK_STR_EQ(Live::queryString(fresh), "?sort=id");

        // history mode metadata
        Live::UrlBindings::setHistoryMode(fresh, Live::UrlBindings::HistoryMode::Push);
        NOVA_CHECK_STR_EQ(Live::historyMode(fresh), "push");
        const Json meta = Live::UrlBindings::meta(fresh);
        NOVA_CHECK_STR_EQ(meta["mode"].asString(), "push");
        NOVA_CHECK_STR_EQ(meta["query"].asString(), "?sort=id");

        // bind ke baad clear
        Live::UrlBindings::clear(fresh);
        NOVA_CHECK_EQ(Live::UrlBindings::boundProperties(fresh).size(), static_cast<std::size_t>(0));
        NOVA_CHECK_STR_EQ(Live::queryString(fresh), "");
        Live::UrlBindings::clear(component);
    }

    // ========================================================
    //  4. Lazy components
    // ========================================================
    {
        LazyComponent component;
        const std::string markup = Live::renderLazy(component);
        NOVA_CHECK(Live::isLazyMarkup(markup));
        NOVA_CHECK(markup.find("wire:init=\"__liveLoad\"") != std::string::npos);
        NOVA_CHECK(markup.find("wire:id=\"" + component.id() + "\"") != std::string::npos);
        NOVA_CHECK(markup.find("wire:name=\"") != std::string::npos);
        NOVA_CHECK(markup.find("wire:snapshot=\"") != std::string::npos);
        NOVA_CHECK(markup.find("class=\"live-placeholder\"") != std::string::npos);
        NOVA_CHECK(markup.find("data-lazy-delay") == std::string::npos);

        // snapshot attribute escape ho kar andar hai
        NOVA_CHECK(markup.find("&quot;") != std::string::npos);
        NOVA_CHECK(markup.find("wire:snapshot=\"{\"") == std::string::npos);

        Live::LazyOptions options;
        options.placeholderHtml = "<div class=\"mine\">Ruko...</div>";
        options.delayMs = 500;
        const std::string delayed = Live::renderLazy(component, options);
        NOVA_CHECK(delayed.find("data-lazy-delay=\"500\"") != std::string::npos);
        NOVA_CHECK(delayed.find("Ruko...") != std::string::npos);

        // ---- __liveLoad action asli html lautata hai ----
        LiveTest lazyTest = LiveTest::test([] { return std::make_unique<LazyComponent>(); });
        lazyTest.assertSee("live-placeholder");
        lazyTest.call("__liveLoad").assertSee("Asli content");
        // action ka return = lazyLoadedHtml() = renderComponentHtml() — aur
        // documented wire shape ke mutabiq wo wrapper <div wire:id=..> ke
        // saath aata hai (docs/live-core.md), sirf andar ka html nahi.
        lazyTest.render();
        const std::string lazyReturn = lazyTest.lastReturn().asString();
        NOVA_CHECK(lazyReturn.find("<div class=\"real\">Asli content</div>") != std::string::npos);
        NOVA_CHECK(lazyReturn.rfind("<div wire:id=\"", 0) == 0);
        lazyTest.assertSnapshotValid();

        // ---- registerLazyLoadAction ----
        LiveTest plainTest = LiveTest::test([] { return std::make_unique<PlainLazyComponent>(); });
        // registerLazyLoadAction ka __liveLoad bhi renderComponentHtml() lautata
        // hai -> wire wrapper ke saath.
        plainTest.call("__liveLoad").render();
        const std::string plainReturn = plainTest.lastReturn().asString();
        NOVA_CHECK(plainReturn.find("<p>asli</p>") != std::string::npos);
        NOVA_CHECK(plainReturn.rfind("<div wire:id=\"", 0) == 0);
    }

    // ========================================================
    //  5. Authorize
    // ========================================================
    {
        Live::Authorize::clear();
        NOVA_CHECK_FALSE(Live::Authorize::has("can-edit"));
        NOVA_CHECK_FALSE(Live::Authorize::allows("can-edit"));   // default deny

        Live::Authorize::add("can-edit", [](const Json& context) {
            return context.isNumber() && context.toInt() == 1;
        });
        NOVA_CHECK_TRUE(Live::Authorize::has("can-edit"));
        NOVA_CHECK_TRUE(Live::Authorize::allows("can-edit", Json(1)));
        NOVA_CHECK_FALSE(Live::Authorize::allows("can-edit", Json(2)));
        NOVA_CHECK_FALSE(Live::Authorize::allows("can-edit"));    // null context -> deny
        NOVA_CHECK_TRUE(Live::Authorize::denies("can-edit", Json(2)));
        NOVA_CHECK_EQ(Live::Authorize::names().size(), static_cast<std::size_t>(1));

        // gate jo exception phenke -> deny
        Live::Authorize::add("boom", [](const Json&) -> bool {
            throw std::runtime_error("gate phat gaya");
        });
        NOVA_CHECK_FALSE(Live::Authorize::allows("boom"));

        // ---- 403 payload ----
        const Json forbidden = Live::Authorize::forbidden("Nahi ho sakta");
        NOVA_CHECK_EQ(forbidden["status"].toInt(), 403);
        NOVA_CHECK_STR_EQ(forbidden["error"].asString(), "Forbidden");
        NOVA_CHECK_FALSE(forbidden["ok"].toBool());
        NOVA_CHECK_STR_EQ(forbidden["message"].asString(), "Nahi ho sakta");
        NOVA_CHECK_TRUE(forbidden["errors"].contains("authorization"));

        // ---- effects par 403 ----
        Json effects = Json::object();
        NOVA_CHECK_FALSE(Live::Authorize::isForbidden(effects));
        Live::Authorize::applyForbidden(effects, "Bilkul nahi");
        NOVA_CHECK_TRUE(Live::Authorize::isForbidden(effects));
        NOVA_CHECK_EQ(effects["status"].toInt(), 403);
        NOVA_CHECK_TRUE(effects["forbidden"].toBool());

        // ---- component-side: allow ----
        Live::Authorize::add("can-delete", [](const Json& context) {
            return context.isNumber() && context.toInt() == 7;
        });
        LiveTest allowed = LiveTest::test([] { return std::make_unique<PostComponent>(); });
        allowed.set("post", 7).call("delete").assertReturned(0, Json("deleted"));
        NOVA_CHECK_FALSE(Live::Authorize::isForbidden(allowed.effects()));

        // ---- component-side: deny ----
        LiveTest blocked = LiveTest::test([] { return std::make_unique<PostComponent>(); });
        blocked.set("post", 8).call("delete").assertForbidden();
        NOVA_CHECK_TRUE(Live::Authorize::isForbidden(blocked.effects()));

        // ---- canSee / deny ----
        PostComponent visible;
        NOVA_CHECK_FALSE(Live::canSee(visible));   // koi "see" gate nahi -> deny
        Live::Authorize::add("see", [](const Json&) { return true; });
        NOVA_CHECK_TRUE(Live::canSee(visible));
        Live::Authorize::remove("see");
        NOVA_CHECK_FALSE(Live::canSee(visible));

        Live::Authorize::add("see:" + visible.name(), [](const Json&) { return true; });
        NOVA_CHECK_TRUE(Live::canSee(visible));
        Live::Authorize::remove("see:" + visible.name());

        NOVA_CHECK_FALSE(Live::denied(visible));
        Live::deny(visible, "Aapko ye nahi dikhega");
        NOVA_CHECK_TRUE(Live::denied(visible));
        NOVA_CHECK_STR_EQ(Live::denialMessage(visible), "Aapko ye nahi dikhega");
        Live::clearDenial(visible);
        NOVA_CHECK_FALSE(Live::denied(visible));

        // component ke andar authorize()
        PostComponent local;
        local.set("post", 7);
        NOVA_CHECK_TRUE(Live::authorize(local, "can-delete", local.get("post")));
        local.set("post", 9);
        NOVA_CHECK_FALSE(Live::authorize(local, "can-delete", local.get("post")));

        Live::Authorize::clear();
        NOVA_CHECK_FALSE(Live::Authorize::has("can-delete"));
    }

    // ========================================================
    //  6. LiveTest
    // ========================================================
    {
        LiveTest test = LiveTest::test([] { return std::make_unique<CounterComponent>(); });

        // ---- set + call + assertSet ----
        test.set("count", 5).call("increment");
        test.assertSet("count", Json(6));
        test.assertSee("Count: 6");
        test.assertDontSee("Count: 7");
        test.assertDispatched("counter:changed");
        test.assertDispatched("counter:changed", Json(6));
        test.assertNotDispatched("kuch:aur");
        test.assertReturned(0, Json(6));
        NOVA_CHECK_EQ(test.returnCount(), static_cast<std::size_t>(1));
        NOVA_CHECK_EQ(test.lastReturn().toInt(), 6);
        test.assertNoErrors();
        test.assertOk();
        test.assertNoRedirect();
        test.assertSnapshotValid();

        // ---- chain (naya request usi snapshot se) ----
        test.call("increment").assertSet("count", Json(7)).assertSee("Count: 7");

        // ---- errors ----
        test.call("fail").assertHasErrors("email");
        test.assertHasErrors();

        // ---- redirect ----
        test.call("go").assertRedirect("/done");

        // ---- locked property ----
        LiveTest locked = LiveTest::test([] { return std::make_unique<CounterComponent>(); });
        locked.lock("id").set("id", 99).call("increment");
        locked.assertPropertyLocked("id");
        NOVA_CHECK_TRUE(locked.wasBlocked());
        NOVA_CHECK_EQ(locked.data()["id"].toInt(), 0);
        locked.assertSet("count", Json(1));

        // ---- html() / render() / snapshot ----
        LiveTest fresh = LiveTest::test([] { return std::make_unique<CounterComponent>(); });
        fresh.render();
        // effects.html bhi wire wrapper ke saath aata hai (client root element
        // wahi se patch karta hai — docs/live-client.md), andar ka html wahi.
        NOVA_CHECK(fresh.html().rfind("<div wire:id=\"", 0) == 0);
        NOVA_CHECK(fresh.html().find("<div>Count: 0</div>") != std::string::npos);
        NOVA_CHECK(fresh.snapshot().contains("memo"));
        NOVA_CHECK(fresh.snapshot().contains("data"));
        NOVA_CHECK(fresh.hasProperty("count"));
        NOVA_CHECK_FALSE(fresh.hasProperty("nope"));

        // ---- fail par TestFailure (saaf message) ----
        LiveTest failing = LiveTest::test([] { return std::make_unique<CounterComponent>(); });
        failing.set("count", 1).call("increment");
        NOVA_CHECK_THROWS(failing.assertSet("count", Json(99)));
        NOVA_CHECK_THROWS(failing.assertSee("aisa kuch nahi"));
        NOVA_CHECK_THROWS(failing.assertDispatched("kabhi:nahi"));
        NOVA_CHECK_THROWS(failing.assertHasErrors("email"));
        NOVA_CHECK_THROWS(failing.assertRedirect("/kahin"));
        NOVA_CHECK_THROWS(failing.assertPropertyLocked("count"));
        NOVA_CHECK_THROWS(failing.assertReturned(0, Json(123)));
        NOVA_CHECK_THROWS(failing.assertForbidden());

        std::string message;
        try {
            failing.assertSet("count", Json(99));
        } catch (const Live::TestFailure& error) {
            message = error.what();
        }
        NOVA_CHECK(message.find("assertSet") != std::string::npos);
        NOVA_CHECK(message.find("99") != std::string::npos);
    }
}
NOVA_TEST_END();

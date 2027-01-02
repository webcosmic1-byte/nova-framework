// ============================================================
//  examples/live_posts.cpp — nova::Live extras ka chalta hua example
//
//  Build:  cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
//          cmake --build build --target example_live_posts
//  Run:    ./build/example_live_posts
//
//  Dikhaata hai:
//    - WithPagination + links() (in-memory SQLite)
//    - URL/query-string sync (?q=...&page=2)
//    - file upload (TemporaryUpload -> validate -> store -> cleanup)
//    - LiveTest se component ke assertions
// ============================================================

#include <nova/Database.hpp>
#include <nova/File/TempFile.hpp>
#include <nova/Http/Request.hpp>
#include <nova/Live/Authorize.hpp>
#include <nova/Live/Pagination.hpp>
#include <nova/Live/Testing.hpp>
#include <nova/Live/Upload.hpp>
#include <nova/Live/Url.hpp>
#include <nova/Storage/Disk.hpp>

#include <cstdint>
#include <filesystem>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

namespace {

// ============================================================
//  PostsComponent — search + pagination + photo upload
// ============================================================
class PostsComponent : public nova::Live::Component {
public:
    nova::Live::WithPagination pagination{5};   // 5 posts per page
    nova::Connection* db = nullptr;

    PostsComponent()
    {
        addProperty("search", nova::Json(""));
        addProperty("page", nova::Json(1));
        addProperty("photo", nova::Json());

        addAction("setPage", [this](const std::vector<nova::Json>& params) {
            pagination.setPage(params.empty() ? 1 : params[0].toInt());
            set("page", nova::Json(static_cast<long long>(pagination.page())));
            return nova::Json(static_cast<long long>(pagination.page()));
        });

        addAction("search", [this](const std::vector<nova::Json>& params) {
            if (!params.empty()) set("search", params[0]);
            pagination.resetPage();
            return nova::Json(get("search"));
        });

        addAction("uploadPhoto", [this](const std::vector<nova::Json>&) {
            // transport ne "photo" property me descriptor JSON set kar diya hai
            const nova::Live::UploadValidation result =
                nova::Live::handleUploaded(*this, "photo", get("photo"), "image|mimes:png|max:2048");
            if (!result.ok) {
                addError("photo", result.firstError());
                return nova::Json(false);
            }
            return nova::Json(true);
        });
    }

    void mount() override
    {
        // ?q=... -> search, ?page=2 -> pagination
        nova::Live::UrlBindings::bind(*this, "search", "q");
        nova::Live::UrlBindings::bindPage(*this, pagination, "page");
    }

    // search ke hisaab se query banao
    nova::QueryBuilder query()
    {
        nova::QueryBuilder builder = db->table("posts").orderBy("id", "asc");
        const std::string term = get("search").asString();
        if (!term.empty()) builder.where("title", "LIKE", "%" + term + "%");
        return builder;
    }

    std::string render() override
    {
        if (db == nullptr) return "<div>db nahi juda</div>";

        nova::QueryBuilder builder = query();
        const nova::Live::PaginatedPage page = pagination.paginate(builder);

        std::string html = "<div class=\"posts\">";
        html += "<input wire:model=\"search\" value=\"" + get("search").asString() + "\">";
        html += "<ul>";
        for (std::size_t i = 0; i < page.rows.rowCount(); ++i) {
            html += "<li>" + page.rows.row(i).getString("title") + "</li>";
        }
        html += "</ul>";
        html += "<p>" + std::to_string(page.meta.from) + "-" + std::to_string(page.meta.to) +
                " / " + std::to_string(page.meta.total) + "</p>";
        html += pagination.links();
        html += "</div>";
        return html;
    }
};

// factory ko db chahiye — example me ek hi connection hai
nova::Connection* gDb = nullptr;

std::unique_ptr<nova::Live::Component> makePosts()
{
    std::unique_ptr<PostsComponent> component = std::make_unique<PostsComponent>();
    component->db = gDb;
    return component;
}

// chhota PNG (magic + IHDR)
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

} // namespace

int main()
{
    // ---- 1. database + 12 posts ----
    nova::Connection db;
    db.open(":memory:");
    db.exec("CREATE TABLE posts (id INTEGER PRIMARY KEY, title TEXT)");
    for (int i = 1; i <= 12; ++i) {
        db.query("INSERT INTO posts (title) VALUES (?)",
                 {std::string("Post ") + std::to_string(i)});
    }
    gDb = &db;

    // ---- 2. query string se component bharna ----
    PostsComponent component;
    component.db = &db;
    component.mount();

    const nova::Http::Request request =
        nova::Http::Request::create("GET", "/posts?q=Post&page=2");
    nova::Live::applyQueryString(component, request);
    std::cout << "1) query string: " << nova::Live::queryString(component) << "\n";
    std::cout << "   search=\"" << component.get("search").asString() << "\", page="
              << component.pagination.page() << "\n";

    // ---- 3. render: page ke rows + links ----
    const std::string html = component.render();
    std::cout << "\n2) render (" << html.size() << " bytes):\n" << html << "\n";
    std::cout << "   meta: total=" << component.pagination.meta().total
              << " page=" << component.pagination.meta().page << "/"
              << component.pagination.meta().lastPage << "\n";

    // ---- 4. file upload: descriptor -> validate -> store ----
    nova::TempFile tempFile("nova-live-example");
    tempFile.write(makePng(640, 480));

    nova::Live::TemporaryUpload upload;
    upload.name = "cover.png";
    upload.tmp = tempFile.path();
    upload.size = static_cast<std::int64_t>(tempFile.size());
    upload.mime = "image/png";

    const nova::Live::UploadValidation checked =
        nova::Live::validateUpload(upload, "image|mimes:png|max:2048|dimensions:min_width=100");
    std::cout << "\n3) upload validate: " << (checked.ok ? "theek" : checked.firstError()) << "\n";

    const std::string root = nova::TempFile::uniquePath("nova-live-example-disk");
    nova::Storage::Disk disk(root);
    const std::string key = nova::Live::store(upload, disk, "uploads");
    std::cout << "   store -> " << key << " (disk par hai: " << (disk.exists(key) ? "haan" : "nahi")
              << ")\n";
    std::cout << "   temp url: " << nova::Live::temporaryUrl(upload, "/live/temp", "example-secret")
              << "\n";
    nova::Live::cleanup(upload);
    std::cout << "   cleanup ke baad temp file: "
              << (std::filesystem::exists(tempFile.path()) ? "abhi bhi hai" : "hat gayi") << "\n";
    std::filesystem::remove_all(root);

    // ---- 5. LiveTest se assertions (handleUpdate wale asli raste se) ----
    nova::Live::LiveTest test = nova::Live::LiveTest::test(makePosts);
    test.call("search", nova::Json("Post 1"))
        .assertSet("search", nova::Json("Post 1"))
        .assertSee("Post 1")
        .assertDontSee("Post 9");
    test.call("setPage", nova::Json(2)).assertSet("page", nova::Json(2));
    test.assertSnapshotValid();
    std::cout << "\n4) LiveTest assertions: sab pass\n";
    std::cout << "   snapshot data: " << test.data().dump() << "\n";

    // ---- 6. upload ko component ke andar chalana ----
    nova::TempFile second("nova-live-example2");
    second.write(makePng(320, 240));
    nova::Live::TemporaryUpload secondUpload;
    secondUpload.name = "photo.png";
    secondUpload.tmp = second.path();
    secondUpload.size = static_cast<std::int64_t>(second.size());
    secondUpload.mime = "image/png";

    nova::Live::LiveTest uploadTest = nova::Live::LiveTest::test(makePosts);
    uploadTest.set("photo", secondUpload.toJson())
        .call("uploadPhoto")
        .assertReturned(0, nova::Json(true))
        .assertNoErrors();
    std::cout << "\n5) component ke andar upload: theek\n";

    // galat type ka upload -> error
    nova::TempFile badFile("nova-live-example3");
    badFile.write("ye text hai");
    nova::Live::TemporaryUpload badUpload;
    badUpload.name = "notes.txt";
    badUpload.tmp = badFile.path();
    badUpload.size = 11;
    badUpload.mime = "text/plain";

    nova::Live::LiveTest badTest = nova::Live::LiveTest::test(makePosts);
    badTest.set("photo", badUpload.toJson())
        .call("uploadPhoto")
        .assertReturned(0, nova::Json(false))
        .assertHasErrors("photo");
    std::cout << "   galat file par error: " << badTest.effects()["errors"].dump() << "\n";

    std::cout << "\nsab theek\n";
    return 0;
}

#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include <nova/Http/Request.hpp>
#include <nova/Http/Response.hpp>
#include <nova/Json/Json.hpp>

namespace nova {
namespace Api {

// ============================================================
//  nova::Api::Paginator — page/per_page request se pagination
//
//  Usage:
//      auto p = nova::Api::Paginator::fromRequest(req, users);   // GET /users?page=2&per_page=20
//      res = p.response();
//      // 200 {"success":true,"data":[...],
//      //      "meta":{"total":..,"page":..,"perPage":..,"lastPage":..,"from":..,"to":..},
//      //      "links":{"self":"..","first":"..","last":"..","prev":"..","next":".."}}
//
//  Bounds: page < 1 -> 1, perPage default 15, max 100, page > lastPage -> lastPage.
// ============================================================
class Paginator {
public:
    static constexpr std::size_t kDefaultPerPage = 15;
    static constexpr std::size_t kMaxPerPage = 100;

    Paginator() = default;
    Paginator(std::vector<Json> items, std::size_t total, std::size_t page, std::size_t perPage,
              std::string basePath = "");

    // poora collection do -> khud slice kar dega (total = all.size())
    static Paginator fromRequest(const Http::Request& request, const std::vector<Json>& all,
                                 std::size_t defaultPerPage = kDefaultPerPage,
                                 std::size_t maxPerPage = kMaxPerPage);
    static Paginator fromRequest(const Http::Request& request, const Json& all,
                                 std::size_t defaultPerPage = kDefaultPerPage,
                                 std::size_t maxPerPage = kMaxPerPage);

    // page/per_page ko bounds me laao (public, test ke liye bhi)
    static std::size_t clampPage(const std::string& raw, std::size_t total, std::size_t perPage);
    static std::size_t clampPerPage(const std::string& raw, std::size_t defaultPerPage,
                                    std::size_t maxPerPage);

    std::size_t total() const { return total_; }
    std::size_t page() const { return page_; }
    std::size_t perPage() const { return perPage_; }
    std::size_t lastPage() const;
    std::size_t from() const;            // pehla item number (1-based), 0 = khali
    std::size_t to() const;              // aakhri item number
    bool hasMore() const { return page_ < lastPage(); }
    const std::vector<Json>& items() const { return items_; }

    Json data() const;
    Json meta() const;
    Json links() const;
    Json toJson() const;                 // {success, data, meta, links}
    Http::Response response() const;

private:
    std::vector<Json> items_;
    std::size_t total_ = 0;
    std::size_t page_ = 1;
    std::size_t perPage_ = kDefaultPerPage;
    std::string basePath_;
};

// chhota helper: request se page/per_page nikaalo
std::size_t requestPage(const Http::Request& request);
std::size_t requestPerPage(const Http::Request& request, std::size_t defaultPerPage = 15,
                           std::size_t maxPerPage = 100);

} // namespace Api
} // namespace nova

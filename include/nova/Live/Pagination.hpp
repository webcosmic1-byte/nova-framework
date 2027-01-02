#pragma once

// ============================================================
//  nova::Live::Pagination — WithPagination + links()
//
//  Inheritance nahi, composition: component ek member rakhta hai.
//
//      class PostsComponent : public nova::Live::Component {
//      public:
//          nova::Live::WithPagination pagination{10};   // per page 10
//
//          void mount() override {
//              addAction("setPage", [this](const std::vector<nova::Json>& p) {
//                  pagination.setPage(p.empty() ? 1 : p[0].toInt());
//                  return nova::Json();          // ya page ka data
//              });
//          }
//          std::string render() override {
//              auto page = pagination.paginate(db.table("posts").orderBy("id", "desc"));
//              ... page.rows (nova::ResultSet), page.meta (total/lastPage/from/to)
//              return ... + pagination.links();
//          }
//      };
//
//  links() HTML me har link `wire:click="setPage(2)"` carry karta hai —
//  client wahi action bhejta hai jo component ne register kiya hai.
// ============================================================

#include <nova/Database/QueryBuilder.hpp>
#include <nova/Database/ResultSet.hpp>
#include <nova/Json/Json.hpp>

#include <cstddef>
#include <string>

namespace nova {
namespace Live {

// ============================================================
//  PaginationMeta — ek page ki metadata
// ============================================================
struct PaginationMeta {
    std::size_t total = 0;      // saare rows
    std::size_t page = 1;       // abhi ka page (1-based)
    std::size_t perPage = 10;
    std::size_t lastPage = 1;
    std::size_t from = 0;       // is page par pehli row ka number (0 = koi row nahi)
    std::size_t to = 0;         // is page par aakhri row ka number

    bool hasPages() const { return lastPage > 1; }
    bool hasMore() const { return page < lastPage; }
    bool onFirstPage() const { return page <= 1; }
    bool onLastPage() const { return page >= lastPage; }
    Json toJson() const;
};

// ============================================================
//  PaginatedPage — paginate() ka result
// ============================================================
struct PaginatedPage {
    nova::ResultSet rows;
    PaginationMeta meta;

    std::size_t count() const { return rows.rowCount(); }
    bool empty() const { return rows.empty(); }
};

// ============================================================
//  WithPagination
// ============================================================
class WithPagination {
public:
    explicit WithPagination(std::size_t perPage = 10, const std::string& pageName = "page");

    // ---- page ----
    void setPage(int page);                 // 1 se chhota -> 1
    std::size_t page() const { return page_; }
    void resetPage() { page_ = 1; }

    // ---- per page ----
    WithPagination& perPage(std::size_t rows);   // 0 -> 1
    std::size_t perPage() const { return perPage_; }

    // ---- naam ----
    const std::string& pageName() const { return pageName_; }
    WithPagination& pageName(const std::string& name);
    WithPagination& action(const std::string& actionName);   // links() me wire:click ka naam
    const std::string& actionName() const { return action_; }

    // ---- kaam ----
    // count() pehle chalta hai (limit/offset ignore karta hai), phir
    // limit + offset laga kar rows aati hain.
    PaginatedPage paginate(nova::QueryBuilder& query);

    // ---- html ----
    std::string links() const;
    std::string links(const std::string& actionName) const;

    // ---- state ----
    const PaginationMeta& meta() const { return meta_; }
    bool hasPages() const { return meta_.lastPage > 1; }

private:
    std::string linkFor(std::size_t page, const std::string& label,
                        const std::string& extraClass) const;

    std::size_t perPage_ = 10;
    std::size_t page_ = 1;
    std::string pageName_ = "page";
    std::string action_ = "setPage";
    PaginationMeta meta_;
};

} // namespace Live
} // namespace nova

// ============================================================
//  src/Live/Pagination.cpp — WithPagination + links() HTML
// ============================================================

#include <nova/Live/Pagination.hpp>

#include <algorithm>
#include <sstream>
#include <vector>

namespace nova {
namespace Live {

Json PaginationMeta::toJson() const
{
    Json out = Json::object();
    out["total"] = static_cast<long long>(total);
    out["page"] = static_cast<long long>(page);
    out["perPage"] = static_cast<long long>(perPage);
    out["lastPage"] = static_cast<long long>(lastPage);
    out["from"] = static_cast<long long>(from);
    out["to"] = static_cast<long long>(to);
    return out;
}

WithPagination::WithPagination(std::size_t perPage, const std::string& pageName)
    : perPage_(perPage == 0 ? 1 : perPage), pageName_(pageName.empty() ? "page" : pageName)
{
    meta_.perPage = perPage_;
}

void WithPagination::setPage(int page)
{
    page_ = page < 1 ? 1 : static_cast<std::size_t>(page);
}

WithPagination& WithPagination::perPage(std::size_t rows)
{
    perPage_ = rows == 0 ? 1 : rows;
    return *this;
}

WithPagination& WithPagination::pageName(const std::string& name)
{
    if (!name.empty()) pageName_ = name;
    return *this;
}

WithPagination& WithPagination::action(const std::string& actionName)
{
    if (!actionName.empty()) action_ = actionName;
    return *this;
}

PaginatedPage WithPagination::paginate(nova::QueryBuilder& query)
{
    PaginatedPage out;

    // total pehle: count() limit/offset ko ignore karta hai (QueryBuilder dekho)
    const long long totalRows = query.count();
    out.meta.total = totalRows > 0 ? static_cast<std::size_t>(totalRows) : 0;
    out.meta.perPage = perPage_;
    out.meta.lastPage = out.meta.total == 0
                            ? 1
                            : (out.meta.total + out.meta.perPage - 1) / out.meta.perPage;

    // page ko range me baandho
    if (page_ < 1) page_ = 1;
    if (page_ > out.meta.lastPage) page_ = out.meta.lastPage;
    out.meta.page = page_;

    const std::size_t offset = (page_ - 1) * perPage_;
    out.rows = query.limit(perPage_).offset(offset).get();

    const std::size_t got = out.rows.rowCount();
    out.meta.from = got == 0 ? 0 : offset + 1;
    out.meta.to = got == 0 ? 0 : offset + got;

    meta_ = out.meta;
    return out;
}

std::string WithPagination::linkFor(std::size_t page, const std::string& label,
                                    const std::string& extraClass) const
{
    std::ostringstream html;
    html << "<a href=\"#\" class=\"live-page" << extraClass << "\" wire:click=\""
         << action_ << "(" << page << ")\">" << label << "</a>";
    return html.str();
}

std::string WithPagination::links() const
{
    return links(action_);
}

std::string WithPagination::links(const std::string& actionName) const
{
    if (!actionName.empty() && actionName != action_) {
        // action ke naam se link banao (const method hai, isliye copy par)
        WithPagination copy = *this;
        copy.action_ = actionName;
        return copy.links();
    }

    const PaginationMeta& m = meta_;
    if (m.lastPage <= 1) return std::string();   // ek hi page -> kuch dikhane ki zaroorat nahi

    std::ostringstream html;
    html << "<nav class=\"live-pagination\" role=\"navigation\" aria-label=\"Pagination\">";

    // ---- previous ----
    if (m.page > 1) {
        html << linkFor(m.page - 1, "&laquo; Previous", " live-page-prev");
    } else {
        html << "<span class=\"live-page live-page-prev is-disabled\" aria-disabled=\"true\">"
             << "&laquo; Previous</span>";
    }

    // ---- numbered window (1, current ke aas-paas, last; beech me ellipsis) ----
    std::vector<std::size_t> shown;
    shown.push_back(1);
    for (std::size_t p = 2; p < m.lastPage; ++p) {
        if (p + 1 >= m.page && p <= m.page + 1) shown.push_back(p);
    }
    if (m.lastPage > 1) shown.push_back(m.lastPage);
    std::sort(shown.begin(), shown.end());
    shown.erase(std::unique(shown.begin(), shown.end()), shown.end());

    std::size_t previous = 0;
    for (std::size_t p : shown) {
        if (previous != 0 && p > previous + 1) {
            html << "<span class=\"live-page-ellipsis\">&hellip;</span>";
        }
        if (p == m.page) {
            html << "<span class=\"live-page is-active\" aria-current=\"page\">" << p << "</span>";
        } else {
            html << linkFor(p, std::to_string(p), std::string());
        }
        previous = p;
    }

    // ---- next ----
    if (m.page < m.lastPage) {
        html << linkFor(m.page + 1, "Next &raquo;", " live-page-next");
    } else {
        html << "<span class=\"live-page live-page-next is-disabled\" aria-disabled=\"true\">"
             << "Next &raquo;</span>";
    }

    html << "</nav>";
    return html.str();
}

} // namespace Live
} // namespace nova

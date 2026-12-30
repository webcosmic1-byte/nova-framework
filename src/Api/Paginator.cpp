// ============================================================
//  nova::Api::Paginator — pagination helpers (implementation)
// ============================================================

#include <nova/Api/Paginator.hpp>

#include <algorithm>

namespace nova {
namespace Api {

namespace {

// "20" -> 20 ; khali / galat / negative -> 0 (caller default lagata hai)
std::size_t parseCount(const std::string& text)
{
    if (text.empty() || text.size() > 9) return 0;
    std::size_t value = 0;
    for (char ch : text) {
        if (ch < '0' || ch > '9') return 0;
        value = value * 10 + static_cast<std::size_t>(ch - '0');
    }
    return value;
}

} // namespace

std::size_t requestPage(const Http::Request& request)
{
    const std::size_t page = parseCount(request.queryParam("page"));
    return page == 0 ? 1 : page;
}

std::size_t requestPerPage(const Http::Request& request, std::size_t defaultPerPage,
                           std::size_t maxPerPage)
{
    std::size_t perPage = parseCount(request.queryParam("per_page"));
    if (perPage == 0) perPage = defaultPerPage;
    if (maxPerPage > 0 && perPage > maxPerPage) perPage = maxPerPage;
    return perPage;
}

std::size_t Paginator::clampPerPage(const std::string& raw, std::size_t defaultPerPage,
                                    std::size_t maxPerPage)
{
    std::size_t perPage = parseCount(raw);
    if (perPage == 0) perPage = defaultPerPage;
    if (maxPerPage > 0 && perPage > maxPerPage) perPage = maxPerPage;
    return perPage;
}

std::size_t Paginator::clampPage(const std::string& raw, std::size_t total, std::size_t perPage)
{
    std::size_t page = parseCount(raw);
    if (page == 0) page = 1;
    const std::size_t last = perPage == 0 ? 1 : std::max<std::size_t>(1, (total + perPage - 1) / perPage);
    if (page > last) page = last;
    return page;
}

Paginator::Paginator(std::vector<Json> items, std::size_t total, std::size_t page,
                     std::size_t perPage, std::string basePath)
    : items_(std::move(items)), total_(total), page_(page == 0 ? 1 : page),
      perPage_(perPage == 0 ? kDefaultPerPage : perPage), basePath_(std::move(basePath))
{
}

Paginator Paginator::fromRequest(const Http::Request& request, const std::vector<Json>& all,
                                 std::size_t defaultPerPage, std::size_t maxPerPage)
{
    const std::size_t total = all.size();
    const std::size_t perPage = requestPerPage(request, defaultPerPage, maxPerPage);
    const std::size_t page = clampPage(request.queryParam("page"), total, perPage);

    std::vector<Json> slice;
    const std::size_t start = (page - 1) * perPage;
    for (std::size_t i = start; i < all.size() && slice.size() < perPage; ++i) {
        slice.push_back(all[i]);
    }
    return Paginator(std::move(slice), total, page, perPage, request.path());
}

Paginator Paginator::fromRequest(const Http::Request& request, const Json& all,
                                 std::size_t defaultPerPage, std::size_t maxPerPage)
{
    std::vector<Json> records;
    if (all.isArray()) records = all.getArray();
    return fromRequest(request, records, defaultPerPage, maxPerPage);
}

std::size_t Paginator::lastPage() const
{
    if (perPage_ == 0) return 1;
    const std::size_t last = (total_ + perPage_ - 1) / perPage_;
    return last == 0 ? 1 : last;
}

std::size_t Paginator::from() const
{
    if (items_.empty()) return 0;
    return (page_ - 1) * perPage_ + 1;
}

std::size_t Paginator::to() const
{
    if (items_.empty()) return 0;
    return (page_ - 1) * perPage_ + items_.size();
}

Json Paginator::data() const
{
    Json list = Json::array();
    for (const auto& item : items_) list.pushBack(item);
    return list;
}

Json Paginator::meta() const
{
    Json meta = Json::object();
    meta["total"] = static_cast<unsigned long long>(total_);
    meta["page"] = static_cast<unsigned long long>(page_);
    meta["perPage"] = static_cast<unsigned long long>(perPage_);
    meta["lastPage"] = static_cast<unsigned long long>(lastPage());
    meta["from"] = static_cast<unsigned long long>(from());
    meta["to"] = static_cast<unsigned long long>(to());
    return meta;
}

Json Paginator::links() const
{
    const std::string base = basePath_.empty() ? std::string() : basePath_;
    auto link = [&base, this](std::size_t page) {
        return base + "?page=" + std::to_string(page) + "&per_page=" + std::to_string(perPage_);
    };

    Json links = Json::object();
    links["self"] = link(page_);
    links["first"] = link(1);
    links["last"] = link(lastPage());
    if (page_ > 1) links["prev"] = link(page_ - 1);
    if (page_ < lastPage()) links["next"] = link(page_ + 1);
    return links;
}

Json Paginator::toJson() const
{
    Json body = Json::object();
    body["success"] = true;
    body["data"] = data();
    body["meta"] = meta();
    body["links"] = links();
    return body;
}

Http::Response Paginator::response() const
{
    return Http::Response::json(toJson(), Http::Status::OK);
}

} // namespace Api
} // namespace nova

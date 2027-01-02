// ============================================================
//  src/Live/Lazy.cpp — lazy placeholder markup + __liveLoad
// ============================================================

#include <nova/Live/Lazy.hpp>

#include <sstream>

namespace nova {
namespace Live {

namespace {

// attribute ke andar JSON daalne ke liye escape
std::string escapeAttr(const std::string& text)
{
    std::string out;
    out.reserve(text.size() + 16);
    for (char ch : text) {
        switch (ch) {
            case '&': out += "&amp;"; break;
            case '"': out += "&quot;"; break;
            case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break;
            case '\'': out += "&#39;"; break;
            default: out += ch; break;
        }
    }
    return out;
}

} // namespace

std::string renderLazy(Component& component, const LazyOptions& options)
{
    const Json snapshot = component.snapshotJson();
    const std::string placeholder =
        options.placeholderHtml.empty()
            ? ("<div class=\"live-placeholder\">" + options.loadingText + "</div>")
            : options.placeholderHtml;

    std::ostringstream html;
    html << "<div wire:id=\"" << escapeAttr(component.id()) << "\""
         << " wire:name=\"" << escapeAttr(component.name()) << "\""
         << " wire:snapshot=\"" << escapeAttr(snapshot.dump()) << "\""
         << " wire:init=\"__liveLoad\"";
    if (options.delayMs > 0) html << " data-lazy-delay=\"" << options.delayMs << "\"";
    html << ">" << placeholder << "</div>";
    return html.str();
}

std::string lazyLoadedHtml(Component& component)
{
    return renderComponentHtml(component);
}

void registerLazyLoadAction(Component& component)
{
    component.addAction("__liveLoad", [&component](const std::vector<Json>&) {
        return Json(lazyLoadedHtml(component));
    });
}

bool isLazyMarkup(const std::string& html)
{
    return html.find("wire:init=\"__liveLoad\"") != std::string::npos;
}

} // namespace Live
} // namespace nova

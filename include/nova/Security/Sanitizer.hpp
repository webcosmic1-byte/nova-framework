#pragma once

#include <set>
#include <string>
#include <vector>

namespace nova {

// ============================================================
//  nova::HtmlSanitizer — input sanitizer / HTML purifier
//
//  Allowlist wala model: jo tag/attribute list me hai wahi bachta hai.
//  Sab kuch aur strip ho jata hai:
//      <script>...</script>, <style>, <iframe>, <object>, <svg>, <math>
//      on* event handlers (onclick, onerror, ...)
//      javascript: / vbscript: / data: URLs (href, src, action ...)
//      comments, <!doctype>, <?xml ...?>
//  Bacha hua text escape hota hai (& < >), attributes ke values bhi.
//
//  Usage:
//      nova::HtmlSanitizer s;                       // safe defaults
//      s.sanitize("<p>hi<script>alert(1)</script></p>");
//      // -> "<p>hi</p>"
//      s.sanitize("<img src=x onerror=alert(1)>");   // -> "<img>"
//      s.allowTag("iframe");                        // apni marzi se kholo
//      s.allowAttribute("data-id", "div");
//
//      nova::HtmlSanitizer::stripTags("<b>hi</b>");  // "hi"
//      nova::HtmlSanitizer::escape("<b>");           // "&lt;b&gt;"
// ============================================================

class HtmlSanitizer {
public:
    HtmlSanitizer();                       // default safe allowlist

    // ---- allowlist ----
    HtmlSanitizer& allowTag(const std::string& tag);
    HtmlSanitizer& disallowTag(const std::string& tag);
    HtmlSanitizer& allowAttribute(const std::string& attribute, const std::string& tag = "*");
    HtmlSanitizer& disallowAttribute(const std::string& attribute, const std::string& tag = "*");
    HtmlSanitizer& allowUrlScheme(const std::string& scheme);
    HtmlSanitizer& setStripDisallowedContent(bool on);   // false = sirf tag hatao, andar ka text rakho

    bool isAllowedTag(const std::string& tag) const;
    bool isAllowedAttribute(const std::string& tag, const std::string& attribute) const;
    bool isAllowedScheme(const std::string& scheme) const;
    std::vector<std::string> allowedTags() const;
    static bool isVoidTag(const std::string& tag);

    // ---- sanitize ----
    std::string sanitize(const std::string& html) const;
    std::string clean(const std::string& html) const;      // sanitize ka doosra naam

    // ---- static helpers ----
    static std::string escape(const std::string& text);        // & < > " '
    static std::string escapeText(const std::string& text);    // & < > (entities bachti hain)
    static std::string stripTags(const std::string& html);     // sab tag hata do
    static bool isSafeUrl(const std::string& url);             // javascript: etc nahi
    bool urlAllowed(const std::string& url) const;             // schemes_ ke hisaab se
    static std::string lowercase(const std::string& text);
    static std::string trim(const std::string& text);

private:
    std::set<std::string> tags_;
    std::set<std::string> dropTags_;
    std::set<std::string> voidTags_;
    std::set<std::string> globalAttrs_;
    std::set<std::string> urlAttrs_;
    std::set<std::string> schemes_;
    std::set<std::string> dropAttrs_;                 // hamesha hatane wale
    std::set<std::string> alwaysDrop_;                // on* jaisi cheezein
    std::vector<std::pair<std::string, std::set<std::string>>> tagAttrs_;
    bool stripDisallowedContent_ = true;
};

} // namespace nova

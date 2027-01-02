#pragma once

#include <string>

namespace nova {

// ============================================================
//  nova::Markdown — Markdown -> HTML (Section C)
//
//  Usage:
//      nova::Markdown::render("# Hi\n\n**bold** aur *italic*");
//      nova::Markdown::renderToHtml(text);     // alias
//      nova::Markdown::renderInline("a `b` **c**");   // sirf inline (paragraph ke andar)
//
//  Supported:
//      # .. ######  headings          > blockquote (nested bhi)
//      paragraphs + hard break        - * + aur 1. 2. lists (nested)
//      **bold**  *italic*  ***both***  `inline code`  ~~strike~~
//      ``` fenced code (language)     [link](url "title")  ![img](src "title")
//      ---  horizontal rule           GFM pipe tables (alignment ke saath)
//      <https://autolink>
//
//  Raw HTML escape hota hai (Options::escapeHtml = true default) — markdown me
//  likha `<script>` text ban ke dikhega, chalega nahi.
//  Link/image ka URL scheme allow-list hai — sirf http / https / mailto / tel
//  aur relative URL chalte hain; `javascript:`, `data:` wagairah block hote hain
//  aur blocked link ka sirf text render hota hai (no <a> tag).
//  (Options::allowUnsafeUrls = true karne par ye check band.)
//  Ek hi linear pass, koi regex nahi (backtracking bomb ka sawal nahi).
// ============================================================
class Markdown {
public:
    struct Options {
        bool tables = true;       // GFM pipe tables
        bool hardBreaks = false;  // single newline ko <br> banao
        bool escapeHtml = true;   // raw HTML ko escape karo
        bool codeLanguageClass = true;   // ```cpp -> class="language-cpp"
        // Link/image ka URL scheme allow-list (http, https, mailto, tel aur
        // relative URL) — default ON. true karne par koi bhi scheme (javascript:,
        // data:, ...) jaane deta hai; tab escaping ki zimmedari caller ki.
        bool allowUnsafeUrls = false;
    };

    static std::string render(const std::string& markdown);
    static std::string render(const std::string& markdown, const Options& options);
    static std::string renderToHtml(const std::string& markdown);
    static std::string renderInline(const std::string& text);
};

} // namespace nova

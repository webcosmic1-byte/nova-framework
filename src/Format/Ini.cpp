// ============================================================
//  nova::Ini — implementation
// ============================================================

#include <nova/Format/Ini.hpp>
#include <nova/Format/FormatError.hpp>

#include <fstream>
#include <sstream>

namespace nova {

namespace {

std::string trim(std::string_view text)
{
    std::size_t start = 0;
    std::size_t end = text.size();
    while (start < end && (text[start] == ' ' || text[start] == '\t' || text[start] == '\r')) ++start;
    while (end > start && (text[end - 1] == ' ' || text[end - 1] == '\t' || text[end - 1] == '\r')) --end;
    return std::string(text.substr(start, end - start));
}

// line ke '#' / ';' comment ko hata do (quoted value ke andar wale ko chhodo)
std::string stripComment(std::string_view line)
{
    const std::size_t n = line.size();

    // ---- key part: pehla '=' (quoted key ke andar wala nahi) ----
    // key me (quote ke bahar) # ya ; mile to poora baaki hissa comment hai
    std::size_t eq = std::string_view::npos;
    {
        std::size_t k = 0;
        while (k < n && (line[k] == ' ' || line[k] == '\t')) ++k;
        if (k < n && (line[k] == '"' || line[k] == '\'')) {   // quoted key
            const char quote = line[k];
            ++k;
            while (k < n && line[k] != quote) ++k;
            if (k < n) ++k;
        }
        for (; k < n; ++k) {
            if (line[k] == '=') {
                eq = k;
                break;
            }
            if (line[k] == '#' || line[k] == ';') return std::string(line.substr(0, k));
        }
    }
    if (eq == std::string_view::npos) return std::string(line);

    // ---- value part ----
    // quote sirf tab quoted string kholta hai jab wo value ka pehla non-space char ho
    // (pehle "don't # comment" me apostrophe ne inSingle on kar diya -> comment reh jata tha,
    //  aur line ke beech me aane wale quote se k = "a#b" kat jata tha)
    std::size_t i = eq + 1;
    while (i < n && (line[i] == ' ' || line[i] == '\t')) ++i;
    bool inSingle = false;
    bool inDouble = false;
    if (i < n && (line[i] == '"' || line[i] == '\'')) {
        inDouble = line[i] == '"';
        inSingle = line[i] == '\'';
        ++i;
    }
    for (; i < n; ++i) {
        const char ch = line[i];
        if (inDouble && ch == '\\' && i + 1 < n) { ++i; continue; }   // escaped char skip
        if (ch == '"' && inDouble) inDouble = false;
        else if (ch == '\'' && inSingle) inSingle = false;
        else if (!inSingle && !inDouble && (ch == '#' || ch == ';')) {
            return std::string(line.substr(0, i));
        }
    }
    return std::string(line);
}

// key ka asli '=' dhoondo (quoted key ke andar wala '=' skip) — stripComment ka scan yahi hai
std::size_t findKeyEquals(std::string_view line)
{
    std::size_t k = 0;
    while (k < line.size() && (line[k] == ' ' || line[k] == '\t')) ++k;
    if (k < line.size() && (line[k] == '"' || line[k] == '\'')) {   // quoted key
        const char quote = line[k];
        ++k;
        while (k < line.size() && line[k] != quote) ++k;
        if (k < line.size()) ++k;
    }
    for (; k < line.size(); ++k) {
        if (line[k] == '=') return k;
    }
    return std::string_view::npos;
}

// string ko hamesha quote karke escape karo (\" \\ \n \r \t)
std::string quotedForm(const std::string& text)
{
    std::string q = "\"";
    for (char ch : text) {
        switch (ch) {
        case '\\': q += "\\\\"; break;
        case '"': q += "\\\""; break;
        case '\n': q += "\\n"; break;
        case '\r': q += "\\r"; break;
        case '\t': q += "\\t"; break;
        default: q += ch; break;
        }
    }
    q += '"';
    return q;
}

// key ya value ko quote/escape karke likho (dump -> parse round-trip safe rahe)
std::string quoteIni(const std::string& text, bool isKey)
{
    bool needQuote = text.empty();
    for (char ch : text) {
        if (ch == '#' || ch == ';' || ch == '\n' || ch == '\r' || ch == '"' || ch == '\\') {
            needQuote = true;
            break;
        }
        if (isKey && (ch == '=' || ch == '\'' || ch == ' ' || ch == '\t')) {
            needQuote = true;
            break;
        }
    }
    if (!needQuote && !text.empty() &&
        (text.front() == ' ' || text.front() == '\t' || text.back() == ' ' || text.back() == '\t')) {
        needQuote = true;
    }
    if (!needQuote) return text;
    return quotedForm(text);
}

// section ka naam: normal naam byte-identical rehta hai, par newline / ']' / '[' / '#' / ';'
// / quote wale naam quote ho jate hain — warna dump() aisa line likhta tha jo parse()
// reject karta tha ya kisi aur section me padh jata tha
std::string quoteSection(const std::string& text)
{
    bool needQuote = text.empty();
    for (char ch : text) {
        if (ch == ']' || ch == '[' || ch == '#' || ch == ';' || ch == '\n' || ch == '\r' ||
            ch == '"' || ch == '\\') {
            needQuote = true;
            break;
        }
    }
    if (!needQuote && (text.front() == ' ' || text.front() == '\t' || text.back() == ' ' ||
                       text.back() == '\t')) {
        needQuote = true;
    }
    if (!needQuote) return text;
    return quotedForm(text);
}

std::string unquote(const std::string& value);

// section header line ("[naam]" + optional comment) ko todo. false = section line nahi hai.
bool parseSectionHeader(const std::string& line, std::string& name)
{
    if (line.empty() || line.front() != '[') return false;
    std::size_t q = 0;
    if (line.size() > 1 && (line[1] == '"' || line[1] == '\'')) {
        // quoted section naam (dump() aise hi likhta hai jab naam me ']' / newline ho)
        const char quote = line[1];
        q = 2;
        while (q < line.size()) {
            if (quote == '"' && line[q] == '\\' && q + 1 < line.size()) {
                q += 2;
                continue;
            }
            if (line[q] == quote) break;
            ++q;
        }
        if (q >= line.size()) throw FormatError("Ini::parse: section ka ']' missing: " + line);
        ++q;   // closing quote ke baad
        if (q >= line.size() || line[q] != ']')
            throw FormatError("Ini::parse: section ka ']' missing: " + line);
        name = unquote(line.substr(1, q - 1));
        ++q;
    } else {
        const std::size_t close = line.rfind(']');
        if (close == std::string::npos) throw FormatError("Ini::parse: section ka ']' missing: " + line);
        name = trim(line.substr(1, close - 1));
        q = close + 1;
    }
    // ']' ke baad sirf spaces ya comment allowed hai
    const std::string rest = trim(line.substr(q));
    if (!rest.empty() && rest[0] != '#' && rest[0] != ';') {
        throw FormatError("Ini::parse: section ke baad extra text: " + line);
    }
    return true;
}

std::string unquote(const std::string& value)
{
    if (value.size() >= 2) {
        const char first = value.front();
        const char last = value.back();
        if (first == '"' && last == '"') {
            // dump() jo escaping likhta hai (\\ \" \n \r \t) use wapas kholo — warna
            // dump()->parse() me quote/backslash/newline wali value badal jati thi
            std::string out;
            out.reserve(value.size() - 2);
            for (std::size_t i = 1; i + 1 < value.size(); ++i) {
                const char ch = value[i];
                if (ch != '\\' || i + 2 >= value.size()) {
                    out += ch;
                    continue;
                }
                const char esc = value[i + 1];
                switch (esc) {
                case '\\': out += '\\'; ++i; break;
                case '"': out += '"'; ++i; break;
                case 'n': out += '\n'; ++i; break;
                case 'r': out += '\r'; ++i; break;
                case 't': out += '\t'; ++i; break;
                default: out += ch; break;   // anjaan escape -> jaisa hai waisa hi
                }
            }
            return out;
        }
        if (first == '\'' && last == '\'') {
            return value.substr(1, value.size() - 2);
        }
    }
    return value;
}

} // namespace

Ini Ini::parse(std::string_view text)
{
    Ini ini;
    std::string currentSection;

    std::size_t pos = 0;
    while (pos <= text.size()) {
        std::size_t end = text.find('\n', pos);
        if (end == std::string_view::npos) end = text.size();
        // section line ko pehle hi nipat lo — quoted section naam ke andar '#'/'=' ho sakta
        // hai aur stripComment use comment samajh ke kaat deta tha
        const std::string rawTrimmed = trim(std::string(text.substr(pos, end - pos)));
        if (!rawTrimmed.empty() && rawTrimmed.front() == '[') {
            std::string sectionName;
            parseSectionHeader(rawTrimmed, sectionName);
            if (sectionName.empty()) throw FormatError("Ini::parse: khaali section naam");
            currentSection = sectionName;
            if (ini.find(currentSection) == nullptr) ini.sections_.push_back(Section{currentSection, {}});
            pos = end + 1;
            if (end == text.size()) break;
            continue;
        }

        const std::string rawLine = stripComment(text.substr(pos, end - pos));
        const std::string line = trim(rawLine);
        pos = end + 1;

        if (line.empty()) {
            if (end == text.size()) break;
            continue;
        }

        const std::size_t eq = findKeyEquals(line);
        if (eq == std::string::npos) {
            throw FormatError("Ini::parse: '=' missing: " + line);
        }
        // quoted key ke andar wale '=' par split nahi (stripComment ke saath consistent)
        const std::string key = unquote(trim(line.substr(0, eq)));
        const std::string value = unquote(trim(line.substr(eq + 1)));
        if (key.empty()) throw FormatError("Ini::parse: khaali key");

        ini.set(currentSection, key, value);

        if (end == text.size()) break;
    }

    return ini;
}

Ini Ini::parseFile(const std::string& path)
{
    std::ifstream in(path, std::ios::binary);
    if (!in) throw FormatError("Ini::parseFile: file nahi khuli: " + path);
    std::ostringstream buffer;
    buffer << in.rdbuf();
    return parse(buffer.str());
}

Ini::Section* Ini::find(std::string_view name)
{
    for (auto& section : sections_) {
        if (section.name == name) return &section;
    }
    return nullptr;
}

const Ini::Section* Ini::find(std::string_view name) const
{
    for (const auto& section : sections_) {
        if (section.name == name) return &section;
    }
    return nullptr;
}

bool Ini::has(std::string_view section, std::string_view key) const
{
    const Section* found = find(section);
    if (found == nullptr) return false;
    for (const auto& entry : found->entries) {
        if (entry.first == key) return true;
    }
    return false;
}

std::string Ini::get(std::string_view section, std::string_view key, const std::string& fallback) const
{
    const Section* found = find(section);
    if (found == nullptr) return fallback;
    for (const auto& entry : found->entries) {
        if (entry.first == key) return entry.second;
    }
    return fallback;
}

void Ini::set(std::string_view section, std::string_view key, const std::string& value)
{
    Section* found = find(section);
    if (found == nullptr) {
        sections_.push_back(Section{std::string(section), {}});
        found = &sections_.back();
    }
    for (auto& entry : found->entries) {
        if (entry.first == key) {
            entry.second = value;
            return;
        }
    }
    found->entries.emplace_back(std::string(key), value);
}

bool Ini::remove(std::string_view section, std::string_view key)
{
    Section* found = find(section);
    if (found == nullptr) return false;
    for (std::size_t i = 0; i < found->entries.size(); ++i) {
        if (found->entries[i].first == key) {
            found->entries.erase(found->entries.begin() + static_cast<std::ptrdiff_t>(i));
            return true;
        }
    }
    return false;
}

bool Ini::hasSection(std::string_view section) const { return find(section) != nullptr; }

std::vector<std::string> Ini::sections() const
{
    std::vector<std::string> names;
    names.reserve(sections_.size());
    for (const auto& section : sections_) names.push_back(section.name);
    return names;
}

std::vector<std::string> Ini::keys(std::string_view section) const
{
    std::vector<std::string> names;
    const Section* found = find(section);
    if (found == nullptr) return names;
    for (const auto& entry : found->entries) names.push_back(entry.first);
    return names;
}

std::vector<Ini::Entry> Ini::entries(std::string_view section) const
{
    const Section* found = find(section);
    if (found == nullptr) return {};
    return found->entries;
}

std::string Ini::dump() const
{
    std::string out;

    // default (bina naam wala) section hamesha sabse pehle likho — uske liye INI me
    // koi header nahi hota, isliye wo beech/me aakhir me aaye to uske keys pichhle
    // [section] ke andar hi re-parse ho jate the
    for (const auto& section : sections_) {
        if (!section.name.empty()) continue;
        for (const auto& entry : section.entries) {
            out += quoteIni(entry.first, true) + " = " + quoteIni(entry.second, false) + "\n";
        }
        if (!section.entries.empty()) out += "\n";
    }

    for (const auto& section : sections_) {
        if (section.name.empty()) continue;
        out += '[' + quoteSection(section.name) + "]\n";
        for (const auto& entry : section.entries) {
            // key aur value dono quote/escape hote hain (key me # ; = newline ho to
            // pehle dump() aisa line likhta tha jo parse() wapas nahi padh paata tha)
            out += quoteIni(entry.first, true) + " = " + quoteIni(entry.second, false) + "\n";
        }
        if (!section.entries.empty()) out += "\n";
    }
    return out;
}

bool Ini::save(const std::string& path) const
{
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out << dump();
    return static_cast<bool>(out);
}

} // namespace nova

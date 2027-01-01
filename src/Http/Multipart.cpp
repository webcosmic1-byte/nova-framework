// ============================================================
//  nova::Http::Multipart — implementation (RFC 7578)
// ============================================================

#include <nova/Http/Multipart.hpp>

#include <algorithm>
#include <cctype>

namespace nova {
namespace Http {

namespace {

std::string lowerCopy(const std::string& text)
{
    std::string out = text;
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

std::string trimCopy(const std::string& text)
{
    std::size_t a = 0;
    std::size_t b = text.size();
    while (a < b && (text[a] == ' ' || text[a] == '\t' || text[a] == '\r' || text[a] == '\n')) ++a;
    while (b > a && (text[b - 1] == ' ' || text[b - 1] == '\t' || text[b - 1] == '\r'
                     || text[b - 1] == '\n')) --b;
    return text.substr(a, b - a);
}

// Content-Disposition: form-data; name="title" -> param "name" ki value
std::string dispositionParam(const std::string& disposition, const std::string& key)
{
    const std::string lower = lowerCopy(disposition);
    const std::string needle = key + "=";
    std::size_t pos = 0;
    while ((pos = lower.find(needle, pos)) != std::string::npos) {
        // key ke pehle ';' ya space hona chahiye (warna "filename=" me "name=" match ho jata)
        if (pos == 0 || (lower[pos - 1] != ' ' && lower[pos - 1] != ';')) {
            pos += needle.size();
            continue;
        }
        std::size_t valuePos = pos + needle.size();
        if (valuePos >= disposition.size()) return "";
        std::string value;
        if (disposition[valuePos] == '"') {
            ++valuePos;
            while (valuePos < disposition.size()) {
                if (disposition[valuePos] == '\\' && valuePos + 1 < disposition.size()) {
                    value += disposition[valuePos + 1];
                    valuePos += 2;
                    continue;
                }
                if (disposition[valuePos] == '"') break;
                value += disposition[valuePos];
                ++valuePos;
            }
        } else {
            const std::size_t end = disposition.find(';', valuePos);
            value = trimCopy(disposition.substr(
                valuePos, end == std::string::npos ? std::string::npos : end - valuePos));
        }
        return value;
    }
    return "";
}

} // namespace

// ============================================================
//  UploadedFile
// ============================================================

std::size_t UploadedFile::size() const
{
    return data.size();
}

bool UploadedFile::empty() const
{
    return data.empty();
}

// ============================================================
//  MultipartForm
// ============================================================

MultipartForm::MultipartForm() = default;

bool MultipartForm::boundaryFrom(const std::string& contentType, std::string& boundary)
{
    const std::string lower = lowerCopy(contentType);
    if (lower.find("multipart/form-data") == std::string::npos) return false;
    const std::size_t pos = lower.find("boundary=");
    if (pos == std::string::npos) return false;
    std::string value = trimCopy(contentType.substr(pos + 9));
    // quoted boundary: boundary="----abc"
    if (!value.empty() && value.front() == '"') {
        const std::size_t end = value.find('"', 1);
        value = value.substr(1, end == std::string::npos ? std::string::npos : end - 1);
    } else {
        const std::size_t semi = value.find(';');
        if (semi != std::string::npos) value = trimCopy(value.substr(0, semi));
    }
    if (value.empty()) return false;
    boundary = value;
    return true;
}

bool MultipartForm::parse(const std::string& body, const std::string& contentType,
                          MultipartForm& out, std::string* error)
{
    out.clear();
    std::string boundary;
    if (!boundaryFrom(contentType, boundary)) {
        if (error != nullptr) *error = "content-type multipart/form-data nahi hai (ya boundary missing)";
        return false;
    }

    const std::string delimiter = "--" + boundary;
    std::size_t pos = body.find(delimiter);
    if (pos == std::string::npos) {
        if (error != nullptr) *error = "boundary body me nahi mila";
        return false;
    }

    bool sawEnd = false;
    while (true) {
        pos += delimiter.size();
        if (pos + 1 < body.size() && body[pos] == '-' && body[pos + 1] == '-') {
            sawEnd = true;
            break;                                  // "--boundary--" = khatam
        }
        // delimiter ke baad CRLF (ya LF) aata hai
        if (pos + 1 < body.size() && body[pos] == '\r' && body[pos + 1] == '\n') pos += 2;
        else if (pos < body.size() && body[pos] == '\n') pos += 1;
        else break;

        // part ke headers ka end: "\r\n\r\n" ya "\n\n" — JO PEHLE aaye wahi lo.
        // (pehle \r\n\r\n ko kahin bhi pehle prefer karte the -> LF-terminated headers
        //  wale part me binary content ka \r\n\r\n header end ban jata tha aur
        //  payload kat jata tha)
        std::size_t headerEnd = body.find("\r\n\r\n", pos);
        std::size_t separatorLen = 4;
        const std::size_t headerEndLf = body.find("\n\n", pos);
        if (headerEndLf != std::string::npos
            && (headerEnd == std::string::npos || headerEndLf < headerEnd)) {
            headerEnd = headerEndLf;
            separatorLen = 2;
        }
        if (headerEnd == std::string::npos) {
            if (error != nullptr) *error = "part headers ka end nahi mila";
            return false;
        }
        const std::string headerBlock = body.substr(pos, headerEnd - pos);
        const std::size_t contentStart = headerEnd + separatorLen;

        // next delimiter: "\r\n--boundary"
        std::size_t next = body.find("\r\n" + delimiter, contentStart);
        std::size_t trimBack = 2;
        if (next == std::string::npos) {
            next = body.find("\n" + delimiter, contentStart);
            trimBack = 1;
        }
        if (next == std::string::npos) {
            if (error != nullptr) *error = "agla boundary nahi mila";
            return false;
        }
        const std::string content = body.substr(contentStart, next - contentStart);

        // ---- part headers parse karo ----
        std::string disposition;
        std::string partType;
        std::size_t lineStart = 0;
        while (lineStart < headerBlock.size()) {
            std::size_t lineEnd = headerBlock.find('\n', lineStart);
            const std::string line = trimCopy(headerBlock.substr(
                lineStart, lineEnd == std::string::npos ? std::string::npos : lineEnd - lineStart));
            lineStart = (lineEnd == std::string::npos) ? headerBlock.size() : lineEnd + 1;
            const std::size_t colon = line.find(':');
            if (colon == std::string::npos) continue;
            const std::string name = lowerCopy(trimCopy(line.substr(0, colon)));
            const std::string value = trimCopy(line.substr(colon + 1));
            if (name == "content-disposition") disposition = value;
            else if (name == "content-type") partType = value;
        }

        const std::string fieldName = dispositionParam(disposition, "name");
        const std::string filename = dispositionParam(disposition, "filename");
        const bool isFile = !filename.empty()
                            || lowerCopy(disposition).find("filename=") != std::string::npos;

        if (isFile) {
            UploadedFile file;
            file.field = fieldName;
            file.filename = filename;
            file.contentType = partType.empty() ? "application/octet-stream" : partType;
            file.data = content;
            out.addFile(file);
        } else if (!fieldName.empty()) {
            out.setField(fieldName, content);
        }

        pos = next + trimBack;     // delimiter ke shuru par
        if (pos >= body.size()) break;
    }

    if (!sawEnd && out.empty()) {
        if (error != nullptr) *error = "koi part nahi mila";
        return false;
    }
    return true;
}

bool MultipartForm::parseRequest(const Request& request, MultipartForm& out, std::string* error)
{
    return parse(request.body(), request.header("Content-Type"), out, error);
}

// ---- fields ----

const std::map<std::string, std::string>& MultipartForm::fields() const
{
    return fields_;
}

bool MultipartForm::hasField(const std::string& name) const
{
    return fields_.find(name) != fields_.end();
}

std::string MultipartForm::field(const std::string& name, const std::string& defaultValue) const
{
    const auto it = fields_.find(name);
    return it == fields_.end() ? defaultValue : it->second;
}

std::size_t MultipartForm::fieldCount() const
{
    return fields_.size();
}

MultipartForm& MultipartForm::setField(const std::string& name, const std::string& value)
{
    fields_[name] = value;
    return *this;
}

// ---- files ----

const std::vector<UploadedFile>& MultipartForm::files() const
{
    return files_;
}

std::size_t MultipartForm::fileCount() const
{
    return files_.size();
}

bool MultipartForm::hasFile(const std::string& name) const
{
    return file(name) != nullptr;
}

const UploadedFile* MultipartForm::file(const std::string& name) const
{
    for (const auto& item : files_) {
        if (item.field == name) return &item;
    }
    return nullptr;
}

std::vector<const UploadedFile*> MultipartForm::filesFor(const std::string& name) const
{
    std::vector<const UploadedFile*> out;
    for (const auto& item : files_) {
        if (item.field == name) out.push_back(&item);
    }
    return out;
}

MultipartForm& MultipartForm::addFile(const UploadedFile& file)
{
    files_.push_back(file);
    return *this;
}

bool MultipartForm::empty() const
{
    return fields_.empty() && files_.empty();
}

void MultipartForm::clear()
{
    fields_.clear();
    files_.clear();
}

} // namespace Http
} // namespace nova

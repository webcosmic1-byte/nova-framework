// ============================================================
//  src/Live/Upload.cpp — TemporaryUpload, validation, store
// ============================================================

#include <nova/Live/Upload.hpp>

#include <nova/Encoding/Url.hpp>
#include <nova/Storage/ImageInfo.hpp>
#include <nova/Storage/SignedUrl.hpp>
#include <nova/Storage/StorageError.hpp>
#include <nova/Storage/Upload.hpp>

#include <cstdio>
#include <fstream>
#include <set>
#include <sstream>

namespace nova {
namespace Live {

namespace {

std::string lower(std::string text)
{
    for (char& ch : text) {
        if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
    }
    return text;
}

std::string trim(const std::string& text)
{
    std::size_t begin = 0;
    std::size_t end = text.size();
    while (begin < end && (text[begin] == ' ' || text[begin] == '\t')) ++begin;
    while (end > begin && (text[end - 1] == ' ' || text[end - 1] == '\t')) --end;
    return text.substr(begin, end - begin);
}

std::vector<std::string> split(const std::string& text, char sep)
{
    std::vector<std::string> parts;
    std::string current;
    for (char ch : text) {
        if (ch == sep) {
            parts.push_back(current);
            current.clear();
        } else {
            current += ch;
        }
    }
    parts.push_back(current);
    return parts;
}

std::string extensionOf(const std::string& filename)
{
    const std::size_t slash = filename.find_last_of("/\\");
    const std::size_t dot = filename.find_last_of('.');
    if (dot == std::string::npos) return std::string();
    if (slash != std::string::npos && dot < slash) return std::string();
    if (dot + 1 >= filename.size()) return std::string();
    return lower(filename.substr(dot + 1));
}

// "jpeg" aur "jpg" ko ek hi maano
std::string normaliseExt(const std::string& ext)
{
    const std::string e = lower(trim(ext));
    if (e == "jpeg") return "jpg";
    if (e == "tif") return "tiff";
    return e;
}

} // namespace

// ============================================================
//  TemporaryUpload
// ============================================================

Json TemporaryUpload::toJson() const
{
    Json out = Json::object();
    out["name"] = name;
    out["tmp"] = tmp;
    out["size"] = static_cast<long long>(size);
    out["mime"] = mime;
    out["error"] = error;
    return out;
}

TemporaryUpload TemporaryUpload::fromJson(const Json& descriptor)
{
    TemporaryUpload upload;
    if (!descriptor.isObject()) return upload;

    if (descriptor.contains("name") && descriptor["name"].isString()) {
        upload.name = descriptor["name"].asString();
    }
    if (descriptor.contains("tmp") && descriptor["tmp"].isString()) {
        upload.tmp = descriptor["tmp"].asString();
    }
    if (descriptor.contains("size") && descriptor["size"].isNumber()) {
        upload.size = static_cast<std::int64_t>(descriptor["size"].toLong());
    }
    if (descriptor.contains("mime") && descriptor["mime"].isString()) {
        upload.mime = descriptor["mime"].asString();
    }
    if (descriptor.contains("error") && descriptor["error"].isString()) {
        upload.error = descriptor["error"].asString();
    }
    return upload;
}

std::string TemporaryUpload::extension() const
{
    return extensionOf(name);
}

bool TemporaryUpload::readBytes(std::string& out) const
{
    out.clear();
    if (tmp.empty()) return false;
    std::ifstream in(tmp.c_str(), std::ios::binary);
    if (!in) return false;
    std::ostringstream buffer;
    buffer << in.rdbuf();
    out = buffer.str();
    return true;
}

bool isUpload(const Json& value)
{
    if (!value.isObject()) return false;
    if (value.contains("tmp") && value["tmp"].isString()) return true;
    if (value.contains("error") && value["error"].isString() && value.contains("name")) return true;
    return false;
}

// ============================================================
//  UploadValidation
// ============================================================

std::string UploadValidation::firstError() const
{
    return errors.empty() ? std::string() : errors.begin()->second;
}

bool UploadValidation::has(const std::string& rule) const
{
    return errors.find(rule) != errors.end();
}

Json UploadValidation::toJson() const
{
    Json out = Json::object();
    out["ok"] = ok;
    Json list = Json::object();
    for (const auto& kv : errors) list[kv.first] = kv.second;
    out["errors"] = list;
    return out;
}

// ============================================================
//  validateUpload
// ============================================================

UploadValidation validateUpload(const TemporaryUpload& upload, const std::vector<std::string>& rules)
{
    UploadValidation result;

    const auto fail = [&result](const std::string& rule, const std::string& message) {
        result.ok = false;
        if (result.errors.find(rule) == result.errors.end()) result.errors[rule] = message;
    };

    // rules pehle parse karo — "nullable" sabse pehle dekhte hain
    bool nullable = false;
    bool required = false;
    std::vector<std::pair<std::string, std::string>> parsed;   // (naam, args)
    for (const std::string& raw : rules) {
        const std::string rule = trim(raw);
        if (rule.empty()) continue;
        const std::size_t colon = rule.find(':');
        const std::string name = lower(colon == std::string::npos ? rule : rule.substr(0, colon));
        const std::string args = colon == std::string::npos ? std::string() : rule.substr(colon + 1);
        if (name == "nullable") nullable = true;
        if (name == "required") required = true;
        parsed.emplace_back(name, args);
    }

    const bool emptyUpload = upload.empty();
    if (emptyUpload) {
        if (required) fail("required", "File chahiye (required).");
        // koi file hi nahi -> baaki rules ka matlab nahi
        result.ok = result.errors.empty();
        return result;
    }
    if (nullable && upload.tmp.empty() && upload.error.empty()) {
        result.ok = true;
        return result;
    }

    // transport ne khud error diya ho to wahi asli wajah hai
    if (!upload.ok()) {
        fail("upload", "Upload fail hua: " + upload.error);
        return result;
    }

    // file bytes ek hi baar padho (image/mimes/dimensions ke liye chahiye)
    std::string bytes;
    const bool haveBytes = upload.readBytes(bytes);
    const Storage::ImageInfo info = haveBytes ? Storage::ImageInfo::detect(bytes) : Storage::ImageInfo();

    for (const auto& entry : parsed) {
        const std::string& name = entry.first;
        const std::string& args = entry.second;

        if (name == "required" || name == "nullable") continue;

        if (name == "image") {
            if (!info.valid()) fail("image", "File ek image nahi hai.");
            continue;
        }

        if (name == "mimes" || name == "mime") {
            std::set<std::string> allowed;
            for (const std::string& item : split(args, ',')) allowed.insert(normaliseExt(item));
            const std::string ext = normaliseExt(upload.extension());
            bool ok = !ext.empty() && allowed.find(ext) != allowed.end();
            if (!ok && info.valid()) {
                // extension galat ho par bytes sahi image ho to bhi chalega
                ok = allowed.find(normaliseExt(info.extension())) != allowed.end();
            }
            if (!ok) {
                fail("mimes", "File ka type allowed nahi hai (" + args + ").");
            }
            continue;
        }

        if (name == "max") {
            long long limitKb = 0;
            try {
                limitKb = std::stoll(trim(args));
            } catch (...) {
                continue;
            }
            if (upload.size > limitKb * 1024) {
                fail("max", "File bahut badi hai (max " + std::to_string(limitKb) + " KB).");
            }
            continue;
        }

        if (name == "min") {
            long long limitKb = 0;
            try {
                limitKb = std::stoll(trim(args));
            } catch (...) {
                continue;
            }
            if (upload.size < limitKb * 1024) {
                fail("min", "File bahut chhoti hai (min " + std::to_string(limitKb) + " KB).");
            }
            continue;
        }

        if (name == "dimensions") {
            if (!info.valid() || !info.hasDimensions()) {
                fail("dimensions", "Image ke dimensions nahi padhe ja sake.");
                continue;
            }
            for (const std::string& part : split(args, ',')) {
                const std::string item = trim(part);
                const std::size_t eq = item.find('=');
                if (eq == std::string::npos) continue;
                const std::string key = lower(trim(item.substr(0, eq)));
                long long want = 0;
                try {
                    want = std::stoll(trim(item.substr(eq + 1)));
                } catch (...) {
                    continue;
                }
                if (key == "min_width" && info.width < want) {
                    fail("dimensions", "Image ki width kam hai (min " + std::to_string(want) + "px).");
                } else if (key == "max_width" && info.width > want) {
                    fail("dimensions", "Image ki width zyada hai (max " + std::to_string(want) + "px).");
                } else if (key == "min_height" && info.height < want) {
                    fail("dimensions", "Image ki height kam hai (min " + std::to_string(want) + "px).");
                } else if (key == "max_height" && info.height > want) {
                    fail("dimensions", "Image ki height zyada hai (max " + std::to_string(want) + "px).");
                }
            }
            continue;
        }

        // anjaan rule — chup rehne do (forward compatible)
    }

    result.ok = result.errors.empty();
    return result;
}

UploadValidation validateUpload(const TemporaryUpload& upload, const std::string& rules)
{
    return validateUpload(upload, split(rules, '|'));
}

// ============================================================
//  store
// ============================================================

std::string store(const TemporaryUpload& upload, const nova::Storage::Disk& disk,
                  const std::string& path, const std::string& newName)
{
    if (!upload.ok()) {
        throw Storage::StorageError("nova::Live::store: upload me error hai: " + upload.error);
    }
    std::string bytes;
    if (!upload.readBytes(bytes)) {
        throw Storage::StorageError("nova::Live::store: temp file nahi mili: " + upload.tmp);
    }
    const std::string filename = newName.empty() ? upload.name : newName;
    const Storage::StoredUpload stored = Storage::storeUpload(disk, filename, bytes, path);
    return stored.key;
}

// ============================================================
//  temporaryUrl
// ============================================================

std::string temporaryUrl(const TemporaryUpload& upload, const std::string& baseUrl,
                         const std::string& secret, std::int64_t ttlSeconds)
{
    if (!upload.ok() || upload.tmp.empty()) return std::string();

    // key me sirf file ka naam (poora temp path URL me nahi jaana chahiye)
    std::string base = upload.tmp;
    const std::size_t slash = base.find_last_of("/\\");
    if (slash != std::string::npos) base = base.substr(slash + 1);
    const std::string key = "tmp/" + base;

    if (secret.empty()) {
        return baseUrl + "?path=" + nova::Url::encodeComponent(upload.tmp);
    }
    const std::int64_t expiresAt = Storage::SignedUrl::now() + ttlSeconds;
    return Storage::SignedUrl::build(baseUrl, key, expiresAt, secret);
}

// ============================================================
//  cleanup
// ============================================================

bool cleanup(const TemporaryUpload& upload)
{
    if (upload.tmp.empty()) return true;
    if (std::remove(upload.tmp.c_str()) == 0) return true;
    // file pehle se gayab hai -> bhi theek hai
    std::ifstream probe(upload.tmp.c_str(), std::ios::binary);
    return !probe.good();
}

// ============================================================
//  handleUploaded
// ============================================================

UploadValidation handleUploaded(Component& component, const std::string& property,
                                const TemporaryUpload& upload, const std::string& rules)
{
    component.set(property, upload.toJson());
    if (rules.empty()) {
        UploadValidation ok;
        if (!upload.ok()) {
            ok.ok = false;
            ok.errors["upload"] = "Upload fail hua: " + upload.error;
        }
        return ok;
    }
    return validateUpload(upload, rules);
}

UploadValidation handleUploaded(Component& component, const std::string& property,
                                const Json& descriptor, const std::string& rules)
{
    return handleUploaded(component, property, TemporaryUpload::fromJson(descriptor), rules);
}

} // namespace Live
} // namespace nova

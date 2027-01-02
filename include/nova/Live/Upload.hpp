#pragma once

// ============================================================
//  nova::Live::Upload — file uploads (TemporaryUpload + validation + store)
//
//  Flow (transport agent ka kaam pehla step hai):
//    1) browser multipart POST karta hai /live/upload par
//       (_token, snapshot, property, file)
//    2) transport file ko temp folder me rakhta hai aur us property ko
//       ek descriptor JSON de deta hai:
//         {"name":"photo.png","tmp":"/tmp/nova-up-123","size":1234,
//          "mime":"image/png","error":""}
//    3) component us property ko padhta hai (handleUploaded()) ->
//       rules chalte hain -> store() se asli disk par chali jaati hai.
//
//  Yahan ka TemporaryUpload wahi descriptor hai, typed form me.
// ============================================================

#include <nova/Json/Json.hpp>
#include <nova/Live/CoreCompat.hpp>
#include <nova/Storage/Disk.hpp>

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace nova {
namespace Live {

// ============================================================
//  TemporaryUpload — ek uploaded file ka descriptor
// ============================================================
struct TemporaryUpload {
    std::string name;            // user ka diya hua naam ("photo.png")
    std::string tmp;             // temp file ka poora path
    std::int64_t size = 0;       // bytes
    std::string mime;            // "image/png"
    std::string error;           // "" = theek, warna wajah

    bool ok() const { return error.empty(); }
    bool empty() const { return name.empty() && tmp.empty() && error.empty(); }

    // descriptor JSON <-> TemporaryUpload
    Json toJson() const;
    static TemporaryUpload fromJson(const Json& descriptor);

    // file ka lowercase extension ("png"), extension na ho to ""
    std::string extension() const;

    // temp file ke bytes (file na mile to std::nullopt)
    bool readBytes(std::string& out) const;
};

// value ek upload descriptor jaisa dikhta hai? (object + "tmp"/"name" key)
bool isUpload(const Json& value);

// ============================================================
//  UploadValidation — validateUpload() ka result
// ============================================================
struct UploadValidation {
    bool ok = true;
    std::map<std::string, std::string> errors;   // rule naam -> message

    std::string firstError() const;
    bool has(const std::string& rule) const;
    Json toJson() const;                          // {"ok":bool,"errors":{...}}
};

// Rules (Laravel jaisa, '|' se juda):
//   required | nullable | image | mimes:jpg,png | max:1024 | min:1
//   dimensions:min_width=100,min_height=100,max_width=2000,max_height=2000
//   max/min KB me hai (1024 = 1 MB).
UploadValidation validateUpload(const TemporaryUpload& upload, const std::string& rules);
UploadValidation validateUpload(const TemporaryUpload& upload, const std::vector<std::string>& rules);

// ============================================================
//  store / temporaryUrl / cleanup
// ============================================================

// temp file ko disk par le jao; stored key lautata hai
// ("uploads/photo-1767....png"). Path badalne ke liye prefix do,
// naam badalne ke liye newName (sanitise + unique khud hota hai).
std::string store(const TemporaryUpload& upload, const nova::Storage::Disk& disk,
                  const std::string& path = "uploads", const std::string& newName = "");

// temp file ka URL. secret khali -> plain "/live/temp?path=..." URL;
// secret diya -> nova::Storage::SignedUrl se signed (expires + signature).
std::string temporaryUrl(const TemporaryUpload& upload, const std::string& baseUrl = "/live/temp",
                         const std::string& secret = "", std::int64_t ttlSeconds = 3600);

// temp file hata do (pehle se nahi hai to bhi true)
bool cleanup(const TemporaryUpload& upload);

// ============================================================
//  handleUploaded — "UploadMixin" ka component-side helper
//
//  component ke andar:
//      updated() me ya action me:
//        auto result = nova::Live::handleUploaded(*this, "photo",
//                                                 get("photo"), "image|max:1024");
//        if (!result.ok) { ...errors dikhao... }
//
//  Property me descriptor JSON set hota hai aur rules chalte hain.
//  Errors component me nahi bheje jaate (core ka setMessages() ka
//  shape alag ho sakta hai) — result me wapas aate hain.
// ============================================================
UploadValidation handleUploaded(Component& component, const std::string& property,
                                const Json& descriptor, const std::string& rules = "");
UploadValidation handleUploaded(Component& component, const std::string& property,
                                const TemporaryUpload& upload, const std::string& rules = "");

} // namespace Live
} // namespace nova

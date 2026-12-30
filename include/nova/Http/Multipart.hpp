#pragma once

// ============================================================
//  nova::Http::Multipart — multipart/form-data parser
//
//  Request body me se form fields aur file uploads nikalta hai.
//  Binary safe hai (file ka data jaisa hai waisa hi rehta hai).
//
//  Usage:
//      nova::Http::MultipartForm form;
//      std::string error;
//      if (!nova::Http::MultipartForm::parseRequest(req, form, &error)) { ... }
//      std::string title = form.field("title");
//      const nova::Http::UploadedFile* f = form.file("avatar");
// ============================================================

#include <cstddef>
#include <map>
#include <string>
#include <vector>

#include <nova/Http/Request.hpp>

namespace nova {
namespace Http {

// ek uploaded file (form ke andar ka ek part)
struct UploadedFile {
    std::string field;          // form field ka naam
    std::string filename;       // client ne jo filename bheja (khali bhi ho sakta hai)
    std::string contentType;    // part ka Content-Type (default: application/octet-stream)
    std::string data;           // file ka raw bytes

    std::size_t size() const;
    bool empty() const;
};

class MultipartForm {
public:
    MultipartForm();

    // ---- parse ----
    // Content-Type header se boundary nikalta hai ("multipart/form-data; boundary=xyz")
    static bool boundaryFrom(const std::string& contentType, std::string& boundary);
    // poore body + content type se parse
    static bool parse(const std::string& body, const std::string& contentType,
                      MultipartForm& out, std::string* error = nullptr);
    // Request se seedha parse (content type + body dono request se)
    static bool parseRequest(const Request& request, MultipartForm& out, std::string* error = nullptr);

    // ---- fields ----
    const std::map<std::string, std::string>& fields() const;
    bool hasField(const std::string& name) const;
    std::string field(const std::string& name, const std::string& defaultValue = "") const;
    std::size_t fieldCount() const;
    MultipartForm& setField(const std::string& name, const std::string& value);

    // ---- files ----
    const std::vector<UploadedFile>& files() const;
    std::size_t fileCount() const;
    bool hasFile(const std::string& name) const;
    const UploadedFile* file(const std::string& name) const;          // pehla match
    std::vector<const UploadedFile*> filesFor(const std::string& name) const;
    MultipartForm& addFile(const UploadedFile& file);

    bool empty() const;
    void clear();

private:
    std::map<std::string, std::string> fields_;
    std::vector<UploadedFile> files_;
};

} // namespace Http
} // namespace nova

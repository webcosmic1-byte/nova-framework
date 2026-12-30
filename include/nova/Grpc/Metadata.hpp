#pragma once

#include <map>
#include <string>

namespace nova {
namespace Grpc {

// ============================================================
//  nova::Grpc::Metadata — call ke saath aane wale headers
//
//  HTTP/2 me jo non-pseudo headers aate hain (content-type, authorization,
//  x-request-id, ...) wahi yaha map ban ke aate hain. Keys lowercase hote
//  hain (HTTP/2 me header names already lowercase hote hain).
// ============================================================
using Metadata = std::map<std::string, std::string>;

// ek key nikalo, na mile to fallback
inline std::string metadataGet(const Metadata& metadata, const std::string& key,
                               const std::string& fallback = std::string())
{
    const auto it = metadata.find(key);
    if (it == metadata.end()) return fallback;
    return it->second;
}

inline bool metadataHas(const Metadata& metadata, const std::string& key)
{
    return metadata.find(key) != metadata.end();
}

} // namespace Grpc
} // namespace nova

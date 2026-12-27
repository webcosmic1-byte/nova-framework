#pragma once

#include <string>
#include <string_view>

namespace nova {

// ============================================================
//  nova::Gzip — gzip (.gz) compress / decompress (RFC 1952 + DEFLATE)
//
//  Usage:
//      std::string gz = nova::Gzip::compress("hello world");
//      std::string back = nova::Gzip::decompress(gz);   // "hello world"
//
//      nova::Gzip::compressFile("big.txt", "big.txt.gz");
//      nova::Gzip::decompressFile("big.txt.gz", "big.txt");
//
//  Galat / toota hua gzip -> nova::FormatError.
// ============================================================
class Gzip {
public:
    static std::string compress(std::string_view data);
    static std::string decompress(std::string_view gzipData);

    static bool compressFile(const std::string& inputPath, const std::string& outputPath);
    static bool decompressFile(const std::string& inputPath, const std::string& outputPath);
};

} // namespace nova

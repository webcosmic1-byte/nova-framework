// ============================================================
//  nova::Gzip — implementation (RFC 1952)
// ============================================================

#include <nova/Format/Gzip.hpp>
#include <nova/Format/FormatError.hpp>

#include "Deflate.hpp"

#include <cstdint>
#include <fstream>
#include <sstream>

namespace nova {

namespace {

void putLE32(std::string& out, std::uint32_t value)
{
    out += static_cast<char>(value & 0xFFu);
    out += static_cast<char>((value >> 8) & 0xFFu);
    out += static_cast<char>((value >> 16) & 0xFFu);
    out += static_cast<char>((value >> 24) & 0xFFu);
}

std::uint32_t readLE32(const std::string& data, std::size_t pos)
{
    return static_cast<std::uint32_t>(static_cast<std::uint8_t>(data[pos])) |
           (static_cast<std::uint32_t>(static_cast<std::uint8_t>(data[pos + 1])) << 8) |
           (static_cast<std::uint32_t>(static_cast<std::uint8_t>(data[pos + 2])) << 16) |
           (static_cast<std::uint32_t>(static_cast<std::uint8_t>(data[pos + 3])) << 24);
}

} // namespace

std::string Gzip::compress(std::string_view data)
{
    std::string out;
    out.reserve(data.size() + 32);

    // gzip header
    out += static_cast<char>(0x1F);
    out += static_cast<char>(0x8B);
    out += static_cast<char>(0x08);   // deflate
    out += static_cast<char>(0x00);   // flags
    out += static_cast<char>(0x00);   // mtime (4 bytes)
    out += static_cast<char>(0x00);
    out += static_cast<char>(0x00);
    out += static_cast<char>(0x00);
    out += static_cast<char>(0x00);   // XFL
    out += static_cast<char>(0x03);   // OS = Unix

    const std::string body(data);
    out += format_detail::deflateRaw(body);

    putLE32(out, format_detail::crc32(body.data(), body.size()));
    putLE32(out, static_cast<std::uint32_t>(body.size() & 0xFFFFFFFFu));
    return out;
}

std::string Gzip::decompress(std::string_view gzipData)
{
    const std::string data(gzipData);
    if (data.size() < 18) throw FormatError("Gzip::decompress: data bahut chhota");
    if (static_cast<std::uint8_t>(data[0]) != 0x1F || static_cast<std::uint8_t>(data[1]) != 0x8B) {
        throw FormatError("Gzip::decompress: gzip magic nahi mila");
    }
    if (static_cast<std::uint8_t>(data[2]) != 0x08) throw FormatError("Gzip::decompress: deflate method nahi hai");

    const std::uint8_t flags = static_cast<std::uint8_t>(data[3]);
    std::size_t pos = 10;

    if (flags & 0x04) {   // FEXTRA
        if (pos + 2 > data.size()) throw FormatError("Gzip::decompress: header adhura");
        const std::size_t extraLen = static_cast<std::uint8_t>(data[pos]) | (static_cast<std::uint8_t>(data[pos + 1]) << 8);
        pos += 2 + extraLen;
    }
    if (flags & 0x08) {   // FNAME
        while (pos < data.size() && data[pos] != '\0') ++pos;
        ++pos;
    }
    if (flags & 0x10) {   // FCOMMENT
        while (pos < data.size() && data[pos] != '\0') ++pos;
        ++pos;
    }
    if (flags & 0x02) pos += 2;   // FHCRC

    if (pos + 8 > data.size()) throw FormatError("Gzip::decompress: data adhura");

    const std::string body = data.substr(pos, data.size() - pos - 8);
    const std::string out = format_detail::inflateRaw(body);

    const std::size_t trailer = data.size() - 8;
    const std::uint32_t expectedCrc = readLE32(data, trailer);
    const std::uint32_t expectedSize = readLE32(data, trailer + 4);

    const std::uint32_t actualCrc = format_detail::crc32(out.data(), out.size());
    if (actualCrc != expectedCrc) throw FormatError("Gzip::decompress: CRC match nahi kiya");
    if ((static_cast<std::uint32_t>(out.size()) & 0xFFFFFFFFu) != expectedSize) {
        throw FormatError("Gzip::decompress: size match nahi kiya");
    }
    return out;
}

bool Gzip::compressFile(const std::string& inputPath, const std::string& outputPath)
{
    std::ifstream in(inputPath, std::ios::binary);
    if (!in) return false;
    std::ostringstream buffer;
    buffer << in.rdbuf();

    const std::string gz = compress(buffer.str());

    std::ofstream out(outputPath, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out.write(gz.data(), static_cast<std::streamsize>(gz.size()));
    return static_cast<bool>(out);
}

bool Gzip::decompressFile(const std::string& inputPath, const std::string& outputPath)
{
    std::ifstream in(inputPath, std::ios::binary);
    if (!in) return false;
    std::ostringstream buffer;
    buffer << in.rdbuf();

    const std::string plain = decompress(buffer.str());

    std::ofstream out(outputPath, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out.write(plain.data(), static_cast<std::streamsize>(plain.size()));
    return static_cast<bool>(out);
}

} // namespace nova

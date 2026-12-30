// ============================================================
//  nova::Zip — implementation (PKZIP format, deflate)
// ============================================================

#include <nova/Format/Zip.hpp>
#include <nova/Format/FormatError.hpp>

#include "Deflate.hpp"

#include <cstdint>
#include <fstream>
#include <sstream>

namespace nova {

namespace {

void put16(std::string& out, std::uint32_t value)
{
    out += static_cast<char>(value & 0xFFu);
    out += static_cast<char>((value >> 8) & 0xFFu);
}

void put32(std::string& out, std::uint32_t value)
{
    out += static_cast<char>(value & 0xFFu);
    out += static_cast<char>((value >> 8) & 0xFFu);
    out += static_cast<char>((value >> 16) & 0xFFu);
    out += static_cast<char>((value >> 24) & 0xFFu);
}

std::uint32_t get16(const std::string& data, std::size_t pos)
{
    return static_cast<std::uint32_t>(static_cast<std::uint8_t>(data[pos])) |
           (static_cast<std::uint32_t>(static_cast<std::uint8_t>(data[pos + 1])) << 8);
}

std::uint32_t get32(const std::string& data, std::size_t pos)
{
    return static_cast<std::uint32_t>(static_cast<std::uint8_t>(data[pos])) |
           (static_cast<std::uint32_t>(static_cast<std::uint8_t>(data[pos + 1])) << 8) |
           (static_cast<std::uint32_t>(static_cast<std::uint8_t>(data[pos + 2])) << 16) |
           (static_cast<std::uint32_t>(static_cast<std::uint8_t>(data[pos + 3])) << 24);
}

} // namespace

std::string Zip::writeBytes(const std::vector<Entry>& entries)
{
    std::string out;
    std::string centralDirectory;
    std::vector<std::uint32_t> offsets;
    offsets.reserve(entries.size());

    for (const auto& entry : entries) {
        offsets.push_back(static_cast<std::uint32_t>(out.size()));

        if (entry.name.size() > 0xFFFFu) throw FormatError("Zip::writeBytes: naam bahut lamba (>65535)");
        if (entry.data.size() > 0xFFFFFFFEu) throw FormatError("Zip::writeBytes: file 4 GiB se badi hai (ZIP64 support nahi)");
        if (entries.size() > 0xFFFFu) throw FormatError("Zip::writeBytes: 65535 se zyada entries (ZIP64 support nahi)");

        const std::string compressed = format_detail::deflateRaw(entry.data);
        if (compressed.size() > 0xFFFFFFFEu) throw FormatError("Zip::writeBytes: compressed data 4 GiB se badi hai");
        const std::uint32_t crc = format_detail::crc32(entry.data.data(), entry.data.size());

        // local file header
        put32(out, 0x04034b50u);
        put16(out, 20);                                       // version needed
        put16(out, 0);                                        // flags
        put16(out, 8);                                        // method = deflate
        put16(out, 0);                                        // mod time
        put16(out, 0);                                        // mod date
        put32(out, crc);
        put32(out, static_cast<std::uint32_t>(compressed.size()));
        put32(out, static_cast<std::uint32_t>(entry.data.size()));
        put16(out, static_cast<std::uint32_t>(entry.name.size()));
        put16(out, 0);                                        // extra length
        out += entry.name;
        out += compressed;

        // central directory entry
        put32(centralDirectory, 0x02014b50u);
        put16(centralDirectory, 20);                          // version made by
        put16(centralDirectory, 20);                          // version needed
        put16(centralDirectory, 0);                           // flags
        put16(centralDirectory, 8);                           // method
        put16(centralDirectory, 0);
        put16(centralDirectory, 0);
        put32(centralDirectory, crc);
        put32(centralDirectory, static_cast<std::uint32_t>(compressed.size()));
        put32(centralDirectory, static_cast<std::uint32_t>(entry.data.size()));
        put16(centralDirectory, static_cast<std::uint32_t>(entry.name.size()));
        put16(centralDirectory, 0);                           // extra
        put16(centralDirectory, 0);                           // comment
        put16(centralDirectory, 0);                           // disk number
        put16(centralDirectory, 0);                           // internal attrs
        put32(centralDirectory, 0);                           // external attrs
        put32(centralDirectory, offsets.back());
        centralDirectory += entry.name;
    }

    const std::uint32_t centralOffset = static_cast<std::uint32_t>(out.size());
    out += centralDirectory;

    // end of central directory
    put32(out, 0x06054b50u);
    put16(out, 0);
    put16(out, 0);
    put16(out, static_cast<std::uint32_t>(entries.size()));
    put16(out, static_cast<std::uint32_t>(entries.size()));
    put32(out, static_cast<std::uint32_t>(centralDirectory.size()));
    put32(out, centralOffset);
    put16(out, 0);   // comment length

    return out;
}

std::vector<Zip::Entry> Zip::readBytes(std::string_view bytes)
{
    const std::string data(bytes);
    if (data.size() < 22) throw FormatError("Zip::readBytes: data bahut chhota");

    // EOCD signature end se dhoondo
    std::size_t eocd = std::string::npos;
    for (std::size_t i = data.size() - 22 + 1; i-- > 0;) {
        if (get32(data, i) == 0x06054b50u) {
            eocd = i;
            break;
        }
    }
    if (eocd == std::string::npos) throw FormatError("Zip::readBytes: end of central directory nahi mila");

    const std::uint32_t total = get16(data, eocd + 10);
    const std::uint32_t centralSize = get32(data, eocd + 12);
    const std::uint32_t centralOffset = get32(data, eocd + 16);

    if (static_cast<std::size_t>(centralOffset) + centralSize > data.size()) throw FormatError("Zip::readBytes: central directory range se bahar");

    std::vector<Entry> entries;
    std::size_t pos = centralOffset;

    for (std::uint32_t i = 0; i < total; ++i) {
        if (pos > data.size() || data.size() - pos < 46 || get32(data, pos) != 0x02014b50u) {
            throw FormatError("Zip::readBytes: central directory entry galat");
        }
        const std::uint32_t method = get16(data, pos + 10);
        const std::uint32_t compressedSize = get32(data, pos + 20);
        const std::uint32_t uncompressedSize = get32(data, pos + 24);
        const std::uint32_t nameLen = get16(data, pos + 28);
        const std::uint32_t extraLen = get16(data, pos + 30);
        const std::uint32_t commentLen = get16(data, pos + 32);
        const std::uint32_t localOffset = get32(data, pos + 42);
        const std::uint32_t storedCrc = get32(data, pos + 16);

        if (nameLen > data.size() - pos - 46) throw FormatError("Zip::readBytes: name range se bahar");
        const std::string name = data.substr(pos + 46, nameLen);
        pos += 46 + nameLen + extraLen + commentLen;

        // local file header se data ka offset nikaalo
        if (static_cast<std::size_t>(localOffset) > data.size() || data.size() - localOffset < 30 ||
            get32(data, localOffset) != 0x04034b50u) {
            throw FormatError("Zip::readBytes: local header galat");
        }
        const std::uint32_t localNameLen = get16(data, localOffset + 26);
        const std::uint32_t localExtraLen = get16(data, localOffset + 28);
        const std::size_t dataStart = static_cast<std::size_t>(localOffset) + 30 + localNameLen + localExtraLen;

        if (dataStart > data.size() || compressedSize > data.size() - dataStart) throw FormatError("Zip::readBytes: file data range se bahar");

        const std::string raw = data.substr(dataStart, compressedSize);
        std::string content;

        if (method == 0) {
            content = raw;
        } else if (method == 8) {
            // inflate ko declared size se cap karo (decompression bomb se bachao)
            content = format_detail::inflateRaw(raw, static_cast<std::size_t>(uncompressedSize));
        } else {
            throw FormatError("Zip::readBytes: method support nahi hai: " + std::to_string(method));
        }

        // 0 ko "unknown" maan kar check skip karna galat tha (hostile archive 0 likh sakta hai)
        if (content.size() != static_cast<std::size_t>(uncompressedSize)) {
            throw FormatError("Zip::readBytes: size match nahi kiya: " + name);
        }

        // CRC-32 central directory me hai — payload se match karo
        const std::uint32_t actualCrc = format_detail::crc32(content.data(), content.size());
        if (storedCrc != actualCrc) {
            throw FormatError("Zip::readBytes: CRC match nahi kiya: " + name);
        }

        entries.push_back(Entry{name, content});
    }

    return entries;
}

bool Zip::write(const std::string& path, const std::vector<Entry>& entries)
{
    const std::string bytes = writeBytes(entries);
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    return static_cast<bool>(out);
}

std::vector<Zip::Entry> Zip::read(const std::string& path)
{
    std::ifstream in(path, std::ios::binary);
    if (!in) throw FormatError("Zip::read: file nahi khuli: " + path);
    std::ostringstream buffer;
    buffer << in.rdbuf();
    return readBytes(buffer.str());
}

std::vector<std::string> Zip::names(std::string_view bytes)
{
    std::vector<std::string> out;
    for (const auto& entry : readBytes(bytes)) out.push_back(entry.name);
    return out;
}

} // namespace nova

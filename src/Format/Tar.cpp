// ============================================================
//  nova::Tar — implementation (ustar)
// ============================================================

#include <nova/Format/Tar.hpp>
#include <nova/Format/FormatError.hpp>

#include <cstdint>
#include <cstring>
#include <fstream>
#include <sstream>

namespace nova {

namespace {

const std::size_t kBlock = 512;

std::string octal(std::uint64_t value, std::size_t width)
{
    std::string out(width, '0');
    out[width - 1] = '\0';   // aakhri byte NUL (tar jaisa)

    std::size_t pos = width - 1;
    do {
        if (pos == 0) break;
        out[--pos] = static_cast<char>('0' + (value & 7u));
        value >>= 3;
    } while (value > 0);
    // field bhar gaya par digits bache hue hain -> chupchap truncate mat karo
    if (value != 0) throw FormatError("Tar: size " + std::to_string(width) + "-byte octal field me fit nahi hota");
    return out;
}

std::uint64_t parseOctal(const std::string& data, std::size_t pos, std::size_t width)
{
    // POSIX: field leading spaces / NULs se pad ho sakta hai ("   1234\0")
    std::size_t i = 0;
    while (i < width && (data[pos + i] == ' ' || data[pos + i] == '\0')) ++i;
    std::uint64_t value = 0;
    for (; i < width; ++i) {
        const char ch = data[pos + i];
        if (ch == '\0' || ch == ' ') break;
        if (ch < '0' || ch > '7') throw FormatError("Tar: galat octal number");
        value = (value << 3) | static_cast<std::uint64_t>(ch - '0');
    }
    return value;
}

} // namespace

std::string Tar::writeBytes(const std::vector<Entry>& entries)
{
    std::string out;

    for (const auto& entry : entries) {
        std::string header(kBlock, '\0');

        if (entry.name.size() >= 100) throw FormatError("Tar: name 100 byte se lamba: " + entry.name);

        std::memcpy(&header[0], entry.name.data(), entry.name.size());
        const std::string mode = octal(0644, 8);
        std::memcpy(&header[100], mode.data(), 8);
        const std::string uid = octal(0, 8);
        std::memcpy(&header[108], uid.data(), 8);
        const std::string gid = octal(0, 8);
        std::memcpy(&header[116], gid.data(), 8);
        const std::string size = octal(entry.data.size(), 12);
        std::memcpy(&header[124], size.data(), 12);
        const std::string mtime = octal(0, 12);
        std::memcpy(&header[136], mtime.data(), 12);
        std::memcpy(&header[148], "        ", 8);   // checksum placeholder (spaces)
        header[156] = '0';                            // typeflag = regular file
        std::memcpy(&header[257], "ustar", 6);        // magic
        std::memcpy(&header[263], "00", 2);           // version

        // checksum: header ke saare bytes ka sum (unsigned)
        unsigned int checksum = 0;
        for (std::size_t i = 0; i < kBlock; ++i) checksum += static_cast<unsigned char>(header[i]);
        const std::string checksumText = octal(checksum, 7) + " ";
        std::memcpy(&header[148], checksumText.data(), 8);

        out += header;
        out += entry.data;

        const std::size_t padding = (kBlock - (entry.data.size() % kBlock)) % kBlock;
        out.append(padding, '\0');
    }

    // archive ke aakhir me 2 zero blocks
    out.append(kBlock * 2, '\0');
    return out;
}

std::vector<Tar::Entry> Tar::readBytes(std::string_view bytes)
{
    const std::string data(bytes);
    std::vector<Entry> entries;

    std::size_t pos = 0;
    while (pos + kBlock <= data.size()) {
        // khaali block -> archive khatam
        bool allZero = true;
        for (std::size_t i = 0; i < kBlock; ++i) {
            if (data[pos + i] != '\0') {
                allZero = false;
                break;
            }
        }
        if (allZero) break;

        std::size_t nameLen = 0;
        while (nameLen < 100 && data[pos + nameLen] != '\0') ++nameLen;
        const std::string name = data.substr(pos, nameLen);

        const std::uint64_t size = parseOctal(data, pos + 124, 12);
        const char typeflag = data[pos + 156];

        // header checksum (offset 148): checksum field ko 8 spaces maan kar saare bytes ka sum
        {
            const std::uint64_t stored = parseOctal(data, pos + 148, 8);
            std::uint64_t sum = 0;
            for (std::size_t i = 0; i < kBlock; ++i) {
                const unsigned char b = (i >= 148 && i < 156)
                                            ? static_cast<unsigned char>(' ')
                                            : static_cast<unsigned char>(data[pos + i]);
                sum += b;
            }
            if (sum != stored) throw FormatError("Tar: header checksum galat: " + name);
        }

        pos += kBlock;
        if (pos + size > data.size()) throw FormatError("Tar: file data adhura: " + name);

        if (typeflag == '0' || typeflag == '\0') {
            entries.push_back(Entry{name, data.substr(pos, static_cast<std::size_t>(size))});
        }

        pos += static_cast<std::size_t>(size);
        const std::size_t padding = (kBlock - (static_cast<std::size_t>(size) % kBlock)) % kBlock;
        pos += padding;
    }

    return entries;
}

bool Tar::write(const std::string& path, const std::vector<Entry>& entries)
{
    const std::string bytes = writeBytes(entries);
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    return static_cast<bool>(out);
}

std::vector<Tar::Entry> Tar::read(const std::string& path)
{
    std::ifstream in(path, std::ios::binary);
    if (!in) throw FormatError("Tar::read: file nahi khuli: " + path);
    std::ostringstream buffer;
    buffer << in.rdbuf();
    return readBytes(buffer.str());
}

} // namespace nova

// ============================================================
//  nova::BinaryWriter / BinaryReader — implementation
// ============================================================

#include <nova/Serial/Binary.hpp>
#include <nova/Format/FormatError.hpp>

#include <cstring>

namespace nova {

void BinaryWriter::writeBool(bool value) { writeUInt8(value ? 1 : 0); }
void BinaryWriter::writeInt8(std::int8_t value) { buffer_ += static_cast<char>(value); }
void BinaryWriter::writeUInt8(std::uint8_t value) { buffer_ += static_cast<char>(value); }

void BinaryWriter::writeInt16(std::int16_t value) { writeUInt16(static_cast<std::uint16_t>(value)); }
void BinaryWriter::writeUInt16(std::uint16_t value)
{
    buffer_ += static_cast<char>(value & 0xFFu);
    buffer_ += static_cast<char>((value >> 8) & 0xFFu);
}

void BinaryWriter::writeInt32(std::int32_t value) { writeUInt32(static_cast<std::uint32_t>(value)); }
void BinaryWriter::writeUInt32(std::uint32_t value)
{
    for (int i = 0; i < 4; ++i) buffer_ += static_cast<char>((value >> (i * 8)) & 0xFFu);
}

void BinaryWriter::writeInt64(std::int64_t value) { writeUInt64(static_cast<std::uint64_t>(value)); }
void BinaryWriter::writeUInt64(std::uint64_t value)
{
    for (int i = 0; i < 8; ++i) buffer_ += static_cast<char>((value >> (i * 8)) & 0xFFu);
}

void BinaryWriter::writeFloat(float value)
{
    std::uint32_t bits = 0;
    std::memcpy(&bits, &value, 4);
    writeUInt32(bits);
}

void BinaryWriter::writeDouble(double value)
{
    std::uint64_t bits = 0;
    std::memcpy(&bits, &value, 8);
    writeUInt64(bits);
}

void BinaryWriter::writeBytes(const void* data, std::size_t size)
{
    buffer_.append(static_cast<const char*>(data), size);
}

void BinaryWriter::writeString(std::string_view text)
{
    writeUInt32(static_cast<std::uint32_t>(text.size()));
    buffer_.append(text.data(), text.size());
}

void BinaryWriter::writeCString(std::string_view text)
{
    buffer_.append(text.data(), text.size());
    buffer_ += '\0';
}

void BinaryWriter::writeVarInt(std::uint64_t value)
{
    while (value >= 0x80) {
        buffer_ += static_cast<char>((value & 0x7Fu) | 0x80u);
        value >>= 7;
    }
    buffer_ += static_cast<char>(value);
}

// ============================================================
//  BinaryReader
// ============================================================

BinaryReader::BinaryReader(std::string_view data) : data_(data) {}

void BinaryReader::need(std::size_t count) const
{
    if (pos_ + count > data_.size()) throw FormatError("BinaryReader: data adhura");
}

void BinaryReader::seek(std::size_t pos)
{
    if (pos > data_.size()) throw FormatError("BinaryReader: seek range se bahar");
    pos_ = pos;
}

bool BinaryReader::readBool() { return readUInt8() != 0; }

std::int8_t BinaryReader::readInt8()
{
    need(1);
    return static_cast<std::int8_t>(data_[pos_++]);
}

std::uint8_t BinaryReader::readUInt8()
{
    need(1);
    return static_cast<std::uint8_t>(data_[pos_++]);
}

std::int16_t BinaryReader::readInt16() { return static_cast<std::int16_t>(readUInt16()); }

std::uint16_t BinaryReader::readUInt16()
{
    need(2);
    const std::uint16_t value = static_cast<std::uint16_t>(static_cast<std::uint8_t>(data_[pos_])) |
                                (static_cast<std::uint16_t>(static_cast<std::uint8_t>(data_[pos_ + 1])) << 8);
    pos_ += 2;
    return value;
}

std::int32_t BinaryReader::readInt32() { return static_cast<std::int32_t>(readUInt32()); }

std::uint32_t BinaryReader::readUInt32()
{
    need(4);
    std::uint32_t value = 0;
    for (int i = 0; i < 4; ++i) value |= static_cast<std::uint32_t>(static_cast<std::uint8_t>(data_[pos_ + static_cast<std::size_t>(i)])) << (i * 8);
    pos_ += 4;
    return value;
}

std::int64_t BinaryReader::readInt64() { return static_cast<std::int64_t>(readUInt64()); }

std::uint64_t BinaryReader::readUInt64()
{
    need(8);
    std::uint64_t value = 0;
    for (int i = 0; i < 8; ++i) value |= static_cast<std::uint64_t>(static_cast<std::uint8_t>(data_[pos_ + static_cast<std::size_t>(i)])) << (i * 8);
    pos_ += 8;
    return value;
}

float BinaryReader::readFloat()
{
    const std::uint32_t bits = readUInt32();
    float value = 0;
    std::memcpy(&value, &bits, 4);
    return value;
}

double BinaryReader::readDouble()
{
    const std::uint64_t bits = readUInt64();
    double value = 0;
    std::memcpy(&value, &bits, 8);
    return value;
}

std::string BinaryReader::readBytes(std::size_t size)
{
    need(size);
    std::string out(data_.substr(pos_, size));
    pos_ += size;
    return out;
}

std::string BinaryReader::readString()
{
    const std::uint32_t length = readUInt32();
    return readBytes(length);
}

std::string BinaryReader::readCString()
{
    const std::size_t end = data_.find('\0', pos_);
    if (end == std::string_view::npos) throw FormatError("BinaryReader: C-string ka NUL nahi mila");
    std::string out(data_.substr(pos_, end - pos_));
    pos_ = end + 1;
    return out;
}

std::uint64_t BinaryReader::readVarInt()
{
    std::uint64_t result = 0;
    int shift = 0;
    while (true) {
        need(1);
        const auto byte = static_cast<std::uint8_t>(data_[pos_++]);
        result |= static_cast<std::uint64_t>(byte & 0x7Fu) << shift;
        if ((byte & 0x80u) == 0) return result;
        shift += 7;
        if (shift > 63) throw FormatError("BinaryReader: varint bahut lamba");
    }
}

} // namespace nova

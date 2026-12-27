#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace nova {

// ============================================================
//  nova::BinaryWriter — binary format me likhna (little-endian default)
//
//  Usage:
//      nova::BinaryWriter w;
//      w.writeInt32(42);
//      w.writeString("Nova");
//      w.writeBool(true);
//      w.writeDouble(1.5);
//      std::string bytes = w.data();
//
//      nova::BinaryReader r(bytes);
//      int a = r.readInt32();          // 42
//      std::string s = r.readString(); // "Nova"
//      // galat / adhura data -> nova::FormatError
// ============================================================
class BinaryWriter {
public:
    BinaryWriter() = default;

    void writeBool(bool value);
    void writeInt8(std::int8_t value);
    void writeUInt8(std::uint8_t value);
    void writeInt16(std::int16_t value);
    void writeUInt16(std::uint16_t value);
    void writeInt32(std::int32_t value);
    void writeUInt32(std::uint32_t value);
    void writeInt64(std::int64_t value);
    void writeUInt64(std::uint64_t value);
    void writeFloat(float value);
    void writeDouble(double value);

    void writeBytes(const void* data, std::size_t size);
    void writeString(std::string_view text);     // length (uint32) + bytes
    void writeCString(std::string_view text);    // NUL-terminated

    void writeVarInt(std::uint64_t value);       // 7-bit chunks (protobuf style)

    const std::string& data() const { return buffer_; }
    std::size_t size() const { return buffer_.size(); }
    void clear() { buffer_.clear(); }
    void reserve(std::size_t n) { buffer_.reserve(n); }

private:
    std::string buffer_;
};

// ============================================================
//  nova::BinaryReader — BinaryWriter ka ulta
// ============================================================
class BinaryReader {
public:
    explicit BinaryReader(std::string_view data);

    bool eof() const { return pos_ >= data_.size(); }
    std::size_t remaining() const { return data_.size() - pos_; }
    std::size_t position() const { return pos_; }
    void seek(std::size_t pos);

    bool readBool();
    std::int8_t readInt8();
    std::uint8_t readUInt8();
    std::int16_t readInt16();
    std::uint16_t readUInt16();
    std::int32_t readInt32();
    std::uint32_t readUInt32();
    std::int64_t readInt64();
    std::uint64_t readUInt64();
    float readFloat();
    double readDouble();

    std::string readBytes(std::size_t size);
    std::string readString();     // uint32 length + bytes
    std::string readCString();    // NUL tak
    std::uint64_t readVarInt();

private:
    std::string_view data_;
    std::size_t pos_ = 0;

    void need(std::size_t count) const;
};

} // namespace nova

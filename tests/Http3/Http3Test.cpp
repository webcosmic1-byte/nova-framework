// ============================================================
//  nova::Http3 self-check
//  (QUIC varint, HTTP/3 frames, SETTINGS, QPACK, request/response
//   mapping, Alt-Svc, aur loopback client->server->client exchange)
// ============================================================

#include <nova/Http3.hpp>
#include <nova/Test.hpp>

#include <cstdint>
#include <string>
#include <vector>

using namespace nova;
using namespace nova::Http3;

namespace {

std::string hex(const std::string& bytes)
{
    static const char* digits = "0123456789abcdef";
    std::string out;
    for (unsigned char c : bytes) {
        out.push_back(digits[(c >> 4) & 0x0Fu]);
        out.push_back(digits[c & 0x0Fu]);
    }
    return out;
}

// RFC 9000 Appendix A ke test vectors
void testVarint()
{
    // 1-byte
    NOVA_CHECK_EQ(varintLength(0), static_cast<std::size_t>(1));
    NOVA_CHECK_EQ(varintLength(63), static_cast<std::size_t>(1));
    NOVA_CHECK_EQ(varintLength(64), static_cast<std::size_t>(2));
    NOVA_CHECK_EQ(varintLength(16383), static_cast<std::size_t>(2));
    NOVA_CHECK_EQ(varintLength(16384), static_cast<std::size_t>(4));
    NOVA_CHECK_EQ(varintLength(1073741823ULL), static_cast<std::size_t>(4));
    NOVA_CHECK_EQ(varintLength(1073741824ULL), static_cast<std::size_t>(8));
    NOVA_CHECK_EQ(varintLength(kVarintMax), static_cast<std::size_t>(8));

    // RFC 9000 A.1 vectors
    NOVA_CHECK_STR_EQ(hex(encodeVarint(151288809941952652ULL)), "c2197c5eff14e88c");
    NOVA_CHECK_STR_EQ(hex(encodeVarint(494878333ULL)), "9d7f3e7d");
    NOVA_CHECK_STR_EQ(hex(encodeVarint(43ULL)), "2b");
    NOVA_CHECK_STR_EQ(hex(encodeVarint(37ULL)), "25");
    NOVA_CHECK_STR_EQ(hex(encodeVarint(15293ULL)), "7bbd");
    NOVA_CHECK_STR_EQ(hex(encodeVarint(16383ULL)), "7fff");
    NOVA_CHECK_STR_EQ(hex(encodeVarint(16384ULL)), "80004000");
    NOVA_CHECK_STR_EQ(hex(encodeVarint(kVarintMax)), "ffffffffffffffff");

    // round-trip: har size class
    const std::uint64_t values[] = {0ULL, 1ULL, 37ULL, 63ULL, 64ULL, 16383ULL, 16384ULL,
                                    1073741823ULL, 1073741824ULL, 151288809941952652ULL,
                                    kVarintMax};
    for (std::uint64_t value : values) {
        const std::string encoded = encodeVarint(value);
        NOVA_CHECK_EQ(encoded.size(), varintLength(value));
        std::size_t pos = 0;
        std::uint64_t decoded = 0;
        const VarintStatus status = decodeVarint(encoded, pos, decoded);
        NOVA_CHECK_TRUE(status == VarintStatus::Ok);
        NOVA_CHECK_EQ(decoded, value);
        NOVA_CHECK_EQ(pos, encoded.size());
    }

    // kVarintMax se bada — encode nahi hona chahiye
    NOVA_CHECK_STR_EQ(encodeVarint(kVarintMax + 1), std::string());
    std::string out;
    NOVA_CHECK_FALSE(encodeVarint(kVarintMax + 1, out));
    NOVA_CHECK_TRUE(out.empty());

    // incomplete: 2-byte varint ka sirf pehla byte
    const std::string twoByte = encodeVarint(15293ULL);      // 7bbd
    std::size_t pos = 0;
    std::uint64_t value = 0;
    NOVA_CHECK_TRUE(decodeVarint(twoByte.substr(0, 1), pos, value) == VarintStatus::Incomplete);
    NOVA_CHECK_EQ(pos, static_cast<std::size_t>(0));          // pos nahi badla
    NOVA_CHECK_TRUE(decodeVarint("", pos, value) == VarintStatus::Incomplete);

    // 4-byte varint ke 3 bytes
    const std::string fourByte = encodeVarint(16384ULL);      // 80004000
    pos = 0;
    NOVA_CHECK_TRUE(decodeVarint(fourByte.substr(0, 3), pos, value) == VarintStatus::Incomplete);
    NOVA_CHECK_EQ(pos, static_cast<std::size_t>(0));

    // 8-byte varint ke 7 bytes
    const std::string eightByte = encodeVarint(151288809941952652ULL);
    pos = 0;
    NOVA_CHECK_TRUE(decodeVarint(eightByte.substr(0, 7), pos, value) == VarintStatus::Incomplete);
    pos = 0;
    NOVA_CHECK_TRUE(tryDecodeVarint(eightByte, pos, value));
    NOVA_CHECK_EQ(value, 151288809941952652ULL);

    // stream me do varint ek ke baad ek
    std::string stream = encodeVarint(7) + encodeVarint(15293ULL) + encodeVarint(0);
    pos = 0;
    std::uint64_t a = 0;
    std::uint64_t b = 0;
    std::uint64_t c = 0;
    NOVA_CHECK_TRUE(tryDecodeVarint(stream, pos, a));
    NOVA_CHECK_TRUE(tryDecodeVarint(stream, pos, b));
    NOVA_CHECK_TRUE(tryDecodeVarint(stream, pos, c));
    NOVA_CHECK_EQ(a, static_cast<std::uint64_t>(7));
    NOVA_CHECK_EQ(b, static_cast<std::uint64_t>(15293));
    NOVA_CHECK_EQ(c, static_cast<std::uint64_t>(0));
    NOVA_CHECK_EQ(pos, stream.size());
}

void testFrames()
{
    // frame header: type varint + length varint
    const std::string header = encodeFrameHeader(0x4, 6);
    NOVA_CHECK_STR_EQ(hex(header), "0406");

    std::string pos = header;
    std::size_t at = 0;
    std::uint64_t type = 0;
    std::uint64_t length = 0;
    NOVA_CHECK_TRUE(decodeFrameHeader(pos, at, type, length));
    NOVA_CHECK_EQ(type, static_cast<std::uint64_t>(4));
    NOVA_CHECK_EQ(length, static_cast<std::uint64_t>(6));
    NOVA_CHECK_EQ(at, header.size());

    // header adhura
    at = 0;
    NOVA_CHECK_FALSE(decodeFrameHeader(header.substr(0, 1), at, type, length));

    // DATA frame round-trip
    const std::string dataFrame = encodeDataFrame("hello");
    NOVA_CHECK_STR_EQ(hex(dataFrame), "000568656c6c6f");

    FrameReader reader;
    reader.feed(dataFrame);
    Frame frame;
    NOVA_CHECK_TRUE(reader.next(frame));
    NOVA_CHECK_TRUE(frame.is(FrameType::Data));
    NOVA_CHECK_STR_EQ(frame.payload, "hello");
    NOVA_CHECK_FALSE(reader.next(frame));

    // adhura frame: pehle 3 bytes, phir baaki
    FrameReader partial;
    partial.feed(dataFrame.substr(0, 3));
    NOVA_CHECK_FALSE(partial.next(frame));
    NOVA_CHECK_EQ(partial.buffered(), static_cast<std::size_t>(3));
    partial.feed(dataFrame.substr(3));
    NOVA_CHECK_TRUE(partial.next(frame));
    NOVA_CHECK_STR_EQ(frame.payload, "hello");
    NOVA_CHECK_EQ(partial.buffered(), static_cast<std::size_t>(0));

    // do frame ek hi feed me
    FrameReader two;
    two.feed(encodeHeadersFrame("abc") + encodeDataFrame("xyz"));
    NOVA_CHECK_TRUE(two.next(frame));
    NOVA_CHECK_TRUE(frame.is(FrameType::Headers));
    NOVA_CHECK_STR_EQ(frame.payload, "abc");
    NOVA_CHECK_TRUE(two.next(frame));
    NOVA_CHECK_TRUE(frame.is(FrameType::Data));
    NOVA_CHECK_STR_EQ(frame.payload, "xyz");
    NOVA_CHECK_FALSE(two.next(frame));

    // unknown frame type (0x21 = GREASE-ish) skip
    const std::string unknownFrame = encodeFrame(0x21, "junk");
    FrameReader skipping;
    skipping.feed(unknownFrame + encodeDataFrame("real"));
    std::size_t skipped = 0;
    NOVA_CHECK_TRUE(skipping.nextKnown(frame, &skipped));
    NOVA_CHECK_EQ(skipped, static_cast<std::size_t>(1));
    NOVA_CHECK_TRUE(frame.is(FrameType::Data));
    NOVA_CHECK_STR_EQ(frame.payload, "real");
    NOVA_CHECK_FALSE(FrameReader::isKnownType(0x21));
    NOVA_CHECK_TRUE(FrameReader::isKnownType(0x0));
    NOVA_CHECK_TRUE(FrameReader::isKnownType(0xd));

    // GOAWAY / MAX_PUSH_ID / CANCEL_PUSH payload ek varint
    FrameReader misc;
    misc.feed(encodeGoawayFrame(4) + encodeMaxPushIdFrame(7) + encodeCancelPushFrame(1));
    NOVA_CHECK_TRUE(misc.next(frame));
    NOVA_CHECK_TRUE(frame.is(FrameType::Goaway));
    NOVA_CHECK_STR_EQ(hex(frame.payload), "04");
    NOVA_CHECK_TRUE(misc.next(frame));
    NOVA_CHECK_TRUE(frame.is(FrameType::MaxPushId));
    NOVA_CHECK_STR_EQ(hex(frame.payload), "07");
    NOVA_CHECK_TRUE(misc.next(frame));
    NOVA_CHECK_TRUE(frame.is(FrameType::CancelPush));
    NOVA_CHECK_STR_EQ(hex(frame.payload), "01");

    NOVA_CHECK_STR_EQ(std::string(frameTypeName(0x4)), "SETTINGS");
    NOVA_CHECK_STR_EQ(std::string(frameTypeName(0x7)), "GOAWAY");
    NOVA_CHECK_STR_EQ(std::string(frameTypeName(0x99)), "UNKNOWN");
}

void testSettings()
{
    Settings settings;
    settings.qpackMaxTableCapacity = 4096;
    settings.maxFieldSectionSize = 65536;
    settings.qpackBlockedStreams = 16;
    settings.set(0x33, 0x77);      // unknown setting

    const std::string payload = encodeSettings(settings);
    NOVA_CHECK_FALSE(payload.empty());

    Settings parsed;
    NOVA_CHECK_TRUE(decodeSettings(payload, parsed));
    NOVA_CHECK_EQ(parsed.qpackMaxTableCapacity, static_cast<std::uint64_t>(4096));
    NOVA_CHECK_EQ(parsed.maxFieldSectionSize, static_cast<std::uint64_t>(65536));
    NOVA_CHECK_EQ(parsed.qpackBlockedStreams, static_cast<std::uint64_t>(16));
    // unknown setting ignore hoti hai (par record reh jati hai)
    NOVA_CHECK_EQ(parsed.unknown.size(), static_cast<std::size_t>(1));
    NOVA_CHECK_EQ(parsed.get(0x33), static_cast<std::uint64_t>(0x77));

    // SETTINGS frame ke andar
    const std::string frameBytes = encodeSettingsFrame(settings);
    FrameReader reader;
    reader.feed(frameBytes);
    Frame frame;
    NOVA_CHECK_TRUE(reader.next(frame));
    NOVA_CHECK_TRUE(frame.is(FrameType::Settings));
    Settings fromFrame;
    NOVA_CHECK_TRUE(decodeSettings(frame.payload, fromFrame));
    NOVA_CHECK_EQ(fromFrame.qpackMaxTableCapacity, static_cast<std::uint64_t>(4096));

    // khaali settings
    Settings empty;
    NOVA_CHECK_STR_EQ(encodeSettings(empty), std::string());
    Settings parsedEmpty;
    NOVA_CHECK_TRUE(decodeSettings("", parsedEmpty));
    NOVA_CHECK_EQ(parsedEmpty.qpackMaxTableCapacity, static_cast<std::uint64_t>(0));

    // corrupt payload (adhura value)
    Settings bad;
    const std::string oneByte = encodeVarint(0x1);
    NOVA_CHECK_FALSE(decodeSettings(oneByte, bad));

    // value bade wale setting id ka varint 2-byte hota hai
    Settings big;
    big.qpackMaxTableCapacity = 16384;
    const std::string bigPayload = encodeSettings(big);
    NOVA_CHECK_STR_EQ(hex(bigPayload), "0180004000");   // 16384 = 4-byte varint
    Settings bigParsed;
    NOVA_CHECK_TRUE(decodeSettings(bigPayload, bigParsed));
    NOVA_CHECK_EQ(bigParsed.qpackMaxTableCapacity, static_cast<std::uint64_t>(16384));
}

void testQpackStatic()
{
    NOVA_CHECK_EQ(Qpack::staticTableSize(), static_cast<std::size_t>(99));
    NOVA_CHECK_EQ(Qpack::kStaticTableSize, static_cast<std::size_t>(99));
    NOVA_CHECK_EQ(Qpack::staticTable().size(), static_cast<std::size_t>(99));

    Qpack::Field field;
    NOVA_CHECK_TRUE(Qpack::staticEntry(0, field));
    NOVA_CHECK_STR_EQ(field.name, ":authority");
    NOVA_CHECK_STR_EQ(field.value, "");

    NOVA_CHECK_TRUE(Qpack::staticEntry(1, field));
    NOVA_CHECK_STR_EQ(field.name, ":path");
    NOVA_CHECK_STR_EQ(field.value, "/");

    NOVA_CHECK_TRUE(Qpack::staticEntry(17, field));
    NOVA_CHECK_STR_EQ(field.name, ":method");
    NOVA_CHECK_STR_EQ(field.value, "GET");

    NOVA_CHECK_TRUE(Qpack::staticEntry(23, field));
    NOVA_CHECK_STR_EQ(field.name, ":scheme");
    NOVA_CHECK_STR_EQ(field.value, "https");

    NOVA_CHECK_TRUE(Qpack::staticEntry(25, field));
    NOVA_CHECK_STR_EQ(field.name, ":status");
    NOVA_CHECK_STR_EQ(field.value, "200");

    NOVA_CHECK_TRUE(Qpack::staticEntry(98, field));
    NOVA_CHECK_STR_EQ(field.name, "x-frame-options");
    NOVA_CHECK_STR_EQ(field.value, "sameorigin");

    NOVA_CHECK_FALSE(Qpack::staticEntry(99, field));

    NOVA_CHECK_EQ(Qpack::findStatic(":method", "GET"), 17);
    NOVA_CHECK_EQ(Qpack::findStatic(":status", "404"), 27);
    NOVA_CHECK_EQ(Qpack::findStatic("accept-encoding", "gzip, deflate, br"), 31);
    NOVA_CHECK_EQ(Qpack::findStatic(":method", "BREW"), -1);
    NOVA_CHECK_EQ(Qpack::findStaticName(":method"), 15);
    NOVA_CHECK_EQ(Qpack::findStaticName("x-nope"), -1);

    // har static entry apne aap me unique index par milti hai
    for (std::size_t i = 0; i < Qpack::staticTableSize(); ++i) {
        Qpack::Field entry;
        NOVA_CHECK_TRUE(Qpack::staticEntry(i, entry));
        NOVA_CHECK_FALSE(entry.name.empty());
        NOVA_CHECK_TRUE(Qpack::findStaticName(entry.name) >= 0);
    }
}

void testQpackEncodeDecode()
{
    // 1) static-only field section
    Qpack::Encoder encoder;
    Qpack::Decoder decoder;
    NOVA_CHECK_EQ(encoder.maxTableCapacity(), static_cast<std::size_t>(0));

    std::vector<Qpack::Field> fields;
    fields.emplace_back(":method", "GET");
    fields.emplace_back(":scheme", "https");
    fields.emplace_back(":path", "/");
    fields.emplace_back(":authority", "example.com");

    const std::string block = encoder.encode(fields);
    NOVA_CHECK_FALSE(block.empty());
    NOVA_CHECK_EQ(encoder.lastRequiredInsertCount(), static_cast<std::uint64_t>(0));
    // prefix: RIC = 0, DeltaBase = 0
    NOVA_CHECK_STR_EQ(hex(block.substr(0, 2)), "0000");

    std::vector<Qpack::Field> decoded;
    NOVA_CHECK_TRUE(decoder.decode(block, decoded));
    NOVA_CHECK_EQ(decoded.size(), fields.size());
    for (std::size_t i = 0; i < fields.size() && i < decoded.size(); ++i) {
        NOVA_CHECK_TRUE(decoded[i] == fields[i]);
    }

    // 2) indexed static field line ka pehla byte: 1 T=1 index=17 -> 0xC0 | 17
    const std::string getBlock = encoder.encode({Qpack::Field(":method", "GET")});
    NOVA_CHECK_STR_EQ(hex(getBlock), "0000d1");

    // 3) literal with static name reference: ":path" /custom (name index 1 -> 0x51)
    const std::string custom = encoder.encode({Qpack::Field(":path", "/custom")});
    NOVA_CHECK_STR_EQ(hex(custom.substr(0, 2)), "0000");
    NOVA_CHECK_EQ(static_cast<unsigned char>(custom[2]), 0x51u);
    NOVA_CHECK_EQ(static_cast<unsigned char>(custom[3]), 0x07u);   // length 7, no huffman

    std::vector<Qpack::Field> customOut;
    NOVA_CHECK_TRUE(decoder.decode(custom, customOut));
    NOVA_CHECK_EQ(customOut.size(), static_cast<std::size_t>(1));
    NOVA_CHECK_STR_EQ(customOut[0].name, ":path");
    NOVA_CHECK_STR_EQ(customOut[0].value, "/custom");

    // 4) literal with literal name (koi static match nahi)
    const std::string literal = encoder.encode({Qpack::Field("x-trace-id", "abc-123")});
    std::vector<Qpack::Field> literalOut;
    NOVA_CHECK_TRUE(decoder.decode(literal, literalOut));
    NOVA_CHECK_EQ(literalOut.size(), static_cast<std::size_t>(1));
    NOVA_CHECK_STR_EQ(literalOut[0].name, "x-trace-id");
    NOVA_CHECK_STR_EQ(literalOut[0].value, "abc-123");

    // 5) Huffman name + value
    Qpack::Encoder huffEncoder;
    huffEncoder.setHuffman(true);
    const std::string huffBlock = huffEncoder.encode(
        {Qpack::Field("x-custom-header", "some-value-here")});
    std::vector<Qpack::Field> huffOut;
    NOVA_CHECK_TRUE(decoder.decode(huffBlock, huffOut));
    NOVA_CHECK_EQ(huffOut.size(), static_cast<std::size_t>(1));
    NOVA_CHECK_STR_EQ(huffOut[0].name, "x-custom-header");
    NOVA_CHECK_STR_EQ(huffOut[0].value, "some-value-here");
    // Huffman flag literal-name me 0x08 hota hai
    NOVA_CHECK_TRUE((static_cast<unsigned char>(huffBlock[2]) & 0x28u) == 0x28u);
    // wahi field bina Huffman ke encode karo — Huffman chhota hona chahiye
    Qpack::Encoder rawEncoder;
    const std::string rawBlock = rawEncoder.encode(
        {Qpack::Field("x-custom-header", "some-value-here")});
    NOVA_CHECK_TRUE(huffBlock.size() < rawBlock.size());

    // 6) corrupt block: prefix ke baad galat representation
    std::vector<Qpack::Field> badOut;
    NOVA_CHECK_FALSE(decoder.decode(std::string("\x00\x00", 2) + std::string("\x00", 1), badOut));
    NOVA_CHECK_TRUE(badOut.empty());
    NOVA_CHECK_FALSE(decoder.decode(std::string("\x00", 1), badOut));   // prefix adhura

    // 7) RIC > 0 par section acknowledgment decoder stream me aata hai
    Qpack::Decoder ackDecoder(4096);
    std::vector<Qpack::Field> ackOut;
    NOVA_CHECK_TRUE(ackDecoder.decode(encoder.encode(fields), ackOut));
    NOVA_CHECK_STR_EQ(ackDecoder.takeDecoderStream(), std::string());   // static-only -> ack nahi
    NOVA_CHECK_STR_EQ(Qpack::DecoderInstruction::sectionAcknowledgement(4),
                      std::string("\x84", 1));
    NOVA_CHECK_STR_EQ(Qpack::DecoderInstruction::streamCancellation(4),
                      std::string("\x44", 1));
    NOVA_CHECK_STR_EQ(Qpack::DecoderInstruction::insertCountIncrement(2),
                      std::string("\x02", 1));
}

void testQpackDynamic()
{
    // dynamic table: insert / size / evict / lookup
    Qpack::DynamicTable table(0);
    NOVA_CHECK_FALSE(table.insert("a", "b"));        // capacity 0 -> insert nahi
    NOVA_CHECK_EQ(table.count(), static_cast<std::size_t>(0));
    NOVA_CHECK_EQ(table.insertCount(), static_cast<std::uint64_t>(0));

    table.setCapacity(64);
    NOVA_CHECK_TRUE(table.insert("a", "b"));         // 1 + 1 + 32 = 34 bytes
    NOVA_CHECK_EQ(table.count(), static_cast<std::size_t>(1));
    NOVA_CHECK_EQ(table.size(), static_cast<std::size_t>(34));
    NOVA_CHECK_EQ(table.insertCount(), static_cast<std::uint64_t>(1));

    Qpack::Field entry;
    NOVA_CHECK_TRUE(table.lookup(0, entry));
    NOVA_CHECK_STR_EQ(entry.name, "a");
    NOVA_CHECK_STR_EQ(entry.value, "b");
    NOVA_CHECK_FALSE(table.lookup(1, entry));

    NOVA_CHECK_TRUE(table.insert("c", "d"));         // 68 > 64 -> purani evict
    NOVA_CHECK_EQ(table.count(), static_cast<std::size_t>(1));
    NOVA_CHECK_EQ(table.droppedCount(), static_cast<std::uint64_t>(1));
    NOVA_CHECK_FALSE(table.lookup(0, entry));
    NOVA_CHECK_TRUE(table.lookup(1, entry));
    NOVA_CHECK_STR_EQ(entry.name, "c");

    table.setCapacity(32);
    NOVA_CHECK_EQ(table.count(), static_cast<std::size_t>(0));
    NOVA_CHECK_EQ(table.size(), static_cast<std::size_t>(0));

    // entry capacity se badi -> table khaali, insert fail
    Qpack::DynamicTable small(10);
    NOVA_CHECK_FALSE(small.insert("long-name", "long-value"));
    NOVA_CHECK_EQ(small.count(), static_cast<std::size_t>(0));

    // ---- encoder + decoder milke dynamic table use karte hain ----
    Qpack::Encoder encoder;
    Qpack::Decoder decoder(4096);
    decoder.setMaxTableCapacity(4096);

    encoder.setMaxTableCapacity(4096);
    const std::string capacityInstruction = encoder.encoderStream();
    NOVA_CHECK_FALSE(capacityInstruction.empty());
    NOVA_CHECK_TRUE(decoder.feedEncoderStream(capacityInstruction));

    const std::string insertInstruction = encoder.insert("x-token", "abc123");
    NOVA_CHECK_FALSE(insertInstruction.empty());
    NOVA_CHECK_TRUE(decoder.feedEncoderStream(insertInstruction));
    NOVA_CHECK_EQ(encoder.table().count(), static_cast<std::size_t>(1));
    NOVA_CHECK_EQ(decoder.table().count(), static_cast<std::size_t>(1));
    NOVA_CHECK_STR_EQ(decoder.table().lookup(0, entry) ? entry.value : std::string(), "abc123");

    // ab encode me wahi field dynamic index se jana chahiye
    std::vector<Qpack::Field> fields;
    fields.emplace_back("x-token", "abc123");
    fields.emplace_back(":method", "POST");
    fields.emplace_back("x-new", "value");
    const std::string block = encoder.encode(fields);
    NOVA_CHECK_EQ(encoder.lastRequiredInsertCount(), static_cast<std::uint64_t>(1));

    std::vector<Qpack::Field> out;
    NOVA_CHECK_TRUE(decoder.decode(block, out));
    NOVA_CHECK_EQ(out.size(), fields.size());
    for (std::size_t i = 0; i < fields.size() && i < out.size(); ++i) {
        NOVA_CHECK_TRUE(out[i] == fields[i]);
    }
    // dynamic section ka ack decoder stream me aa gaya
    NOVA_CHECK_FALSE(decoder.takeDecoderStream().empty());

    // Duplicate instruction
    const std::string dupInstruction = encoder.duplicate(0);
    NOVA_CHECK_FALSE(dupInstruction.empty());
    NOVA_CHECK_TRUE(decoder.feedEncoderStream(dupInstruction));
    NOVA_CHECK_EQ(decoder.table().count(), static_cast<std::size_t>(2));

    // capacity se zyada ka Set Dynamic Table Capacity -> error
    Qpack::Decoder strict(64);
    NOVA_CHECK_FALSE(strict.feedEncoderStream(Qpack::EncoderInstruction::setDynamicTableCapacity(4096)));
    NOVA_CHECK_TRUE(strict.feedEncoderStream(Qpack::EncoderInstruction::setDynamicTableCapacity(64)));

    // corrupt instruction: Insert With Name Reference static index bahar
    Qpack::Decoder corrupt(4096);
    NOVA_CHECK_FALSE(corrupt.feedEncoderStream(
        Qpack::EncoderInstruction::insertWithNameReference(true, 200, "v")));

    // adhuri instruction bachi rahni chahiye
    Qpack::Decoder partial(4096);
    NOVA_CHECK_TRUE(partial.feedEncoderStream(
        Qpack::EncoderInstruction::setDynamicTableCapacity(4096)));
    const std::string full = Qpack::EncoderInstruction::insertWithoutNameReference("x-a", "b");
    NOVA_CHECK_TRUE(partial.feedEncoderStream(full.substr(0, full.size() - 1)));
    NOVA_CHECK_EQ(partial.table().count(), static_cast<std::size_t>(0));
    NOVA_CHECK_TRUE(partial.feedEncoderStream(full.substr(full.size() - 1)));
    NOVA_CHECK_EQ(partial.table().count(), static_cast<std::size_t>(1));

    // Insert Count Increment ke baad bhi decode chalta rahe
    NOVA_CHECK_EQ(Qpack::encodeInsertCount(0, 4096), static_cast<std::uint64_t>(0));
    std::uint64_t ric = 0;
    NOVA_CHECK_TRUE(Qpack::decodeInsertCount(0, 4096, 0, ric));
    NOVA_CHECK_EQ(ric, static_cast<std::uint64_t>(0));
    NOVA_CHECK_FALSE(Qpack::decodeInsertCount(1, 0, 0, ric));   // MaxEntries 0
}

void testMessage()
{
    // ---- request -> pseudo headers ----
    nova::Http::Request request = nova::Http::Request::create("GET", "/user/42");
    request.setQueryString("page=2");
    request.setHeader("Host", "example.com");
    request.setHeader("Accept", "application/json");
    request.setHeader("Connection", "keep-alive");      // forbidden -> hat jayega
    request.setSecure(true);

    const std::vector<Qpack::Field> fields = Http3::Message::requestToFields(request);
    NOVA_CHECK_TRUE(fields.size() >= 4);
    NOVA_CHECK_STR_EQ(fields[0].name, ":method");
    NOVA_CHECK_STR_EQ(fields[0].value, "GET");
    NOVA_CHECK_STR_EQ(fields[1].name, ":scheme");
    NOVA_CHECK_STR_EQ(fields[1].value, "https");
    NOVA_CHECK_STR_EQ(fields[2].name, ":path");
    NOVA_CHECK_STR_EQ(fields[2].value, "/user/42?page=2");
    NOVA_CHECK_STR_EQ(fields[3].name, ":authority");
    NOVA_CHECK_STR_EQ(fields[3].value, "example.com");

    bool sawAccept = false;
    bool sawHost = false;
    bool sawConnection = false;
    for (const Qpack::Field& field : fields) {
        NOVA_CHECK_TRUE(field.name == Http3::Message::lowerName(field.name));
        if (field.name == "accept") {
            sawAccept = true;
            NOVA_CHECK_STR_EQ(field.value, "application/json");
        }
        if (field.name == "host") {
            sawHost = true;
        }
        if (field.name == "connection") {
            sawConnection = true;
        }
    }
    NOVA_CHECK_TRUE(sawAccept);
    NOVA_CHECK_FALSE(sawHost);          // Host ki jagah :authority
    NOVA_CHECK_FALSE(sawConnection);    // forbidden header hat gaya

    // ---- fields -> request ----
    nova::Http::Request back;
    NOVA_CHECK_TRUE(Http3::Message::fieldsToRequest(fields, back));
    NOVA_CHECK_STR_EQ(back.method(), "GET");
    NOVA_CHECK_STR_EQ(back.path(), "/user/42");
    NOVA_CHECK_STR_EQ(back.queryString(), "page=2");
    NOVA_CHECK_STR_EQ(back.queryParam("page"), "2");
    NOVA_CHECK_STR_EQ(back.header("Host"), "example.com");
    NOVA_CHECK_STR_EQ(back.header("accept"), "application/json");
    NOVA_CHECK_STR_EQ(back.protocol(), "HTTP/3");
    NOVA_CHECK_TRUE(back.isSecure());

    // :method / :path ke bina request nahi banti
    nova::Http::Request broken;
    NOVA_CHECK_FALSE(Http3::Message::fieldsToRequest({Qpack::Field(":scheme", "https")}, broken));

    // ---- response ----
    nova::Http::Response response(200);
    response.setHeader("Content-Type", "text/plain");
    response.setHeader("Content-Length", "5");
    response.setBody("hello");
    const std::vector<Qpack::Field> responseFields = Http3::Message::responseToFields(response);
    NOVA_CHECK_TRUE(responseFields.size() >= 1);
    NOVA_CHECK_STR_EQ(responseFields[0].name, ":status");
    NOVA_CHECK_STR_EQ(responseFields[0].value, "200");

    nova::Http::Response responseBack;
    NOVA_CHECK_TRUE(Http3::Message::fieldsToResponse(responseFields, responseBack));
    NOVA_CHECK_EQ(responseBack.status(), 200);
    NOVA_CHECK_STR_EQ(responseBack.header("content-type"), "text/plain");
    NOVA_CHECK_STR_EQ(responseBack.protocol(), "HTTP/3");

    nova::Http::Response notFound;
    NOVA_CHECK_TRUE(Http3::Message::fieldsToResponse({Qpack::Field(":status", "404")}, notFound));
    NOVA_CHECK_EQ(notFound.status(), 404);

    nova::Http::Response invalid;
    NOVA_CHECK_FALSE(Http3::Message::fieldsToResponse({Qpack::Field(":status", "999")}, invalid));
    NOVA_CHECK_FALSE(Http3::Message::fieldsToResponse({Qpack::Field("content-length", "0")}, invalid));

    // ---- Alt-Svc ----
    NOVA_CHECK_STR_EQ(altSvc(443, 86400), "h3=\":443\"; ma=86400");
    NOVA_CHECK_STR_EQ(altSvc(8443, 3600), "h3=\":8443\"; ma=3600");
    NOVA_CHECK_STR_EQ(altSvc(443), "h3=\":443\"; ma=86400");

    std::uint16_t port = 0;
    std::uint32_t maxAge = 0;
    NOVA_CHECK_TRUE(parseAltSvc(altSvc(8443, 3600), port, maxAge));
    NOVA_CHECK_EQ(port, static_cast<std::uint16_t>(8443));
    NOVA_CHECK_EQ(maxAge, static_cast<std::uint32_t>(3600));
    NOVA_CHECK_FALSE(parseAltSvc("h2=\":443\"", port, maxAge));

    nova::Http::Response altResponse(200);
    setAltSvc(altResponse, 443, 600);
    NOVA_CHECK_STR_EQ(altResponse.header("Alt-Svc"), "h3=\":443\"; ma=600");
}

void testLoopback()
{
    Loopback loop;
    Server server(loop.serverSide(),
                  [](const nova::Http::Request& req, nova::Http::Response& res) {
                      if (req.method() == "POST") {
                          res.setStatus(201);
                          res.setHeader("Content-Type", "text/plain");
                          res.setBody("got:" + req.body());
                          return;
                      }
                      res.setStatus(200);
                      res.setHeader("Content-Type", "text/plain");
                      res.setBody("hello " + req.path());
                  });
    Client client(loop.clientSide());

    NOVA_CHECK_EQ(client.responseCount(), static_cast<std::size_t>(0));
    NOVA_CHECK_EQ(server.requestsHandled(), static_cast<std::size_t>(0));

    // SETTINGS dono taraf
    Settings clientSettings;
    clientSettings.qpackMaxTableCapacity = 4096;
    clientSettings.maxFieldSectionSize = 32768;
    client.sendSettings(clientSettings);

    nova::Http::Request get = nova::Http::Request::create("GET", "/hello");
    get.setHeader("Host", "example.com");
    const std::uint64_t stream0 = client.send(get);
    NOVA_CHECK_EQ(stream0, static_cast<std::uint64_t>(0));

    NOVA_CHECK_EQ(server.poll(), static_cast<std::size_t>(1));
    NOVA_CHECK_EQ(server.requestsHandled(), static_cast<std::size_t>(1));
    NOVA_CHECK_TRUE(server.hasClientSettings());
    NOVA_CHECK_EQ(server.clientSettings().qpackMaxTableCapacity, static_cast<std::uint64_t>(4096));
    NOVA_CHECK_EQ(server.clientSettings().maxFieldSectionSize, static_cast<std::uint64_t>(32768));

    nova::Http::Response response;
    NOVA_CHECK_TRUE(client.receive(response));
    NOVA_CHECK_EQ(response.status(), 200);
    NOVA_CHECK_STR_EQ(response.body(), "hello /hello");
    NOVA_CHECK_STR_EQ(response.header("content-type"), "text/plain");
    NOVA_CHECK_TRUE(client.hasServerSettings());
    NOVA_CHECK_EQ(client.serverSettings().qpackBlockedStreams, static_cast<std::uint64_t>(0));
    NOVA_CHECK_EQ(client.responseCount(), static_cast<std::size_t>(0));

    // doosri request (naya stream: 4) — POST with body
    nova::Http::Request post = nova::Http::Request::create("POST", "/echo");
    post.setHeader("Host", "example.com");
    post.setBody("payload-42");
    const std::uint64_t stream1 = client.send(post);
    NOVA_CHECK_EQ(stream1, static_cast<std::uint64_t>(4));

    NOVA_CHECK_EQ(server.poll(), static_cast<std::size_t>(1));
    NOVA_CHECK_EQ(server.requestsHandled(), static_cast<std::size_t>(2));

    nova::Http::Response echo;
    NOVA_CHECK_TRUE(client.receive(stream1, echo));
    NOVA_CHECK_EQ(echo.status(), 201);
    NOVA_CHECK_STR_EQ(echo.body(), "got:payload-42");

    // koi response pending nahi
    nova::Http::Response none;
    NOVA_CHECK_FALSE(client.receive(none));

    // do request ek saath, dono ka jawab
    nova::Http::Request a = nova::Http::Request::create("GET", "/a");
    nova::Http::Request b = nova::Http::Request::create("GET", "/b");
    client.send(a);
    client.send(b);
    NOVA_CHECK_EQ(server.poll(), static_cast<std::size_t>(2));

    nova::Http::Response ra;
    nova::Http::Response rb;
    NOVA_CHECK_TRUE(client.receive(ra));
    NOVA_CHECK_TRUE(client.receive(rb));
    NOVA_CHECK_EQ(client.responseCount(), static_cast<std::size_t>(0));
    const bool pair = (ra.body() == "hello /a" && rb.body() == "hello /b")
                      || (ra.body() == "hello /b" && rb.body() == "hello /a");
    NOVA_CHECK_TRUE(pair);
}

// transport ke through bheja gaya raw frame sequence — protocol ka apna check
void testWireFormat()
{
    Loopback loop;
    Server server(loop.serverSide(),
                  [](const nova::Http::Request&, nova::Http::Response& res) {
                      res.setStatus(204);
                  });
    Client client(loop.clientSide());

    nova::Http::Request request = nova::Http::Request::create("GET", "/");
    client.send(request);
    server.poll();

    // server ne jo bheja wo raw bytes me padho
    std::uint64_t streamId = 0;
    std::string data;
    bool fin = false;
    NOVA_CHECK_TRUE(loop.clientSide().pending() > 0);
    NOVA_CHECK_TRUE(loop.clientSide().receive(streamId, data, fin));
    // pehla packet server control stream (3) ka SETTINGS hai
    NOVA_CHECK_EQ(streamId, kServerControlStream);
    std::size_t pos = 0;
    std::uint64_t streamType = 0;
    NOVA_CHECK_TRUE(tryDecodeVarint(data, pos, streamType));
    NOVA_CHECK_EQ(streamType, static_cast<std::uint64_t>(StreamType::Control));
    std::uint64_t frameType = 0;
    std::uint64_t frameLength = 0;
    NOVA_CHECK_TRUE(decodeFrameHeader(data, pos, frameType, frameLength));
    NOVA_CHECK_EQ(frameType, static_cast<std::uint64_t>(FrameType::Settings));

    // response wale packet me HEADERS frame (type 0x1) hona chahiye
    NOVA_CHECK_TRUE(loop.clientSide().receive(streamId, data, fin));
    NOVA_CHECK_EQ(streamId, static_cast<std::uint64_t>(0));
    pos = 0;
    NOVA_CHECK_TRUE(decodeFrameHeader(data, pos, frameType, frameLength));
    NOVA_CHECK_EQ(frameType, static_cast<std::uint64_t>(FrameType::Headers));
    NOVA_CHECK_TRUE(fin);
}

} // namespace

NOVA_TEST_MAIN("nova::Http3")
{
    testVarint();
    testFrames();
    testSettings();
    testQpackStatic();
    testQpackEncodeDecode();
    testQpackDynamic();
    testMessage();
    testLoopback();
    testWireFormat();
}
NOVA_TEST_END()

# HTTP/3 (nova::Http3)

Ye document batata hai ki `nova-framework` me HTTP/3 protocol layer me kya-kya
hai, kya abhi bhi missing hai (asli QUIC transport), aur use kaise karte hain.

Sab kuch `include/nova/Http3.hpp` se ek hi include me aa jata hai.

```cpp
#include <nova/Http3.hpp>
```

---

## 1. Kya implement hua hai

| File | Kya hai |
| --- | --- |
| `include/nova/Http3/Varint.hpp`, `src/Http3/Varint.cpp` | QUIC variable-length integers (RFC 9000 §16) |
| `include/nova/Http3/Frame.hpp`, `src/Http3/Frame.cpp` | HTTP/3 frames + frame reader + SETTINGS (RFC 9114 §7) |
| `include/nova/Http3/Qpack.hpp`, `src/Http3/Qpack.cpp` | QPACK header compression (RFC 9204) |
| `include/nova/Http3/Message.hpp`, `src/Http3/Message.cpp` | `Http::Request`/`Http::Response` <-> pseudo headers, Alt-Svc |
| `include/nova/Http3/Transport.hpp`, `src/Http3/Transport.cpp` | abstract transport, in-memory loopback, `Client`, `Server` |
| `tests/Http3/Http3Test.cpp` | 600+ checks (varint, frames, SETTINGS, QPACK, mapping, loopback) |

Sab kuch **pure C++17** hai — koi external library nahi, koi UDP socket nahi.
Nayi dependency zero hai (Huffman ke liye `nova::Http::Hpack` ka hi code
reuse kiya gaya hai, kyunki QPACK wahi Huffman table use karta hai).

---

## 2. QUIC varints (RFC 9000 §16)

Varint ke chaar size hote hain — pehle do bits size batate hain:

| 2MSB | Size | Value range |
| --- | --- | --- |
| `00` | 1 byte | 0 .. 63 |
| `01` | 2 bytes | 0 .. 16383 |
| `10` | 4 bytes | 0 .. 2^30-1 |
| `11` | 8 bytes | 0 .. 2^62-1 |

```cpp
std::string bytes = nova::Http3::encodeVarint(15293);   // 7b bd
std::size_t pos = 0;
std::uint64_t value = 0;
nova::Http3::decodeVarint(bytes, pos, value);           // VarintStatus::Ok
```

- `encodeVarint(value)` hamesha sabse chhoti valid size chunta hai.
- `kVarintMax` (2^62-1) se bada value encode nahi hota (`false` / khaali string).
- Decode ke teen status hain: `Ok`, `Incomplete` (bytes kam hain, `pos` nahi
  badla) aur `Overflow`.
- `tryDecodeVarint()` sasta `bool` wrapper hai.

## 3. HTTP/3 frames (RFC 9114 §7)

Frame = varint type + varint length + payload.

```cpp
const char* name = nova::Http3::frameTypeName(0x4);   // "SETTINGS"

std::string raw = nova::Http3::encodeDataFrame("hello");

nova::Http3::FrameReader reader;
reader.feed(raw);
nova::Http3::Frame frame;
while (reader.next(frame)) {
    // frame.type, frame.payload
}
```

Supported frame types: `DATA (0x0)`, `HEADERS (0x1)`, `CANCEL_PUSH (0x3)`,
`SETTINGS (0x4)`, `PUSH_PROMISE (0x5)`, `GOAWAY (0x7)`, `MAX_PUSH_ID (0xd)`.

- `FrameReader` streaming hai: aadha frame buffer me pada rehta hai, `next()`
  tab tak `false` deta hai jab tak poora frame na aa jaye.
- **Unknown frame type** aane par `next()` use nikaal deta hai aur
  `nextKnown()` use chup-chaap skip kar deta hai (`skipCount` me ginti mil
  jati hai) — RFC 9114 §9 ke hisaab se unknown frames ignore karne padte hain.
- `encodeGoawayFrame()`, `encodeMaxPushIdFrame()`, `encodeCancelPushFrame()`
  ready-made helpers hain (payload ek varint).

### SETTINGS

```cpp
nova::Http3::Settings s;
s.qpackMaxTableCapacity = 4096;
s.maxFieldSectionSize   = 65536;
s.qpackBlockedStreams   = 16;
std::string frame = nova::Http3::encodeSettingsFrame(s);

nova::Http3::Settings parsed;
nova::Http3::decodeSettings(payload, parsed);
```

- `QPACK_MAX_TABLE_CAPACITY (0x1)`, `MAX_FIELD_SECTION_SIZE (0x6)`,
  `QPACK_BLOCKED_STREAMS (0x7)`.
- Jo setting samajh nahi aati, use decode ignore kar deta hai (behaviour par
  asar nahi) — par `Settings::unknown` map me dekhne ke liye rakh liya jata hai.

## 4. QPACK (RFC 9204)

### Static table

99 entries, RFC 9204 Appendix A ke exact order me (index 0 = `:authority`).

```cpp
nova::Http3::Qpack::staticTableSize();            // 99
nova::Http3::Qpack::findStatic(":method", "GET"); // 17
nova::Http3::Qpack::findStaticName(":status");    // 24
nova::Http3::Qpack::Field f;
nova::Http3::Qpack::staticEntry(25, f);           // ":status" / "200"
```

### Field section prefix

Har field section ke shuru me do integers hote hain:

- **Required Insert Count** (8-bit prefix) — encoded form: `(RIC mod 2*MaxEntries) + 1`,
  `0` ka matlab RIC = 0.
- **Delta Base** (7-bit prefix) + S bit — `S=0: Base = RIC + Delta`, `S=1: Base = RIC - Delta - 1`.

`encodeInsertCount()` / `decodeInsertCount()` / `encodeFieldSectionPrefix()` /
`decodeFieldSectionPrefix()` isi ka kaam karte hain.

### Field line representations

Sab supported hain:

- Indexed Field Line (`1 T xxxxx`) — static aur dynamic dono
- Literal Field Line With Name Reference (`01 N T xxxx`) — static aur dynamic
- Literal Field Line With Literal Name (`001 N H xxx`) — Huffman flag ke saath
- Post-Base variants (`0001 xxxx` indexed, `0000 N xxx` name reference)

Huffman: QPACK wahi Huffman code use karta hai jo HPACK (RFC 7541 Appendix B)
use karta hai, isliye `nova::Http::Hpack::huffmanEncode/huffmanDecode` reuse
kiye gaye hain. `Encoder::setHuffman(true)` se encoder Huffman bhejta hai,
decoder dono (raw + Huffman) padh leta hai.

### Dynamic table

`DynamicTable` — FIFO table, absolute index ke saath (pehli insert = 0).
Entry ka size = `name + value + 32` bytes. Capacity se badi entry insert nahi
hoti (table khaali ho jati hai), nayi entry ke liye purani entries evict hoti
hain.

Encoder stream (`Qpack::EncoderInstruction`):

- `setDynamicTableCapacity(bytes)` — `001xxxxx`
- `insertWithNameReference(staticName, index, value)` — `1 T xxxxx`
- `insertWithoutNameReference(name, value)` — `01 H xxxxx`
- `duplicate(relativeIndex)` — `000xxxxx`

Decoder stream (`Qpack::DecoderInstruction`):

- `sectionAcknowledgement(streamId)` — `1xxxxxxx`
- `streamCancellation(streamId)` — `01xxxxxx`
- `insertCountIncrement(increment)` — `00xxxxxx`

### Encoder / Decoder

```cpp
nova::Http3::Qpack::Encoder enc;
enc.setMaxTableCapacity(4096);              // encoder stream par instruction
enc.insert("x-token", "abc123");            // encoder stream par Insert
std::string block = enc.encode({{":method", "POST"}, {"x-token", "abc123"}});
std::string encoderStreamBytes = enc.encoderStream();   // jo pending tha

nova::Http3::Qpack::Decoder dec(4096);      // SETTINGS wali capacity
dec.feedEncoderStream(encoderStreamBytes);  // pehle table bharo
std::vector<nova::Http3::Qpack::Field> fields;
dec.decode(block, fields);                  // true = theek
```

- `encode()` pehle static table me exact match dhoondhta hai, phir dynamic
  table me, phir static name reference, phir dynamic name reference, warna
  literal name — yaani jo bhi sabse chhota ho.
- Decoder blocked streams handle nahi karta: agar `RIC > totalInserts` hai to
  `decode()` `false` deta hai (peer ko pehle encoder stream bhejna hoga).
- Dynamic section decode hone par decoder stream ke liye ek Section
  Acknowledgment taiyar ho jata hai — `dec.takeDecoderStream()` se lo.
  (Stream id filhal `0` hardcoded hai, kyunki ek connection par ek hi
  request-stream chalti hai is layer me.)

## 5. Request / response mapping

HTTP/3 me start line nahi hoti — sab pseudo headers me jata hai.

```cpp
nova::Http::Request req = nova::Http::Request::create("GET", "/user/42");
req.setHeader("Host", "example.com");
req.setSecure(true);

auto fields = nova::Http3::Message::requestToFields(req);
// :method GET | :scheme https | :path /user/42 | :authority example.com | accept ...

nova::Http::Request back;
nova::Http3::Message::fieldsToRequest(fields, back);   // wapas Request
```

- Header names hamesha **lowercase** hote hain (`Message::lowerName`).
- `Connection`, `Keep-Alive`, `Proxy-Connection`, `Transfer-Encoding`,
  `Upgrade` jaise connection-specific headers HTTP/3 me allowed nahi, isliye
  encode karte waqt hata diye jate hain (`Message::isForbiddenHeader`).
- `Host` header ki jagah `:authority` jata hai.
- Response: `Message::responseToFields(res)` -> `:status 200` + headers.
  Body alag `DATA` frame me jata hai (mapping body ko chhoota nahi).

### Alt-Svc

```cpp
nova::Http3::altSvc(443, 86400);              // h3=":443"; ma=86400
nova::Http3::setAltSvc(res, 8443, 3600);      // response par header laga do

std::uint16_t port = 0; std::uint32_t maxAge = 0;
nova::Http3::parseAltSvc("h3=\":8443\"; ma=3600", port, maxAge);   // true
```

Isse HTTP/1.1 ya HTTP/2 wala server client ko bata sakta hai ki "HTTP/3 isi
port par available hai" (RFC 7838).

## 6. Transport layer (bina UDP ke)

```cpp
class Transport {
public:
    virtual void send(std::uint64_t streamId, const std::string& data, bool fin) = 0;
    virtual bool receive(std::uint64_t& streamId, std::string& data, bool& fin) = 0;
};
```

Bas do method. `fin` ka matlab "stream khatam" (QUIC ka FIN bit).

- `InMemoryTransport` — ek queue; `setPeer()` se do sire jude.
- `Loopback` — do pehle se jude transports: `clientSide()` / `serverSide()`.
- `Client` — SETTINGS bhejta hai, request ko `HEADERS` (+ `DATA`) frames me
  badal kar bhejta hai, response frames padh kar `Http::Response` deta hai.
- `Server` — incoming streams padhta hai, `Qpack::Decoder` se headers kholta
  hai, `DATA` jodta hai, handler call karta hai, response frames wapas bhejta hai.

Stream id ka convention (RFC 9000 §2.1):

| Stream | Kaam |
| --- | --- |
| 0, 4, 8 ... | client-initiated bidirectional (request/response) |
| 2 | client control stream (SETTINGS) |
| 3 | server control stream (SETTINGS) |
| 6 / 7 | QPACK encoder stream (client / server) |
| 10 / 11 | QPACK decoder stream (client / server) |

Unidirectional stream ke pehle varint me stream type hota hai
(`StreamType::Control = 0x0`, `Push = 0x1`, `QpackEncoder = 0x2`,
`QpackDecoder = 0x3`) — `Client`/`Server` ise kholte hain.

### Loopback example

```cpp
nova::Http3::Loopback loop;

nova::Http3::Server server(loop.serverSide(),
    [](const nova::Http::Request& req, nova::Http::Response& res) {
        res.setStatus(200).setHeader("Content-Type", "text/plain")
           .setBody("hello " + req.path());
    });

nova::Http3::Client client(loop.clientSide());
client.sendSettings();                       // SETTINGS (optional)

nova::Http::Request req = nova::Http::Request::create("GET", "/hi");
req.setHeader("Host", "example.com");
std::uint64_t stream = client.send(req);     // stream 0

server.poll();                               // handler chala

nova::Http::Response res;
client.receive(res);                         // 200, "hello /hi"
```

POST body bhi chalta hai — `req.setBody("...")` karo, client usko `DATA`
frame me bhejta hai, server handler tak `req.body()` pahunchta hai.

## 7. Kya abhi bhi missing hai (agli round ke liye)

Ye layer **protocol** hai, **transport** nahi. Asli network par chalane ke liye
chahiye:

1. **QUIC transport library** — UDP socket, QUIC handshake (TLS 1.3), packet
   framing, congestion control, retransmission, flow control. Koi bhi:
   msquic (Windows/Linux), quiche (Rust, C API), picoquic, lsquic.
   Bas `nova::Http3::Transport` ke do method implement karo:
   - `send(streamId, bytes, fin)` -> QUIC stream send
   - `receive(...)` -> QUIC stream recv
2. **Blocked streams** — abhi decoder `RIC > totalInserts` par `false` deta
   hai; asli connection par request ko thoda rok kar encoder stream ka intezar
   karna hoga (`QPACK_BLOCKED_STREAMS`).
3. **Stream-level flow control / backpressure** — `Transport::send` abhi
   synchronous hai.
4. **Server push** — `PUSH_PROMISE`, `MAX_PUSH_ID`, `CANCEL_PUSH` ke frame
   codec mojood hain, par `Client`/`Server` unhe use nahi karte.
5. **QPACK dynamic table ka wire-level scheduling** — encoder stream
   instructions aur request streams ke beech order/ack ka poora state machine
   (abhi encoder aur decoder dono manually feed hote hain).
6. **Connection migration, 0-RTT, datagram frames** — QUIC layer ka kaam.

## 8. Tests

```bash
cmake --build build --target Http3Test
ctest --test-dir build -R Http3Test --output-on-failure
```

`tests/Http3/Http3Test.cpp` me 600+ checks hain:

- varint: RFC 9000 Appendix A ke vectors, sabhi 4 sizes ka round-trip,
  incomplete / overflow, stream me lagataar varints
- frames: header encode/decode, DATA/HEADERS round-trip, aadha frame,
  unknown frame skip, GOAWAY/MAX_PUSH_ID/CANCEL_PUSH payload
- SETTINGS: round-trip, unknown setting ignore, corrupt payload
- QPACK: static table size + index checks (99 entries), encode/decode
  round-trip, Huffman name+value, corrupt block, dynamic table
  insert/evict/lookup, encoder stream instructions, decoder stream ack,
  capacity se zyada ka error, adhuri instruction
- mapping: pseudo headers, lowercase, forbidden header drop, response
  `:status`, Alt-Svc string + parse
- loopback: GET, POST with body, do request ek saath, SETTINGS exchange,
  wire format (raw bytes me SETTINGS/HEADERS frame)

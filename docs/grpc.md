# gRPC (HTTP/2 ke upar)

`nova::Grpc` — chhota gRPC implementation jo **nova ke apne HTTP/2 layer**
(`nova::Http::Http2` + `nova::Http::Hpack`) ke upar baitha hai. Koi extra
dependency nahi, koi `.proto` compiler nahi — payload protobuf bytes hote hain
aur unhe `nova::Protobuf` se banate/parhate hain.

```cpp
#include <nova/Grpc.hpp>
```

| File | Kya hai |
| --- | --- |
| `include/nova/Grpc/Message.hpp` | 5-byte framing (`encodeMessage` / `decodeMessage`) |
| `include/nova/Grpc/Status.hpp` | status codes + `grpc-status` / `grpc-message` trailers |
| `include/nova/Grpc/Service.hpp` | `Service` + `Registry` (`/pkg.Service/Method` -> handler) |
| `include/nova/Grpc/Server.hpp` | `ServerConnection` (frames) + `Server` (TCP, h2c) |
| `include/nova/Grpc/Client.hpp` | unary call, `Http2::Client` ke upar |
| `include/nova/Grpc/Codec.hpp` | `nova::Protobuf` ke upar payload helpers |
| `include/nova/Grpc/Metadata.hpp` | `Metadata` = `std::map<std::string, std::string>` |

---

## 1. Message framing

gRPC ka ek message wire par aisa dikhta hai:

```
+----------+---------------------+------------------+
| flag 1B  | length 4B (BE)      | payload (N byte) |
+----------+---------------------+------------------+
   0x00       uint32 big-endian    protobuf bytes
```

* `flag = 0` -> payload uncompressed (nova sirf yahi bhejta hai)
* `flag = 1` -> compressed. **nova compression support nahi karta**: decode
  par `FrameStatus::Compressed` milta hai, server `INTERNAL` status deta hai
  aur client bhi `INTERNAL` lauta deta hai.
* `length` sirf payload ka hai (header ke 5 byte usme nahi ginte).

```cpp
std::string wire = nova::Grpc::encodeMessage("hello");   // 5 + 5 = 10 byte

std::string payload;
std::size_t consumed = 0;
nova::Grpc::FrameStatus st = nova::Grpc::decodeMessage(wire, payload, consumed);
// st == FrameStatus::Ok, payload == "hello", consumed == 10
```

`decodeMessage` kabhi exception nahi phenkta, sirf status deta hai:

| `FrameStatus` | matlab |
| --- | --- |
| `Ok` | poora message mil gaya, `consumed` set |
| `Incomplete` | aur bytes chahiye (buffer chhota, ya declared length se kam data) |
| `Compressed` | flag 1 — supported nahi |
| `TooLarge` | declared length `maxSize` (default 4 MiB) se bada |
| `InvalidFlag` | flag 2-255 — gRPC wire spec me sirf 0 aur 1 valid hain, ye protocol error hai |

`isCompressedFrame()` bhi sirf flag `1` par `true` deta hai (pehle har non-zero
byte ko "compressed" maan liya jata tha).

Ek hi stream me kai messages (streaming) ke liye:

```cpp
std::string wire = nova::Grpc::encodeMessages({"pehla", "dusra"});
std::vector<std::string> messages;
std::string error;
if (!nova::Grpc::decodeMessages(wire, messages, &error)) { /* error me wajah */ }
```

`decodeMessages` khaali buffer par `true` deta hai (zero message) — HTTP/2
stream me body khaali ho sakti hai.

---

## 2. Status aur trailers

Status code wahi 17 hain jo gRPC spec me hain (0..16):

| # | naam | # | naam |
| --- | --- | --- | --- |
| 0 | `OK` | 9 | `FAILED_PRECONDITION` |
| 1 | `CANCELLED` | 10 | `ABORTED` |
| 2 | `UNKNOWN` | 11 | `OUT_OF_RANGE` |
| 3 | `INVALID_ARGUMENT` | 12 | `UNIMPLEMENTED` |
| 4 | `DEADLINE_EXCEEDED` | 13 | `INTERNAL` |
| 5 | `NOT_FOUND` | 14 | `UNAVAILABLE` |
| 6 | `ALREADY_EXISTS` | 15 | `DATA_LOSS` |
| 7 | `PERMISSION_DENIED` | 16 | `UNAUTHENTICATED` |
| 8 | `RESOURCE_EXHAUSTED` | | |

Wire par status **trailers** me jaata hai (response ke aakhir me, `END_STREAM`
ke saath wala HEADERS frame):

```
grpc-status:  5
grpc-message: user nahi mila
```

`grpc-message` percent-encoded hota hai: `%x20`–`%x7E` range ke bahar wale
bytes aur `%` khud `%XX` ban jaate hain (space 0x20 range ke andar hai, isliye
wo waisa hi rehta hai).

```cpp
nova::Grpc::Status ok = nova::Grpc::Status::success();      // OK
nova::Grpc::Status bad(nova::Grpc::Code::NotFound, "user nahi mila");

bad.ok();          // false
bad.codeValue();   // 5
bad.name();        // "NOT_FOUND"
bad.toString();    // "NOT_FOUND: user nahi mila"

nova::Grpc::Metadata trailers = bad.toTrailers();
// {"grpc-status": "5", "grpc-message": "user nahi mila"}

nova::Grpc::Status back = nova::Grpc::Status::fromTrailers(trailers);
```

`fromTrailers`:
* `grpc-status` hi na mile -> `UNKNOWN` ("missing grpc-status")
* value number na ho ya 0..16 se bahar ho -> `UNKNOWN` ("bad grpc-status: ...")
* key case-insensitive dhoondhi jaati hai

Helpers: `nova::Grpc::codeName(Code)`, `codeFromValue(int, Code&)`,
`codeFromName("NOT_FOUND", Code&)`, `percentEncode` / `percentDecode`.

> Note: `Status::success()` static factory hai; `status.ok()` ek predicate hai
> (dono ka naam alag rakha gaya hai kyunki C++ me same naam se overload nahi ho
> sakta).

---

## 3. Service registration

Method ka address: `/pkg.Service/Method`.

* service naam: letters/digits/`.`/`_`/`-`, khaali nahi, `a..b` galat
  (`Service::isValidServiceName`)
* method naam: pehla char letter ya `_`, dot nahi (`Service::isValidMethodName`)

Handler ka shape:

```cpp
using Handler = std::function<nova::Grpc::Status(
        const std::string& requestBytes,     // protobuf bytes
        std::string& responseBytes,          // protobuf bytes (bhar do)
        const nova::Grpc::Metadata& metadata)>;   // request ke headers
```

```cpp
nova::Grpc::Service echo("nova.echo.Echo");
echo.addMethod("Say", [](const std::string& request, std::string& response,
                         const nova::Grpc::Metadata& metadata) {
    response = request;
    return nova::Grpc::Status::success();
});
echo.addMethod("Missing", [](const std::string&, std::string&,
                             const nova::Grpc::Metadata&) {
    return nova::Grpc::Status(nova::Grpc::Code::NotFound, "user nahi mila");
});

nova::Grpc::Registry registry;
registry.registerService(std::move(echo));           // false = naam galat/duplicate

registry.find("/nova.echo.Echo/Say");                // Handler* ya nullptr
registry.addMethod("/pkg.Other/Thing", handler);     // seedha path se
registry.methodCount(); registry.serviceCount(); registry.paths();
```

`Metadata` = request ke non-pseudo headers (`content-length`, `user-agent`,
...). `metadataGet(md, "key", "fallback")` se nikalo.

---

## 4. Server

`nova::Grpc::Server` TCP par sunta hai (h2c, prior knowledge — wahi jo
`nova::Http::Http2` karta hai) aur har connection ko `ServerConnection` par
chalata hai.

```cpp
nova::Grpc::Server server;
server.registry().addMethod("/nova.echo.Echo/Say", handler);

if (!server.listen("127.0.0.1", 0)) {           // 0 = OS se ephemeral port
    // server.lastError() me wajah
    return 1;
}
const int port = server.port();                 // asli port yahi milta hai

// ... client calls ...

server.stop();
```

`Server` blocking socket + thread-per-connection use karta hai. `stop()` accept
thread aur saare connection threads ko join karta hai, phir wahi object dobara
`listen()` kar sakta hai.

### Andar kya hota hai (frames)

```
client ->  preface "PRI * HTTP/2.0\r\n\r\nSM\r\n\r\n"
           SETTINGS
           HEADERS  :method POST, :path /nova.echo.Echo/Say,
                    content-type application/grpc
           DATA     <framed request>   END_STREAM
server ->  SETTINGS / SETTINGS ACK
           HEADERS  :status 200, content-type: application/grpc
           DATA     <framed response>            (sirf tab jab status OK ho)
           HEADERS  grpc-status, grpc-message    END_STREAM   <- trailers
```

* unknown path -> `grpc-status: 12` (UNIMPLEMENTED), koi DATA nahi
* handler ne error status lauta -> wahi status + `grpc-message`, koi DATA nahi
* handler ne exception phenka -> `grpc-status: 13` (INTERNAL)
* request body khaali / adhoora frame -> `INTERNAL`
* compressed request frame (flag 1) -> `INTERNAL` ("compressed messages are not supported")
* kharab flag (2-255) -> `INTERNAL` ("invalid compressed flag in request frame")
* request 4 MiB se bada -> `RESOURCE_EXHAUSTED`
* `:method` POST nahi -> `UNIMPLEMENTED`

Connection-level limits (HTTP/2 layer ke):

| Limit | Value | Limit tootne par |
|---|---|---|
| Header block (HEADERS + CONTINUATION) | 64 KB | GOAWAY `ENHANCE_YOUR_CALM` |
| Ek stream ka request body | `kDefaultMaxMessageSize` (4 MiB) + 5 byte framing header | us stream par RST_STREAM `ENHANCE_YOUR_CALM` |
| Khule streams | `Http2::kMaxConcurrentStreams` = 100 | naya stream RST_STREAM `REFUSED_STREAM` |

* **Idle stream par DATA** (HEADERS ke bina) RFC 7540 §5.1 ke hisaab se connection
  error hai — GOAWAY `PROTOCOL_ERROR`. Pehle har odd stream id ke liye state ban
  jata tha (unbounded memory).
* **HPACK header blocks arrival order me decode hote hain** — dynamic table
  connection-wide hai, isliye jis stream ka HEADERS pehle aaya usi ka block pehle
  decode hota hai (END_HEADERS aate hi). Pehle decode `dispatch()` me hota tha
  (jab stream ki body poori ho jati thi), to do interleaved streams ya trailers
  table ko out of order kar dete the -> galat headers ya `COMPRESSION_ERROR`.
  Client ke trailers decode hote hain (table sync ke liye) par ignore kiye jate
  hain.

`ServerConnection` transport se azaad hai (bilkul `Http2::ServerSession`
jaisa), isliye tests me socket ke bina bhi chal jaata hai:

```cpp
nova::Grpc::ServerConnection conn(registry, [&](const std::string& bytes) {
    wire += bytes;              // jo server bhejna chahta hai
});
conn.start();                   // SETTINGS
conn.feed(clientBytes);         // preface ke saath
conn.requestCount();            // kitne RPC handle hue
```

> `Http2::ServerSession` ke bajaye alag `ServerConnection` kyun? Kyunki
> `ServerSession` response ko ek hi `Http::Response` (body + content-length) me
> bhejta hai — usme gRPC ke trailers ke liye jagah nahi hoti. HTTP/2 ka kaam
> (frame codec, HPACK, SETTINGS/PING/WINDOW_UPDATE) dono jagah wahi
> `nova::Http::Http2` / `nova::Http::Hpack` karta hai.

---

## 5. Client

```cpp
nova::Grpc::Client client;
client.setHost("127.0.0.1").setPort(port).setTimeout(3000);

std::string responseBytes;
nova::Grpc::Status st = client.call("/nova.echo.Echo/Say", "hello", responseBytes);

if (st.ok()) {
    // responseBytes = protobuf bytes
} else {
    st.name();      // "NOT_FOUND"
    st.message();   // "user nahi mila"
}

client.httpStatus();      // aakhri call ka :status (200)
client.lastTrailers();    // aakhri response ke headers + trailers
client.lastError();       // transport ki galti (agar hui)
```

* har `call()` ek nayi TCP connection kholta hai (`Http2::Client` aisa hi hai)
* transport fail (connect/read error) -> `Code::Unavailable`
* HTTP status 200 na ho -> `Code::Internal`
* `grpc-status` missing -> `Code::Unknown`
* response frame kharab -> `Code::Internal`

---

## 6. Protobuf payloads

`nova::Grpc::Codec` sirf `nova::Protobuf` ke upar ek patla wrapper hai:

```cpp
nova::Protobuf::Schema schema;
schema.fields.push_back({"id",     1, nova::Protobuf::Type::Int64,  false});
schema.fields.push_back({"name",   2, nova::Protobuf::Type::String, false});
schema.fields.push_back({"active", 3, nova::Protobuf::Type::Bool,   false});

nova::Json message = nova::Json::object();
message["id"] = 42;
message["name"] = "Nova";
message["active"] = true;

std::string requestBytes = nova::Grpc::Codec::encode(schema, message);
nova::Json back = nova::Grpc::Codec::decode(schema, requestBytes);

// framing ke saath (5-byte header wala poora message)
std::string framed = nova::Grpc::Codec::encodeMessage(schema, message);
nova::Json fromFramed = nova::Grpc::Codec::decodeMessage(schema, framed);
```

Galat bytes par `nova::FormatError` aata hai (wahi jo `nova::Protobuf` phenkta
hai).

Poora round-trip:

```cpp
// server side
echo.addMethod("Say", [&](const std::string& request, std::string& response,
                          const nova::Grpc::Metadata&) {
    nova::Json in = nova::Grpc::Codec::decode(schema, request);
    in["active"] = true;
    response = nova::Grpc::Codec::encode(schema, in);
    return nova::Grpc::Status::success();
});

// client side
std::string out;
nova::Grpc::Status st = client.call("/nova.echo.Echo/Say",
                                    nova::Grpc::Codec::encode(schema, message), out);
nova::Json got = nova::Grpc::Codec::decode(schema, out);
```

---

## 7. Kya nahi hai (limitations)

* **compression** (`grpc-encoding: gzip` etc.) — flag 1 aane par error
* **streaming RPC** (client / server / bidi) — abhi unary call hi
  (`decodeMessages` framing support karta hai, par server ek hi message parhta hai)
* **deadlines / cancellation propagation** (`grpc-timeout` abhi ignore hota hai)
* **TLS** — h2c prior knowledge, wahi jo `nova::Http::Http2` karta hai
* reflection / health-check service

---

## 8. Tests

`tests/Grpc/GrpcTest.cpp` (`GrpcTest` target):

* framing round-trip, khaali payload, bada payload, do message, bad length
  (`Incomplete` / `TooLarge`), compressed flag
* status codes 0..16, `codeName` / `codeFromName`, trailer encode/decode,
  percent encoding, missing / kharab `grpc-status`
* `Service` + `Registry` (duplicate, galat naam, path helpers)
* `ServerConnection` memory me — `:status 200` + `content-type: application/grpc`,
  framed DATA, trailers `END_STREAM` ke saath, UNIMPLEMENTED, handler error,
  handler exception, galat preface
* asli socket: `127.0.0.1` par `Server`, `Grpc::Client` se call — echo, bada
  payload, unknown path, handler error, protobuf payload, band port
  (`UNAVAILABLE`), `stop()` ke baad dobara `listen()`

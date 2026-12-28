# Game networking

Header: `#include <nova/Game/Net.hpp>` (ya sab ek saath: `#include <nova/Game.hpp>`)

Teen cheezein, teeno ek hi header me:

1. `nova::NetAddress` + `nova::UdpSocket` — patla POSIX / Winsock UDP wrapper.
2. `nova::ReliableChannel` — UDP ke upar reliable-ordered messages (sequence
   number, ack bitfield, timeout par resend, duplicate / out-of-order sambhalna).
3. `nova::Snapshot` + `nova::SnapshotBuffer` — timestamped game state aur do
   snapshots ke beech interpolation.

Koi external library nahi — sirf C++17 aur OS ka socket.

| Type | Kya hai |
|---|---|
| `nova::NetAddress` | host + port, `toString()`, `parse()`, `localhost()`, `any()` |
| `nova::UdpSocket` | ek UDP socket — `bind`, `sendTo`, `recvFrom` (non-blocking), `close` |
| `nova::ReliableConfig` | windowSize, resendTimeout, maxResends |
| `nova::ReliableChannel` | reliable-ordered messages (transport ek callback hai) |
| `nova::SnapshotEntity` | ek entity: id, position, velocity, rotation, value |
| `nova::Snapshot` | ek time par poora state + `toBytes()` / `fromBytes()` |
| `nova::SnapshotBuffer` | snapshots ka window + `sample(time)` interpolation |

## NetAddress

```cpp
nova::NetAddress a("127.0.0.1", 7777);
a.valid();               // host khaali nahi aur port != 0
a.toString();            // "127.0.0.1:7777"

nova::NetAddress::localhost(7777);      // "127.0.0.1" + port
nova::NetAddress::any(0);               // "0.0.0.0" (sab interface)

nova::NetAddress parsed;
nova::NetAddress::parse("10.0.0.5:9000", parsed);   // galat -> false
```

## UdpSocket

```cpp
nova::UdpSocket socket;
socket.bind("127.0.0.1", 0);            // port 0 = OS koi free port dega
socket.localPort();                     // wahi port jo OS ne diya
socket.localHost();                     // "127.0.0.1"

socket.sendTo("hello", nova::NetAddress::localhost(9000));

std::string text;
nova::NetAddress from;
if (socket.recvFrom(text, from)) {      // non-blocking: true = ek datagram mila
    // from.toString(), from.host, from.port
}
socket.close();                         // destructor bhi khud close karta hai
```

| Function | Matlab |
|---|---|
| `bind(port)` / `bind(host, port)` | socket kholo aur bind karo. `port == 0` -> OS port chunta hai |
| `localPort()` / `localHost()` | bind ke baad asli address (port 0 diya tha to yahi asli hai) |
| `sendTo(data, size, to)` / `sendTo(string, to)` | ek datagram bhejo |
| `recvFrom(buffer, capacity, from)` | **non-blocking** — `>0` bytes, `0` = kuch nahi aaya, `-1` = error |
| `recvFrom(string&, from)` | shortcut — `true` = ek datagram mila (khaali datagram ignore) |
| `setNonBlocking(on)` / `setBroadcast(on)` | socket options |
| `close()` / `isOpen()` | band karo / khula hai? |
| `lastError()` | aakhri fail ki wajah (English text, log ke liye) |

Baatein:

- Socket **hamesha non-blocking** hota hai — `bind()` ke baad bhi `setNonBlocking(true)`
  lagta hai, isliye `recvFrom` kabhi atakta nahi. "Kuch nahi aaya" ek error nahi hai.
- Port 0 dena hi behtar hai (test aur client dono ke liye) — fixed port par do
  process takra jaate hain.
- Windows par `bind()` khud `WSAStartup` karta hai aur `close()` par `WSACleanup`.
  POSIX par wahi `close()` / `fcntl(O_NONBLOCK)` chalta hai.
- Host `"localhost"` ho to seedha `127.0.0.1` mana jaata hai; warna `inet_pton`,
  phir hostname ke liye `getaddrinfo`.
- Ek datagram max 65507 byte (UDP ki hadd) — usse bada bhejne par `false` +
  `lastError()`.

## ReliableChannel

UDP na reliable hai na ordered. `ReliableChannel` uske upar do cheezein pakki
karta hai: **har message pahunchta hai** aur **jo order me bheja gaya, usi order
me milta hai**. Transport tum dete ho (ek callback), isliye yeh socket ke bina
bhi test hota hai.

```cpp
nova::ReliableChannel channel([&socket, &peer](const std::vector<std::uint8_t>& packet) {
    socket.sendTo(packet.data(), packet.size(), peer);
});

channel.send("hello");                       // return = sequence number (>= 1)

// har frame:
channel.poll(dt);                            // time aage + timeout wale resend

// jab bhi socket par packet aaye:
std::vector<std::string> delivered;
channel.onPacket(packetBytes, delivered);    // jo in-order deliver hue wo yahan
```

### Packet ka format

Little-endian, 18 byte header + payload:

```
'N' 'R' | version(1) | flags(1) | seq(u32) | ack(u32) | ackBits(u32) | len(u16) | payload
```

| Field | Matlab |
|---|---|
| `version` | abhi `1` — alag version wala packet chup-chaap gir jaata hai |
| `flags` | bit 0 = payload hai. Khaali payload wala packet = **pure ack** |
| `seq` | is packet ke message ka sequence number (1 se shuru; ack packet me 0) |
| `ack` | humein ab tak ka sabse bada seq mila |
| `ackBits` | usse pehle ke 32 seq — bit `i` = `(ack - 1 - i)` mil chuka hai |
| `len` | payload ke bytes (max 65535) |

### Protocol ke rules

- **Sender** sirf window ke andar wale messages bhejta hai:
  `seq - oldestUnacked < windowSize` (default 32). Baaki queue me rukte hain aur
  ack aane par `poll()`/`send()` ke flush me nikal jaate hain.
- **Resend**: koi message `resendTimeout` (default 0.2 second) tak ack nahi hua to
  wahi packet dobara jaata hai. `maxResends` (default 32) baar bhejne ke baad
  message chhod diya jaata hai (`<= 0` = kabhi nahi chhodna).
- **Receiver** har naye seq ko apne 32-wale window me mark karta hai. Jab shuru
  se lagataar messages taiyaar ho jaate hain, wo order me deliver hote hain
  (`onPacket` ka `out` vector).
- **Duplicate / purana** seq dobara deliver nahi hota — `duplicatePackets()` me
  ginti badhti hai.
- **Window se bahut aage** wala seq (`seq - nextDeliver >= 32`) ya magic/version
  galat packet `droppedPackets()` me jaata hai.
- Har data packet ka jawab ek **ack packet** se jaata hai. Ack packet ka payload
  khaali hota hai, isliye uska ack nahi jaata — loop nahi banta.
- Ack me `ackBits` bhi hota hai, isliye beech me ek packet gir jaane par bhi
  baad wale messages ka ack chala jaata hai (sirf missing wala resend hota hai).

### Stats aur control

```cpp
channel.pendingCount();      // unacked messages
channel.idle();              // sab acked
channel.nextSendSeq();       // agli seq jo send karega
channel.nextReceiveSeq();    // agli seq jo deliver hogi
channel.lastAckedSeq();      // sabse bada seq jo mila
channel.deliveredCount();    // kitne messages deliver hue
channel.sentPackets();       // kitne packets bheje (data + ack)
channel.receivedPackets();   // kitne valid packets aaye
channel.resentPackets();     // kitne resend hue
channel.duplicatePackets();  // kitne duplicate aaye
channel.droppedPackets();    // kitne kachra / bahar-window packets
channel.ackedMessages();     // kitne messages ack hue
channel.time();              // poll() se joda hua samay (second)

channel.setConfig(config);   // windowSize 1..32 clamp, resendTimeout > 0
channel.reset();             // poora state khaali (send callback waisa hi)
```

### Socket ke bina test

```cpp
std::vector<std::vector<std::uint8_t>> wire;
nova::ReliableChannel a([&](const std::vector<std::uint8_t>& p) { wire.push_back(p); });

a.send("one");
wire.clear();          // packet sadak par gir gaya — simulate loss
a.poll(0.25f);         // timeout -> dobara bheja gaya
```

Isi tarah reorder (packets ko ulta deliver karo) aur duplicate (wahi packet do
baar `onPacket`) bhi simulate ho jaate hain.

## Snapshot

```cpp
nova::Snapshot snapshot;
snapshot.time = 1.5;                 // game ka samay (second)
snapshot.tick = 90;                  // server ka tick (optional)

nova::SnapshotEntity hero;
hero.id = 7;
hero.position = nova::Vec2(10.0f, 20.0f);
hero.velocity = nova::Vec2(1.0f, -2.0f);   // extrapolation ke liye
hero.rotation = 0.5f;                      // radians
hero.value = 80.0f;                        // koi bhi scalar — health, score...
snapshot.set(hero);                        // same id = replace

snapshot.find(7);                    // pointer ya nullptr
snapshot.remove(7);                  // true = hata diya
snapshot.size(); snapshot.empty(); snapshot.clear();
```

Binary (network par bhejne ke liye):

```cpp
std::vector<std::uint8_t> bytes = snapshot.toBytes();
nova::Snapshot back;
if (nova::Snapshot::fromBytes(bytes, back)) { /* wapas mil gaya */ }
```

Format: `version(1) | tick(4) | time(8) | count(2) | per entity 28 byte`
(`id, px, py, vx, vy, rotation, value` — sab little-endian). Adhoora data, galat
version ya chhota buffer -> `fromBytes` false deta hai aur `out` ko chhoota nahi.

## SnapshotBuffer — interpolation

Server se snapshots thode-thode der me aate hain (jaise 20 Hz), screen 60 Hz par
chalti hai. `SnapshotBuffer` un dono ke beech ki state nikaal deta hai.

```cpp
nova::SnapshotBuffer buffer(32);          // capacity = kitne snapshots rakhe
buffer.add(snapshot);                     // har network tick par

// render time = abhi ka time - interpolation delay (jaise 0.1s)
nova::Snapshot view = buffer.sample(renderTime);
view.find(7)->position;                   // is frame par hero kahan dikhega
```

`add()` snapshots ko time ke hisaab se sorted rakhta hai:

- beech ka snapshot sahi jagah par baith jaata hai,
- wahi time dobara aaye to naya data purane ko replace karta hai,
- sabse purane se bhi purana snapshot chhod diya jaata hai (`droppedSnapshots()`),
- capacity se zyada ho to sabse purana nikal jaata hai.

### `sample(t)` ka rule

| `t` kahan hai | Kya milta hai |
|---|---|
| buffer khaali | khaali snapshot, `time = t` |
| ek hi snapshot | wahi snapshot, `time = t` |
| `t <= oldest.time` | **clamp** — sabse purana snapshot (peeche extrapolate nahi) |
| `oldest.time < t < latest.time` | do snapshots ke beech **lerp** |
| `t >= latest.time` | **extrapolate**: `position += velocity * dt`, jahan `dt = min(t - latest.time, extrapolationLimit)` |

- `extrapolationLimit` default **0.25 second** hai. Usse aage time jaye to
  extrapolation wahin ruk jaata hai (clamp) — packet der se aaye to entity
  screen se bahar nahi bhaagti.
- `setExtrapolationLimit(0.0)` kar do to extrapolation bilkul band (latest
  snapshot par hi ruk jaayega). Negative de do to 0 maan liya jaata hai.
- Beech me lerp in sab par lagta hai: `position`, `velocity`, `rotation`
  (linearly, radians me — angle wrap ka koi khel nahi), `value`.
- Jo entity sirf ek hi snapshot me hai wo waisa hi rakha jaata hai — gayab nahi
  hota, pop bhi nahi karta.
- Returned snapshot ka `tick` neeche wale (purane) snapshot ka hota hai aur
  `time` tumhara diya hua `t`.

```cpp
buffer.oldest(); buffer.latest(); buffer.at(i);
buffer.oldestTime(); buffer.latestTime();
buffer.size(); buffer.empty(); buffer.capacity();
buffer.setCapacity(16);              // kam karne par purane hat jaate hain
buffer.clear();

nova::SnapshotEntity entity;
buffer.sampleEntity(renderTime, 7, entity);   // true = mil gaya
```

### Interpolation delay kyun

Snapshots network se thode late aate hain. Isliye render time ko "abhi" se thoda
peeche rakhte hain (`now - 0.1s` jaisa) — tab `sample()` ko do asli snapshots ke
beech lerp karne ko milta hai aur chalna smooth dikhta hai. Delay bahut chhota
rakhoge to zyadatar time extrapolation par chalega (rubber-banding), bahut bada
rakhoge to player ko apna input late lagega.

## Poora chhota example

```cpp
#include <nova/Game.hpp>

nova::UdpSocket socket;
socket.bind("127.0.0.1", 0);
const nova::NetAddress peer = nova::NetAddress::localhost(9000);

nova::ReliableChannel channel([&](const std::vector<std::uint8_t>& packet) {
    socket.sendTo(packet.data(), packet.size(), peer);
});

channel.send("hello");

// har frame:
channel.poll(1.0f / 60.0f);
std::string text;
nova::NetAddress from;
while (socket.recvFrom(text, from)) {
    std::vector<std::string> delivered;
    channel.onPacket(std::vector<std::uint8_t>(text.begin(), text.end()), delivered);
    for (const std::string& message : delivered) {
        // order me message mila
    }
}
```

## Tips

- **Fixed port mat use karo** — `bind(0)` karo aur `localPort()` se asli port lo.
  Test aur do processes ek hi machine par isse kabhi nahi takrate.
- `recvFrom` ko loop me chalao jab tak `false` na mile — ek frame me kai datagram
  pade ho sakte hain.
- `poll(dt)` har frame bulao, warna resend timeout kabhi nahi chalega.
- Snapshot me `velocity` bharo — warna extrapolation (position += velocity * dt)
  kuch nahi karega aur late packet par entity ruk jayegi.
- `SnapshotBuffer` ka capacity itna rakho ki kam se kam 2-3 snapshots aa jaayein
  (20 Hz par 32 snapshots = 1.6 second ka itihaas).

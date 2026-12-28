// ============================================================
//  nova::Game net self-check — UDP socket, ReliableChannel, SnapshotBuffer
//
//  Protocol ka zyada hissa bina socket ke test hota hai (packet loss /
//  reorder / duplicate simulate karke). Ek hi jagah asli loopback UDP
//  socket par (127.0.0.1, port 0) retry-with-timeout wala check hai.
// ============================================================

#include <nova/Test.hpp>
#include <nova/Game.hpp>

#include <chrono>
#include <cstdint>
#include <string>
#include <thread>
#include <vector>

using namespace nova;

namespace {

constexpr float kEps = 1e-4f;

std::vector<std::uint8_t> toBytes(const std::string& text)
{
    return std::vector<std::uint8_t>(text.begin(), text.end());
}

// do channels ek "wire" par — packets vector me pade rehte hain, jab chaho
// deliver karo (loss / reorder / duplicate khud simulate hota hai)
struct Wire {
    std::vector<std::vector<std::uint8_t>> toB;
    std::vector<std::vector<std::uint8_t>> toA;
    ReliableChannel a;
    ReliableChannel b;
    std::vector<std::string> gotA;
    std::vector<std::string> gotB;

    explicit Wire(const ReliableConfig& config = ReliableConfig())
    {
        a.setConfig(config);
        b.setConfig(config);
        a.setSendCallback([this](const std::vector<std::uint8_t>& packet) { toB.push_back(packet); });
        b.setSendCallback([this](const std::vector<std::uint8_t>& packet) { toA.push_back(packet); });
    }

    // wire par jo pada hai wo dusre ko de do (dono taraf)
    void pump()
    {
        std::vector<std::vector<std::uint8_t>> forward = std::move(toB);
        toB.clear();
        for (const std::vector<std::uint8_t>& packet : forward) b.onPacket(packet, gotB);

        std::vector<std::vector<std::uint8_t>> backward = std::move(toA);
        toA.clear();
        for (const std::vector<std::uint8_t>& packet : backward) a.onPacket(packet, gotA);
    }

    void step(float dt)
    {
        a.poll(dt);
        b.poll(dt);
        pump();
    }
};

} // namespace

NOVA_TEST_MAIN("net")

    // ============================================================
    //  NetAddress
    // ============================================================
    {
        const NetAddress loop = NetAddress::localhost(7777);
        NOVA_CHECK_STR_EQ(loop.host, "127.0.0.1");
        NOVA_CHECK_EQ(loop.port, 7777);
        NOVA_CHECK_TRUE(loop.valid());
        NOVA_CHECK_STR_EQ(loop.toString(), "127.0.0.1:7777");

        const NetAddress any = NetAddress::any(0);
        NOVA_CHECK_STR_EQ(any.host, "0.0.0.0");
        NOVA_CHECK_FALSE(any.valid());              // port 0 = "koi port nahi"

        NOVA_CHECK_TRUE(loop == NetAddress("127.0.0.1", 7777));
        NOVA_CHECK_TRUE(loop != NetAddress("127.0.0.1", 7778));
        NOVA_CHECK_TRUE(loop != NetAddress("10.0.0.1", 7777));

        NetAddress parsed;
        NOVA_CHECK_TRUE(NetAddress::parse("10.0.0.5:9000", parsed));
        NOVA_CHECK_STR_EQ(parsed.host, "10.0.0.5");
        NOVA_CHECK_EQ(parsed.port, 9000);
        NOVA_CHECK_STR_EQ(parsed.toString(), "10.0.0.5:9000");

        NOVA_CHECK_TRUE(NetAddress::parse("localhost:1", parsed));
        NOVA_CHECK_EQ(parsed.port, 1);

        NOVA_CHECK_FALSE(NetAddress::parse("no-port", parsed));
        NOVA_CHECK_FALSE(NetAddress::parse(":7777", parsed));
        NOVA_CHECK_FALSE(NetAddress::parse("host:", parsed));
        NOVA_CHECK_FALSE(NetAddress::parse("host:abc", parsed));
        NOVA_CHECK_FALSE(NetAddress::parse("host:0", parsed));
        NOVA_CHECK_FALSE(NetAddress::parse("host:70000", parsed));
    }

    // ============================================================
    //  ReliableChannel — normal bhejna (koi loss nahi)
    // ============================================================
    {
        Wire wire;
        const std::uint32_t s1 = wire.a.send("one");
        const std::uint32_t s2 = wire.a.send("two");
        const std::uint32_t s3 = wire.a.send("three");
        NOVA_CHECK_EQ(s1, 1);                       // seq 1 se shuru
        NOVA_CHECK_EQ(s2, 2);
        NOVA_CHECK_EQ(s3, 3);
        NOVA_CHECK_EQ(wire.a.nextSendSeq(), 4);
        NOVA_CHECK_EQ(wire.a.pendingCount(), 3);
        NOVA_CHECK_FALSE(wire.a.idle());

        NOVA_CHECK_EQ(wire.toB.size(), 3);          // teen data packet wire par
        wire.pump();                                // b ko do, ack wapas a ko

        NOVA_CHECK_EQ(wire.gotB.size(), 3);
        NOVA_CHECK_STR_EQ(wire.gotB[0], "one");
        NOVA_CHECK_STR_EQ(wire.gotB[1], "two");
        NOVA_CHECK_STR_EQ(wire.gotB[2], "three");
        NOVA_CHECK_EQ(wire.gotA.size(), 0);         // b ne kuch bheja hi nahi

        wire.pump();                                // ack packets ko a tak pahucha do
        NOVA_CHECK_EQ(wire.a.pendingCount(), 0);    // sab acked
        NOVA_CHECK_TRUE(wire.a.idle());
        NOVA_CHECK_EQ(wire.a.ackedMessages(), 3);
        NOVA_CHECK_EQ(wire.b.nextReceiveSeq(), 4);
        NOVA_CHECK_EQ(wire.b.deliveredCount(), 3);
        NOVA_CHECK_EQ(wire.b.duplicatePackets(), 0);
        NOVA_CHECK_EQ(wire.b.droppedPackets(), 0);
        NOVA_CHECK_EQ(wire.b.resentPackets(), 0);
    }

    // ============================================================
    //  ReliableChannel — dono taraf se baat
    // ============================================================
    {
        Wire wire;
        wire.a.send("ping");
        wire.pump();
        NOVA_CHECK_EQ(wire.gotB.size(), 1);
        wire.b.send("pong");
        wire.pump();
        wire.pump();
        NOVA_CHECK_EQ(wire.gotA.size(), 1);
        NOVA_CHECK_STR_EQ(wire.gotA[0], "pong");
        NOVA_CHECK_EQ(wire.a.deliveredCount(), 1);
        NOVA_CHECK_EQ(wire.b.deliveredCount(), 1);
    }

    // ============================================================
    //  ReliableChannel — packet gir gaya (loss) -> timeout par resend
    // ============================================================
    {
        ReliableConfig config;
        config.resendTimeout = 0.2f;
        Wire wire(config);

        wire.a.send("lost-then-found");
        NOVA_CHECK_EQ(wire.toB.size(), 1);
        wire.toB.clear();                           // packet sadak par gir gaya

        wire.a.poll(0.05f);
        NOVA_CHECK_EQ(wire.toB.size(), 0);          // abhi timeout nahi hua
        NOVA_CHECK_EQ(wire.a.resentPackets(), 0);

        wire.a.poll(0.2f);                          // 0.25s ho gaya -> resend
        NOVA_CHECK_EQ(wire.toB.size(), 1);
        NOVA_CHECK_EQ(wire.a.resentPackets(), 1);

        wire.pump();                                // ab pahunch gaya
        NOVA_CHECK_EQ(wire.gotB.size(), 1);
        NOVA_CHECK_STR_EQ(wire.gotB[0], "lost-then-found");
        wire.pump();
        NOVA_CHECK_TRUE(wire.a.idle());
        NOVA_CHECK_EQ(wire.a.pendingCount(), 0);
    }

    // ============================================================
    //  ReliableChannel — maxResends ke baad message chhod diya jaata hai
    // ============================================================
    {
        ReliableConfig config;
        config.resendTimeout = 0.1f;
        config.maxResends = 2;
        Wire wire(config);

        wire.a.send("never-arrives");
        NOVA_CHECK_EQ(wire.a.pendingCount(), 1);

        for (int i = 0; i < 20; ++i) {
            wire.toB.clear();                       // har baar gir jaata hai
            wire.a.poll(0.1f);
        }
        NOVA_CHECK_EQ(wire.a.pendingCount(), 0);    // chhod diya
        NOVA_CHECK_TRUE(wire.a.idle());
        NOVA_CHECK_EQ(wire.a.resentPackets(), 1);   // pehla bheja + ek resend (maxResends 2)
    }

    // ============================================================
    //  ReliableChannel — out of order aaya packet
    // ============================================================
    {
        Wire wire;
        wire.a.send("A");
        wire.a.send("B");
        wire.a.send("C");
        NOVA_CHECK_EQ(wire.toB.size(), 3);

        std::vector<std::vector<std::uint8_t>> packets = wire.toB;
        wire.toB.clear();

        // C pehle, phir A, phir B
        wire.b.onPacket(packets[2], wire.gotB);
        NOVA_CHECK_EQ(wire.gotB.size(), 0);         // A ka intezaar
        wire.b.onPacket(packets[0], wire.gotB);
        NOVA_CHECK_EQ(wire.gotB.size(), 1);         // A mila, B nahi
        NOVA_CHECK_STR_EQ(wire.gotB[0], "A");
        NOVA_CHECK_EQ(wire.b.nextReceiveSeq(), 2);
        wire.b.onPacket(packets[1], wire.gotB);
        NOVA_CHECK_EQ(wire.gotB.size(), 3);         // B aaya -> B aur C dono
        NOVA_CHECK_STR_EQ(wire.gotB[1], "B");
        NOVA_CHECK_STR_EQ(wire.gotB[2], "C");
        NOVA_CHECK_EQ(wire.b.nextReceiveSeq(), 4);
        NOVA_CHECK_EQ(wire.b.droppedPackets(), 0);
    }

    // ============================================================
    //  ReliableChannel — duplicate packet
    // ============================================================
    {
        Wire wire;
        wire.a.send("dup");
        std::vector<std::vector<std::uint8_t>> packets = wire.toB;
        wire.toB.clear();

        wire.b.onPacket(packets[0], wire.gotB);
        NOVA_CHECK_EQ(wire.gotB.size(), 1);
        wire.b.onPacket(packets[0], wire.gotB);     // wahi packet dobara
        wire.b.onPacket(packets[0], wire.gotB);
        NOVA_CHECK_EQ(wire.gotB.size(), 1);         // sirf ek hi baar deliver
        NOVA_CHECK_EQ(wire.b.duplicatePackets(), 2);
        NOVA_CHECK_EQ(wire.b.deliveredCount(), 1);
    }

    // ============================================================
    //  ReliableChannel — kachra / adhoora packet
    // ============================================================
    {
        Wire wire;
        std::vector<std::string> out;

        wire.a.onPacket(std::vector<std::uint8_t>{}, out);                       // khaali
        wire.a.onPacket(toBytes("garbage-garbage-garbage"), out);                // magic galat
        wire.a.onPacket(std::vector<std::uint8_t>(10, 0xAB), out);               // bahut chhota
        NOVA_CHECK_EQ(out.size(), 0);
        NOVA_CHECK_EQ(wire.a.droppedPackets(), 3);
        NOVA_CHECK_EQ(wire.a.receivedPackets(), 0);                              // koi valid nahi

        // valid header par adhoora payload
        wire.a.send("hello");
        std::vector<std::vector<std::uint8_t>> packets = wire.toB;
        wire.toB.clear();
        std::vector<std::uint8_t> truncated = packets[0];
        truncated.resize(truncated.size() - 2);
        wire.b.onPacket(truncated, wire.gotB);
        NOVA_CHECK_EQ(wire.gotB.size(), 0);
        NOVA_CHECK_EQ(wire.b.droppedPackets(), 1);
    }

    // ============================================================
    //  ReliableChannel — window (ek time par sirf windowSize messages)
    // ============================================================
    {
        ReliableConfig config;
        config.windowSize = 2;
        Wire wire(config);

        wire.a.send("1");
        wire.a.send("2");
        wire.a.send("3");
        wire.a.send("4");
        NOVA_CHECK_EQ(wire.a.pendingCount(), 4);    // sab queue me
        NOVA_CHECK_EQ(wire.toB.size(), 2);          // par sirf 2 nikle

        wire.pump();                                // 1, 2 pahunche + ack wapas
        NOVA_CHECK_EQ(wire.gotB.size(), 2);
        wire.a.poll(0.0f);                          // flush -> agle do
        NOVA_CHECK_EQ(wire.toB.size(), 2);
        wire.pump();
        NOVA_CHECK_EQ(wire.gotB.size(), 4);
        NOVA_CHECK_STR_EQ(wire.gotB[2], "3");
        NOVA_CHECK_STR_EQ(wire.gotB[3], "4");
        wire.pump();
        NOVA_CHECK_TRUE(wire.a.idle());

        // galat config clamp ho jaati hai
        ReliableConfig bad;
        bad.windowSize = 0;
        bad.resendTimeout = -1.0f;
        ReliableChannel channel;
        channel.setConfig(bad);
        NOVA_CHECK_EQ(channel.config().windowSize, 1);
        NOVA_CHECK_GT(channel.config().resendTimeout, 0.0f);

        bad.windowSize = 1000;
        channel.setConfig(bad);
        NOVA_CHECK_EQ(channel.config().windowSize, 32);
    }

    // ============================================================
    //  ReliableChannel — ack bitfield out-of-order ack samajhta hai
    // ============================================================
    {
        Wire wire;
        wire.a.send("x");
        wire.a.send("y");
        wire.a.send("z");
        std::vector<std::vector<std::uint8_t>> packets = wire.toB;
        wire.toB.clear();

        // z pehle (3), phir x (1) — y abhi bhi missing
        wire.b.onPacket(packets[2], wire.gotB);
        wire.b.onPacket(packets[0], wire.gotB);
        std::vector<std::vector<std::uint8_t>> acks = wire.toA;
        wire.toA.clear();
        for (const std::vector<std::uint8_t>& ack : acks) wire.a.onPacket(ack, wire.gotA);
        NOVA_CHECK_EQ(wire.a.pendingCount(), 1);    // sirf "y" bacha
        NOVA_CHECK_EQ(wire.gotB.size(), 1);
        NOVA_CHECK_STR_EQ(wire.gotB[0], "x");

        wire.b.onPacket(packets[1], wire.gotB);
        NOVA_CHECK_EQ(wire.gotB.size(), 3);
        std::vector<std::vector<std::uint8_t>> acks2 = wire.toA;
        wire.toA.clear();
        for (const std::vector<std::uint8_t>& ack : acks2) wire.a.onPacket(ack, wire.gotA);
        NOVA_CHECK_TRUE(wire.a.idle());
    }

    // ============================================================
    //  ReliableChannel — reset, stats, binary payload
    // ============================================================
    {
        Wire wire;
        wire.a.send(std::string("a\0b", 3));         // beech me NUL wala payload
        wire.a.send(std::string(1000, 'z'));         // bada message
        wire.pump();
        wire.pump();
        NOVA_CHECK_EQ(wire.gotB.size(), 2);
        NOVA_CHECK_EQ(wire.gotB[0].size(), 3);
        NOVA_CHECK_EQ(wire.gotB[0][0], 'a');
        NOVA_CHECK_EQ(wire.gotB[0][1], 0);
        NOVA_CHECK_EQ(wire.gotB[0][2], 'b');
        NOVA_CHECK_EQ(wire.gotB[1].size(), 1000);
        NOVA_CHECK_GT(wire.a.sentPackets(), 0);
        NOVA_CHECK_GT(wire.a.receivedPackets(), 0);   // ack packets bhi aaye
        wire.a.poll(0.01f);                           // samay aage badhao
        NOVA_CHECK_GT(wire.a.time(), 0.0f);

        wire.a.reset();
        NOVA_CHECK_EQ(wire.a.pendingCount(), 0);
        NOVA_CHECK_EQ(wire.a.nextSendSeq(), 1);
        NOVA_CHECK_EQ(wire.a.nextReceiveSeq(), 1);
        NOVA_CHECK_EQ(wire.a.ackedMessages(), 0);
        NOVA_CHECK_EQ(wire.a.sentPackets(), 0);
        NOVA_CHECK_NEAR(wire.a.time(), 0.0f, 1e-6f);
        wire.a.send("after-reset");
        NOVA_CHECK_EQ(wire.a.nextSendSeq(), 2);

        // callback ke bina channel — send queue karta hai par kuch bhejta nahi
        ReliableChannel quiet;
        NOVA_CHECK_EQ(quiet.send("queued"), 1);
        NOVA_CHECK_EQ(quiet.pendingCount(), 1);
        quiet.poll(1.0f);
        NOVA_CHECK_EQ(quiet.pendingCount(), 1);
        NOVA_CHECK_EQ(quiet.sentPackets(), 0);
    }

    // ============================================================
    //  Snapshot — entity list + binary round trip
    // ============================================================
    {
        Snapshot snapshot;
        snapshot.time = 1.5;
        snapshot.tick = 90;
        NOVA_CHECK_TRUE(snapshot.empty());
        NOVA_CHECK_EQ(snapshot.size(), 0);
        NOVA_CHECK_TRUE(snapshot.find(7) == nullptr);

        SnapshotEntity hero;
        hero.id = 7;
        hero.position = Vec2(10.0f, 20.0f);
        hero.velocity = Vec2(1.0f, -2.0f);
        hero.rotation = 0.5f;
        hero.value = 80.0f;
        snapshot.set(hero);
        NOVA_CHECK_EQ(snapshot.size(), 1);
        NOVA_CHECK_FALSE(snapshot.empty());
        NOVA_CHECK_TRUE(snapshot.find(7) != nullptr);
        NOVA_CHECK_NEAR(snapshot.find(7)->position.x, 10.0f, kEps);

        // wahi id dobara -> replace, add nahi
        hero.position = Vec2(12.0f, 20.0f);
        snapshot.set(hero);
        NOVA_CHECK_EQ(snapshot.size(), 1);
        NOVA_CHECK_NEAR(snapshot.find(7)->position.x, 12.0f, kEps);

        SnapshotEntity enemy;
        enemy.id = 9;
        enemy.position = Vec2(-3.0f, 4.0f);
        snapshot.set(enemy);
        NOVA_CHECK_EQ(snapshot.size(), 2);
        NOVA_CHECK_TRUE(snapshot.find(9) != nullptr);

        const std::vector<std::uint8_t> bytes = snapshot.toBytes();
        NOVA_CHECK_GT(bytes.size(), 15);

        Snapshot restored;
        NOVA_CHECK_TRUE(Snapshot::fromBytes(bytes, restored));
        NOVA_CHECK_NEAR(restored.time, 1.5, 1e-9);
        NOVA_CHECK_EQ(restored.tick, 90);
        NOVA_CHECK_EQ(restored.size(), 2);
        NOVA_CHECK_NEAR(restored.find(7)->position.x, 12.0f, kEps);
        NOVA_CHECK_NEAR(restored.find(7)->velocity.y, -2.0f, kEps);
        NOVA_CHECK_NEAR(restored.find(7)->rotation, 0.5f, kEps);
        NOVA_CHECK_NEAR(restored.find(7)->value, 80.0f, kEps);
        NOVA_CHECK_NEAR(restored.find(9)->position.x, -3.0f, kEps);

        // galat / adhoora data -> false, out waisa hi
        Snapshot untouched;
        NOVA_CHECK_FALSE(Snapshot::fromBytes(std::vector<std::uint8_t>{}, untouched));
        NOVA_CHECK_FALSE(Snapshot::fromBytes(std::vector<std::uint8_t>{2, 0, 0, 0}, untouched));
        std::vector<std::uint8_t> badVersion = bytes;
        badVersion[0] = 99;
        NOVA_CHECK_FALSE(Snapshot::fromBytes(badVersion, untouched));
        std::vector<std::uint8_t> cut = bytes;
        cut.resize(cut.size() - 5);
        NOVA_CHECK_FALSE(Snapshot::fromBytes(cut, untouched));
        NOVA_CHECK_EQ(untouched.size(), 0);

        NOVA_CHECK_TRUE(snapshot.remove(7));
        NOVA_CHECK_EQ(snapshot.size(), 1);
        NOVA_CHECK_FALSE(snapshot.remove(7));
        snapshot.clear();
        NOVA_CHECK_TRUE(snapshot.empty());
        NOVA_CHECK_EQ(snapshot.tick, 0);
        NOVA_CHECK_NEAR(snapshot.time, 0.0, 1e-9);
    }

    // ============================================================
    //  SnapshotBuffer — add / sorted / capacity
    // ============================================================
    {
        SnapshotBuffer buffer;
        NOVA_CHECK_TRUE(buffer.empty());
        NOVA_CHECK_EQ(buffer.size(), 0);
        NOVA_CHECK_NEAR(buffer.oldestTime(), 0.0, 1e-9);
        NOVA_CHECK_NEAR(buffer.latestTime(), 0.0, 1e-9);
        NOVA_CHECK_TRUE(buffer.sample(1.0).empty());
        NOVA_CHECK_NEAR(buffer.sample(1.0).time, 1.0, 1e-9);

        Snapshot s;
        for (int i = 0; i < 5; ++i) {
            s.time = static_cast<double>(i);
            s.tick = static_cast<std::uint32_t>(i * 10);
            SnapshotEntity entity;
            entity.id = 1;
            entity.position = Vec2(static_cast<float>(i * 10), 0.0f);
            s.set(entity);
            buffer.add(s);
        }
        NOVA_CHECK_EQ(buffer.size(), 5);
        NOVA_CHECK_NEAR(buffer.oldestTime(), 0.0, 1e-9);
        NOVA_CHECK_NEAR(buffer.latestTime(), 4.0, 1e-9);
        NOVA_CHECK_EQ(buffer.at(0).tick, 0);
        NOVA_CHECK_EQ(buffer.at(4).tick, 40);
        NOVA_CHECK_EQ(buffer.at(99).size(), 0);       // galat index -> khaali
        NOVA_CHECK_NEAR(buffer.oldest().time, 0.0, 1e-9);
        NOVA_CHECK_NEAR(buffer.latest().time, 4.0, 1e-9);

        // beech me daala hua snapshot bhi sorted jagah par jaata hai
        s.time = 1.5;
        s.tick = 15;
        buffer.add(s);
        NOVA_CHECK_EQ(buffer.size(), 6);
        NOVA_CHECK_NEAR(buffer.at(2).time, 1.5, 1e-9);
        NOVA_CHECK_EQ(buffer.at(2).tick, 15);

        // sabse purane se bhi purana -> drop
        s.time = -5.0;
        buffer.add(s);
        NOVA_CHECK_EQ(buffer.size(), 6);
        NOVA_CHECK_EQ(buffer.droppedSnapshots(), 1);

        // wahi time dobara -> replace
        s.time = 3.0;
        s.tick = 999;
        buffer.add(s);
        NOVA_CHECK_EQ(buffer.size(), 6);
        NOVA_CHECK_EQ(buffer.at(4).tick, 999);

        // capacity
        buffer.setCapacity(2);
        NOVA_CHECK_EQ(buffer.size(), 2);
        NOVA_CHECK_NEAR(buffer.oldestTime(), 3.0, 1e-9);
        NOVA_CHECK_NEAR(buffer.latestTime(), 4.0, 1e-9);
        buffer.clear();
        NOVA_CHECK_TRUE(buffer.empty());
        NOVA_CHECK_EQ(buffer.droppedSnapshots(), 0);
    }

    // ============================================================
    //  SnapshotBuffer — interpolation
    // ============================================================
    {
        SnapshotBuffer buffer(8);

        Snapshot a;
        a.time = 1.0;
        a.tick = 10;
        SnapshotEntity ea;
        ea.id = 1;
        ea.position = Vec2(0.0f, 0.0f);
        ea.velocity = Vec2(10.0f, 0.0f);
        ea.rotation = 0.0f;
        ea.value = 100.0f;
        a.set(ea);
        SnapshotEntity onlyA;
        onlyA.id = 5;
        onlyA.position = Vec2(7.0f, 7.0f);
        a.set(onlyA);
        buffer.add(a);

        Snapshot b;
        b.time = 2.0;
        b.tick = 20;
        SnapshotEntity eb;
        eb.id = 1;
        eb.position = Vec2(20.0f, 10.0f);
        eb.velocity = Vec2(20.0f, 0.0f);
        eb.rotation = 1.0f;
        eb.value = 40.0f;
        b.set(eb);
        SnapshotEntity onlyB;
        onlyB.id = 6;
        onlyB.position = Vec2(3.0f, 3.0f);
        b.set(onlyB);
        buffer.add(b);

        // beech me: aadha
        Snapshot mid = buffer.sample(1.5);
        NOVA_CHECK_NEAR(mid.time, 1.5, 1e-9);
        NOVA_CHECK_EQ(mid.tick, 10);
        NOVA_CHECK_EQ(mid.size(), 3);                    // 1, 5, 6
        NOVA_CHECK_NEAR(mid.find(1)->position.x, 10.0f, kEps);
        NOVA_CHECK_NEAR(mid.find(1)->position.y, 5.0f, kEps);
        NOVA_CHECK_NEAR(mid.find(1)->velocity.x, 15.0f, kEps);
        NOVA_CHECK_NEAR(mid.find(1)->rotation, 0.5f, kEps);
        NOVA_CHECK_NEAR(mid.find(1)->value, 70.0f, kEps);
        NOVA_CHECK_NEAR(mid.find(5)->position.x, 7.0f, kEps);   // sirf a me tha
        NOVA_CHECK_NEAR(mid.find(6)->position.x, 3.0f, kEps);   // sirf b me tha

        // 25% par
        Snapshot quarter = buffer.sample(1.25);
        NOVA_CHECK_NEAR(quarter.find(1)->position.x, 5.0f, kEps);
        NOVA_CHECK_NEAR(quarter.find(1)->position.y, 2.5f, kEps);
        NOVA_CHECK_NEAR(quarter.find(1)->rotation, 0.25f, kEps);

        // exact snapshot par
        NOVA_CHECK_NEAR(buffer.sample(2.0).find(1)->position.x, 20.0f, kEps);
        NOVA_CHECK_NEAR(buffer.sample(1.0).find(1)->position.x, 0.0f, kEps);

        // peeche: clamp (sabse purana hi milta hai, peeche extrapolate nahi)
        Snapshot before = buffer.sample(0.0);
        NOVA_CHECK_NEAR(before.find(1)->position.x, 0.0f, kEps);
        NOVA_CHECK_NEAR(before.time, 0.0, 1e-9);

        // aage: velocity se extrapolate, par limit ke andar
        Snapshot ahead = buffer.sample(2.1);
        NOVA_CHECK_NEAR(ahead.find(1)->position.x, 22.0f, kEps);   // 20 + 20 * 0.1
        NOVA_CHECK_NEAR(ahead.find(1)->position.y, 10.0f, kEps);

        NOVA_CHECK_NEAR(buffer.extrapolationLimit(), 0.25, 1e-9);
        Snapshot far = buffer.sample(100.0);
        NOVA_CHECK_NEAR(far.find(1)->position.x, 25.0f, kEps);     // 20 + 20 * 0.25 (clamp)
        NOVA_CHECK_NEAR(far.time, 100.0, 1e-9);

        buffer.setExtrapolationLimit(0.0);
        NOVA_CHECK_NEAR(buffer.extrapolationLimit(), 0.0, 1e-9);
        NOVA_CHECK_NEAR(buffer.sample(2.5).find(1)->position.x, 20.0f, kEps);   // bilkul extrapolate nahi
        buffer.setExtrapolationLimit(-3.0);
        NOVA_CHECK_NEAR(buffer.extrapolationLimit(), 0.0, 1e-9);

        // ek hi snapshot
        SnapshotBuffer single;
        single.add(a);
        Snapshot same = single.sample(9.0);
        NOVA_CHECK_EQ(same.size(), 2);
        NOVA_CHECK_NEAR(same.find(1)->position.x, 0.0f, kEps);     // wahi, extrapolate nahi
        NOVA_CHECK_NEAR(same.time, 9.0, 1e-9);

        // sampleEntity
        SnapshotEntity entity;
        NOVA_CHECK_TRUE(buffer.sampleEntity(1.5, 1, entity));
        NOVA_CHECK_NEAR(entity.position.x, 10.0f, kEps);
        NOVA_CHECK_FALSE(buffer.sampleEntity(1.5, 42, entity));
        NOVA_CHECK_FALSE(buffer.sampleEntity(1.5, 1, entity) && entity.id != 1);
    }

    // ============================================================
    //  UdpSocket — asli loopback (127.0.0.1, OS port chunta hai)
    //  Koi fixed port nahi, koi block-forever nahi: deadline wala retry loop.
    // ============================================================
    {
        UdpSocket server;
        NOVA_CHECK_FALSE(server.isOpen());
        NOVA_CHECK_EQ(server.localPort(), 0);
        NOVA_CHECK_FALSE(server.sendTo("x", NetAddress::localhost(9)));   // bind se pehle
        NOVA_CHECK_FALSE(server.lastError().empty());

        NOVA_CHECK_TRUE(server.bind("127.0.0.1", 0));
        NOVA_CHECK_TRUE(server.isOpen());
        NOVA_CHECK_GT(server.localPort(), 0);
        NOVA_CHECK_STR_EQ(server.localHost(), "127.0.0.1");

        UdpSocket client;
        NOVA_CHECK_TRUE(client.bind("127.0.0.1", 0));
        NOVA_CHECK_GT(client.localPort(), 0);
        NOVA_CHECK_NE(client.localPort(), server.localPort());   // dono ko alag port

        // kuch aaya hi nahi -> recvFrom 0 deta hai (block nahi karta)
        std::uint8_t buffer[256];
        NetAddress from;
        NOVA_CHECK_EQ(server.recvFrom(buffer, sizeof(buffer), from), 0);

        const NetAddress serverAddress = NetAddress::localhost(server.localPort());
        NOVA_CHECK_TRUE(client.sendTo("ping", serverAddress));
        NOVA_CHECK_TRUE(client.sendTo(std::string("ping2"), serverAddress));

        // deadline wala loop: 2 second me dono datagram aa jaane chahiye
        int received = 0;
        std::string first;
        std::string second;
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
        while (received < 2 && std::chrono::steady_clock::now() < deadline) {
            std::string text;
            NetAddress source;
            if (server.recvFrom(text, source)) {
                if (received == 0) {
                    first = text;
                    from = source;
                } else {
                    second = text;
                }
                ++received;
            } else {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        }
        NOVA_CHECK_EQ(received, 2);
        NOVA_CHECK_STR_EQ(first, "ping");
        NOVA_CHECK_STR_EQ(second, "ping2");
        NOVA_CHECK_EQ(from.port, client.localPort());     // bhejne wale ka asli port
        NOVA_CHECK_STR_EQ(from.host, "127.0.0.1");

        // wapas jawab
        NOVA_CHECK_TRUE(server.sendTo("pong", from));
        std::string reply;
        NetAddress replyFrom;
        bool gotReply = false;
        const auto replyDeadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
        while (!gotReply && std::chrono::steady_clock::now() < replyDeadline) {
            if (client.recvFrom(reply, replyFrom)) {
                gotReply = true;
            } else {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        }
        NOVA_CHECK_TRUE(gotReply);
        NOVA_CHECK_STR_EQ(reply, "pong");
        NOVA_CHECK_EQ(replyFrom.port, server.localPort());

        // band socket par kuch nahi jaata
        server.close();
        client.close();
        NOVA_CHECK_FALSE(server.isOpen());
        NOVA_CHECK_FALSE(client.isOpen());
        NOVA_CHECK_EQ(server.localPort(), 0);
        NOVA_CHECK_FALSE(server.sendTo("late", serverAddress));
        NOVA_CHECK_EQ(server.recvFrom(buffer, sizeof(buffer), from), -1);

        // port 0 wala default bind (sab interface)
        UdpSocket any;
        NOVA_CHECK_TRUE(any.bind(0));
        NOVA_CHECK_GT(any.localPort(), 0);
        NOVA_CHECK_TRUE(any.setNonBlocking(true));
        NOVA_CHECK_TRUE(any.setBroadcast(true));
        any.close();
    }

    // ============================================================
    //  ReliableChannel + UdpSocket — asli loopback par ek message
    //  (deadline wala loop, koi fixed port nahi)
    // ============================================================
    {
        UdpSocket left;
        UdpSocket right;
        NOVA_CHECK_TRUE(left.bind("127.0.0.1", 0));
        NOVA_CHECK_TRUE(right.bind("127.0.0.1", 0));

        const NetAddress leftAddress = NetAddress::localhost(left.localPort());
        const NetAddress rightAddress = NetAddress::localhost(right.localPort());

        ReliableChannel leftChannel([&left, &rightAddress](const std::vector<std::uint8_t>& packet) {
            left.sendTo(packet.data(), packet.size(), rightAddress);
        });
        ReliableChannel rightChannel([&right, &leftAddress](const std::vector<std::uint8_t>& packet) {
            right.sendTo(packet.data(), packet.size(), leftAddress);
        });

        leftChannel.send("hello over udp");

        std::vector<std::string> delivered;
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
        while (delivered.empty() && std::chrono::steady_clock::now() < deadline) {
            leftChannel.poll(0.02f);
            rightChannel.poll(0.02f);

            std::string text;
            NetAddress from;
            while (left.recvFrom(text, from)) leftChannel.onPacket(toBytes(text), delivered);
            while (right.recvFrom(text, from)) rightChannel.onPacket(toBytes(text), delivered);

            if (delivered.empty()) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }

        NOVA_CHECK_EQ(delivered.size(), 1);
        NOVA_CHECK_STR_EQ(delivered[0], "hello over udp");
        NOVA_CHECK_EQ(rightChannel.deliveredCount(), 1);
        NOVA_CHECK_EQ(rightChannel.nextReceiveSeq(), 2);

        left.close();
        right.close();
    }

NOVA_TEST_END()

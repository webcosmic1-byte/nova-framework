// ============================================================
//  nova::Game — bug-fix regression checks
//
//  Har check ek bug ka hai jo pehle tha (Net / EventBus / ECS / Transform /
//  Animation / Audio / Font / Renderer). Ye test sirf un fixes ko pin karta
//  hai — normal feature tests apne module ke test me hain.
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

// do reliable channel ek wire par (packets vector me padhe rehte hain)
struct Wire {
    std::vector<std::vector<std::uint8_t>> toB;
    std::vector<std::vector<std::uint8_t>> toA;
    ReliableChannel a;
    ReliableChannel b;
    std::vector<std::string> gotA;
    std::vector<std::string> gotB;

    Wire()
    {
        a.setSendCallback([this](const std::vector<std::uint8_t>& packet) { toB.push_back(packet); });
        b.setSendCallback([this](const std::vector<std::uint8_t>& packet) { toA.push_back(packet); });
    }

    void pump()
    {
        std::vector<std::vector<std::uint8_t>> forward = std::move(toB);
        toB.clear();
        for (const std::vector<std::uint8_t>& packet : forward) b.onPacket(packet, gotB);

        std::vector<std::vector<std::uint8_t>> backward = std::move(toA);
        toA.clear();
        for (const std::vector<std::uint8_t>& packet : backward) a.onPacket(packet, gotA);
    }
};

// chhote little-endian byte builder (WAV banane ke liye)
struct Bytes {
    std::vector<std::uint8_t> data;

    void tag(const char* text)
    {
        for (const char* p = text; *p != '\0'; ++p) data.push_back(static_cast<std::uint8_t>(*p));
    }
    void u16(unsigned value)
    {
        data.push_back(static_cast<std::uint8_t>(value & 0xFFu));
        data.push_back(static_cast<std::uint8_t>((value >> 8) & 0xFFu));
    }
    void u32(std::uint32_t value)
    {
        data.push_back(static_cast<std::uint8_t>(value & 0xFFu));
        data.push_back(static_cast<std::uint8_t>((value >> 8) & 0xFFu));
        data.push_back(static_cast<std::uint8_t>((value >> 16) & 0xFFu));
        data.push_back(static_cast<std::uint8_t>((value >> 24) & 0xFFu));
    }
};

// 16-bit mono WAV, diya hua sampleRate (uint32 — 2^31 se bada bhi ho sakta hai)
std::vector<std::uint8_t> buildWav(std::uint32_t rate, int frames)
{
    Bytes b;
    const std::size_t dataSize = static_cast<std::size_t>(frames) * 2u;
    b.tag("RIFF");
    b.u32(static_cast<std::uint32_t>(36 + dataSize));
    b.tag("WAVE");
    b.tag("fmt ");
    b.u32(16);
    b.u16(1);              // PCM
    b.u16(1);              // mono
    b.u32(rate);
    b.u32(rate * 2u);      // byteRate (loader ignore karta hai)
    b.u16(2);              // blockAlign
    b.u16(16);             // bits
    b.tag("data");
    b.u32(static_cast<std::uint32_t>(dataSize));
    for (int i = 0; i < frames; ++i) {
        b.u16(0x4000);     // ~0.5
    }
    return b.data;
}

} // namespace

NOVA_TEST_MAIN("game fix regression")

    // ============================================================
    //  Bug 1 — khaali payload wala message bhi ek message hai
    //  (pehle use pure ack samajh kar chhod diya jata tha, seq record nahi
    //   hota tha aur deliverSeq_ kabhi aage nahi badhta tha)
    // ============================================================
    {
        Wire wire;
        const std::uint32_t seq = wire.a.send("");
        NOVA_CHECK_EQ(seq, 1);

        wire.pump();                                 // data packet b ko + ack wapas a ko
        NOVA_CHECK_EQ(wire.gotB.size(), 1);
        NOVA_CHECK_STR_EQ(wire.gotB[0], "");
        NOVA_CHECK_EQ(wire.b.nextReceiveSeq(), 2);   // seq record hua
        NOVA_CHECK_EQ(wire.b.deliveredCount(), 1);

        wire.pump();                                 // ack a tak pahunche
        NOVA_CHECK_TRUE(wire.a.idle());

        // uske baad ka message bhi normal deliver ho
        wire.a.send("after");
        wire.pump();
        NOVA_CHECK_EQ(wire.gotB.size(), 2);
        NOVA_CHECK_STR_EQ(wire.gotB[1], "after");
        NOVA_CHECK_EQ(wire.b.nextReceiveSeq(), 3);
    }
    // window bharne wala case: 40 khaali message — pehle 32 par atak jata tha
    {
        Wire wire;
        for (int i = 0; i < 40; ++i) {
            wire.a.send("");
            wire.pump();
        }
        NOVA_CHECK_EQ(wire.gotB.size(), 40);
        NOVA_CHECK_EQ(wire.b.nextReceiveSeq(), 41);
        NOVA_CHECK_EQ(wire.b.deliveredCount(), 40);
        wire.pump();
        NOVA_CHECK_TRUE(wire.a.idle());
    }

    // ============================================================
    //  Bug 2 — kMaxPayload se bada payload chupchap katta nahi, mana hota hai
    //  (aur 65535 byte payload ka datagram UDP ki 65507 limit tod deta tha)
    // ============================================================
    {
        Wire wire;
        const std::string tooBig(65535, 'z');
        NOVA_CHECK_THROWS(wire.a.send(tooBig));
        NOVA_CHECK_THROWS(wire.a.send(std::string(70000, 'z')));
        NOVA_CHECK_EQ(wire.a.pendingCount(), 0);      // queue me kuch nahi gaya
        NOVA_CHECK_EQ(wire.toB.size(), 0);            // wire par kuch nahi gaya

        // sabse bada valid payload: 65489 byte + 18 byte header = 65507 (UDP limit)
        const std::string biggest(65489, 'y');
        wire.a.send(biggest);
        NOVA_CHECK_EQ(wire.toB.size(), 1);
        NOVA_CHECK_LE(wire.toB[0].size(), static_cast<std::size_t>(65507));
        wire.pump();
        NOVA_CHECK_EQ(wire.gotB.size(), 1);
        NOVA_CHECK_EQ(wire.gotB[0].size(), 65489);
    }

    // ============================================================
    //  Bug 15 — UdpSocket::sendTo 65507 se bada datagram leta hi nahi
    // ============================================================
    {
        UdpSocket receiver;
        NOVA_CHECK_TRUE(receiver.bind("127.0.0.1", 0));
        NOVA_CHECK_TRUE(receiver.setNonBlocking(true));

        UdpSocket sender;
        NOVA_CHECK_TRUE(sender.bind("127.0.0.1", 0));

        const NetAddress to = NetAddress::localhost(receiver.localPort());

        // 65507 abhi bhi chalna chahiye
        const std::string maxDatagram(65507, 'q');
        NOVA_CHECK_TRUE(sender.sendTo(maxDatagram, to));

        NetAddress from;
        std::string received;
        for (int i = 0; i < 200 && !receiver.recvFrom(received, from); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        NOVA_CHECK_EQ(received.size(), static_cast<std::size_t>(65507));

        // 65508..65535 seedha sendto tak nahi jaane chahiye (EMGSIZE nahi)
        const std::string overMax(65508, 'q');
        NOVA_CHECK_FALSE(sender.sendTo(overMax, to));
        NOVA_CHECK_TRUE(sender.lastError().find("65507") != std::string::npos);
        NOVA_CHECK_TRUE(sender.lastError().find("sendto") == std::string::npos);

        sender.close();
        receiver.close();
    }

    // ============================================================
    //  Bug 10 — dispatch ke beech off() once() listener ko bhi rokta hai
    // ============================================================
    {
        struct Ev {
            int value = 0;
        };

        EventBus bus;
        int onceCalls = 0;
        EventBus::ListenerId onceId = EventBus::kInvalidListener;
        // ye listener pehle chalta hai aur once listener ko off kar deta hai
        bus.on<Ev>([&bus, &onceId](const Ev&) { bus.off(onceId); });
        onceId = bus.once<Ev>([&onceCalls](const Ev&) { ++onceCalls; });

        NOVA_CHECK_EQ(bus.emit(Ev{1}), 1);        // sirf pehla listener chala
        NOVA_CHECK_EQ(onceCalls, 0);              // once wala nahi
        NOVA_CHECK_EQ(bus.listenerCount<Ev>(), static_cast<std::size_t>(1));
    }
    // normal once abhi bhi ek hi baar chalta hai, nested emit me dobara nahi
    {
        struct Ev {
            int value = 0;
        };

        EventBus bus;
        int onceCalls = 0;
        bus.once<Ev>([&bus, &onceCalls](const Ev&) {
            ++onceCalls;
            bus.emit(Ev{99});                     // nested emit
        });
        NOVA_CHECK_EQ(bus.emit(Ev{1}), 1);
        NOVA_CHECK_EQ(onceCalls, 1);
        NOVA_CHECK_EQ(bus.listenerCount<Ev>(), static_cast<std::size_t>(0));
        NOVA_CHECK_EQ(bus.emit(Ev{2}), 0);        // ab koi listener nahi
    }

    // ============================================================
    //  Bug 11 — each() ke callback me entity destroy karne se null deref
    //  (pehle snapshot ke baad wale entity ka get<T>() nullptr aata tha)
    // ============================================================
    {
        struct Pos {
            int value = 0;
        };

        World world;
        const Entity first = world.create("first");
        const Entity second = world.create("second");
        const Entity third = world.create("third");
        world.add<Pos>(first, Pos{1});
        world.add<Pos>(second, Pos{2});
        world.add<Pos>(third, Pos{3});

        int visited = 0;
        int sum = 0;
        world.each<Pos>([&](Entity entity, Pos& pos) {
            ++visited;
            if (visited == 1) sum = pos.value;
            // jo bhi aur bache hain sabko destroy kar do (order par bharosa nahi karte —
            // view() unordered_map se aata hai)
            for (const Entity other : {first, second, third}) {
                if (other != entity) world.destroy(other);
            }
        });
        NOVA_CHECK_EQ(visited, 1);                // baaki sab destroy ho gaye
        NOVA_CHECK_EQ(world.entityCount(), static_cast<std::size_t>(1));
        NOVA_CHECK_TRUE(sum >= 1 && sum <= 3);
    }

    // ============================================================
    //  Bug 12 — Transform::inverse() non-uniform scale par sahi hona chahiye
    //  (pehle R^-1 * S^-1 lagta tha, sahi S^-1 * R^-1 * (p - pos) hai)
    // ============================================================
    {
        Transform transform;
        transform.position = Vec3(1.0f, 2.0f, 3.0f);
        transform.rotation = Quaternion::fromAxisAngle(Vec3(0.0f, 0.0f, 1.0f), 0.7f);
        transform.scale = Vec3(2.0f, 5.0f, 0.5f);          // non-uniform

        const Vec3 local(1.5f, -0.25f, 2.0f);
        const Vec3 world = transform.transformPoint(local);
        const Transform back = transform.inverse();
        const Vec3 round = back.transformPoint(world);

        NOVA_CHECK_NEAR(round.x, local.x, 1e-4);
        NOVA_CHECK_NEAR(round.y, local.y, 1e-4);
        NOVA_CHECK_NEAR(round.z, local.z, 1e-4);

        // inverse().matrix() bhi wahi map deta hai jo transformPoint deta hai
        const Vec3 viaMatrix = back.matrix().transformPoint(world);
        NOVA_CHECK_NEAR(viaMatrix.x, local.x, 1e-4);
        NOVA_CHECK_NEAR(viaMatrix.y, local.y, 1e-4);
        NOVA_CHECK_NEAR(viaMatrix.z, local.z, 1e-4);

        // forward transform ka order waisa hi rahe (R * S * p + pos)
        NOVA_CHECK_TRUE(transform.transformPoint(local).approxEquals(world, 1e-5f));
    }

    // ============================================================
    //  Bug 13 — floatTrack()/vec3Track() ka reference reallocation par zinda rahe
    // ============================================================
    {
        AnimationClip clip("c", 0.0f, true);
        KeyframeTrack<float>& floatRef = clip.floatTrack("opacity");
        KeyframeTrack<Vec3>& vecRef = clip.vec3Track("position");

        for (int i = 0; i < 64; ++i) {
            clip.floatTrack("f" + std::to_string(i));
            clip.vec3Track("v" + std::to_string(i));
        }

        // purane reference abhi bhi usi track par hone chahiye (dangling nahi)
        NOVA_CHECK_TRUE(&floatRef == &clip.floatTrack("opacity"));
        NOVA_CHECK_TRUE(&vecRef == &clip.vec3Track("position"));

        floatRef.addKey(0.0f, 1.0f).addKey(1.0f, 0.0f);
        vecRef.addKey(0.0f, Vec3(0.0f, 0.0f, 0.0f)).addKey(1.0f, Vec3(0.0f, 2.0f, 0.0f));

        const KeyframeTrack<float>* found = clip.findFloatTrack("opacity");
        NOVA_CHECK_TRUE(found != nullptr);
        NOVA_CHECK_EQ(found == nullptr ? 0 : found->size(), static_cast<std::size_t>(2));
        NOVA_CHECK_NEAR(clip.sample(0.5f).floats.at("opacity"), 0.5, 1e-5);
    }

    // ============================================================
    //  Bug 14 — distanceAttenuation: min > max par poora volume nahi
    // ============================================================
    {
        NOVA_CHECK_NEAR(AudioMixer::distanceAttenuation(0.0f, 10.0f, 5.0f), 0.0, 1e-6);
        NOVA_CHECK_NEAR(AudioMixer::distanceAttenuation(7.0f, 10.0f, 5.0f), 0.0, 1e-6);
        NOVA_CHECK_NEAR(AudioMixer::distanceAttenuation(100.0f, 10.0f, 5.0f), 0.0, 1e-6);
        // normal range pehle jaisi hi
        NOVA_CHECK_NEAR(AudioMixer::distanceAttenuation(5.5f, 1.0f, 10.0f), 0.5, 1e-6);
    }

    // ============================================================
    //  Bug 17 — WAV ka sampleRate int me overflow ho to clip load fail
    // ============================================================
    {
        AudioLoader loader;
        AudioClip clip;

        // theek rate pehle chalna chahiye
        NOVA_CHECK_TRUE(loader.loadWav(buildWav(44100u, 4), clip));
        NOVA_CHECK_EQ(clip.sampleRate, 44100);

        // 2^31 se bada rate: pehle negative sampleRate wala "loaded" clip milta tha
        const std::vector<std::uint8_t> huge = buildWav(0x80000001u, 4);
        AudioClip bad;
        NOVA_CHECK_FALSE(loader.loadWav(huge, bad));
        NOVA_CHECK_TRUE(loader.lastError().find("sampleRate") != std::string::npos);
        NOVA_CHECK_TRUE(bad.samples.empty());
    }

    // ============================================================
    //  Bug 18 — CanvasTarget::getPixel() bounds ke bahar transparent deta hai
    // ============================================================
    {
        Canvas canvas(4, 4);
        canvas.clear(Rgba(255, 0, 0, 255));
        CanvasTarget target(canvas);

        NOVA_CHECK_TRUE(target.getPixel(0, 0) == Rgba(255, 0, 0, 255));
        NOVA_CHECK_TRUE(target.getPixel(-1, 0) == kTransparent);
        NOVA_CHECK_TRUE(target.getPixel(0, -1) == kTransparent);
        NOVA_CHECK_TRUE(target.getPixel(4, 0) == kTransparent);
        NOVA_CHECK_TRUE(target.getPixel(0, 4) == kTransparent);
        NOVA_CHECK_TRUE(target.getPixel(100000, 100000) == kTransparent);
    }

NOVA_TEST_END()

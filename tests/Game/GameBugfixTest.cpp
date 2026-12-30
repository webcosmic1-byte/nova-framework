// ============================================================
//  nova::Game bugfix regression test
//
//  Review ke 20 Game findings (7 rendering + 13 simulation) ke liye
//  ek-ek regression check. Har block ek fix ko pakadta hai.
// ============================================================

#include <nova/Test.hpp>
#include <nova/Game.hpp>
#include <nova/File/FileSystem.hpp>
#include <nova/File/TempFile.hpp>

#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <typeindex>
#include <vector>

using namespace nova;

namespace {

const Rgba kBlack(0, 0, 0, 255);
const Rgba kRed(255, 0, 0, 255);
const Rgba kOpaqueWhite(255, 255, 255, 255);

int countOpaque(const Canvas& canvas)
{
    int count = 0;
    for (int y = 0; y < canvas.height(); ++y) {
        for (int x = 0; x < canvas.width(); ++x) {
            if (canvas.pixel(x, y).a != 0) { ++count; }
        }
    }
    return count;
}

// Ui text field ke liye chhota frame harness (UiTest jaisa)
struct UiHarness {
    UiContext ui;
    Canvas canvas;
    Input input;

    UiHarness(int width, int height) : canvas(width, height) {}

    void begin() { ui.beginFrame(input, canvas, 1.0f / 60.0f); }
    void end()
    {
        ui.endFrame();
        input.beginFrame();
    }
    void moveTo(float x, float y) { input.setMousePosition(x, y); }
    void press() { input.setMouseButton(MouseButton::Left, true); }
    void release() { input.setMouseButton(MouseButton::Left, false); }
};

struct DamageEvent {
    int amount = 0;
};

} // namespace

NOVA_TEST_MAIN("game-bugfix")

    // ============================================================
    //  R1. PerlinNoise::noise(x, y, z) — perm_[512] ke bahar read nahi
    //      (zi == 255 wale inputs par bhi value finite + [-1, 1] me)
    // ============================================================
    {
        for (int seed = 0; seed < 8; ++seed) {
            const PerlinNoise noise(seed);
            for (float z = 255.0f; z < 256.0f; z += 0.05f) {
                for (float x = 0.0f; x < 4.0f; x += 0.5f) {
                    for (float y = 0.0f; y < 4.0f; y += 0.5f) {
                        const float v = noise.noise(x, y, z);
                        NOVA_CHECK_TRUE(std::isfinite(v));
                        NOVA_CHECK_TRUE(v >= -1.0001f && v <= 1.0001f);
                    }
                }
            }
            // deterministic (koi garbage memory ka asar nahi)
            const float a = noise.noise(0.25f, 0.5f, 255.75f);
            const float b = noise.noise(0.25f, 0.5f, 255.75f);
            NOVA_CHECK_NEAR(a, b, 1e-6f);
        }
    }

    // ============================================================
    //  R2. Tilemap TMX: tileheight alag ho to object collision sahi rows me
    //      + bahut bade object coords par cast UB nahi
    // ============================================================
    {
        const std::string xml = R"(<map width="4" height="4" tilewidth="64" tileheight="32">
  <layer name="ground"><data encoding="csv">0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0</data></layer>
  <objectgroup name="collision"><object id="1" x="0" y="0" width="64" height="64"/></objectgroup>
</map>)";
        Tilemap map;
        NOVA_CHECK_TRUE(map.loadTmx(xml));
        NOVA_CHECK_NEAR(map.tileSize(), 64.0f, 1e-4f);
        NOVA_CHECK_NEAR(map.tileHeight(), 32.0f, 1e-4f);
        NOVA_CHECK_TRUE(map.isSolid(0, 0));
        NOVA_CHECK_TRUE(map.isSolid(0, 1));       // 64px height = 2 rows of 32
        NOVA_CHECK_FALSE(map.isSolid(0, 2));

        // non-square map me worldToTile y ke liye tileHeight use karta hai
        const GridPos g = map.worldToTile(Vec2(10.0f, 40.0f));
        NOVA_CHECK_EQ(g.x, 0);
        NOVA_CHECK_EQ(g.y, 1);
    }
    {
        const std::string xml = R"(<map width="3" height="3" tilewidth="16" tileheight="16">
  <layer name="ground"><data encoding="csv">0,0,0,0,0,0,0,0,0</data></layer>
  <objectgroup name="collision"><object id="1" x="1e30" y="-1e30" width="1e30" height="1e30"/></objectgroup>
</map>)";
        Tilemap map;
        NOVA_CHECK_TRUE(map.loadTmx(xml));        // UB/crash nahi
        NOVA_CHECK_EQ(map.solidCount(), 0u);      // clamp ke baad bhi map ke bahar
    }

    // ============================================================
    //  R3. rasterize() aur fillCircle() ek hi pixel-centre convention
    // ============================================================
    {
        Canvas canvas(32, 32, kBlack);
        Renderer renderer(canvas);
        renderer.fillCircle(10.0f, 10.0f, 1.0f, kRed);
        NOVA_CHECK_TRUE(canvas.pixel(10, 10) == kRed);
        NOVA_CHECK_TRUE(canvas.pixel(9, 10) == kRed);
        NOVA_CHECK_TRUE(canvas.pixel(11, 10) == kRed);
        NOVA_CHECK_TRUE(canvas.pixel(10, 9) == kRed);
        NOVA_CHECK_TRUE(canvas.pixel(10, 11) == kRed);
        NOVA_CHECK_TRUE(canvas.pixel(8, 10) == kBlack);
    }
    {
        // triangle (10,10)-(12,10)-(10,12): pixel (11,11) isi triangle me hai
        // (integer sampling par). +0.5 sampling par (11.5,11.5) bahar chala jaata tha.
        Canvas canvas(32, 32, kBlack);
        Renderer renderer(canvas);
        renderer.drawTriangle(Vec2(10.0f, 10.0f), Vec2(12.0f, 10.0f), Vec2(10.0f, 12.0f), kRed);
        NOVA_CHECK_TRUE(canvas.pixel(11, 11) == kRed);
        NOVA_CHECK_TRUE(canvas.pixel(10, 10) == kRed);
        NOVA_CHECK_TRUE(canvas.pixel(9, 9) == kBlack);
    }

    // ============================================================
    //  R4. 2D paths me float -> int cast se pehle clamp (bade world coords)
    // ============================================================
    {
        Canvas canvas(64, 64);
        Renderer renderer(canvas);
        Camera2D camera;
        camera.viewport = Vec2(64.0f, 64.0f);
        camera.position = Vec2(0.0f, 0.0f);
        renderer.setCamera(camera);

        const float huge = 1.0e12f;
        renderer.drawTriangle(Vec2(huge, huge), Vec2(huge + 10.0f, huge),
                              Vec2(huge, huge + 10.0f), kRed);
        renderer.fillRect(huge, huge, huge, huge, kRed);
        renderer.fillCircle(huge, huge, huge, kRed);
        renderer.drawCircle(-huge, -huge, huge, kRed);
        renderer.drawLine(huge, huge, huge * 2.0f, huge * 2.0f, kRed);
        NOVA_CHECK_EQ(countOpaque(canvas), 0);    // canvas me kuch nahi gira

        renderer.clearCamera();
        renderer.fillRect(1.0f, 1.0f, 2.0f, 2.0f, kRed);   // normal draw abhi bhi chalta hai
        NOVA_CHECK_EQ(countOpaque(canvas), 4);
    }

    // ============================================================
    //  R5. Camera2D::rotation par fillRect tilted quad banta hai
    // ============================================================
    {
        Canvas canvas(64, 64);
        Renderer renderer(canvas);
        Camera2D camera;
        camera.viewport = Vec2(64.0f, 64.0f);
        camera.position = Vec2(0.0f, 0.0f);
        camera.rotation = 0.7853982f;              // 45 degree
        renderer.setCamera(camera);
        renderer.fillRect(-5.0f, -5.0f, 10.0f, 10.0f, kRed);
        const int filled = countOpaque(canvas);
        // ghoome hue 10x10 square ka area ~100 pixels (purana axis-aligned box
        // galat shape/size deta tha — lagbhag kuch bhi nahi)
        NOVA_CHECK_TRUE(filled >= 70 && filled <= 140);
    }

    // ============================================================
    //  R6. drawText camera zoom ke saath scale hota hai
    // ============================================================
    {
        const BitmapFont& font = BitmapFont::standard();
        Canvas small(120, 60);
        Renderer r1(small);
        Camera2D c1;
        c1.viewport = Vec2(120.0f, 60.0f);
        c1.position = Vec2(0.0f, 0.0f);
        c1.zoom = 1.0f;
        r1.setCamera(c1);
        r1.drawText(font, "HI", 10.0f, 10.0f, kOpaqueWhite);
        const int atOne = countOpaque(small);

        Canvas big(120, 60);
        Renderer r2(big);
        Camera2D c2 = c1;
        c2.zoom = 2.0f;
        r2.setCamera(c2);
        r2.drawText(font, "HI", 10.0f, 10.0f, kOpaqueWhite);
        const int atTwo = countOpaque(big);

        NOVA_CHECK_TRUE(atOne > 0);
        NOVA_CHECK_TRUE(atTwo > atOne * 2);       // 2x zoom = kaafi bade glyphs
    }

    // ============================================================
    //  R7. SpriteAtlas::sprite() sheet ki copy nahi banata
    // ============================================================
    {
        Image sheet(64, 64, kRed);
        SpriteAtlas atlas(sheet);
        NOVA_CHECK_TRUE(atlas.addRegion("a", 0, 0, 16, 16));
        NOVA_CHECK_TRUE(atlas.addRegion("b", 16, 0, 16, 16));

        const Sprite a = atlas.sprite("a");
        const Sprite b = atlas.sprite("b");
        NOVA_CHECK_TRUE(a.valid());
        NOVA_CHECK_TRUE(b.valid());
        NOVA_CHECK_TRUE(a.image() != nullptr);
        NOVA_CHECK_TRUE(a.image().get() == b.image().get());          // wahi ek sheet
        NOVA_CHECK_TRUE(a.image().get() == atlas.imagePtr().get());
        NOVA_CHECK_TRUE(a.image().use_count() <= 3);                  // koi extra copy nahi
    }

    // ============================================================
    //  S1. PhysicsWorld::step() sub-stepping — patli deewar se tunnelling nahi
    // ============================================================
    {
        PhysicsWorld world;
        world.gravity = Vec2::zero();
        world.addStaticBox(Vec2(0.0f, 0.0f), Vec2(0.05f, 10.0f));    // 0.1 patli wall
        Body& bullet = world.addCircle(Vec2(-5.0f, 0.0f), 0.05f, 1.0f);
        bullet.velocity = Vec2(60.0f, 0.0f);                          // 1 unit per step

        world.step(1.0f / 60.0f);
        NOVA_CHECK_TRUE(bullet.position.x < 0.0f);                     // wall ke paar nahi gaya
    }

    // ============================================================
    //  S2. slab2D: t = 0 par exact touch -> normal zero nahi
    // ============================================================
    {
        const SweepHit hit = Physics::sweepBoxBox(Vec2(0.0f, 0.0f), Vec2(1.0f, 1.0f),
                                                  Vec2(1.0f, 0.0f), Vec2(2.0f, 0.0f),
                                                  Vec2(1.0f, 1.0f), Vec2(0.0f, 0.0f), 1.0f);
        NOVA_CHECK_TRUE(hit.hit);
        NOVA_CHECK_NEAR(hit.time, 0.0f, 1e-4f);
        NOVA_CHECK_NEAR(hit.normal.x, 1.0f, 1e-4f);
        NOVA_CHECK_NEAR(hit.normal.y, 0.0f, 1e-4f);
    }

    // ============================================================
    //  S3. NavMesh::findPath — heuristic goal polygon ke centroid se
    //      (admissible), isliye sasta corridor chunta hai
    // ============================================================
    {
        NavMesh mesh;
        // G = lamba goal polygon; L / R = uske dono sire ke corridors
        const int g = mesh.addPolygon({Vec2(0.0f, 0.0f), Vec2(20.0f, 0.0f),
                                       Vec2(20.0f, 1.0f), Vec2(0.0f, 1.0f)});
        const int l = mesh.addPolygon({Vec2(-1.0f, 0.0f), Vec2(0.0f, 0.0f),
                                       Vec2(0.0f, 1.0f), Vec2(-1.0f, 1.0f)});
        mesh.addPolygon({Vec2(20.0f, 0.0f), Vec2(21.0f, 0.0f),
                         Vec2(21.0f, 1.0f), Vec2(20.0f, 1.0f)});
        mesh.addPolygon({Vec2(-1.0f, 1.0f), Vec2(0.0f, 1.0f),
                         Vec2(0.0f, 2.0f), Vec2(-1.0f, 2.0f)});
        mesh.addPolygon({Vec2(0.0f, 1.0f), Vec2(20.0f, 1.0f),
                         Vec2(20.0f, 2.0f), Vec2(0.0f, 2.0f)});
        mesh.addPolygon({Vec2(20.0f, 1.0f), Vec2(21.0f, 1.0f),
                         Vec2(21.0f, 2.0f), Vec2(20.0f, 2.0f)});
        mesh.build();
        NOVA_CHECK_TRUE(g >= 0);
        NOVA_CHECK_TRUE(l >= 0);

        const Vec2 start(-0.5f, 1.5f);
        const Vec2 goal(19.5f, 0.5f);              // goal polygon ke centroid se door
        const std::vector<Vec2> path = mesh.findPath(start, goal);
        NOVA_CHECK_TRUE(path.size() >= 3);         // left door se hokar jaata hai
        NOVA_CHECK_TRUE(path.front().distance(start) < 1e-3f);
        NOVA_CHECK_TRUE(path.back().distance(goal) < 1e-3f);
        for (const Vec2& point : path) { NOVA_CHECK_TRUE(mesh.contains(point)); }
    }

    // ============================================================
    //  S4. AudioMixer::setVoiceVolume — spatial voice ka attenuation bacha rehta hai
    // ============================================================
    {
        std::vector<float> samples(64, 0.25f);
        AudioClip clip;
        clip.sampleRate = 8000;
        clip.channels = 1;
        clip.samples = samples;

        AudioMixer mixer;
        mixer.setListenerPosition(Vec3::zero());
        const int id = mixer.playAt(clip, Vec3(25.0f, 0.0f, 0.0f), 1.0f, false, 1.0f, 50.0f);
        NOVA_CHECK_TRUE(id != AudioMixer::kInvalidVoice);

        const AudioVoice* before = mixer.findVoice(id);
        NOVA_CHECK_TRUE(before != nullptr);
        const float expected = AudioMixer::distanceAttenuation(25.0f, 1.0f, 50.0f);
        NOVA_CHECK_NEAR(before->volume, expected, 1e-3f);  // aadha raasta = aadha volume

        NOVA_CHECK_TRUE(mixer.setVoiceVolume(id, 0.8f));
        const AudioVoice* after = mixer.findVoice(id);
        NOVA_CHECK_TRUE(after != nullptr);
        NOVA_CHECK_NEAR(after->baseVolume, 0.8f, 1e-4f);
        NOVA_CHECK_NEAR(after->volume, 0.8f * expected, 1e-3f);   // attenuation bachi rehti hai
    }

    // ============================================================
    //  S5. AssetHandle::useCount — sirf handles ginta hai (cache ka ref nahi)
    // ============================================================
    {
        const std::string dir = TempFile::uniquePath("nova-gamebugfix-assets");
        FileSystem::createDirectories(dir);
        FileSystem::writeAll(FileSystem::join(dir, "hello.txt"), "hello nova");

        AssetManager assets(dir);
        AssetHandle<std::string> text = assets.loadText("hello.txt");
        NOVA_CHECK_TRUE(text.valid());
        NOVA_CHECK_EQ(text.useCount(), 1u);                 // pehle 2 aata tha

        AssetHandle<std::string> copy = text;
        NOVA_CHECK_EQ(text.useCount(), 2u);
        copy.reset();
        NOVA_CHECK_EQ(text.useCount(), 1u);

        assets.unload("hello.txt");
        NOVA_CHECK_EQ(text.useCount(), 1u);                 // handle zinda hai
        text.reset();
        NOVA_CHECK_EQ(text.useCount(), 0u);
    }

    // ============================================================
    //  S6. EventBus: once listener throw kare to bhi bucket saaf rehta hai
    // ============================================================
    {
        EventBus bus;
        int calls = 0;
        const EventBus::ListenerId onceId = bus.once<DamageEvent>([&calls](const DamageEvent&) {
            ++calls;
            throw std::runtime_error("boom");
        });
        NOVA_CHECK_TRUE(onceId != EventBus::kInvalidListener);

        bool threw = false;
        try {
            bus.emit(DamageEvent{5});
        } catch (const std::runtime_error&) {
            threw = true;
        }
        NOVA_CHECK_TRUE(threw);
        NOVA_CHECK_EQ(calls, 1);
        NOVA_CHECK_EQ(bus.listenerCount<DamageEvent>(), 0u);
        NOVA_CHECK_EQ(bus.totalListeners(), 0u);            // koi consumed entry nahi bachi
        NOVA_CHECK_FALSE(bus.off(onceId));                  // pehle se hata hua

        // agla emit normal chalta hai
        int again = 0;
        bus.on<DamageEvent>([&again](const DamageEvent&) { ++again; });
        NOVA_CHECK_EQ(bus.emit(DamageEvent{1}), 1);
        NOVA_CHECK_EQ(again, 1);
    }

    // ============================================================
    //  S7. EventBus: onAny ke andar add hua listener usi emit me nahi chalta
    // ============================================================
    {
        EventBus bus;
        int typedCalls = 0;
        int added = 0;
        bus.onAny([&bus, &added, &typedCalls](const std::type_index& type) {
            if (type == std::type_index(typeid(DamageEvent)) && added == 0) {
                ++added;
                bus.on<DamageEvent>([&typedCalls](const DamageEvent&) { ++typedCalls; });
            }
        });
        NOVA_CHECK_EQ(bus.emit(DamageEvent{1}), 0);
        NOVA_CHECK_EQ(typedCalls, 0);
        NOVA_CHECK_EQ(bus.emit(DamageEvent{1}), 1);         // agle emit me chalta hai
        NOVA_CHECK_EQ(typedCalls, 1);
    }

    // ============================================================
    //  S8. ECS::World::name() value return karta hai (reference dangle nahi)
    // ============================================================
    {
        World world;
        const Entity first = world.create("hero");
        const std::string name = world.name(first);
        for (int i = 0; i < 64; ++i) { world.create("filler"); }   // slots_ grow
        NOVA_CHECK_STR_EQ(name, "hero");
        NOVA_CHECK_STR_EQ(world.name(first), "hero");
    }

    // ============================================================
    //  S9. InputMap::bindings() / NavMesh::neighbors() / Snapshot::set() /
    //      AudioMixer::findVoice() — reference grow ke baad bhi valid
    // ============================================================
    {
        InputMap map;
        map.bind("jump", Binding::key(Key::Space));
        const std::vector<Binding>& bindings = map.bindings("jump");
        for (int i = 0; i < 32; ++i) {
            map.bind("action" + std::to_string(i), Binding::key(Key::A));
        }
        NOVA_CHECK_EQ(bindings.size(), 1u);                 // dangling nahi
    }
    {
        NavMesh mesh;
        mesh.addPolygon({Vec2(0.0f, 0.0f), Vec2(1.0f, 0.0f), Vec2(1.0f, 1.0f), Vec2(0.0f, 1.0f)});
        const std::vector<Vec2>& vertices = mesh.polygon(0);
        const std::vector<int>& neighbours = mesh.neighbors(0);
        for (int i = 0; i < 64; ++i) {
            mesh.addPolygon({Vec2(0.0f, 0.0f), Vec2(1.0f, 0.0f), Vec2(1.0f, 1.0f), Vec2(0.0f, 1.0f)});
        }
        NOVA_CHECK_EQ(vertices.size(), 4u);
        NOVA_CHECK_EQ(neighbours.size(), 4u);
    }
    {
        Snapshot snapshot;
        SnapshotEntity hero;
        hero.id = 1;
        hero.position = Vec2(1.0f, 2.0f);
        SnapshotEntity& ref = snapshot.set(hero);
        for (std::uint32_t id = 10; id < 200; ++id) {
            SnapshotEntity other;
            other.id = id;
            snapshot.set(other);
        }
        NOVA_CHECK_NEAR(ref.position.x, 1.0f, 1e-5f);       // deque = stable reference
        NOVA_CHECK_EQ(snapshot.size(), 191u);
    }

    // ============================================================
    //  S10. SaveManager: checksum payload ke exact bytes par (dumper par nahi)
    // ============================================================
    {
        const std::string dir = TempFile::uniquePath("nova-gamebugfix-saves");
        SaveManager saves(dir);
        Json state = Json::object();
        state["level"] = Json(3);
        state["name"] = Json("nova");
        NOVA_CHECK_TRUE(saves.saveJson("slot1", state, "test"));

        Json loaded;
        NOVA_CHECK_TRUE(saves.loadJson("slot1", loaded));
        NOVA_CHECK_EQ(loaded["level"].toInt(), 3);
        NOVA_CHECK_STR_EQ(loaded["name"].asString(), "nova");

        // file me payload ka exact string pada hai aur checksum usi par bana hai
        const std::string text = FileSystem::readAll(FileSystem::join(dir, saves.prefix() + "_slot1.json"));
        NOVA_CHECK_TRUE(text.find("\"payload\"") != std::string::npos);
    }

    // ============================================================
    //  S11. UiContext::textField — UTF-8 (Devanagari) accept, backspace ek baar
    // ============================================================
    {
        UiHarness h(160, 40);
        const UiRect rect(2.0f, 2.0f, 120.0f, 20.0f);
        std::string text;
        h.moveTo(10.0f, 10.0f);
        h.begin();
        h.press();
        h.ui.textField("name", rect, text);
        h.end();
        h.release();

        // UTF-8 bytes (Devanagari) bhi accept hote hain — pehle >= 127 discard the
        const std::string hindi = "\xE0\xA4\xA8\xE0\xA4\xAE\xE0\xA4\xB8\xE0\xA5\x8D\xE0\xA4\xA4\xE0\xA5\x87";
        h.input.addText(hindi);
        h.begin();
        NOVA_CHECK_TRUE(h.ui.textField("name", rect, text));
        NOVA_CHECK_STR_EQ(text, hindi);
        h.end();

        // backspace ek hi baar: text stream ka '\b' aur key state dono aaye
        // to bhi sirf ek akshar jaata hai (pehle do jaate the)
        h.input.pressKey(Key::Backspace);
        h.input.addText(std::string("\b"));
        h.begin();
        h.ui.textField("name", rect, text);
        NOVA_CHECK_EQ(text.size(), hindi.size() - 1);
        h.end();
        h.input.releaseKey(Key::Backspace);
    }

    // ============================================================
    //  S12. UiContext::slider — bahar ki value clamp hote hi "changed" report kare
    // ============================================================
    {
        UiHarness h(160, 40);
        const UiRect rect(2.0f, 2.0f, 100.0f, 12.0f);
        float value = 5.0f;                                   // range se bahar
        h.begin();
        NOVA_CHECK_TRUE(h.ui.slider("vol", rect, value, 0.0f, 1.0f));
        NOVA_CHECK_NEAR(value, 1.0f, 1e-5f);
        h.end();

        h.begin();
        NOVA_CHECK_FALSE(h.ui.slider("vol", rect, value, 0.0f, 1.0f));
        h.end();
    }

NOVA_TEST_END()

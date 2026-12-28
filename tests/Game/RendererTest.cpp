// ============================================================
//  nova::Game renderer self-check — 2D primitives, clip, camera,
//  sprite, text, z-buffered 3D triangles, stats, RenderTarget
// ============================================================

#include <nova/Test.hpp>
#include <nova/Game.hpp>

#include <string>
#include <vector>

using namespace nova;

namespace {

constexpr float kEps = 1e-3f;

const Rgba kBlack(0, 0, 0, 255);
const Rgba kRed(255, 0, 0, 255);
const Rgba kGreen(0, 255, 0, 255);
const Rgba kBlue(0, 0, 255, 255);

int countColor(const Canvas& canvas, Rgba color)
{
    int count = 0;
    for (int y = 0; y < canvas.height(); ++y) {
        for (int x = 0; x < canvas.width(); ++x) {
            if (canvas.pixel(x, y) == color) { ++count; }
        }
    }
    return count;
}

int countNotColor(const Canvas& canvas, Rgba color)
{
    int count = 0;
    for (int y = 0; y < canvas.height(); ++y) {
        for (int x = 0; x < canvas.width(); ++x) {
            if (canvas.pixel(x, y) != color) { ++count; }
        }
    }
    return count;
}

bool isReddish(Rgba c)
{
    return c.r > 200 && c.g < 60 && c.b < 60;
}

bool isBluish(Rgba c)
{
    return c.b > 200 && c.r < 60 && c.g < 60;
}

Image makeSheet()
{
    Image img(2, 2);
    img.setPixel(0, 0, Rgba(255, 0, 0, 255));
    img.setPixel(1, 0, Rgba(0, 255, 0, 255));
    img.setPixel(0, 1, Rgba(0, 0, 255, 255));
    img.setPixel(1, 1, Rgba(255, 255, 255, 255));
    return img;
}

Camera3D makeCamera(int width, int height)
{
    Camera3D camera;
    camera.position = Vec3(0.0f, 0.0f, 5.0f);
    camera.target = Vec3(0.0f, 0.0f, 0.0f);
    camera.setViewport(static_cast<float>(width), static_cast<float>(height));
    return camera;
}

} // namespace

NOVA_TEST_MAIN("renderer")
{
    // ============================================================
    //  1. clear + basic pixel
    // ============================================================
    {
        Canvas canvas(8, 6, kBlack);
        Renderer renderer(canvas);
        NOVA_CHECK_TRUE(renderer.hasTarget());
        NOVA_CHECK_EQ(renderer.width(), 8);
        NOVA_CHECK_EQ(renderer.height(), 6);
        NOVA_CHECK_TRUE(canvas.pixel(0, 0) == kBlack);

        renderer.clear(kRed);
        NOVA_CHECK_TRUE(canvas.pixel(0, 0) == kRed);
        NOVA_CHECK_TRUE(canvas.pixel(7, 5) == kRed);
        NOVA_CHECK_EQ(countColor(canvas, kRed), 48);
    }

    // ============================================================
    //  2. drawLine — horizontal, diagonal, bahar se aata hua
    // ============================================================
    {
        Canvas canvas(16, 8, kBlack);
        Renderer renderer(canvas);
        renderer.drawLine(2.0f, 3.0f, 13.0f, 3.0f, kRed);
        NOVA_CHECK_TRUE(canvas.pixel(2, 3) == kRed);
        NOVA_CHECK_TRUE(canvas.pixel(7, 3) == kRed);
        NOVA_CHECK_TRUE(canvas.pixel(13, 3) == kRed);
        NOVA_CHECK_TRUE(canvas.pixel(1, 3) == kBlack);
        NOVA_CHECK_TRUE(canvas.pixel(14, 3) == kBlack);
        NOVA_CHECK_TRUE(canvas.pixel(7, 2) == kBlack);
        NOVA_CHECK_EQ(countColor(canvas, kRed), 12);
    }
    {
        Canvas canvas(16, 16, kBlack);
        Renderer renderer(canvas);
        renderer.drawLine(0.0f, 0.0f, 15.0f, 15.0f, kRed);
        NOVA_CHECK_TRUE(canvas.pixel(0, 0) == kRed);
        NOVA_CHECK_TRUE(canvas.pixel(5, 5) == kRed);
        NOVA_CHECK_TRUE(canvas.pixel(15, 15) == kRed);
        NOVA_CHECK_TRUE(canvas.pixel(15, 0) == kBlack);
        NOVA_CHECK_TRUE(renderer.stats().pixels >= 16);
    }
    {
        // canvas ke bahar se aane wali line clip ho jaati hai
        Canvas canvas(16, 8, kBlack);
        Renderer renderer(canvas);
        renderer.drawLine(-50.0f, 4.0f, 50.0f, 4.0f, kRed);
        NOVA_CHECK_TRUE(canvas.pixel(0, 4) == kRed);
        NOVA_CHECK_TRUE(canvas.pixel(15, 4) == kRed);
        NOVA_CHECK_EQ(countColor(canvas, kRed), 16);
    }
    {
        // poora bahar wali line: kuch bhi nahi
        Canvas canvas(16, 8, kBlack);
        Renderer renderer(canvas);
        renderer.drawLine(-10.0f, -10.0f, -2.0f, -5.0f, kRed);
        NOVA_CHECK_EQ(countColor(canvas, kRed), 0);
        // ek pixel ki line (start == end)
        renderer.drawLine(4.0f, 4.0f, 4.0f, 4.0f, kBlue);
        NOVA_CHECK_TRUE(canvas.pixel(4, 4) == kBlue);
    }

    // ============================================================
    //  3. fillRect + drawRect
    // ============================================================
    {
        Canvas canvas(16, 12, kBlack);
        Renderer renderer(canvas);
        renderer.fillRect(2.0f, 2.0f, 4.0f, 3.0f, kRed);
        NOVA_CHECK_TRUE(canvas.pixel(2, 2) == kRed);
        NOVA_CHECK_TRUE(canvas.pixel(5, 4) == kRed);
        NOVA_CHECK_TRUE(canvas.pixel(6, 4) == kBlack);
        NOVA_CHECK_TRUE(canvas.pixel(1, 2) == kBlack);
        NOVA_CHECK_EQ(countColor(canvas, kRed), 12);

        // bahar wala hissa clip
        Canvas small(4, 4, kBlack);
        Renderer r2(small);
        r2.fillRect(-2.0f, -2.0f, 4.0f, 4.0f, kGreen);
        NOVA_CHECK_EQ(countColor(small, kGreen), 4);
        NOVA_CHECK_TRUE(small.pixel(0, 0) == kGreen);
        NOVA_CHECK_TRUE(small.pixel(1, 1) == kGreen);
        NOVA_CHECK_TRUE(small.pixel(2, 2) == kBlack);

        // khaali / negative size
        r2.fillRect(0.0f, 0.0f, 0.0f, 4.0f, kBlue);
        r2.fillRect(0.0f, 0.0f, 4.0f, -3.0f, kBlue);
        NOVA_CHECK_EQ(countColor(small, kBlue), 0);
    }
    {
        Canvas canvas(16, 12, kBlack);
        Renderer renderer(canvas);
        renderer.drawRect(2.0f, 2.0f, 8.0f, 6.0f, kRed);
        NOVA_CHECK_TRUE(canvas.pixel(2, 2) == kRed);
        NOVA_CHECK_TRUE(canvas.pixel(10, 2) == kRed);
        NOVA_CHECK_TRUE(canvas.pixel(10, 8) == kRed);
        NOVA_CHECK_TRUE(canvas.pixel(2, 8) == kRed);
        NOVA_CHECK_TRUE(canvas.pixel(5, 2) == kRed);
        NOVA_CHECK_TRUE(canvas.pixel(6, 5) == kBlack);      // andar khaali
        NOVA_CHECK_TRUE(canvas.pixel(3, 5) == kBlack);
    }

    // ============================================================
    //  4. circles
    // ============================================================
    {
        Canvas canvas(20, 20, kBlack);
        Renderer renderer(canvas);
        renderer.fillCircle(10.0f, 10.0f, 3.0f, kRed);
        NOVA_CHECK_TRUE(canvas.pixel(10, 10) == kRed);
        NOVA_CHECK_TRUE(canvas.pixel(13, 10) == kRed);
        NOVA_CHECK_TRUE(canvas.pixel(10, 13) == kRed);
        NOVA_CHECK_TRUE(canvas.pixel(14, 10) == kBlack);
        NOVA_CHECK_TRUE(canvas.pixel(10, 14) == kBlack);
        NOVA_CHECK_TRUE(canvas.pixel(13, 13) == kBlack);    // kone bahar
        NOVA_CHECK_EQ(countColor(canvas, kRed), 29);        // r=3 -> 29 pixel

        // radius 0 -> kuch nahi
        Canvas empty(8, 8, kBlack);
        Renderer r2(empty);
        r2.fillCircle(4.0f, 4.0f, 0.0f, kGreen);
        r2.fillCircle(4.0f, 4.0f, -2.0f, kGreen);
        NOVA_CHECK_EQ(countColor(empty, kGreen), 0);
    }
    {
        Canvas canvas(20, 20, kBlack);
        Renderer renderer(canvas);
        renderer.drawCircle(10.0f, 10.0f, 4.0f, kRed);
        NOVA_CHECK_TRUE(canvas.pixel(14, 10) == kRed);
        NOVA_CHECK_TRUE(canvas.pixel(6, 10) == kRed);
        NOVA_CHECK_TRUE(canvas.pixel(10, 6) == kRed);
        NOVA_CHECK_TRUE(canvas.pixel(10, 14) == kRed);
        NOVA_CHECK_TRUE(canvas.pixel(10, 10) == kBlack);    // outline hai, bhara nahi
        NOVA_CHECK_TRUE(countColor(canvas, kRed) > 12);
    }

    // ============================================================
    //  5. filled 2D triangle
    // ============================================================
    {
        Canvas canvas(16, 16, kBlack);
        Renderer renderer(canvas);
        renderer.drawTriangle(Vec2(0.0f, 0.0f), Vec2(12.0f, 0.0f), Vec2(0.0f, 12.0f), kRed);
        NOVA_CHECK_TRUE(canvas.pixel(1, 1) == kRed);
        NOVA_CHECK_TRUE(canvas.pixel(5, 5) == kRed);
        NOVA_CHECK_TRUE(canvas.pixel(11, 11) == kBlack);    // hypotenuse ke bahar
        NOVA_CHECK_TRUE(canvas.pixel(13, 13) == kBlack);
        NOVA_CHECK_TRUE(renderer.stats().triangles == 1);

        // degenerate triangle -> kuch nahi
        Canvas empty(8, 8, kBlack);
        Renderer r2(empty);
        r2.drawTriangle(Vec2(1.0f, 1.0f), Vec2(3.0f, 3.0f), Vec2(5.0f, 5.0f), kGreen);
        NOVA_CHECK_EQ(countColor(empty, kGreen), 0);
    }

    // ============================================================
    //  6. clipping
    // ============================================================
    {
        Canvas canvas(16, 16, kBlack);
        Renderer renderer(canvas);
        NOVA_CHECK_FALSE(renderer.hasClip());

        renderer.setClip(SpriteRect(4, 4, 4, 4));
        NOVA_CHECK_TRUE(renderer.hasClip());
        NOVA_CHECK_EQ(renderer.clipRect().w, 4);

        renderer.fillRect(0.0f, 0.0f, 16.0f, 16.0f, kGreen);
        NOVA_CHECK_TRUE(canvas.pixel(4, 4) == kGreen);
        NOVA_CHECK_TRUE(canvas.pixel(7, 7) == kGreen);
        NOVA_CHECK_TRUE(canvas.pixel(3, 4) == kBlack);
        NOVA_CHECK_TRUE(canvas.pixel(8, 4) == kBlack);
        NOVA_CHECK_TRUE(canvas.pixel(4, 3) == kBlack);
        NOVA_CHECK_TRUE(canvas.pixel(4, 8) == kBlack);
        NOVA_CHECK_EQ(countColor(canvas, kGreen), 16);

        // line bhi clip
        renderer.drawLine(0.0f, 5.0f, 15.0f, 5.0f, kRed);
        NOVA_CHECK_TRUE(canvas.pixel(4, 5) == kRed);
        NOVA_CHECK_TRUE(canvas.pixel(7, 5) == kRed);
        NOVA_CHECK_TRUE(canvas.pixel(8, 5) == kBlack);
        NOVA_CHECK_TRUE(canvas.pixel(3, 5) == kBlack);

        // circle bhi clip
        renderer.fillCircle(8.0f, 8.0f, 6.0f, kBlue);
        NOVA_CHECK_TRUE(canvas.pixel(6, 6) == kBlue);
        NOVA_CHECK_TRUE(canvas.pixel(8, 8) == kBlack);      // clip ke bahar
        NOVA_CHECK_TRUE(canvas.pixel(2, 2) == kBlack);

        renderer.clearClip();
        NOVA_CHECK_FALSE(renderer.hasClip());
        renderer.fillRect(0.0f, 0.0f, 2.0f, 2.0f, kWhite);
        NOVA_CHECK_TRUE(canvas.pixel(0, 0) == kWhite);
    }
    {
        // khaali clip rect -> kuch bhi nahi banta
        Canvas canvas(8, 8, kBlack);
        Renderer renderer(canvas);
        renderer.setClip(SpriteRect(4, 4, 0, 4));
        renderer.fillRect(0.0f, 0.0f, 8.0f, 8.0f, kRed);
        renderer.drawLine(0.0f, 0.0f, 8.0f, 8.0f, kRed);
        NOVA_CHECK_EQ(countColor(canvas, kRed), 0);

        // canvas ke bahar wala clip bhi intersect hota hai
        Canvas small(8, 8, kBlack);
        Renderer r2(small);
        r2.setClip(SpriteRect(-4, -4, 6, 6));
        r2.fillRect(0.0f, 0.0f, 8.0f, 8.0f, kGreen);
        NOVA_CHECK_TRUE(small.pixel(0, 0) == kGreen);
        NOVA_CHECK_TRUE(small.pixel(1, 1) == kGreen);
        NOVA_CHECK_TRUE(small.pixel(2, 2) == kBlack);
        NOVA_CHECK_EQ(countColor(small, kGreen), 4);
    }

    // ============================================================
    //  7. sprite draw (flip / tint / alpha / clip)
    // ============================================================
    {
        Image sheet = makeSheet();
        Sprite sprite(sheet);

        Canvas canvas(8, 8, kBlack);
        Renderer renderer(canvas);
        NOVA_CHECK_TRUE(renderer.drawSprite(sprite, 0.0f, 0.0f));
        NOVA_CHECK_TRUE(canvas.pixel(0, 0) == Rgba(255, 0, 0, 255));
        NOVA_CHECK_TRUE(canvas.pixel(1, 0) == Rgba(0, 255, 0, 255));
        NOVA_CHECK_TRUE(canvas.pixel(0, 1) == Rgba(0, 0, 255, 255));
        NOVA_CHECK_TRUE(canvas.pixel(1, 1) == kWhite);
        NOVA_CHECK_TRUE(canvas.pixel(2, 0) == kBlack);

        // flip X
        Sprite flipped(sheet);
        flipped.setFlip(true, false);
        Canvas c2(4, 4, kBlack);
        Renderer r2(c2);
        NOVA_CHECK_TRUE(r2.drawSprite(flipped, 0.0f, 0.0f));
        NOVA_CHECK_TRUE(c2.pixel(0, 0) == Rgba(0, 255, 0, 255));
        NOVA_CHECK_TRUE(c2.pixel(1, 0) == Rgba(255, 0, 0, 255));

        // scale 2
        Sprite big(sheet);
        big.setScale(2.0f);
        Canvas c3(8, 8, kBlack);
        Renderer r3(c3);
        NOVA_CHECK_TRUE(r3.drawSprite(big, 0.0f, 0.0f));
        NOVA_CHECK_TRUE(c3.pixel(0, 0) == Rgba(255, 0, 0, 255));
        NOVA_CHECK_TRUE(c3.pixel(1, 1) == Rgba(255, 0, 0, 255));
        NOVA_CHECK_TRUE(c3.pixel(2, 0) == Rgba(0, 255, 0, 255));
        NOVA_CHECK_EQ(countColor(c3, Rgba(255, 0, 0, 255)), 4);

        // tint (aadha transparent) — black par blend
        Image solid = Image::fromSize(2, 2, Rgba(255, 255, 255, 255));
        Sprite tinted(solid);
        tinted.setTint(Rgba(255, 255, 255, 128));
        Canvas c4(4, 4, kBlack);
        Renderer r4(c4);
        NOVA_CHECK_TRUE(r4.drawSprite(tinted, 0.0f, 0.0f));
        const Rgba blended = c4.pixel(0, 0);
        NOVA_CHECK_TRUE(blended.r > 100 && blended.r < 200);
        NOVA_CHECK_TRUE(blended.a > 200);

        // invalid sprite -> false
        Sprite emptySprite;
        NOVA_CHECK_FALSE(r4.drawSprite(emptySprite, 0.0f, 0.0f));
    }
    {
        // clip ke andar sprite
        Image sheet = makeSheet();
        Sprite sprite(sheet);
        sprite.setScale(4.0f);                 // 8x8 bada

        Canvas canvas(8, 8, kBlack);
        Renderer renderer(canvas);
        renderer.setClip(SpriteRect(0, 0, 4, 4));
        NOVA_CHECK_TRUE(renderer.drawSprite(sprite, 0.0f, 0.0f));
        NOVA_CHECK_TRUE(canvas.pixel(0, 0) == Rgba(255, 0, 0, 255));
        NOVA_CHECK_TRUE(canvas.pixel(3, 3) == Rgba(255, 0, 0, 255));
        NOVA_CHECK_TRUE(canvas.pixel(4, 0) == kBlack);      // clip ke bahar
        NOVA_CHECK_TRUE(canvas.pixel(0, 4) == kBlack);
    }

    // ============================================================
    //  8. text
    // ============================================================
    {
        const BitmapFont& font = BitmapFont::standard();
        Canvas canvas(64, 16, kBlack);
        Renderer renderer(canvas);
        const int lines = renderer.drawText(font, "A", 0.0f, 0.0f, kRed);
        NOVA_CHECK_EQ(lines, 1);
        NOVA_CHECK_TRUE(countColor(canvas, kRed) > 8);      // glyph ke pixel bane
        NOVA_CHECK_TRUE(canvas.pixel(0, 0) == kBlack);      // 'A' ka upar-baaya khaali

        // khaali text -> koi pixel nahi
        Canvas empty(16, 16, kBlack);
        Renderer r2(empty);
        r2.drawText(font, "", 0.0f, 0.0f, kRed);
        NOVA_CHECK_EQ(countColor(empty, kRed), 0);

        // do line ka text
        Canvas multi(64, 24, kBlack);
        Renderer r3(multi);
        NOVA_CHECK_EQ(r3.drawText(font, "ab\ncd", 0.0f, 0.0f, kGreen), 2);
        NOVA_CHECK_TRUE(countColor(multi, kGreen) > 16);
        int topHalf = 0;
        int bottomHalf = 0;
        for (int y = 0; y < 24; ++y) {
            for (int x = 0; x < 64; ++x) {
                if (multi.pixel(x, y) == kGreen) {
                    if (y < 8) { ++topHalf; } else { ++bottomHalf; }
                }
            }
        }
        NOVA_CHECK_TRUE(topHalf > 0);                        // pehli line
        NOVA_CHECK_TRUE(bottomHalf > 0);                     // doosri line y=8 se

        // align right — text daaye kinare par
        Canvas aligned(80, 12, kBlack);
        Renderer r4(aligned);
        r4.drawText(font, "hi", 80.0f, 0.0f, kBlue, BitmapFont::Align::Right);
        int leftmost = 1000;
        for (int y = 0; y < 12; ++y) {
            for (int x = 0; x < 80; ++x) {
                if (aligned.pixel(x, y) == kBlue && x < leftmost) { leftmost = x; }
            }
        }
        // "hi" = 2 * 8 = 16 pixel chauda, right align -> x = 64 se shuru
        NOVA_CHECK_GE(leftmost, 80 - 16);
        NOVA_CHECK_LT(leftmost, 80 - 16 + 8);
        NOVA_CHECK_TRUE(aligned.pixel(0, 0) == kBlack);
        NOVA_CHECK_EQ(countColor(aligned, kBlue) > 8 ? 1 : 0, 1);
    }
    {
        // clip ke andar text
        const BitmapFont& font = BitmapFont::standard();
        Canvas canvas(32, 16, kBlack);
        Renderer renderer(canvas);
        renderer.setClip(SpriteRect(0, 0, 4, 8));
        renderer.drawText(font, "MMMM", 0.0f, 0.0f, kRed);
        int inside = 0;
        int outside = 0;
        for (int y = 0; y < 16; ++y) {
            for (int x = 0; x < 32; ++x) {
                if (canvas.pixel(x, y) != kRed) { continue; }
                if (x < 4 && y < 8) { ++inside; } else { ++outside; }
            }
        }
        NOVA_CHECK_TRUE(inside > 0);                  // clip ke andar text bana
        NOVA_CHECK_EQ(outside, 0);                    // clip ke bahar ek bhi pixel nahi
    }

    // ============================================================
    //  9. Camera2D — world coordinates
    // ============================================================
    {
        Camera2D camera;
        camera.setViewport(64.0f, 48.0f);
        camera.position = Vec2(10.0f, 10.0f);      // camera (10,10) par
        camera.zoom = 1.0f;

        Canvas canvas(64, 48, kBlack);
        Renderer renderer(canvas);
        NOVA_CHECK_FALSE(renderer.hasCamera());
        renderer.setCamera(camera);
        NOVA_CHECK_TRUE(renderer.hasCamera());

        // world (10,10) = screen ka beech (32,24)
        const Vec2 screen = camera.worldToScreen(Vec2(10.0f, 10.0f));
        NOVA_CHECK_NEAR(screen.x, 32.0f, kEps);
        NOVA_CHECK_NEAR(screen.y, 24.0f, kEps);

        // Camera2D world y upar, screen y neeche -> world (10,10)..(12,12)
        // screen (32,24)..(34,22) par aata hai
        renderer.fillRect(10.0f, 10.0f, 2.0f, 2.0f, kRed);
        NOVA_CHECK_TRUE(canvas.pixel(32, 22) == kRed);
        NOVA_CHECK_TRUE(canvas.pixel(33, 23) == kRed);
        NOVA_CHECK_TRUE(canvas.pixel(32, 24) == kBlack);
        NOVA_CHECK_TRUE(canvas.pixel(0, 0) == kBlack);
        NOVA_CHECK_EQ(countColor(canvas, kRed), 4);

        renderer.drawLine(10.0f, 10.0f, 20.0f, 10.0f, kGreen);
        NOVA_CHECK_TRUE(canvas.pixel(42, 24) == kGreen);

        renderer.clearCamera();
        NOVA_CHECK_FALSE(renderer.hasCamera());
        renderer.fillRect(0.0f, 0.0f, 2.0f, 2.0f, kBlue);
        NOVA_CHECK_TRUE(canvas.pixel(0, 0) == kBlue);
    }
    {
        // zoom 2 -> world ka 1 unit = 2 pixel, circle ka radius bhi zoom hota hai
        Camera2D camera;
        camera.setViewport(32.0f, 32.0f);
        camera.position = Vec2(0.0f, 0.0f);
        camera.zoom = 2.0f;

        Canvas canvas(32, 32, kBlack);
        Renderer renderer(canvas);
        renderer.setCamera(camera);
        renderer.fillRect(0.0f, 0.0f, 2.0f, 2.0f, kRed);
        // world (0,0) -> screen (16,16); 2x2 world = 4x4 pixel (y upar ki taraf)
        NOVA_CHECK_TRUE(canvas.pixel(16, 12) == kRed);
        NOVA_CHECK_TRUE(canvas.pixel(19, 15) == kRed);
        NOVA_CHECK_TRUE(canvas.pixel(20, 16) == kBlack);
        NOVA_CHECK_TRUE(canvas.pixel(16, 16) == kBlack);
        NOVA_CHECK_EQ(countColor(canvas, kRed), 16);

        renderer.fillCircle(0.0f, 0.0f, 2.0f, kGreen);      // screen par r = 4
        NOVA_CHECK_TRUE(canvas.pixel(20, 16) == kGreen);
        NOVA_CHECK_TRUE(canvas.pixel(21, 16) == kBlack);

        // sprite camera me: position world, scale zoom se guna
        Image sheet = makeSheet();
        Sprite sprite(sheet);
        renderer.drawSprite(sprite, 0.0f, 0.0f);
        NOVA_CHECK_TRUE(canvas.pixel(16, 16) == Rgba(255, 0, 0, 255));
        NOVA_CHECK_TRUE(canvas.pixel(17, 17) == Rgba(255, 0, 0, 255));   // 2x scale
    }

    // ============================================================
    //  10. RenderStats
    // ============================================================
    {
        Canvas canvas(16, 16, kBlack);
        Renderer renderer(canvas);
        NOVA_CHECK_EQ(renderer.stats().drawCalls, 0);
        NOVA_CHECK_EQ(renderer.stats().pixels, 0);
        NOVA_CHECK_EQ(renderer.stats().triangles, 0);

        renderer.fillRect(0.0f, 0.0f, 4.0f, 4.0f, kRed);
        NOVA_CHECK_EQ(renderer.stats().drawCalls, 1);
        NOVA_CHECK_EQ(renderer.stats().pixels, 16);

        renderer.drawTriangle(Vec2(0.0f, 0.0f), Vec2(8.0f, 0.0f), Vec2(0.0f, 8.0f), kBlue);
        NOVA_CHECK_EQ(renderer.stats().drawCalls, 2);
        NOVA_CHECK_EQ(renderer.stats().triangles, 1);
        NOVA_CHECK_TRUE(renderer.stats().pixels > 16);

        renderer.resetStats();
        NOVA_CHECK_EQ(renderer.stats().drawCalls, 0);
        NOVA_CHECK_EQ(renderer.stats().pixels, 0);

        renderer.fillRect(0.0f, 0.0f, 2.0f, 2.0f, kGreen);
        NOVA_CHECK_EQ(renderer.stats().pixels, 4);
        renderer.beginFrame(kBlack);
        NOVA_CHECK_EQ(renderer.stats().pixels, 0);
        NOVA_CHECK_TRUE(canvas.pixel(0, 0) == kBlack);
    }

    // ============================================================
    //  11. 3D — project + z-buffer
    // ============================================================
    {
        Canvas canvas(32, 32, kBlack);
        Renderer renderer(canvas);
        NOVA_CHECK_FALSE(renderer.in3D());

        Camera3D camera = makeCamera(32, 32);
        renderer.begin3D(camera);
        NOVA_CHECK_TRUE(renderer.in3D());

        renderer.drawTriangle3D(Vec3(-1.0f, -1.0f, 0.0f), Vec3(1.0f, -1.0f, 0.0f),
                                Vec3(0.0f, 1.0f, 0.0f), kRed);
        NOVA_CHECK_EQ(renderer.stats().triangles, 1);
        NOVA_CHECK_TRUE(renderer.stats().pixels > 40);
        NOVA_CHECK_TRUE(isReddish(canvas.pixel(16, 16)));
        NOVA_CHECK_TRUE(canvas.pixel(0, 0) == kBlack);
        NOVA_CHECK_TRUE(canvas.pixel(31, 31) == kBlack);
        NOVA_CHECK_TRUE(renderer.depthAt(16, 16) > 1.0f);
        NOVA_CHECK_NEAR(renderer.depthAt(16, 16), 5.0f, 0.6f);   // z=0, camera z=5

        renderer.end3D();
        NOVA_CHECK_FALSE(renderer.in3D());
        // end3D ke baad purane 3D call ka koi asar nahi
        const int before = renderer.stats().pixels;
        renderer.drawTriangle3D(Vec3(-1.0f, -1.0f, 0.0f), Vec3(1.0f, -1.0f, 0.0f),
                                Vec3(0.0f, 1.0f, 0.0f), kBlue);
        NOVA_CHECK_EQ(renderer.stats().pixels, before);
    }
    {
        // camera ke peeche wala triangle reject
        Canvas canvas(32, 32, kBlack);
        Renderer renderer(canvas);
        Camera3D camera = makeCamera(32, 32);
        renderer.begin3D(camera);
        renderer.drawTriangle3D(Vec3(-1.0f, -1.0f, 8.0f), Vec3(1.0f, -1.0f, 8.0f),
                                Vec3(0.0f, 1.0f, 8.0f), kRed);
        NOVA_CHECK_EQ(renderer.stats().triangles, 0);
        NOVA_CHECK_EQ(countColor(canvas, kRed), 0);

        // aadha camera ke peeche (ek vertex peeche) -> poora reject
        renderer.drawTriangle3D(Vec3(-1.0f, -1.0f, 0.0f), Vec3(1.0f, -1.0f, 0.0f),
                                Vec3(0.0f, 1.0f, 20.0f), kRed);
        NOVA_CHECK_EQ(renderer.stats().triangles, 0);
        NOVA_CHECK_EQ(countColor(canvas, kRed), 0);
    }
    {
        // depth test: nazdeek wala jeetta hai, order se farak nahi
        Canvas canvas(32, 32, kBlack);
        Renderer renderer(canvas);
        Camera3D camera = makeCamera(32, 32);

        renderer.begin3D(camera);
        // pehle door (z = -2) wala neela
        renderer.drawTriangle3D(Vec3(-2.0f, -2.0f, -2.0f), Vec3(2.0f, -2.0f, -2.0f),
                                Vec3(0.0f, 2.0f, -2.0f), kBlue);
        NOVA_CHECK_TRUE(isBluish(canvas.pixel(16, 16)));
        // phir paas (z = 2) wala laal
        renderer.drawTriangle3D(Vec3(-2.0f, -2.0f, 2.0f), Vec3(2.0f, -2.0f, 2.0f),
                                Vec3(0.0f, 2.0f, 2.0f), kRed);
        NOVA_CHECK_TRUE(isReddish(canvas.pixel(16, 16)));
        NOVA_CHECK_TRUE(renderer.depthAt(16, 16) < 4.0f);

        // ulta order: pehle paas, phir door -> phir bhi laal
        Canvas canvas2(32, 32, kBlack);
        Renderer renderer2(canvas2);
        renderer2.begin3D(camera);
        renderer2.drawTriangle3D(Vec3(-2.0f, -2.0f, 2.0f), Vec3(2.0f, -2.0f, 2.0f),
                                 Vec3(0.0f, 2.0f, 2.0f), kRed);
        renderer2.drawTriangle3D(Vec3(-2.0f, -2.0f, -2.0f), Vec3(2.0f, -2.0f, -2.0f),
                                 Vec3(0.0f, 2.0f, -2.0f), kBlue);
        NOVA_CHECK_TRUE(isReddish(canvas2.pixel(16, 16)));
        NOVA_CHECK_TRUE(renderer2.depthAt(16, 16) < 4.0f);

        // akela door wala neela triangle to beech me dikhta hai
        Canvas canvas3(32, 32, kBlack);
        Renderer renderer3(canvas3);
        renderer3.begin3D(camera);
        renderer3.drawTriangle3D(Vec3(-2.0f, -2.0f, -2.0f), Vec3(2.0f, -2.0f, -2.0f),
                                 Vec3(0.0f, 2.0f, -2.0f), kBlue);
        NOVA_CHECK_TRUE(isBluish(canvas3.pixel(16, 16)));
        NOVA_CHECK_TRUE(renderer3.depthAt(16, 16) > 4.0f);
    }
    {
        // 3D triangle bahar nikal raha ho — screen ke edge par safe
        Canvas canvas(16, 16, kBlack);
        Renderer renderer(canvas);
        Camera3D camera = makeCamera(16, 16);
        renderer.begin3D(camera);
        renderer.drawTriangle3D(Vec3(-500.0f, -500.0f, 0.0f), Vec3(500.0f, -500.0f, 0.0f),
                                Vec3(0.0f, 500.0f, 0.0f), kRed);
        NOVA_CHECK_TRUE(canvas.pixel(8, 8) == kRed);
        NOVA_CHECK_TRUE(renderer.stats().pixels <= 256);
        // na dekhne wala (bahut door, screen ke bahar) -> koi pixel nahi
        const int before = renderer.stats().pixels;
        renderer.drawTriangle3D(Vec3(100.0f, 100.0f, 0.0f), Vec3(101.0f, 100.0f, 0.0f),
                                Vec3(100.0f, 101.0f, 0.0f), kBlue);
        NOVA_CHECK_EQ(renderer.stats().pixels, before);

        // clip 3D par bhi lagta hai
        Canvas canvas2(16, 16, kBlack);
        Renderer r2(canvas2);
        r2.begin3D(camera);
        r2.setClip(SpriteRect(0, 0, 8, 8));
        r2.drawTriangle3D(Vec3(-500.0f, -500.0f, 0.0f), Vec3(500.0f, -500.0f, 0.0f),
                          Vec3(0.0f, 500.0f, 0.0f), kRed);
        NOVA_CHECK_TRUE(canvas2.pixel(2, 2) == kRed);
        NOVA_CHECK_TRUE(canvas2.pixel(10, 10) == kBlack);
        NOVA_CHECK_TRUE(r2.stats().pixels <= 64);
    }
    {
        // begin3D + camera overload: camera alag diya to wahi use hota hai
        Canvas canvas(32, 32, kBlack);
        Renderer renderer(canvas);
        Camera3D camera = makeCamera(32, 32);
        renderer.begin3D(camera);
        renderer.drawTriangle3D(Vec3(-1.0f, -1.0f, 0.0f), Vec3(1.0f, -1.0f, 0.0f),
                                Vec3(0.0f, 1.0f, 0.0f), kGreen, camera);
        NOVA_CHECK_TRUE(canvas.pixel(16, 16) == kGreen);

        // clearDepth ke baad depth wapas khali
        NOVA_CHECK_TRUE(renderer.depthAt(16, 16) > 0.0f);
        renderer.clearDepth();
        NOVA_CHECK_NEAR(renderer.depthAt(16, 16), 0.0f, kEps);

        // depthAt bounds ke bahar -> 0
        NOVA_CHECK_NEAR(renderer.depthAt(-1, 5), 0.0f, kEps);
        NOVA_CHECK_NEAR(renderer.depthAt(100, 100), 0.0f, kEps);
    }

    // ============================================================
    //  12. RenderTarget / CanvasTarget
    // ============================================================
    {
        Canvas canvas(8, 8, kBlack);
        CanvasTarget target(canvas);
        NOVA_CHECK_EQ(target.width(), 8);
        NOVA_CHECK_EQ(target.height(), 8);

        Renderer renderer(target);
        NOVA_CHECK_TRUE(renderer.target() == &target);
        renderer.fillRect(0.0f, 0.0f, 2.0f, 2.0f, kRed);
        NOVA_CHECK_TRUE(canvas.pixel(0, 0) == kRed);
        NOVA_CHECK_TRUE(target.getPixel(0, 0) == kRed);
        NOVA_CHECK_TRUE(target.getPixel(100, 100) == kTransparent);

        // alpha blend source-over
        target.putPixel(0, 0, Rgba(0, 0, 255, 128));
        const Rgba mixed = canvas.pixel(0, 0);
        NOVA_CHECK_TRUE(mixed.r > 50 && mixed.r < 200);
        NOVA_CHECK_TRUE(mixed.b > 50 && mixed.b < 200);

        // canvas badal do
        Canvas other(4, 4, kBlack);
        renderer.setTarget(other);
        NOVA_CHECK_EQ(renderer.width(), 4);
        renderer.fillRect(0.0f, 0.0f, 4.0f, 4.0f, kGreen);
        NOVA_CHECK_TRUE(other.pixel(3, 3) == kGreen);
        NOVA_CHECK_TRUE(canvas.pixel(0, 0) != kGreen);
    }
    {
        // target hi nahi -> kuch bhi crash nahi
        Renderer renderer;
        NOVA_CHECK_FALSE(renderer.hasTarget());
        NOVA_CHECK_EQ(renderer.width(), 0);
        NOVA_CHECK_EQ(renderer.height(), 0);
        renderer.clear(kRed);
        renderer.fillRect(0.0f, 0.0f, 4.0f, 4.0f, kRed);
        renderer.drawLine(0.0f, 0.0f, 4.0f, 4.0f, kRed);
        renderer.fillCircle(1.0f, 1.0f, 2.0f, kRed);
        renderer.drawTriangle(Vec2(0.0f, 0.0f), Vec2(2.0f, 0.0f), Vec2(0.0f, 2.0f), kRed);
        renderer.drawText(BitmapFont::standard(), "x", 0.0f, 0.0f, kRed);
        renderer.begin3D(makeCamera(8, 8));
        renderer.drawTriangle3D(Vec3(-1.0f, -1.0f, 0.0f), Vec3(1.0f, -1.0f, 0.0f),
                                Vec3(0.0f, 1.0f, 0.0f), kRed);
        NOVA_CHECK_EQ(renderer.stats().pixels, 0);
        NOVA_CHECK_FALSE(renderer.drawSprite(Sprite(makeSheet()), 0.0f, 0.0f));
        NOVA_CHECK_EQ(renderer.drawText(BitmapFont::standard(), "x", 0.0f, 0.0f, kRed), 0);
    }
    {
        // khaali canvas (0x0) par bhi safe
        Canvas empty;
        Renderer renderer(empty);
        NOVA_CHECK_EQ(renderer.width(), 0);
        renderer.fillRect(0.0f, 0.0f, 4.0f, 4.0f, kRed);
        renderer.begin3D(makeCamera(8, 8));
        renderer.drawTriangle3D(Vec3(-1.0f, -1.0f, 0.0f), Vec3(1.0f, -1.0f, 0.0f),
                                Vec3(0.0f, 1.0f, 0.0f), kRed);
        NOVA_CHECK_EQ(renderer.stats().pixels, 0);
    }

    // ============================================================
    //  13. 2D aur 3D ek hi canvas par (mix)
    // ============================================================
    {
        Canvas canvas(32, 32, kBlack);
        Renderer renderer(canvas);
        renderer.fillRect(0.0f, 0.0f, 4.0f, 4.0f, kGreen);        // 2D UI

        Camera3D camera = makeCamera(32, 32);
        renderer.begin3D(camera);
        renderer.drawTriangle3D(Vec3(-1.0f, -1.0f, 0.0f), Vec3(1.0f, -1.0f, 0.0f),
                                Vec3(0.0f, 1.0f, 0.0f), kRed);
        renderer.end3D();

        NOVA_CHECK_TRUE(canvas.pixel(1, 1) == kGreen);             // 2D bacha hua
        NOVA_CHECK_TRUE(isReddish(canvas.pixel(16, 16)));          // 3D upar
        NOVA_CHECK_EQ(countNotColor(canvas, kBlack) > 40 ? 1 : 0, 1);
    }
}

NOVA_TEST_END()

// ============================================================
//  nova::Game sprite — chhota example (image, atlas, animation, canvas)
//  Build: cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON && cmake --build build
//  Run:   ./build/example_game_sprite_example
// ============================================================

#include <nova/Game.hpp>

#include <iostream>
#include <string>

namespace {

// canvas ko console par dikhane ke liye — har pixel ek akshar
void printCanvas(const nova::Canvas& canvas, const std::string& title)
{
    std::cout << title << " (" << canvas.width() << "x" << canvas.height() << ")\n";
    for (int y = 0; y < canvas.height(); ++y) {
        std::string line;
        for (int x = 0; x < canvas.width(); ++x) {
            const nova::Rgba p = canvas.pixel(x, y);
            if (p.a < 32) {
                line += '.';
            } else if (p.r > 200 && p.g > 200 && p.b > 200) {
                line += '#';
            } else if (p.g > p.r && p.g > p.b) {
                line += 'g';
            } else if (p.b > p.r && p.b > p.g) {
                line += 'b';
            } else {
                line += 'r';
            }
        }
        std::cout << "  " << line << "\n";
    }
}

} // namespace

int main()
{
    // ---- 1. ek 2x2 "sheet" banao: laal, hara, neela, safed ----
    nova::Image sheet(2, 2);
    sheet.setPixel(0, 0, nova::Rgba(255, 0, 0, 255));
    sheet.setPixel(1, 0, nova::Rgba(0, 255, 0, 255));
    sheet.setPixel(0, 1, nova::Rgba(0, 0, 255, 255));
    sheet.setPixel(1, 1, nova::Rgba(255, 255, 255, 255));
    std::cout << "sheet          : " << sheet.width() << "x" << sheet.height()
              << " pixels, pixel(0,0) = " << static_cast<int>(sheet.pixel(0, 0).r)
              << "," << static_cast<int>(sheet.pixel(0, 0).g)
              << "," << static_cast<int>(sheet.pixel(0, 0).b) << "\n";

    // ---- 2. ek sprite + flip + tint + scale ----
    nova::Sprite sprite(sheet);
    sprite.setFlip(true, false);                                 // mirror
    sprite.setScale(2.0f);                                       // 2x bada
    sprite.setOrigin(2, 2);                                      // beech me anchor

    nova::Canvas canvas(12, 8);
    canvas.fillRect(0, 0, 12, 1, nova::Rgba(40, 40, 40, 255));    // upar ek dhaari
    const bool drew = canvas.blit(sprite, 6, 4);
    std::cout << "blit()         : " << (drew ? "kuch draw hua" : "kuch nahi bana")
              << ", sprite " << sprite.drawnWidth() << "x" << sprite.drawnHeight() << "\n";
    printCanvas(canvas, "canvas");

    // ---- 3. atlas: 4x4 sheet ko 2x2 ke grid me kaato ----
    nova::Image tiles(8, 8, nova::Rgba(0, 200, 0, 255));
    for (int i = 0; i < 4; ++i) {
        const int tx = (i % 2) * 4;
        const int ty = (i / 2) * 4;
        for (int y = 0; y < 4; ++y) {
            for (int x = 0; x < 4; ++x) {
                tiles.setPixel(tx + x, ty + y, nova::Rgba(0, 0, 0, 0));
            }
        }
        tiles.setPixel(tx, ty, nova::Rgba(255, 255, 255, 255));
        tiles.setPixel(tx + 3, ty + 3, nova::Rgba(255, 255, 255, 255));
    }
    const nova::SpriteAtlas atlas = nova::SpriteAtlas::fromGrid(tiles, 4, 4);
    std::cout << "atlas          : " << atlas.regionCount() << " regions:";
    for (const std::string& name : atlas.regionNames()) { std::cout << " '" << name << "'"; }
    std::cout << "\n";
    const nova::SpriteRect second = atlas.region("1");
    std::cout << "  region '1'   : x=" << second.x << " y=" << second.y
              << " w=" << second.w << " h=" << second.h << "\n";

    // JSON se bhi regions aa sakte hain
    nova::SpriteAtlas fromJson(tiles);
    const std::string json =
        R"({"regions": {"blink": {"x": 4, "y": 0, "w": 4, "h": 4},)"
        R"( "open": {"x": 0, "y": 4, "w": 4, "h": 4}}})";
    std::cout << "atlas JSON     : " << (fromJson.loadJson(json) ? "load hua" : fromJson.lastError())
              << " -> " << fromJson.regionCount() << " regions\n";

    // ---- 4. animation: 4 fps, loop ----
    nova::SpriteAnimation anim(4.0f, true);
    anim.addFrame(atlas, "0");
    anim.addFrame(atlas, "1");
    anim.addFrame(atlas, "2");
    anim.addFrame(atlas, "3");
    anim.restart();

    std::cout << "animation      : " << anim.frameCount() << " frames, "
              << anim.fps() << " fps, duration " << anim.duration() << "s\n";
    for (int step = 0; step < 6; ++step) {
        anim.update(0.25f);
        const nova::SpriteRect r = anim.currentRegion();
        std::cout << "  t=" << anim.elapsed() << "s frame=" << anim.currentFrame()
                  << " region=(" << r.x << "," << r.y << ")\n";
    }

    // ---- 5. animation ka current frame canvas par ----
    nova::Canvas stage(8, 8);
    nova::Sprite current = anim.currentSprite();          // copy — scale badal sakte hain
    current.setScale(2.0f);
    stage.blit(current, 0, 0);
    printCanvas(stage, "stage");

    // ---- 6. PPM se image padhna ----
    // "P6" + "2 1" + "255" + do pixel (laal, neela)
    const std::vector<std::uint8_t> ppmBytes = {
        'P', '6', '\n', '2', ' ', '1', '\n', '2', '5', '5', '\n',
        0xFF, 0x00, 0x00,
        0x00, 0x00, 0xFF,
    };
    std::string error;
    const nova::Image fromPpm = nova::Image::fromPPM(ppmBytes, &error);
    std::cout << "PPM            : " << (fromPpm.empty() ? "fail: " + error
                                                       : "ok " + std::to_string(fromPpm.width()) +
                                                             "x" + std::to_string(fromPpm.height()))
              << "\n";

    return 0;
}

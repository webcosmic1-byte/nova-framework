// ============================================================
//  nova::Game renderer — chhota example (2D shapes, clip, camera,
//  sprite, text, z-buffered 3D triangles)
//  Build: cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON && cmake --build build
//  Run:   ./build/example_game_renderer_example
// ============================================================

#include <nova/Game.hpp>

#include <iostream>
#include <string>
#include <vector>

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
            } else if (p.r > 150 && p.g < 100) {
                line += 'r';
            } else if (p.g > 150 && p.r < 100) {
                line += 'g';
            } else if (p.b > 150 && p.r < 100) {
                line += 'b';
            } else {
                line += '+';
            }
        }
        std::cout << "  " << line << "\n";
    }
}

void printStats(const nova::RenderStats& stats, const std::string& tag)
{
    std::cout << tag << ": drawCalls=" << stats.drawCalls << " triangles=" << stats.triangles
              << " pixels=" << stats.pixels << "\n";
}

nova::Image makeSheet()
{
    nova::Image sheet(2, 2);
    sheet.setPixel(0, 0, nova::Rgba(255, 0, 0, 255));
    sheet.setPixel(1, 0, nova::Rgba(0, 255, 0, 255));
    sheet.setPixel(0, 1, nova::Rgba(0, 0, 255, 255));
    sheet.setPixel(1, 1, nova::Rgba(255, 255, 255, 255));
    return sheet;
}

} // namespace

int main()
{
    // ---- 1. 2D primitives ek canvas par ----
    nova::Canvas canvas(40, 20, nova::Rgba(0, 0, 0, 255));
    nova::Renderer renderer(canvas);
    renderer.beginFrame(nova::Rgba(0, 0, 0, 255));

    renderer.fillRect(2.0f, 2.0f, 8.0f, 5.0f, nova::Rgba(255, 0, 0, 255));
    renderer.drawRect(2.0f, 2.0f, 8.0f, 5.0f, nova::kWhite);
    renderer.drawLine(0.0f, 18.0f, 39.0f, 18.0f, nova::kWhite);
    renderer.fillCircle(20.0f, 8.0f, 4.0f, nova::Rgba(0, 200, 0, 255));
    renderer.drawCircle(20.0f, 8.0f, 6.0f, nova::kWhite);
    renderer.drawTriangle(nova::Vec2(28.0f, 14.0f), nova::Vec2(38.0f, 14.0f),
                          nova::Vec2(33.0f, 6.0f), nova::Rgba(0, 120, 255, 255));
    printCanvas(canvas, "canvas");
    printStats(renderer.stats(), "stats");
    std::cout << "pixel(4,4)     : " << static_cast<int>(canvas.pixel(4, 4).r) << ","
              << static_cast<int>(canvas.pixel(4, 4).g) << ","
              << static_cast<int>(canvas.pixel(4, 4).b) << "\n";

    // ---- 2. sprite + text ----
    nova::Sprite sprite(makeSheet());
    sprite.setScale(3.0f);
    sprite.setFlip(true, false);                       // mirror
    renderer.drawSprite(sprite, 2.0f, 10.0f);
    renderer.drawText(nova::BitmapFont::standard(), "nova", 24.0f, 0.0f, nova::kWhite);
    std::cout << "sprite + text  : " << sprite.drawnWidth() << "x" << sprite.drawnHeight()
              << " pixel, text " << nova::BitmapFont::standard().measureWidth("nova")
              << "px chauda\n";

    // ---- 3. clipping — clip ke bahar kuch nahi banta ----
    nova::Canvas clipped(24, 12, nova::Rgba(0, 0, 0, 255));
    nova::Renderer clipRenderer(clipped);
    clipRenderer.setClip(nova::SpriteRect(4, 3, 10, 6));
    clipRenderer.fillRect(0.0f, 0.0f, 24.0f, 12.0f, nova::Rgba(0, 200, 0, 255));
    clipRenderer.drawLine(0.0f, 6.0f, 23.0f, 6.0f, nova::Rgba(255, 0, 0, 255));
    printCanvas(clipped, "clip(4,3,10,6)");
    clipRenderer.clearClip();

    // ---- 4. Camera2D — world coordinates ----
    nova::Camera2D camera;
    camera.setViewport(40.0f, 20.0f);
    camera.position = nova::Vec2(100.0f, 50.0f);       // camera world me kahan hai
    camera.zoom = 2.0f;

    nova::Canvas world(40, 20, nova::Rgba(0, 0, 0, 255));
    nova::Renderer worldRenderer(world);
    worldRenderer.setCamera(camera);
    worldRenderer.fillRect(100.0f, 50.0f, 6.0f, 4.0f, nova::Rgba(255, 0, 0, 255));
    worldRenderer.fillCircle(110.0f, 50.0f, 2.0f, nova::Rgba(0, 200, 0, 255));
    const nova::Vec2 screen = camera.worldToScreen(nova::Vec2(100.0f, 50.0f));
    std::cout << "camera         : world (100,50) -> screen (" << screen.x << ","
              << screen.y << "), zoom " << camera.zoom << "\n";
    printCanvas(world, "world");

    // ---- 5. 3D — z-buffered flat triangles ----
    nova::Canvas scene(48, 24, nova::Rgba(0, 0, 0, 255));
    nova::Renderer sceneRenderer(scene);

    nova::Camera3D camera3;
    camera3.position = nova::Vec3(0.0f, 0.0f, 5.0f);
    camera3.target = nova::Vec3(0.0f, 0.0f, 0.0f);
    camera3.setViewport(48.0f, 24.0f);

    sceneRenderer.begin3D(camera3);
    // pehle door (z = -2) wala neela triangle
    sceneRenderer.drawTriangle3D(nova::Vec3(-2.0f, -2.0f, -2.0f), nova::Vec3(2.0f, -2.0f, -2.0f),
                                 nova::Vec3(0.0f, 2.0f, -2.0f), nova::Rgba(0, 0, 255, 255));
    // phir paas (z = 1) wala laal — depth test isi ko jeetne deta hai
    sceneRenderer.drawTriangle3D(nova::Vec3(-1.5f, -1.5f, 1.0f), nova::Vec3(1.5f, -1.5f, 1.0f),
                                 nova::Vec3(0.0f, 1.5f, 1.0f), nova::Rgba(255, 0, 0, 255));
    // camera ke peeche wala triangle — reject
    sceneRenderer.drawTriangle3D(nova::Vec3(-1.0f, -1.0f, 9.0f), nova::Vec3(1.0f, -1.0f, 9.0f),
                                 nova::Vec3(0.0f, 1.0f, 9.0f), nova::Rgba(0, 255, 0, 255));
    sceneRenderer.end3D();
    printCanvas(scene, "3D (z-buffer)");
    printStats(sceneRenderer.stats(), "3D stats");
    std::cout << "depth at (24,12): " << sceneRenderer.depthAt(24, 12) << "\n";

    // ---- 6. 2D HUD 3D ke upar ----
    sceneRenderer.drawText(nova::BitmapFont::standard(), "3D", 1.0f, 1.0f, nova::kWhite);
    std::cout << "HUD            : pixel(1,1) = "
              << static_cast<int>(scene.pixel(1, 1).r) << "\n";

    return 0;
}

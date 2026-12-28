// ============================================================
//  nova::Game UI — chhota example (button, checkbox, slider, textField,
//  progressBar, panel, menu — sab software Canvas par)
//  Build: cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON && cmake --build build
//  Run:   ./build/example_game_ui_example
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
                line += '#';                       // text / caret
            } else if (p.b > 150) {
                line += 'a';                       // accent (bhara hua hissa)
            } else {
                line += 'b';                       // button / panel ka background
            }
        }
        std::cout << "  " << line << "\n";
    }
}

int countOpaque(const nova::Canvas& canvas)
{
    int count = 0;
    for (int y = 0; y < canvas.height(); ++y) {
        for (int x = 0; x < canvas.width(); ++x) {
            if (canvas.pixel(x, y).a != 0) ++count;
        }
    }
    return count;
}

} // namespace

int main()
{
    nova::Canvas canvas(120, 72);
    nova::Input input;
    nova::UiContext ui;

    // ---- UI ka state (game me yahi tumhare variables hote hain) ----
    float volume = 0.25f;
    bool soundOn = true;
    std::string name;
    int menuSelected = 0;

    const nova::UiRect playRect(10.0f, 34.0f, 100.0f, 18.0f);
    const nova::UiRect soundRect(10.0f, 56.0f, 100.0f, 16.0f);
    const nova::UiRect volumeRect(10.0f, 76.0f, 100.0f, 12.0f);

    std::cout << "nova::UiContext  : " << (ui.inFrame() ? "frame ke andar" : "frame ke bahar")
              << ", frameCount = " << ui.frameCount() << "\n";
    std::cout << "uiId(\"play\")    : " << nova::uiId("play")
              << " (wahi naam = wahi id, har run me)\n";

    // ---- frame 1: kuch bhi dabaya nahi, sirf draw ----
    ui.beginFrame(input, canvas, 1.0f / 60.0f);
    ui.panel(nova::UiRect(2.0f, 2.0f, 116.0f, 100.0f));
    ui.label(nova::UiRect(8.0f, 8.0f, 100.0f, 16.0f), "Nova UI");
    ui.label(nova::UiRect(8.0f, 20.0f, 100.0f, 12.0f), "Score: 1200",
             nova::UiAlign::Center);
    const bool clickedIdle = ui.button("play", playRect, "Play");
    ui.checkbox("sound", soundRect, "Sound", soundOn);
    ui.slider("volume", volumeRect, volume, 0.0f, 1.0f);
    ui.textField("name", nova::UiRect(10.0f, 94.0f, 100.0f, 14.0f), name);
    ui.progressBar(nova::UiRect(10.0f, 112.0f, 100.0f, 6.0f), 65.0f, 100.0f);
    const int menuClickedIdle = ui.menu("main", nova::UiRect(10.0f, 122.0f, 100.0f, 36.0f),
                                        {"New", "Load", "Quit"}, menuSelected, 12.0f);
    ui.endFrame();
    input.beginFrame();
    std::cout << "frame 1          : button = " << clickedIdle << ", menu = " << menuClickedIdle
              << ", hot = " << (ui.hotId() == nova::kNoUiId ? "koi nahi" : "kuch") << "\n";

    // ---- frame 2: mouse Play button ke upar ----
    input.setMousePosition(40.0f, 42.0f);
    ui.beginFrame(input, canvas, 1.0f / 60.0f);
    ui.button("play", playRect, "Play");
    const bool hot = ui.isHot(nova::uiId("play"));
    const nova::Rgba hoverPixel = canvas.pixel(40, 42);
    ui.endFrame();
    input.beginFrame();
    std::cout << "frame 2          : hot = " << (hot ? "play" : "kuch nahi")
              << ", hover rang b = " << static_cast<int>(hoverPixel.b) << "\n";

    // ---- frame 3: click (press + release) -> button true ----
    input.setMouseButton(nova::MouseButton::Left, true);
    ui.beginFrame(input, canvas, 1.0f / 60.0f);
    const bool clickedOnPress = ui.button("play", playRect, "Play");
    const bool activeOnPress = ui.isActive(nova::uiId("play"));
    ui.endFrame();
    input.beginFrame();

    input.setMouseButton(nova::MouseButton::Left, false);
    ui.beginFrame(input, canvas, 1.0f / 60.0f);
    const bool clickedOnRelease = ui.button("play", playRect, "Play");
    ui.endFrame();
    input.beginFrame();
    std::cout << "frame 3          : press par clicked = " << clickedOnPress
              << " (active = " << activeOnPress << "), release par clicked = "
              << clickedOnRelease << "\n";

    // ---- frame 4: slider drag + checkbox toggle + typing ----
    input.setMousePosition(60.0f, 82.0f);                 // slider ke beech me
    input.setMouseButton(nova::MouseButton::Left, true);
    ui.beginFrame(input, canvas, 1.0f / 60.0f);
    const bool volumeChanged = ui.slider("volume", volumeRect, volume, 0.0f, 1.0f);
    ui.endFrame();
    input.beginFrame();
    input.setMouseButton(nova::MouseButton::Left, false);
    input.beginFrame();                                  // release flag saaf
    std::cout << "frame 4          : volume = " << volume
              << " (badla = " << volumeChanged << ")\n";

    // checkbox par click
    input.setMousePosition(20.0f, 62.0f);
    input.setMouseButton(nova::MouseButton::Left, true);
    ui.beginFrame(input, canvas, 1.0f / 60.0f);
    ui.checkbox("sound", soundRect, "Sound", soundOn);
    ui.endFrame();
    input.beginFrame();
    input.setMouseButton(nova::MouseButton::Left, false);
    ui.beginFrame(input, canvas, 1.0f / 60.0f);
    const bool soundChanged = ui.checkbox("sound", soundRect, "Sound", soundOn);
    ui.endFrame();
    input.beginFrame();
    std::cout << "checkbox         : soundOn = " << (soundOn ? "true" : "false")
              << " (badla = " << soundChanged << ")\n";

    // text field par click, phir typing
    input.setMousePosition(20.0f, 100.0f);
    input.setMouseButton(nova::MouseButton::Left, true);
    ui.beginFrame(input, canvas, 1.0f / 60.0f);
    ui.textField("name", nova::UiRect(10.0f, 94.0f, 100.0f, 14.0f), name);
    ui.endFrame();
    input.beginFrame();
    input.setMouseButton(nova::MouseButton::Left, false);
    input.beginFrame();                                  // release flag saaf
    input.addText("nova");
    ui.beginFrame(input, canvas, 1.0f / 60.0f);
    const bool typed = ui.textField("name", nova::UiRect(10.0f, 94.0f, 100.0f, 14.0f), name);
    ui.endFrame();
    input.beginFrame();
    std::cout << "textField        : name = \"" << name << "\" (badla = " << typed << ")\n";

    // ---- frame 5: menu ka doosra item click ----
    input.setMousePosition(40.0f, 140.0f);                 // "Load" (doosra item)
    input.setMouseButton(nova::MouseButton::Left, true);
    ui.beginFrame(input, canvas, 1.0f / 60.0f);
    ui.menu("main", nova::UiRect(10.0f, 122.0f, 100.0f, 36.0f), {"New", "Load", "Quit"},
            menuSelected, 12.0f);
    ui.endFrame();
    input.beginFrame();
    input.setMouseButton(nova::MouseButton::Left, false);
    ui.beginFrame(input, canvas, 1.0f / 60.0f);
    const int menuClicked = ui.menu("main", nova::UiRect(10.0f, 122.0f, 100.0f, 36.0f),
                                    {"New", "Load", "Quit"}, menuSelected, 12.0f);
    ui.endFrame();
    input.beginFrame();
    if (menuClicked >= 0) menuSelected = menuClicked;
    std::cout << "menu             : clicked = " << menuClicked
              << ", selected = " << menuSelected << "\n";

    // ---- ek aakhri frame: sab kuch ek saath draw karke canvas dekho ----
    nova::Canvas big(120, 72);
    ui.beginFrame(input, big, 1.0f / 60.0f);
    ui.panel(nova::UiRect(2.0f, 2.0f, 116.0f, 68.0f));
    ui.label(nova::UiRect(8.0f, 6.0f, 100.0f, 14.0f), "Nova UI");
    ui.button("play", nova::UiRect(8.0f, 22.0f, 104.0f, 16.0f), "Play");
    ui.checkbox("sound", nova::UiRect(8.0f, 42.0f, 104.0f, 12.0f), "Sound", soundOn);
    ui.slider("volume", nova::UiRect(8.0f, 56.0f, 104.0f, 10.0f), volume, 0.0f, 1.0f);
    ui.progressBar(nova::UiRect(8.0f, 68.0f, 104.0f, 6.0f), volume, 1.0f);
    ui.endFrame();
    printCanvas(big, "canvas");
    std::cout << "canvas pixels    : " << countOpaque(big) << " / "
              << big.width() * big.height() << " bhare hue\n";
    std::cout << "frameCount       : " << ui.frameCount()
              << ", total time = " << ui.time() << " s\n";

    return 0;
}

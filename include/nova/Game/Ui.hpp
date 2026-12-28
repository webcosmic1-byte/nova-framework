#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include <nova/Game/Input.hpp>     // Input, MouseButton, Key
#include <nova/Game/Sprite.hpp>    // Canvas, Rgba
#include <nova/Game/Vec2.hpp>

namespace nova {

// ============================================================
//  nova::Game UI — immediate-mode widgets (software Canvas par)
//
//  Koi retained widget tree nahi. Har frame tum widgets ko "dobara
//  bana dete ho", aur state (kaun hot hai, kaun active hai, kaun focus
//  me hai) UiContext khud yaad rakhta hai.
//
//  Usage:
//      nova::UiContext ui;
//      nova::Canvas canvas(320, 180);
//      nova::Input input;
//
//      // har frame:
//      ui.beginFrame(input, canvas, dt);          // dt optional
//      ui.panel(nova::UiRect(8, 8, 200, 120));
//      ui.label(nova::UiRect(16, 16, 180, 16), "Nova UI");
//
//      if (ui.button("play", nova::UiRect(16, 40, 80, 24), "Play")) {
//          startGame();                           // is frame me click hua
//      }
//      ui.checkbox("sound", nova::UiRect(16, 70, 120, 16), "Sound", soundOn);
//      ui.slider("volume", nova::UiRect(16, 92, 160, 16), volume, 0.0f, 1.0f);
//      ui.progressBar(nova::UiRect(16, 112, 160, 8), health, 100.0f);
//      ui.endFrame();
//      input.beginFrame();                        // input ka apna frame reset
//
//  Widget ka id string bhi ho sakta hai ("play") ya ek pehle se banaya
//  hua UiId (nova::uiId("play")) — dono ka hash wahi hai.
//
//  Hot / active / focus:
//    hot    — is frame mouse jis widget ke upar hai
//    active — jo dabaya ja raha hai (button dabaya, slider drag)
//    focus  — keyboard wala focus (textField)
//
//  Sab kuch Canvas par pixels banata hai, isliye bina kisi window
//  system ke unit test me seedha check kar sakte ho.
// ============================================================

// widget ki pehchaan — naam ka FNV-1a hash. 0 = "koi nahi".
using UiId = std::uint64_t;
inline constexpr UiId kNoUiId = 0;

// "play" -> UiId (wahi naam = wahi id, har run me)
UiId uiId(const std::string& name);

// ============================================================
//  nova::UiRect — UI ka rectangle (floats me, pixels)
// ============================================================
struct UiRect {
    float x = 0.0f;
    float y = 0.0f;
    float w = 0.0f;
    float h = 0.0f;

    constexpr UiRect() = default;
    constexpr UiRect(float px, float py, float pw, float ph) : x(px), y(py), w(pw), h(ph) {}

    constexpr float right() const { return x + w; }
    constexpr float bottom() const { return y + h; }
    constexpr bool empty() const { return w <= 0.0f || h <= 0.0f; }

    Vec2 center() const { return Vec2(x + w * 0.5f, y + h * 0.5f); }

    bool contains(const Vec2& point) const
    {
        return !empty() && point.x >= x && point.y >= y && point.x < right() && point.y < bottom();
    }
    bool contains(float px, float py) const { return contains(Vec2(px, py)); }

    // andar ki taraf chhota karo (border / padding ke liye)
    UiRect inset(float amount) const { return UiRect(x + amount, y + amount, w - 2.0f * amount, h - 2.0f * amount); }
    UiRect inset(float dx, float dy) const { return UiRect(x + dx, y + dy, w - 2.0f * dx, h - 2.0f * dy); }

    constexpr bool operator==(const UiRect& other) const
    {
        return x == other.x && y == other.y && w == other.w && h == other.h;
    }
    constexpr bool operator!=(const UiRect& other) const { return !(*this == other); }
};

// ============================================================
//  nova::UiTheme — rang (koi image / file nahi, sirf Rgba)
// ============================================================
struct UiTheme {
    Rgba panel = Rgba(24, 24, 32, 235);          // panel ka background
    Rgba panelBorder = Rgba(70, 70, 90, 255);    // panel ki 1px line
    Rgba text = Rgba(235, 235, 245, 255);        // normal text
    Rgba textMuted = Rgba(140, 140, 160, 255);   // disabled / hint text
    Rgba button = Rgba(58, 58, 78, 255);         // button (normal)
    Rgba buttonHover = Rgba(80, 80, 110, 255);   // button (mouse upar)
    Rgba buttonActive = Rgba(46, 96, 170, 255);  // button (dabaya hua)
    Rgba buttonDisabled = Rgba(40, 40, 50, 255); // button (enabled = false)
    Rgba buttonText = Rgba(245, 245, 250, 255);  // button ka text
    Rgba accent = Rgba(64, 150, 255, 255);       // tick / selection / slider fill
    Rgba track = Rgba(40, 40, 52, 255);          // slider / progress ka background
    Rgba focus = Rgba(255, 200, 60, 255);        // focus ring
    Rgba field = Rgba(16, 16, 22, 255);          // text field ka background
    Rgba fieldBorder = Rgba(90, 90, 110, 255);   // text field ki line
    Rgba caret = Rgba(235, 235, 245, 255);       // text field ka cursor

    static UiTheme dark();
    static UiTheme light();
};

// text kahan se shuru ho (rect ke andar)
enum class UiAlign {
    Left,
    Center,
    Right
};

// ============================================================
//  nova::UiContext — immediate-mode UI ka poora state
//
//  beginFrame() se ek frame shuru, endFrame() se khatam. beech me jitne
//  widgets chahiye utne banao. Widget khud Canvas par draw karta hai aur
//  apna result (clicked / changed / naya value) return karta hai.
//
//  Frame ke andar hi widget banana chahiye — bahar banaya to canvas
//  null hai aur widget kuch draw nahi karega (return bhi default).
// ============================================================
class UiContext {
public:
    UiContext() = default;

    // ---- frame ----
    void beginFrame(Input& input, Canvas& canvas, float dt = 1.0f / 60.0f);
    void endFrame();

    bool inFrame() const { return inFrame_; }
    bool hasCanvas() const { return canvas_ != nullptr; }
    float time() const { return time_; }          // ab tak ka total time (second)
    float deltaTime() const { return dt_; }       // is frame ka dt
    int frameCount() const { return frameCount_; }

    // ---- theme ----
    void setTheme(const UiTheme& theme) { theme_ = theme; }
    const UiTheme& theme() const { return theme_; }
    UiTheme& theme() { return theme_; }

    // ---- hot / active / focus ----
    UiId hotId() const { return hotId_; }
    UiId activeId() const { return activeId_; }
    UiId focusId() const { return focusId_; }
    bool isHot(UiId id) const { return id != kNoUiId && hotId_ == id; }
    bool isActive(UiId id) const { return id != kNoUiId && activeId_ == id; }
    bool isFocused(UiId id) const { return id != kNoUiId && focusId_ == id; }
    void setFocus(UiId id) { focusId_ = id; }
    void clearFocus() { focusId_ = kNoUiId; }
    void clearState();                            // hot / active / focus sab khaali

    // ---- mouse helpers ----
    bool mouseOver(const UiRect& rect) const;
    bool mouseClicked(const UiRect& rect) const;  // is frame rect ke andar click hua

    // ---- widgets ----
    // text — sirf likhta hai, kuch state nahi. rect ke andar vertically beech me.
    void label(const UiRect& rect, const std::string& text, UiAlign align = UiAlign::Left);
    void label(const UiRect& rect, const std::string& text, Rgba color,
               UiAlign align = UiAlign::Left);

    // button — return = is frame me click hua (press aur release dono rect ke andar)
    bool button(const std::string& id, const UiRect& rect, const std::string& text,
                bool enabled = true);

    // checkbox — value ko toggle karta hai, return = badla
    bool checkbox(const std::string& id, const UiRect& rect, const std::string& text, bool& value);

    // slider — mouse se drag (click karke seedha us jagah jump bhi). value ko clamp
    // karta hai, return = is frame me value badli
    bool slider(const std::string& id, const UiRect& rect, float& value, float minValue,
                float maxValue);

    // textField — click se focus, Input::text() se characters, Backspace se delete,
    // Enter / Escape se focus chhod do. return = is frame me text badla
    bool textField(const std::string& id, const UiRect& rect, std::string& text);

    // progressBar — value / maxValue ka ratio (0..1 clamp) bhar ke draw karta hai.
    // return = clamped ratio
    float progressBar(const UiRect& rect, float value, float maxValue = 1.0f);
    float progressBar(const UiRect& rect, float value, float maxValue, Rgba fillColor);

    // panel — background + 1px border
    void panel(const UiRect& rect);
    void panel(const UiRect& rect, Rgba background, Rgba border);

    // menu — ek vertical list of buttons. return = click hua index, warna -1.
    // `selected` wale item ko accent se highlight kiya jaata hai.
    int menu(const std::string& id, const UiRect& area, const std::vector<std::string>& items,
             int selected = -1, float itemHeight = 24.0f);

private:
    void drawText(const UiRect& rect, const std::string& text, Rgba color, UiAlign align) const;
    void drawBorder(const UiRect& rect, Rgba color) const;
    void drawFocusRing(const UiRect& rect) const;
    bool mouseInside(const UiRect& rect) const;

    Input* input_ = nullptr;
    Canvas* canvas_ = nullptr;
    float dt_ = 0.0f;
    float time_ = 0.0f;
    int frameCount_ = 0;
    bool inFrame_ = false;

    UiTheme theme_ = UiTheme::dark();
    UiId hotId_ = kNoUiId;
    UiId activeId_ = kNoUiId;
    UiId focusId_ = kNoUiId;
};

} // namespace nova

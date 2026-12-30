#pragma once

#include <array>
#include <cstddef>
#include <string>
#include <utility>
#include <deque>
#include <vector>

#include <nova/Game/Vec2.hpp>

namespace nova {

// ============================================================
//  nova::Game input — keyboard / mouse / gamepad state + actions
//
//  Usage:
//      nova::Input input;                       // har frame window se bharo
//      input.pressKey(nova::Key::Space);        // window ne key-down bheja
//      input.setMousePosition(320.0f, 200.0f);
//
//      if (input.keyPressed(nova::Key::Space)) { /* jump */ }
//      input.beginFrame();                      // frame ke end par
//
//      nova::InputMap map;                      // actions (Laravel input jaisa)
//      map.bindKey("jump", nova::Key::Space);
//      map.bindKey("left", nova::Key::A, -1.0f);
//      map.bindKey("right", nova::Key::D, 1.0f);
//
//      map.pressed("jump", input);              // is frame me dabaya
//      map.active("jump", input);               // dabaya hua hai
//      map.value("right", input);               // -1..1 (gamepad axis bhi)
//      map.axis("right", "up", input);          // Vec2
//
//  Input ek state object hai — window backend (SDL/GLFW/console) events
//  bhejta hai, game usse padhta hai. beginFrame() se sirf "pressed /
//  released / delta / text" clear hote hain; "down" waisa hi rehta hai.
// ============================================================

enum class Key : int {
    Unknown = 0,
    A, B, C, D, E, F, G, H, I, J, K, L, M,
    N, O, P, Q, R, S, T, U, V, W, X, Y, Z,
    Num0, Num1, Num2, Num3, Num4, Num5, Num6, Num7, Num8, Num9,
    Escape, Space, Enter, Tab, Backspace, Delete, Insert,
    Left, Right, Up, Down, Home, End, PageUp, PageDown,
    LeftShift, RightShift, LeftCtrl, RightCtrl, LeftAlt, RightAlt,
    F1, F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12,
    Count
};

enum class MouseButton : int {
    Left = 0,
    Right,
    Middle,
    X1,
    X2,
    Count
};

enum class GamepadButton : int {
    A = 0,
    B,
    X,
    Y,
    LeftBumper,
    RightBumper,
    Back,
    Start,
    Guide,
    LeftStick,
    RightStick,
    DpadUp,
    DpadDown,
    DpadLeft,
    DpadRight,
    Count
};

enum class GamepadAxis : int {
    LeftX = 0,
    LeftY,
    RightX,
    RightY,
    LeftTrigger,
    RightTrigger,
    Count
};

// "A", "Space", "LeftShift", "F5" ... (UI / logs ke liye)
std::string keyName(Key key);
std::string mouseButtonName(MouseButton button);
std::string gamepadButtonName(GamepadButton button);
std::string gamepadAxisName(GamepadAxis axis);

// ============================================================
//  nova::Input — is frame ka input state
// ============================================================
class Input {
public:
    Input();

    // ---- frame ----
    void beginFrame();   // pressed / released / mouse delta / scroll / text clear
    void clear();        // sab kuch (down bhi)

    // ---- keyboard ----
    void pressKey(Key key);
    void releaseKey(Key key);
    void setKey(Key key, bool down);

    bool keyDown(Key key) const;      // dabaya hua hai
    bool keyPressed(Key key) const;   // is frame me naya dabaya
    bool keyReleased(Key key) const;  // is frame me chhoda
    bool anyKeyDown() const;

    // ---- mouse ----
    void setMousePosition(float x, float y);
    void setMousePosition(const Vec2& position);
    Vec2 mousePosition() const { return mousePosition_; }
    Vec2 mouseDelta() const { return mouseDelta_; }   // is frame me kitna hila

    void setMouseButton(MouseButton button, bool down);
    bool mouseButtonDown(MouseButton button) const;
    bool mouseButtonPressed(MouseButton button) const;
    bool mouseButtonReleased(MouseButton button) const;

    void addScroll(float amount);
    float scroll() const { return scroll_; }

    // ---- gamepad ----
    void setGamepadButton(GamepadButton button, bool down);
    bool gamepadButtonDown(GamepadButton button) const;
    bool gamepadButtonPressed(GamepadButton button) const;
    bool gamepadButtonReleased(GamepadButton button) const;

    void setGamepadAxis(GamepadAxis axis, float value);   // -1..1 (clamp)
    float gamepadAxis(GamepadAxis axis) const;

    // ---- typed text ----
    void addText(const std::string& text);
    const std::string& text() const { return text_; }

    // ---- helper: WASD / arrow se direction (-1..1) ----
    Vec2 moveAxis(Key left, Key right, Key down, Key up) const;

private:
    static std::size_t index(Key key);
    static std::size_t index(MouseButton button);
    static std::size_t index(GamepadButton button);
    static std::size_t index(GamepadAxis axis);

    // Count + 1: aakhri (extra) element out-of-range enum ka sentinel slot hai —
    // kabhi set nahi hota, isliye galat enum par hamesha false/0 milta hai
    std::array<bool, static_cast<std::size_t>(Key::Count) + 1> keyDown_{};
    std::array<bool, static_cast<std::size_t>(Key::Count) + 1> keyPressed_{};
    std::array<bool, static_cast<std::size_t>(Key::Count) + 1> keyReleased_{};

    std::array<bool, static_cast<std::size_t>(MouseButton::Count) + 1> mouseDown_{};
    std::array<bool, static_cast<std::size_t>(MouseButton::Count) + 1> mousePressed_{};
    std::array<bool, static_cast<std::size_t>(MouseButton::Count) + 1> mouseReleased_{};

    std::array<bool, static_cast<std::size_t>(GamepadButton::Count) + 1> padDown_{};
    std::array<bool, static_cast<std::size_t>(GamepadButton::Count) + 1> padPressed_{};
    std::array<bool, static_cast<std::size_t>(GamepadButton::Count) + 1> padReleased_{};
    std::array<float, static_cast<std::size_t>(GamepadAxis::Count) + 1> padAxis_{};

    Vec2 mousePosition_;
    Vec2 mouseDelta_;
    float scroll_ = 0.0f;
    std::string text_;
};

// ============================================================
//  nova::Binding — ek action par laga input
// ============================================================
enum class BindingType {
    Key,
    MouseButton,
    GamepadButton,
    GamepadAxis
};

struct Binding {
    BindingType type = BindingType::Key;
    Key keyCode = Key::Unknown;
    MouseButton mouseButton = MouseButton::Left;
    GamepadButton gamepadButton = GamepadButton::A;
    GamepadAxis gamepadAxis = GamepadAxis::LeftX;
    float scale = 1.0f;     // -1 = ulta (A key = left), 0.5 = aadha

    static Binding key(Key k, float scaleValue = 1.0f);
    static Binding mouse(MouseButton button, float scaleValue = 1.0f);
    static Binding gamepad(GamepadButton button, float scaleValue = 1.0f);
    static Binding axis(GamepadAxis a, float scaleValue = 1.0f);
};

// ============================================================
//  nova::InputMap — action -> bindings ("jump", "fire", "moveX" ...)
//
//  Ek action par kai bindings lag sakti hain (keyboard + gamepad).
//  value() sab bindings ka jod deta hai (scale ke saath) aur -1..1 me
//  clamp karta hai. Axis (stick) par deadzone lagta hai.
// ============================================================
class InputMap {
public:
    InputMap() = default;

    void bind(const std::string& action, const Binding& binding);
    void bindKey(const std::string& action, Key key, float scale = 1.0f);
    void bindMouse(const std::string& action, MouseButton button, float scale = 1.0f);
    void bindGamepad(const std::string& action, GamepadButton button, float scale = 1.0f);
    void bindAxis(const std::string& action, GamepadAxis axis, float scale = 1.0f);

    void unbind(const std::string& action);     // ek action ke saare bindings
    void clear();
    bool hasAction(const std::string& action) const;
    std::vector<std::string> actions() const;
    const std::vector<Binding>& bindings(const std::string& action) const;

    void setDeadzone(float deadzone);   // 0..1 (default 0.2)
    float deadzone() const { return deadzone_; }

    bool active(const std::string& action, const Input& input) const;    // kuch bhi dabaya hua
    bool pressed(const std::string& action, const Input& input) const;   // is frame me naya
    bool released(const std::string& action, const Input& input) const;  // is frame me chhoda
    float value(const std::string& action, const Input& input) const;    // -1..1
    Vec2 axis(const std::string& horizontal, const std::string& vertical,
              const Input& input) const;                                  // Vec2(-1..1)

private:
    const std::vector<Binding>* find(const std::string& action) const;
    float applyDeadzone(float value) const;

    // deque: bindings(action) reference deta hai, aur naya action bind karne par
    // vector reallocate hokar wo reference dangle kar deta tha (MSVC par crash/0).
    // deque push_back par purane elements ke references stable rehte hain.
    std::deque<std::pair<std::string, std::vector<Binding>>> bindings_;
    float deadzone_ = 0.2f;
};

} // namespace nova

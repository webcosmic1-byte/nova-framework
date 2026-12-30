// ============================================================
//  nova::Game input — implementation
// ============================================================

#include <nova/Game/Input.hpp>

#include <algorithm>
#include <cmath>

namespace nova {

namespace {

template <typename E>
std::size_t enumIndex(E value, E count)
{
    const int index = static_cast<int>(value);
    if (index < 0 || index >= static_cast<int>(count)) {
        // out-of-range -> sentinel slot (array ka aakhri extra element), jo kabhi
        // set nahi hota. Pehle slot 0 (Left/A/LeftX) par map ho jaata tha, isliye
        // mouseButtonDown(static_cast<MouseButton>(99)) left button bata deta tha.
        return static_cast<std::size_t>(count);
    }
    return static_cast<std::size_t>(index);
}

} // namespace

// ============================================================
//  names
// ============================================================

std::string keyName(Key key)
{
    const int value = static_cast<int>(key);
    const int firstLetter = static_cast<int>(Key::A);
    const int lastLetter = static_cast<int>(Key::Z);
    if (value >= firstLetter && value <= lastLetter) {
        return std::string(1, static_cast<char>('A' + (value - firstLetter)));
    }
    const int firstDigit = static_cast<int>(Key::Num0);
    const int lastDigit = static_cast<int>(Key::Num9);
    if (value >= firstDigit && value <= lastDigit) {
        return std::string(1, static_cast<char>('0' + (value - firstDigit)));
    }
    const int firstF = static_cast<int>(Key::F1);
    const int lastF = static_cast<int>(Key::F12);
    if (value >= firstF && value <= lastF) {
        return "F" + std::to_string(1 + (value - firstF));
    }

    switch (key) {
        case Key::Space: return "Space";
        case Key::Enter: return "Enter";
        case Key::Escape: return "Escape";
        case Key::Tab: return "Tab";
        case Key::Backspace: return "Backspace";
        case Key::Delete: return "Delete";
        case Key::Insert: return "Insert";
        case Key::Left: return "Left";
        case Key::Right: return "Right";
        case Key::Up: return "Up";
        case Key::Down: return "Down";
        case Key::Home: return "Home";
        case Key::End: return "End";
        case Key::PageUp: return "PageUp";
        case Key::PageDown: return "PageDown";
        case Key::LeftShift: return "LeftShift";
        case Key::RightShift: return "RightShift";
        case Key::LeftCtrl: return "LeftCtrl";
        case Key::RightCtrl: return "RightCtrl";
        case Key::LeftAlt: return "LeftAlt";
        case Key::RightAlt: return "RightAlt";
        default: return "Unknown";
    }
}

std::string mouseButtonName(MouseButton button)
{
    switch (button) {
        case MouseButton::Left: return "Left";
        case MouseButton::Right: return "Right";
        case MouseButton::Middle: return "Middle";
        case MouseButton::X1: return "X1";
        case MouseButton::X2: return "X2";
        default: return "Unknown";
    }
}

std::string gamepadButtonName(GamepadButton button)
{
    switch (button) {
        case GamepadButton::A: return "A";
        case GamepadButton::B: return "B";
        case GamepadButton::X: return "X";
        case GamepadButton::Y: return "Y";
        case GamepadButton::LeftBumper: return "LeftBumper";
        case GamepadButton::RightBumper: return "RightBumper";
        case GamepadButton::Back: return "Back";
        case GamepadButton::Start: return "Start";
        case GamepadButton::Guide: return "Guide";
        case GamepadButton::LeftStick: return "LeftStick";
        case GamepadButton::RightStick: return "RightStick";
        case GamepadButton::DpadUp: return "DpadUp";
        case GamepadButton::DpadDown: return "DpadDown";
        case GamepadButton::DpadLeft: return "DpadLeft";
        case GamepadButton::DpadRight: return "DpadRight";
        default: return "Unknown";
    }
}

std::string gamepadAxisName(GamepadAxis axis)
{
    switch (axis) {
        case GamepadAxis::LeftX: return "LeftX";
        case GamepadAxis::LeftY: return "LeftY";
        case GamepadAxis::RightX: return "RightX";
        case GamepadAxis::RightY: return "RightY";
        case GamepadAxis::LeftTrigger: return "LeftTrigger";
        case GamepadAxis::RightTrigger: return "RightTrigger";
        default: return "Unknown";
    }
}

// ============================================================
//  Input
// ============================================================

Input::Input() = default;

std::size_t Input::index(Key key) { return enumIndex(key, Key::Count); }
std::size_t Input::index(MouseButton button) { return enumIndex(button, MouseButton::Count); }
std::size_t Input::index(GamepadButton button) { return enumIndex(button, GamepadButton::Count); }
std::size_t Input::index(GamepadAxis axis) { return enumIndex(axis, GamepadAxis::Count); }

void Input::beginFrame()
{
    keyPressed_.fill(false);
    keyReleased_.fill(false);
    mousePressed_.fill(false);
    mouseReleased_.fill(false);
    padPressed_.fill(false);
    padReleased_.fill(false);
    mouseDelta_ = Vec2::zero();
    scroll_ = 0.0f;
    text_.clear();
}

void Input::clear()
{
    beginFrame();
    keyDown_.fill(false);
    mouseDown_.fill(false);
    padDown_.fill(false);
    padAxis_.fill(0.0f);
    mousePosition_ = Vec2::zero();
}

// ---- keyboard ----

void Input::pressKey(Key key)
{
    const std::size_t i = index(key);
    if (i >= static_cast<std::size_t>(Key::Count)) { return; }   // sentinel slot
    if (!keyDown_[i]) {
        keyDown_[i] = true;
        keyPressed_[i] = true;
    }
}

void Input::releaseKey(Key key)
{
    const std::size_t i = index(key);
    if (i >= static_cast<std::size_t>(Key::Count)) { return; }
    if (keyDown_[i]) {
        keyDown_[i] = false;
        keyReleased_[i] = true;
    }
}

void Input::setKey(Key key, bool down)
{
    if (down) { pressKey(key); } else { releaseKey(key); }
}

bool Input::keyDown(Key key) const { return keyDown_[index(key)]; }
bool Input::keyPressed(Key key) const { return keyPressed_[index(key)]; }
bool Input::keyReleased(Key key) const { return keyReleased_[index(key)]; }

bool Input::anyKeyDown() const
{
    for (std::size_t i = 1; i < keyDown_.size(); ++i) {
        if (keyDown_[i]) { return true; }
    }
    return false;
}

// ---- mouse ----

void Input::setMousePosition(float x, float y) { setMousePosition(Vec2(x, y)); }

void Input::setMousePosition(const Vec2& position)
{
    mouseDelta_ += position - mousePosition_;
    mousePosition_ = position;
}

void Input::setMouseButton(MouseButton button, bool down)
{
    const std::size_t i = index(button);
    if (i >= static_cast<std::size_t>(MouseButton::Count)) { return; }
    if (down) {
        if (!mouseDown_[i]) {
            mouseDown_[i] = true;
            mousePressed_[i] = true;
        }
    } else if (mouseDown_[i]) {
        mouseDown_[i] = false;
        mouseReleased_[i] = true;
    }
}

bool Input::mouseButtonDown(MouseButton button) const { return mouseDown_[index(button)]; }
bool Input::mouseButtonPressed(MouseButton button) const { return mousePressed_[index(button)]; }
bool Input::mouseButtonReleased(MouseButton button) const { return mouseReleased_[index(button)]; }

void Input::addScroll(float amount) { scroll_ += amount; }

// ---- gamepad ----

void Input::setGamepadButton(GamepadButton button, bool down)
{
    const std::size_t i = index(button);
    if (i >= static_cast<std::size_t>(GamepadButton::Count)) { return; }
    if (down) {
        if (!padDown_[i]) {
            padDown_[i] = true;
            padPressed_[i] = true;
        }
    } else if (padDown_[i]) {
        padDown_[i] = false;
        padReleased_[i] = true;
    }
}

bool Input::gamepadButtonDown(GamepadButton button) const { return padDown_[index(button)]; }
bool Input::gamepadButtonPressed(GamepadButton button) const { return padPressed_[index(button)]; }
bool Input::gamepadButtonReleased(GamepadButton button) const { return padReleased_[index(button)]; }

void Input::setGamepadAxis(GamepadAxis axis, float value)
{
    const std::size_t i = index(axis);
    if (i >= static_cast<std::size_t>(GamepadAxis::Count)) { return; }
    if (value > 1.0f) { value = 1.0f; }
    if (value < -1.0f) { value = -1.0f; }
    padAxis_[i] = value;
}

float Input::gamepadAxis(GamepadAxis axis) const { return padAxis_[index(axis)]; }

// ---- text ----

void Input::addText(const std::string& text) { text_ += text; }

// ---- helper ----

Vec2 Input::moveAxis(Key left, Key right, Key down, Key up) const
{
    const float x = (keyDown(right) ? 1.0f : 0.0f) - (keyDown(left) ? 1.0f : 0.0f);
    const float y = (keyDown(up) ? 1.0f : 0.0f) - (keyDown(down) ? 1.0f : 0.0f);
    return Vec2(x, y);
}

// ============================================================
//  Binding
// ============================================================

Binding Binding::key(Key k, float scaleValue)
{
    Binding binding;
    binding.type = BindingType::Key;
    binding.keyCode = k;
    binding.scale = scaleValue;
    return binding;
}

Binding Binding::mouse(MouseButton button, float scaleValue)
{
    Binding binding;
    binding.type = BindingType::MouseButton;
    binding.mouseButton = button;
    binding.scale = scaleValue;
    return binding;
}

Binding Binding::gamepad(GamepadButton button, float scaleValue)
{
    Binding binding;
    binding.type = BindingType::GamepadButton;
    binding.gamepadButton = button;
    binding.scale = scaleValue;
    return binding;
}

Binding Binding::axis(GamepadAxis a, float scaleValue)
{
    Binding binding;
    binding.type = BindingType::GamepadAxis;
    binding.gamepadAxis = a;
    binding.scale = scaleValue;
    return binding;
}

// ============================================================
//  InputMap
// ============================================================

const std::vector<Binding>* InputMap::find(const std::string& action) const
{
    for (const auto& entry : bindings_) {
        if (entry.first == action) { return &entry.second; }
    }
    return nullptr;
}

void InputMap::bind(const std::string& action, const Binding& binding)
{
    for (auto& entry : bindings_) {
        if (entry.first == action) {
            entry.second.push_back(binding);
            return;
        }
    }
    bindings_.emplace_back(action, std::vector<Binding>{binding});
}

void InputMap::bindKey(const std::string& action, Key key, float scale)
{
    bind(action, Binding::key(key, scale));
}

void InputMap::bindMouse(const std::string& action, MouseButton button, float scale)
{
    bind(action, Binding::mouse(button, scale));
}

void InputMap::bindGamepad(const std::string& action, GamepadButton button, float scale)
{
    bind(action, Binding::gamepad(button, scale));
}

void InputMap::bindAxis(const std::string& action, GamepadAxis axis, float scale)
{
    bind(action, Binding::axis(axis, scale));
}

void InputMap::unbind(const std::string& action)
{
    for (auto it = bindings_.begin(); it != bindings_.end(); ++it) {
        if (it->first == action) {
            bindings_.erase(it);
            return;
        }
    }
}

void InputMap::clear() { bindings_.clear(); }

bool InputMap::hasAction(const std::string& action) const { return find(action) != nullptr; }

std::vector<std::string> InputMap::actions() const
{
    std::vector<std::string> names;
    names.reserve(bindings_.size());
    for (const auto& entry : bindings_) { names.push_back(entry.first); }
    return names;
}

const std::vector<Binding>& InputMap::bindings(const std::string& action) const
{
    static const std::vector<Binding> empty;
    const std::vector<Binding>* list = find(action);
    return list != nullptr ? *list : empty;
}

void InputMap::setDeadzone(float deadzone)
{
    if (deadzone < 0.0f) { deadzone = 0.0f; }
    if (deadzone > 1.0f) { deadzone = 1.0f; }
    deadzone_ = deadzone;
}

float InputMap::applyDeadzone(float value) const
{
    const float magnitude = std::fabs(value);
    if (magnitude <= deadzone_) { return 0.0f; }
    if (deadzone_ >= 1.0f) { return 0.0f; }
    const float scaled = (magnitude - deadzone_) / (1.0f - deadzone_);
    const float clamped = scaled > 1.0f ? 1.0f : scaled;
    return value < 0.0f ? -clamped : clamped;
}

bool InputMap::active(const std::string& action, const Input& input) const
{
    const std::vector<Binding>* list = find(action);
    if (list == nullptr) { return false; }

    for (const Binding& binding : *list) {
        switch (binding.type) {
            case BindingType::Key: if (input.keyDown(binding.keyCode)) { return true; } break;
            case BindingType::MouseButton:
                if (input.mouseButtonDown(binding.mouseButton)) { return true; }
                break;
            case BindingType::GamepadButton:
                if (input.gamepadButtonDown(binding.gamepadButton)) { return true; }
                break;
            case BindingType::GamepadAxis:
                if (std::fabs(input.gamepadAxis(binding.gamepadAxis)) > deadzone_) { return true; }
                break;
        }
    }
    return false;
}

bool InputMap::pressed(const std::string& action, const Input& input) const
{
    const std::vector<Binding>* list = find(action);
    if (list == nullptr) { return false; }

    for (const Binding& binding : *list) {
        switch (binding.type) {
            case BindingType::Key: if (input.keyPressed(binding.keyCode)) { return true; } break;
            case BindingType::MouseButton:
                if (input.mouseButtonPressed(binding.mouseButton)) { return true; }
                break;
            case BindingType::GamepadButton:
                if (input.gamepadButtonPressed(binding.gamepadButton)) { return true; }
                break;
            case BindingType::GamepadAxis: break;   // axis par "pressed" nahi hota
        }
    }
    return false;
}

bool InputMap::released(const std::string& action, const Input& input) const
{
    const std::vector<Binding>* list = find(action);
    if (list == nullptr) { return false; }

    for (const Binding& binding : *list) {
        switch (binding.type) {
            case BindingType::Key: if (input.keyReleased(binding.keyCode)) { return true; } break;
            case BindingType::MouseButton:
                if (input.mouseButtonReleased(binding.mouseButton)) { return true; }
                break;
            case BindingType::GamepadButton:
                if (input.gamepadButtonReleased(binding.gamepadButton)) { return true; }
                break;
            case BindingType::GamepadAxis: break;
        }
    }
    return false;
}

float InputMap::value(const std::string& action, const Input& input) const
{
    const std::vector<Binding>* list = find(action);
    if (list == nullptr) { return 0.0f; }

    float digital = 0.0f;
    float analog = 0.0f;

    for (const Binding& binding : *list) {
        switch (binding.type) {
            case BindingType::Key:
                if (input.keyDown(binding.keyCode)) { digital += binding.scale; }
                break;
            case BindingType::MouseButton:
                if (input.mouseButtonDown(binding.mouseButton)) { digital += binding.scale; }
                break;
            case BindingType::GamepadButton:
                if (input.gamepadButtonDown(binding.gamepadButton)) { digital += binding.scale; }
                break;
            case BindingType::GamepadAxis:
                analog += input.gamepadAxis(binding.gamepadAxis) * binding.scale;
                break;
        }
    }

    float total = digital + applyDeadzone(analog);
    if (total > 1.0f) { total = 1.0f; }
    if (total < -1.0f) { total = -1.0f; }
    return total;
}

Vec2 InputMap::axis(const std::string& horizontal, const std::string& vertical,
                    const Input& input) const
{
    return Vec2(value(horizontal, input), value(vertical, input));
}

} // namespace nova

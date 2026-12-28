// ============================================================
//  nova::Game input — chhota example (Input + InputMap)
//  Build: cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON && cmake --build build
//  Run:   ./build/example_game_input_example
// ============================================================

#include <nova/Game.hpp>

#include <iostream>

int main()
{
    nova::Input input;
    nova::InputMap map;

    // ---- actions ----
    map.bindKey("jump", nova::Key::Space);
    map.bindGamepad("jump", nova::GamepadButton::A);

    map.bindKey("moveX", nova::Key::A, -1.0f);
    map.bindKey("moveX", nova::Key::D, 1.0f);
    map.bindKey("moveY", nova::Key::S, -1.0f);
    map.bindKey("moveY", nova::Key::W, 1.0f);

    map.bindMouse("fire", nova::MouseButton::Left);
    map.bindAxis("lookX", nova::GamepadAxis::RightX);

    std::cout << "Actions       : ";
    for (const std::string& action : map.actions()) { std::cout << action << " "; }
    std::cout << "\n";

    // ---- frame 1: D dabaya ----
    input.pressKey(nova::Key::D);
    std::cout << "Frame 1       : moveX=" << map.value("moveX", input)
              << " jump=" << (map.active("jump", input) ? "yes" : "no") << "\n";
    input.beginFrame();

    // ---- frame 2: D dabaya hua hai, Space naya dabaya ----
    input.pressKey(nova::Key::Space);
    const nova::Vec2 move = map.axis("moveX", "moveY", input);
    std::cout << "Frame 2       : axis=" << move.toString()
              << " jump pressed=" << (map.pressed("jump", input) ? "yes" : "no") << "\n";
    input.beginFrame();

    // ---- frame 3: jump hold (naya press nahi) ----
    std::cout << "Frame 3       : jump active=" << (map.active("jump", input) ? "yes" : "no")
              << " pressed=" << (map.pressed("jump", input) ? "yes" : "no") << "\n";
    input.releaseKey(nova::Key::Space);
    std::cout << "Released      : " << (map.released("jump", input) ? "yes" : "no") << "\n";
    input.beginFrame();

    // ---- mouse ----
    input.setMousePosition(100.0f, 50.0f);
    input.setMousePosition(120.0f, 50.0f);
    input.setMouseButton(nova::MouseButton::Left, true);
    input.addScroll(1.0f);
    std::cout << "Mouse         : pos=" << input.mousePosition().toString()
              << " delta=" << input.mouseDelta().toString()
              << " fire=" << (map.pressed("fire", input) ? "yes" : "no")
              << " scroll=" << input.scroll() << "\n";
    input.beginFrame();

    // ---- gamepad axis + deadzone ----
    input.setGamepadAxis(nova::GamepadAxis::RightX, 0.1f);     // deadzone ke andar
    std::cout << "Stick 0.10    : lookX=" << map.value("lookX", input) << "\n";
    input.setGamepadAxis(nova::GamepadAxis::RightX, 0.6f);     // (0.6 - 0.2) / 0.8 = 0.5
    std::cout << "Stick 0.60    : lookX=" << map.value("lookX", input) << "\n";
    input.setGamepadAxis(nova::GamepadAxis::RightX, -0.6f);
    std::cout << "Stick -0.60   : lookX=" << map.value("lookX", input) << "\n";
    map.setDeadzone(0.1f);
    std::cout << "Deadzone 0.1  : lookX=" << map.value("lookX", input) << "\n";

    // ---- typed text ----
    input.addText("hi");
    input.addText("!");
    std::cout << "Text          : \"" << input.text() << "\"\n";

    std::cout << "Key name      : " << nova::keyName(nova::Key::Space) << ", "
              << nova::keyName(nova::Key::F5) << ", " << nova::keyName(nova::Key::LeftShift) << "\n";
    return 0;
}

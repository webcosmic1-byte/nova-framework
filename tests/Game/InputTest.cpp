// ============================================================
//  nova::Game input self-check — keys, mouse, gamepad, text, InputMap
// ============================================================

#include <nova/Test.hpp>
#include <nova/Game.hpp>

#include <string>

using namespace nova;

namespace {
constexpr float kEps = 1e-5f;
}

NOVA_TEST_MAIN("nova::Game input")

    // ---- keys: down / pressed / released + beginFrame ----
    {
        Input input;
        NOVA_CHECK_FALSE(input.keyDown(Key::Space));
        NOVA_CHECK_FALSE(input.anyKeyDown());

        input.pressKey(Key::Space);
        NOVA_CHECK_TRUE(input.keyDown(Key::Space));
        NOVA_CHECK_TRUE(input.keyPressed(Key::Space));
        NOVA_CHECK_FALSE(input.keyReleased(Key::Space));
        NOVA_CHECK_TRUE(input.anyKeyDown());

        // dobara press -> pressed wahi ek frame me
        input.pressKey(Key::Space);
        NOVA_CHECK_TRUE(input.keyPressed(Key::Space));

        input.beginFrame();
        NOVA_CHECK_TRUE(input.keyDown(Key::Space));     // down rehta hai
        NOVA_CHECK_FALSE(input.keyPressed(Key::Space));
        NOVA_CHECK_FALSE(input.keyReleased(Key::Space));

        input.releaseKey(Key::Space);
        NOVA_CHECK_FALSE(input.keyDown(Key::Space));
        NOVA_CHECK_TRUE(input.keyReleased(Key::Space));
        input.beginFrame();
        NOVA_CHECK_FALSE(input.keyReleased(Key::Space));

        input.setKey(Key::A, true);
        NOVA_CHECK_TRUE(input.keyDown(Key::A));
        NOVA_CHECK_TRUE(input.keyPressed(Key::A));
        input.setKey(Key::A, false);
        NOVA_CHECK_FALSE(input.keyDown(Key::A));
        NOVA_CHECK_FALSE(input.anyKeyDown());

        input.pressKey(Key::D);
        input.clear();
        NOVA_CHECK_FALSE(input.keyDown(Key::D));
        NOVA_CHECK_FALSE(input.keyPressed(Key::D));
    }

    // ---- mouse ----
    {
        Input input;
        input.setMousePosition(10.0f, 20.0f);
        NOVA_CHECK_NEAR(input.mousePosition().x, 10.0f, kEps);
        NOVA_CHECK_NEAR(input.mousePosition().y, 20.0f, kEps);
        NOVA_CHECK_NEAR(input.mouseDelta().x, 10.0f, kEps);
        NOVA_CHECK_NEAR(input.mouseDelta().y, 20.0f, kEps);

        input.beginFrame();
        NOVA_CHECK_NEAR(input.mouseDelta().x, 0.0f, kEps);
        NOVA_CHECK_NEAR(input.mousePosition().x, 10.0f, kEps);   // position wahi

        input.setMousePosition(Vec2(15.0f, 20.0f));
        NOVA_CHECK_NEAR(input.mouseDelta().x, 5.0f, kEps);

        input.setMouseButton(MouseButton::Left, true);
        NOVA_CHECK_TRUE(input.mouseButtonDown(MouseButton::Left));
        NOVA_CHECK_TRUE(input.mouseButtonPressed(MouseButton::Left));
        NOVA_CHECK_FALSE(input.mouseButtonDown(MouseButton::Right));

        input.beginFrame();
        NOVA_CHECK_TRUE(input.mouseButtonDown(MouseButton::Left));
        NOVA_CHECK_FALSE(input.mouseButtonPressed(MouseButton::Left));

        input.setMouseButton(MouseButton::Left, false);
        NOVA_CHECK_FALSE(input.mouseButtonDown(MouseButton::Left));
        NOVA_CHECK_TRUE(input.mouseButtonReleased(MouseButton::Left));

        input.addScroll(1.5f);
        input.addScroll(0.5f);
        NOVA_CHECK_NEAR(input.scroll(), 2.0f, kEps);
        input.beginFrame();
        NOVA_CHECK_NEAR(input.scroll(), 0.0f, kEps);
    }

    // ---- gamepad ----
    {
        Input input;
        input.setGamepadButton(GamepadButton::A, true);
        NOVA_CHECK_TRUE(input.gamepadButtonDown(GamepadButton::A));
        NOVA_CHECK_TRUE(input.gamepadButtonPressed(GamepadButton::A));

        input.beginFrame();
        NOVA_CHECK_TRUE(input.gamepadButtonDown(GamepadButton::A));
        NOVA_CHECK_FALSE(input.gamepadButtonPressed(GamepadButton::A));

        input.setGamepadButton(GamepadButton::A, false);
        NOVA_CHECK_FALSE(input.gamepadButtonDown(GamepadButton::A));
        NOVA_CHECK_TRUE(input.gamepadButtonReleased(GamepadButton::A));

        input.setGamepadAxis(GamepadAxis::LeftX, 0.5f);
        NOVA_CHECK_NEAR(input.gamepadAxis(GamepadAxis::LeftX), 0.5f, kEps);
        input.setGamepadAxis(GamepadAxis::LeftX, 5.0f);      // clamp
        NOVA_CHECK_NEAR(input.gamepadAxis(GamepadAxis::LeftX), 1.0f, kEps);
        input.setGamepadAxis(GamepadAxis::LeftX, -5.0f);
        NOVA_CHECK_NEAR(input.gamepadAxis(GamepadAxis::LeftX), -1.0f, kEps);
    }

    // ---- text ----
    {
        Input input;
        input.addText("ab");
        input.addText("c");
        NOVA_CHECK_STR_EQ(input.text(), "abc");
        input.beginFrame();
        NOVA_CHECK_STR_EQ(input.text(), "");
    }

    // ---- moveAxis + names ----
    {
        Input input;
        input.pressKey(Key::D);
        input.pressKey(Key::W);
        const Vec2 move = input.moveAxis(Key::A, Key::D, Key::S, Key::W);
        NOVA_CHECK_NEAR(move.x, 1.0f, kEps);
        NOVA_CHECK_NEAR(move.y, 1.0f, kEps);

        input.pressKey(Key::A);   // ulti key bhi dab gayi -> 0
        NOVA_CHECK_NEAR(input.moveAxis(Key::A, Key::D, Key::S, Key::W).x, 0.0f, kEps);

        NOVA_CHECK_STR_EQ(keyName(Key::Space), "Space");
        NOVA_CHECK_STR_EQ(keyName(Key::A), "A");
        NOVA_CHECK_STR_EQ(keyName(Key::Z), "Z");
        NOVA_CHECK_STR_EQ(keyName(Key::Num7), "7");
        NOVA_CHECK_STR_EQ(keyName(Key::F5), "F5");
        NOVA_CHECK_STR_EQ(keyName(Key::LeftShift), "LeftShift");
        NOVA_CHECK_STR_EQ(keyName(Key::Unknown), "Unknown");
        NOVA_CHECK_STR_EQ(mouseButtonName(MouseButton::Left), "Left");
        NOVA_CHECK_STR_EQ(gamepadButtonName(GamepadButton::A), "A");
        NOVA_CHECK_STR_EQ(gamepadAxisName(GamepadAxis::LeftX), "LeftX");
    }

    // ---- InputMap: actions + bindings ----
    {
        Input input;
        InputMap map;
        map.bindKey("jump", Key::Space);
        map.bindGamepad("jump", GamepadButton::A);
        map.bindMouse("fire", MouseButton::Left);
        map.bindAxis("moveX", GamepadAxis::LeftX);
        map.bindKey("move", Key::A, -1.0f);
        map.bindKey("move", Key::D, 1.0f);

        NOVA_CHECK_TRUE(map.hasAction("jump"));
        NOVA_CHECK_FALSE(map.hasAction("nope"));
        NOVA_CHECK_EQ(map.actions().size(), 4u);
        NOVA_CHECK_EQ(map.bindings("jump").size(), 2u);
        NOVA_CHECK_EQ(map.bindings("move").size(), 2u);
        NOVA_CHECK_EQ(map.bindings("nope").size(), 0u);

        NOVA_CHECK_FALSE(map.active("jump", input));
        NOVA_CHECK_FALSE(map.pressed("jump", input));
        NOVA_CHECK_NEAR(map.value("jump", input), 0.0f, kEps);

        input.pressKey(Key::Space);
        NOVA_CHECK_TRUE(map.active("jump", input));
        NOVA_CHECK_TRUE(map.pressed("jump", input));
        NOVA_CHECK_NEAR(map.value("jump", input), 1.0f, kEps);

        input.beginFrame();
        NOVA_CHECK_TRUE(map.active("jump", input));
        NOVA_CHECK_FALSE(map.pressed("jump", input));

        input.releaseKey(Key::Space);
        NOVA_CHECK_TRUE(map.released("jump", input));
        NOVA_CHECK_FALSE(map.active("jump", input));

        // gamepad button bhi wahi action chalata hai
        input.beginFrame();
        input.setGamepadButton(GamepadButton::A, true);
        NOVA_CHECK_TRUE(map.pressed("jump", input));

        // mouse
        input.beginFrame();
        input.setMouseButton(MouseButton::Left, true);
        NOVA_CHECK_TRUE(map.pressed("fire", input));
        NOVA_CHECK_TRUE(map.active("fire", input));

        // keys se axis: -1 / 0 / +1 (ek hi action par do keys, scale -1 / +1)
        input.clear();
        NOVA_CHECK_NEAR(map.value("move", input), 0.0f, kEps);
        input.pressKey(Key::D);
        NOVA_CHECK_NEAR(map.value("move", input), 1.0f, kEps);
        NOVA_CHECK_NEAR(map.axis("move", "jump", input).x, 1.0f, kEps);

        input.pressKey(Key::A);
        NOVA_CHECK_NEAR(map.value("move", input), 0.0f, kEps);   // dono dab gaye -> cancel
        input.releaseKey(Key::D);
        NOVA_CHECK_NEAR(map.value("move", input), -1.0f, kEps);  // sirf A

        // gamepad axis + deadzone
        input.clear();
        input.setGamepadAxis(GamepadAxis::LeftX, 0.1f);
        NOVA_CHECK_NEAR(map.value("moveX", input), 0.0f, kEps);        // deadzone 0.2 ke andar
        NOVA_CHECK_FALSE(map.active("moveX", input));
        input.setGamepadAxis(GamepadAxis::LeftX, 0.6f);
        NOVA_CHECK_NEAR(map.value("moveX", input), 0.5f, 1e-4f);       // (0.6 - 0.2) / 0.8
        NOVA_CHECK_TRUE(map.active("moveX", input));
        input.setGamepadAxis(GamepadAxis::LeftX, -0.6f);
        NOVA_CHECK_NEAR(map.value("moveX", input), -0.5f, 1e-4f);

        map.setDeadzone(0.0f);
        NOVA_CHECK_NEAR(map.value("moveX", input), -0.6f, 1e-4f);
        map.setDeadzone(5.0f);                                          // 1 par clamp
        NOVA_CHECK_NEAR(map.deadzone(), 1.0f, kEps);
        NOVA_CHECK_NEAR(map.value("moveX", input), 0.0f, kEps);
        map.setDeadzone(0.2f);

        // unbind / clear
        map.unbind("jump");
        NOVA_CHECK_FALSE(map.hasAction("jump"));
        NOVA_CHECK_FALSE(map.active("jump", input));
        map.clear();
        NOVA_CHECK_EQ(map.actions().size(), 0u);
    }

NOVA_TEST_END()

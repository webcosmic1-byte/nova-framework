# Input system

Header: `#include <nova/Game/Input.hpp>` (ya sab ek saath: `#include <nova/Game.hpp>`)

Keyboard, mouse aur gamepad ka state, aur uske upar actions (bindings).
`Input` ek state object hai — window backend (SDL / GLFW / console) events
bhejta hai, game usse padhta hai. Koi platform dependency nahi.

| Type | Kya hai |
|---|---|
| `nova::Input` | is frame ka input state (keys, mouse, gamepad, typed text) |
| `nova::Key` | key enum: `A`..`Z`, `Num0`..`Num9`, `Space`, `Enter`, arrows, `F1`..`F12` ... |
| `nova::MouseButton` | `Left`, `Right`, `Middle`, `X1`, `X2` |
| `nova::GamepadButton` | `A`, `B`, `X`, `Y`, bumpers, dpad, start/back ... |
| `nova::GamepadAxis` | `LeftX`, `LeftY`, `RightX`, `RightY`, `LeftTrigger`, `RightTrigger` |
| `nova::Binding` | ek input ko action par lagana (scale ke saath) |
| `nova::InputMap` | action -> bindings, `value()` / `axis()` / deadzone |

## Input — frame ka state

```cpp
#include <nova/Game.hpp>

nova::Input input;

// window backend se events aate hain:
input.pressKey(nova::Key::Space);        // key down
input.releaseKey(nova::Key::Space);      // key up
input.setKey(nova::Key::W, true);        // dono ek saath
input.setMousePosition(320.0f, 200.0f);
input.setMouseButton(nova::MouseButton::Left, true);
input.addScroll(1.0f);
input.addText("hi");                     // typed characters
input.setGamepadButton(nova::GamepadButton::A, true);
input.setGamepadAxis(nova::GamepadAxis::LeftX, 0.75f);

// game padhta hai:
input.keyDown(nova::Key::Space);         // dabaya hua hai
input.keyPressed(nova::Key::Space);      // is frame me naya dabaya
input.keyReleased(nova::Key::Space);     // is frame me chhoda
input.mousePosition(); input.mouseDelta();
input.mouseButtonDown(nova::MouseButton::Left);
input.scroll(); input.text();
input.moveAxis(nova::Key::A, nova::Key::D, nova::Key::S, nova::Key::W);   // Vec2(-1..1)

// frame ke end me:
input.beginFrame();   // pressed / released / mouse delta / scroll / text clear
```

- `beginFrame()` sirf "is frame ka" data clear karta hai (`pressed`, `released`,
  `mouseDelta`, `scroll`, `text`). `down` waisa hi rehta hai.
- `clear()` sab kuch reset karta hai (down bhi).
- Mouse delta tab badhta hai jab `setMousePosition` pichli position se aage
  jaati hai; `beginFrame()` par 0.
- Names: `keyName(Key::Space)` -> `"Space"`, `mouseButtonName`, `gamepadButtonName`,
  `gamepadAxisName`.

## InputMap — actions aur bindings

```cpp
nova::InputMap map;
map.bindKey("jump", nova::Key::Space);
map.bindGamepad("jump", nova::GamepadButton::A);      // ek action par kai bindings
map.bindMouse("fire", nova::MouseButton::Left);

// ek action par do keys, ulte scale ke saath -> axis
map.bindKey("moveX", nova::Key::A, -1.0f);
map.bindKey("moveX", nova::Key::D,  1.0f);
map.bindKey("moveY", nova::Key::S, -1.0f);
map.bindKey("moveY", nova::Key::W,  1.0f);

// gamepad stick
map.bindAxis("lookX", nova::GamepadAxis::RightX);

map.active("jump", input);      // koi bhi binding dabaya hua
map.pressed("jump", input);     // is frame me naya
map.released("jump", input);    // is frame me chhoda
map.value("moveX", input);      // -1..1 (sab bindings ka jod, clamp)
map.axis("moveX", "moveY", input);   // Vec2(-1..1)

map.setDeadzone(0.2f);          // default 0.2 (sirf analog axis par lagta hai)
map.unbind("jump");             // ek action ke saare bindings
map.clear();
map.actions(); map.hasAction("jump"); map.bindings("jump");
```

Rules:

- `value()` = digital bindings (key / mouse / gamepad button, `scale` ke saath)
  ka jod + analog axis (deadzone ke baad), phir `-1..1` me clamp.
- Deadzone sirf analog axis par lagta hai: `|v| <= dz` -> 0, warna
  `sign(v) * (|v| - dz) / (1 - dz)`.
- `pressed()` / `released()` keys, mouse buttons aur gamepad buttons par kaam
  karte hain; axis bindings par nahi (axis ke liye `value()` dekho).

## Example

`examples/game_input_example.cpp` — keyboard + mouse + gamepad se actions
chalane ka demo.

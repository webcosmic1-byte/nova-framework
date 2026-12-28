# Animation

Header: `#include <nova/Game/Animation.hpp>` (ya sab ek saath: `#include <nova/Game.hpp>`)

Keyframe tracks (float aur Vec3), clips, player, pose blending aur state
machine (states + transitions + blend). Koi external dependency nahi.

| Type | Kya hai |
|---|---|
| `nova::KeyframeTrack<T>` | keyframes (`addKey(time, value)`), linear / step sample |
| `nova::AnimationPose` | named values: `floats` (float) aur `vectors` (Vec3) |
| `nova::AnimationClip` | tracks ka set: `floatTrack(name)`, `vec3Track(name)`, `sample(time)` |
| `nova::AnimationPlayer` | ek clip ko play karta hai: time, speed, loop, finished |
| `nova::AnimationStateMachine` | states + transitions + blend between poses |
| `nova::blendPoses(a, b, t)` | do poses ka lerp |

## Tracks + clip

```cpp
#include <nova/Game.hpp>

nova::AnimationClip walk("walk", 1.0f, true);          // naam, length, loop

walk.floatTrack("opacity").addKey(0.0f, 1.0f).addKey(1.0f, 0.4f);
walk.vec3Track("position").addKey(0.0f, nova::Vec3(0.0f, 0.0f, 0.0f))
                          .addKey(1.0f, nova::Vec3(0.0f, 1.0f, 0.0f));

walk.sampleFloat("opacity", 0.5f);        // beech ki value (linear)
walk.sampleVec3("position", 0.5f);
walk.duration();                          // 1.0 (0 diya ho to tracks se nikalta hai)
walk.loop(); walk.setLoop(false);
walk.floatProperties(); walk.vec3Properties();
walk.findFloatTrack("opacity");
```

Track ke rules:

- `addKey(time, value)` — time ke hisaab se sort ho jaata hai; same time par
  dobara add karne se value replace hoti hai.
- `sample(time)` — pehli key se pehle pehli value, aakhri key ke baad aakhri
  value (clamp). Beech me `Interpolation::Linear` (default) ya `Step`.
- Khali track `T{}` deta hai (float: 0, Vec3: zero).

Pose:

```cpp
const nova::AnimationPose pose = walk.sample(0.5f);
pose.floatValue("opacity");                       // 0.7
pose.vec3Value("position", nova::Vec3::zero());   // fallback ke saath
pose.hasFloat("opacity"); pose.hasVec3("position");

nova::AnimationPose mixed = nova::blendPoses(poseA, poseB, 0.5f);   // 0 -> A, 1 -> B
```

## AnimationPlayer

```cpp
nova::AnimationPlayer player;
player.play(&walk);                 // restart = true (default)
player.update(dt);
player.time(); player.speed(); player.loop(); player.finished();
player.floatValue("opacity"); player.vec3Value("position");
player.pose();

player.setSpeed(2.0f);
player.setLoop(false);              // clip ka loop override
player.play(&walk, false);          // time wahi rakho
player.stop();
```

Loop clip ka time wrap hota hai; non-loop clip end par `finished()` true karta hai.

## AnimationStateMachine

```cpp
nova::AnimationStateMachine machine;
machine.addState("idle", &idleClip);
machine.addState("walk", &walkClip);
machine.addTransition("idle", "walk", 0.25f);      // blend time (seconds)

machine.setState("idle");
machine.setState("walk");        // transition ki blend time use hoti hai
machine.update(dt);

machine.currentState();          // "walk"
machine.isTransitioning();       // blend chal raha hai?
machine.blendProgress();         // 0..1 (1 = koi blend nahi)
machine.floatValue("opacity"); machine.vec3Value("position");
machine.pose();

machine.setState("idle", 0.5f);  // apna blend time
machine.setSpeed(1.5f);
```

- Transition na ho to switch turant hota hai (`blendProgress() == 1`).
- Blend ke dauraan purana clip bhi apna time aage badhata hai; `blendProgress()`
  0 se 1 jaata hai aur pose dono ka mix hota hai. `update(dt)` ke baad
  `blendProgress()` wahi value deta hai jo usi update me pose sample karne par
  lagi thi.
- States clips ko sirf point karte hain — clips aapke paas zinda rehni chahiye.
- Aisa state jo add nahi hai, `setState()` uske liye `false` deta hai.

## Example

`examples/game_animation_example.cpp` — clip, player, blend aur state machine
ka chalne wala demo.

#pragma once

// ============================================================
//  <nova/Game.hpp> — ek hi include me poora Game math module
//
//      #include <nova/Game.hpp>
//      nova::Vec3 p(1, 2, 3);
//      nova::Mat4 m = nova::Mat4::lookAt(eye, target, nova::Vec3::up());
//      nova::Quaternion q = nova::Quaternion::fromAxisAngle(nova::Vec3::up(), 1.57f);
//      nova::AABB box(nova::Vec3(-1, -1, -1), nova::Vec3(1, 1, 1));
//      nova::PerlinNoise noise(42);
// ============================================================

#include <nova/Game/Animation.hpp>
#include <nova/Game/Assets.hpp>
#include <nova/Game/Audio.hpp>
#include <nova/Game/Camera.hpp>
#include <nova/Game/ECS.hpp>
#include <nova/Game/Easing.hpp>
#include <nova/Game/EventBus.hpp>
#include <nova/Game/Font.hpp>
#include <nova/Game/GameLoop.hpp>
#include <nova/Game/Input.hpp>
#include <nova/Game/Mat3.hpp>
#include <nova/Game/Mat4.hpp>
#include <nova/Game/NavMesh.hpp>
#include <nova/Game/Net.hpp>
#include <nova/Game/Noise.hpp>
#include <nova/Game/Particles.hpp>
#include <nova/Game/Pathfinding.hpp>
#include <nova/Game/Physics.hpp>
#include <nova/Game/Quaternion.hpp>
#include <nova/Game/Renderer.hpp>
#include <nova/Game/Scene.hpp>
#include <nova/Game/SaveGame.hpp>
#include <nova/Game/Shapes.hpp>
#include <nova/Game/Sprite.hpp>
#include <nova/Game/Tilemap.hpp>
#include <nova/Game/Transform.hpp>
#include <nova/Game/Tween.hpp>
#include <nova/Game/Ui.hpp>
#include <nova/Game/Vec2.hpp>
#include <nova/Game/Vec3.hpp>
#include <nova/Game/Vec4.hpp>

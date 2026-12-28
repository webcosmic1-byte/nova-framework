// ============================================================
//  nova::SceneNode self-check — parent/child, world transform, save/load
// ============================================================

#include <nova/Test.hpp>
#include <nova/Game.hpp>

#include <cmath>
#include <memory>
#include <string>

using namespace nova;

namespace {
constexpr float kPi = 3.14159265358979323846f;
constexpr float kEps = 1e-4f;
} // namespace

NOVA_TEST_MAIN("nova::SceneNode")

    // ---- parent / child + world transform ----
    {
        SceneNode root("world");
        root.local().position = Vec3(10.0f, 0.0f, 0.0f);

        SceneNode& player = root.createChild("player");
        player.local().position = Vec3(0.0f, 5.0f, 0.0f);

        SceneNode& hand = player.createChild("hand");
        hand.local().position = Vec3(1.0f, 0.0f, 0.0f);

        NOVA_CHECK_EQ(root.childCount(), 1u);
        NOVA_CHECK_EQ(player.childCount(), 1u);
        NOVA_CHECK_TRUE(hand.parent() == &player);
        NOVA_CHECK_TRUE(player.parent() == &root);
        NOVA_CHECK_TRUE(root.parent() == nullptr);

        NOVA_CHECK_TRUE(root.worldPosition().approxEquals(Vec3(10.0f, 0.0f, 0.0f), kEps));
        NOVA_CHECK_TRUE(player.worldPosition().approxEquals(Vec3(10.0f, 5.0f, 0.0f), kEps));
        NOVA_CHECK_TRUE(hand.worldPosition().approxEquals(Vec3(11.0f, 5.0f, 0.0f), kEps));

        // parent rotation bhi child par lagti hai
        root.local().rotation = Quaternion::fromAxisAngle(Vec3(0.0f, 0.0f, 1.0f), kPi * 0.5f);
        // root ke andar (0,5,0) -> rotate 90 deg z -> (-5,0,0) + (10,0,0) = (5,0,0)
        NOVA_CHECK_TRUE(player.worldPosition().approxEquals(Vec3(5.0f, 0.0f, 0.0f), 1e-3f));

        // worldMatrix wahi deta hai jo worldTransform().matrix() deta hai
        NOVA_CHECK_TRUE(hand.worldMatrix().approxEquals(hand.worldTransform().matrix(), kEps));

        // nodeCount + traverse
        NOVA_CHECK_EQ(root.nodeCount(), 3u);
        NOVA_CHECK_EQ(player.nodeCount(), 2u);

        int visited = 0;
        root.traverse([&](SceneNode&) { ++visited; });
        NOVA_CHECK_EQ(visited, 3);

        // find (DFS)
        NOVA_CHECK_TRUE(root.find("hand") == &hand);
        NOVA_CHECK_TRUE(root.find("world") == &root);
        NOVA_CHECK_TRUE(root.find("nope") == nullptr);
    }

    // ---- detach / remove ----
    {
        SceneNode root("root");
        SceneNode& a = root.createChild("a");
        root.createChild("b");

        std::unique_ptr<SceneNode> taken = root.detachChild(&a);
        NOVA_CHECK_TRUE(taken != nullptr);
        NOVA_CHECK_TRUE(taken->parent() == nullptr);
        NOVA_CHECK_EQ(root.childCount(), 1u);
        NOVA_CHECK_TRUE(root.find("a") == nullptr);

        NOVA_CHECK_TRUE(root.detachChild(taken.get()) == nullptr);   // wo ab child nahi hai

        SceneNode* b = root.find("b");
        NOVA_CHECK_TRUE(b != nullptr);
        NOVA_CHECK_TRUE(root.removeChild(b));
        NOVA_CHECK_EQ(root.childCount(), 0u);
        NOVA_CHECK_EQ(root.nodeCount(), 1u);
        NOVA_CHECK_FALSE(root.removeChild(b));                        // dobara nahi
    }

    // ---- save / load (Json) ----
    {
        SceneNode root("world");
        root.local().position = Vec3(1.0f, 2.0f, 3.0f);
        root.local().rotation = Quaternion::fromAxisAngle(Vec3::up(), kPi * 0.5f);
        root.local().scale = Vec3(2.0f, 2.0f, 2.0f);

        SceneNode& child = root.createChild("player");
        child.local().position = Vec3(0.0f, 1.0f, 0.0f);
        child.createChild("hand");

        const Json saved = root.toJson();
        NOVA_CHECK_STR_EQ(saved["name"].asString(), "world");
        NOVA_CHECK_EQ(saved["position"].size(), 3u);
        NOVA_CHECK_EQ(saved["rotation"].size(), 4u);
        NOVA_CHECK_EQ(saved["children"].size(), 1u);

        std::unique_ptr<SceneNode> loaded = SceneNode::fromJson(saved);
        NOVA_CHECK_STR_EQ(loaded->name(), "world");
        NOVA_CHECK_TRUE(loaded->local().position.approxEquals(Vec3(1.0f, 2.0f, 3.0f), kEps));
        NOVA_CHECK_TRUE(loaded->local().scale.approxEquals(Vec3(2.0f, 2.0f, 2.0f), kEps));
        NOVA_CHECK_NEAR(loaded->local().rotation.y, root.local().rotation.y, kEps);
        NOVA_CHECK_NEAR(loaded->local().rotation.w, root.local().rotation.w, kEps);
        NOVA_CHECK_EQ(loaded->nodeCount(), 3u);

        const SceneNode* loadedChild = loaded->find("player");
        NOVA_CHECK_TRUE(loadedChild != nullptr);
        NOVA_CHECK_TRUE(loadedChild->local().position.approxEquals(Vec3(0.0f, 1.0f, 0.0f), kEps));
        NOVA_CHECK_TRUE(loaded->find("hand") != nullptr);

        // string round-trip
        const std::string text = root.toJsonString();
        std::unique_ptr<SceneNode> fromText = SceneNode::fromJsonString(text);
        NOVA_CHECK_EQ(fromText->nodeCount(), 3u);
        NOVA_CHECK_TRUE(fromText->worldPosition().approxEquals(root.worldPosition(), kEps));

        // khali object se bhi ek node ban jaata hai (defaults ke saath)
        std::unique_ptr<SceneNode> bare = SceneNode::fromJson(Json::object());
        NOVA_CHECK_STR_EQ(bare->name(), "node");
        NOVA_CHECK_TRUE(bare->local().scale.approxEquals(Vec3(1.0f, 1.0f, 1.0f), kEps));
    }

NOVA_TEST_END()

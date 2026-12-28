#pragma once

#include <memory>
#include <string>
#include <vector>

#include <nova/Game/Transform.hpp>
#include <nova/Json/Json.hpp>

namespace nova {

// ============================================================
//  nova::SceneNode — scene graph ka node (parent / child + transform)
//
//  Usage:
//      nova::SceneNode root("world");
//      nova::SceneNode& player = root.createChild("player");
//      player.local().position = nova::Vec3(0.0f, 1.0f, 0.0f);
//
//      nova::SceneNode& hand = player.createChild("hand");
//      hand.local().position = nova::Vec3(0.5f, 0.0f, 0.0f);
//
//      hand.worldPosition();        // parent ke saath
//      root.find("hand");           // naam se dhoondho (DFS)
//
//      nova::Json saved = root.toJson();                // scene save
//      auto loaded = nova::SceneNode::fromJson(saved);  // scene load
//
//  Har node apne children ka malik hota hai (unique_ptr). Parent detach
//  karne par ownership bhi aapke paas wapas aa jaati hai.
// ============================================================
class SceneNode {
public:
    explicit SceneNode(const std::string& name = "node");
    ~SceneNode();

    SceneNode(const SceneNode&) = delete;
    SceneNode& operator=(const SceneNode&) = delete;

    const std::string& name() const { return name_; }
    void setName(const std::string& name) { name_ = name; }

    Transform& local() { return local_; }
    const Transform& local() const { return local_; }

    SceneNode* parent() { return parent_; }
    const SceneNode* parent() const { return parent_; }

    const std::vector<SceneNode*>& children() const { return childPtrs_; }
    std::size_t childCount() const { return children_.size(); }

    SceneNode& addChild(std::unique_ptr<SceneNode> child);
    SceneNode& createChild(const std::string& name, const Transform& local = Transform());
    std::unique_ptr<SceneNode> detachChild(SceneNode* child);   // ownership wapas
    bool removeChild(SceneNode* child);                         // destroy

    // local transforms ko parent ke saath jod kar
    Transform worldTransform() const;
    Mat4 worldMatrix() const { return worldTransform().matrix(); }
    Vec3 worldPosition() const { return worldTransform().position; }

    SceneNode* find(const std::string& name);              // DFS, nullptr = nahi mila
    const SceneNode* find(const std::string& name) const;

    std::size_t nodeCount() const;                         // apne aap samet (subtree)

    template <typename Fn>
    void traverse(Fn&& fn)
    {
        fn(*this);
        for (auto& child : children_) { child->traverse(fn); }
    }

    // ---- save / load (Json) ----
    Json toJson() const;
    static std::unique_ptr<SceneNode> fromJson(const Json& json);
    std::string toJsonString() const;
    static std::unique_ptr<SceneNode> fromJsonString(const std::string& text);

private:
    std::string name_;
    Transform local_;
    SceneNode* parent_ = nullptr;
    std::vector<std::unique_ptr<SceneNode>> children_;
    std::vector<SceneNode*> childPtrs_;
};

} // namespace nova

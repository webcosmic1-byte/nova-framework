// ============================================================
//  nova::SceneNode — scene graph implementation
// ============================================================

#include <nova/Game/Scene.hpp>

#include <utility>

namespace nova {

namespace {

Json vec3ToJson(const Vec3& v)
{
    return Json(std::vector<Json>{Json(static_cast<double>(v.x)),
                                  Json(static_cast<double>(v.y)),
                                  Json(static_cast<double>(v.z))});
}

Vec3 jsonToVec3(const Json& json, const Vec3& fallback)
{
    if (!json.isArray() || json.size() < 3) { return fallback; }
    return Vec3(static_cast<float>(json[std::size_t(0)].toDouble()),
                static_cast<float>(json[std::size_t(1)].toDouble()),
                static_cast<float>(json[std::size_t(2)].toDouble()));
}

Json quaternionToJson(const Quaternion& q)
{
    return Json(std::vector<Json>{Json(static_cast<double>(q.x)),
                                  Json(static_cast<double>(q.y)),
                                  Json(static_cast<double>(q.z)),
                                  Json(static_cast<double>(q.w))});
}

Quaternion jsonToQuaternion(const Json& json)
{
    if (!json.isArray() || json.size() < 4) { return Quaternion(); }
    return Quaternion(static_cast<float>(json[std::size_t(0)].toDouble()),
                      static_cast<float>(json[std::size_t(1)].toDouble()),
                      static_cast<float>(json[std::size_t(2)].toDouble()),
                      static_cast<float>(json[std::size_t(3)].toDouble()));
}

} // namespace

SceneNode::SceneNode(const std::string& name) : name_(name) {}

SceneNode::~SceneNode() = default;

SceneNode& SceneNode::addChild(std::unique_ptr<SceneNode> child)
{
    if (!child) { return *this; }
    SceneNode* raw = child.get();
    raw->parent_ = this;
    children_.push_back(std::move(child));
    childPtrs_.push_back(raw);
    return *raw;
}

SceneNode& SceneNode::createChild(const std::string& name, const Transform& local)
{
    auto child = std::make_unique<SceneNode>(name);
    child->local_ = local;
    return addChild(std::move(child));
}

std::unique_ptr<SceneNode> SceneNode::detachChild(SceneNode* child)
{
    for (auto it = children_.begin(); it != children_.end(); ++it) {
        if (it->get() == child) {
            std::unique_ptr<SceneNode> owned = std::move(*it);
            children_.erase(it);
            for (auto pit = childPtrs_.begin(); pit != childPtrs_.end(); ++pit) {
                if (*pit == child) { childPtrs_.erase(pit); break; }
            }
            owned->parent_ = nullptr;
            return owned;
        }
    }
    return nullptr;
}

bool SceneNode::removeChild(SceneNode* child)
{
    return detachChild(child) != nullptr;
}

Transform SceneNode::worldTransform() const
{
    if (parent_ == nullptr) { return local_; }
    return local_.combined(parent_->worldTransform());
}

SceneNode* SceneNode::find(const std::string& name)
{
    if (name_ == name) { return this; }
    for (auto& child : children_) {
        if (SceneNode* found = child->find(name)) { return found; }
    }
    return nullptr;
}

const SceneNode* SceneNode::find(const std::string& name) const
{
    if (name_ == name) { return this; }
    for (const auto& child : children_) {
        if (const SceneNode* found = child->find(name)) { return found; }
    }
    return nullptr;
}

std::size_t SceneNode::nodeCount() const
{
    std::size_t total = 1;
    for (const auto& child : children_) { total += child->nodeCount(); }
    return total;
}

Json SceneNode::toJson() const
{
    Json json = Json::object();
    json["name"] = Json(name_);
    json["position"] = vec3ToJson(local_.position);
    json["rotation"] = quaternionToJson(local_.rotation);
    json["scale"] = vec3ToJson(local_.scale);

    Json childArray = Json::array();
    for (const auto& child : children_) { childArray.pushBack(child->toJson()); }
    json["children"] = childArray;
    return json;
}

std::unique_ptr<SceneNode> SceneNode::fromJson(const Json& json)
{
    auto node = std::make_unique<SceneNode>(json.contains("name") ? json["name"].asString() : std::string("node"));

    if (json.contains("position")) { node->local_.position = jsonToVec3(json["position"], node->local_.position); }
    if (json.contains("rotation")) { node->local_.rotation = jsonToQuaternion(json["rotation"]); }
    if (json.contains("scale")) { node->local_.scale = jsonToVec3(json["scale"], node->local_.scale); }

    if (json.contains("children") && json["children"].isArray()) {
        for (const Json& childJson : json["children"].getArray()) {
            node->addChild(SceneNode::fromJson(childJson));
        }
    }
    return node;
}

std::string SceneNode::toJsonString() const
{
    return toJson().dump(2);
}

std::unique_ptr<SceneNode> SceneNode::fromJsonString(const std::string& text)
{
    return fromJson(Json::parse(text));
}

} // namespace nova

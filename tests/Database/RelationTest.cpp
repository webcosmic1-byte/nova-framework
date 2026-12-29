#include <nova/Test.hpp>
#include <nova/Database.hpp>

#include <map>
#include <string>
#include <vector>

namespace {

class User : public nova::Model {
public:
    std::string table() const override { return "users"; }
    bool timestamps() const override { return false; }
};

class Post : public nova::Model {
public:
    std::string table() const override { return "posts"; }
    bool timestamps() const override { return false; }
};

class Profile : public nova::Model {
public:
    std::string table() const override { return "profiles"; }
    bool timestamps() const override { return false; }
};

class Role : public nova::Model {
public:
    std::string table() const override { return "roles"; }
    bool timestamps() const override { return false; }
};

nova::Connection makeDb()
{
    nova::Connection db;
    db.open(":memory:");
    db.exec("CREATE TABLE users (id INTEGER PRIMARY KEY AUTOINCREMENT, name TEXT)");
    db.exec("CREATE TABLE posts (id INTEGER PRIMARY KEY AUTOINCREMENT, user_id INTEGER, title TEXT)");
    db.exec("CREATE TABLE profiles (id INTEGER PRIMARY KEY AUTOINCREMENT, user_id INTEGER, bio TEXT)");
    db.exec("CREATE TABLE roles (id INTEGER PRIMARY KEY AUTOINCREMENT, name TEXT)");
    db.exec("CREATE TABLE role_user (user_id INTEGER, role_id INTEGER)");
    return db;
}

}  // namespace

NOVA_TEST_MAIN("nova::Model relations + eager loading")
{
    nova::Connection db = makeDb();

    // ---- seed: 3 users (har ek naya model -> INSERT) ----
    auto addUser = [&db](const std::string& name) {
        User fresh;
        fresh.set("name", name);
        fresh.save(db);
    };
    addUser("Ram");
    addUser("Sita");
    addUser("Mohan");

    User users;
    std::vector<nova::Model> allUsers = users.all(db);
    NOVA_CHECK_EQ(allUsers.size(), 3u);

    // ---- seed: posts (Ram -> 2, Sita -> 1, Mohan -> 0) ----
    auto addPost = [&db](int userId, const std::string& title) {
        Post p;
        p.set("user_id", userId).set("title", title);
        p.save(db);
    };
    addPost(1, "Ram ka pehla post");
    addPost(1, "Ram ka doosra post");
    addPost(2, "Sita ka post");

    // ---- seed: profiles (Ram -> 1) ----
    Profile profile;
    profile.set("user_id", 1).set("bio", "Ram ka bio");
    profile.save(db);

    // ---- seed: roles + pivot ----
    auto addRole = [&db](const std::string& name) {
        Role fresh;
        fresh.set("name", name);
        fresh.save(db);
    };
    addRole("admin");
    addRole("editor");
    addRole("guest");
    db.query("INSERT INTO role_user (user_id, role_id) VALUES (?, ?)", {1, 1});
    db.query("INSERT INTO role_user (user_id, role_id) VALUES (?, ?)", {1, 2});
    db.query("INSERT INTO role_user (user_id, role_id) VALUES (?, ?)", {2, 2});

    // ================= relations: single parent =================
    User ram;
    NOVA_CHECK_TRUE(ram.find(db, 1));

    // hasMany
    std::vector<nova::Model> ramPosts = ram.hasMany(db, "posts", "user_id");
    NOVA_CHECK_EQ(ramPosts.size(), 2u);
    NOVA_CHECK_STR_EQ(ramPosts[0].getString("title"), "Ram ka pehla post");
    NOVA_CHECK_STR_EQ(ramPosts[1].getString("title"), "Ram ka doosra post");
    NOVA_CHECK_EQ(ramPosts[0].getInt("user_id"), 1);

    User mohan;
    NOVA_CHECK_TRUE(mohan.find(db, 3));
    NOVA_CHECK_EQ(mohan.hasMany(db, "posts", "user_id").size(), 0u);

    // localKey custom (users.name se match)
    std::vector<nova::Model> byName = ram.hasMany(db, "posts", "title", "name");
    NOVA_CHECK_EQ(byName.size(), 0u);

    // hasOne
    std::optional<nova::Model> ramProfile = ram.hasOne(db, "profiles", "user_id");
    NOVA_CHECK_TRUE(ramProfile.has_value());
    NOVA_CHECK_STR_EQ(ramProfile->getString("bio"), "Ram ka bio");
    NOVA_CHECK_FALSE(mohan.hasOne(db, "profiles", "user_id").has_value());

    // belongsTo (child -> parent)
    Post firstPost;
    NOVA_CHECK_TRUE(firstPost.find(db, 1));
    std::optional<nova::Model> owner = firstPost.belongsTo(db, "users", "user_id");
    NOVA_CHECK_TRUE(owner.has_value());
    NOVA_CHECK_STR_EQ(owner->getString("name"), "Ram");

    // belongsTo jab fk NULL ho -> nullopt
    Post orphan;
    orphan.set("title", "orphan").set("user_id", nullptr);
    NOVA_CHECK_TRUE(orphan.save(db));
    NOVA_CHECK_FALSE(orphan.belongsTo(db, "users", "user_id").has_value());

    // belongsTo ownerKey custom (users.name)
    Post byNamePost;
    byNamePost.set("user_id", 2).set("title", "x");
    NOVA_CHECK_TRUE(byNamePost.save(db));
    std::optional<nova::Model> named = byNamePost.belongsTo(db, "users", "user_id", "id");
    NOVA_CHECK_TRUE(named.has_value());
    NOVA_CHECK_EQ(named->getInt("id"), 2);

    // manyToMany
    std::vector<nova::Model> ramRoles = ram.manyToMany(db, "roles", "role_user", "user_id", "role_id");
    NOVA_CHECK_EQ(ramRoles.size(), 2u);
    NOVA_CHECK_STR_EQ(ramRoles[0].getString("name"), "admin");
    NOVA_CHECK_STR_EQ(ramRoles[1].getString("name"), "editor");

    User sita;
    NOVA_CHECK_TRUE(sita.find(db, 2));
    std::vector<nova::Model> sitaRoles = sita.manyToMany(db, "roles", "role_user", "user_id", "role_id");
    NOVA_CHECK_EQ(sitaRoles.size(), 1u);
    NOVA_CHECK_STR_EQ(sitaRoles[0].getString("name"), "editor");

    std::vector<nova::Model> mohanRoles = mohan.manyToMany(db, "roles", "role_user", "user_id", "role_id");
    NOVA_CHECK_EQ(mohanRoles.size(), 0u);

    // ================= eager loading: EK query =================
    db.setLogging(true);

    // loadHasMany
    db.clearLog();
    std::vector<nova::Model> posts = nova::Model::loadHasMany(db, allUsers, "posts", "user_id");
    NOVA_CHECK_EQ(db.queryCount(), 1u);          // 3 parents, 1 query
    NOVA_CHECK_EQ(posts.size(), 4u);             // 2 (Ram) + 2 (Sita, ek byNamePost) ; orphan NULL chhuta

    std::map<std::string, std::vector<nova::Model>> grouped = nova::Model::groupBy(posts, "user_id");
    NOVA_CHECK_EQ(grouped.size(), 2u);
    NOVA_CHECK_EQ(grouped["1"].size(), 2u);
    NOVA_CHECK_EQ(grouped["2"].size(), 2u);
    NOVA_CHECK_STR_EQ(grouped["1"][0].getString("title"), "Ram ka pehla post");
    NOVA_CHECK(grouped.find("3") == grouped.end());   // Mohan ke posts nahi

    // loadHasOne (same shape, ek per parent)
    db.clearLog();
    std::vector<nova::Model> profiles = nova::Model::loadHasOne(db, allUsers, "profiles", "user_id");
    NOVA_CHECK_EQ(db.queryCount(), 1u);
    NOVA_CHECK_EQ(profiles.size(), 1u);
    std::map<std::string, std::vector<nova::Model>> profByUser = nova::Model::groupBy(profiles, "user_id");
    NOVA_CHECK_EQ(profByUser.size(), 1u);
    NOVA_CHECK_STR_EQ(profByUser["1"][0].getString("bio"), "Ram ka bio");

    // loadBelongsTo
    Post postProto;
    std::vector<nova::Model> children = postProto.all(db);
    NOVA_CHECK(children.size() >= 4u);
    db.clearLog();
    std::vector<nova::Model> parents = nova::Model::loadBelongsTo(db, children, "users", "user_id");
    NOVA_CHECK_EQ(db.queryCount(), 1u);
    NOVA_CHECK_EQ(parents.size(), 2u);           // users 1 aur 2 (orphan NULL chhod diya)
    std::map<std::string, std::vector<nova::Model>> byId = nova::Model::groupBy(parents, "id");
    NOVA_CHECK_EQ(byId.size(), 2u);
    NOVA_CHECK_STR_EQ(byId["1"][0].getString("name"), "Ram");
    NOVA_CHECK_STR_EQ(byId["2"][0].getString("name"), "Sita");

    // khali parents -> koi query nahi
    db.clearLog();
    std::vector<nova::Model> none = nova::Model::loadHasMany(db, std::vector<nova::Model>{}, "posts", "user_id");
    NOVA_CHECK_EQ(db.queryCount(), 0u);
    NOVA_CHECK_EQ(none.size(), 0u);

    // groupBy khali rows -> khali map
    NOVA_CHECK_EQ(nova::Model::groupBy(std::vector<nova::Model>{}, "user_id").size(), 0u);

    db.setLogging(false);

    // ================= hydrate =================
    nova::ResultSet rs = db.query("SELECT id, name FROM users ORDER BY id");
    std::vector<nova::Model> hydrated = nova::Model::hydrate(rs, "users");
    NOVA_CHECK_EQ(hydrated.size(), 3u);
    NOVA_CHECK_STR_EQ(hydrated[0].table(), "users");
    NOVA_CHECK_STR_EQ(hydrated[0].getString("name"), "Ram");
    NOVA_CHECK_FALSE(hydrated[0].isDirty());
    NOVA_CHECK_FALSE(hydrated[0].isNew());

    // ================= soft delete + relations =================
    // related table me deleted_at ho to hasMany default filter nahi lagata
    // (relation builder plain table() par chalta hai) — yahan sirf count check
    NOVA_CHECK_EQ(db.table("posts").count(), 5);
    NOVA_CHECK_EQ(db.table("users").count(), 3);
}
NOVA_TEST_END()

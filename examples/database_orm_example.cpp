// ============================================================
//  database_orm_example.cpp — nova::Model (ORM) ka chalta hua example
//
//  Build:  cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
//          cmake --build build --target example_database_orm_example
//  Run:    ./build/example_database_orm_example
//
//  Dikhaata hai: Model subclass (table/primaryKey/timestamps/softDeletes),
//  attribute bag, save/find/all/where/remove/destroy/count/exists,
//  soft delete + restore + withTrashed/onlyTrashed, relations
//  (hasOne/hasMany/belongsTo/manyToMany), aur eager loading (ek query).
// ============================================================

#include <nova/Database.hpp>

#include <iostream>
#include <map>
#include <string>
#include <vector>

// ---- models: table() (aur zarurat ho to baaki metadata) override karo ----
class User : public nova::Model {
public:
    std::string table() const override { return "users"; }
    bool softDeletes() const override { return true; }     // deleted_at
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

int main()
{
    nova::Connection db;
    db.open(":memory:");

    db.exec("CREATE TABLE users (id INTEGER PRIMARY KEY AUTOINCREMENT, name TEXT, age INTEGER, "
            "created_at TEXT, updated_at TEXT, deleted_at TEXT)");
    db.exec("CREATE TABLE posts (id INTEGER PRIMARY KEY AUTOINCREMENT, user_id INTEGER, title TEXT)");
    db.exec("CREATE TABLE profiles (id INTEGER PRIMARY KEY AUTOINCREMENT, user_id INTEGER, bio TEXT)");
    db.exec("CREATE TABLE roles (id INTEGER PRIMARY KEY AUTOINCREMENT, name TEXT)");
    db.exec("CREATE TABLE role_user (user_id INTEGER, role_id INTEGER)");

    // ---- 1. INSERT — naya model save() -> id lastInsertId se bhar jata hai ----
    User ram;
    ram.set("name", "Ram").set("age", 30);
    ram.save(db);
    std::cout << "1. insert: id=" << ram.getInt("id") << " created_at=" << ram.getString("created_at")
              << " json=" << ram.toJson() << "\n";

    User sita;
    sita.set("name", "Sita").set("age", 25);
    sita.save(db);

    // ---- 2. find / UPDATE (sirf dirty columns) ----
    User found;
    if (found.find(db, sita.getInt("id"))) {
        found.set("age", 26);
        found.save(db);
        std::cout << "2. update: " << found.getString("name") << " age=" << found.getInt("age")
                  << " dirty=" << (found.isDirty() ? "yes" : "no") << "\n";
    }

    // ---- 3. all / where / count / exists ----
    User proto;
    std::vector<nova::Model> everyone = proto.all(db);
    std::vector<nova::Model> adults = proto.fetch(proto.where(db, "age", ">=", 30));
    std::cout << "3. all=" << everyone.size() << " age>=30: " << adults.size()
              << " count=" << proto.count(db) << " exists=" << (proto.exists(db) ? "yes" : "no") << "\n";

    // ---- 4. soft delete: row delete nahi hoti, deleted_at bharta hai ----
    User temp;
    temp.set("name", "Temp").set("age", 18);
    temp.save(db);
    const long long tempId = temp.getInt("id");
    temp.remove(db);                                  // soft delete
    User probe;
    std::cout << "4. soft delete: trashed=" << (temp.trashed() ? "yes" : "no")
              << " find(default)=" << (probe.find(db, tempId) ? "yes" : "no")
              << " find(withTrashed)=" << (probe.withTrashed().find(db, tempId) ? "yes" : "no")
              << " count(default)=" << proto.count(db) << "\n";

    User onlyTrash;
    onlyTrash.onlyTrashed();
    std::cout << "   onlyTrashed count=" << onlyTrash.count(db);

    User restorer;
    restorer.withTrashed();
    if (restorer.find(db, tempId) && restorer.restore(db)) {
        std::cout << " restore ke baad trashed=" << (restorer.trashed() ? "yes" : "no") << "\n";
    }
    User hardProto;                                   // User soft delete wala hai -> destroy() bhi soft
    hardProto.destroy(db, tempId);
    std::cout << "   destroy() bhi soft delete: default count=" << proto.count(db) << "\n";

    // ---- 5. relations: hasMany / hasOne / belongsTo / manyToMany ----
    Post p1;
    p1.set("user_id", ram.getInt("id")).set("title", "Ram ka pehla post");
    p1.save(db);
    Post p2;
    p2.set("user_id", ram.getInt("id")).set("title", "Ram ka doosra post");
    p2.save(db);
    Post p3;
    p3.set("user_id", sita.getInt("id")).set("title", "Sita ka post");
    p3.save(db);

    Profile prof;
    prof.set("user_id", ram.getInt("id")).set("bio", "Ram ka bio");
    prof.save(db);

    Role admin;
    admin.set("name", "admin");
    admin.save(db);
    Role editor;
    editor.set("name", "editor");
    editor.save(db);
    db.query("INSERT INTO role_user (user_id, role_id) VALUES (?, ?)", {ram.getInt("id"), admin.getInt("id")});
    db.query("INSERT INTO role_user (user_id, role_id) VALUES (?, ?)", {ram.getInt("id"), editor.getInt("id")});

    User ramRow;
    ramRow.find(db, ram.getInt("id"));

    std::vector<nova::Model> ramPosts = ramRow.hasMany(db, "posts", "user_id");
    std::cout << "5. hasMany: Ram ke posts=" << ramPosts.size() << "\n";

    std::optional<nova::Model> ramProfile = ramRow.hasOne(db, "profiles", "user_id");
    std::cout << "   hasOne: bio=" << (ramProfile ? ramProfile->getString("bio") : "(none)") << "\n";

    std::optional<nova::Model> owner = p3.belongsTo(db, "users", "user_id");
    std::cout << "   belongsTo: post ka owner=" << (owner ? owner->getString("name") : "(none)") << "\n";

    std::vector<nova::Model> roles = ramRow.manyToMany(db, "roles", "role_user", "user_id", "role_id");
    std::cout << "   manyToMany: Ram ke roles=" << roles.size();
    for (const nova::Model& role : roles) {
        std::cout << " " << role.getString("name");
    }
    std::cout << "\n";

    // ---- 6. eager loading: 3 users, posts ke liye EK hi query ----
    User active;                                       // soft-delete scope -> deleted_at IS NULL
    std::vector<nova::Model> users = active.all(db);

    db.setLogging(true);
    db.clearLog();
    std::vector<nova::Model> posts = nova::Model::loadHasMany(db, users, "posts", "user_id");
    const std::size_t queries = db.queryCount();
    db.setLogging(false);

    std::map<std::string, std::vector<nova::Model>> byUser = nova::Model::groupBy(posts, "user_id");
    std::cout << "6. eager loadHasMany: users=" << users.size() << " posts=" << posts.size()
              << " queries=" << queries << " (N+1 nahi)\n";
    for (const auto& entry : byUser) {
        std::cout << "   user_id=" << entry.first << " -> " << entry.second.size() << " post(s)\n";
    }

    // belongsTo bhi ek query me
    std::vector<nova::Model> allPosts = Post().all(db);
    db.clearLog();
    std::vector<nova::Model> owners = nova::Model::loadBelongsTo(db, allPosts, "users", "user_id");
    std::cout << "   eager loadBelongsTo: posts=" << allPosts.size() << " owners=" << owners.size() << "\n";

    return 0;
}

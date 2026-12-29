#include <nova/Test.hpp>
#include <nova/Database.hpp>

#include <string>
#include <vector>

namespace {

// ek simple model — table() override, baaki default
class User : public nova::Model {
public:
    std::string table() const override { return "users"; }
};

// soft delete wala model (wahi table)
class SoftUser : public nova::Model {
public:
    std::string table() const override { return "users"; }
    bool softDeletes() const override { return true; }
};

// custom primary key + timestamps band
class Item : public nova::Model {
public:
    std::string table() const override { return "items"; }
    std::string primaryKey() const override { return "item_id"; }
    bool timestamps() const override { return false; }
};

nova::Connection makeDb()
{
    nova::Connection db;
    db.open(":memory:");
    db.exec("CREATE TABLE users ("
            "id INTEGER PRIMARY KEY AUTOINCREMENT, "
            "name TEXT, "
            "age INTEGER, "
            "created_at TEXT, "
            "updated_at TEXT, "
            "deleted_at TEXT)");
    db.exec("CREATE TABLE items (item_id INTEGER PRIMARY KEY AUTOINCREMENT, label TEXT)");
    return db;
}

}  // namespace

NOVA_TEST_MAIN("nova::Model")
{
    // ---------- metadata ----------
    nova::Model bare("plain");
    NOVA_CHECK_STR_EQ(bare.table(), "plain");
    NOVA_CHECK_STR_EQ(bare.primaryKey(), "id");
    NOVA_CHECK_TRUE(bare.timestamps());
    NOVA_CHECK_FALSE(bare.softDeletes());

    User user;
    NOVA_CHECK_STR_EQ(user.table(), "users");
    Item item;
    NOVA_CHECK_STR_EQ(item.primaryKey(), "item_id");
    NOVA_CHECK_FALSE(item.timestamps());

    // ---------- attribute bag ----------
    User bag;
    NOVA_CHECK_TRUE(bag.isNew());
    NOVA_CHECK_FALSE(bag.isDirty());
    NOVA_CHECK_FALSE(bag.has("name"));
    NOVA_CHECK_TRUE(bag.get("name").isNull());
    NOVA_CHECK_STR_EQ(bag.get("name").toText(), "");
    NOVA_CHECK_EQ(bag.attributes().size(), 0u);

    bag.set("name", "Ram").set("age", 30);
    NOVA_CHECK_TRUE(bag.has("name"));
    NOVA_CHECK_STR_EQ(bag.getString("name"), "Ram");
    NOVA_CHECK_EQ(bag.getInt("age"), 30);
    NOVA_CHECK_TRUE(bag.isDirty());
    NOVA_CHECK_EQ(bag.attributes().size(), 2u);
    NOVA_CHECK_EQ(bag.dirtyAttributes().size(), 2u);

    bag.set("age", 31);
    NOVA_CHECK_EQ(bag.getInt("age"), 31);
    NOVA_CHECK_EQ(bag.dirtyAttributes().size(), 2u);

    bag.removeAttribute("age");
    NOVA_CHECK_FALSE(bag.has("age"));
    NOVA_CHECK_EQ(bag.attributes().size(), 1u);
    NOVA_CHECK_EQ(bag.dirtyAttributes().size(), 1u);

    bag.markClean();
    NOVA_CHECK_FALSE(bag.isDirty());

    // fill = bulk, clean
    nova::AttributeMap attrs;
    attrs["name"] = "Sita";
    attrs["age"] = 25;
    User filled;
    filled.fill(attrs);
    NOVA_CHECK_FALSE(filled.isDirty());
    NOVA_CHECK_EQ(filled.attributes().size(), 2u);
    NOVA_CHECK_STR_EQ(filled.getString("name"), "Sita");
    NOVA_CHECK_EQ(filled.getInt("age"), 25);
    NOVA_CHECK_TRUE(filled.isNew());   // id nahi hai

    // toJson
    User json;
    json.set("name", "Ram").set("age", 30);
    const std::string text = json.toJson();
    NOVA_CHECK(text.find("\"name\":\"Ram\"") != std::string::npos);
    NOVA_CHECK(text.find("\"age\":30") != std::string::npos);
    NOVA_CHECK(text.front() == '{' && text.back() == '}');

    nova::Connection db = makeDb();

    // ---------- INSERT ----------
    User u;
    u.set("name", "Ram").set("age", 30);
    NOVA_CHECK_TRUE(u.isNew());
    NOVA_CHECK_TRUE(u.save(db));
    NOVA_CHECK_FALSE(u.isNew());
    NOVA_CHECK_EQ(u.getInt("id"), 1);
    NOVA_CHECK_EQ(u.id().toInt(), 1);
    NOVA_CHECK_FALSE(u.isDirty());
    NOVA_CHECK(u.has("created_at"));
    NOVA_CHECK(u.has("updated_at"));
    NOVA_CHECK(!u.getString("created_at").empty());

    User u2;
    u2.set("name", "Sita").set("age", 25);
    NOVA_CHECK_TRUE(u2.save(db));
    NOVA_CHECK_EQ(u2.getInt("id"), 2);

    User u3;
    u3.set("name", "Mohan").set("age", 40);
    NOVA_CHECK_TRUE(u3.save(db));
    NOVA_CHECK_EQ(u3.getInt("id"), 3);

    // ---------- find ----------
    User found;
    NOVA_CHECK_TRUE(found.find(db, 2));
    NOVA_CHECK_STR_EQ(found.getString("name"), "Sita");
    NOVA_CHECK_EQ(found.getInt("age"), 25);
    NOVA_CHECK_FALSE(found.isNew());
    NOVA_CHECK_FALSE(found.isDirty());

    User missing;
    NOVA_CHECK_FALSE(missing.find(db, 999));
    NOVA_CHECK_TRUE(missing.isNew());

    // ---------- UPDATE ----------
    found.set("age", 26);
    NOVA_CHECK_TRUE(found.isDirty());
    NOVA_CHECK_TRUE(found.save(db));
    NOVA_CHECK_FALSE(found.isDirty());
    User reread;
    NOVA_CHECK_TRUE(reread.find(db, 2));
    NOVA_CHECK_EQ(reread.getInt("age"), 26);
    NOVA_CHECK_STR_EQ(reread.getString("name"), "Sita");   // baaki columns safe

    // update bina kisi change ke — koi column nahi, false
    nova::Connection noTime;
    noTime.open(":memory:");
    noTime.exec("CREATE TABLE items (item_id INTEGER PRIMARY KEY AUTOINCREMENT, label TEXT)");
    Item it;
    it.set("label", "pen");
    NOVA_CHECK_TRUE(it.save(noTime));
    NOVA_CHECK_EQ(it.getInt("item_id"), 1);
    NOVA_CHECK_FALSE(it.has("created_at"));   // timestamps() false
    it.markClean();
    NOVA_CHECK_TRUE(it.save(noTime));         // dirty khali -> saare non-pk columns update
    NOVA_CHECK_EQ(noTime.table("items").count(), 1);   // naya row nahi bana

    // ---------- all / count / exists ----------
    User proto;
    std::vector<nova::Model> everyone = proto.all(db);
    NOVA_CHECK_EQ(everyone.size(), 3u);
    NOVA_CHECK_STR_EQ(everyone[0].getString("name"), "Ram");
    NOVA_CHECK_STR_EQ(everyone[2].getString("name"), "Mohan");
    NOVA_CHECK_EQ(proto.count(db), 3);
    NOVA_CHECK_TRUE(proto.exists(db));

    // ---------- where / query / fetch ----------
    std::vector<nova::Model> adults = proto.fetch(proto.where(db, "age", ">", 28));
    NOVA_CHECK_EQ(adults.size(), 2u);
    NOVA_CHECK_STR_EQ(adults[0].getString("name"), "Ram");
    NOVA_CHECK_STR_EQ(adults[1].getString("name"), "Mohan");

    std::vector<nova::Model> named = proto.fetch(proto.where(db, "name", "Sita"));
    NOVA_CHECK_EQ(named.size(), 1u);
    NOVA_CHECK_EQ(named[0].getInt("age"), 26);

    nova::QueryBuilder builder = proto.query(db);
    builder.orderBy("name", "desc").limit(1);
    std::vector<nova::Model> firstBy = proto.fetch(builder);
    NOVA_CHECK_EQ(firstBy.size(), 1u);
    NOVA_CHECK_STR_EQ(firstBy[0].getString("name"), "Sita");

    std::optional<nova::Model> one = proto.fetchOne(proto.where(db, "age", 40));
    NOVA_CHECK_TRUE(one.has_value());
    NOVA_CHECK_STR_EQ(one->getString("name"), "Mohan");
    NOVA_CHECK_FALSE(proto.fetchOne(proto.where(db, "age", 999)).has_value());

    // ---------- remove (hard delete) ----------
    User doomed;
    NOVA_CHECK_TRUE(doomed.find(db, 3));
    NOVA_CHECK_TRUE(doomed.remove(db));
    NOVA_CHECK_EQ(proto.count(db), 2);
    NOVA_CHECK_FALSE(proto.fetchOne(proto.where(db, "id", 3)).has_value());

    // destroy by id
    NOVA_CHECK_TRUE(proto.destroy(db, 2));
    NOVA_CHECK_EQ(proto.count(db), 1);
    NOVA_CHECK_FALSE(proto.destroy(db, 12345));
    // naya (unsaved) model remove -> false
    User ghost;
    ghost.set("name", "Ghost");
    NOVA_CHECK_FALSE(ghost.remove(db));

    // ---------- soft deletes ----------
    SoftUser soft;
    soft.set("name", "Soft1").set("age", 50);
    NOVA_CHECK_TRUE(soft.save(db));
    const long long softId = soft.getInt("id");
    NOVA_CHECK_TRUE(softId > 0);
    NOVA_CHECK_FALSE(soft.trashed());
    NOVA_CHECK_TRUE(soft.softDeletes());

    NOVA_CHECK_TRUE(soft.remove(db));
    NOVA_CHECK_TRUE(soft.trashed());
    NOVA_CHECK(!soft.getString("deleted_at").empty());

    // row DB me hai, par default scope me nahi dikhti
    SoftUser probe;
    NOVA_CHECK_FALSE(probe.find(db, softId));
    NOVA_CHECK_EQ(probe.count(db), 1);   // sirf Ram bacha

    // withTrashed -> dikh jati hai
    NOVA_CHECK_TRUE(probe.withTrashed().find(db, softId));
    NOVA_CHECK_TRUE(probe.trashed());
    NOVA_CHECK_STR_EQ(probe.getString("name"), "Soft1");

    // onlyTrashed -> sirf deleted rows
    SoftUser only;
    only.onlyTrashed();
    NOVA_CHECK_EQ(only.count(db), 1);
    std::vector<nova::Model> trashed = only.all(db);
    NOVA_CHECK_EQ(trashed.size(), 1u);
    NOVA_CHECK_STR_EQ(trashed[0].getString("name"), "Soft1");

    SoftUser allScope;
    allScope.withTrashed();
    NOVA_CHECK_EQ(allScope.count(db), 2);

    // restore
    SoftUser restoreMe;
    restoreMe.withTrashed();
    NOVA_CHECK_TRUE(restoreMe.find(db, softId));
    NOVA_CHECK_TRUE(restoreMe.trashed());
    NOVA_CHECK_TRUE(restoreMe.restore(db));
    NOVA_CHECK_FALSE(restoreMe.trashed());
    NOVA_CHECK_FALSE(restoreMe.has("deleted_at"));

    SoftUser afterRestore;
    NOVA_CHECK_TRUE(afterRestore.find(db, softId));
    NOVA_CHECK_STR_EQ(afterRestore.getString("name"), "Soft1");

    // destroy() bhi soft delete karta hai (SoftUser par)
    SoftUser softProto;
    NOVA_CHECK_TRUE(softProto.destroy(db, softId));
    SoftUser gone;
    NOVA_CHECK_FALSE(gone.find(db, softId));
    SoftUser goneTrash;
    goneTrash.withTrashed();
    NOVA_CHECK_TRUE(goneTrash.find(db, softId));
    NOVA_CHECK_TRUE(goneTrash.trashed());

    // withoutTrashed se scope wapas default
    NOVA_CHECK_TRUE(goneTrash.withoutTrashed().trashScope() == nova::Model::TrashScope::Default);

    // ---------- plain model without soft deletes: remove hard hi rehta hai ----------
    NOVA_CHECK_TRUE(proto.destroy(db, 1));
    NOVA_CHECK_EQ(proto.count(db), 1);            // soft-deleted row abhi bhi table me hai
    NOVA_CHECK_TRUE(proto.exists(db));
    NOVA_CHECK_TRUE(proto.destroy(db, softId));   // User = hard delete -> row gaya
    NOVA_CHECK_EQ(proto.count(db), 0);
    NOVA_CHECK_FALSE(proto.exists(db));

    // ---------- galat identifier -> DbError ----------
    nova::Model bad("users; DROP TABLE users");
    NOVA_CHECK_THROWS(bad.count(db));
}
NOVA_TEST_END()

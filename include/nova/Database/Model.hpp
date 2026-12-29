#pragma once

#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include <nova/Database/Connection.hpp>
#include <nova/Database/DbError.hpp>
#include <nova/Database/QueryBuilder.hpp>
#include <nova/Database/ResultSet.hpp>
#include <nova/Database/Value.hpp>

namespace nova {

// ============================================================
//  nova::Model — halka ORM / Model layer (C++ me reflection nahi hai)
//
//  Model ek attribute bag hai + table metadata jo subclass override karta hai:
//
//      class User : public nova::Model {
//      public:
//          std::string table() const override { return "users"; }
//      };
//
//      User u;
//      u.set("name", "Ram").set("age", 30);
//      u.save(db);                    // INSERT, id lastInsertId se bhar jata hai
//      u.set("age", 31);
//      u.save(db);                    // UPDATE ... WHERE id = 1
//
//      User found;
//      if (found.find(db, 1)) { ... } // SELECT * FROM users WHERE id = 1
//
//      auto all = found.all(db);      // saari rows -> vector<Model>
//      auto rows = found.where(db, "age", ">", 18).orderBy("name").get();
//
//  Soft delete: softDeletes() true karo -> remove() DELETE nahi karta,
//  deleted_at set karta hai; queries by default `deleted_at IS NULL` lagati hain.
//  withTrashed() / onlyTrashed() se scope badlo, restore() se wapas lao.
//
//  Relations explicit hain (koi reflection nahi):
//      user.hasMany(db, "posts", "user_id")            -> vector<Model>
//      user.hasOne(db, "profiles", "user_id")          -> optional<Model>
//      post.belongsTo(db, "users", "user_id")          -> optional<Model>
//      user.manyToMany(db, "roles", "role_user", "user_id", "role_id")
//
//  Eager loading — N parents ke liye EK query (WHERE fk IN (...)):
//      auto posts = nova::Model::loadHasMany(db, users, "posts", "user_id");
//      auto byUser = nova::Model::groupBy(posts, "user_id");
// ============================================================
using AttributeMap = std::map<std::string, Value>;

class Model {
public:
    // soft delete scope
    enum class TrashScope { Default, WithTrashed, OnlyTrashed };

    Model() = default;
    explicit Model(std::string tableName);

    virtual ~Model() = default;

    // ---- metadata: subclass override karta hai ----
    virtual std::string table() const;        // table ka naam
    virtual std::string primaryKey() const;   // default "id"
    virtual bool timestamps() const;          // created_at / updated_at auto
    virtual bool softDeletes() const;         // deleted_at

    // ---- attribute bag ----
    Model& set(const std::string& key, const Value& value);
    Value get(const std::string& key) const;
    std::string getString(const std::string& key) const;
    long long getInt(const std::string& key) const;
    bool has(const std::string& key) const;
    Model& removeAttribute(const std::string& key);
    const AttributeMap& attributes() const { return attributes_; }
    Model& fill(const AttributeMap& values);      // bulk bharo (dirty nahi hota)
    std::string toJson() const;
    bool isDirty() const { return !dirty_.empty(); }
    bool isNew() const;
    const std::set<std::string>& dirtyAttributes() const { return dirty_; }
    Model& markClean();
    Value id() const;

    // ---- persistence (Connection& chahiye) ----
    bool save(Connection& conn);                            // INSERT ya UPDATE
    bool find(Connection& conn, const Value& id);           // khud ko bharo
    std::vector<Model> all(Connection& conn);
    QueryBuilder query(Connection& conn);                   // soft-delete scope lagaya hua
    QueryBuilder where(Connection& conn, const std::string& column, const Value& value);
    QueryBuilder where(Connection& conn, const std::string& column, const std::string& op, const Value& value);
    std::vector<Model> fetch(QueryBuilder builder);
    std::optional<Model> fetchOne(QueryBuilder builder);
    bool remove(Connection& conn);                          // soft ya hard
    bool destroy(Connection& conn, const Value& id);
    long long count(Connection& conn);
    bool exists(Connection& conn);

    // ---- soft deletes ----
    bool restore(Connection& conn);
    bool trashed() const;
    Model& withTrashed();
    Model& onlyTrashed();
    Model& withoutTrashed();
    TrashScope trashScope() const { return scope_; }

    // ---- relations (this model ki row ke liye) ----
    std::vector<Model> hasMany(Connection& conn, const std::string& relatedTable,
                               const std::string& foreignKey, const std::string& localKey = "");
    std::optional<Model> hasOne(Connection& conn, const std::string& relatedTable,
                                const std::string& foreignKey, const std::string& localKey = "");
    std::optional<Model> belongsTo(Connection& conn, const std::string& relatedTable,
                                   const std::string& foreignKey, const std::string& ownerKey = "id");
    std::vector<Model> manyToMany(Connection& conn, const std::string& relatedTable,
                                  const std::string& pivotTable, const std::string& pivotForeignKey,
                                  const std::string& pivotRelatedKey, const std::string& relatedKey = "id");

    // ---- eager loading: many parents, EK query ----
    static std::vector<Model> loadHasMany(Connection& conn, const std::vector<Model>& parents,
                                          const std::string& relatedTable, const std::string& foreignKey,
                                          const std::string& localKey = "");
    static std::vector<Model> loadHasOne(Connection& conn, const std::vector<Model>& parents,
                                         const std::string& relatedTable, const std::string& foreignKey,
                                         const std::string& localKey = "");
    static std::vector<Model> loadBelongsTo(Connection& conn, const std::vector<Model>& children,
                                            const std::string& relatedTable, const std::string& foreignKey,
                                            const std::string& ownerKey = "id");
    static std::map<std::string, std::vector<Model>> groupBy(const std::vector<Model>& rows,
                                                             const std::string& column);

    // ---- helpers ----
    static std::vector<Model> hydrate(const ResultSet& rs, const std::string& tableName);
    static std::string nowString();

protected:
    std::string tableName_;
    AttributeMap attributes_;
    std::set<std::string> dirty_;
    TrashScope scope_ = TrashScope::Default;
};

}  // namespace nova

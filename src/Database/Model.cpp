#include <nova/Database/Model.hpp>

#include <ctime>
#include <utility>

namespace nova {
namespace {

// Identifiers (table/column naam) — sirf [A-Za-z0-9_] allowed, warna DbError
std::string ident(const std::string& name)
{
    if (name.empty()) {
        throw DbError("nova::Model: identifier khali hai", 0);
    }
    for (char ch : name) {
        const bool ok = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '_';
        if (!ok) {
            throw DbError("nova::Model: galat identifier '" + name + "'", 0);
        }
    }
    return name;
}

std::string jsonEscape(const std::string& text)
{
    std::string out;
    out.reserve(text.size() + 2);
    for (char ch : text) {
        switch (ch) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default: out += ch; break;
        }
    }
    return out;
}

std::string jsonValue(const Value& value)
{
    if (value.isNull()) {
        return "null";
    }
    if (value.isInt()) {
        return std::to_string(value.toInt());
    }
    if (value.isDouble()) {
        return value.toString();
    }
    if (value.isBlob()) {
        return "\"<blob " + std::to_string(value.toBlob().size()) + " bytes>\"";
    }
    return "\"" + jsonEscape(value.toText()) + "\"";
}

}  // namespace

// ------------------------------------------------------------
//  metadata
// ------------------------------------------------------------
Model::Model(std::string tableName) : tableName_(std::move(tableName)) {}

std::string Model::table() const { return tableName_; }
std::string Model::primaryKey() const { return "id"; }
bool Model::timestamps() const { return true; }
bool Model::softDeletes() const { return false; }

// ------------------------------------------------------------
//  attribute bag
// ------------------------------------------------------------
Model& Model::set(const std::string& key, const Value& value)
{
    attributes_[key] = value;
    dirty_.insert(key);
    return *this;
}

Value Model::get(const std::string& key) const
{
    const auto it = attributes_.find(key);
    return it == attributes_.end() ? Value() : it->second;
}

std::string Model::getString(const std::string& key) const { return get(key).toText(); }
long long Model::getInt(const std::string& key) const { return get(key).toInt(); }

bool Model::has(const std::string& key) const { return attributes_.find(key) != attributes_.end(); }

Model& Model::removeAttribute(const std::string& key)
{
    attributes_.erase(key);
    dirty_.erase(key);
    return *this;
}

Model& Model::fill(const AttributeMap& values)
{
    attributes_ = values;
    dirty_.clear();   // load/mass-assign = clean
    return *this;
}

Model& Model::markClean()
{
    dirty_.clear();
    return *this;
}

bool Model::isNew() const
{
    const Value pk = get(primaryKey());
    return pk.isNull();
}

Value Model::id() const { return get(primaryKey()); }

std::string Model::toJson() const
{
    std::string out = "{";
    bool first = true;
    for (const auto& kv : attributes_) {
        if (!first) {
            out += ",";
        }
        first = false;
        out += "\"" + jsonEscape(kv.first) + "\":" + jsonValue(kv.second);
    }
    out += "}";
    return out;
}

std::string Model::nowString()
{
    const std::time_t now = std::time(nullptr);
    std::tm parts{};
#if defined(_WIN32)
    gmtime_s(&parts, &now);
#else
    gmtime_r(&now, &parts);
#endif
    char buffer[32] = {0};
    std::strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M:%S", &parts);
    return std::string(buffer);
}

// ------------------------------------------------------------
//  persistence
// ------------------------------------------------------------
bool Model::save(Connection& conn)
{
    const std::string t = ident(table());
    const std::string pk = ident(primaryKey());
    const std::string now = nowString();

    if (isNew()) {
        if (timestamps()) {
            if (!has("created_at")) {
                set("created_at", now);
            }
            if (!has("updated_at")) {
                set("updated_at", now);
            }
        }
        QueryRow row;
        for (const auto& kv : attributes_) {
            if (kv.first == pk) {
                continue;
            }
            row.emplace_back(kv.first, kv.second);
        }
        if (row.empty()) {
            throw DbError("nova::Model: save() ke liye koi attribute nahi", 0);
        }
        const long long newId = conn.table(t).insert(row);
        attributes_[pk] = Value(newId);
        dirty_.clear();
        return true;
    }

    // UPDATE — sirf dirty columns (dirty khali ho to saare non-pk columns)
    std::set<std::string> keys = dirty_;
    if (timestamps()) {
        // attributes_ ko pehle se mat badlo — UPDATE fail hua to object jhoothi
        // timestamp claim karta. Value row me jaati hai, attribute baad me set hota hai.
        keys.insert("updated_at");
    }
    if (keys.empty()) {
        for (const auto& kv : attributes_) {
            if (kv.first != pk) {
                keys.insert(kv.first);
            }
        }
    }
    QueryRow row;
    for (const auto& key : keys) {
        if (key == pk) {
            continue;
        }
        if (timestamps() && key == "updated_at") {
            row.emplace_back(key, Value(now));
            continue;
        }
        const auto it = attributes_.find(key);
        if (it == attributes_.end()) {
            continue;
        }
        row.emplace_back(key, it->second);
    }
    if (row.empty()) {
        return false;
    }
    const long long affected = conn.table(t).where(pk, get(pk)).update(row);
    dirty_.clear();
    if (affected > 0 && timestamps()) {
        attributes_["updated_at"] = Value(now);
    }
    return affected > 0;
}

bool Model::find(Connection& conn, const Value& idValue)
{
    QueryBuilder qb = query(conn);
    qb.where(primaryKey(), idValue);
    const std::string t = table();
    std::vector<Model> rows = hydrate(qb.first(), t);
    if (rows.empty()) {
        return false;
    }
    const TrashScope keep = scope_;
    *this = rows.front();
    scope_ = keep;
    return true;
}

std::vector<Model> Model::all(Connection& conn)
{
    QueryBuilder qb = query(conn);
    return hydrate(qb.get(), table());
}

QueryBuilder Model::query(Connection& conn)
{
    QueryBuilder qb = conn.table(ident(table()));
    if (softDeletes()) {
        if (scope_ == TrashScope::Default) {
            qb.whereNull("deleted_at");
        } else if (scope_ == TrashScope::OnlyTrashed) {
            qb.whereNotNull("deleted_at");
        }
    }
    return qb;
}

QueryBuilder Model::where(Connection& conn, const std::string& column, const Value& value)
{
    QueryBuilder qb = query(conn);
    qb.where(column, value);
    return qb;
}

QueryBuilder Model::where(Connection& conn, const std::string& column, const std::string& op, const Value& value)
{
    QueryBuilder qb = query(conn);
    qb.where(column, op, value);
    return qb;
}

std::vector<Model> Model::fetch(QueryBuilder builder) { return hydrate(builder.get(), table()); }

std::optional<Model> Model::fetchOne(QueryBuilder builder)
{
    std::vector<Model> rows = hydrate(builder.first(), table());
    if (rows.empty()) {
        return std::nullopt;
    }
    return rows.front();
}

bool Model::remove(Connection& conn)
{
    if (isNew()) {
        return false;
    }
    const std::string t = ident(table());
    const std::string pk = ident(primaryKey());
    if (softDeletes()) {
        const std::string now = nowString();
        const long long affected = conn.table(t).where(pk, get(pk)).update(QueryRow{{"deleted_at", now}});
        attributes_["deleted_at"] = Value(now);
        dirty_.clear();
        return affected > 0;
    }
    const long long affected = conn.table(t).where(pk, get(pk)).remove();
    return affected > 0;
}

bool Model::destroy(Connection& conn, const Value& idValue)
{
    const std::string t = ident(table());
    const std::string pk = ident(primaryKey());
    if (softDeletes()) {
        return conn.table(t).where(pk, idValue).update(QueryRow{{"deleted_at", nowString()}}) > 0;
    }
    return conn.table(t).where(pk, idValue).remove() > 0;
}

long long Model::count(Connection& conn)
{
    QueryBuilder qb = query(conn);
    return qb.count();
}

bool Model::exists(Connection& conn)
{
    QueryBuilder qb = query(conn);
    return qb.exists();
}

// ------------------------------------------------------------
//  soft deletes
// ------------------------------------------------------------
bool Model::trashed() const
{
    const auto it = attributes_.find("deleted_at");
    return it != attributes_.end() && !it->second.isNull();
}

bool Model::restore(Connection& conn)
{
    if (isNew()) {
        return false;
    }
    const std::string t = ident(table());
    const std::string pk = ident(primaryKey());
    const long long affected = conn.table(t).where(pk, get(pk)).update(QueryRow{{"deleted_at", Value()}});
    if (affected > 0) {
        removeAttribute("deleted_at");
    }
    return affected > 0;
}

Model& Model::withTrashed()
{
    scope_ = TrashScope::WithTrashed;
    return *this;
}

Model& Model::onlyTrashed()
{
    scope_ = TrashScope::OnlyTrashed;
    return *this;
}

Model& Model::withoutTrashed()
{
    scope_ = TrashScope::Default;
    return *this;
}

// ------------------------------------------------------------
//  relations
// ------------------------------------------------------------
std::vector<Model> Model::hasMany(Connection& conn, const std::string& relatedTable,
                                  const std::string& foreignKey, const std::string& localKey)
{
    const std::string lk = localKey.empty() ? primaryKey() : localKey;
    const Value local = get(lk);
    if (local.isNull()) {
        return {};
    }
    QueryBuilder qb = conn.table(ident(relatedTable));
    qb.where(ident(foreignKey), local);
    return hydrate(qb.get(), relatedTable);
}

std::optional<Model> Model::hasOne(Connection& conn, const std::string& relatedTable,
                                   const std::string& foreignKey, const std::string& localKey)
{
    const std::string lk = localKey.empty() ? primaryKey() : localKey;
    const Value local = get(lk);
    if (local.isNull()) {
        return std::nullopt;
    }
    QueryBuilder qb = conn.table(ident(relatedTable));
    qb.where(ident(foreignKey), local).limit(1);
    std::vector<Model> rows = hydrate(qb.first(), relatedTable);
    if (rows.empty()) {
        return std::nullopt;
    }
    return rows.front();
}

std::optional<Model> Model::belongsTo(Connection& conn, const std::string& relatedTable,
                                      const std::string& foreignKey, const std::string& ownerKey)
{
    const Value fkValue = get(foreignKey);
    if (fkValue.isNull()) {
        return std::nullopt;
    }
    QueryBuilder qb = conn.table(ident(relatedTable));
    qb.where(ident(ownerKey), fkValue).limit(1);
    std::vector<Model> rows = hydrate(qb.first(), relatedTable);
    if (rows.empty()) {
        return std::nullopt;
    }
    return rows.front();
}

std::vector<Model> Model::manyToMany(Connection& conn, const std::string& relatedTable,
                                     const std::string& pivotTable, const std::string& pivotForeignKey,
                                     const std::string& pivotRelatedKey, const std::string& relatedKey)
{
    const Value local = get(primaryKey());
    if (local.isNull()) {
        return {};
    }
    const std::string sql = "SELECT r.* FROM " + ident(relatedTable) + " r INNER JOIN " + ident(pivotTable) +
                            " p ON p." + ident(pivotRelatedKey) + " = r." + ident(relatedKey) + " WHERE p." +
                            ident(pivotForeignKey) + " = ?";
    const ResultSet rs = conn.query(sql, {local});
    return hydrate(rs, relatedTable);
}

// ------------------------------------------------------------
//  eager loading — ek hi query, WHERE fk IN (...)
// ------------------------------------------------------------
std::vector<Model> Model::loadHasMany(Connection& conn, const std::vector<Model>& parents,
                                      const std::string& relatedTable, const std::string& foreignKey,
                                      const std::string& localKey)
{
    if (parents.empty()) {
        return {};
    }
    const std::string lk = localKey.empty() ? parents.front().primaryKey() : localKey;
    std::vector<Value> keys;
    keys.reserve(parents.size());
    for (const Model& parent : parents) {
        const Value key = parent.get(lk);
        if (!key.isNull()) {
            keys.push_back(key);
        }
    }
    if (keys.empty()) {
        return {};
    }
    QueryBuilder qb = conn.table(ident(relatedTable));
    qb.whereIn(ident(foreignKey), keys);
    return hydrate(qb.get(), relatedTable);
}

std::vector<Model> Model::loadHasOne(Connection& conn, const std::vector<Model>& parents,
                                     const std::string& relatedTable, const std::string& foreignKey,
                                     const std::string& localKey)
{
    // hasOne = "ek per parent": IN (...) query har related row laati hai,
    // isliye per foreign-key sirf pehli row rakho.
    std::vector<Model> all = loadHasMany(conn, parents, relatedTable, foreignKey, localKey);
    std::vector<Model> out;
    std::set<std::string> seen;
    out.reserve(all.size());
    for (Model& model : all) {
        const Value key = model.get(foreignKey);
        const std::string bucket = key.isNull() ? std::string("\x01null") : key.toString();
        if (seen.insert(bucket).second) {
            out.push_back(std::move(model));
        }
    }
    return out;
}

std::vector<Model> Model::loadBelongsTo(Connection& conn, const std::vector<Model>& children,
                                        const std::string& relatedTable, const std::string& foreignKey,
                                        const std::string& ownerKey)
{
    if (children.empty()) {
        return {};
    }
    std::vector<Value> keys;
    keys.reserve(children.size());
    for (const Model& child : children) {
        const Value key = child.get(foreignKey);
        if (!key.isNull()) {
            keys.push_back(key);
        }
    }
    if (keys.empty()) {
        return {};
    }
    QueryBuilder qb = conn.table(ident(relatedTable));
    qb.whereIn(ident(ownerKey), keys);
    return hydrate(qb.get(), relatedTable);
}

std::map<std::string, std::vector<Model>> Model::groupBy(const std::vector<Model>& rows,
                                                         const std::string& column)
{
    std::map<std::string, std::vector<Model>> grouped;
    for (const Model& row : rows) {
        grouped[row.get(column).toText()].push_back(row);
    }
    return grouped;
}

// ------------------------------------------------------------
//  hydration
// ------------------------------------------------------------
std::vector<Model> Model::hydrate(const ResultSet& rs, const std::string& tableName)
{
    std::vector<Model> out;
    const std::vector<std::string>& cols = rs.columnNames();
    out.reserve(rs.rowCount());
    for (std::size_t r = 0; r < rs.rowCount(); ++r) {
        Model model(tableName);
        const std::vector<Value>& values = rs.values(r);
        const std::size_t n = cols.size() < values.size() ? cols.size() : values.size();
        for (std::size_t c = 0; c < n; ++c) {
            model.set(cols[c], values[c]);
        }
        model.markClean();
        out.push_back(std::move(model));
    }
    return out;
}

}  // namespace nova

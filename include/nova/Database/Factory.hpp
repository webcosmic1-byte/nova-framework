#pragma once

// ============================================================
//  nova::Factory — ek table ke liye fake rows ka blueprint
//
//      nova::Factory users("users", 42);            // table + seed
//      users.define("name", [](nova::Faker& f) { return nova::Value(f.name()); })
//           .define("email", [](nova::Faker& f) { return nova::Value(f.email()); })
//           .define("age", 30)                      // static value
//           .count(3);
//
//      auto rows = users.make();                    // vector<QueryRow>
//      auto made = users.create(db);                // INSERT + "id" bharke rows wapas
//
//      // named variant + ek column override
//      users.state("admin", nova::QueryRow{{"role", "admin"}});
//      users.override("age", 50);
//      users.sequence("emp_no", 100, 5);            // 100, 105, 110, ...
//
//  Column value ya to plain `nova::Value` hai (har row me wahi) ya
//  `Generator` = `std::function<nova::Value(nova::Faker&)>` — har row ke liye
//  ek baar chalta hai. Jo column define hi nahi kiya wo row me nahi aata;
//  `override()` / `state()` se koi bhi extra column jod sakte ho (koi
//  whitelist nahi — table me column hai ya nahi, wo DB batayega).
//
//  Row me value ka order: define (file order) -> active state -> sequence ->
//  override. Baad wala pehle wale ko replace karta hai (position wahi rehti hai).
//
//  Seed: `Factory(table, seed)` ya `seed(n)` — Faker usi engine se banta hai,
//  isliye do baar `make()` karne par bilkul wahi rows milti hain (jab tak
//  koi naya call na ho). Sequence ka counter har `make()` call me 0 se shuru
//  hota hai.
// ============================================================

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include <nova/Database/Connection.hpp>
#include <nova/Database/DbError.hpp>
#include <nova/Database/Faker.hpp>
#include <nova/Database/QueryBuilder.hpp>
#include <nova/Database/Value.hpp>

namespace nova {

class Factory {
public:
    using Row = QueryRow;
    using Generator = std::function<Value(Faker&)>;

    explicit Factory(std::string table = std::string(), std::uint64_t seed = 0);

    // ---- table ----
    Factory& table(const std::string& name);
    const std::string& tableName() const { return table_; }
    // create() ke baad id is column me bharti hai (default "id")
    Factory& key(const std::string& column);
    const std::string& keyName() const { return key_; }

    // ---- definitions ----
    Factory& define(const std::string& column, const Value& value);
    Factory& define(const std::string& column, Generator generator);
    Factory& defineMany(const Row& values);

    // ---- kitne rows ----
    Factory& count(std::size_t rows);
    std::size_t count() const { return count_; }

    // ---- determinism ----
    Factory& seed(std::uint64_t value);
    Faker& faker() { return faker_; }
    const Faker& faker() const { return faker_; }

    // ---- overrides / states / sequence ----
    Factory& override(const std::string& column, const Value& value);
    Factory& override(const std::string& column, Generator generator);
    Factory& state(const std::string& name, const Row& overrides);
    Factory& useState(const std::string& name);       // "" = state hatao
    const std::string& activeState() const { return activeState_; }
    Factory& sequence(const std::string& column, long long start = 1, long long step = 1);
    Factory& clearOverrides();                        // overrides + active state + sequences
    Factory& reset();                                 // sab kuch (definitions bhi)

    // ---- banana (DB ke bina) ----
    Row makeOne();
    std::vector<Row> make();
    std::vector<Row> make(std::size_t rows);

    // ---- DB me daalna ----
    // Row insert hoti hai aur wapas usme id (keyName()) bhar di jaati hai.
    Row createOne(Connection& conn);
    Row createOne(Connection& conn, const std::string& table);
    std::vector<Row> create(Connection& conn);
    std::vector<Row> create(Connection& conn, const std::string& table);

    // define kiye hue columns (order me)
    std::vector<std::string> columns() const;
    bool defines(const std::string& column) const;

private:
    struct Slot {
        std::string column;
        Value value;
        Generator generator;
        bool isGenerator = false;
    };

    static void put(Row& row, const std::string& column, Value value);
    static const Value* find(const Row& row, const std::string& column);
    Row makeRow(std::size_t index);
    void insertRow(Connection& conn, const std::string& table, Row& row) const;

    std::string table_;
    std::string key_ = "id";
    std::size_t count_ = 1;
    Faker faker_;
    std::vector<Slot> definitions_;
    std::vector<Slot> overrides_;
    std::map<std::string, std::vector<Slot>> states_;
    std::string activeState_;
    struct Sequence {
        std::string column;
        long long start = 1;
        long long step = 1;
    };
    std::vector<Sequence> sequences_;
};

} // namespace nova

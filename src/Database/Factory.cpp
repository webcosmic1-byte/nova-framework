// ============================================================
//  Factory.cpp — nova::Factory ka implementation
//
//  Row ka order: define -> active state -> sequence -> override.
//  Generator har row ke liye ek baar chalta hai (Faker usi engine se).
// ============================================================

#include <nova/Database/Factory.hpp>

#include <algorithm>

namespace nova {

Factory::Factory(std::string table, std::uint64_t seed)
    : table_(std::move(table)), faker_(seed)
{
}

// ---- table --------------------------------------------------------------

Factory& Factory::table(const std::string& name)
{
    table_ = name;
    return *this;
}

Factory& Factory::key(const std::string& column)
{
    key_ = column;
    return *this;
}

// ---- definitions --------------------------------------------------------

Factory& Factory::define(const std::string& column, const Value& value)
{
    Slot slot;
    slot.column = column;
    slot.value = value;
    definitions_.push_back(std::move(slot));
    return *this;
}

Factory& Factory::define(const std::string& column, Generator generator)
{
    Slot slot;
    slot.column = column;
    slot.generator = std::move(generator);
    slot.isGenerator = true;
    definitions_.push_back(std::move(slot));
    return *this;
}

Factory& Factory::defineMany(const Row& values)
{
    for (const auto& item : values) {
        define(item.first, item.second);
    }
    return *this;
}

// ---- count / seed -------------------------------------------------------

Factory& Factory::count(std::size_t rows)
{
    count_ = rows;
    return *this;
}

Factory& Factory::seed(std::uint64_t value)
{
    faker_.seed(value);
    return *this;
}

// ---- overrides / states / sequence --------------------------------------

Factory& Factory::override(const std::string& column, const Value& value)
{
    Slot slot;
    slot.column = column;
    slot.value = value;
    overrides_.push_back(std::move(slot));
    return *this;
}

Factory& Factory::override(const std::string& column, Generator generator)
{
    Slot slot;
    slot.column = column;
    slot.generator = std::move(generator);
    slot.isGenerator = true;
    overrides_.push_back(std::move(slot));
    return *this;
}

Factory& Factory::state(const std::string& name, const Row& overrides)
{
    if (name.empty()) {
        throw DbError("Factory::state: state ka naam khaali nahi ho sakta");
    }
    std::vector<Slot>& slots = states_[name];
    for (const auto& item : overrides) {
        Slot slot;
        slot.column = item.first;
        slot.value = item.second;
        slots.push_back(std::move(slot));
    }
    return *this;
}

Factory& Factory::useState(const std::string& name)
{
    if (!name.empty() && states_.find(name) == states_.end()) {
        throw DbError("Factory::useState: state '" + name + "' define nahi hai");
    }
    activeState_ = name;
    return *this;
}

Factory& Factory::sequence(const std::string& column, long long start, long long step)
{
    Sequence seq;
    seq.column = column;
    seq.start = start;
    seq.step = step;
    sequences_.push_back(seq);
    return *this;
}

Factory& Factory::clearOverrides()
{
    overrides_.clear();
    sequences_.clear();
    activeState_.clear();
    return *this;
}

Factory& Factory::reset()
{
    definitions_.clear();
    states_.clear();
    clearOverrides();
    count_ = 1;
    return *this;
}

// ---- helpers ------------------------------------------------------------

void Factory::put(Row& row, const std::string& column, Value value)
{
    for (auto& item : row) {
        if (item.first == column) {
            item.second = std::move(value);
            return;
        }
    }
    row.emplace_back(column, std::move(value));
}

const Value* Factory::find(const Row& row, const std::string& column)
{
    for (const auto& item : row) {
        if (item.first == column) {
            return &item.second;
        }
    }
    return nullptr;
}

std::vector<std::string> Factory::columns() const
{
    std::vector<std::string> names;
    names.reserve(definitions_.size());
    for (const Slot& slot : definitions_) {
        names.push_back(slot.column);
    }
    return names;
}

bool Factory::defines(const std::string& column) const
{
    return std::any_of(definitions_.begin(), definitions_.end(),
                       [&column](const Slot& slot) { return slot.column == column; });
}

// ---- banana -------------------------------------------------------------

Factory::Row Factory::makeRow(std::size_t index)
{
    Row row;
    for (const Slot& slot : definitions_) {
        if (slot.isGenerator) {
            put(row, slot.column, slot.generator(faker_));
        } else {
            put(row, slot.column, slot.value);
        }
    }

    if (!activeState_.empty()) {
        auto state = states_.find(activeState_);
        if (state == states_.end()) {
            throw DbError("Factory::make: state '" + activeState_ + "' define nahi hai");
        }
        for (const Slot& slot : state->second) {
            if (slot.isGenerator) {
                put(row, slot.column, slot.generator(faker_));
            } else {
                put(row, slot.column, slot.value);
            }
        }
    }

    for (const Sequence& seq : sequences_) {
        put(row, seq.column, Value(seq.start + seq.step * static_cast<long long>(index)));
    }

    for (const Slot& slot : overrides_) {
        if (slot.isGenerator) {
            put(row, slot.column, slot.generator(faker_));
        } else {
            put(row, slot.column, slot.value);
        }
    }
    return row;
}

Factory::Row Factory::makeOne()
{
    return makeRow(0);
}

std::vector<Factory::Row> Factory::make()
{
    std::vector<Row> rows;
    rows.reserve(count_);
    for (std::size_t i = 0; i < count_; ++i) {
        rows.push_back(makeRow(i));
    }
    return rows;
}

std::vector<Factory::Row> Factory::make(std::size_t rows)
{
    const std::size_t saved = count_;
    count_ = rows;
    try {
        std::vector<Row> out = make();
        count_ = saved;
        return out;
    } catch (...) {
        count_ = saved;
        throw;
    }
}

// ---- DB me daalna -------------------------------------------------------

void Factory::insertRow(Connection& conn, const std::string& table, Row& row) const
{
    if (row.empty()) {
        throw DbError("Factory::create: row khaali hai (pehle define/override karo)");
    }
    const long long id = conn.table(table).insert(row);
    if (find(row, key_) == nullptr) {
        row.emplace_back(key_, Value(id));
    }
}

Factory::Row Factory::createOne(Connection& conn, const std::string& table)
{
    const std::string target = table.empty() ? table_ : table;
    if (target.empty()) {
        throw DbError("Factory::createOne: table ka naam khaali hai");
    }
    Row row = makeOne();
    insertRow(conn, target, row);
    return row;
}

Factory::Row Factory::createOne(Connection& conn)
{
    return createOne(conn, std::string());
}

std::vector<Factory::Row> Factory::create(Connection& conn, const std::string& table)
{
    const std::string target = table.empty() ? table_ : table;
    if (target.empty()) {
        throw DbError("Factory::create: table ka naam khaali hai");
    }
    std::vector<Row> rows = make();
    for (Row& row : rows) {
        insertRow(conn, target, row);
    }
    return rows;
}

std::vector<Factory::Row> Factory::create(Connection& conn)
{
    return create(conn, std::string());
}

} // namespace nova

// ============================================================
//  Seeder.cpp — nova::Seeder + nova::SeederRunner ka implementation
//
//  Registration order hi chalne ka order hai. Nested `call()` stack se
//  loop pakda jaata hai. Koi bhi throw -> SeederError (naam ke saath),
//  aur uske baad ke seeders nahi chalte.
// ============================================================

#include <nova/Database/Seeder.hpp>

#include <algorithm>

namespace nova {

// ---- Seeder -------------------------------------------------------------

void Seeder::run(Connection& conn)
{
    if (!fn_) {
        throw SeederError(name_.empty() ? std::string("(benaam)") : name_,
                          "koi callback set nahi hai (onRun() do ya run() override karo)");
    }
    fn_(conn);
}

// ---- SeederRunner -------------------------------------------------------

SeederRunner& SeederRunner::add(Seeder seeder)
{
    seeders_.push_back(std::make_unique<Seeder>(std::move(seeder)));
    return *this;
}

SeederRunner& SeederRunner::add(const std::string& name, Seeder::Fn fn)
{
    seeders_.push_back(std::make_unique<Seeder>(name, std::move(fn)));
    return *this;
}

SeederRunner& SeederRunner::add(const std::string& name, NestedFn fn)
{
    SeederRunner* self = this;
    return add(name, Seeder::Fn([self, fn](Connection& conn) { fn(conn, *self); }));
}

SeederRunner& SeederRunner::add(std::unique_ptr<Seeder> seeder)
{
    if (!seeder) {
        throw DbError("SeederRunner::add: seeder nullptr hai");
    }
    seeders_.push_back(std::move(seeder));
    return *this;
}

SeederRunner& SeederRunner::addShared(std::shared_ptr<Seeder> seeder)
{
    if (!seeder) {
        throw DbError("SeederRunner::addShared: seeder nullptr hai");
    }
    // shared_ptr ka apna copy nahi chahiye — wrapper unique_ptr me hi rakho
    struct SharedSeeder : Seeder {
        explicit SharedSeeder(std::shared_ptr<Seeder> inner) : Seeder(inner->name()), inner_(std::move(inner)) {}
        void run(Connection& conn) override { inner_->run(conn); }
        std::shared_ptr<Seeder> inner_;
    };
    seeders_.push_back(std::make_unique<SharedSeeder>(std::move(seeder)));
    return *this;
}

std::vector<std::string> SeederRunner::list() const
{
    std::vector<std::string> names;
    names.reserve(seeders_.size());
    for (const auto& seeder : seeders_) {
        names.push_back(seeder->name());
    }
    return names;
}

bool SeederRunner::has(const std::string& name) const
{
    return indexOf(name) != std::string::npos;
}

std::size_t SeederRunner::indexOf(const std::string& name) const
{
    for (std::size_t i = 0; i < seeders_.size(); ++i) {
        if (seeders_[i]->name() == name) {
            return i;
        }
    }
    return std::string::npos;
}

void SeederRunner::clear()
{
    seeders_.clear();
    ran_.clear();
    failedName_.clear();
    stack_.clear();
}

void SeederRunner::requireConnection() const
{
    if (conn_ == nullptr) {
        throw DbError("SeederRunner: connection set nahi hai (connection(db) ya run(db) use karo)");
    }
}

void SeederRunner::run()
{
    requireConnection();
    run(*conn_);
}

void SeederRunner::run(Connection& conn)
{
    ran_.clear();
    failedName_.clear();
    for (const auto& seeder : seeders_) {
        runOne(seeder->name(), conn);
    }
}

void SeederRunner::run(const std::string& name)
{
    requireConnection();
    run(name, *conn_);
}

void SeederRunner::run(const std::string& name, Connection& conn)
{
    runOne(name, conn);
}

void SeederRunner::call(const std::string& name, Connection& conn)
{
    runOne(name, conn);
}

void SeederRunner::call(const std::string& name)
{
    requireConnection();
    runOne(name, *conn_);
}

void SeederRunner::runOne(const std::string& name, Connection& conn)
{
    const std::size_t index = indexOf(name);
    if (index == std::string::npos) {
        failedName_ = name;
        throw SeederError(name, "ye seeder register nahi hai");
    }
    if (std::find(stack_.begin(), stack_.end(), name) != stack_.end()) {
        failedName_ = name;
        throw SeederError(name, "apne aap ko call kar raha hai (nested loop)");
    }

    // RAII guard: har exit path par stack_ se naam hat jaaye — std::exception
    // ke bahar wala throw (int, custom type...) bhi.
    struct StackGuard {
        std::vector<std::string>& stack;
        ~StackGuard() { stack.pop_back(); }
    };

    stack_.push_back(name);
    {
        StackGuard guard{stack_};
        try {
            seeders_[index]->run(conn);
        } catch (const SeederError&) {
            throw;   // andar wale seeder ka naam hi rahe
        } catch (const std::exception& error) {
            failedName_ = name;
            throw SeederError(name, error.what());
        }
    }
    ran_.push_back(name);
}

} // namespace nova

// ============================================================
//  FactoryTest — nova::Faker + nova::Factory
//
//  Faker: seed -> wahi sequence, word/sentence/name/email/phone/date/uuid,
//  integer/decimal range, pick, boolean/chance.
//  Factory: define (static + generator), defineMany, count, make/make(n),
//  makeOne, override, state/useState, sequence, create/createOne (sqlite
//  :memory: par asli INSERT + id wapas), extra columns, seed determinism,
//  unknown state / khaali table par error.
// ============================================================

#include <nova/Database.hpp>
#include <nova/Test.hpp>

#include <string>
#include <vector>

namespace {

nova::Connection makeDb()
{
    nova::Connection db;
    db.open(":memory:");
    nova::Schema::create(db, "users", [](nova::Table& t) {
        t.increments();
        t.string("name", 100);
        t.string("email", 150);
        t.integer("age").defaultTo(18);
        t.boolean("active").defaultTo(true);
        t.string("role").defaultTo("user");
        t.string("note").nullable();
    });
    nova::Schema::create(db, "emp", [](nova::Table& t) {
        t.increments();
        t.string("name", 100);
        t.integer("emp_no");
    });
    return db;
}

const nova::Value* valueOf(const nova::QueryRow& row, const std::string& column)
{
    for (const auto& item : row) {
        if (item.first == column) {
            return &item.second;
        }
    }
    return nullptr;
}

std::string textOf(const nova::QueryRow& row, const std::string& column)
{
    const nova::Value* value = valueOf(row, column);
    return value == nullptr ? std::string("<none>") : value->toText();
}

// user factory — wahi jo docs me hai
nova::Factory userFactory(std::uint64_t seed = 42)
{
    nova::Factory factory("users", seed);
    factory.define("name", [](nova::Faker& f) { return nova::Value(f.name()); })
            .define("email", [](nova::Faker& f) { return nova::Value(f.email()); })
            .define("age", [](nova::Faker& f) { return nova::Value(f.integer(18, 60)); });
    return factory;
}

}  // namespace

NOVA_TEST_MAIN("nova::Faker")
{
    // ---------- seed -> deterministic ----------
    nova::Faker a(7);
    nova::Faker b(7);
    NOVA_CHECK_STR_EQ(a.word(), b.word());
    NOVA_CHECK_STR_EQ(a.name(), b.name());
    NOVA_CHECK_STR_EQ(a.email(), b.email());
    NOVA_CHECK_STR_EQ(a.sentence(5), b.sentence(5));
    NOVA_CHECK_STR_EQ(a.uuid(), b.uuid());

    nova::Faker c(7);
    c.seed(7);
    NOVA_CHECK_STR_EQ(c.word(), nova::Faker(7).word());

    // alag seed -> (practically) alag sequence
    nova::Faker d(99);
    nova::Faker e(12345);
    NOVA_CHECK_TRUE(d.name() != e.name() || d.email() != e.email());

    // ---------- word / words / sentence / paragraph ----------
    nova::Faker f(1);
    const std::string word = f.word();
    NOVA_CHECK_FALSE(word.empty());
    const std::vector<std::string> pool = nova::Faker::wordPool();
    bool found = false;
    for (const std::string& w : pool) {
        if (w == word) {
            found = true;
        }
    }
    NOVA_CHECK_TRUE(found);

    const std::string three = f.words(3);
    NOVA_CHECK_EQ(three.size() > 0, true);
    std::size_t spaces = 0;
    for (char ch : three) {
        if (ch == ' ') {
            ++spaces;
        }
    }
    NOVA_CHECK_EQ(spaces, static_cast<std::size_t>(2));

    const std::string sentence = f.sentence(5);
    NOVA_CHECK_TRUE(sentence.size() > 2);
    NOVA_CHECK_STR_EQ(sentence.substr(sentence.size() - 1), ".");
    NOVA_CHECK_TRUE(sentence[0] >= 'A' && sentence[0] <= 'Z');
    NOVA_CHECK_STR_EQ(f.sentence(0).substr(f.sentence(0).size() - 1), ".");

    const std::string para = f.paragraph(3);
    std::size_t dots = 0;
    for (char ch : para) {
        if (ch == '.') {
            ++dots;
        }
    }
    NOVA_CHECK_EQ(dots, static_cast<std::size_t>(3));

    // ---------- names / email / phone / digits ----------
    const std::string first = f.firstName();
    const std::string last = f.lastName();
    NOVA_CHECK_FALSE(first.empty());
    NOVA_CHECK_FALSE(last.empty());
    const std::string full = f.name();
    NOVA_CHECK_TRUE(full.find(' ') != std::string::npos);

    const std::string mail = f.email();
    NOVA_CHECK_TRUE(mail.find('@') != std::string::npos);
    NOVA_CHECK_STR_EQ(mail.substr(mail.size() - 12), "@example.com");
    NOVA_CHECK_TRUE(mail.find(' ') == std::string::npos);

    const std::string username = f.username();
    NOVA_CHECK_TRUE(username.find('.') != std::string::npos);
    NOVA_CHECK_TRUE(username.find(' ') == std::string::npos);

    const std::string phone = f.phone();
    NOVA_CHECK_STR_EQ(phone.substr(0, 4), "+91-");
    NOVA_CHECK_EQ(phone.size(), static_cast<std::size_t>(14));
    NOVA_CHECK_TRUE(phone[4] == '7' || phone[4] == '8' || phone[4] == '9');

    const std::string digits = f.digits(6);
    NOVA_CHECK_EQ(digits.size(), static_cast<std::size_t>(6));
    bool allDigits = true;
    for (char ch : digits) {
        if (ch < '0' || ch > '9') {
            allDigits = false;
        }
    }
    NOVA_CHECK_TRUE(allDigits);

    // ---------- numbers ----------
    nova::Faker g(5);
    for (int i = 0; i < 40; ++i) {
        const long long v = g.integer(18, 60);
        NOVA_CHECK_TRUE(v >= 18 && v <= 60);
    }
    // ulta range bhi chal jaata hai
    for (int i = 0; i < 10; ++i) {
        const long long v = g.integer(60, 18);
        NOVA_CHECK_TRUE(v >= 18 && v <= 60);
    }
    NOVA_CHECK_EQ(g.integer(7, 7), 7LL);
    NOVA_CHECK_EQ(g.integer(-5, -5), -5LL);

    for (int i = 0; i < 40; ++i) {
        const double v = g.decimal(10.0, 20.0, 2);
        NOVA_CHECK_TRUE(v >= 10.0 && v <= 20.0);
        const double scaled = v * 100.0;
        NOVA_CHECK_NEAR(scaled, static_cast<double>(static_cast<long long>(scaled + 0.5)), 1e-6);
    }
    NOVA_CHECK_NEAR(g.decimal(5.0, 5.0, 2), 5.0, 1e-9);
    NOVA_CHECK_TRUE(g.decimal(1.0, 2.0, 0) >= 1.0);

    // boolean / chance
    int trues = 0;
    for (int i = 0; i < 60; ++i) {
        if (g.boolean()) {
            ++trues;
        }
    }
    NOVA_CHECK_TRUE(trues > 0 && trues < 60);
    NOVA_CHECK_FALSE(g.chance(0.0));
    NOVA_CHECK_TRUE(g.chance(1.0));

    // ---------- pick ----------
    const std::vector<std::string> colors = {"laal", "hara", "neela"};
    for (int i = 0; i < 20; ++i) {
        const std::string picked = g.pick(colors);
        NOVA_CHECK_TRUE(picked == "laal" || picked == "hara" || picked == "neela");
    }
    std::vector<int> nums = {1, 2, 3, 4};
    const int one = g.pick(nums);
    NOVA_CHECK_TRUE(one >= 1 && one <= 4);

    const std::vector<std::string> empty;
    bool threw = false;
    try {
        g.pick(empty);
    } catch (const nova::DbError&) {
        threw = true;
    }
    NOVA_CHECK_TRUE(threw);

    // ---------- date / dateTime / uuid ----------
    const std::string date = g.date(30);
    NOVA_CHECK_EQ(date.size(), static_cast<std::size_t>(10));
    NOVA_CHECK_STR_EQ(date.substr(4, 1), "-");
    NOVA_CHECK_STR_EQ(date.substr(7, 1), "-");
    const std::string today = g.date(0);
    NOVA_CHECK_EQ(today.size(), static_cast<std::size_t>(10));

    const std::string stamp = g.dateTime(30);
    NOVA_CHECK_EQ(stamp.size(), static_cast<std::size_t>(19));
    NOVA_CHECK_STR_EQ(stamp.substr(10, 1), " ");
    NOVA_CHECK_STR_EQ(stamp.substr(13, 1), ":");

    const std::string uuid = g.uuid();
    NOVA_CHECK_EQ(uuid.size(), static_cast<std::size_t>(36));
    NOVA_CHECK_STR_EQ(uuid.substr(8, 1), "-");
    NOVA_CHECK_STR_EQ(uuid.substr(13, 1), "-");
    NOVA_CHECK_STR_EQ(uuid.substr(23, 1), "-");
    NOVA_CHECK_TRUE(nova::Uuid::isValid(uuid));
    NOVA_CHECK_TRUE(g.uuid() != uuid);
}

    // ---------- Factory ----------
    {
    // ---------- define: static + generator ----------
    nova::Factory factory = userFactory(42);
    NOVA_CHECK_STR_EQ(factory.tableName(), "users");
    NOVA_CHECK_STR_EQ(factory.keyName(), "id");
    NOVA_CHECK_EQ(factory.count(), static_cast<std::size_t>(1));
    NOVA_CHECK_TRUE(factory.defines("name"));
    NOVA_CHECK_TRUE(factory.defines("email"));
    NOVA_CHECK_FALSE(factory.defines("role"));

    const std::vector<std::string> columns = factory.columns();
    NOVA_CHECK_EQ(columns.size(), static_cast<std::size_t>(3));
    NOVA_CHECK_STR_EQ(columns[0], "name");
    NOVA_CHECK_STR_EQ(columns[2], "age");

    // defineMany (static values)
    factory.defineMany(nova::QueryRow{{"role", "user"}, {"active", 1}});
    NOVA_CHECK_TRUE(factory.defines("role"));
    NOVA_CHECK_EQ(factory.columns().size(), static_cast<std::size_t>(5));

    // ---------- makeOne / make ----------
    const nova::QueryRow one = factory.makeOne();
    NOVA_CHECK_EQ(one.size(), static_cast<std::size_t>(5));
    NOVA_CHECK_TRUE(textOf(one, "name").find(' ') != std::string::npos);
    NOVA_CHECK_TRUE(textOf(one, "email").find('@') != std::string::npos);
    NOVA_CHECK_STR_EQ(textOf(one, "role"), "user");
    NOVA_CHECK_STR_EQ(one[0].first, "name");   // define ka order
    const nova::Value* age = valueOf(one, "age");
    NOVA_CHECK_TRUE(age != nullptr);
    NOVA_CHECK_TRUE(age != nullptr && age->toInt() >= 18 && age->toInt() <= 60);

    factory.count(4);
    NOVA_CHECK_EQ(factory.count(), static_cast<std::size_t>(4));
    const std::vector<nova::QueryRow> rows = factory.make();
    NOVA_CHECK_EQ(rows.size(), static_cast<std::size_t>(4));
    NOVA_CHECK_TRUE(textOf(rows[0], "name") != textOf(rows[1], "name"));
    NOVA_CHECK_TRUE(textOf(rows[0], "email") != textOf(rows[1], "email"));
    for (const nova::QueryRow& row : rows) {
        NOVA_CHECK_EQ(row.size(), static_cast<std::size_t>(5));
        NOVA_CHECK_TRUE(valueOf(row, "age") != nullptr);
    }
    NOVA_CHECK_EQ(factory.count(), static_cast<std::size_t>(4));   // make() count nahi badalta

    // make(n) — count ko chhodta nahi
    const std::vector<nova::QueryRow> two = factory.make(2);
    NOVA_CHECK_EQ(two.size(), static_cast<std::size_t>(2));
    NOVA_CHECK_EQ(factory.count(), static_cast<std::size_t>(4));

    // ---------- seed -> wahi rows ----------
    nova::Factory s1 = userFactory(2024);
    nova::Factory s2 = userFactory(2024);
    s1.count(3);
    s2.count(3);
    const std::vector<nova::QueryRow> r1 = s1.make();
    const std::vector<nova::QueryRow> r2 = s2.make();
    NOVA_CHECK_EQ(r1.size(), r2.size());
    for (std::size_t i = 0; i < r1.size(); ++i) {
        NOVA_CHECK_STR_EQ(textOf(r1[i], "name"), textOf(r2[i], "name"));
        NOVA_CHECK_STR_EQ(textOf(r1[i], "email"), textOf(r2[i], "email"));
        NOVA_CHECK_EQ(valueOf(r1[i], "age")->toInt(), valueOf(r2[i], "age")->toInt());
    }
    // seed() badalne par sequence badal jaata hai
    s2.seed(999);
    const std::vector<nova::QueryRow> r3 = s2.make();
    bool differs = false;
    for (std::size_t i = 0; i < r3.size(); ++i) {
        if (textOf(r3[i], "name") != textOf(r1[i], "name")) {
            differs = true;
        }
    }
    NOVA_CHECK_TRUE(differs);

    // ---------- override ----------
    nova::Factory ov("users", 1);
    ov.define("name", "Ram").define("age", 30).define("role", "user");
    ov.override("age", 55);
    ov.override("city", "Jaipur");           // extra column — koi whitelist nahi
    const nova::QueryRow o = ov.makeOne();
    NOVA_CHECK_STR_EQ(textOf(o, "name"), "Ram");
    NOVA_CHECK_EQ(valueOf(o, "age")->toInt(), 55LL);
    NOVA_CHECK_STR_EQ(textOf(o, "city"), "Jaipur");
    NOVA_CHECK_EQ(o.size(), static_cast<std::size_t>(4));   // replace hua, add nahi
    NOVA_CHECK_STR_EQ(o[1].first, std::string("age"));      // position wahi

    // generator override — per row chalta hai
    nova::Factory gov("users", 3);
    gov.define("age", 1);
    gov.override("age", [](nova::Faker& f) { return nova::Value(f.integer(40, 45)); });
    gov.count(5);
    for (const nova::QueryRow& row : gov.make()) {
        const long long v = valueOf(row, "age")->toInt();
        NOVA_CHECK_TRUE(v >= 40 && v <= 45);
    }

    // ---------- state ----------
    nova::Factory st("users", 11);
    st.define("name", [](nova::Faker& f) { return nova::Value(f.name()); })
            .define("role", "user")
            .define("active", 1);
    st.state("admin", nova::QueryRow{{"role", "admin"}});
    st.state("banned", nova::QueryRow{{"role", "banned"}, {"active", 0}});
    NOVA_CHECK_STR_EQ(st.activeState(), "");
    NOVA_CHECK_STR_EQ(textOf(st.makeOne(), "role"), "user");

    st.useState("admin");
    NOVA_CHECK_STR_EQ(st.activeState(), "admin");
    const nova::QueryRow admin = st.makeOne();
    NOVA_CHECK_STR_EQ(textOf(admin, "role"), "admin");
    NOVA_CHECK_EQ(valueOf(admin, "active")->toInt(), 1LL);
    NOVA_CHECK_TRUE(textOf(admin, "name").find(' ') != std::string::npos);   // baaki define se

    st.useState("banned");
    const nova::QueryRow banned = st.makeOne();
    NOVA_CHECK_STR_EQ(textOf(banned, "role"), "banned");
    NOVA_CHECK_EQ(valueOf(banned, "active")->toInt(), 0LL);

    // override state se bhi jeetta hai
    st.override("role", "root");
    NOVA_CHECK_STR_EQ(textOf(st.makeOne(), "role"), "root");
    st.clearOverrides();
    NOVA_CHECK_STR_EQ(st.activeState(), "");
    NOVA_CHECK_STR_EQ(textOf(st.makeOne(), "role"), "user");

    // unknown state
    bool threw = false;
    try {
        st.useState("nope");
    } catch (const nova::DbError&) {
        threw = true;
    }
    NOVA_CHECK_TRUE(threw);

    // ---------- sequence ----------
    nova::Factory seq("emp", 5);
    seq.define("name", [](nova::Faker& f) { return nova::Value(f.name()); })
            .sequence("emp_no", 100, 5)
            .count(4);
    const std::vector<nova::QueryRow> emps = seq.make();
    NOVA_CHECK_EQ(emps.size(), static_cast<std::size_t>(4));
    NOVA_CHECK_EQ(valueOf(emps[0], "emp_no")->toInt(), 100LL);
    NOVA_CHECK_EQ(valueOf(emps[1], "emp_no")->toInt(), 105LL);
    NOVA_CHECK_EQ(valueOf(emps[2], "emp_no")->toInt(), 110LL);
    NOVA_CHECK_EQ(valueOf(emps[3], "emp_no")->toInt(), 115LL);
    // dobara make() -> counter phir 0 se
    NOVA_CHECK_EQ(valueOf(seq.makeOne(), "emp_no")->toInt(), 100LL);
    // sequence ek naya column bhi jod deta hai
    NOVA_CHECK_EQ(seq.makeOne().size(), static_cast<std::size_t>(2));

    // override sequence ko haraata hai
    seq.override("emp_no", 777);
    NOVA_CHECK_EQ(valueOf(seq.makeOne(), "emp_no")->toInt(), 777LL);

    // ---------- reset ----------
    nova::Factory rs = userFactory(4);
    rs.override("age", 9).reset();
    NOVA_CHECK_EQ(rs.columns().size(), static_cast<std::size_t>(0));
    NOVA_CHECK_EQ(rs.count(), static_cast<std::size_t>(1));
    NOVA_CHECK_TRUE(rs.makeOne().empty());

    // ---------- create (asli sqlite) ----------
    nova::Connection db = makeDb();
    nova::Factory dbFactory = userFactory(42);
    dbFactory.count(3);
    const std::vector<nova::QueryRow> made = dbFactory.create(db);
    NOVA_CHECK_EQ(made.size(), static_cast<std::size_t>(3));
    for (std::size_t i = 0; i < made.size(); ++i) {
        const nova::Value* id = valueOf(made[i], "id");
        NOVA_CHECK_TRUE(id != nullptr);
        NOVA_CHECK_EQ(id == nullptr ? 0LL : id->toInt(), static_cast<long long>(i) + 1);
    }
    NOVA_CHECK_EQ(db.table("users").count(), 3LL);

    const nova::ResultSet all = db.table("users").orderBy("id").get();
    NOVA_CHECK_EQ(all.rowCount(), static_cast<std::size_t>(3));
    NOVA_CHECK_STR_EQ(all.row(0).getString("name"), textOf(made[0], "name"));
    NOVA_CHECK_STR_EQ(all.row(2).getString("email"), textOf(made[2], "email"));
    NOVA_CHECK_EQ(all.row(1).getInt("age"), valueOf(made[1], "age")->toInt());

    // createOne
    const nova::QueryRow single = dbFactory.createOne(db);
    NOVA_CHECK_TRUE(valueOf(single, "id") != nullptr);
    NOVA_CHECK_EQ(valueOf(single, "id")->toInt(), 4LL);
    NOVA_CHECK_EQ(db.table("users").count(), 4LL);

    // table naam override — doosri table me daalo
    nova::Factory empFactory("emp", 8);
    empFactory.define("name", "Sita").sequence("emp_no", 1, 1).count(2);
    const std::vector<nova::QueryRow> empsInDb = empFactory.create(db, "emp");
    NOVA_CHECK_EQ(empsInDb.size(), static_cast<std::size_t>(2));
    NOVA_CHECK_EQ(db.table("emp").count(), 2LL);
    NOVA_CHECK_EQ(db.table("emp").where("emp_no", 2LL).count(), 1LL);

    // state + create ek saath
    nova::Factory adminFactory = userFactory(77);
    adminFactory.state("admin", nova::QueryRow{{"role", "admin"}}).useState("admin").count(2);
    const std::vector<nova::QueryRow> admins = adminFactory.create(db);
    NOVA_CHECK_EQ(admins.size(), static_cast<std::size_t>(2));
    NOVA_CHECK_EQ(db.table("users").where("role", "admin").count(), 2LL);

    // ---------- errors ----------
    nova::Factory nameless;
    bool createThrew = false;
    try {
        nameless.define("a", 1).create(db);
    } catch (const nova::DbError&) {
        createThrew = true;
    }
    NOVA_CHECK_TRUE(createThrew);

    nova::Factory emptyRow("users", 1);
    bool emptyThrew = false;
    try {
        emptyRow.create(db);
    } catch (const nova::DbError&) {
        emptyThrew = true;
    }
    NOVA_CHECK_TRUE(emptyThrew);

    // galat column -> DB error (factory khud validate nahi karta)
    nova::Factory bad("users", 1);
    bad.define("nope", 1);
    bool dbThrew = false;
    try {
        bad.create(db);
    } catch (const nova::DbError&) {
        dbThrew = true;
    }
    NOVA_CHECK_TRUE(dbThrew);

    // khaali state ka naam
    bool stateThrew = false;
    try {
        bad.state("", nova::QueryRow{{"a", 1}});
    } catch (const nova::DbError&) {
        stateThrew = true;
    }
    NOVA_CHECK_TRUE(stateThrew);
}
NOVA_TEST_END()

# Database core (SQLite)

Nova ka database ka pehla hissa: **connection + SQLite driver + prepared statements +
transactions + query logging**. Query builder, migrations aur ORM aage ke rounds me
aate hain.

Ek hi include:

```cpp
#include <nova/Database.hpp>
```

---

## 1. Connection kholna

```cpp
nova::Connection db;
db.open(":memory:");              // RAM ka temporary database (tests ke liye best)
// db.open("app.db");             // file database — band karne par bhi data rehta hai
// db.openSqlite("app.db");       // wahi cheez, saaf naam

db.isOpen();                      // true
db.driverName();                  // "sqlite"
db.close();
```

| Method | Kya karta hai |
|---|---|
| `open(path)` | default driver (SQLite) se kholta hai, `":memory:"` bhi chalta hai |
| `openSqlite(path)` | `open()` ka alias |
| `openDriver(name, dsn)` | naam se driver (`"sqlite"`); baaki naam par `DbError` |
| `close()` / `isOpen()` | band karna / check |
| `driverName()` / `driver()` | kaunsa driver laga hai |

Band connection par koi bhi SQL chalane se `nova::DbError` aata hai
("connection is not open").

## 2. exec aur query

```cpp
db.exec("CREATE TABLE users (id INTEGER PRIMARY KEY, name TEXT, age INTEGER)");

db.query("INSERT INTO users (name, age) VALUES (?, ?)", {"Ram", 30});
db.lastInsertId();                       // 1
db.changes();                            // 1  (last DML ne kitni rows badli)

auto rs = db.query("SELECT id, name, age FROM users WHERE age > ? ORDER BY age", {18});
rs.rowCount();                           // 2
rs.columnCount();                        // 3
rs.columnNames();                        // {"id", "name", "age"}
rs.columnName(1);                        // "name"
rs.columnIndex("age");                   // 2   (-1 = nahi mila)
rs.hasColumn("name");                    // true
```

`exec(sql)` result nahi deta (CREATE / INSERT / UPDATE / DELETE / PRAGMA...).
`query(sql, params)` ek `ResultSet` deta hai. Params optional hain.

### ResultSet se row nikalna

```cpp
rs.row(0).getInt("id");          // naam se
rs.row(0).getString(1);          // index se (0-based)
rs[1].getDouble("score");        // operator[] bhi row deta hai
rs.row(0).isNull("name");
rs.row(0).size();                // columns ki ginti
```

| Row ka method | Milta hai |
|---|---|
| `getInt(column)` | `long long` (NULL -> 0, text "42" -> 42) |
| `getDouble(column)` | `double` |
| `getString(column)` | `std::string` |
| `isNull(column)` | `bool` |
| `get(column)` | `const nova::Value&` |

`column` index (0-based) ya naam (string) ho sakta hai. Galat index / anjaan naam ->
`nova::DbError`. `Row` ek halka view hai — jab tak use kar rahe ho `ResultSet` jeena
chahiye.

## 3. Values

```cpp
nova::Value v1 = nullptr;                  // NULL
nova::Value v2 = 42;                       // int
nova::Value v3 = 3.5;                      // double
nova::Value v4 = "Ram";                    // text
nova::Value v5 = std::vector<unsigned char>{1, 2, 3};   // blob

v2.type();        // Value::Type::Int
v2.toInt();       // 42
v2.isNull();      // false
v2.toString();    // "42"     (log ke liye; NULL -> "NULL", text -> 'Ram')
```

Types: `Null`, `Int`, `Double`, `Text`, `Blob`.

## 4. Prepared statements (? binding)

Value ko SQL me jodna **mana hai** — hamesha `?` me bind karo:

```cpp
auto insert = db.prepare("INSERT INTO users (name, age) VALUES (?, ?)");
insert.bind(1, "Ram").bind(2, 30);       // 1-based index, chaining chalti hai
insert.execute();                        // affected rows -> 1

// wahi statement dobara (execute() ne khud reset kar diya)
insert.bind(1, "Sita").bind(2, 25);
insert.execute();

// loop me ek hi statement
for (const auto& row : data) {
    insert.bind(1, row.name).bind(2, row.age);
    insert.execute();
}

auto select = db.prepare("SELECT name, age FROM users WHERE age >= ? ORDER BY age");
select.parameterCount();                 // 1
select.columnNames();                    // {"name", "age"}
auto rs = select.query({18});            // params saath me

// row-by-row padhna (bade result ke liye)
select.reset();
select.bind(1, 18);
while (select.step()) {
    select.getString(0);                 // current row
    select.getInt(1);
}
```

| Method | Kya karta hai |
|---|---|
| `bind(index, value)` | `?` par value (1-based); galat index -> `DbError` |
| `bindAll({...})` | ek saath saare params |
| `execute()` | DML chalao, affected rows lauta do |
| `query(params)` | SELECT chalao, `ResultSet` lauta do |
| `step()` | ek-ek row (manual iteration) |
| `value/getString/getInt/getDouble/isNull(col)` | `step()` ke baad current row |
| `reset()` | shuru me wapas + bindings saaf |
| `parameterCount()` / `columnCount()` / `columnNames()` | statement ki jankari |

**Injection safe:** `?` me di hui value hamesha data hi rehti hai, SQL ka hissa nahi
banti:

```cpp
const std::string evil = "x'); DROP TABLE t; --";
db.query("INSERT INTO t (name) VALUES (?)", {evil});
// t me literally "x'); DROP TABLE t; --" pada hai, table zinda hai
```

(Tests me yahi check kiya gaya hai — `tests/Database/DatabaseTest.cpp`.)

## 5. Transactions

```cpp
db.begin();
db.query("INSERT INTO users (name) VALUES (?)", {"Ram"});
db.commit();                          // pakka

db.begin();
db.exec("UPDATE users SET age = 99");
db.rollback();                        // update udd gaya
```

### Savepoints (nested)

```cpp
db.begin();
db.query("INSERT INTO log (msg) VALUES (?)", {"step-1"});
db.savepoint("sp1");
db.query("INSERT INTO log (msg) VALUES (?)", {"step-2"});
db.rollbackTo("sp1");                 // step-2 wapas, step-1 bacha raha
db.releaseSavepoint("sp1");
db.commit();
```

| Method | SQL |
|---|---|
| `begin()` | `BEGIN` |
| `commit()` | `COMMIT` |
| `rollback()` | `ROLLBACK` |
| `savepoint(name)` | `SAVEPOINT name` |
| `releaseSavepoint(name)` | `RELEASE SAVEPOINT name` |
| `rollbackTo(name)` | `ROLLBACK TO SAVEPOINT name` |

Savepoint ka naam valid identifier hona chahiye (`[A-Za-z_][A-Za-z0-9_]*`, max 64
char) — warna `DbError`. Ye seedha SQL me jaata hai, isliye check zaroori hai.

## 6. Query log / profiling

Har statement (exec, query, prepared statement ka execute/query, aur
BEGIN/COMMIT/ROLLBACK/SAVEPOINT) ek `QueryLogEntry` banata hai:

```cpp
db.setLogging(true);                  // default: on
db.query("SELECT * FROM users WHERE age > ?", {18});

db.queryCount();                      // 1
db.log()[0].sql;                      // "SELECT * FROM users WHERE age > ?"
db.log()[0].params;                   // {18}
db.log()[0].milliseconds;             // 0.05
db.log()[0].rows;                     // 2   (SELECT: rows, DML: affected)
db.log()[0].ok;                       // true
db.log()[0].error;                    // ""  (fail hua to message)
db.log()[0].summary();                // "SELECT ... [18]  ok"
db.totalTimeMs();                     // sab entries ka jod
db.clearLog();
```

| Entry ka field | Matlab |
|---|---|
| `sql` | jo SQL chala (bind ke `?` ke saath) |
| `params` | bind ki hui values |
| `milliseconds` | lagne wala time |
| `rows` | SELECT me rows, DML me affected rows |
| `ok` / `error` | chala ya fail hua + message |

`setLogging(false)` ke baad naye entries record nahi hote (purane waise hi rehte
hain). Fail hui statement bhi entry banati hai — `ok = false` aur `error` me message.

### Callback

```cpp
db.setLogCallback([](const nova::QueryLogEntry& e) {
    std::cout << e.milliseconds << " ms  " << e.summary() << "\n";
});
db.setLogCallback(nova::QueryLog::Callback());   // band
```

`nova::QueryLog` apne aap me bhi use ho sakta hai (`add`, `count`, `errorCount`,
`totalTimeMs`, `setEnabled`, `clear`).

## 7. Drivers (aage ke liye jagah)

```cpp
nova::DriverFactory::available();      // {"sqlite"}  — abhi sirf ek
nova::DriverFactory::supports("postgres");   // false
nova::DriverFactory::create("postgres");     // DbError
```

`nova::Driver` ek interface hai (open/close, exec, query, prepare, lastInsertId,
changes, begin/commit/rollback, savepoints). `nova::SqliteDriver` usko bharta hai.
**SQLite hi ekmatra implemented driver hai.** PostgreSQL aur MySQL ke driver abhi
nahi hain — wo isi interface ko bhar kar aage jodenge, aur `Connection` ka baaki
sara code (logging, transactions, prepared statements) waise hi chalta rahega.

Apna driver jodna ho to:

```cpp
nova::Connection db;
db.openDriver("sqlite", ":memory:");
```

## 8. Errors

Sab kuch `nova::DbError` (jo `std::runtime_error` hai) throw karta hai:

```cpp
try {
    db.exec("INSERT INTO missing_table (a) VALUES (1)");
} catch (const nova::DbError& e) {
    e.what();     // "no such table: missing_table"
    e.code();     // 1  (SQLite result code; 0 = Nova ka apna check)
    e.sql();      // jo SQL chali thi
}
```

## 9. SQLite kahan se aata hai

`sqlite3.c` + `sqlite3.h` repo me nahi rakhe jaate — CMake configure karte waqt
amalgamation fetch hota hai (`azadkuh/sqlite-amalgamation`), ek chhoti static
library `nova_sqlite` banti hai jo `nova` ke andar **private** link hoti hai.
User ko na `sqlite3.h` include karna padta hai, na SQLite alag se link karna.
SQLite public domain hai.

Isi wajah se project me `LANGUAGES C CXX` hai (`sqlite3.c` C me hai).

## 10. Abhi kya nahi hai

- Query builder (`DB::table("users")->where(...)`) — next round
- Migrations, Seeder / Factory — next round
- ORM (models) — next round
- Connection pool
- PostgreSQL / MySQL driver

## 11. Example aur tests

- `examples/database_example.cpp` — chalta hua example
- `tests/Database/DatabaseTest.cpp` — connection, values, resultset, prepared
  statements, injection safety, file database, driver factory
- `tests/Database/DatabaseTransactionTest.cpp` — transactions, savepoints, query log

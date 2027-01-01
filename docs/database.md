# Database (SQLite + PostgreSQL + MySQL) — core, QueryBuilder, ConnectionPool, Schema builder, Migrations, ORM (Model)

Nova ka database hissa: **connection + SQLite/PostgreSQL/MySQL drivers +
prepared statements + transactions + query logging + QueryBuilder +
ConnectionPool + Schema builder + Migrations + ORM (Model) + Faker/Factory/Seeder**.
PostgreSQL aur MySQL driver seedha wire protocol par TCP socket se chalte hain
(koi libpq / libmysqlclient nahi) — detail section 7 me.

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

## 7. Drivers — SQLite, PostgreSQL, MySQL

```cpp
nova::DriverFactory::available();            // {"sqlite", "postgres", "mysql"}
nova::DriverFactory::supports("postgres");   // true
nova::DriverFactory::create("mysql");        // -> nova::MySqlDriver
nova::DriverFactory::create("oracle");       // DbError: "... not available"
```

Teen driver hain, teeno `nova::Driver` + `nova::Statement` interface bharte hain,
isliye `Connection` ka baaki sara code (logging, transactions, prepared
statements, QueryBuilder, Model, Seeder) sab ke saath waise hi chalta hai:

| Driver | Naam | DSN |
|---|---|---|
| `nova::SqliteDriver` | `"sqlite"` (alias `"sqlite3"`) | file path ya `":memory:"` |
| `nova::PostgresDriver` | `"postgres"` (alias `"postgresql"`, `"pg"`) | `postgres://user:password@host:port/dbname` |
| `nova::MySqlDriver` | `"mysql"` | `mysql://user:password@host:port/dbname` |

```cpp
nova::Connection db;
db.openDriver("postgres", "postgres://nova:secret@127.0.0.1:5432/app");
db.openPostgres("postgres://nova:secret@127.0.0.1:5432/app");   // shortcut
db.openMySql("mysql://nova:secret@127.0.0.1:3306/app");         // shortcut
```

### DSN format

```
scheme://user:password@host:port/dbname?param=value&param2=value2
```

- port na diya ho to default: **postgres 5432**, **mysql 3306**.
- password me `@`, `:` ya `/` ho to percent-encoding use karo (`p%40ss`),
  parser use decode kar deta hai (`nova::dsnDecode`).
- IPv6 host brackets me: `postgres://u:p@[::1]:5432/db`.
- query params optional hain, `nova::Dsn::params` map me aa jaate hain
  (Postgres ke liye startup message me bheje jaate hain).
- galat scheme / host missing / port number nahi / port 0 ya 65535 se zyada ->
  `nova::DbError`.
- `nova::parseDsn(dsn, "postgres", 5432)` public hai (`Dsn.hpp`) — unit-testable.

### PostgreSQL (`nova::PostgresDriver`)

Seedha **wire protocol v3** TCP socket par — koi libpq nahi, koi naya third-party
dependency nahi.

- **Startup**: startup message (`user`, `database`, query params).
- **Auth**: `AuthenticationOk`, cleartext password, **MD5**
  (`md5(md5(password + user) + salt)`), **SCRAM-SHA-256**
  (PBKDF2-HMAC-SHA256 + HMAC + SHA-256, repo ke `nova::Pbkdf2` / `nova::Hmac` /
  `nova::Sha256` se). SASL-PLUS / GSSAPI / SSPI unsupported -> `DbError`.
- **exec**: simple query (`Q`). **query(sql, params)**: params ho to extended
  query (`Parse`/`Bind`/`Describe`/`Execute`/`Sync`), `?` ko `$1..$n` me
  badal kar (`nova::pg::translatePlaceholders` — string literal, quoted
  identifier, `--` aur `/* */` comment ke andar kuch nahi badalta).
- **Result**: `RowDescription` se column naam + type OID, `DataRow` se values
  (bool/int2/int4/int8/oid -> int, float4/float8 -> double, baaki text).
- **changes()**: `CommandComplete` tag se (`INSERT 0 3`, `UPDATE 5`, ...).
- **Errors**: `ErrorResponse` -> `DbError` ("message (SQLSTATE 42P01)").
- **Transactions**: `BEGIN` / `COMMIT` / `ROLLBACK` / `SAVEPOINT` /
  `RELEASE SAVEPOINT` / `ROLLBACK TO SAVEPOINT` — simple query se.
- **lastInsertId()**: best effort — `SELECT LASTVAL()` chalta hai; koi
  sequence use hi nahi hui to `0`. (INSERT ... RETURNING se khud id lo, wo
  zyada sahi rehta hai.)
- **close()**: `Terminate` (`X`) bhej kar socket band.
- Bind values text format me jaate hain (blob `\x` hex). Binary format nahi.

### MySQL (`nova::MySqlDriver`)

Seedha **client/server protocol** TCP socket par — koi libmysqlclient nahi.

- **Handshake v10** parse: server version, connection id, capabilities, charset,
  auth plugin name + 20-byte scramble (`nova::mysql::parseHandshake`).
- **Auth**: `mysql_native_password` (SHA-1 based) aur `caching_sha2_password`
  ka **fast path** (SHA-256 based). `AuthSwitchRequest` handle hota hai.
  caching_sha2 ka **full authentication** (TLS ke bina RSA public key exchange)
  support nahi hai -> saaf `DbError` aata hai.
- **COM_QUERY** + text protocol: column count packet, column definitions,
  rows (length-encoded strings, `0xfb` = NULL), EOF / OK packet, `ERR` ->
  `DbError` (errno + message ke saath). **COM_QUIT** on close.
- **changes() / lastInsertId()**: OK packet ke `affected rows` + `last insert id`
  se.
- **Parameter binding**: text protocol me bind params hote hi nahi, isliye `?`
  ki jagah value ka **properly escaped literal** daala jaata hai —
  `nova::mysql::bindParams` / `escapeString` / `valueToLiteral` (MySQL manual ke
  rules: `\0`, `\n`, `\r`, `\\`, `\'`, `\"`, `\Z`). Numbers bina quote,
  NULL -> `NULL`, text/blob -> `'...'`. `?` count aur params ka count match na
  kare to `DbError`.
- **Transactions**: `START TRANSACTION` / `COMMIT` / `ROLLBACK` / `SAVEPOINT` /
  `RELEASE SAVEPOINT` / `ROLLBACK TO SAVEPOINT`.
- `query()` ka result har column ko **text** (string) deta hai — MySQL text
  protocol aisa hi hota hai; `getInt()` / `getDouble()` usi string ko number me
  badal dete hain (`Value::toInt` / `toDouble`), isliye `rs.row(0).getInt("id")`
  waise hi kaam karta hai.

### Jo support NAHI hai

- **TLS**: haan, support hai (neeche section 17) — par sirf tab jab build me
  OpenSSL ho (`NOVA_ENABLE_TLS=ON`, default auto-detect). TLS-off build me
  `sslmode=require` / `ssl-mode=REQUIRED` saaf `DbError` deta hai.
- **libpq / libmysqlclient**: koi external client library nahi — sirf repo ka
  apna socket code (`nova::SocketStream`, POSIX + Winsock, `NOMINMAX`).
- **Binary protocol / binary values** (Postgres binary format, MySQL
  `COM_STMT_PREPARE`), **COPY**, **LISTEN/NOTIFY**, **multi-statement MySQL
  queries**, **LOAD DATA LOCAL INFILE** (saaf error).
- **Live server CI**: sandbox aur CI me Postgres/MySQL server nahi hota, isliye
  tests sirf wo hisse chalate hain jo bina server ke test hote hain (DSN, `?`
  translation, escaping, protocol encode/decode, factory, band-port par
  connect fail). Live smoke test ke liye `NOVA_TEST_PG_DSN` /
  `NOVA_TEST_MYSQL_DSN` env var set karo — warna wo `SKIP` print kar ke pass
  ho jaata hai.

### Protocol helpers (unit-test ke liye public)

`include/nova/Database/PgProtocol.hpp` (`nova::pg`): message framing,
`startupMessage`, `md5Password`, `scramClientFirstBare` / `parseScramServerFirst` /
`scramProof`, `parseRowDescription`, `parseDataRow`, `commandTagChanges`,
`errorMessage`, `translatePlaceholders`.

`include/nova/Database/MySqlProtocol.hpp` (`nova::mysql`): `putLenEncInt` /
`readLenEncInt`, `parseHandshake`, `parseOkPacket` / `parseErrPacket` /
`isEofPacket`, `nativePasswordScramble`, `cachingSha2Scramble`, `escapeString`,
`quoteLiteral`, `valueToLiteral`, `bindParams`, `placeholderCount`.

Apna driver jodna ho to `nova::Driver` ke 6 method bharna hi kaafi hai:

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

## 10. QueryBuilder (Laravel jaisa SQL builder)

`nova::QueryBuilder` SQL banata hai aur (connection ho to) chalata bhi hai.
Value **kabhi** SQL string me nahi jaati — sab `?` bindings hain.

```cpp
#include <nova/Database.hpp>

nova::Connection db;
db.open(":memory:");
db.exec("CREATE TABLE users (id INTEGER PRIMARY KEY, name TEXT, age INTEGER, city TEXT)");

// Connection se: db.table("users") ek ready builder deta hai
auto rs = db.table("users")
            .select("id", "name")
            .where("age", ">=", 18)
            .orderBy("name")                       // default ASC
            .limit(10)
            .get();                                // nova::ResultSet
```

### SQL bina DB chalaye dekho

Builder ko bina connection ke bhi bana sakte hain — sirf SQL + bindings:

```cpp
nova::QueryBuilder qb;
qb.table("users").select("id", "name").where("age", ">=", 18).orderBy("name").limit(10);

qb.toSql();        // "SELECT id, name FROM users WHERE (age >= ?) ORDER BY name ASC LIMIT 10"
qb.bindings();     // { 18 }   (nova::Value ki vector)
```

`toSql()` / `bindings()` hamesha current statement batate hain — insert/update/
delete/raw mode me bhi (`setInsert`, `setValues`, `setDelete`, `raw`).

### WHERE ke sab tarah

```cpp
db.table("users").where("age", ">=", 18);            // where(col, op, value)
db.table("users").where("name", "Ram");              // where(col, value) -> "="
db.table("users").where("city", "Delhi").orWhere("city", "Mumbai");
db.table("users").whereIn("id", {1, 2, 3});          // id IN (?, ?, ?)
db.table("users").whereNotIn("id", {4, 5});
db.table("users").whereNull("city").whereNotNull("name");
db.table("users").orWhereNull("city");
db.table("users").whereRaw("age > ? OR score > ?", {18, 90.0});   // parens me band hota hai
db.table("users").orWhereRaw("age > ?", {60});
```

- Har condition `( ... )` me band hoti hai, isliye `whereRaw` ka `OR` baaki
  conditions se leak nahi karta.
- `whereIn` me khaali list -> `1 = 0` (kabhi sach nahi), `whereNotIn` me khaali
  list -> `1 = 1`.
- `op` whitelist: `=`, `!=`, `<>`, `<`, `>`, `<=`, `>=`, `LIKE`, `NOT LIKE`.
  Iske bahar kuch bhi ho to `nova::DbError`.

### JOIN / GROUP BY / HAVING / ORDER / LIMIT

```cpp
db.table("users")
  .select("users.name", "orders.total")
  .join("orders", "users.id", "=", "orders.user_id")            // INNER JOIN
  .leftJoin("logs", "users.id", "=", "logs.user_id")
  .groupBy("users.name")                                        // groupBy({"a", "b"}) bhi
  .having("users.name", "Ram")                                  // ya havingRaw(...)
  .orderBy("orders.total", nova::QueryBuilder::Order::Desc)     // "desc" string bhi chalega
  .orderByDesc("users.id")
  .limit(5).offset(10)
  .distinct()
  .get();
```

`offset()` bina `limit()` ke SQLite me `LIMIT -1 OFFSET n` banata hai.

### INSERT / UPDATE / DELETE

```cpp
// single row -> last insert id
long long id = db.table("users").insert(nova::QueryRow{{"name", "Ram"}, {"age", 30}});

// multi-row -> affected rows
long long n = db.table("users").insertRows({
    nova::QueryRow{{"name", "Sita"}, {"age", 25}},
    nova::QueryRow{{"name", "Shyam"}, {"age", 17}},
});

// update -> affected rows
long long u = db.table("users").where("id", id).update(nova::QueryRow{{"name", "Sita"}});

// delete -> affected rows  (C++ me `delete` keyword hai, isliye remove())
long long d = db.table("users").where("age", "<", 18).remove();
```

`nova::QueryRow` = `std::vector<std::pair<std::string, nova::Value>>` — column
ka order wahi rehta hai jo aap dete ho. Multi-row insert me sab rows ke columns
barabar (aur same order me) hone chahiye, warna `DbError`.

### count / exists / first

```cpp
db.table("users").count();                        // SELECT COUNT(*) -> long long
db.table("users").where("city", "Delhi").exists();// bool
db.table("users").where("city", "Delhi").first(); // ResultSet (0 ya 1 row, LIMIT 1)
```

`count()` groupBy/distinct ke saath rows ki ginti deta hai.

### raw SQL bhi builder se

```cpp
auto rs = db.table("users")
            .raw("SELECT COUNT(*) AS c FROM users WHERE age > ?", {20})
            .get();
```

### Injection safety

```cpp
const std::string evil = "x'); DROP TABLE users; --";
nova::QueryBuilder qb;
qb.table("users").where("name", evil);
qb.toSql();        // "SELECT * FROM users WHERE (name = ?)"   <- value SQL me nahi
qb.bindings()[0].toText();   // evil   <- value sirf data hai
```

Identifier (table/column) aur operator pehle check hote hain, isliye
`where("name; DROP TABLE users", "x")` ya `orderBy("name", "sideways")` par
`nova::DbError` aata hai. Table set na ho to `toSql()` bhi `DbError` deta hai.

### Builder ke modes aur errors

- `get()` / `first()` / `count()` / `exists()` sirf SELECT mode me chalte hain;
  insert/update/delete mode me `DbError`.
- Standalone builder (koi connection nahi) execute karne par `DbError`:
  "koi connection nahi".
- `update()` bina `where()` poori table badal deta hai (jaise SQL karta hai) —
  dhyaan rakho.

## 11. ConnectionPool

Ek hi SQLite file ke liye connections ka pool:

```cpp
nova::ConnectionPool pool("app.db", 4);     // path, maxSize (default 4)

{
    auto conn = pool.acquire();             // nova::PooledConnection (RAII handle)
    conn->query("SELECT * FROM users");     // operator->, operator*, connection()
}                                           // scope khatam -> connection wapas pool me

pool.size();     // ban chuke connections (in use + idle)
pool.inUse();    // abhi bahar diye hue
pool.idle();     // khaali pade
pool.maxSize();
pool.totalAcquired();   // kitni baar diya gaya
pool.reconnects();      // kitni baar reconnect karna pada
pool.closeAll();        // sab band
```

Kaam kaise karta hai:

- **Lazy open**: constructor me koi DB open nahi hota; pehla `acquire()` kholta hai.
- **Reuse**: khaali pada connection pehle use hota hai, naya tabhi banta hai jab
  zaroorat ho (aur `maxSize` tak).
- **Reconnect**: agar connection band ho gaya (`close()`) ya ping fail hua
  (`SELECT 1`), `acquire()` usi connection ko dobara khol deta hai — naya banane
  se pehle. Iski ginti `reconnects()` me aati hai.
- **Pool thaka hua**: sab `maxSize` connections busy ho to `acquire()` turant
  `nova::DbError` deta hai (intezaar nahi karta).
- **RAII**: `PooledConnection` ka destructor `release()` khud bula deta hai.
  Handle copy nahi hota, move hota hai; `release()` pehle bhi bula sakte ho,
  dobara bulaana safe hai. Khaali handle par `connection()` `DbError` deta hai.
- **closeAll()**: sab connections band; jo handle abhi kisi ke paas hain wo
  `release()` par band ho kar hadd se nikal jaate hain. Pool dobara use ho
  sakta hai (naye connections banenge).
- **Thread-safe**: ek mutex; pool ka destructor `closeAll()` karta hai.
- `":memory:"` pool ke liye theek nahi — har connection ka apna alag RAM DB
  hota hai. File path do.

```cpp
// pool + builder saath me
auto conn = pool.acquire();
conn->table("users").where("age", ">=", 18).count();
```

## 12. Schema builder (`nova::Schema`)

Laravel ke `Schema` + `Blueprint` jaisa — SQL khud banata hai aur wahi
`Connection::exec` se chalata hai.

```cpp
#include <nova/Database.hpp>

nova::Connection db;
db.open(":memory:");

nova::Schema::create(db, "users", [](nova::Table& t) {
    t.increments();                                  // id INTEGER PRIMARY KEY AUTOINCREMENT
    t.string("name", 100).nullable(false);
    t.string("email").unique();
    t.integer("age").defaultTo(18);
    t.boolean("active").defaultTo(true);
    t.decimal("balance", 10, 2).defaultTo(0.0);
    t.text("bio").nullable();
    t.json("meta").nullable();
    t.blob("avatar").nullable();
    t.timestamp("created_at").nullable();
    t.integer("team_id").nullable();
    t.foreign("team_id", "teams");                   // FOREIGN KEY ("team_id") REFERENCES "teams" ("id")
});
```

### Column types

| method | SQL type |
| --- | --- |
| `increments(name = "id")` / `id()` | `INTEGER PRIMARY KEY AUTOINCREMENT` |
| `integer(name)` | `INTEGER` |
| `bigInteger(name)` | `BIGINT` |
| `string(name, length = 255)` | `VARCHAR(length)` |
| `text(name)` | `TEXT` |
| `boolean(name)` | `BOOLEAN` |
| `floatType(name)` | `FLOAT` (`float` C++ keyword hai) |
| `doubleType(name)` | `DOUBLE` (`double` C++ keyword hai) |
| `decimal(name, precision = 10, scale = 2)` | `DECIMAL(p, s)` |
| `timestamp(name)` / `datetime(name)` | `TIMESTAMP` / `DATETIME` |
| `json(name)` | `JSON` |
| `blob(name)` | `BLOB` |
| `raw(name, "VARCHAR(5)")` | jo aap likho |

### Modifiers (chain me)

`nullable(bool = true)` (default se hi nullable hai), `notNull()`,
`defaultTo(value)` (alias `defaultValue`), `unique()`, `primary()`,
`index()`, `autoIncrement()`, `references(table, column = "id")`,
`on(column)` (referenced column badlo), `onDelete("cascade" | "set null" |
"restrict")`.

```cpp
t.integer("team_id").nullable().references("teams").on("id").onDelete("set null");
```

### Table-level

`primary({cols})`, `unique({cols})`, `index({cols})`, `foreign(col, refTable,
refColumn = "id")`, `ifNotExists()`. Table-level `unique` / `index` alag
`CREATE [UNIQUE] INDEX` statement banate hain (naam:
`table_col1_col2_unique` / `_index`).

### SQL bina chalaye

```cpp
nova::Table t("notes");
t.increments();
t.string("body");
t.boolean("pinned").defaultTo(false);
t.toSql();        // "CREATE TABLE \"notes\" (...)" — koi DB nahi chahiye
t.createSql();    // sirf CREATE TABLE wala statement
t.statements();   // create/alter + index statements ka vector
```

### Static API

| method | kya karta hai |
| --- | --- |
| `Schema::create(conn, "users", fn)` | `CREATE TABLE` (+ index statements) |
| `Schema::table(conn, "users", fn)` | `ALTER TABLE` — column add / rename / drop + index |
| `Schema::drop(conn, "users")` | `DROP TABLE` (na mile to `DbError`) |
| `Schema::dropIfExists(conn, "users")` | `DROP TABLE IF EXISTS` |
| `Schema::hasTable(conn, "users")` | bool (`sqlite_master` se) |
| `Schema::hasColumn(conn, "users", "age")` | bool (`PRAGMA table_info`) |
| `Schema::rename(conn, "users", "people")` | `ALTER TABLE ... RENAME TO` |
| `Schema::tables(conn)` / `Schema::columns(conn, "users")` | naam ki list |
| `Schema::literal(value)` | `42`, `3.5`, `'Ram'` (quote escape), `NULL` |
| `Schema::validateIdentifier(name, "what")` | galat naam par `DbError` |

`DEFAULT` ka text literal **dialect ke hisaab se** banta hai: MySQL me `\` escape
character hai, isliye wahan `\` -> `\\` aur NUL/`\n`/`\r` -> `\0`/`\n`/`\r` ho
jaate hain (warna `DEFAULT 'C:\temp'` me `\t` tab ban jaata, aur `'foo\'` closing
quote kha jaata — syntax error ya DDL injection). SQLite/PostgreSQL me backslash
normal character hai, isliye wahan output bilkul waisa hi rehta hai jaisa pehle
tha. `Schema::literal(value)` khud dialect-agnostic rehta hai (SQLite/PostgreSQL
jaisa output); DDL banate waqt column apna dialect khud lagata hai.

### ALTER — SQLite kya karta hai

Supported (`Schema::table`):

- `ADD COLUMN` — `nullable()` ya `defaultTo()` ke saath; NOT NULL bina default
  par `DbError` (SQLite khud bhi mana karta hai)
- `RENAME COLUMN` — `t.renameColumn("old", "new")`
- `DROP COLUMN` — `t.dropColumn("old")` (SQLite >= 3.35; is repo me 3.38)
- `index()` / `unique()` — alag `CREATE [UNIQUE] INDEX` se (SQLite
  `ADD COLUMN ... UNIQUE` nahi leta, isliye `unique()` column constraint nahi
  balki index banta hai)

Supported nahi (clear `nova::DbError`):

- `ALTER` me `increments()` / `primary()` / `autoIncrement()` column
- `ALTER` me table-level `primary({...})` ya `foreign(...)` jodna
- (jo table rebuild maangta hai wo ye builder nahi karta — uske liye naya
  table banao, data copy karo, purana drop karo; migration me likhna aasan hai)

### Identifier safety

Table/column/foreign naam pehle check hote hain — sirf `[A-Za-z_][A-Za-z0-9_]*`,
max 64 char. `"users; DROP TABLE x"` jaisa naam `nova::DbError` deta hai.
Values kabhi SQL me nahi jaati (defaults literal ban kar jaate hain aur
quote escape hote hain).

## 13. Migrations (`nova::Migration` + `nova::Migrator`)

```cpp
nova::Migrator m(db);                 // version table "migrations" (auto ban jaata hai)

m.add("001_create_users",
      [](nova::Connection& c) {
          nova::Schema::create(c, "users", [](nova::Table& t) {
              t.increments();
              t.string("name", 100);
              t.string("email").unique();
          });
      },
      [](nova::Connection& c) { nova::Schema::dropIfExists(c, "users"); });

m.add("002_add_age_to_users",
      [](nova::Connection& c) {
          nova::Schema::table(c, "users", [](nova::Table& t) { t.integer("age").defaultTo(0); });
      },
      [](nova::Connection& c) {
          nova::Schema::table(c, "users", [](nova::Table& t) { t.dropColumn("age"); });
      });

m.migrate();      // -> 2 (pending sab, ek naya batch)
m.migrate();      // -> 0 (kuch pending nahi)
m.status();       // [{name, applied, batch, ranAt}, ...]
m.rollback();     // -> 2 (aakhri batch ka down(), reverse order)
m.reset();        // -> 2 (sab batch rollback)
```

Apni class bhi de sakte ho (`nova::Migration` base):

```cpp
class CreateLogs : public nova::Migration {
public:
    std::string name() const override { return "003_create_logs"; }
    void up(nova::Connection& c) override {
        nova::Schema::create(c, "logs", [](nova::Table& t) { t.increments(); t.text("line"); });
    }
    void down(nova::Connection& c) override { nova::Schema::dropIfExists(c, "logs"); }
};

m.add(std::make_unique<CreateLogs>());
```

### Version table

`migrations` (naam badalna ho to `nova::Migrator m(db, "my_migrations")`):

```sql
CREATE TABLE IF NOT EXISTS "migrations" (
  "id" INTEGER PRIMARY KEY AUTOINCREMENT,
  "migration" TEXT NOT NULL UNIQUE,
  "batch" INTEGER NOT NULL,
  "ran_at" TEXT NOT NULL)          -- SQLite datetime('now'), UTC
```

`ensureRepository()` se manually bhi bana sakte ho; `migrate()` pehle khud
bana leta hai. `repositorySql()` wahi SQL deta hai.

### API

| method | kya karta hai |
| --- | --- |
| `add(name, upFn, downFn = nullptr)` | lambda migration; wahi naam dobara -> `DbError` |
| `add(std::unique_ptr<Migration>)` | apni class; null / khaali naam -> `DbError` |
| `migrate()` | pending sab, registration order me, ek naya batch; kitne chale wo return |
| `rollback()` | aakhri batch ka `down()` reverse order me; khaali batch -> 0 (no-op) |
| `reset()` | sab batches rollback; total return |
| `status()` | registered migrations ka `{name, applied, batch, ranAt}` (order = registration) |
| `appliedNames()` / `pendingNames()` | naam ki list (applied = version table ka order) |
| `appliedCount()` / `pendingCount()` | ginti |
| `isApplied(name)` | bool |
| `lastBatch()` / `batchCount()` | aakhri batch number / kitne batches |
| `registered()` / `registeredCount()` | register ki hui migrations |
| `ddlIsTransactional(dialect)` (static) | us dialect par DDL rollback hota hai ya nahi (SQLite/PG `true`, MySQL `false`) |
| `tableName()` / `repositorySql()` / `ensureRepository()` | version table |

### Transaction aur failure

- Har `up()` **aur** uska version-table record ek hi transaction me jaate hain
  (SQLite/PostgreSQL me DDL bhi transactional hai). `up()` throw kare to `rollback()` +
  wahi exception aage — na table bana, na version table me row.
- **MySQL par ye guarantee nahi hai.** MySQL har DDL statement se pehle implicit
  COMMIT kar deta hai, isliye `rollback()` pichhli DDL wapas nahi laata: table
  bani reh jaati hai par version table me row nahi hoti, aur agla `migrate()`
  wahi migration dobara chalata hai ("table already exists" mil sakta hai).
  Isliye MySQL par migrations ko idempotent rakho (`CREATE TABLE IF NOT EXISTS`
  wagairah). `Migrator::ddlIsTransactional(dialect)` se check kar sakte ho —
  SQLite/PostgreSQL `true`, MySQL `false` — aur MySQL par fail hone par error
  message me partial-state ki baat saaf likhi aati hai (chup-chaap "sab rollback
  ho gaya" nahi dikhaya jaata).
- Usi tarah `down()` throw kare to rollback + exception; migration applied hi
  rehti hai (dobara rollback try kar sakte ho).
- `migrate()` beech me fail hua to usse pehle wali migrations applied rehti
  hain, uske baad wali nahi chalti — dobara `migrate()` karne par wahi se
  aage badhta hai.
- `down` diye bina register ki migration ka `rollback()` `DbError` deta hai.
- Batch number: `lastBatch() + 1`. Sab rollback ho jaye to table khaali, isliye
  agla `migrate()` phir batch 1 se shuru hota hai.

## 14. ORM / Model (`nova::Model`)

C++ me reflection nahi hai, isliye model **khud** apna table/key/columns batata hai —
bas ek subclass banao aur zarurat ke `virtual` override karo:

```cpp
#include <nova/Database.hpp>

class User : public nova::Model {
public:
    std::string table() const override { return "users"; }
    bool softDeletes() const override { return true; }   // deleted_at
};
```

| Override | Default | Kya karta hai |
| --- | --- | --- |
| `table()` | constructor me diya naam (warna khali) | table ka naam |
| `primaryKey()` | `"id"` | primary key column |
| `timestamps()` | `true` | save par `created_at` / `updated_at` auto bharo |
| `softDeletes()` | `false` | `remove()` DELETE nahi, `deleted_at` set karta hai |

### Attribute bag

```cpp
User u;
u.set("name", "Ram").set("age", 30);   // set = dirty mark
u.has("name");                        // true
u.getString("name");                  // "Ram"
u.getInt("age");                      // 30
u.get("nope").isNull();               // true
u.removeAttribute("age");
u.attributes();                       // AttributeMap (std::map<std::string, Value>)
u.fill({{"name", "Sita"}, {"age", 25}});   // bulk + clean (dirty nahi)
u.toJson();                           // {"age":25,"name":"Sita"}
u.isDirty();  u.isNew();              // dirty? / primary key nahi hai?
```

### save / find / all / where / remove

```cpp
u.save(db);                // naya -> INSERT (id lastInsertId se bharta hai)
                           // purana -> UPDATE ... WHERE id = ?  (sirf dirty columns)
u.find(db, 1);             // SELECT * FROM users WHERE id = 1 -> true/false (khud bhar jata hai)
u.all(db);                 // vector<Model> (saari rows)
u.where(db, "age", ">", 18).orderBy("name").get();   // QueryBuilder wapas milta hai
u.fetch(u.where(db, "age", 30));                     // QueryBuilder -> vector<Model>
u.fetchOne(u.where(db, "age", 30));                  // optional<Model>
u.count(db);  u.exists(db);
u.remove(db);              // hard delete (softDeletes() true ho to soft)
u.destroy(db, 5);          // id se
```

- `timestamps()` true ho to INSERT par `created_at` + `updated_at`, UPDATE par `updated_at`
  bhar jata hai (format `YYYY-MM-DD HH:MM:SS`, UTC).
- UPDATE me sirf dirty columns jaate hain; dirty kuch nahi to saare non-pk columns.
- `query(conn)` / `where(...)` se milne wala `QueryBuilder` wahi purana builder hai —
  `orderBy`/`limit`/`join`/`toSql()` sab chalta hai.
- Table/column naam whitelist se check hote hain (sirf `[A-Za-z0-9_]`), warna `DbError`.

### Soft deletes

```cpp
User u;  u.find(db, 1);
u.remove(db);            // UPDATE users SET deleted_at = '...' WHERE id = 1
u.trashed();             // true
u.restore(db);           // deleted_at = NULL
u.count(db);             // default scope: deleted_at IS NULL

u.withTrashed();         // sab rows (deleted bhi)
u.onlyTrashed();         // sirf deleted rows
u.withoutTrashed();      // wapas default scope
```

Scope model object par lagta hai — `query()`, `all()`, `count()`, `exists()`, `find()`
sab usi scope ka use karte hain. `softDeletes()` false wale model par `deleted_at` filter
nahi lagta.

### Relations (explicit — koi reflection nahi)

```cpp
User user;  user.find(db, 1);

user.hasMany(db, "posts", "user_id");        // vector<Model>
user.hasOne(db, "profiles", "user_id");      // optional<Model>
post.belongsTo(db, "users", "user_id");      // optional<Model>  (fk is model par)
user.manyToMany(db, "roles", "role_user", "user_id", "role_id");
```

- `hasMany(conn, relatedTable, foreignKey, localKey = "")` — related table me `foreignKey`
  ka value is model ke `localKey` (default: is model ka primary key) se match hota hai.
- `belongsTo(conn, relatedTable, foreignKey, ownerKey = "id")` — fk is model par hota hai;
  NULL fk -> `std::nullopt`.
- `manyToMany` pivot table se `INNER JOIN` karke related rows deta hai
  (`pivotForeignKey` = is model ki id, `pivotRelatedKey` = related table ki id).

### Eager loading — N parents, EK query

```cpp
std::vector<Model> users = user.all(db);

auto posts = nova::Model::loadHasMany(db, users, "posts", "user_id");   // WHERE user_id IN (...)
auto byUser = nova::Model::groupBy(posts, "user_id");                  // map<string, vector<Model>>

nova::Model::loadHasOne(db, users, "profiles", "user_id");             // same shape
nova::Model::loadBelongsTo(db, posts, "users", "user_id");             // parent rows, ek query
```

- Ek call = **ek** query, chahe parents 3 ho ya 300 (N+1 nahi). `QueryLog` se check kar sakte ho:
  `db.clearLog(); nova::Model::loadHasMany(...); db.queryCount() == 1`.
- `groupBy(rows, column)` rows ko fk ke text value se group karta hai.
- Parents khali ho ya koi fk NULL ho to query hi nahi chalti / us row ko chhod diya jata hai.

## 15. Seeder + Factory (fake data)

Teen cheezein: `nova::Faker` (fake data), `nova::Factory` (ek table ke rows ka
blueprint), `nova::Seeder` + `nova::SeederRunner` (DB ko shuruaati data se bharna).
Sab `#include <nova/Database.hpp>` me aata hai.

### 15.1 `nova::Faker`

Seedable fake data — `nova::Random` (mt19937_64) se, `rand()` se nahi.

```cpp
nova::Faker f(42);                 // seed -> deterministic
f.word();  f.words(3);  f.sentence(5);  f.paragraph(3);
f.firstName();  f.lastName();  f.name();  f.username();
f.email();      // "ram.verma123@example.com"
f.phone();      // "+91-98xxxxxxx"
f.digits(6);
f.integer(18, 60);                // dono taraf included (min > max ho to swap)
f.decimal(10.0, 20.0, 2);         // 2 decimal tak
f.boolean();  f.chance(0.25);
f.pick(vector);                   // khaali list -> DbError
f.date(30);                       // "YYYY-MM-DD", aaj se 30 din piche tak
f.dateTime(30);                   // "YYYY-MM-DD HH:MM:SS"
f.uuid();                         // UUID v4 (usi engine se -> seed ke saath repeat)
```

- `Faker()` = OS entropy se seed; `Faker(seed)` ya `seed(n)` = deterministic.
- `f.random()` se andar ka `nova::Random&` milta hai (nextInt/chance/choice...).
- Word pools: `Faker::wordPool()`, `Faker::firstNames()`, `Faker::lastNames()`.

### 15.2 `nova::Factory`

```cpp
nova::Factory users("users", 42);            // table + seed

users.define("name",  [](nova::Faker& f) { return nova::Value(f.name()); })
     .define("email", [](nova::Faker& f) { return nova::Value(f.email()); })
     .define("age", 30)                      // static value
     .count(3);

auto rows  = users.make();                   // vector<QueryRow> — DB ke bina
auto one   = users.makeOne();
auto made  = users.create(db);               // INSERT + "id" bhar ke rows wapas
auto row   = users.createOne(db);
```

- **define** — `Value` (har row me wahi) ya `Generator` = `std::function<Value(Faker&)>`
  (har row ke liye ek baar chalta hai). `defineMany(QueryRow{{...}})` batch me.
- **count(n)** — kitne rows; `make()` / `create()` isi ka use karte hain.
  `make(n)` / `create` ek call ke liye count badal deta hai, member nahi.
- **override(column, value | generator)** — sabse upar; `create()` ke baad bhi
  dikhta hai. `clearOverrides()` se hatt jaata hai.
- **state(name, overrides)** + **useState(name)** — named variant
  (`"admin"`, `"banned"`...). `useState("")` = state hatao, unknown state par
  `DbError`.
- **sequence(column, start = 1, step = 1)** — row index ke hisaab se
  `start + step * i`; har `make()` call me 0 se shuru. Naya column bhi bana deta hai.
- Row me value ka order: **define -> active state -> sequence -> override**
  (baad wala pehle wale ko replace karta hai, column ki position wahi rehti hai).
- Extra columns allowed: koi whitelist nahi — jo column table me nahi hai wo
  DB `DbError` dega (factory khud validate nahi karta).
- `create(conn, "table")` se table ka naam per-call badal sakte ho;
  `key("uuid")` se id wali column (default `"id"`). Row me pehle se `id` ho to
  factory usko chhod deta hai.
- `reset()` — definitions + states + overrides sab saaf; `clearOverrides()` —
  sirf overrides/state/sequence.
- `columns()`, `defines(col)`, `tableName()`, `keyName()`, `count()`,
  `faker()`, `seed(n)`.

### 15.3 `nova::Seeder` + `nova::SeederRunner`

```cpp
nova::SeederRunner seeders(db);              // connection optional

seeders.add("roles", [](nova::Connection& db) {                 // lambda
    db.table("roles").insert(nova::QueryRow{{"name", "admin"}});
});
seeders.add(std::make_unique<RoleSeeder>());                    // Seeder subclass
seeders.addShared(sharedSeeder);                                // shared_ptr<Seeder>
seeders.add("users", [](nova::Connection& db, nova::SeederRunner& self) {
    self.call("roles", db);                                     // nested call
});

seeders.run();                    // registration order me sab (default conn)
seeders.run(db);                  // sab, is connection par
seeders.run("roles");             // sirf ek
seeders.run("roles", db);         // ek, is connection par
seeders.call("roles", db);        // seeder ke andar se nested
seeders.list();  seeders.count();  seeders.has("roles");  seeders.indexOf("roles");
seeders.ran();  seeders.failedName();  seeders.clearResult();  seeders.clear();
```

- `nova::Seeder` = naam + `run(Connection&)`: ya `Seeder("roles", lambda)` /
  `onRun(fn)`, ya subclass bana ke `run()` override karo. Callback set nahi hai
  to `run()` `SeederError` deta hai.
- **Nested call**: `call(name, conn)` — loop (A -> B -> A) pakda jaata hai
  aur `SeederError` aata hai.
- **Error**: jo bhi throw kare (DB error ya aapka), runner usko
  `nova::SeederError` me lapet deta hai (`error.seeder()` = seeder ka naam,
  `what()` me asli message). Nested ho to sabse andar wale seeder ka naam
  rehta hai. Uske baad ke seeders **nahi** chalte; `ran()` me sirf
  safal wale hote hain.
- Laravel ki tarah koi version table nahi — seeder ko idempotent rakho
  (pehle `count() == 0` check, ya factory + naya table).
- `SeederError` `nova::DbError` se aata hai, isliye `catch (const nova::DbError&)`
  bhi pakad leta hai.

### 15.4 Poore flow ka example

```cpp
nova::Connection db;  db.open(":memory:");
nova::Schema::create(db, "users", [](nova::Table& t) {
    t.increments();  t.string("name", 100);  t.string("email", 150);
    t.integer("age").defaultTo(18);
});

nova::SeederRunner seeders(db);
seeders.add("users", [](nova::Connection& conn) {
    nova::Factory f("users", 42);
    f.define("name",  [](nova::Faker& k) { return nova::Value(k.name()); })
     .define("email", [](nova::Faker& k) { return nova::Value(k.email()); })
     .define("age",   [](nova::Faker& k) { return nova::Value(k.integer(18, 60)); })
     .count(10)
     .create(conn);
});
seeders.run();                        // users table me 10 rows
db.table("users").count();            // 10
```

## 16. Dialect — ek schema, teen DB

Schema builder aur Migrator SQL **connection ke driver ke hisaab se** banate hain
— user ko kuch extra set nahi karna padta, jo driver use ho raha hai (`sqlite` /
`postgres` / `mysql`) usi ka dialect apne aap lag jaata hai.

```cpp
nova::Connection db;
db.openPostgres(dsn);
nova::Schema::create(db, "users", [](nova::Table& t) {
    t.increments("id");        // sqlite: INTEGER PRIMARY KEY AUTOINCREMENT
    t.string("email", 190);    //         postgres: BIGSERIAL PRIMARY KEY, VARCHAR(190)
    t.boolean("active");       //         mysql: BIGINT NOT NULL AUTO_INCREMENT PRIMARY KEY
});
db.dialect().name();           // "postgres"
```

| Cheez | sqlite | postgres | mysql |
|---|---|---|---|
| `increments("id")` | `INTEGER PRIMARY KEY AUTOINCREMENT` | `BIGSERIAL PRIMARY KEY` | `BIGINT NOT NULL AUTO_INCREMENT PRIMARY KEY` |
| `string(n)` | `VARCHAR(n)` | `VARCHAR(n)` | `VARCHAR(n)` |
| `text` | `TEXT` | `TEXT` | `TEXT` |
| `boolean` | `BOOLEAN` | `BOOLEAN` | `TINYINT(1)` |
| `json` | `JSON` | `JSONB` | `JSON` |
| `blob` | `BLOB` | `BYTEA` | `LONGBLOB` |
| timestamp | `datetime('now')` | `CURRENT_TIMESTAMP` | `NOW()` |
| identifier quote | `"x"` | `"x"` | `` `x` `` |
| `CREATE INDEX IF NOT EXISTS` | haan | haan | nahi (plain `CREATE INDEX`) |

Catalog queries bhi dialect ke hain: `hasTable` / `hasColumn` / `tables` —
SQLite me `sqlite_master` + `pragma_table_info(?)`, Postgres/MySQL me
`information_schema.tables` / `information_schema.columns`
(`current_schema()` / `DATABASE()`). `Migrator` ka `migrations` table aur
`ran_at` timestamp bhi dialect se bante hain.

Jo alter SQLite me nahi hota (jaise `ALTER TABLE ... ADD COLUMN ... PRIMARY KEY`
ya autoincrement column), wahan `DbError` me dialect ka naam aata hai.

`nova::Dialect::forDriver("postgres")` public hai (aliases `postgresql` / `pg`),
`conn.dialect()` se milta hai; `typeName`, `quoteIdentifier`,
`currentTimestamp`, `hasTableSql` / `hasColumnSql` / `tableListSql`, aur
capability flags (`supportsIndexIfNotExists`, `supportsAddAutoIncrement`, ...)
sab usi par hain — bina DB test ho sakte hain.

## 17. TLS aur cloud DB (Neon, Render, RDS, Supabase...)

Cloud Postgres/MySQL TLS maangte hain (Neon ka DSN: `...?sslmode=require`).
Driver ab **sslmode** support karta hai — TLS OpenSSL se hota hai aur wahi
`NOVA_HAS_TLS` guard hai jo HTTPS me hai (`NOVA_ENABLE_TLS=ON`, default
auto-detect; OpenSSL na mile to TLS off).

```cpp
nova::Connection db;
db.openPostgres("postgres://user:pass@ep-xxx.aws.neon.tech:5432/app?sslmode=require");
db.openMySql("mysql://user:pass@host:3306/app?ssl-mode=REQUIRED");
```

| DSN param | Values | Default |
|---|---|---|
| `sslmode` (postgres) | `disable` `allow` `prefer` `require` `verify-ca` `verify-full` | `prefer` |
| `ssl-mode` (mysql) | `DISABLED` `PREFERRED` `REQUIRED` `VERIFY_CA` `VERIFY_IDENTITY` (ya `ssl=1/0`) | `PREFERRED` |
| `connect_timeout` | seconds | 10 |
| `read_timeout` / `write_timeout` | seconds (0 = koi timeout nahi) | 0 |

- **Postgres**: TCP connect ke baad `SSLRequest` (8 bytes, code 80877103) bhejta
  hai; server `S` bole to TLS handshake phir normal startup, `N` bole to
  `allow`/`prefer` me plaintext, `require`/`verify-*` me `DbError`.
- **MySQL**: server `CLIENT_SSL` advertise kare to 32-byte `SSLRequest` packet,
  TLS handshake, phir asli handshake response; server SSL na de aur mode
  REQUIRED+ ho to `DbError`.
- **Certificate check** mode ke hisaab se: `require`/`REQUIRED` = encrypt only
  (`SSL_VERIFY_NONE`), `verify-ca`/`VERIFY_CA` = chain verify
  (`SSL_VERIFY_PEER`), `verify-full`/`VERIFY_IDENTITY` = chain + hostname
  (`X509_VERIFY_PARAM_set1_host`). System CA store use hota hai
  (`SSL_CTX_set_default_verify_paths`), SNI bhi bhejta hai.
- **TLS off build me**: `sslmode=require` (aur `verify-*`) connect karne se
  pehle hi saaf `DbError` deta hai — "TLS support off hai (NOVA_ENABLE_TLS=ON se
  build karo)". `disable`/`allow`/`prefer` plaintext me chalte hain.
- Galat `sslmode` value -> `DbError` jisme value aur allowed list dono aate hain.
- `nova::tlsAvailable()` batata hai ki is build me TLS hai ya nahi;
  `nova::parsePgSslMode` / `parseMySqlSslMode` / `parseTimeouts` public hain.

## 18. Abhi kya nahi hai

- `Schema::table` me table-level PRIMARY KEY / FOREIGN KEY jodna SQLite ke
  ALTER me hota hi nahi (Postgres/MySQL me bhi ye path abhi nahi likha)
- Postgres binary result format, MySQL `COM_STMT_PREPARE` binary protocol,
  `COPY`, `LISTEN/NOTIFY`
- caching_sha2_password ka full authentication (TLS ke bina RSA exchange)
- Live Postgres/MySQL server ke against CI test (env var set karke chalte hain)

## 19. Example aur tests

- `examples/database_example.cpp` — connection, prepared statements, transactions
- `examples/database_query_example.cpp` — QueryBuilder + ConnectionPool
- `examples/database_migration_example.cpp` — Schema builder (create/alter/
  rename/drop) + Migrator (migrate/rollback/reset/status, up() throw)
- `examples/database_orm_example.cpp` — Model subclass, save/find/update, soft
  delete + restore, relations, eager loading (query count ke saath)
- `examples/database_seed_example.cpp` — Faker, Factory (state/sequence/
  create) aur SeederRunner (nested call, failing seeder)
- `tests/Database/DatabaseTest.cpp` — connection, values, resultset, prepared
  statements, injection safety, file database, driver factory
- `tests/Database/DatabaseTransactionTest.cpp` — transactions, savepoints, query log
- `tests/Database/QueryBuilderTest.cpp` — SQL generation + bindings (bina DB),
  injection, select/insert/update/delete/count/exists, joins, groupBy/having
- `tests/Database/ConnectionPoolTest.cpp` — acquire/release, max size, reconnect,
  closeAll, RAII handle, pool + QueryBuilder
- `tests/Database/SchemaBuilderTest.cpp` — SQL generation (column types,
  modifiers, table-level constraints, literals), create/alter/drop/rename/
  hasTable/hasColumn, identifier errors, alter ke unsupported cases
- `tests/Database/MigrationTest.cpp` — migrate/rollback/reset/status,
  batches, version table, khaali batch no-op, up()/down() throw, apni
  `Migration` class, apna table naam, file database par persistence
- `tests/Database/ModelTest.cpp` — Model metadata, attribute bag (set/get/fill/
  toJson/isDirty/isNew), INSERT + lastInsertId, find, dirty-only UPDATE,
  all/where/fetch/count/exists, hard remove + destroy, soft delete + restore +
  withTrashed/onlyTrashed, custom primary key, identifier error
- `tests/Database/RelationTest.cpp` — hasOne/hasMany/belongsTo/manyToMany,
  NULL fk, eager loading (QueryLog se `queryCount() == 1`), groupBy, hydrate
- `tests/Database/FactoryTest.cpp` — `Faker` (seed determinism, word/sentence/
  paragraph, name/email/phone, integer/decimal range, pick, date/dateTime,
  uuid) + `Factory` (define static/generator, defineMany, count, make/make(n)/
  makeOne, override, state/useState, sequence, reset, asli sqlite par
  create/createOne + id, extra columns, error cases) — 302 checks
- `tests/Database/SeederTest.cpp` — `Seeder`/`SeederRunner`: register (lambda/
  subclass/shared_ptr), run() order, run(name), list/count/has/indexOf,
  nested call() + loop detection, throw -> `SeederError` me naam, aage na
  chalna, idempotent seeder, clear/clearResult — 95 checks
- `tests/Database/DialectTest.cpp` — dialect per driver: `typeName` (saare
  column kinds x 3 DB), autoincrement syntax, `quoteIdentifier`,
  `currentTimestamp`, catalog SQL, capability flags, `Schema::createStatements` /
  `alterStatements` ka SQL (sqlite/postgres/mysql, bina server),
  `Migrator::repositorySql` / `recordSql` per dialect, live `:memory:` SQLite
  par `dialect()` + hasTable/hasColumn/tables/rename
- `tests/Database/PostgresDriverTest.cpp` — DSN, `?` -> `$n`, startup/md5/SCRAM
  vectors, RowDescription/DataRow, `sslmode` parse + `SSLRequest` bytes +
  timeouts, band port par DbError (109 checks)
- `tests/Database/MySqlDriverTest.cpp` — DSN, length-encoded ints, handshake
  parse, OK/ERR/EOF, native + caching_sha2 scramble, escaping, `ssl-mode` parse
  + `SSLRequest` packet, timeouts, band port par DbError (143 checks)
- `examples/database_seed_example.cpp` — Faker + Factory + SeederRunner ka
  poora flow (nested call aur failing seeder ke saath)
- `tests/Database/PostgresDriverTest.cpp` — DSN parsing (valid/invalid/defaults/
  percent-encoding), `?` -> `$n` translation (literal/comment ke andar nahi),
  startup message bytes, message framing, MD5 + SCRAM-SHA-256 (RFC 7677 vector),
  RowDescription/DataRow parse (int/text/NULL), CommandComplete tag,
  ErrorResponse, DriverFactory, band port par connect -> DbError, live smoke
  test (NOVA_TEST_PG_DSN) — 68 checks
- `tests/Database/MySqlDriverTest.cpp` — DSN parsing, length-encoded ints
  (round trip), handshake v10 parse, OK/ERR/EOF packet parse,
  mysql_native_password + caching_sha2_password scramble, escaping
  (quote/backslash/NUL/newline/\Z), valueToLiteral (NULL/number/text),
  bindParams + placeholderCount, DriverFactory, band port par connect ->
  DbError, live smoke test (NOVA_TEST_MYSQL_DSN) — 99 checks
- `examples/database_drivers_example.cpp` — DSN parsing + DriverFactory ke saath
  Postgres/MySQL driver banana (server ke bina, band port par saaf error)

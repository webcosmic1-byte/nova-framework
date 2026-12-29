#pragma once

// ============================================================
//  nova::ConnectionPool — ek hi SQLite file ke liye connections ka pool
//
//      nova::ConnectionPool pool("app.db", 4);     // max 4 connections
//
//      {
//          auto conn = pool.acquire();             // RAII handle
//          conn->query("SELECT * FROM users");
//      }                                          // scope khatam -> wapas pool me
//
//      pool.size();     // kitne connections bane hue hain
//      pool.inUse();    // abhi kisi ke paas kitne hain
//      pool.idle();     // khaali pade kitne hain
//      pool.closeAll(); // sab band
//
//  Kaise kaam karta hai:
//    - Connections lazily khulte hain (pehla acquire() par), constructor
//      me koi DB open nahi hota.
//    - Ek connection jo band ho gaya (close()) ya mar gaya (ping fail) to
//      acquire() usko dobara kholta hai (reconnect) — naya banane se pehle.
//    - maxSize tak hi connections bante hain; sab busy ho to acquire()
//      nova::DbError deta hai (pool thaka hua hai).
//    - release() se connection idle ho jaata hai; PooledConnection ka
//      destructor khud release kar deta hai.
//
//  NOTE: ":memory:" har connection ka apna alag DB hota hai — pool ke
//  liye file path hi theek hai.
//
//  Pool thread-safe hai (ek mutex). PooledConnection ko pool se zyada
//  jeena nahi chahiye (pool destroy hone se pehle release ho jaye).
// ============================================================

#include <cstddef>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include <nova/Database/Connection.hpp>
#include <nova/Database/DbError.hpp>

namespace nova {

class ConnectionPool;

// ============================================================
//  nova::PooledConnection — pool se liya hua connection (RAII handle)
//
//      {
//          auto c = pool.acquire();
//          c->exec("INSERT INTO t (v) VALUES (1)");
//          c.connection();          // nova::Connection&
//      }                            // yahan release() khud ho jaata hai
//
//  Copy nahi hota, move hota hai. release() pehle bhi bula sakte ho.
// ============================================================
class PooledConnection {
public:
    PooledConnection() = default;
    PooledConnection(ConnectionPool* pool, Connection* connection) : pool_(pool), conn_(connection) {}
    ~PooledConnection() { release(); }

    PooledConnection(const PooledConnection&) = delete;
    PooledConnection& operator=(const PooledConnection&) = delete;
    PooledConnection(PooledConnection&& other) noexcept;
    PooledConnection& operator=(PooledConnection&& other) noexcept;

    bool valid() const { return conn_ != nullptr; }
    explicit operator bool() const { return conn_ != nullptr; }

    Connection& connection() const;
    Connection* operator->() const { return &connection(); }
    Connection& operator*() const { return connection(); }

    // Connection ko pool me wapas de do (handle khaali ho jaata hai)
    void release();

private:
    ConnectionPool* pool_ = nullptr;
    Connection* conn_ = nullptr;
};

// ============================================================
//  nova::ConnectionPool
// ============================================================
class ConnectionPool {
public:
    // path: SQLite file ka path (":memory:" pool ke liye theek nahi)
    // maxSize: is se zyada connections nahi banenge (0 -> 1 maan liya jata hai)
    explicit ConnectionPool(const std::string& path, std::size_t maxSize = 4);
    ~ConnectionPool();

    ConnectionPool(const ConnectionPool&) = delete;
    ConnectionPool& operator=(const ConnectionPool&) = delete;

    // Pool se ek connection lo. Sab busy -> DbError. Khula nahi to khul jayega.
    PooledConnection acquire();

    // Handle se seedha: pool.release(&conn)
    void release(Connection* connection);

    std::size_t size() const;         // ban chuke connections (in use + idle)
    std::size_t inUse() const;        // abhi bahar diye hue
    std::size_t idle() const;         // khaali pade
    std::size_t maxSize() const { return maxSize_; }
    const std::string& path() const { return path_; }

    // Kitni baar connection diya gaya (statistics)
    std::size_t totalAcquired() const;
    // Kitni baar dead/closed connection reconnect karna pada
    std::size_t reconnects() const;

    // Sab connections band; jo abhi kisi ke paas hain wo release par band
    // ho kar hadd se nikal jaate hain. Pool dobara use ho sakta hai.
    void closeAll();

private:
    friend class PooledConnection;

    Connection* acquireRaw();
    bool revive(Connection& connection);   // band/dead ko dobara kholo

    std::string path_;
    std::size_t maxSize_;
    std::vector<std::unique_ptr<Connection>> all_;
    std::vector<std::unique_ptr<Connection>> pending_;   // closeAll ke baad release ka intezaar
    std::vector<Connection*> inUse_;
    std::size_t totalAcquired_ = 0;
    std::size_t reconnects_ = 0;
    mutable std::mutex mutex_;
};

} // namespace nova

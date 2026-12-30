// ============================================================
//  nova::ConnectionPool — implementation
//
//  Sab kuch ek mutex ke andar: acquire/release/closeAll.
//  Connection lazily khulta hai (pehla acquire), band/dead connection
//  acquire par reconnect hota hai.
// ============================================================

#include <nova/Database/ConnectionPool.hpp>

#include <algorithm>
#include <utility>

namespace nova {

namespace {

bool contains(const std::vector<Connection*>& list, Connection* connection)
{
    return std::find(list.begin(), list.end(), connection) != list.end();
}

} // namespace

// ---- PooledConnection ----

PooledConnection::PooledConnection(PooledConnection&& other) noexcept
    : pool_(other.pool_), conn_(other.conn_)
{
    other.pool_ = nullptr;
    other.conn_ = nullptr;
}

PooledConnection& PooledConnection::operator=(PooledConnection&& other) noexcept
{
    if (this != &other) {
        release();
        pool_ = other.pool_;
        conn_ = other.conn_;
        other.pool_ = nullptr;
        other.conn_ = nullptr;
    }
    return *this;
}

Connection& PooledConnection::connection() const
{
    if (conn_ == nullptr) throw DbError("PooledConnection khaali hai (release ho chuka)");
    return *conn_;
}

void PooledConnection::release()
{
    if (pool_ != nullptr && conn_ != nullptr) pool_->release(conn_);
    pool_ = nullptr;
    conn_ = nullptr;
}

// ---- ConnectionPool ----

ConnectionPool::ConnectionPool(const std::string& path, std::size_t maxSize)
    : path_(path), maxSize_(maxSize == 0 ? 1 : maxSize)
{
    if (path_.empty()) throw DbError("ConnectionPool: path khaali hai");
}

ConnectionPool::~ConnectionPool()
{
    closeAll();
}

bool ConnectionPool::revive(Connection& connection)
{
    try {
        if (!connection.isOpen()) {
            connection.open(path_);
            ++reconnects_;
            return connection.isOpen();
        }
        connection.query("SELECT 1");   // ping — dead ho to yahan phatta hai
        return true;
    } catch (...) {
        // dobara koshish: close + open
        try {
            connection.open(path_);
            ++reconnects_;
            return connection.isOpen();
        } catch (...) {
            return false;
        }
    }
}

Connection* ConnectionPool::acquireRaw()
{
    std::lock_guard<std::mutex> lock(mutex_);

    // 1. khaali pade connection se kaam chalao (dead ho to reconnect)
    std::vector<Connection*> dead;
    Connection* found = nullptr;
    for (std::unique_ptr<Connection>& candidate : all_) {
        Connection* raw = candidate.get();
        if (contains(inUse_, raw)) continue;
        if (!revive(*raw)) {              // phir bhi dead — pool se hata do
            dead.push_back(raw);
            continue;
        }
        found = raw;
        break;
    }
    if (!dead.empty()) {
        // Dead slot ko pool se nikaalo, warna all_.size() maxSize_ ko chhoo ke
        // rehta hai aur pool hamesha "exhausted" kehta hai (slot leak).
        all_.erase(std::remove_if(all_.begin(), all_.end(),
                                  [&dead](const std::unique_ptr<Connection>& c) {
                                      return std::find(dead.begin(), dead.end(), c.get()) != dead.end();
                                  }),
                   all_.end());
    }
    if (found != nullptr) {
        inUse_.push_back(found);
        ++totalAcquired_;
        return found;
    }

    // 2. naya connection (maxSize tak)
    if (all_.size() >= maxSize_)
        throw DbError("ConnectionPool: saare " + std::to_string(maxSize_) +
                      " connections busy hain (pool exhausted)");

    std::unique_ptr<Connection> fresh = std::make_unique<Connection>();
    fresh->open(path_);                  // lazy open: pehli baar yahan khulta hai
    Connection* raw = fresh.get();
    all_.push_back(std::move(fresh));
    inUse_.push_back(raw);
    ++totalAcquired_;
    return raw;
}

PooledConnection ConnectionPool::acquire()
{
    return PooledConnection(this, acquireRaw());
}

void ConnectionPool::release(Connection* connection)
{
    if (connection == nullptr) return;
    std::lock_guard<std::mutex> lock(mutex_);

    inUse_.erase(std::remove(inUse_.begin(), inUse_.end(), connection), inUse_.end());

    // closeAll() ke baad jo connection pending me pada tha, wo yahan khatam
    auto it = std::find_if(pending_.begin(), pending_.end(),
                           [connection](const std::unique_ptr<Connection>& p) { return p.get() == connection; });
    if (it != pending_.end()) {
        try {
            (*it)->close();
        } catch (...) {
        }
        pending_.erase(it);
    }
}

std::size_t ConnectionPool::size() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return all_.size();
}

std::size_t ConnectionPool::inUse() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return inUse_.size();
}

std::size_t ConnectionPool::idle() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    std::size_t busy = 0;
    for (const std::unique_ptr<Connection>& c : all_)
        if (contains(inUse_, c.get())) ++busy;
    return all_.size() - busy;
}

std::size_t ConnectionPool::totalAcquired() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return totalAcquired_;
}

std::size_t ConnectionPool::reconnects() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return reconnects_;
}

void ConnectionPool::closeAll()
{
    std::lock_guard<std::mutex> lock(mutex_);

    for (std::unique_ptr<Connection>& connection : all_) {
        try {
            connection->close();
        } catch (...) {
        }
    }

    // Jo abhi kisi ke paas hain unko release hone tak zinda rakho
    std::vector<std::unique_ptr<Connection>> survivors;
    for (std::unique_ptr<Connection>& connection : all_) {
        if (contains(inUse_, connection.get())) survivors.push_back(std::move(connection));
    }
    all_.clear();
    for (std::unique_ptr<Connection>& connection : survivors) pending_.push_back(std::move(connection));
}

} // namespace nova

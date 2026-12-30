#include <nova/Queue/JobRegistry.hpp>

namespace nova {

void JobRegistry::on(const std::string& name, Handler handler)
{
    std::lock_guard<std::mutex> lock(mutex_);
    handlers_[name] = std::move(handler);
}

bool JobRegistry::has(const std::string& name) const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return handlers_.find(name) != handlers_.end();
}

bool JobRegistry::forget(const std::string& name)
{
    std::lock_guard<std::mutex> lock(mutex_);
    return handlers_.erase(name) > 0;
}

void JobRegistry::clear()
{
    std::lock_guard<std::mutex> lock(mutex_);
    handlers_.clear();
}

std::vector<std::string> JobRegistry::names() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<std::string> out;
    out.reserve(handlers_.size());
    for (const auto& pair : handlers_) out.push_back(pair.first);
    return out;
}

std::size_t JobRegistry::size() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return handlers_.size();
}

JobRegistry::Handler JobRegistry::find(const std::string& name) const
{
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = handlers_.find(name);
    if (it == handlers_.end()) return Handler();
    return it->second;
}

bool JobRegistry::handle(const std::string& name, const Json& payload) const
{
    const Handler handler = find(name);   // lock ke bahar chalao
    if (!handler) return false;
    handler(payload);
    return true;
}

} // namespace nova

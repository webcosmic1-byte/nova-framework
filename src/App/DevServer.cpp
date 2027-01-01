// ============================================================
//  nova::DevServer — file watch + debounce + SSE
// ============================================================

#include <nova/DevServer.hpp>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <sstream>

#include <nova/Json/Json.hpp>

namespace nova {

namespace {

long long nowMs()
{
    const auto now = std::chrono::system_clock::now();
    return std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count();
}

std::string lowerCopy(std::string text)
{
    for (char& c : text) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return text;
}

std::string kindOf(FileWatcher::EventType type)
{
    switch (type) {
    case FileWatcher::EventType::Created: return "created";
    case FileWatcher::EventType::Deleted: return "deleted";
    case FileWatcher::EventType::Modified: break;
    }
    return "modified";
}

} // namespace

DevServer::DevServer(const std::string& watchDirectory) : watchDir_(watchDirectory) {}

DevServer::~DevServer()
{
    stop();
}

DevServer& DevServer::setWatchDirectory(const std::string& directory)
{
    std::lock_guard<std::mutex> lock(mutex_);
    watchDir_ = directory;
    watcherReady_ = false;
    watcher_.clear();
    return *this;
}

DevServer& DevServer::setEndpoint(const std::string& path)
{
    if (!path.empty()) {
        endpoint_ = path;
    }
    return *this;
}

DevServer& DevServer::setScriptPath(const std::string& path)
{
    if (!path.empty()) {
        scriptPath_ = path;
    }
    return *this;
}

DevServer& DevServer::setDebounceMs(int milliseconds)
{
    debounceMs_ = milliseconds < 0 ? 0 : milliseconds;
    return *this;
}

DevServer& DevServer::setExtensions(std::vector<std::string> extensions)
{
    for (std::string& ext : extensions) {
        ext = lowerCopy(ext);
        if (!ext.empty() && ext.front() != '.') {
            ext.insert(ext.begin(), '.');       // ".html" ki tarah normalize
        }
    }
    extensions_ = std::move(extensions);
    return *this;
}

DevServer& DevServer::setRecursive(bool on)
{
    std::lock_guard<std::mutex> lock(mutex_);
    recursive_ = on;
    watcherReady_ = false;
    watcher_.clear();
    return *this;
}

DevServer& DevServer::setRecheckMs(int milliseconds)
{
    recheckMs_ = milliseconds < 1 ? 1 : milliseconds;
    return *this;
}

DevServer& DevServer::onChange(ChangeHandler callback)
{
    onChange_ = std::move(callback);
    return *this;
}

DevServer& DevServer::onReload(ReloadHandler callback)
{
    onReload_ = std::move(callback);
    return *this;
}

// ---- andar ka kaam ----

void DevServer::ensureWatcher()
{
    if (watcherReady_ || watchDir_.empty()) {
        return;
    }
    watcher_.addDirectory(watchDir_, recursive_);
    watcherReady_ = true;
}

bool DevServer::accepted(const std::string& path) const
{
    if (extensions_.empty()) {
        return true;
    }
    const std::string lower = lowerCopy(path);
    for (const std::string& ext : extensions_) {
        if (lower.size() >= ext.size() &&
            lower.compare(lower.size() - ext.size(), ext.size(), ext) == 0) {
            return true;
        }
    }
    return false;
}

void DevServer::queue(const std::string& path, const std::string& kind)
{
    const long long stamp = nowMs();
    for (ChangeEvent& event : pending_) {
        if (event.path == path) {
            event.kind = kind;          // ek hi file ke do events ek me mil gaye
            event.timeMs = stamp;
            if (pendingSinceMs_ == 0) {
                pendingSinceMs_ = stamp;
            }
            return;
        }
    }
    ChangeEvent event;
    event.path = path;
    event.kind = kind;
    event.timeMs = stamp;
    pending_.push_back(event);
    if (pendingSinceMs_ == 0) {
        pendingSinceMs_ = stamp;
    }
}

std::vector<ChangeEvent> DevServer::tick(bool force, const std::string& syntheticPath)
{
    std::vector<ChangeEvent> fired;
    ChangeHandler changeHandler;
    ReloadHandler reloadHandler;

    {
        std::lock_guard<std::mutex> lock(mutex_);

        if (!syntheticPath.empty()) {
            queue(syntheticPath, "modified");
        } else {
            ensureWatcher();
            const std::vector<FileWatcher::Event> raw = watcher_.poll();
            for (const FileWatcher::Event& event : raw) {
                if (accepted(event.path)) {
                    queue(event.path, kindOf(event.type));
                }
            }
        }

        if (pending_.empty()) {
            return fired;
        }

        const long long stamp = nowMs();
        if (!force && debounceMs_ > 0 && pendingSinceMs_ > 0 && (stamp - pendingSinceMs_) < debounceMs_) {
            return fired;               // debounce window abhi khatam nahi hui
        }

        fired = pending_;
        pending_.clear();
        pendingSinceMs_ = 0;
        lastPayload_ = buildPayload(fired);
        ++eventCount_;
        changeHandler = onChange_;
        reloadHandler = onReload_;
    }

    // callbacks lock ke bahar — user ka code container ko wapas bula sakta hai
    if (changeHandler) {
        for (const ChangeEvent& event : fired) {
            changeHandler(event);
        }
    }
    if (reloadHandler) {
        reloadHandler(fired);
    }
    return fired;
}

std::vector<ChangeEvent> DevServer::poll()
{
    return tick(false, std::string());
}

std::vector<ChangeEvent> DevServer::touch(const std::string& path)
{
    return tick(true, path);
}

std::vector<ChangeEvent> DevServer::pollFor(int milliseconds)
{
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(milliseconds);
    for (;;) {
        std::vector<ChangeEvent> fired = poll();
        if (!fired.empty()) {
            return fired;
        }
        if (std::chrono::steady_clock::now() >= deadline) {
            return fired;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
}

// ---- SSE ----

std::string DevServer::buildPayload(const std::vector<ChangeEvent>& events) const
{
    Json data = Json::object();
    data["event"] = "reload";
    data["count"] = static_cast<long long>(events.size());
    Json files = Json::array();
    for (const ChangeEvent& event : events) {
        files.pushBack(event.path);
    }
    data["files"] = files;
    data["time"] = events.empty() ? nowMs() : events.back().timeMs;

    std::ostringstream out;
    out << "retry: 1000\n";
    out << "event: reload\n";
    out << "data: " << data.dump() << "\n";
    out << "\n";
    return out.str();
}

std::string DevServer::ssePayload(const std::vector<ChangeEvent>& events) const
{
    return buildPayload(events);
}

long long DevServer::eventCount() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return eventCount_;
}

bool DevServer::hasPending() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return !pending_.empty();
}

void DevServer::handleSse(const Http::Request&, Http::Response& response)
{
    std::string payload;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        payload = lastPayload_;
    }
    if (payload.empty()) {
        // pehla connection — koi change abhi hua hi nahi
        payload = "retry: 1000\nevent: hello\ndata: {\"event\":\"hello\",\"count\":0}\n\n";
    }
    response.setStatus(200);
    response.setHeader("Content-Type", "text/event-stream");
    response.setHeader("Cache-Control", "no-cache");
    response.setHeader("Connection", "keep-alive");
    response.setHeader("X-Accel-Buffering", "no");
    response.setBody(payload);
}

std::string DevServer::liveReloadScript(const std::string& endpoint)
{
    const std::string target = endpoint.empty() ? std::string("/__nova/dev") : endpoint;
    std::ostringstream out;
    out << "<script>\n";
    out << "(function () {\n";
    out << "  if (!window.EventSource) { return; }\n";
    out << "  var source = new EventSource('" << target << "');\n";
    out << "  source.addEventListener('reload', function () { window.location.reload(); });\n";
    out << "  source.addEventListener('hello', function () {});\n";
    out << "})();\n";
    out << "</script>\n";
    return out.str();
}

void DevServer::attach(Router& router)
{
    router.get(endpoint_, [this](const Http::Request& request, Http::Response& response) {
        handleSse(request, response);
    });
    router.get(scriptPath_, [this](const Http::Request&, Http::Response& response) {
        response.setStatus(200);
        response.setHeader("Content-Type", "application/javascript; charset=utf-8");
        response.setHeader("Cache-Control", "no-cache");
        response.setBody(script());
    });
}

// ---- background thread ----

bool DevServer::start()
{
    if (running_.load()) {
        return false;
    }
    running_.store(true);
    thread_ = std::thread([this]() {
        while (running_.load()) {
            poll();
            std::this_thread::sleep_for(std::chrono::milliseconds(recheckMs_));
        }
    });
    return true;
}

void DevServer::stop()
{
    if (!running_.load() && !thread_.joinable()) {
        return;
    }
    running_.store(false);
    if (thread_.joinable()) {
        thread_.join();
    }
}

} // namespace nova

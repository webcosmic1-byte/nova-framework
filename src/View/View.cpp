// ============================================================
//  nova::View — implementation
// ============================================================

#include <nova/View/View.hpp>

#include <mutex>

namespace nova {

Template& View::engine()
{
    static Template instance;
    return instance;
}

Json& View::sharedData()
{
    static Json instance = Json::object();
    return instance;
}

namespace {
// sharedData() process-global hai aur worker pool se padha jata hai -> lock
std::mutex& viewDataMutex()
{
    static std::mutex m;
    return m;
}
} // namespace

// ============================================================
//  construction
// ============================================================

View::View() : data_(Json::object()) {}

View::View(const std::string& name) : name_(name), data_(Json::object()) {}

View::View(const std::string& name, const Json& data)
    : name_(name), data_(data.isObject() ? data : Json::object())
{
}

View View::make(const std::string& name, const Json& data)
{
    return View(name, data);
}

// ============================================================
//  data
// ============================================================

View& View::with(const std::string& key, const Json& value)
{
    if (!data_.isObject()) data_ = Json::object();
    data_[key] = value;
    return *this;
}

View& View::with(const Json& data)
{
    if (!data.isObject()) return *this;
    if (!data_.isObject()) data_ = Json::object();
    for (const auto& item : data.items()) data_[item.first] = item.second;
    return *this;
}

View& View::set(const std::string& key, const Json& value)
{
    return with(key, value);
}

View& View::without(const std::string& key)
{
    if (data_.isObject()) data_.erase(key);
    return *this;
}

View& View::clearData()
{
    data_ = Json::object();
    return *this;
}

bool View::has(const std::string& key) const
{
    return data_.isObject() && data_.contains(key);
}

Json View::get(const std::string& key, const Json& defaultValue) const
{
    if (!data_.isObject()) return defaultValue;
    return data_.value(key, defaultValue);
}

const Json& View::data() const
{
    return data_;
}

std::size_t View::dataCount() const
{
    return data_.isObject() ? data_.size() : 0;
}

const std::string& View::name() const
{
    return name_;
}

View& View::setName(const std::string& name)
{
    name_ = name;
    return *this;
}

// ============================================================
//  shared data
// ============================================================

void View::share(const std::string& key, const Json& value)
{
    std::lock_guard<std::mutex> lock(viewDataMutex());
    if (!sharedData().isObject()) sharedData() = Json::object();
    sharedData()[key] = value;
}

void View::share(const Json& data)
{
    if (!data.isObject()) return;
    for (const auto& item : data.items()) share(item.first, item.second);
}

void View::clearShared()
{
    std::lock_guard<std::mutex> lock(viewDataMutex());
    sharedData() = Json::object();
}

Json View::shared()
{
    // sharedData() process-global hai — share()/clearShared() bhi isi mutex ke andar hain,
    // isliye padhte waqt bhi lock lena zaroori hai (warna data race)
    std::lock_guard<std::mutex> lock(viewDataMutex());
    return sharedData();
}

// ============================================================
//  config
// ============================================================

void View::setPath(const std::string& directory)
{
    engine().setPath(directory);
}

std::string View::path()
{
    return engine().path();
}

void View::setExtension(const std::string& extension)
{
    engine().setExtension(extension);
}

Template& View::templateEngine()
{
    return engine();
}

void View::reset()
{
    engine().setPath("");
    engine().setExtensions(Template::defaultExtensions());
    engine().setEscape(true);
    clearShared();
}

// ============================================================
//  render
// ============================================================

std::string View::render() const
{
    return render(engine());
}

std::string View::render(const Template& templateEngine) const
{
    Json data = Json::object();
    {
        std::lock_guard<std::mutex> lock(viewDataMutex());
        if (sharedData().isObject()) {
            for (const auto& item : sharedData().items()) data[item.first] = item.second;
        }
    }
    if (data_.isObject()) {
        for (const auto& item : data_.items()) data[item.first] = item.second;
    }
    return templateEngine.renderNamed(name_, data);
}

Http::Response View::toResponse(int status) const
{
    return Http::Response::html(render(), status);
}

bool View::exists() const
{
    return engine().exists(name_);
}

Http::Response view(const std::string& name, const Json& data)
{
    View page(name, data);
    return page.toResponse();
}

} // namespace nova

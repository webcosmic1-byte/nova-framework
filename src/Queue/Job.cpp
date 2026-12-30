#include <nova/Queue/Job.hpp>

namespace nova {

namespace {

int intOf(const Json& j, const char* key, int fallback)
{
    const Json v = j[key];
    return v.isNumber() ? static_cast<int>(v.toLong()) : fallback;
}

std::int64_t longOf(const Json& j, const char* key, std::int64_t fallback)
{
    const Json v = j[key];
    return v.isNumber() ? static_cast<std::int64_t>(v.toLong()) : fallback;
}

std::string strOf(const Json& j, const char* key, const std::string& fallback = std::string())
{
    const Json v = j[key];
    return v.isString() ? v.asString() : fallback;
}

} // namespace

Json Job::toJson() const
{
    return Json::object({
            {"id", Json(id)},
            {"name", Json(name)},
            {"payload", payload},
            {"attempts", Json(attempts)},
            {"maxAttempts", Json(maxAttempts)},
            {"delay", Json(delay)},
            {"availableAt", Json(static_cast<long long>(availableAt))},
            {"createdAt", Json(static_cast<long long>(createdAt))},
            {"lastError", Json(lastError)},
    });
}

Job Job::fromJson(const Json& j)
{
    Job job;
    if (!j.isObject()) return job;

    job.id = strOf(j, "id");
    job.name = strOf(j, "name");
    if (j.contains("payload")) job.payload = j["payload"];
    job.attempts = intOf(j, "attempts", 0);
    job.maxAttempts = intOf(j, "maxAttempts", 3);
    job.delay = intOf(j, "delay", 0);
    job.availableAt = longOf(j, "availableAt", 0);
    job.createdAt = longOf(j, "createdAt", 0);
    job.lastError = strOf(j, "lastError");
    return job;
}

} // namespace nova

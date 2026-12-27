#include <nova/Json/JsonFile.hpp>

#include <nova/File/FileSystem.hpp>
#include <nova/Json/JsonError.hpp>

#include <atomic>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <system_error>

#if defined(_WIN32)
#include <process.h>   // _getpid
#define NOVA_GETPID() static_cast<long long>(_getpid())
#else
#include <unistd.h>    // getpid
#define NOVA_GETPID() static_cast<long long>(::getpid())
#endif

namespace nova {

Json JsonFile::read(const std::string& path)
{
    std::ifstream in(path, std::ios::binary);
    if (!in) throw JsonFileError("nova::JsonFile::read: cannot open " + path);
    // directory khul jati hai par padhi nahi ja sakti -> I/O error, parse error nahi
    if (FileSystem::isDirectory(path)) {
        throw JsonFileError("nova::JsonFile::read: is a directory: " + path);
    }

    std::ostringstream ss;
    ss << in.rdbuf();
    if (in.bad() || (in.fail() && !in.eof())) {
        throw JsonFileError("nova::JsonFile::read: cannot read " + path);
    }

    return Json::parse(ss.str());
}

bool JsonFile::tryRead(const std::string& path, Json& out)
{
    try {
        out = read(path);
        return true;
    } catch (const JsonError&) {
        return false;
    }
}

void JsonFile::write(const std::string& path, const Json& value, int indent)
{
    // 1) Pehle serialize karo. dump() fail ho (invalid UTF-8 etc.) to
    //    purani file ko chhedna hi nahi — aur nlohmann ka exception bahar
    //    na jaye (nova::JsonError me convert karo).
    std::string text;
    try {
        text = value.dump(indent);
    } catch (const std::exception& e) {
        throw JsonTypeError(std::string("nova::JsonFile::write: cannot serialize: ") + e.what());
    }
    text.push_back('\n');

    // 2) Temp file me likho, flush/close check karo, phir rename -> atomic
    //    replace. Beech me fail ho to original file waise hi rehti hai.
    //    Temp name unique rakho (pid + counter) taaki do writers race na karein.
    static std::atomic<unsigned long long> tmpCounter{0};
    const std::string tmp = path + ".nova-tmp-" + std::to_string(NOVA_GETPID()) +
                            "-" + std::to_string(tmpCounter.fetch_add(1));
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) throw JsonFileError("nova::JsonFile::write: cannot open " + tmp);
        out.write(text.data(), static_cast<std::streamsize>(text.size()));
        out.flush();
        if (!out) {
            out.close();
            std::remove(tmp.c_str());
            throw JsonFileError("nova::JsonFile::write: cannot write " + tmp);
        }
        out.close();
        if (out.fail()) {
            std::remove(tmp.c_str());
            throw JsonFileError("nova::JsonFile::write: cannot close " + tmp);
        }
    }

    std::error_code ec;
    std::filesystem::rename(tmp, path, ec);
    if (ec) {
        std::remove(tmp.c_str());
        throw JsonFileError("nova::JsonFile::write: cannot replace " + path + ": " + ec.message());
    }
}

bool JsonFile::tryWrite(const std::string& path, const Json& value, int indent)
{
    try {
        write(path, value, indent);
        return true;
    } catch (const JsonError&) {
        return false;
    }
}

} // namespace nova

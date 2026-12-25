#include <nova/Json/JsonFile.hpp>

#include <nova/Json/JsonError.hpp>

#include <fstream>
#include <sstream>

namespace nova {

Json JsonFile::read(const std::string& path)
{
    std::ifstream in(path, std::ios::binary);
    if (!in) throw JsonFileError("nova::JsonFile::read: cannot open " + path);

    std::ostringstream ss;
    ss << in.rdbuf();
    if (!in.good() && !in.eof()) throw JsonFileError("nova::JsonFile::read: cannot read " + path);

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
    std::ofstream out(path, std::ios::binary);
    if (!out) throw JsonFileError("nova::JsonFile::write: cannot open " + path);

    out << value.dump(indent) << '\n';
    if (!out) throw JsonFileError("nova::JsonFile::write: cannot write " + path);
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

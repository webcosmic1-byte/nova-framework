// ============================================================
//  nova::Value — implementation
// ============================================================

#include <nova/Database/DbError.hpp>
#include <nova/Database/Value.hpp>

#include <cstdlib>
#include <sstream>

namespace nova {

namespace {

std::string doubleToText(double v)
{
    std::ostringstream out;
    out.precision(15);
    out << v;
    return out.str();
}

} // namespace

Value::Type Value::type() const
{
    switch (data_.index()) {
    case 1: return Type::Int;
    case 2: return Type::Double;
    case 3: return Type::Text;
    case 4: return Type::Blob;
    default: return Type::Null;
    }
}

long long Value::toInt() const
{
    if (const auto* i = std::get_if<long long>(&data_)) return *i;
    if (const auto* d = std::get_if<double>(&data_)) return static_cast<long long>(*d);
    if (const auto* s = std::get_if<std::string>(&data_)) return std::strtoll(s->c_str(), nullptr, 10);
    if (const auto* b = std::get_if<std::vector<unsigned char>>(&data_)) return static_cast<long long>(b->size());
    return 0;
}

double Value::toDouble() const
{
    if (const auto* d = std::get_if<double>(&data_)) return *d;
    if (const auto* i = std::get_if<long long>(&data_)) return static_cast<double>(*i);
    if (const auto* s = std::get_if<std::string>(&data_)) return std::strtod(s->c_str(), nullptr);
    return 0.0;
}

std::string Value::toText() const
{
    if (const auto* s = std::get_if<std::string>(&data_)) return *s;
    if (const auto* i = std::get_if<long long>(&data_)) return std::to_string(*i);
    if (const auto* d = std::get_if<double>(&data_)) return doubleToText(*d);
    if (const auto* b = std::get_if<std::vector<unsigned char>>(&data_))
        return std::string(b->begin(), b->end());
    return std::string();
}

const std::vector<unsigned char>& Value::toBlob() const
{
    const auto* b = std::get_if<std::vector<unsigned char>>(&data_);
    if (b == nullptr) throw DbError("value is not a blob");
    return *b;
}

std::string Value::toString() const
{
    if (isNull()) return "NULL";
    if (const auto* s = std::get_if<std::string>(&data_)) return "'" + *s + "'";
    if (const auto* b = std::get_if<std::vector<unsigned char>>(&data_))
        return "blob(" + std::to_string(b->size()) + ")";
    return toText();
}

bool Value::operator==(const Value& other) const
{
    if (data_.index() != other.data_.index()) return false;
    if (isNull()) return true;
    if (const auto* i = std::get_if<long long>(&data_)) return *i == other.toInt();
    if (const auto* d = std::get_if<double>(&data_)) return *d == std::get<double>(other.data_);
    if (const auto* s = std::get_if<std::string>(&data_)) return *s == std::get<std::string>(other.data_);
    return toBlob() == other.toBlob();
}

} // namespace nova

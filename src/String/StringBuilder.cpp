#include <nova/String/StringBuilder.hpp>

#include <cstdio>

namespace nova {

StringBuilder& StringBuilder::append(const std::string& s)
{
    buffer += s;
    return *this;
}

StringBuilder& StringBuilder::append(const char* s)
{
    if (s) buffer += s;
    return *this;
}

StringBuilder& StringBuilder::append(char c)
{
    buffer.push_back(c);
    return *this;
}

StringBuilder& StringBuilder::append(int v)
{
    buffer += std::to_string(v);
    return *this;
}

StringBuilder& StringBuilder::append(long long v)
{
    buffer += std::to_string(v);
    return *this;
}

StringBuilder& StringBuilder::append(unsigned long long v)
{
    buffer += std::to_string(v);
    return *this;
}

StringBuilder& StringBuilder::append(double v, int precision)
{
    if (precision < 0) precision = 0;
    if (precision > 17) precision = 17;

    // size the buffer first: 1e300 needs 300+ characters, a fixed 64 was too small
    const int need = std::snprintf(nullptr, 0, "%.*f", precision, v);
    if (need <= 0) return *this;

    std::string tmp(static_cast<std::size_t>(need) + 1, '\0');
    std::snprintf(&tmp[0], tmp.size(), "%.*f", precision, v);
    tmp.pop_back();                    // drop the trailing '\0'
    buffer += tmp;
    return *this;
}

StringBuilder& StringBuilder::appendLine(const std::string& s)
{
    buffer += s;
    buffer.push_back('\n');
    return *this;
}

StringBuilder& StringBuilder::appendRepeated(const std::string& s, int times)
{
    for (int i = 0; i < times; ++i) buffer += s;
    return *this;
}

StringBuilder& StringBuilder::insert(std::size_t pos, const std::string& s)
{
    if (pos > buffer.size()) pos = buffer.size();
    buffer.insert(pos, s);
    return *this;
}

StringBuilder& StringBuilder::clear()
{
    buffer.clear();
    return *this;
}

StringBuilder& StringBuilder::reserve(std::size_t n)
{
    buffer.reserve(n);
    return *this;
}

std::size_t StringBuilder::size() const { return buffer.size(); }
bool StringBuilder::empty() const { return buffer.empty(); }
const std::string& StringBuilder::str() const { return buffer; }
std::string StringBuilder::toString() const { return buffer; }

std::string StringBuilder::take()
{
    std::string out = std::move(buffer);
    buffer.clear();
    return out;
}

StringBuilder& StringBuilder::operator<<(const std::string& s) { return append(s); }
StringBuilder& StringBuilder::operator<<(const char* s) { return append(s); }
StringBuilder& StringBuilder::operator<<(char c) { return append(c); }
StringBuilder& StringBuilder::operator<<(int v) { return append(v); }
StringBuilder& StringBuilder::operator<<(long long v) { return append(v); }
StringBuilder& StringBuilder::operator<<(double v) { return append(v); }

} // namespace nova

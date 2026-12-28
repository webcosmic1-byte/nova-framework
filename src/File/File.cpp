#include <nova/File/File.hpp>

#include <filesystem>
#include <sstream>
#include <system_error>

#include <nova/File/FileError.hpp>

namespace nova {
namespace {

std::ios::openmode toIosMode(OpenMode m)
{
    std::ios::openmode out = std::ios::openmode(0);
    const bool r = hasFlag(m, OpenMode::Read);
    const bool w = hasFlag(m, OpenMode::Write);
    const bool a = hasFlag(m, OpenMode::Append);
    const bool t = hasFlag(m, OpenMode::Truncate);
    const bool b = hasFlag(m, OpenMode::Binary);

    if (r) out |= std::ios::in;
    if (w) out |= std::ios::out;
    if (a) out |= std::ios::out | std::ios::app;
    if (t) out |= std::ios::trunc;
    if (b) out |= std::ios::binary;
    if (!r && !w && !a) out |= std::ios::in;      // default: read
    return out;
}

} // namespace

// ============================================================
//  open / close
// ============================================================

File::File(const std::string& path, OpenMode mode)
{
    if (!open(path, mode)) {
        if (!std::filesystem::exists(path)) throw FileNotFoundError("nova::File: file not found: " + path);
        throw FileOpenError("nova::File: cannot open: " + path);
    }
}

File::~File()
{
    close();
}

File::File(File&& other) noexcept
    : stream_(std::move(other.stream_)), path_(std::move(other.path_)), mode_(other.mode_), open_(other.open_)
{
    other.open_ = false;
}

File& File::operator=(File&& other) noexcept
{
    if (this != &other) {
        close();
        stream_ = std::move(other.stream_);
        path_ = std::move(other.path_);
        mode_ = other.mode_;
        open_ = other.open_;
        other.open_ = false;
    }
    return *this;
}

bool File::open(const std::string& path, OpenMode mode)
{
    std::error_code ec;
    if (std::filesystem::is_directory(path, ec)) {
        throw FileTypeError("nova::File: path is a directory, not a file: " + path);
    }

    close();
    path_ = path;
    mode_ = mode;
    stream_.clear();
    stream_.open(path, toIosMode(mode));
    open_ = stream_.is_open();
    return open_;
}

void File::close()
{
    if (stream_.is_open()) {
        stream_.flush();
        stream_.close();
    }
    stream_.clear();
    open_ = false;
}

// ============================================================
//  state
// ============================================================

bool File::isEof() const { return stream_.eof(); }
bool File::isGood() const { return stream_.good(); }
bool File::isBad() const { return stream_.bad(); }
bool File::isFail() const { return stream_.fail(); }
void File::clear() { stream_.clear(); }

// ============================================================
//  reading
// ============================================================

std::string File::readAll()
{
    std::ostringstream ss;
    ss << stream_.rdbuf();
    stream_.clear();
    return ss.str();
}

std::string File::read(std::size_t n)
{
    if (n == 0) return std::string();       // nothing asked: no read, no gcount()

    std::string out(n, '\0');
    stream_.read(&out[0], static_cast<std::streamsize>(n));
    out.resize(static_cast<std::size_t>(stream_.gcount()));
    if (stream_.eof() || stream_.fail()) stream_.clear();
    return out;
}

std::string File::readLine()
{
    std::string line;
    std::getline(stream_, line);
    return line;
}

std::optional<std::string> File::getLine()
{
    std::string line;
    if (!std::getline(stream_, line)) return std::nullopt;
    return line;
}

std::vector<std::string> File::lines()
{
    std::vector<std::string> out;
    std::string line;
    while (std::getline(stream_, line)) out.push_back(line);
    return out;
}

std::size_t File::forEachLine(const std::function<void(const std::string&)>& fn)
{
    std::size_t n = 0;
    std::string line;
    while (std::getline(stream_, line)) {
        fn(line);
        ++n;
    }
    return n;
}

std::vector<std::uint8_t> File::readBytes(std::size_t n)
{
    if (n == 0) return std::vector<std::uint8_t>();

    std::vector<std::uint8_t> out(n);
    stream_.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(n));
    out.resize(static_cast<std::size_t>(stream_.gcount()));
    if (stream_.eof() || stream_.fail()) stream_.clear();
    return out;
}

std::vector<std::uint8_t> File::readAllBytes()
{
    const std::string text = readAll();
    return std::vector<std::uint8_t>(text.begin(), text.end());
}

char File::readChar()
{
    char c = '\0';
    if (!stream_.get(c)) return '\0';
    return c;
}

int File::peek()
{
    return stream_.peek();
}

std::size_t File::readInto(char* buffer, std::size_t n)
{
    if (n == 0) return 0;
    stream_.read(buffer, static_cast<std::streamsize>(n));
    const std::size_t got = static_cast<std::size_t>(stream_.gcount());
    if (stream_.eof() || stream_.fail()) stream_.clear();
    return got;
}

// ============================================================
//  writing
// ============================================================

void File::write(const std::string& text)
{
    stream_ << text;
    if (stream_.fail()) throw FileIoError("nova::File::write: write failed: " + path_);
}

void File::writeLine(const std::string& text)
{
    write(text);
    writeChar('\n');
}

void File::writeChar(char c)
{
    stream_.put(c);
    if (stream_.fail()) throw FileIoError("nova::File::writeChar: write failed: " + path_);
}

void File::writeBytes(const std::vector<std::uint8_t>& data)
{
    if (!data.empty()) writeBytes(data.data(), data.size());
}

void File::writeBytes(const void* data, std::size_t n)
{
    if (n == 0) return;
    stream_.write(static_cast<const char*>(data), static_cast<std::streamsize>(n));
    if (stream_.fail()) throw FileIoError("nova::File::writeBytes: write failed: " + path_);
}

// ============================================================
//  position
// ============================================================

std::uint64_t File::tell()
{
    if (hasFlag(mode_, OpenMode::Read)) {
        const std::streampos p = stream_.tellg();
        if (p != std::streampos(-1)) return static_cast<std::uint64_t>(p);
        stream_.clear();
    }
    const std::streampos q = stream_.tellp();
    if (q != std::streampos(-1)) return static_cast<std::uint64_t>(q);
    stream_.clear();
    return 0;
}

void File::seek(std::int64_t offset, SeekFrom from)
{
    std::ios_base::seekdir dir = std::ios_base::beg;
    if (from == SeekFrom::Current) dir = std::ios_base::cur;
    else if (from == SeekFrom::End) dir = std::ios_base::end;

    // getline EOF par failbit|eofbit chhod deta hai — us state me seek no-op hota hai
    // (f.lines(); f.rewind(); pehle throw karta tha)
    if (stream_.eof() || stream_.fail()) stream_.clear();
    if (hasFlag(mode_, OpenMode::Read)) stream_.seekg(offset, dir);
    if (hasFlag(mode_, OpenMode::Write) || hasFlag(mode_, OpenMode::Append)) stream_.seekp(offset, dir);
    if (stream_.fail()) throw FileSeekError("nova::File::seek: seek failed: " + path_);
}

void File::rewind() { seek(0, SeekFrom::Begin); }
void File::seekEnd() { seek(0, SeekFrom::End); }

std::uint64_t File::size() const
{
    std::error_code ec;
    const auto s = std::filesystem::file_size(path_, ec);
    if (ec) return 0;
    return static_cast<std::uint64_t>(s);
}

void File::truncate(std::uint64_t newSize)
{
    flush();
    std::error_code ec;
    std::filesystem::resize_file(path_, newSize, ec);
    if (ec) throw FileIoError("nova::File::truncate: " + ec.message() + ": " + path_);
    stream_.clear();
}

void File::flush()
{
    stream_.flush();
}

} // namespace nova

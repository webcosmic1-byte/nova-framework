#include <nova/File/FileSystem.hpp>

#include <cerrno>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>
#include <system_error>

#if defined(_WIN32)
#include <fcntl.h>     // _O_CREAT / _O_EXCL / _O_WRONLY / _O_BINARY
#include <io.h>        // _open / _close
#include <sys/stat.h>  // _S_IREAD / _S_IWRITE
#else
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include <nova/File/FileError.hpp>

namespace nova {
namespace {

namespace fs = std::filesystem;

[[noreturn]] void fail(const char* what, const std::error_code& ec, const std::string& path)
{
    const std::string msg = std::string("nova::FileSystem::") + what + ": " + ec.message() + ": " + path;
    if (ec == std::errc::no_such_file_or_directory) throw FileNotFoundError(msg);
    if (ec == std::errc::file_exists) throw FileExistsError(msg);
    if (ec == std::errc::permission_denied) throw FileAccessError(msg);
    if (ec == std::errc::directory_not_empty) throw FileError(msg);
    throw FileError(msg);
}

FileType toFileType(fs::file_type t)
{
    switch (t) {
        case fs::file_type::regular: return FileType::Regular;
        case fs::file_type::directory: return FileType::Directory;
        case fs::file_type::symlink: return FileType::Symlink;
        case fs::file_type::block: return FileType::Block;
        case fs::file_type::character: return FileType::Character;
        case fs::file_type::fifo: return FileType::Fifo;
        case fs::file_type::socket: return FileType::Socket;
        case fs::file_type::none: return FileType::None;
        case fs::file_type::not_found: return FileType::None;   // missing path "exists() == true" nahi dikhaye
        case fs::file_type::unknown: return FileType::Unknown;
        default: return FileType::Unknown;
    }
}

Perm toPerm(fs::perms p)
{
    return static_cast<Perm>(static_cast<unsigned>(p) & 0777u);
}

fs::perms toFsPerm(Perm p)
{
    return static_cast<fs::perms>(static_cast<unsigned>(p));
}

std::int64_t toEpoch(fs::file_time_type ft)
{
    using namespace std::chrono;
    const auto sctp = time_point_cast<system_clock::duration>(
            ft - fs::file_time_type::clock::now() + system_clock::now());
    return static_cast<std::int64_t>(system_clock::to_time_t(sctp));
}

fs::copy_options toCopyOptions(CopyOption opt)
{
    fs::copy_options out = fs::copy_options::none;
    if (hasFlag(opt, CopyOption::OverwriteExisting)) out |= fs::copy_options::overwrite_existing;
    if (hasFlag(opt, CopyOption::SkipExisting)) out |= fs::copy_options::skip_existing;
    if (hasFlag(opt, CopyOption::Recursive)) out |= fs::copy_options::recursive;
    if (hasFlag(opt, CopyOption::CopySymlinks)) out |= fs::copy_options::copy_symlinks;
    if (hasFlag(opt, CopyOption::UpdateExisting)) out |= fs::copy_options::update_existing;
    return out;
}

FileStatus makeStatus(const std::string& path, bool followSymlinks)
{
    std::error_code ec;
    const fs::file_status st = followSymlinks ? fs::status(path, ec) : fs::symlink_status(path, ec);
    if (ec) return FileStatus();

    const FileType type = toFileType(st.type());
    std::uintmax_t size = 0;
    std::int64_t mtime = 0;
    std::int64_t atime = 0;

    if (type == FileType::Regular) {
        std::error_code e2;
        size = fs::file_size(path, e2);
        if (e2) size = 0;
    }

    // atime bhi chahiye, aur symlink ke liye link ka apna mtime chahiye
    // (fs::last_write_time() link ko follow karta hai -> target ka time deta tha).
#if !defined(_WIN32)
    {
        struct stat sb{};
        const int rc = followSymlinks ? ::stat(path.c_str(), &sb) : ::lstat(path.c_str(), &sb);
        if (rc == 0) {
            mtime = static_cast<std::int64_t>(sb.st_mtime);
            atime = static_cast<std::int64_t>(sb.st_atime);
        }
    }
#else
    {
        std::error_code e3;
        const fs::file_time_type wt = fs::last_write_time(path, e3);
        if (!e3) mtime = toEpoch(wt);
    }
#endif

    return FileStatus(type, size, toPerm(st.permissions()), mtime, atime);
}

std::string formatEpoch(std::int64_t t)
{
    if (t == 0) return std::string();
    const std::time_t tt = static_cast<std::time_t>(t);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &tt);
#else
    localtime_r(&tt, &tm);
#endif
    char buf[32];
    std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &tm);
    return std::string(buf);
}

} // namespace

// ============================================================
//  path / existence
// ============================================================

bool FileSystem::exists(const std::string& path)
{
    std::error_code ec;
    return fs::exists(path, ec);
}

bool FileSystem::isFile(const std::string& path)
{
    std::error_code ec;
    return fs::is_regular_file(path, ec);
}

bool FileSystem::isDirectory(const std::string& path)
{
    std::error_code ec;
    return fs::is_directory(path, ec);
}

bool FileSystem::isSymlink(const std::string& path)
{
    std::error_code ec;
    return fs::is_symlink(path, ec);
}

bool FileSystem::isReadable(const std::string& path)
{
#if defined(_WIN32)
    return _access(path.c_str(), 4) == 0;
#else
    return ::access(path.c_str(), R_OK) == 0;
#endif
}

bool FileSystem::isWritable(const std::string& path)
{
#if defined(_WIN32)
    return _access(path.c_str(), 2) == 0;
#else
    return ::access(path.c_str(), W_OK) == 0;
#endif
}

bool FileSystem::isExecutable(const std::string& path)
{
#if defined(_WIN32)
    // Windows par exec bit nahi hota. Pehle _access(path, 0) sirf existence check tha
    // -> har maujood file/dir "executable" thi. Ab regular file + exe extension dekhte hain.
    std::error_code ec;
    if (!fs::is_regular_file(path, ec) || ec) return false;
    std::string ext = fs::path(path).extension().string();
    for (char& ch : ext) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    static const char* const kExeExts[] = {".exe", ".bat", ".cmd", ".com", ".scr", ".msi", ".ps1"};
    for (const char* candidate : kExeExts) {
        if (ext == candidate) return true;
    }
    return false;
#else
    return ::access(path.c_str(), X_OK) == 0;
#endif
}

bool FileSystem::isEmpty(const std::string& path)
{
    std::error_code ec;
    if (fs::is_directory(path, ec)) {
        std::error_code e2;
        fs::directory_iterator it(path, e2);
        if (e2) fail("isEmpty", e2, path);
        return it == fs::directory_iterator();     // stop at the first entry
    }
    std::error_code e3;
    const auto s = fs::file_size(path, e3);
    if (e3) return false;
    return s == 0;
}

// ============================================================
//  metadata
// ============================================================

std::uintmax_t FileSystem::size(const std::string& path)
{
    std::error_code ec;
    const auto s = fs::file_size(path, ec);
    if (ec) fail("size", ec, path);
    return s;
}

std::int64_t FileSystem::lastWriteTime(const std::string& path)
{
    std::error_code ec;
    const auto t = fs::last_write_time(path, ec);
    if (ec) fail("lastWriteTime", ec, path);
    return toEpoch(t);
}

std::string FileSystem::lastWriteTimeText(const std::string& path)
{
    return formatEpoch(lastWriteTime(path));
}

Perm FileSystem::permissions(const std::string& path)
{
    std::error_code ec;
    const auto st = fs::status(path, ec);
    if (ec) fail("permissions", ec, path);
    return toPerm(st.permissions());
}

std::string FileSystem::permissionsText(const std::string& path)
{
    return FileStatus(FileType::Regular, 0, permissions(path), 0, 0).permissionsText();
}

FileStatus FileSystem::status(const std::string& path)
{
    return makeStatus(path, true);
}

FileStatus FileSystem::symlinkStatus(const std::string& path)
{
    return makeStatus(path, false);
}

std::uintmax_t FileSystem::hardLinkCount(const std::string& path)
{
    std::error_code ec;
    const auto n = fs::hard_link_count(path, ec);
    if (ec) fail("hardLinkCount", ec, path);
    return n;
}

bool FileSystem::equivalent(const std::string& a, const std::string& b)
{
    std::error_code ec;
    const bool same = fs::equivalent(a, b, ec);
    if (ec) fail("equivalent", ec, a);
    return same;
}

// ============================================================
//  text reading
// ============================================================

std::string FileSystem::readAll(const std::string& path)
{
    if (isDirectory(path)) throw FileTypeError("nova::FileSystem::readAll: path is a directory: " + path);
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        if (!exists(path)) throw FileNotFoundError("nova::FileSystem::readAll: file not found: " + path);
        throw FileAccessError("nova::FileSystem::readAll: cannot open: " + path);
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

std::vector<std::string> FileSystem::readLines(const std::string& path)
{
    if (isDirectory(path)) throw FileTypeError("nova::FileSystem::readLines: path is a directory: " + path);
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        if (!exists(path)) throw FileNotFoundError("nova::FileSystem::readLines: file not found: " + path);
        throw FileAccessError("nova::FileSystem::readLines: cannot open: " + path);
    }
    std::vector<std::string> out;
    std::string line;
    while (std::getline(in, line)) out.push_back(line);
    return out;
}

std::string FileSystem::readFirstLine(const std::string& path)
{
    if (isDirectory(path)) throw FileTypeError("nova::FileSystem::readFirstLine: path is a directory: " + path);
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        if (!exists(path)) throw FileNotFoundError("nova::FileSystem::readFirstLine: file not found: " + path);
        throw FileAccessError("nova::FileSystem::readFirstLine: cannot open: " + path);
    }
    std::string line;
    std::getline(in, line);
    return line;
}

std::string FileSystem::readLastLine(const std::string& path)
{
    const std::vector<std::string> lines = readLines(path);
    return lines.empty() ? std::string() : lines.back();
}

std::size_t FileSystem::lineCount(const std::string& path)
{
    return readLines(path).size();
}

std::vector<std::uint8_t> FileSystem::readBytes(const std::string& path)
{
    const std::string text = readAll(path);
    return std::vector<std::uint8_t>(text.begin(), text.end());
}

// ============================================================
//  text writing
// ============================================================

void FileSystem::writeAll(const std::string& path, const std::string& content)
{
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) throw FileAccessError("nova::FileSystem::writeAll: cannot open: " + path);
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
    out.flush();   // buffer khali karo — disk full yahan pakda jata hai
    if (!out) throw FileIoError("nova::FileSystem::writeAll: write failed: " + path);
    out.close();   // close bhi fail ho sakta hai (buffered data tabhi likha jata hai)
    if (!out) throw FileIoError("nova::FileSystem::writeAll: close failed: " + path);
}

void FileSystem::appendAll(const std::string& path, const std::string& content)
{
    std::ofstream out(path, std::ios::binary | std::ios::app);
    if (!out) throw FileAccessError("nova::FileSystem::appendAll: cannot open: " + path);
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
    out.flush();
    if (!out) throw FileIoError("nova::FileSystem::appendAll: write failed: " + path);
    out.close();
    if (!out) throw FileIoError("nova::FileSystem::appendAll: close failed: " + path);
}

void FileSystem::appendLine(const std::string& path, const std::string& line)
{
    appendAll(path, line + "\n");
}

void FileSystem::writeLines(const std::string& path, const std::vector<std::string>& lines)
{
    std::string content;
    for (const std::string& line : lines) {
        content += line;
        content += '\n';
    }
    writeAll(path, content);
}

void FileSystem::writeBytes(const std::string& path, const std::vector<std::uint8_t>& data)
{
    if (!data.empty()) writeBytes(path, data.data(), data.size());
    else writeAll(path, std::string());
}

void FileSystem::writeBytes(const std::string& path, const void* data, std::size_t n)
{
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) throw FileAccessError("nova::FileSystem::writeBytes: cannot open: " + path);
    if (n > 0) out.write(static_cast<const char*>(data), static_cast<std::streamsize>(n));
    out.flush();
    if (!out) throw FileIoError("nova::FileSystem::writeBytes: write failed: " + path);
    out.close();
    if (!out) throw FileIoError("nova::FileSystem::writeBytes: close failed: " + path);
}

// ============================================================
//  create / remove
// ============================================================

void FileSystem::create(const std::string& path)
{
    // atomic O_CREAT|O_EXCL (pehle exists() + trunc -> TOCTOU me maujood file khaali ho jati thi)
#if defined(_WIN32)
    const int fd = ::_open(path.c_str(), _O_CREAT | _O_EXCL | _O_WRONLY | _O_BINARY, _S_IREAD | _S_IWRITE);
    if (fd < 0) {
        if (errno == EEXIST) throw FileExistsError("nova::FileSystem::create: already exists: " + path);
        throw FileAccessError("nova::FileSystem::create: cannot create: " + path);
    }
    ::_close(fd);
#else
    const int fd = ::open(path.c_str(), O_CREAT | O_EXCL | O_WRONLY, 0644);
    if (fd < 0) {
        if (errno == EEXIST) throw FileExistsError("nova::FileSystem::create: already exists: " + path);
        throw FileAccessError("nova::FileSystem::create: cannot create: " + path);
    }
    ::close(fd);
#endif
}

void FileSystem::touch(const std::string& path)
{
    if (exists(path)) {
        std::error_code ec;
        fs::last_write_time(path, fs::file_time_type::clock::now(), ec);
        if (ec) fail("touch", ec, path);
        return;
    }
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) throw FileAccessError("nova::FileSystem::touch: cannot create: " + path);
}

void FileSystem::createDirectory(const std::string& path)
{
    std::error_code ec;
    fs::create_directory(path, ec);
    if (ec) fail("createDirectory", ec, path);
}

void FileSystem::createDirectories(const std::string& path)
{
    std::error_code ec;
    fs::create_directories(path, ec);
    if (ec) fail("createDirectories", ec, path);
}

void FileSystem::remove(const std::string& path)
{
    std::error_code ec;
    fs::remove(path, ec);
    if (ec) fail("remove", ec, path);
}

void FileSystem::removeAll(const std::string& path)
{
    std::error_code ec;
    fs::remove_all(path, ec);
    if (ec) fail("removeAll", ec, path);
}

// ============================================================
//  copy / move
// ============================================================

void FileSystem::copy(const std::string& from, const std::string& to, CopyOption opt)
{
    if (isDirectory(from)) copyDirectory(from, to, opt);
    else copyFile(from, to, opt);
}

void FileSystem::copyFile(const std::string& from, const std::string& to, CopyOption opt)
{
    std::error_code ec;
    fs::copy_file(from, to, toCopyOptions(opt), ec);
    if (ec) fail("copyFile", ec, from);
}

void FileSystem::copyDirectory(const std::string& from, const std::string& to, CopyOption opt)
{
    std::error_code ec;
    fs::copy(from, to, toCopyOptions(opt) | fs::copy_options::recursive, ec);
    if (ec) fail("copyDirectory", ec, from);
}

void FileSystem::rename(const std::string& from, const std::string& to)
{
    std::error_code ec;
    fs::rename(from, to, ec);
    if (ec) fail("rename", ec, from);
}

void FileSystem::move(const std::string& from, const std::string& to)
{
    rename(from, to);
}

// ============================================================
//  directory listing
// ============================================================

std::vector<std::string> FileSystem::list(const std::string& path)
{
    std::vector<std::string> out;
    std::error_code ec;
    for (fs::directory_iterator it(path, ec), end; !ec && it != end; it.increment(ec)) {
        out.push_back(it->path().string());
    }
    if (ec) fail("list", ec, path);
    return out;
}

std::vector<std::string> FileSystem::listFiles(const std::string& path)
{
    std::vector<std::string> out;
    for (const std::string& p : list(path)) {
        if (isFile(p)) out.push_back(p);
    }
    return out;
}

std::vector<std::string> FileSystem::listDirectories(const std::string& path)
{
    std::vector<std::string> out;
    for (const std::string& p : list(path)) {
        if (isDirectory(p)) out.push_back(p);
    }
    return out;
}

std::vector<std::string> FileSystem::listRecursive(const std::string& path)
{
    std::vector<std::string> out;
    std::error_code ec;
    for (fs::recursive_directory_iterator it(path, ec), end; !ec && it != end; it.increment(ec)) {
        out.push_back(it->path().string());
    }
    if (ec) fail("listRecursive", ec, path);
    return out;
}

std::size_t FileSystem::entryCount(const std::string& path)
{
    std::size_t n = 0;
    std::error_code ec;
    for (fs::directory_iterator it(path, ec), end; !ec && it != end; it.increment(ec)) ++n;
    if (ec) fail("entryCount", ec, path);
    return n;
}

std::uintmax_t FileSystem::directorySize(const std::string& path)
{
    std::uintmax_t total = 0;
    std::error_code ec;
    for (fs::recursive_directory_iterator it(path, ec), end; !ec && it != end; it.increment(ec)) {
        // per-entry error ke liye alag ec — pehle ek bad entry poora walk rok deta tha
        std::error_code entryEc;
        if (!it->is_regular_file(entryEc) || entryEc) continue;
        // stat fail hone par file_size() (uintmax_t)-1 deta hai -> total me nahi jana chahiye
        const std::uintmax_t size = it->file_size(entryEc);
        if (entryEc) continue;
        total += size;
    }
    if (ec) fail("directorySize", ec, path);
    return total;
}

// ============================================================
//  links
// ============================================================

void FileSystem::createHardLink(const std::string& link, const std::string& target)
{
    std::error_code ec;
    fs::create_hard_link(target, link, ec);
    if (ec) fail("createHardLink", ec, link);
}

void FileSystem::createSymlink(const std::string& link, const std::string& target, bool directory)
{
    std::error_code ec;
    if (directory) fs::create_directory_symlink(target, link, ec);
    else fs::create_symlink(target, link, ec);
    if (ec) fail("createSymlink", ec, link);
}

std::string FileSystem::readSymlink(const std::string& path)
{
    std::error_code ec;
    const auto p = fs::read_symlink(path, ec);
    if (ec) fail("readSymlink", ec, path);
    return p.string();
}

// ============================================================
//  paths
// ============================================================

std::string FileSystem::currentPath()
{
    std::error_code ec;
    const auto p = fs::current_path(ec);
    if (ec) fail("currentPath", ec, ".");
    return p.string();
}

void FileSystem::currentPath(const std::string& path)
{
    std::error_code ec;
    fs::current_path(path, ec);
    if (ec) fail("currentPath", ec, path);
}

std::string FileSystem::tempPath()
{
    std::error_code ec;
    const auto p = fs::temp_directory_path(ec);
    if (ec) return std::string();
    return p.string();
}

std::string FileSystem::homePath()
{
    const char* home = std::getenv("HOME");
    if (home == nullptr) home = std::getenv("USERPROFILE");
    return home ? std::string(home) : std::string();
}

std::string FileSystem::executablePath()
{
    std::error_code ec;
    const auto p = fs::read_symlink("/proc/self/exe", ec);
    if (!ec) return p.string();

    return std::string();   // Windows par abhi khaali (baad me add kar sakte hain)
}

std::string FileSystem::absolute(const std::string& path)
{
    std::error_code ec;
    const auto p = fs::absolute(path, ec);
    if (ec) fail("absolute", ec, path);
    return p.string();
}

std::string FileSystem::canonical(const std::string& path)
{
    std::error_code ec;
    const auto p = fs::canonical(path, ec);
    if (ec) fail("canonical", ec, path);
    return p.string();
}

std::string FileSystem::weaklyCanonical(const std::string& path)
{
    std::error_code ec;
    const auto p = fs::weakly_canonical(path, ec);
    if (ec) fail("weaklyCanonical", ec, path);
    return p.string();
}

std::string FileSystem::relative(const std::string& path, const std::string& base)
{
    std::error_code ec;
    const auto p = base.empty() ? fs::relative(path, ec) : fs::relative(path, base, ec);
    if (ec) fail("relative", ec, path);
    return p.string();
}

std::string FileSystem::normalize(const std::string& path)
{
    // generic_string(): Windows par bhi '/' — config/URLs me paths ek jaise rahein
    return fs::path(path).lexically_normal().generic_string();
}

std::string FileSystem::fileName(const std::string& path)
{
    return fs::path(path).filename().string();
}

std::string FileSystem::stem(const std::string& path)
{
    return fs::path(path).stem().string();
}

std::string FileSystem::extension(const std::string& path)
{
    return fs::path(path).extension().string();
}

std::string FileSystem::parentPath(const std::string& path)
{
    return fs::path(path).parent_path().string();
}

std::string FileSystem::join(const std::string& a, const std::string& b)
{
    // generic_string(): separator hamesha '/' (Windows par bhi) — predictable
    return (fs::path(a) / fs::path(b)).generic_string();
}

std::string FileSystem::join(const std::vector<std::string>& parts)
{
    fs::path out;
    for (const std::string& p : parts) out /= p;
    return out.generic_string();
}

bool FileSystem::isAbsolutePath(const std::string& path)
{
    return fs::path(path).is_absolute();
}

bool FileSystem::isRelativePath(const std::string& path)
{
    return fs::path(path).is_relative();
}

// ============================================================
//  permissions
// ============================================================

void FileSystem::setPermissions(const std::string& path, Perm p)
{
    std::error_code ec;
    fs::permissions(path, toFsPerm(p), fs::perm_options::replace, ec);
    if (ec) fail("setPermissions", ec, path);
}

void FileSystem::addPermission(const std::string& path, Perm p)
{
    std::error_code ec;
    fs::permissions(path, toFsPerm(p), fs::perm_options::add, ec);
    if (ec) fail("addPermission", ec, path);
}

void FileSystem::removePermission(const std::string& path, Perm p)
{
    std::error_code ec;
    fs::permissions(path, toFsPerm(p), fs::perm_options::remove, ec);
    if (ec) fail("removePermission", ec, path);
}

// ============================================================
//  disk space
// ============================================================

std::uintmax_t FileSystem::spaceAvailable(const std::string& path)
{
    std::error_code ec;
    const auto s = fs::space(path, ec);
    if (ec) fail("spaceAvailable", ec, path);
    return s.available;
}

std::uintmax_t FileSystem::spaceFree(const std::string& path)
{
    std::error_code ec;
    const auto s = fs::space(path, ec);
    if (ec) fail("spaceFree", ec, path);
    return s.free;
}

std::uintmax_t FileSystem::spaceCapacity(const std::string& path)
{
    std::error_code ec;
    const auto s = fs::space(path, ec);
    if (ec) fail("spaceCapacity", ec, path);
    return s.capacity;
}

} // namespace nova

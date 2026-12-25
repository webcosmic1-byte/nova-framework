#include <nova/File/FileStatus.hpp>

#include <ctime>

namespace nova {
namespace {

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

FileStatus::FileStatus(FileType type, std::uintmax_t size, Perm perms, std::int64_t mtime, std::int64_t atime)
    : type_(type), size_(size), perms_(perms), mtime_(mtime), atime_(atime)
{
}

const char* FileStatus::typeName() const
{
    switch (type_) {
        case FileType::Regular: return "regular";
        case FileType::Directory: return "directory";
        case FileType::Symlink: return "symlink";
        case FileType::Block: return "block";
        case FileType::Character: return "character";
        case FileType::Fifo: return "fifo";
        case FileType::Socket: return "socket";
        case FileType::Unknown: return "unknown";
        default: return "none";
    }
}

bool FileStatus::isRegularFile() const { return type_ == FileType::Regular; }
bool FileStatus::isDirectory() const { return type_ == FileType::Directory; }
bool FileStatus::isSymlink() const { return type_ == FileType::Symlink; }
bool FileStatus::isBlock() const { return type_ == FileType::Block; }
bool FileStatus::isCharacter() const { return type_ == FileType::Character; }
bool FileStatus::isFifo() const { return type_ == FileType::Fifo; }
bool FileStatus::isSocket() const { return type_ == FileType::Socket; }

bool FileStatus::isOther() const
{
    return type_ == FileType::Block || type_ == FileType::Character ||
           type_ == FileType::Fifo || type_ == FileType::Socket ||
           type_ == FileType::Unknown;
}

std::string FileStatus::lastWriteTimeText() const { return formatEpoch(mtime_); }
std::string FileStatus::lastAccessTimeText() const { return formatEpoch(atime_); }

std::string FileStatus::permissionsText() const
{
    const unsigned p = static_cast<unsigned>(perms_);
    std::string out(9, '-');
    if (p & 0400) out[0] = 'r';
    if (p & 0200) out[1] = 'w';
    if (p & 0100) out[2] = 'x';
    if (p & 0040) out[3] = 'r';
    if (p & 0020) out[4] = 'w';
    if (p & 0010) out[5] = 'x';
    if (p & 0004) out[6] = 'r';
    if (p & 0002) out[7] = 'w';
    if (p & 0001) out[8] = 'x';
    return out;
}

} // namespace nova

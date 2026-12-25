#pragma once

namespace nova {

// ============================================================
//  nova::FileMode — small enums used by the File module
// ============================================================

// How a file is opened. Combine them with | :
//      File f("notes.txt", OpenMode::Read | OpenMode::Binary);
enum class OpenMode : unsigned {
    Read     = 1u << 0,   // open for reading
    Write    = 1u << 1,   // open for writing (from the start)
    Append   = 1u << 2,   // write at the end of the file
    Truncate = 1u << 3,   // empty the file when opening
    Binary   = 1u << 4    // no newline translation
};

inline OpenMode operator|(OpenMode a, OpenMode b)
{
    return static_cast<OpenMode>(static_cast<unsigned>(a) | static_cast<unsigned>(b));
}

inline OpenMode operator&(OpenMode a, OpenMode b)
{
    return static_cast<OpenMode>(static_cast<unsigned>(a) & static_cast<unsigned>(b));
}

inline bool hasFlag(OpenMode value, OpenMode flag)
{
    return (static_cast<unsigned>(value) & static_cast<unsigned>(flag)) != 0;
}

// Where a seek starts from.
enum class SeekFrom {
    Begin,      // start of the file
    Current,    // current position
    End         // end of the file
};

// What kind of thing a path is.
enum class FileType {
    None,        // path does not exist
    Regular,     // normal file
    Directory,
    Symlink,
    Block,
    Character,
    Fifo,
    Socket,
    Unknown
};

// Permission bits — same meaning as std::filesystem::perms.
enum class Perm : unsigned {
    None        = 0,
    OwnerRead   = 0400,
    OwnerWrite  = 0200,
    OwnerExec   = 0100,
    GroupRead   = 0040,
    GroupWrite  = 0020,
    GroupExec   = 0010,
    OthersRead  = 0004,
    OthersWrite = 0002,
    OthersExec  = 0001,
    OwnerAll    = 0700,
    GroupAll    = 0070,
    OthersAll   = 0007,
    All         = 0777
};

inline Perm operator|(Perm a, Perm b)
{
    return static_cast<Perm>(static_cast<unsigned>(a) | static_cast<unsigned>(b));
}

inline Perm operator&(Perm a, Perm b)
{
    return static_cast<Perm>(static_cast<unsigned>(a) & static_cast<unsigned>(b));
}

inline bool hasPerm(Perm value, Perm flag)
{
    return (static_cast<unsigned>(value) & static_cast<unsigned>(flag)) == static_cast<unsigned>(flag);
}

// What to do when the target already exists (copy / copyFile / copyDirectory).
enum class CopyOption : unsigned {
    None              = 0,
    OverwriteExisting = 1u << 0,   // replace an existing file
    SkipExisting      = 1u << 1,   // leave an existing file alone
    Recursive         = 1u << 2,   // copy directories with their contents
    CopySymlinks      = 1u << 3,   // copy the link itself, not what it points at
    UpdateExisting    = 1u << 4    // overwrite only when the source is newer
};

inline CopyOption operator|(CopyOption a, CopyOption b)
{
    return static_cast<CopyOption>(static_cast<unsigned>(a) | static_cast<unsigned>(b));
}

inline bool hasFlag(CopyOption value, CopyOption flag)
{
    return (static_cast<unsigned>(value) & static_cast<unsigned>(flag)) != 0;
}

} // namespace nova

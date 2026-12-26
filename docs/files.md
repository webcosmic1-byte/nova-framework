# Files: File, FileSystem, Directory, DirectoryIterator, DirectoryEntry, FileStatus, TempFile

Headers: `#include <nova/File/...>` (`File.hpp`, `FileSystem.hpp`, `Directory.hpp`,
`DirectoryIterator.hpp`, `DirectoryEntry.hpp`, `FileStatus.hpp`, `TempFile.hpp`,
`FileMode.hpp`, `FileError.hpp`)

## nova::File — ek khuli file

`std::fstream` ka aasan wrapper. Handle rakhte ho, padhte/likhte/seek karte ho.

```cpp
#include <nova/File/File.hpp>

nova::File f("notes.txt", nova::OpenMode::Write | nova::OpenMode::Truncate);
f.writeLine("hello");
f.close();

nova::File r("notes.txt");          // default: OpenMode::Read
std::string text = r.readAll();
std::string line = r.readLine();    // newline ke bina
```

| Group | Methods |
|---|---|
| Open / close | `open(path, mode)`, `close()`, `isOpen()`, `path()`, `mode()` |
| State | `isEof()`, `isGood()`, `isBad()`, `isFail()`, `clear()` |
| Read | `readAll()`, `read(n)`, `readLine()`, `getLine()` (optional), `lines()`, `forEachLine(fn)`, `readBytes(n)`, `readAllBytes()`, `readChar()`, `peek()`, `readInto(buf, n)` |
| Write | `write(text)`, `writeLine(text)`, `writeChar(c)`, `writeBytes(...)` |
| Position | `tell()`, `seek(offset, SeekFrom)`, `rewind()`, `seekEnd()`, `size()`, `truncate(n)`, `flush()` |

`OpenMode` (combine with `|`): `Read`, `Write`, `Append`, `Truncate`, `Binary`.
`SeekFrom`: `Begin`, `Current`, `End`.

## nova::FileSystem — one-shot static helpers

```cpp
#include <nova/File/FileSystem.hpp>

nova::FileSystem::exists("a.txt");
nova::FileSystem::readAll("a.txt");
nova::FileSystem::writeAll("a.txt", "hello\n");
nova::FileSystem::appendLine("a.txt", "world");
nova::FileSystem::copy("a.txt", "b.txt", nova::CopyOption::OverwriteExisting);
nova::FileSystem::remove("a.txt");
nova::FileSystem::list("src");           // direct entries
nova::FileSystem::listRecursive("src");
nova::FileSystem::join("src", "main.cpp");
```

| Group | Methods |
|---|---|
| Path / existence | `exists`, `isFile`, `isDirectory`, `isSymlink`, `isReadable`, `isWritable`, `isExecutable`, `isEmpty` |
| Metadata | `size`, `lastWriteTime`, `lastWriteTimeText`, `permissions`, `permissionsText`, `status`, `symlinkStatus`, `hardLinkCount`, `equivalent` |
| Read text | `readAll`, `readLines`, `readFirstLine`, `readLastLine`, `lineCount`, `readBytes` |
| Write text | `writeAll`, `appendAll`, `appendLine`, `writeLines`, `writeBytes` |
| Create / remove | `create`, `touch`, `createDirectory`, `createDirectories`, `remove`, `removeAll` |
| Copy / move | `copy`, `copyFile`, `copyDirectory`, `rename`, `move` |
| Listing | `list`, `listFiles`, `listDirectories`, `listRecursive`, `entryCount`, `directorySize` |
| Links | `createHardLink`, `createSymlink`, `readSymlink` |
| Paths | `currentPath()`, `currentPath(dir)`, `tempPath`, `homePath`, `absolute`, `canonical`, `weaklyCanonical`, `relative`, `normalize`, `fileName`, `stem`, `extension`, `parentPath`, `join`, `isAbsolutePath`, `isRelativePath` |
| Permissions | `setPermissions`, `addPermission`, `removePermission` |
| Disk | `spaceAvailable`, `spaceFree`, `spaceCapacity` |

`CopyOption`: `None`, `OverwriteExisting`, `SkipExisting`, `Recursive`, `CopySymlinks`,
`UpdateExisting` (combine with `|`).

## nova::Directory — ek folder

```cpp
#include <nova/File/Directory.hpp>

nova::Directory d("src");
d.exists(); d.isEmpty(); d.count(); d.fileCount(); d.directoryCount(); d.size();
d.entries();            // full paths, direct entries
d.files(); d.subdirectories(); d.recursiveEntries();
d.entryObjects();       // vector<DirectoryEntry>
d.entry("main.cpp");    // ek entry by name
d.create(); d.createAll(); d.remove(); d.removeAll();
```

## nova::DirectoryIterator — entry by entry walk

```cpp
#include <nova/File/DirectoryIterator.hpp>

nova::DirectoryIterator it("src", true);      // true = recursive
while (it.hasNext()) {
    std::string p = it.next();
}
for (const std::string& p : nova::DirectoryIterator("src")) { /* ... */ }
```

`hasNext()`, `next()`, `current()`, `reset()`, `size()`, `position()`, `remaining()`,
`begin()`, `end()`.

## nova::DirectoryEntry — ek entry

```cpp
#include <nova/File/DirectoryEntry.hpp>

nova::DirectoryEntry e("src/main.cpp");
e.name();          // "main.cpp"
e.stem();          // "main"
e.extension();     // ".cpp"
e.parentPath();    // "src"
e.exists(); e.isDirectory(); e.isRegularFile(); e.isSymlink();
e.size(); e.lastWriteTime(); e.status(); e.symlinkStatus();
```

## nova::FileStatus — path kya hai + metadata

```cpp
#include <nova/File/FileStatus.hpp>

nova::FileStatus st = nova::FileSystem::status("a.txt");
st.exists(); st.type(); st.typeName();      // "regular", "directory", "symlink", ...
st.isRegularFile(); st.isDirectory(); st.isSymlink();
st.size(); st.permissions(); st.permissionsText();     // "rwxr-xr-x"
st.lastWriteTime(); st.lastWriteTimeText();            // "2026-12-25 12:00:00"
st.lastAccessTime(); st.lastAccessTimeText();
```

`FileType`: `None`, `Regular`, `Directory`, `Symlink`, `Block`, `Character`, `Fifo`,
`Socket`, `Unknown`. `Perm`: `OwnerRead`, `OwnerWrite`, `OwnerExec`, ... `All`.

## nova::TempFile — khud delete hone wali file

```cpp
#include <nova/File/TempFile.hpp>

nova::TempFile t;             // system temp folder me unique naam
t.write("hello");
t.read();                     // "hello"
t.path();
t.keep();                     // destructor par mat hatao
nova::TempFile::uniquePath("nova");
```

## Errors

Sab `nova::FileError` se derive: `FileNotFoundError`, `FileExistsError`,
`FileAccessError`, `FileOpenError`, `FileIoError`, `FileSeekError`, `FileTypeError`.

```cpp
try { nova::FileSystem::readAll("nope.txt"); }
catch (const nova::FileError& e) { std::cout << e.what(); }
```

Examples: `examples/file_example.cpp`, `examples/file_system_example.cpp`,
`examples/directory_example.cpp`, `examples/directory_iterator_example.cpp`,
`examples/directory_entry_example.cpp`, `examples/file_status_example.cpp`,
`examples/temp_file_example.cpp`

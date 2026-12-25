#pragma once

#include <stdexcept>
#include <string>

namespace nova {

// ============================================================
//  nova::File errors
//
//  Every exception thrown by the File module comes from here:
//      catch (const nova::FileError& e) { ... }
// ============================================================

// Base class for every File error.
class FileError : public std::runtime_error {
public:
    explicit FileError(const std::string& what) : std::runtime_error(what) {}
};

// The path does not exist.
class FileNotFoundError : public FileError {
public:
    explicit FileNotFoundError(const std::string& what) : FileError(what) {}
};

// The path already exists (create / copy / rename).
class FileExistsError : public FileError {
public:
    explicit FileExistsError(const std::string& what) : FileError(what) {}
};

// Permission denied.
class FileAccessError : public FileError {
public:
    explicit FileAccessError(const std::string& what) : FileError(what) {}
};

// The file could not be opened.
class FileOpenError : public FileError {
public:
    explicit FileOpenError(const std::string& what) : FileError(what) {}
};

// A read / write / flush failed.
class FileIoError : public FileError {
public:
    explicit FileIoError(const std::string& what) : FileError(what) {}
};

// seek / tell failed.
class FileSeekError : public FileError {
public:
    explicit FileSeekError(const std::string& what) : FileError(what) {}
};

// The path is the wrong kind (a directory where a file was expected, ...).
class FileTypeError : public FileError {
public:
    explicit FileTypeError(const std::string& what) : FileError(what) {}
};

} // namespace nova

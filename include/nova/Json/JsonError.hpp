#pragma once

#include <stdexcept>
#include <string>

namespace nova {

// ============================================================
//  nova::Json errors
//
//  Every exception thrown by the Json module comes from here,
//  so user code can catch one base type:  catch (const nova::JsonError&)
//  No nlohmann exception ever reaches the user.
// ============================================================

// Base class for every Json error.
class JsonError : public std::runtime_error {
public:
    explicit JsonError(const std::string& what) : std::runtime_error(what) {}
};

// The text is not valid JSON (Json::parse).
class JsonParseError : public JsonError {
public:
    explicit JsonParseError(const std::string& what) : JsonError(what) {}
};

// The value is not of the type the call needs (toInt on a string, ...).
class JsonTypeError : public JsonError {
public:
    explicit JsonTypeError(const std::string& what) : JsonError(what) {}
};

// The key / index / pointer does not exist (at, atPointer).
class JsonRangeError : public JsonError {
public:
    explicit JsonRangeError(const std::string& what) : JsonError(what) {}
};

// The pointer text is not a valid JSON Pointer (JsonPointer).
class JsonPointerError : public JsonError {
public:
    explicit JsonPointerError(const std::string& what) : JsonError(what) {}
};

// A file could not be read or written (JsonFile).
class JsonFileError : public JsonError {
public:
    explicit JsonFileError(const std::string& what) : JsonError(what) {}
};

} // namespace nova

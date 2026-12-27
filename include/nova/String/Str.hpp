#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace nova {

// ============================================================
//  nova::Str — Fluent String Operations
//  All mutating methods return Str& to enable method chaining.
//  The internal `value` stores the current result.
//
//  Usage:
//      nova::Str("  Hello World  ").trim().toLower().replaceAll(" ", "-").get();
//      // "hello-world"
//
//  Rule: methods that CHANGE the string return Str&;
//        methods that only READ it return their natural type
//        (bool, int, char, std::vector<std::string>, ...).
// ============================================================
class Str {
private:
    std::string value;   // <-- data saved here for chaining

public:
    // ---- Constructor & Accessors ----
    Str() = default;
    Str(const std::string& s) : value(s) {}
    Str(const char* s) : value(s ? s : "") {}

    const std::string& get() const { return value; }
    Str& set(const std::string& s) { value = s; return *this; }
    Str& reset() { value.clear(); return *this; }

    // ============================================================
    //  MUTATING METHODS (return Str& for chaining)
    // ============================================================

    // ---- 1. Append / Prepend ----
    Str& append(const std::string& s);
    Str& prepend(const std::string& s);
    Str& appendChar(char c);
    Str& prependChar(char c);
    Str& appendLine(const std::string& s);               // adds s + '\n'
    Str& appendRepeated(const std::string& s, int times);
    Str& repeat(int times);                              // whole string repeated
    Str& insertAt(std::size_t pos, const std::string& s);
    Str& insertCharAt(std::size_t pos, char c);

    // ---- 2. Erase / Remove ----
    Str& eraseAt(std::size_t pos, std::size_t count = std::string::npos);
    Str& eraseChar(char c);                              // every occurrence
    Str& eraseChars(const std::string& chars);           // any of these chars
    Str& remove(const std::string& sub);                 // every occurrence of sub
    Str& clear();
    Str& truncate(std::size_t n);
    Str& truncateWithEllipsis(std::size_t n);            // cut + "..." to fit n
    Str& keepOnly(const std::string& chars);
    Str& removeSpaces();
    Str& collapseSpaces();                               // runs of space -> one space
    Str& normalizeSpaces();                              // trim + collapseSpaces

    // ---- 3. Trim ----
    Str& trim();
    Str& trimLeft();
    Str& trimRight();
    Str& trimChars(const std::string& chars);
    Str& trimLeftChars(const std::string& chars);
    Str& trimRightChars(const std::string& chars);

    // ---- 4. Case ----
    Str& toUpper();
    Str& toLower();
    Str& capitalize();                                   // first upper, rest lower
    Str& toTitleCase();                                  // Each Word Capitalized
    Str& swapCase();
    Str& toCamelCase();                                  // helloWorld
    Str& toSnakeCase();                                  // hello_world
    Str& toKebabCase();                                  // hello-world
    Str& toPascalCase();                                 // HelloWorld

    // ---- 5. Replace ----
    Str& replaceAll(const std::string& from, const std::string& to);
    Str& replaceFirst(const std::string& from, const std::string& to);
    Str& replaceLast(const std::string& from, const std::string& to);
    Str& replaceChar(char from, char to);
    Str& replaceAt(std::size_t pos, std::size_t len, const std::string& s);
    Str& regexReplace(const std::string& pattern, const std::string& repl);
    Str& removeRegex(const std::string& pattern);

    // ---- 6. Pad / Wrap ----
    Str& padLeft(std::size_t width, char pad = ' ');
    Str& padRight(std::size_t width, char pad = ' ');
    Str& padCenter(std::size_t width, char pad = ' ');
    Str& zeroPad(std::size_t width);                     // padLeft with '0'
    Str& wrap(const std::string& left, const std::string& right);
    Str& quote();                                        // "value"
    Str& unquote();                                      // strips "..." or '...'

    // ---- 7. Reverse / Reorder ----
    Str& reverse();
    Str& reverseWords();
    Str& sortChars();
    Str& shuffleChars();
    Str& rotateLeft(int n);
    Str& rotateRight(int n);
    Str& dedupe();                                       // "aabbcc" -> "abc"
    Str& dedupeWords();                                  // "a a b" -> "a b"

    // ---- 8. Slice / Take ----
    Str& substring(std::size_t pos, std::size_t len = std::string::npos);
    Str& takeFirst(std::size_t n);
    Str& takeLast(std::size_t n);
    Str& dropFirst(std::size_t n);
    Str& dropLast(std::size_t n);
    Str& between(const std::string& open, const std::string& close);
    Str& substringBefore(const std::string& delim);
    Str& substringAfter(const std::string& delim);
    Str& substringBeforeLast(const std::string& delim);
    Str& substringAfterLast(const std::string& delim);

    // ---- 9. Encode / Decode ----
    Str& toHex();                                        // "AB" -> "4142"
    Str& fromHex();                                      // "4142" -> "AB"
    Str& rot13();
    Str& caesar(int shift);
    Str& urlEncode();
    Str& urlDecode();                                    // %XX and '+' -> space
    Str& htmlEscape();
    Str& htmlUnescape();
    Str& base64Encode();
    Str& base64Decode();

    // ---- 10. Path helpers ----
    Str& appendPath(const std::string& part);
    Str& normalizeSlashes();                             // '\' -> '/'
    Str& fileName();                                     // part after last '/'
    Str& fileExtension();                                // part after last '.'
    Str& stripExtension();

    // ============================================================
    //  READ-ONLY QUERIES (const, they do NOT change the string)
    // ============================================================

    // ---- Size / character access ----
    std::size_t length() const;
    std::size_t size() const;
    bool empty() const;
    char at(std::size_t i) const;                        // throws std::out_of_range
    char front() const;
    char back() const;

    // ---- Search ----
    bool contains(const std::string& s) const;
    bool containsChar(char c) const;
    bool startsWith(const std::string& s) const;
    bool endsWith(const std::string& s) const;
    int indexOf(const std::string& s, std::size_t from = 0) const;   // -1 if not found
    int lastIndexOf(const std::string& s) const;                    // -1 if not found
    int count(const std::string& s) const;                          // non-overlapping
    int countChar(char c) const;

    // ---- Compare ----
    int compare(const std::string& s) const;             // <0, 0, >0
    bool equals(const std::string& s) const;
    bool equalsIgnoreCase(const std::string& s) const;

    // ---- Checks ----
    bool isAlpha() const;
    bool isDigit() const;
    bool isAlnum() const;
    bool isNumeric() const;                              // integer or float
    bool isInteger() const;
    bool isFloat() const;
    bool isBlank() const;                                // empty or only whitespace
    bool isLower() const;
    bool isUpper() const;
    bool isPalindrome() const;
    bool isHexString() const;
    bool isBinaryString() const;
    bool matchesRegex(const std::string& pattern) const;

    // ---- Splitting (return vectors, do not change the string) ----
    std::vector<std::string> split(const std::string& delim) const;
    std::vector<std::string> splitWhitespace() const;
    std::vector<std::string> splitLines() const;
    std::vector<std::string> words() const;              // same as splitWhitespace
    std::vector<char> chars() const;

    // ---- Conversions ----
    // The whole string must be a number, else 0.
    // ("42" -> 42, " 42" -> 42, "12abc" -> 0)
    int toInt() const;
    long long toLong() const;
    double toDouble() const;
    bool toBool() const;                                 // "true"/"1"/"yes"/"on"/"y" (case-insensitive)

    // ---- Misc ----
    Str clone() const;
    Str& swap(Str& other);
};

} // namespace nova

# Strings: Str, StringBuilder, StringView

Headers:
`#include <nova/String/Str.hpp>`
`#include <nova/String/StringBuilder.hpp>`
`#include <nova/String/StringView.hpp>`

## nova::Str

Fluent string. Jo method string **badalta** hai wo `Str&` deta hai (chain chalti hai);
jo sirf **poochhta** hai wo normal type (`bool`, `int`, `std::vector<std::string>`) deta hai.

```cpp
std::string out = nova::Str("  Hello, World!  ").trim().toLower().replaceAll(" ", "-").get();
// "hello,-world!"
```

| Group | Methods |
|---|---|
| Append / prepend | `append`, `prepend`, `appendChar`, `prependChar`, `appendLine`, `appendRepeated`, `repeat`, `insertAt`, `insertCharAt` |
| Erase | `eraseAt`, `eraseChar`, `eraseChars`, `remove`, `clear`, `truncate`, `truncateWithEllipsis`, `keepOnly`, `removeSpaces`, `collapseSpaces`, `normalizeSpaces` |
| Trim | `trim`, `trimLeft`, `trimRight`, `trimChars`, `trimLeftChars`, `trimRightChars` |
| Case | `toUpper`, `toLower`, `capitalize`, `toTitleCase`, `swapCase`, `toCamelCase`, `toSnakeCase`, `toKebabCase`, `toPascalCase` |
| Replace | `replaceAll`, `replaceFirst`, `replaceLast`, `replaceChar`, `replaceAt`, `regexReplace`, `removeRegex` |
| Pad / wrap | `padLeft`, `padRight`, `padCenter`, `zeroPad`, `wrap`, `quote`, `unquote` |
| Reverse | `reverse`, `reverseWords`, `sortChars`, `shuffleChars`, `rotateLeft`, `rotateRight`, `dedupe`, `dedupeWords` |
| Slice | `substring`, `takeFirst`, `takeLast`, `dropFirst`, `dropLast`, `between`, `substringBefore`, `substringAfter`, `substringBeforeLast`, `substringAfterLast` |
| Encode | `toHex`, `fromHex`, `rot13`, `caesar`, `urlEncode`, `urlDecode`, `htmlEscape`, `htmlUnescape`, `base64Encode`, `base64Decode` |
| Path helpers | `appendPath`, `normalizeSlashes`, `fileName`, `fileExtension`, `stripExtension` |
| Read-only | `length`, `size`, `empty`, `at`, `front`, `back`, `contains`, `containsChar`, `startsWith`, `endsWith`, `indexOf`, `lastIndexOf`, `count`, `countChar`, `compare`, `equals`, `equalsIgnoreCase` |
| Checks | `isAlpha`, `isDigit`, `isAlnum`, `isNumeric`, `isInteger`, `isFloat`, `isBlank`, `isLower`, `isUpper`, `isPalindrome`, `isHexString`, `isBinaryString`, `matchesRegex` |
| Split | `split(delim)`, `splitWhitespace`, `splitLines`, `words`, `chars` |
| Convert | `toInt`, `toLong`, `toDouble`, `toBool` (`"true"/"1"/"yes"/"on"/"y"`) |

Case badalne wale methods (`toCamelCase`, `toSnakeCase`, `toKebabCase`, `toPascalCase`)
word split karte hain: non-alphanumeric par, lower→upper par, aur acronym boundary par
bhi — yaani jab capital ke baad capital ho par uske baad chhota letter aaye:

```cpp
Str("HTTPServer").toSnakeCase().get();     // "http_server"
Str("XMLHttpRequest").toSnakeCase().get(); // "xml_http_request"
Str("userID").toSnakeCase().get();         // "user_id"
Str("helloWorld").toSnakeCase().get();     // "hello_world" (waisa hi)
```

Note: `toInt()` / `toDouble()` tabhi number dete hain jab **poori** string number ho,
warna 0. (`"12abc"` -> 0)

Note: `isFloat()` lenient hai — `"1."` aur `".5"` bhi true deta hai (std::stod jaisa).

Note: `fromHex()` invalid char par wahi ruk jata hai aur adhura result deta hai
(`"41zz"` -> `"A"`); odd length ka last nibble ignore hota hai. Valid hex do.

Note: `truncateWithEllipsis(n)` me `n <= 3` ho to bina `"..."` ke sirf `resize(n)` hota hai
(`n` me `"..."` fit nahi hota). `n > 3` par `n - 3` chars + `"..."`.

```cpp
#include <nova/String/Str.hpp>

nova::Str s("  Hello, World!  ");
s.trim().toLower().get();                  // "hello, world!"
nova::Str("hello_world").toPascalCase().get();   // "HelloWorld"
nova::Str("a,b,c").split(",").size();      // 3
nova::Str("hello").reverse().get();        // "olleh"
nova::Str("a b").urlEncode().get();        // "a%20b" (space -> %20, plus nahi)
nova::Str("42").toInt();                   // 42
nova::Str("Hello").padLeft(8, '.').get();  // "...Hello"
```

## nova::StringBuilder

Jab bahut saare tukde jodke ek string banani ho to ye ek hi buffer me likhta hai
(`Str::append` har baar string banata/uthata hai). `<<` stream style bhi chalta hai.

```cpp
#include <nova/String/StringBuilder.hpp>

nova::StringBuilder sb;
sb << "user=" << 42 << " name=" << std::string("nova");
sb.appendLine();
sb.append(3.14, 2);                        // "3.14"
std::string out = sb.str();                // no copy
std::string copy = sb.toString();          // copy
std::string moved = sb.take();             // move out, builder khali
```

Methods: `append(string / const char* / char / int / long long / double)`,
`appendLine`, `appendRepeated`, `insert(pos, s)`, `clear`, `reserve`, `size`, `empty`,
`str`, `toString`, `take`, `operator<<`.

## nova::StringView

String ka **bina copy** wala view. Jis text par ye point karta hai wo zinda rehna chahiye.

```cpp
#include <nova/String/StringView.hpp>

std::string line = "  hello world  ";
nova::StringView v(line);
v.trim().startsWith("hello");      // true, koi copy nahi
v.trim().split(' ');               // vector<StringView>
v.substr(2, 5).toString();         // std::string
```

Methods: `data`, `size`, `length`, `empty`, `at`, `front`, `back`, `substr`, `trim`,
`startsWith`, `endsWith`, `contains`, `indexOf`, `compare`, `equals`, `equalsIgnoreCase`,
`split(char)`, `toString`, `==`, `!=`, `<`.

Examples: `examples/str_example.cpp`, `examples/string_builder_example.cpp`,
`examples/string_view_example.cpp`

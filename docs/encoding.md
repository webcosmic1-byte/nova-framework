# Encoding

Header: `#include <nova/Encoding.hpp>` (ya alag-alag: `nova/Encoding/Base64.hpp`, ...)

Ek jagah: Base64, Base64Url, Hex, URL percent-encoding, HTML escape, Punycode.
Galat input par `nova::EncodingError` throw hota hai; `tryDecode()` / `isValid()` kabhi throw nahi karte.

## Base64 (RFC 4648)

```cpp
#include <nova/Encoding/Base64.hpp>

nova::Base64::encode("Hello");          // "SGVsbG8="
nova::Base64::decode("SGVsbG8=");       // "Hello"   (galat -> EncodingError)
nova::Base64::isValid("SGVsbG8=");      // true
nova::Base64::tryDecode(text, out);     // false = galat, kabhi throw nahi

nova::Base64::encode(data, size);       // (uint8_t*, size_t) overload
nova::Base64::encodedSize(10);          // 16
nova::Base64::decodedSize("SGVsbG8=");  // 5
```

`decode()` spaces / newlines ignore karta hai (MIME style line breaks chalte hain).

## Base64Url (RFC 4648 section 5)

```cpp
nova::Base64Url::encode("Hello");            // "SGVsbG8"   (padding nahi)
nova::Base64Url::encode("Hello", true);      // "SGVsbG8="
nova::Base64Url::decode("SGVsbG8");          // "Hello"
nova::Base64Url::decode("SGVsbG8=");         // "Hello"   (padding ho to bhi)
```

`+` -> `-`, `/` -> `_`. `decode()` standard alphabet (`+` `/`) bhi le leta hai.

## Hex

```cpp
#include <nova/Encoding/Hex.hpp>

nova::Hex::encode("Hi");                 // "4869"
nova::Hex::encodeUpper("Hi");           // uppercase (letters) -> "FFAB"
nova::Hex::decode("4869");               // "Hi"     (odd length / galat char -> EncodingError)
nova::Hex::isValid("4869");              // true
nova::Hex::digit('a');                   // 10, galat char -> -1
```

## Url (percent-encoding, RFC 3986)

```cpp
#include <nova/Encoding/Url.hpp>

nova::Url::encode("a b&c");              // "a%20b%26c"
nova::Url::encode("file/name.txt");      // "file%2Fname.txt"
nova::Url::encodePath("file/name.txt");  // "file/name.txt"   ('/' bachta hai)
nova::Url::decode("a%20b%26c");          // "a b&c"           ('+' waisa hi rehta hai)

nova::Url::encodeForm("a b");            // "a+b"    (form / query style)
nova::Url::decodeForm("a+b");            // "a b"
nova::Url::isValid("a%20b");             // true
```

`encode()` sirf unreserved rakhta hai: `A-Z a-z 0-9 - . _ ~`. Galat `%XX` -> `EncodingError`.

## Html

```cpp
#include <nova/Encoding/Html.hpp>

nova::Html::escape("<b>Tom & Jerry</b>");   // "&lt;b&gt;Tom &amp; Jerry&lt;/b&gt;"
nova::Html::escape("He said \"hi\"");       // "He said &quot;hi&quot;"
nova::Html::escapeAttribute(...);           // escape() jaisa hi

nova::Html::unescape("&lt;b&gt;&amp;&lt;/b&gt;");  // "<b>&</b>"
nova::Html::unescape("&#39;");                      // "'"
nova::Html::unescape("&#x27;");                     // "'"
nova::Html::unescape("&nbsp;");                     // U+00A0
```

`escape()` ye 5 badalta hai: `& < > " '`
`unescape()` named (`&amp; &lt; &gt; &quot; &#39; &apos; &nbsp; &copy; &reg; &trade; &hellip; &mdash; &ndash; &laquo; &raquo; &euro; &pound; &yen; &rupee;`) aur numeric (`&#65;`, `&#x41;`) dono samajhta hai. Jo naam nahi pata wo waisa hi rehta hai (throw nahi hota).

## Punycode (RFC 3492 + IDN)

```cpp
#include <nova/Encoding/Punycode.hpp>

nova::Punycode::encode("münchen");        // "mnchen-3ya"
nova::Punycode::decode("mnchen-3ya");     // "münchen"
nova::Punycode::toAscii("münchen.de");    // "xn--mnchen-3ya.de"
nova::Punycode::toUnicode("xn--mnchen-3ya.de");  // "münchen.de"
nova::Punycode::isAscii("abc");           // true
```

`toAscii()` / `toUnicode()` domain ko `.` par tod kar ek-ek label badalte hain —
already ASCII label ko chheda nahi jata. Input UTF-8 me hai; galat input -> `EncodingError`.

Example: `भारत.in` -> `xn--h2brj9c.in`

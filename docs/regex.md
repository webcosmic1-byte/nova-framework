# Regex

Header: `#include <nova/Regex.hpp>`

`std::regex` ka aasan wrapper, match groups ke saath. Galat pattern par throw nahi
hota: `ok()` false aur `error()` me message aata hai.

```cpp
#include <nova/Regex.hpp>

nova::Regex re("(\\d{4})-(\\d{2})-(\\d{2})");
re.matches("2026-12-25");             // poora match -> true
re.contains("date: 2026-12-25!");     // kahin bhi -> true
auto m = re.find("date: 2026-12-25!");
m.group(1);                           // "2026"
re.findAll("1-2 and 3-4").size();     // 2
re.replace("2026-12-25", "$3/$2/$1"); // "25/12/2026"
```

## Regex

`Regex(pattern, ignoreCase = false)`, `Regex::compile(pattern, ignoreCase)`,
`Regex::isValid(pattern, ignoreCase)`, `Regex::escape(text)`,
`pattern()`, `error()`, `ok()`, `isIgnoreCase()`.

Matching: `matches(text)` (poora), `contains(text)` / `search(text)`, `find(text)`
(pehla match + groups), `match(text)` (poora match + groups), `findAll(text)`,
`findAllText(text)`, `groups(text)`, `group(text, index)`, `count(text)`,
`replace(text, replacement)`, `replaceFirst(text, replacement)`, `split(text)`.

One-shot: `Regex::test(pattern, text)`, `Regex::firstMatch(pattern, text)`.

## RegexMatch

`matched` (bool), `position`, `length`, `groups` (`groups[0]` = poora match),
`size()`, `empty()`, `group(i)`, `operator[](i)`, `hasGroup(i)`, `text()`.

Example file: `examples/regex_example.cpp`

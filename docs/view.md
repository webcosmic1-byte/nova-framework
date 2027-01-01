# Views: Template, View, CppTemplate

Headers:
`#include <nova/View/Template.hpp>`
`#include <nova/View/View.hpp>`
`#include <nova/View/CppTemplate.hpp>`

## nova::Template — Blade-style templates

```cpp
#include <nova/View/Template.hpp>

nova::Template tpl("views");
tpl.render("<h1>{{ $title }}</h1>", nova::Json::object({{"title", "Hi"}}));
tpl.renderNamed("home", data);        // views/home.nova (.tpl / .html bhi chalega)
```

Syntax:

| Syntax | Kya karta hai |
|---|---|
| `{{ $name }}` | value, HTML-escaped |
| `{!! $html !!}` | value, raw (no escape) |
| `{{-- comment --}}` | comment hata diya jata hai |
| `@if($n > 3) ... @elseif(...) ... @else ... @endif` | if / elseif / else |
| `@foreach($items as $item) ... @endforeach` | loop |
| `@foreach($items as $key => $value) ... @endforeach` | key/value loop |
| `@for($i = 0; $i < 5; $i++) ... @endfor` | for loop |
| `@while($n > 0) ... @endwhile` | while loop |
| `@set($x = 10)` | variable set |
| `@include('partial')` | views/partial.nova ko isi data ke saath |
| `@json($obj)` | Json dump (escaped) |
| `@section('name', $value)` | inline section — **data** hai, `@yield` / `@show` par escape hota hai |
| `@section('name') ... @endsection / @show / @append / @overwrite` | block section — body HTML hai, escape nahi hota |
| `@yield('name', 'default')` | section print karo (inline section escape hota hai) |
| `@extends('layout')` | child ke sections layout me jaate hain |

Escape niyam: `@section('title', $userInput)` se bana section **data** maana jata hai,
isliye layout me `@yield('title')` aur `@section('title') ... @show` **dono** use
HTML-escape karke chhaapte hain (`setEscape(false)` karne par raw). Block
`@section('x') <b>html</b> @show` ka body HTML hai — wo escape nahi hota.

Expressions: `$name`, `$user.name`, `$items[0]`, `$loop.index`, `$loop.first`,
`$loop.last`, operators `== != < <= > >= && || ! + - * / % ( )`,
functions `count($x)`, `length($x)`, `upper($x)`, `lower($x)`, `trim($x)`, `json($x)`,
`empty($x)`.

Config: `setPath(dir)`, `setExtension(ext)`, `setExtensions(list)`
(default order: `.nova`, `.tpl`, `.html`), `setEscape(bool)` (default true).

Render: `render(source, data)`, `renderFile(file, data)`, `renderNamed(name, data)`,
`filePath(name)`, `exists(name)`.

Static helpers: `Template::escape(text)`, `unescape`, `validate(source, &err)`,
`variables(source)`, `stripComments`, `hasDirective(source, name)`,
`evaluate(expr, data)`, `evaluateText(expr, data, escape)`, `text(value)`,
`setCsrfToken` / `csrfToken`, `helper(name, fn)` (template se C++ function bulao).

Galat syntax -> `nova::TemplateError`.

## nova::View — template + data

```cpp
#include <nova/View/View.hpp>

nova::View::setPath("views");
nova::View page("home");                       // views/home.nova
page.with("title", "Nova").with("items", items);
std::string html = page.render();
nova::Http::Response res = page.toResponse();  // 200 + text/html

nova::View::share("appName", "My Site");       // har view me milega

// route handler me seedha:
res = nova::view("home", {{"title", "Nova"}});
```

Data: `with(key, value)`, `with(Json)`, `set`, `without(key)`, `clearData()`, `has`,
`get(key, default)`, `data()`, `dataCount()`, `name()`, `setName`.
Shared: `share(key, value)`, `share(Json)`, `shared()`, `clearShared()`.
Config: `setPath`, `path`, `setExtension`, `templateEngine()`, `reset()`.
Render: `render()`, `render(templateEngine)`, `toResponse(status)`, `exists()`,
`View::make(name, data)`.

## nova::CppTemplate — HTML me `@cpp{ ... }` blocks

HTML template ke andar C++ likh sakte ho; build ke waqt wo `.cpp` ban jaata hai.

```cpp
#include <nova/View/CppTemplate.hpp>

std::string code = nova::CppTemplate::compileToCpp(source, options);
std::string code2 = nova::CppTemplate::compileFileToCpp("views/home.nova", options);
```

Options (`CppTemplateOptions`): `functionName` (default `render`), `namespaceName`,
`sourceName`, `includePrologue` (default true).

Generated function: `std::string render(const nova::Json& data)`. Uske andar available:
`out` (`std::string`), `data` (`const nova::Json&`), `esc(s)` (HTML escape),
`str(v)` (Json -> display string).

Checks: `validate(source, &err)`, `hasCppBlocks(source)`, `cppBlockCount(source)`.
Helpers: `namespaceFromPath("views/home.html")` -> `"views_home_html"`,
`cppStringLiteral(text)`.

CLI (repo ka `nova-tpl` tool):

```bash
./build/nova-tpl views/home.nova -o build/home_tpl.cpp
```

Examples: `examples/template_example.cpp`, `examples/view_example.cpp`,
`examples/cpp_template_example.cpp`

## `#line` directives — compiler error template file par dikhe

`compileToCpp()` ab har part se pehle ek `#line <templateLine> "<sourceName>"`
likhta hai, isliye generated `.cpp` compile karte waqt error **template file +
line** par dikhti hai (build/ me pade generated file par nahi).

```cpp
nova::CppTemplateOptions opts;
opts.namespaceName = "views";
opts.sourceName   = "views/home.nova";        // #line me yahi naam aata hai
std::string code = nova::CppTemplate::compileToCpp(source, opts);
// ...
// #line 7 "views/home.nova"
//         out += "<li>" + esc(str(item)) + "</li>";
```

- `@cpp{ ... }` block ke **har source line** ka apna `#line` hota hai, to block ke
  andar ki galti bhi exact template line par point karti hai.
- Function ke tail se pehle mapping wapas generated file par aa jaati hai:
  `#line <nextGeneratedLine> "<generatedName>"` (default `nova_generated.cpp`),
  taaki `return out;` / scaffolding template ko blame na ho.
- `sourceName` khali ho to `"<template>"` use hota hai.
- Options: `lineDirectives` (default `true`) — `false` kar do to koi `#line`
  nahi likha jata; `generatedName` (default `nova_generated.cpp`).
- CLI: `nova-tpl views/home.nova -o home_tpl.cpp --no-line-directives`

## `nova_add_views()` — CMake se ek line me templates jodo

`cmake/NovaViews.cmake` me `nova_add_views()` hai. Repo ke andar
(`CMakeLists.txt` khud ise include karta hai) aur installed Nova me bhi available
hai (`NovaConfig.cmake` include karta hai).

```cmake
include(cmake/NovaViews.cmake)          # installed Nova me automatic

add_executable(app main.cpp)
target_link_libraries(app PRIVATE Nova::nova)

# home.nova -> namespace `home`, function `render(const nova::Json&)`
nova_add_views(app views/home.nova views/about.nova)
```

Signature:

```cmake
nova_add_views(<target> <view.nova> [<view2.nova> ...]
               [NAMESPACE <ns>] [FUNCTION <name>]
               [OUTPUT_DIR <dir>] [TOOL <nova-tpl executable>])
```

- Har view ke liye `add_custom_command` chalti hai jo
  `<OUTPUT_DIR>/<name>_tpl.cpp` banati hai (DEPENDS: template file + tool),
  aur wo `.cpp` target ke sources me add hote hain; `OUTPUT_DIR` target ke
  include dirs me chala jata hai.
- Defaults: `OUTPUT_DIR` = `${CMAKE_CURRENT_BINARY_DIR}/nova_views`,
  `FUNCTION` = `render`, `NAMESPACE` = file ke naam se (`home.nova` -> `home`,
  wahi rule jo `nova-tpl` use karta hai), `TOOL` = in-tree `nova-tpl` target,
  warna PATH me installed `nova-tpl`.
- `NAMESPACE` dene par saare views usi namespace me jaate hain; ek se zyada
  views ke liye alag-alag namespace chahiye to default (file ke naam se) rakho.

```cpp
// views/home.nova -> namespace home
namespace home { std::string render(const nova::Json& data); }
```

## Dev-mode missing-key warning

Galti se `{{ $nmae }}` likh do to dev me chup-chaap khali output aata tha. Ab
(default OFF) on karke warn kar sakte ho:

```cpp
#include <nova/View/Template.hpp>

nova::Template::setMissingKeyWarning(true);      // dev mode
nova::Template::setMissingKeyHandler([](const std::string& key) {
    std::fprintf(stderr, "template: missing key %s\n", key.c_str());
});

nova::Template tpl;
std::string out = tpl.render("{{ $nmae }}", nova::Json::object());  // "" + warning "nmae"

nova::Template::missingKeyCount();   // 1
nova::Template::missingKeys();       // {"nmae"}
nova::Template::clearMissingKeys();
```

- API: `setMissingKeyWarning(bool)`, `missingKeyWarning()`,
  `setMissingKeyHandler(std::function<void(const std::string&)>)`,
  `missingKeys()`, `missingKeyCount()`, `clearMissingKeys()`.
- Default handler `nova::Log::warn("template: missing key <key>")` hai.
- Check wahin hota hai jahan `$variable` resolve hota hai, isliye **interpreter
  aur compiled (nova-tpl) dono** me kaam karta hai — compiled code bhi
  `nova::Template::evaluateText()` se guzarta hai.
- `{{ $user.name }}` me `user` hi data me nahi hai to key `"user"` record hoti hai.
- Data object na ho (scalar/array) to koi warning nahi.

## Parity: interpreter vs compiled

`tests/View/ViewParityTest.cpp` + `tests/View/fixtures/*.nova` — dono engine ka
output byte-identical hona chahiye. Fixtures sirf shared subset use karte hain
(text, `{{ $expr }}`, `{!! $expr !!}`, `{{-- comment --}}`); `@if` / `@foreach`
sirf interpreter me hain, isliye parity fixtures me nahi.
Fixtures ko `nova_add_views()` hi compile karta hai, to ye test CMake function
ko bhi cover karta hai.

## Editor / GitHub par colour

`.nova` extension kisi editor ko by default nahi pata hoti, isliye file plain text
dikhti hai. Do cheezein repo me hain:

- **GitHub**: `.gitattributes` me `*.nova linguist-language=Blade` — GitHub isko Blade
  ki tarah highlight karta hai (syntax hamare jaisa hi hai).
- **VS Code**: `tools/vscode-nova/` ek chhoti extension hai (language id `nova`,
  TextMate grammar `syntaxes/nova.tmLanguage.json`, brackets/indent config, 15 snippets).
  Install karne ke steps uske `README.md` me hain. `.vscode/settings.json` `*.nova` ko
  `nova` language associate karta hai.

Grammar me HTML built-in `text.html.basic` se aata hai; `{{ }}`, `{!! !!}`, `{{-- --}}`
aur `@directive(...)` apne rules se highlight hote hain.

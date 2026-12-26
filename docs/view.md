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

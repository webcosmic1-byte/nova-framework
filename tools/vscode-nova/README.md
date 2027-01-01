# Nova Template — VS Code extension

nova-framework ke `.nova` templates (Blade-style) ke liye syntax highlighting,
brackets/auto-close, indentation aur snippets.

## Kya highlight hota hai

| Syntax | Colour |
|---|---|
| `<h1>...</h1>` (HTML) | built-in HTML grammar |
| `{{ $name }}` | embedded expression (variable, string, number, function, operator) |
| `{!! $html !!}` | raw expression |
| `{{-- note --}}` | comment |
| `@if(...)`, `@foreach(...)`, `@include('x')` | directive + `(...)` ke andar expression |
| `@endif`, `@else`, `@show` | directive keyword |

## Install (bina marketplace)

1. Is folder (`tools/vscode-nova`) ko VS Code ke extensions folder me copy karo,
   folder ka naam `nova-template-0.1.0` rakho:
   - Windows: `%USERPROFILE%\.vscode\extensions\nova-template-0.1.0`
   - Linux/macOS: `~/.vscode/extensions/nova-template-0.1.0`
2. VS Code restart karo (ya `Developer: Reload Window`).
3. Koi `.nova` file kholo — status bar me **Nova Template** dikhega.

Ya VSIX bana kar: `npx @vscode/vsce package` (is folder me) → `nova-template-0.1.0.vsix`
→ VS Code me Extensions → `...` → **Install from VSIX**.

## Snippets

`{{`, `{!!`, `{{--`, `@if`, `@ifelse`, `@foreach`, `@foreachkv`, `@for`, `@while`,
`@extends`, `@section`, `@yield`, `@include`, `@json`, `@set`.

## Files

- `package.json` — extension manifest (language id `nova`, `.nova` extension)
- `syntaxes/nova.tmLanguage.json` — TextMate grammar (scope `text.html.nova`)
- `language-configuration.json` — comments, brackets, auto-close, indent rules
- `snippets/nova.json` — snippets

Grammar TextMate/Oniguruma format me hai, isliye Sublime Text / TextMate me bhi
seedha use ho sakta hai.

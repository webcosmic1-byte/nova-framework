# Live template directives (nova::Live)

Header: `#include <nova/Live/Directives.hpp>` (engine khud include karta hai —
aapko sirf `nova/View/Template.hpp` chahiye)

Ye directives `nova::Template` (Blade-style engine) me `nova::Live` ke liye
add ki gayi hain. Sab `Template::render`, `renderNamed`, layouts (`@extends`),
`@section`, `@include`, `@if` aur `@foreach` ke andar waise hi chalte hain
jaise baaki Blade directives.

## Ek nazar me

| Directive | Kya karta hai | Example |
|---|---|---|
| `@live('name', ['prop' => value])` | registry se component banao, props do, `mount()` chalao, `<div wire:id wire:snapshot wire:name>` root print karo | `@live('counter', ['count' => 3, 'label' => 'Hi'])` |
| `@live('name')` | bina props ke component | `@live('counter')` |
| `@livewire('name', [...])` | `@live` ka hi alias (Livewire jaisa naam) | `@livewire('counter', ['count' => 1])` |
| `@this` | JS me current component ka `$wire` | `onclick="@this.increment()"` → `onclick="$wire.increment()"` |
| `@entangle('prop')` | JS me us prop ka two-way binding expression | `<input x-model="@entangle('query')">` → `x-model="$wire.entangle('query')"` |
| `@script ... @endscript` | per-component JS; page ke aakhir me ek hi baar `<script data-live-script>` me | `@script('counter')window.c = 0;@endscript` |
| `@assets ... @endassets` | asset block (CSS/JS tags); page par ek hi baar, jaisa likha hai waisa | `@assets<link rel="stylesheet" href="/live.css">@endassets` |
| `@teleport('selector') ... @endteleport` | body ko `<div wire:teleport="selector">` me wrap karta hai | `@teleport('#modal')<p>Hi</p>@endteleport` |
| `@persist('name') ... @endpersist` | body ko `<div wire:persist="name">` me wrap karta hai | `@persist('player')<audio></audio>@endpersist` |
| `@island ... @endisland` | `<div wire:island>` — optimisation marker (neeche dekhein) | `@island<p>stat</p>@endisland` |
| `@liveStyles` | chhota default `<style>` (loading/dirty/offline classes) | `<head>@liveStyles</head>` |
| `@liveScripts` | client runtime: `nova::Live::scriptTag()` | `<body>...@liveScripts</body>` |

## Setup — registry dena zaroori hai

`@live` component dhundhne ke liye `nova::Live::LiveRegistry` use karta hai.
Engine ko wo registry `nova::Live::directives::setRegistry()` se milti hai:

```cpp
#include <nova/Live/Directives.hpp>
#include <nova/Live.hpp>          // LiveRegistry + Component

nova::Live::LiveRegistry registry;
registry.add("counter", [] { return std::make_shared<CounterComponent>(); });
nova::Live::directives::setRegistry(&registry);   // ek baar, app start me

nova::Template tpl("views");
std::string html = tpl.renderNamed("page", data);
```

Registry pointer process-wide (thread-safe nahi) hai — ek hi baar set karo.
Na set karo to `@live` "registry me nahi mila" wala error deta hai.

## `@live` — component render karna

```html
@live('counter', ['count' => 3, 'label' => 'Hi'])
@live('counter')
@livewire('counter', ['count' => 1])      {{-- @live ka alias --}}
```

* Naam aur props dono **template expressions** hain, isliye variable bhi
  chalega: `@live($which, ['count' => $n])`.
* Props ek keyed array literal hai (`['prop' => value]`): string, number,
  `true`/`false`, nested array — sab chalte hain, kyunki props wahi expression
  engine evaluate karta hai jo `{{ }}` use karta hai.
* Props positional array (`[1, 2]`) ho to saaf `TemplateError` aata hai —
  props ka naam hona chahiye.
* Andar ka flow: `registry.create(name)` → `setName(name)` → props `set()` →
  `mount()` → `renderComponentHtml(component)` → output me
  `<div wire:id="..." wire:snapshot="..." wire:name="...">...</div>`.
* **Nested `@live` chalta hai**: ek component ke apne template me doosra
  `@live('inner')` likh sakte ho. Recursion ki hadd 32 hai — component khud
  ko render kare to `TemplateError` aata hai (hang nahi hota).

### Unknown component: default = error, option se marker

Default me `TemplateError` throw hota hai (message me component ka naam aur
"registry" lafz hota hai). Page ko tode bina marker chahiye to option off kar do:

```cpp
nova::Live::directives::Options opts;
opts.throwOnMissing = false;               // default true
nova::Live::directives::setOptions(opts);
```

Phir output me ye HTML comment aata hai:

```html
<!-- nova::Live: component "nope" nahi mila -->
```

(Ye choice jaan-boojh kar li gayi hai: default par chup-chaap kuch na render
karna debugging me sabse zyada pareshan karta hai.)

## `@this` aur `@entangle` — JS expressions

`@this` = `$wire`. Inline handlers me seedha use karo:

```html
<button onclick="@this.increment()">+</button>
<!-- -> <button onclick="$wire.increment()">+</button> -->
```

`@entangle('prop')` = `$wire.entangle('prop')` — Alpine/JS binding ke liye:

```html
<input x-model="@entangle('query')">
<!-- -> <input x-model="$wire.entangle('query')"> -->
```

`@entangle` ka argument expression hai, isliye `@entangle($prop)` bhi chalta
hai. Dono directives **raw** output dete hain (HTML-escape nahi hota).

## `@script ... @endscript`

Per-component JS. Body **raw** hai (uske andar `{{ }}` ya `@if` parse nahi
hote — wo JS hai, template nahi).

```html
@script
window.__counter = window.__counter || 0;
@endscript
```

* Body page ke **aakhir** me, ek `<script data-live-script>` tag me emit hota
  hai — jahan likha tha wahan nahi.
* **Dedupe**: do instance (ya do baar) aane par bhi ek hi baar. Key kaise banti hai:
  1. naam diya ho to usse — `@script('counter') ... @endscript`
  2. warna abhi jo component render ho raha hai uske naam se (yaani `@live`
     ke andar wale `@script` automatically us component ke naam se dedupe
     hote hain — do instance, ek hi script)
  3. warna code ke hash se (bilkul same code do baar → ek hi baar)
* `@endscript` missing ho to `TemplateError`.
* Sirf top-level page render ke aakhir me emit hota hai; `@include` / layout
  jaise nested render usi page ke collector me jodte hain.
* Render fail ho jaye (koi bhi `TemplateError`) to collector saaf ho jata hai —
  agla render purane blocks nahi le jata.

## `@assets ... @endassets`

Wahi dedupe/page-collector niyam, par body **jaisi hai waisi** emit hoti hai
(koi `<script>` wrapper nahi), taaki `<link rel="stylesheet">` ya
`<script src="...">` dono kaam karein:

```html
@assets<link rel="stylesheet" href="/live.css">@endassets
```

Emission order: pehle saare `@assets` blocks, phir `@script` blocks.

## `@teleport('selector') ... @endteleport`

```html
@teleport('#modal')<p>Ye modal me jayega</p>@endteleport
<!-- -> <div wire:teleport="#modal"><p>Ye modal me jayega</p></div> -->
```

Sirf wrapper div render hota hai — **DOM me move karna client ka kaam hai**
(client runtime `wire:teleport` dekh kar node ko us selector wale element me
le jata hai). Server ke liye content normal HTML hi hai. Selector
HTML-escape hokar attribute me jata hai. Andar template (loops, `{{ }}`,
nested `@live`) chalta hai.

## `@persist('name') ... @endpersist`

```html
@persist('player')<audio src="/a.mp3" controls></audio>@endpersist
<!-- -> <div wire:persist="player"><audio ...></audio></div> -->
```

Livewire ka persist: is naam wale block ko client re-render par utha kar naya
HTML ke upar rakh deta hai (jaise chal raha audio player). Server sirf
`<div wire:persist="name">` wrapper banata hai.

## `@island ... @endisland`

```html
@island<p>{{ $stats }}</p>@endisland
<!-- -> <div wire:island><p>...</p></div> -->
```

Livewire 4 islands: ye ek **optimisation marker** hai — client is div ke
andar ke hisse ko alag se patch/refresh kar sakta hai (poora parent component
dobara render kiye bina). Server-side koi extra kaam nahi hota, sirf
`wire:island` attribute wala div. Nest bhi chal sakta hai.

## `@liveStyles` aur `@liveScripts`

```html
<!doctype html>
<html>
<head>
  @liveStyles
</head>
<body>
  @live('counter', ['count' => 0])
  @liveScripts
</body>
</html>
```

* `@liveStyles` — chhota default `<style data-live-styles>`:
  `[wire\:loading]` (aur `.delay`, `.inline-block`, `.block`, `.flex`,
  `.table`, `.grid`, `.inline-flex`, `.inline-table`), `[wire\:offline]` aur
  `[wire\:dirty]` (input/textarea/select ke alawa) chhup jate hain. Apni CSS
  chahiye to isko na likho aur khud define karo.
* `@liveScripts` — `nova::Live::scriptTag()` (client agent ki
  `include/nova/Live/Assets.hpp`). Script runtime tag ke saath aata hai,
  page me ek hi baar likho.

## `wire:*` attributes

Engine `wire:` wale attributes ko **chhoota hi nahi** — wo plain HTML text
hain. `wire:id`, `wire:key`, `wire:click`, `wire:model.live.debounce.300ms`,
`wire:loading`, `wire:target`, `wire:poll.5s`, `x-on:click` — sab jaisa likha
hai waisa hi nikalte hain, `@if` ke andar bhi aur `{{ }}` ke aas-paas bhi:

```html
<div wire:id="a" wire:poll.5s="tick">
  @if($on)<span wire:loading wire:target="save">{{ $name }}</span>@endif
  <input wire:model.live.debounce.300ms="q">
</div>
```

## Compiled templates (CppTemplate) ke saath

Ye directives sirf interpreter (`Template::render` / `renderNamed`) me
chalte hain. `@cpp{ ... }` (CppTemplate) se compile karne par saaf error
aata hai — "`@live` CppTemplate me nahi chalta" — chup-chaap literal text
nahi ban jata.

## Poora example

```cpp
#include <nova/Live/Directives.hpp>
#include <nova/Live.hpp>
#include <nova/View/Template.hpp>

class Counter : public nova::Live::Component {
public:
    std::string render() override
    {
        nova::Template tpl;
        nova::Json data = nova::Json::object();
        data["count"] = get("count");
        return tpl.render(
            "<button wire:click=\"inc\" onclick=\"@this.increment()\">{{ $count }}</button>"
            "@script('counter')window.__counter = 0;@endscript",
            data);
    }
};

int main()
{
    nova::Live::LiveRegistry registry;
    registry.add("counter", [] { return std::make_shared<Counter>(); });
    nova::Live::directives::setRegistry(&registry);

    nova::Template tpl;
    std::cout << tpl.render("@live('counter', ['count' => 3])") << "\n";
    // <div wire:id="..." wire:snapshot="..." wire:name="counter">
    //   <button wire:click="inc" onclick="$wire.increment()">3</button></div>
    // <script data-live-script>window.__counter = 0;</script>
}
```

## Files

| File | Kya hai |
|---|---|
| `include/nova/Live/Directives.hpp` | public helpers + config (`setRegistry`, `setOptions`, `resetPage`, ...) |
| `src/Live/Directives.cpp` | implementation (registry lookup, page collector, `@script` dedupe) |
| `include/nova/Live/_CoreFallback.hpp` | fallback core — sirf tab jab `Component.hpp`/`Live.hpp` mojood na ho |
| `include/nova/Live/_AssetsFallback.hpp` | fallback `scriptTag()` — sirf tab jab `Assets.hpp` mojood na ho |
| `src/View/Template.cpp` | engine hooks (parser nodes + render cases) |
| `tests/Live/LiveDirectivesTest.cpp` | 95 checks |
| `examples/live_directives.cpp` | chalta-phirta demo |

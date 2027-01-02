# Live extras — uploads, pagination, URL sync, lazy, authorise, testing

`nova::Live` ke wo hisse jo component core se alag hain: file uploads,
pagination, query-string sync, lazy components, authorisation gates aur
`LiveTest`. Sab headers `#include <nova/Live/....hpp>` se aate hain.

```cpp
#include <nova/Live/Upload.hpp>      // TemporaryUpload, validateUpload, store
#include <nova/Live/Pagination.hpp>  // WithPagination, links()
#include <nova/Live/Url.hpp>         // UrlBindings, applyQueryString, queryString
#include <nova/Live/Lazy.hpp>        // renderLazy, lazyLoadedHtml
#include <nova/Live/Authorize.hpp>   // gates + 403 effect
#include <nova/Live/Testing.hpp>     // LiveTest
```

> **Core se rishta.** Ye headers `include/nova/Live/CoreCompat.hpp` ke
> through core ka `Component` / `handleUpdate()` / `renderComponentHtml()`
> lete hain. Asli core header (`<nova/Live/Component.hpp>`) maujood ho to
> wahi use hota hai; na ho to `CoreStub.hpp` ka chhota fallback — jab tak
> core repo me nahi aata, extras akele compile + test ho jaate hain.
> Core aa jane par kuch badalne ki zaroorat nahi (`__has_include` khud
> switch kar deta hai).

---

## 1. File uploads — `nova::Live::Upload`

Transport `/live/upload` par multipart leta hai, file ko temp folder me
rakhta hai, aur us property me ek descriptor JSON daal deta hai:

```json
{"name":"photo.png","tmp":"/tmp/nova-up-123","size":1234,"mime":"image/png","error":""}
```

`TemporaryUpload` wahi descriptor hai, typed form me.

```cpp
// component ke action me — transport ne "photo" property bhar di hai
auto result = nova::Live::handleUploaded(*this, "photo", get("photo"), "image|mimes:png|max:2048");
if (!result.ok) {
    setMessages("photo", std::vector<std::string>{result.firstError()});
    return nova::Json(false);
}
const nova::Storage::Disk disk("/var/www/storage/app");
const std::string key = nova::Live::store(nova::Live::TemporaryUpload::fromJson(get("photo")),
                                         disk, "uploads", "cover.png");
nova::Live::cleanup(nova::Live::TemporaryUpload::fromJson(get("photo")));   // temp file hata do
```

Rules (`'|'` se jude, `std::vector<std::string>` bhi de sakte ho):

| Rule | Matlab |
|---|---|
| `required` | file honi chahiye |
| `nullable` | khaali ho to baaki rules chhod do |
| `image` | bytes sach me image hone chahiye (magic bytes se, extension se nahi) |
| `mimes:jpg,png` | extension ya detected format in me se ho (`jpeg` = `jpg`) |
| `max:1024` | size KB me max |
| `min:1` | size KB me min |
| `dimensions:min_width=100,min_height=100,max_width=2000,max_height=2000` | image ke dimensions |

### API

| Cheez | Kya karta hai |
|---|---|
| `struct TemporaryUpload { name, tmp, size, mime, error }` | descriptor; `ok()`, `empty()`, `extension()`, `readBytes(out)` |
| `TemporaryUpload::toJson()` / `fromJson(json)` | descriptor JSON <-> value |
| `bool isUpload(const Json&)` | value upload descriptor jaisi dikhti hai? |
| `UploadValidation validateUpload(upload, rules)` | `.ok`, `.errors` (rule -> message), `.firstError()`, `.has(rule)`, `.toJson()` |
| `std::string store(upload, disk, path = "uploads", newName = "")` | temp file disk par; stored key lautata hai (naam sanitise + unique hota hai) |
| `std::string temporaryUrl(upload, baseUrl = "/live/temp", secret = "", ttlSeconds = 3600)` | secret khali -> `/live/temp?path=...`; secret diya -> `SignedUrl` wala signed URL |
| `bool cleanup(upload)` | temp file hata do (pehle se gayab ho to bhi `true`) |
| `UploadValidation handleUploaded(component, property, descriptor \| upload, rules = "")` | property me descriptor set karta hai aur rules chalata hai |

`store()` fail hone par (error wala upload, ya temp file gayab) `nova::Storage::StorageError`
throw karta hai. `handleUploaded()` errors ko component me nahi bhejta — result me
lautata hai (core ke `setMessages()` ka shape alag ho sakta hai, isliye).

---

## 2. Pagination — `nova::Live::Pagination`

Inheritance nahi, composition — component ek member rakhta hai.

```cpp
class PostsComponent : public nova::Live::Component {
public:
    nova::Live::WithPagination pagination{10};   // 10 per page

    PostsComponent()
    {
        addAction("setPage", [this](const std::vector<nova::Json>& p) {
            pagination.setPage(p.empty() ? 1 : p[0].toInt());
            return nova::Json(static_cast<long long>(pagination.page()));
        });
    }

    std::string render() override
    {
        nova::QueryBuilder qb = db.table("posts").orderBy("id", "desc");
        const auto page = pagination.paginate(qb);
        // page.rows -> nova::ResultSet, page.meta -> total/page/lastPage/from/to
        return "<ul>...</ul>" + pagination.links();
    }
};
```

`links()` ka HTML (sirf jab ek se zyada page hon):

```html
<nav class="live-pagination" role="navigation" aria-label="Pagination">
  <span class="live-page live-page-prev is-disabled" aria-disabled="true">&laquo; Previous</span>
  <span class="live-page is-active" aria-current="page">1</span>
  <a href="#" class="live-page" wire:click="setPage(2)">2</a>
  <a href="#" class="live-page live-page-next" wire:click="setPage(2)">Next &raquo;</a>
</nav>
```

### API

| Member | Kya karta hai |
|---|---|
| `WithPagination(perPage = 10, pageName = "page")` | default 10 per page |
| `setPage(int)` | page set (1 se chhota -> 1) |
| `page()` / `perPage(n)` / `perPage()` | page padho / per-page badlo |
| `resetPage()` | wapas page 1 |
| `pageName()` / `pageName("p")` | query string me iska naam |
| `action("gotoPage")` / `actionName()` | `links()` me `wire:click` ka action naam (default `setPage`) |
| `paginate(nova::QueryBuilder&)` | `PaginatedPage{rows, meta}` — pehle `count()`, phir `limit()` + `offset()` |
| `links()` / `links("action")` | HTML; ek hi page ho to khaali string |
| `meta()` / `hasPages()` | aakhri `paginate()` ka `PaginationMeta` |

`PaginationMeta`: `total`, `page`, `perPage`, `lastPage`, `from`, `to` +
`hasPages()`, `hasMore()`, `onFirstPage()`, `onLastPage()`, `toJson()`.
Page range se bahar ho to `paginate()` use `lastPage` par clamp kar deta hai.

---

## 3. URL / query-string sync — `nova::Live::Url`

Component ki properties ko `?q=...&page=2` se jodna. Binding ka table extras
ke paas hai (component `id()` se keyed), isliye core me `urlSync()` jaisa
method na ho to bhi chalta hai.

```cpp
class SearchComponent : public nova::Live::Component {
public:
    nova::Live::WithPagination pagination{10};

    SearchComponent() { addProperty("search", nova::Json("")); addProperty("sort", nova::Json("id")); }

    void mount() override
    {
        nova::Live::UrlBindings::bind(*this, "search", "q");            // ?q=hello -> search
        nova::Live::UrlBindings::bind(*this, "sort", "sort", true);     // default bhi URL me
        nova::Live::UrlBindings::bindPage(*this, pagination, "page");   // ?page=2 -> setPage(2)
        nova::Live::UrlBindings::setHistoryMode(*this, nova::Live::UrlBindings::HistoryMode::Push);
    }
};

// HTTP handler me, mount() se pehle:
nova::Live::applyQueryString(component, request);        // ?q=hello&page=2
std::string qs = nova::Live::queryString(component);     // "?q=hello&sort=id&page=2"
```

- Order = `bind()` ka order (stable), values percent-encoded (`nova::Url`).
- Default value wali property skip hoti hai — jab tak `keepDefault = true` na ho.
- Property ka type number/boolean ho to query string ki value usi type me convert hoti hai.

### API

| Cheez | Kya karta hai |
|---|---|
| `UrlBindings::bind(component, property, alias = "", keepDefault = false)` | property <-> query param (default = bind ke waqt ki value) |
| `UrlBindings::bindPage(component, pagination, alias = "page")` | pagination ka page bhi URL me |
| `UrlBindings::setHistoryMode(component, HistoryMode::Push\|Replace)` | client history API ka mode (default `Replace`) |
| `UrlBindings::historyMode(component)` / `historyModeName(mode)` | `Push`/`Replace`, `"push"`/`"replace"` |
| `UrlBindings::boundProperties(component)` | bound property ke naam |
| `UrlBindings::meta(component)` | `{"mode":"replace","query":"?q=x","properties":["search"]}` |
| `UrlBindings::clear(component)` | binding hatao |
| `applyQueryString(component, const nova::Http::Request&)` | `request.query()` se properties + page bharta hai |
| `queryString(component)` | `"?a=1&b=2"` (kuch nahi -> `""`) |
| `historyMode(component)` | `"push"` / `"replace"` |

---

## 4. Lazy components — `nova::Live::Lazy`

Pehle placeholder, `wire:init` par asli HTML.

```cpp
class HeavyComponent : public nova::Live::Component {
public:
    HeavyComponent()
    {
        addProperty("ready", nova::Json(false));
        addAction("__liveLoad", [this](const std::vector<nova::Json>&) {
            set("ready", true);
            return nova::Json(nova::Live::lazyLoadedHtml(*this));   // asli HTML
        });
    }
    std::string render() override
    {
        if (get("ready").toBool()) return "<div class=\"real\">Asli content</div>";
        return nova::Live::renderLazy(*this);
    }
};
```

`renderLazy()` ka output:

```html
<div wire:id="c-1a2b3c" wire:name="HeavyComponent" wire:snapshot="{...escaped...}"
     wire:init="__liveLoad"><div class="live-placeholder">Load ho raha hai...</div></div>
```

Transport/client ke liye:

1. Markup me `wire:init="__liveLoad"` dikhe (ya `isLazyMarkup(html)` true ho) to
   wahi snapshot le kar ek wire request bhejo:
   `calls: [{"method":"__liveLoad","params":[]}]`.
2. `data-lazy-delay` attribute ho to utne ms ruk kar bhejo.
3. Response ke `effects.html` se placeholder replace kar do — `wire:id` wahi rehta
   hai, isliye DOM patch seedha lag jaata hai.

### API

| Cheez | Kya karta hai |
|---|---|
| `struct LazyOptions { placeholderHtml, delayMs, loadingText }` | placeholder markup aur delay |
| `renderLazy(component, options = {})` | placeholder markup (`wire:init="__liveLoad"`) |
| `lazyLoadedHtml(component)` | asli HTML (`renderComponentHtml()`) |
| `registerLazyLoadAction(component)` | `__liveLoad` action register kar deta hai (mount me ek line) |
| `isLazyMarkup(html)` | markup lazy placeholder hai? |

---

## 5. Authorisation — `nova::Live::Authorize`

Named gates (bool lautane wale functions) + 403-style effect.

```cpp
// app boot
nova::Live::Authorize::add("can-delete", [](const nova::Json& ctx) {
    return currentUser().id == ctx.toLong();
});
nova::Live::Authorize::add("see", [](const nova::Json&) { return loggedIn(); });

// component me
addAction("delete", [this](const std::vector<nova::Json>&) {
    if (!nova::Live::authorize(*this, "can-delete", get("post"))) {
        return nova::Live::Authorize::forbidden("Ye post delete nahi ho sakta.");
    }
    // ... asli kaam
    return nova::Json("deleted");
});

void mount() override
{
    if (!nova::Live::canSee(*this)) nova::Live::deny(*this, "Dikhane ki ijaazat nahi");
}
```

`Authorize::forbidden()` ka payload `effects.returns` me jaata hai:

```json
{"ok":false,"status":403,"error":"Forbidden","message":"Ye post delete nahi ho sakta.",
 "errors":{"authorization":["Ye post delete nahi ho sakta."]}}
```

Test me: `LiveTest::...assertForbidden()` — wo `effects.forbidden`, `effects.status == 403`
ya kisi bhi return value me `status: 403` dekh kar pakad leta hai.

> Core ka `handleUpdate()` authorise ke baare me kuch nahi jaanta, isliye check
> component ke andar hota hai aur effect bhi wahi se banta hai. Transport ko
> poora response 403 banana ho to `Authorize::applyForbidden(effects, "...")`
> effects par seedha laga do.

### API

| Cheez | Kya karta hai |
|---|---|
| `Authorize::add(name, fn)` | gate register (`fn(const Json&) -> bool`) |
| `Authorize::has(name)` / `names()` / `remove(name)` / `clear()` | registry |
| `Authorize::allows(name, ctx = {})` | true/false; **gate na ho to false** (default deny); gate exception phenke to bhi false |
| `Authorize::denies(name, ctx = {})` | ulta |
| `Authorize::forbidden(message = "")` | 403 payload JSON |
| `Authorize::applyForbidden(effects, message = "")` | effects par 403 lagao |
| `Authorize::isForbidden(effects)` | effects 403 hain? |
| `authorize(component, gate, ctx = {})` | component-side check (gate na ho -> false) |
| `deny(component, message = "")` / `denied(component)` / `denialMessage(component)` / `clearDenial(component)` | "dikhaya nahi jayega" mark |
| `canSee(component)` | `see:<component name>` gate, warna `see` gate; dono na hon -> false |

---

## 6. Testing — `nova::Live::Testing`

`LiveTest` component ko usi `handleUpdate()` se chalata hai jo transport use
karta hai — isliye test asli wire path hi exercise karta hai. Fail par
`nova::Live::TestFailure` (jo `std::runtime_error` hai) throw hota hai, saaf
message ke saath.

```cpp
auto test = nova::Live::LiveTest::test([] { return std::make_unique<Counter>(); });

test.set("count", 5)
    .call("increment")
    .assertSet("count", 6)
    .assertSee("Count: 6")
    .assertDontSee("Count: 7")
    .assertDispatched("counter:changed")
    .assertReturned(0, nova::Json(6))
    .assertNoErrors()
    .assertNoRedirect()
    .assertSnapshotValid();

test.call("fail").assertHasErrors("email");
test.call("go").assertRedirect("/done");

std::string html = test.render().html();
```

**Request kab jaata hai?** `set()` / `call()` sirf queue karte hain. Pehla assert
(ya `render()`) ek hi wire request bhejta hai jisme saare queued updates + calls
hote hain. Uske baad phir `set()` / `call()` karo to naya request usi latest
snapshot se chalta hai — isliye `.call(a).assertX().call(b).assertY()` ka
chain bhi theek rehta hai.

### API

| Method | Kya check karta hai |
|---|---|
| `LiveTest::test(factory)` | factory se component banata hai, registry me daalta hai, `mount()` chala kar pehla snapshot leta hai |
| `set(property, value)` | update queue (locked property ho to bhejta hi nahi) |
| `lock(property)` / `unlock(property)` | client is property ko likh nahi sakta |
| `call(method, params = [])` | action call queue (`params` array ya ek value) |
| `assertSet(property, value)` | snapshot.data me value |
| `assertSee(text)` / `assertDontSee(text)` | `effects.html` me text hai / nahi hai |
| `assertDispatched(event, payload = null)` | effects.dispatches me event (payload bhi match) |
| `assertNotDispatched(event)` | event dispatch nahi hua |
| `assertHasErrors(field = "")` | effects.errors me us field par error (khaali field -> koi bhi error) |
| `assertNoErrors()` | koi error nahi |
| `assertReturned(index, value)` | effects.returns[index] == value |
| `assertRedirect(url)` / `assertNoRedirect()` | effects.redirect |
| `assertSnapshotValid()` | snapshot me `data` + `memo.{id,name,path,method,checksum}`, aur wo dobara load ho jaata hai |
| `assertPropertyLocked(property)` | property locked hai aur client ke updates ke baad bhi value wahi hai |
| `assertForbidden()` | effects 403 hain |
| `assertOk()` | 403 nahi, errors nahi |
| `render()` / `html()` | request bhejo / html lo |
| `snapshot()`, `data()`, `effects()`, `lastReturn()`, `returnCount()`, `hasProperty(name)`, `wasBlocked()` | state padho |

`lock()` extras ka apna mechanism hai: locked property ke `set()` queue me hi
nahi jaate (`wasBlocked()` true ho jata hai), aur `assertPropertyLocked()`
pakka karta hai ki value nahi badli. Core ke `addProperty()` me lock ka
concept nahi hai.

---

## 7. Test + example

- `tests/Live/LiveExtrasTest.cpp` — 178 checks: uploads (round-trip, rules, store,
  cleanup, URL), pagination (in-memory SQLite, links, clamping, where + khaali
  table), URL sync (bind, apply, query string, encode, history mode), lazy
  (markup, escaping, `__liveLoad`), authorise (allow/deny/403/canSee), LiveTest
  (har assert + negative cases).
- `examples/live_posts.cpp` — posts component: pagination + search URL sync +
  photo upload + `LiveTest` assertions, sab print hota hai.

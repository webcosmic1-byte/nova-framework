# Admin (CRUD panel generator)

Header: `#include <nova/Admin.hpp>`

Ek resource ka description (columns, primary key, search/sort fields) do —
HTML ka paginated index, create/edit forms, aur store/update/destroy handlers
apne aap ban jate hain. DB ke liye `nova::Connection` + `nova::QueryBuilder`
use hote hain, isliye har value `?` binding se jaati hai (SQL injection nahi).

```cpp
#include <nova/Admin.hpp>

nova::Connection db;
db.open("app.db");

nova::Router router;
nova::SessionStore sessions;
nova::Csrf csrf(sessions);

nova::Admin admin(db, router);
admin.setPrefix("/admin")        // default "/admin"
     .setTitle("Nova Admin")
     .setCsrf(csrf)              // forms CSRF-protected
     .setApiMode(true);          // /admin/api/posts JSON endpoints bhi

nova::AdminResource posts("posts", "posts", "Posts");
posts.column("title", "Title", nova::AdminFieldType::Text).setRequired();
posts.column("body", "Body", nova::AdminFieldType::TextArea);
posts.column("status", "Status", nova::AdminFieldType::Select)
     .setOptions({{"draft", "Draft"}, {"live", "Live"}});
posts.column("views", "Views", nova::AdminFieldType::Number);
posts.column("published", "Published", nova::AdminFieldType::Bool);
posts.searchable({"title", "body"});
posts.sortable({"title", "views"});
posts.setPerPage(20);
admin.add(posts);                // routes turant ban jaate hain
```

## Routes (prefix = `/admin`, resource = `posts`)

| Method | Path | Kya karta hai |
|---|---|---|
| GET | `/admin/posts` | index — paginated table (`?page=`, `?q=`, `?sort=`, `?dir=`) |
| GET | `/admin/posts/create` | naya form |
| POST | `/admin/posts` | store (safal -> 302 `/admin/posts`) |
| GET | `/admin/posts/{id}/edit` | edit form (record nahi mila -> 404) |
| POST | `/admin/posts/{id}` | update |
| POST | `/admin/posts/{id}/delete` | destroy |

API mode (`setApiMode(true)`) me in JSON routes ke saath:

| Method | Path | Kya karta hai |
|---|---|---|
| GET | `/admin/api/posts` | list — `{"success":true,"total":N,"page":1,"per_page":20,"data":[...]}` |
| POST | `/admin/api/posts` | create -> 201 `{"success":true,"id":4}` |
| GET | `/admin/api/posts/{id}` | show -> `{"success":true,"data":{...}}` |
| PUT | `/admin/api/posts/{id}` | update -> `{"success":true,"updated":1}` |
| DELETE | `/admin/api/posts/{id}` | destroy -> `{"success":true,"deleted":1}` |

Route names: `admin.<resource>.index|create|store|edit|update|destroy`
aur API ke liye `admin.api.<resource>.index|store|show|update|destroy`.

## `nova::AdminColumn`

| Member | Matlab |
|---|---|
| `name` | database column ka naam (form field ka `name` bhi yahi) |
| `label` | jo user ko dikhega |
| `type` | `Text`, `TextArea`, `Number`, `Email`, `Bool`, `Select`, `Date`, `Password` |
| `required` | khaali chhoda to 422 |
| `inList` | index table me dikhe? (default true) |
| `inForm` / `editable` | form me dikhe / update me chhua jaye? |
| `options` | Select ke `(value, label)` jode |
| `placeholder` | input ka placeholder |

Chainable: `setRequired()`, `setOptions({...})`, `setInList(bool)`,
`setInForm(bool)`, `setEditable(bool)`, `setPlaceholder("...")`.

## `nova::AdminResource`

| Member | Matlab |
|---|---|
| `name` | URL segment (`/admin/posts`) |
| `title` | heading (`Posts`) |
| `table` | DB table |
| `primaryKey` | default `id` |
| `columns` | `AdminColumn` ki list |
| `searchFields` | `?q=` in columns me `LIKE %q%` |
| `sortFields` | `?sort=` sirf in columns me allowed |
| `defaultSort` / `defaultSortDesc` | default order (khaali = primary key) |
| `perPage` | index ka page size (default 20) |
| `middleware` | in routes par lagne wale named middleware |

Chainable: `column(name, label, type)` (us column ka reference deta hai),
`column(AdminColumn)`, `searchable({...})`, `sortable({...})`, `setPerPage(n)`,
`setPrimaryKey(k)`, `setDefaultSort(col, desc)`, `setMiddleware({...})`.

## `nova::Admin`

| Member | Kya karta hai |
|---|---|
| `Admin(Connection&, Router&)` | db aur router bind karo |
| `setPrefix(p)` / `prefix()` | URL prefix (default `/admin`) |
| `setTitle(t)` / `title()` | panel ka naam |
| `setCsrf(Csrf&)` | forms me `_token` hidden field + POST par verify |
| `setApiMode(bool)` | JSON endpoints bhi banao |
| `setRouteMiddleware({...})` | sab admin routes par named middleware |
| `add(resource)` | resource add karo (routes turant) |
| `resources()`, `findResource(name)` | jankari |
| `routePatterns()` | `"GET /admin/posts"` jaisi list (tests/debug) |
| `index/createForm/store/editForm/update/destroy` | HTML handlers — seedha bhi bula sakte ho |
| `apiIndex/apiShow/apiStore/apiUpdate/apiDestroy` | JSON handlers |
| `escapeHtml(text)` | HTML escape (static) |
| `basePath(resource)` / `apiPath(resource)` | URL prefix |

## Validation aur status codes

| Haalat | Status |
|---|---|
| required field khaali | 422 (form dobara + error list, ya JSON `errors`) |
| Email type me `@` nahi | 422 |
| Select ki value options me nahi | 422 |
| CSRF token galat / nahi | 419 (`{"success":false,...}`) |
| record nahi mila (edit/show/update/delete) | 404 |
| safal store/update/destroy (HTML) | 302 `Location: <base>` |
| safal API create | 201 |
| DB error | 500 (message ke saath) |

Bool column ka checkbox na aaye to `0` save hota hai; `1`/`true`/`on`/`yes`
aaye to `1`. Number column galat text par `0` save karta hai.

## Kya configure karna padta hai

- `Connection` pehle se khula ho aur table maujood ho — Admin khud schema
  nahi banata (migration aap likhte ho).
- Resource ke `columns` me har wo column daalo jo form se bharna hai; jo
  columns `columns` me nahi hain wo insert/update me chhue hi nahi jaate.
- CSRF on karna ho to `setCsrf(csrf)` do **aur** request ke saath session
  cookie aani chahiye (warna form me token nahi aayega aur POST 419 dega).
  `Csrf` ke bina forms bina token ke chalte hain — production me mat karo.
- `admin.add()` ke baad `Admin` object ko `Router` se zyada jeena hai
  (handlers `this` pakadte hain).
- `searchable`/`sortable` me sirf asli column ke naam do; `sort` param
  allowed list se bahar ho to default sort par gir jata hai.
- `setPrefix()` ko `add()` se pehle bulao.
- API mode me bhi CSRF check lagta hai (PUT/DELETE par bhi) — API client ko
  `X-CSRF-Token` header bhejna hoga, ya alag router/Admin bina `setCsrf` ke banao.

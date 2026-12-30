# API layer (Laravel jaisa)

Header: `#include <nova/Api/Api.hpp>`

## JSON responses

```cpp
nova::Api::ok({{"id", 7}}, "Fetched");        // 200 {"success":true,"message":"Fetched","data":{...}}
nova::Api::created({{"id", 7}});              // 201
nova::Api::accepted(data);                    // 202
nova::Api::noContent();                       // 204
nova::Api::message("Saved", 200);             // {"success":true,"message":"Saved"}
nova::Api::error("Nope", 400);                // {"success":false,"message":"Nope"}
nova::Api::error("Nope", 400, errorsJson);    // + "errors": {...}
nova::Api::notFound(); unauthorized(); forbidden();
nova::Api::validationError(v.errors());       // 422 {"success":false,"errors":{field:[...]}}
nova::Api::paginated(items, total, page, perPage);
// 200 {"success":true,"data":[...],"meta":{"total":..,"page":..,"perPage":..,"lastPage":..}}
```

## Validator

```cpp
const nova::Api::Validator v = nova::Api::Validator::make(req.json(), {
    {"name",  "required|string|min:3|max:50"},
    {"email", "required|email"},
    {"age",   "nullable|integer|between:1,120"},
    {"role",  "in:admin,user"},
});

if (v.fails()) {
    res = nova::Api::validationError(v.errors());   // 422
    return;
}
nova::Json clean = v.validated();                   // sirf rule wale fields
v.firstError();                                     // pehla error message
```

Rules: `required`, `nullable`, `string`, `integer`, `numeric`, `boolean`, `array`,
`min:N`, `max:N`, `size:N`, `between:A,B`, `in:a,b,c`, `email`, `regex:<pattern>`.
`|` se jodte hain. `min/max/size/between` string ke length, array ke size, ya number ki
value par lagte hain.

### Nested rules (dot notation)

`user.email` jaisa field likhne par validator andar jaakar value nikalta hai — object key
aur array index dono chalte hain (`tags.1`). Error ka key bhi poora path hota hai
(`errors["user.email"]`), aur `validated()` nested shape hi deta hai.

```cpp
nova::Api::Validator::make(req.json(), {
    {"user.email", "required|email"},
    {"user.profile.city", "nullable|string"},
    {"tags.0", "required|string"},
});
// error -> { "user.email": ["The user email field must be a valid email address."] }
// validated() -> {"user":{"email":"a@b.com"}}
```

### Wildcard rules

`items.*.name` har item par rule lagata hai (array ke index ya object ke keys par).
Error ke key me asli path aata hai (`items.1.name`), aur khali array par koi error nahi.

```cpp
nova::Api::Validator::make(req.json(), {
    {"items.*.name", "required|string|min:2"},
    {"items.*.qty",  "required|integer|min:1"},
});
// errors -> { "items.1.name": ["The items 1 name field must be at least 2."] }
```

### Custom error messages

`messages()` me key `"field.rule"` (ya sirf `"rule"`) hoti hai. Text me `:attribute`
(label) aur `:value` (jo value aayi) daal sakte ho. Wildcard par bhi wahi key lagti hai.

```cpp
nova::Api::Validator v = nova::Api::Validator::make(req.json(), {
    {"email", "required|email"},
    {"items.*.name", "min:2"},
});
v.messages({
    {"email.email", "Email galat hai: :value"},
    {"items.*.name.min", "Har item ka naam do"},
});
v.message("required", ":attribute chahiye");     // single message
```

### file / image / mimes

Uploaded file ko JSON object se describe karo: `{"name":"photo.png","size":2048,"mime":"image/png"}`
(sirf path wala string bhi file maana jaata hai). `min/max/size` file object par uske
`size` par lagte hain — `max:1024` = 1 KB se bada fail.

| Rule | Matlab |
|------|--------|
| `file` | `size > 0` aur name/mime me se kuch to ho |
| `image` | mime `image/*` ya extension jpg/jpeg/png/gif/webp/bmp/svg/tif/avif |
| `mimes:jpg,png` | extension ya mime match (`image/*` wildcard bhi chalta hai) |

```cpp
nova::Api::Validator::make(req.json(), {
    {"avatar", "required|file|image|mimes:png,jpg|max:1048576"},
});
```

### unique / exists (callback)

Database module par depend kiye bina — check callback me hota hai. Callback `true` de
to value available hai (`unique` pass) / mil gayi (`exists` pass). Callback na do to rule
skip ho jaata hai.

```cpp
nova::Api::Validator v = nova::Api::Validator::make(req.json(), {
    {"email", "required|email|unique"},
    {"user_id", "integer|exists"},
});
v.unique("email",   [&](const nova::Json& value) { return !db.emailTaken(value.asString()); });
v.exists("user_id", [&](const nova::Json& value) { return db.userExists(value.toInt()); });
```

## Resource routes

```cpp
nova::Api::ResourceHandlers h;
h.index   = indexFn;     // GET    /api/users
h.show    = showFn;      // GET    /api/users/{id}
h.store   = storeFn;     // POST   /api/users
h.update  = updateFn;    // PUT + PATCH /api/users/{id}
h.destroy = destroyFn;   // DELETE /api/users/{id}

nova::Api::resource(router, "/api/users", h, "users");
// route names: users.index, users.show, users.store, users.update, users.destroy
```

## Middleware

```cpp
router.use("cors", nova::Api::cors());          // Access-Control-Allow-* ; OPTIONS -> 204
router.use("json", nova::Api::requireJson());   // POST/PUT/PATCH JSON hi -> warna 415
router.use("auth", nova::Api::bearerAuth("token"));
router.use("key",  nova::Api::apiKey("X-API-Key", "k123"));

router.get("/api/me", handler).middleware(std::vector<std::string>{"cors", "auth"});
```

Middleware ke set kiye headers handler ke baad bhi rehte hain (handler `res = Api::ok(...)`
se response replace kare to bhi).

## Pura example

`examples/api_server.cpp` dekho.

---

# Section C — API layer upgrade

Naye headers: `nova/Api/OpenApi.hpp`, `Resource.hpp`, `Paginator.hpp`, `Versioning.hpp`,
`Webhook.hpp`, `Envelope.hpp`. Sab `namespace nova::Api` me hai.

## 1. OpenAPI / Swagger JSON

Router ke routes se seedha OpenAPI 3.0.3 document ban jaata hai.

```cpp
nova::Json doc = nova::Api::openApi(router, "Nova API", "1.0.0", "optional description");
std::string text = nova::Api::openApiJson(router, "Nova API", "1.0.0", 2);   // pretty JSON
res = nova::Api::openApiResponse(router, "Nova API", "1.0.0");              // 200 JSON response
```

Kya nikalta hai:

- `paths` — har route ka pattern. `{id}` waisa hi, `{id?}` -> `{id}`, `{path*}` -> `{path}`,
  glob wala segment (`/static/*`) -> `{wildcard}`.
- `methods` — GET/POST/PUT/PATCH/DELETE/HEAD/OPTIONS. `router.any(...)` har method par
  (get/post/put/patch/delete) expand hota hai.
- `parameters` — pattern ke `{..}` se path params (`in: path`, `required: true`).
- `tags` — path ka pehla segment (`/api/users` -> `api`), top-level `tags` list me bhi.
- `operationId` — route ka name, warna `get_api_users`; duplicate ho to `_2` lag jaata hai.
- `responses` — 200 (SuccessResponse), POST/PUT/PATCH par 422 (ValidationErrorResponse),
  auth middleware wale route par 401 (ErrorResponse).
- `components.schemas` — SuccessResponse / ErrorResponse / ValidationErrorResponse.
- `x-nova-middleware` — route ke middleware names (extra info).

## 2. Resource / transformer

```cpp
class UserResource : public nova::Api::Resource {
public:
    nova::Json toArray(const nova::Json& record) const override {
        return nova::Json::object({{"id", record["id"]}, {"name", record["name"]}});
    }
};

UserResource r;
r.only({"id", "name"}).except("email").rename("name", "full_name").with("role", "admin");
r.whenLoaded("posts", posts);        // null -> key lagti hi nahi

r.item(user);                        // {"data": {...}}
r.collection(users);                 // {"data": [...]}  (vector<Json> ya Json array)
r.transform(record);                 // bina {"data"} wrapper ke
nova::Api::Resource::wrap(x);        // {"data": x}
```

Order: `toArray()` -> `only()` (chune hue fields, usi order me) -> `except()` -> `rename()` ->
`with()` extras -> `whenLoaded()` (null skip).

## 3. Pagination

```cpp
// GET /api/users?page=2&per_page=20
nova::Api::Paginator p = nova::Api::Paginator::fromRequest(req, users);   // vector<Json> ya Json array
res = p.response();
```

```json
{"success":true,"data":[...],
 "meta":{"total":40,"page":2,"perPage":20,"lastPage":2,"from":21,"to":40},
 "links":{"self":"/api/users?page=2&per_page=20","first":"...","last":"...",
          "prev":"...","next":"..."}}
```

Bounds: `page < 1` -> 1, `per_page` default **15**, max **100**, `page > lastPage` -> `lastPage`
(galat value aaye to default). `links.prev` / `links.next` sirf jab exist karein.
Aur helpers: `requestPage(req)`, `requestPerPage(req, 15, 100)`,
`Paginator::clampPage()`, `Paginator::clampPerPage()`, `p.hasMore()`, `p.from()`, `p.to()`.

## 4. Versioning

```cpp
nova::Api::versioned(router, "v1", [](nova::Router& r) {
    r.get("/users", listUsersV1);              // -> GET /v1/users
});
nova::Api::versioned(router, {"v1", "v2"}, [](nova::Router& r) {
    r.get("/health", health);                  // -> /v1/health aur /v2/health
});
```

Request ka version:

| Kahan | Example | Version |
|-------|---------|---------|
| `X-API-Version` header | `2` / `v2` / `V2` | `v2` |
| `Accept` header | `application/vnd.api+json;version=2` | `v2` |
| `Accept` header | `application/vnd.nova.v2+json` | `v2` |
| kuch nahi | | default (`v1`) |

```cpp
std::string v = nova::Api::versionFromRequest(req);            // "v1" / "v2"
std::string n = nova::Api::normalizeVersion("2");              // "v2"

router.use("version", nova::Api::apiVersion({"v1", "v2"}));     // unsupported -> 406 JSON
// response par X-API-Version header lag jaata hai

// prefix ke bina aaya request bhi chal jaye: /users + X-API-Version: 2 -> /v2/users
if (!nova::Api::dispatchVersioned(router, req, res)) { /* 404 khud likho */ }
```

## 5. Webhooks

Header: `X-Nova-Signature: t=<unix timestamp>,v1=<hex>`, jahan
`hex = HMAC-SHA256(secret, "<timestamp>.<payload>")` (replay se bachne ke liye timestamp
signature ke andar hai).

```cpp
// bhejte waqt
std::string sig = nova::Api::signWebhook(payload.dump(), secret);
client.withHeader("X-Nova-Signature", sig).post("/hook", payload);

// aate waqt — timestamp tolerance (default 300s) + constant-time compare
std::string reason;
if (!nova::Api::verifyWebhook(req.body(), req.header("X-Nova-Signature"), secret,
                              300, 0 /*now*/, &reason)) {
    res = nova::Api::failure(nova::Api::ErrorCode::WebhookSignatureInvalid,
                             "Invalid signature: " + reason);   // 401
    return;
}
```

`verifyWebhook` ke `reason` values: `missing signature header`, `missing timestamp`,
`missing v1 signature`, `invalid timestamp`, `timestamp outside tolerance`,
`signature mismatch`, `empty secret`. Header me kai `v1=` ho to koi ek match kafi hai
(key rotation), aur extra spaces chalte hain. `toleranceSeconds = 0` -> timestamp check band.

### Delivery with retry

```cpp
nova::Api::WebhookDelivery d =
    nova::Api::deliverWebhook(url, payload, secret, /*maxAttempts*/ 3, /*timeoutSec*/ 5,
                              /*backoffMs*/ 100);
if (!d.delivered) log(d.error);      // d.attempts, d.status, d.body bhi milte hain
```

- 2xx -> delivered.
- 4xx -> retry nahi (permanent failure), `error = "HTTP 404"`.
- 5xx / connection error -> `maxAttempts` tak retry, backoff `backoffMs * attempt`.
- har attempt par naya signature (naya timestamp) lagta hai.
- `deliverWebhookRaw(url, payloadText, secret, ...)` — signed bytes == bheje gaye bytes.

## 6. Response envelope + error codes

```cpp
nova::Api::success(data, "Fetched");        // 200 {"success":true,"message":"Fetched","code":"OK","data":...}
nova::Api::failure(nova::Api::ErrorCode::NotFound, "User nahi mila");
// 404 {"success":false,"message":"...","code":"NOT_FOUND"}
nova::Api::failure(nova::Api::ErrorCode::ValidationFailed, "Invalid", errors);
```

`ErrorCode` enum: `Ok, BadRequest, ValidationFailed, Unauthorized, Forbidden, NotFound,
MethodNotAllowed, Conflict, TooManyRequests, InternalError, NotImplemented, BadGateway,
ServiceUnavailable, WebhookSignatureInvalid, WebhookExpired`.
Helpers: `errorCodeName(code)` (`"NOT_FOUND"`), `errorCodeStatus(code)` (404),
`errorCodeFromStatus(404)`.

### Exception -> JSON

```cpp
res = nova::Api::guarded([&]() -> nova::Http::Response {
    if (!found) throw nova::Api::ApiException(nova::Api::ErrorCode::NotFound, "Nahi mila");
    throw std::runtime_error("boom");            // -> 500 INTERNAL_ERROR
});
```

- `ApiException` -> apna code/status/errors.
- koi bhi `std::exception` -> 500, `code = "INTERNAL_ERROR"`,
  `message = "Internal server error"`, `errors.detail = [what()]`.
- `fromException(e)` wahi mapping direct deta hai.

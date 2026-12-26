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

# Auth & Security (nova::Auth / nova::Security)

Section C ke AUTH & SECURITY items: API key middleware, session auth, RBAC, CSRF,
CORS, security headers aur HTML sanitizer. Sab kuch `nova::RouteMiddleware` ya
plain function hai — `nova::Router` ke saath seedha use karo.

Ek hi include sab ke liye:

```cpp
#include <nova/Auth.hpp>     // ApiKey, SessionAuth, Rbac, Csrf, Cors, SecurityHeaders, HtmlSanitizer, Jwt
```

| Feature | Class | File |
|---|---|---|
| API key middleware | `nova::ApiKeyAuth` | `include/nova/Auth/ApiKey.hpp` |
| Session auth + remember me | `nova::SessionAuth` | `include/nova/Auth/SessionAuth.hpp` |
| RBAC (roles/permissions/gates) | `nova::Rbac` | `include/nova/Auth/Rbac.hpp` |
| CSRF | `nova::Csrf` | `include/nova/Auth/Csrf.hpp` |
| CORS (full config) | `nova::Cors` | `include/nova/Security/Cors.hpp` |
| Security headers | `nova::SecurityHeaders` | `include/nova/Security/SecurityHeaders.hpp` |
| HTML sanitizer | `nova::HtmlSanitizer` | `include/nova/Security/Sanitizer.hpp` |
| JWT (pehle se tha) | `nova::Jwt` | `include/nova/Auth/Jwt.hpp` |

> Yaad rakho: `router.use("naam", mw)` sirf **named** middleware register karta hai —
> route par `.middleware("naam")` lagana padta hai. Sab routes par chahiye to
> `router.use(mw)` (bina naam) = global middleware.

---

## 1. API key auth — `nova::ApiKeyAuth`

Kai keys ek saath, header ya query param se key padhta hai, compare **constant time**
hota hai (length bhi leak nahi hoti), fail par 401 JSON.

```cpp
nova::ApiKeyAuth keys;
keys.addKey("sk-live-abc123", "mobile-app")     // naam optional hai
    .addKey("sk-live-xyz789", "partner")
    .setHeader("X-API-Key")                     // default
    .setQueryParam("api_key");                  // default; allowQuery(false) se off

router.use("api_key", keys.middleware());
router.get("/api/orders", handler).middleware("api_key");

// seedha check bhi kar sakte ho
keys.verify("sk-live-abc123");                  // true
keys.matchName("sk-live-xyz789");               // "partner"
keys.extract(req);                              // header pehle, phir query
nova::ApiKeyAuth::secureEquals(a, b);           // constant-time compare
```

Fail hone par:

```json
HTTP/1.1 401 Unauthorized
WWW-Authenticate: ApiKey realm="nova"

{"success":false,"message":"Unauthorized: invalid or missing API key"}
```

---

## 2. Session auth — `nova::SessionAuth`

`nova::Session` (data) + `nova::Cookie` (browser) par bana hai. `nova::SessionStore`
sessions yaad rakhta hai.

```cpp
nova::SessionStore store;
nova::SessionAuth auth(store);                  // session cookie ka naam: "session"
auth.setRememberDays(30).setSecure(true).setSameSite(nova::SameSite::Lax);

// login
router.post("/login", [&](const nova::Http::Request& req, nova::Http::Response& res) {
    nova::Session& s = auth.login(req, res, "user-42");   // session me user_id + Set-Cookie
    auth.remember(req, res, "user-42", 30);               // optional: remember me
    res.setBody("welcome " + auth.userId(req));
});

// protected routes
router.use("auth", auth.requireLogin());        // guest -> 401 JSON
router.get("/dashboard", handler).middleware("auth");

// logout
router.post("/logout", [&](const nova::Http::Request& req, nova::Http::Response& res) {
    auth.logout(req, res);                       // session destroy + dono cookie expire
});
```

API:

```cpp
auth.check(req);            // session me user_id hai?
auth.guest(req);
auth.userId(req);           // "user-42", guest -> ""
auth.sessionFor(req);       // nova::Session* (ya nullptr)
```

**Remember me** — cookie ka value `token|expiry` hota hai (expiry = unix seconds),
token server-side store me hai, cookie me user id nahi jaata:

```cpp
std::string token = auth.remember(req, res, "user-42", 30);   // 64 hex chars + cookie
auth.rememberTokenValid(token);
auth.userIdForToken(token);

// agle request par: cookie se user wapas
std::string uid = auth.attemptRemember(req, res);   // session bhi bana deta hai
auth.forgetRemember(req, res);                      // logout ke waqt
```

Login par session id regenerate hota hai (session fixation se bachne ke liye).

---

## 3. RBAC — `nova::Rbac`

Roles, permissions, role inheritance aur gates (allow/deny callbacks).
**Default = deny** — kuch bhi allow nahi hota jab tak explicitly allow na ho.

```cpp
nova::Rbac rbac;
rbac.addRole("admin").addRole("editor").addRole("user")
    .addPermission("post.view").addPermission("post.edit").addPermission("post.delete")
    .grant("user", "post.view")
    .grant("editor", "post.edit")
    .grant("admin", "post.delete")
    .inherit("editor", "user")          // editor ko user ke saare rights
    .inherit("admin", "editor");        // admin -> editor -> user

nova::RbacUser admin("u-9", {"admin"});
nova::RbacUser user("u-3", {"user"});

rbac.can(admin, "post.delete");         // true
rbac.can(admin, "post.view");           // true (inheritance, do level)
rbac.can(user, "post.edit");            // false
rbac.can(nova::RbacUser("guest"), "post.view");   // false (deny by default)
```

`can()` ka order:

1. **deny** gate true -> DENY (sabse pehle)
2. `before()` callback true -> ALLOW (superadmin)
3. role (inheritance ke saath) me permission hai -> ALLOW
4. allow gate true -> ALLOW
5. warna -> DENY

Gates / policies:

```cpp
rbac.gate("post.edit", [](const nova::RbacUser& u, const std::string& ability,
                          const std::map<std::string, std::string>& args) {
    return u.id == args.at("owner_id");         // apni post hi edit karo
});
rbac.denyGate("post.edit", [](const nova::RbacUser& u, const std::string&,
                              const std::map<std::string, std::string>&) {
    return u.id == "banned";                    // banned ko kuch nahi
});
rbac.before([](const nova::RbacUser& u, const std::string&,
               const std::map<std::string, std::string>&) { return u.id == "root"; });

rbac.can(user, "post.edit", {{"owner_id", "u-3"}});
```

Middleware (user request ke attribute se banta hai):

```cpp
router.use("can:post.edit", rbac.authorize("post.edit"));
router.get("/posts/edit", handler).middleware("can:post.edit");

// handler/middleware me attribute set karo:
req.setAttribute("auth.user_id", "u-3").setAttribute("auth.roles", "editor,user");
```

403 par:

```json
{"success":false,"message":"Forbidden: missing permission 'post.edit'"}
```

Aur helpers: `cannot`, `canAny`, `canAll`, `hasRole`, `hasPermission`, `rolesOf`,
`permissionsOf`, `roles()`, `permissions()`, `assignRole(userId, role)`, `revoke(role, perm)`.

---

## 4. CSRF — `nova::Csrf`

Per-session token (64 hex chars). `GET/HEAD/OPTIONS` safe hain; `POST/PUT/PATCH/DELETE`
par `_token` form field ya `X-CSRF-Token` header chahiye. Mismatch -> **419** JSON.

```cpp
nova::SessionStore store;
nova::Csrf csrf(store);
router.use("csrf", csrf.middleware());
router.post("/posts", handler).middleware("csrf");

// form me
nova::Session& s = ...;                                   // maujooda session
res.setBody("<form method='post'>" + csrf.csrfField(s) + "<input name='title'></form>");
// -> <input type="hidden" name="_token" value="6f1c...">

// AJAX
req.setHeader("X-CSRF-Token", csrf.token(s));

// check
csrf.token(session);            // banao ya lo (session me save)
csrf.peek(session);             // sirf padho
csrf.verify(session, given);    // constant-time
csrf.verifyRequest(req);        // header ya form field
```

Config: `setFieldName`, `setHeaderName`, `setSessionKey`, `setCookieName`,
`setStatus(403)`, `setExceptPaths({"/api/webhook"})`.

Fail par:

```json
HTTP/1.1 419 Authentication Timeout
{"success":false,"message":"CSRF token mismatch"}
```

---

## 5. CORS — `nova::Cors`

`nova::Api::cors()` simple version hai; ye poora config hai.

Origin matching:

| Pattern | Matlab |
|---|---|
| `*` | sab allowed |
| `https://app.example.com` | exact match |
| `*.cdn.example.com` | subdomain suffix (`https://img.cdn.example.com` haan, `https://cdn.example.com` nahi) |
| `.example.com` | suffix (`example.com` aur `*.example.com` dono) |

```cpp
nova::Cors cors;
cors.allowOrigin("https://app.example.com")
    .allowOriginSuffix("*.cdn.example.com")
    .allowOriginSuffix(".internal.org")
    .allowMethods("GET, POST, PUT, PATCH, DELETE, OPTIONS")
    .allowHeaders("Content-Type, Authorization, X-CSRF-Token")
    .exposeHeaders("X-RateLimit-Limit, X-Total-Count")
    .allowCredentials(true)
    .maxAge(600)
    .allowLocalhost(true);              // http://localhost:<port> dev ke liye

router.use(cors.middleware());          // global — preflight bhi yahi handle karta hai
```

- Preflight (`OPTIONS` + `Access-Control-Request-Method`) -> **204** + saare
  `Access-Control-*` headers; origin allowed nahi to **403** JSON.
- Simple request -> headers lagte hain aur request aage jaati hai.
- `allowAllOrigins()` + `allowCredentials(true)` -> `Access-Control-Allow-Origin`
  me exact origin jaata hai (`*` credentials ke saath browser reject karta hai).
- `Vary: Origin` bhi lagta hai jab origin echo hota hai.

Helpers: `originAllowed(origin)`, `resolveOrigin(origin)` (khaali = header nahi),
`applyHeaders(req, res)`.

---

## 6. Security headers — `nova::SecurityHeaders`

Defaults:

| Header | Default |
|---|---|
| `Content-Security-Policy` | `default-src 'self'` |
| `Strict-Transport-Security` | `max-age=31536000; includeSubDomains` (sirf HTTPS par) |
| `X-Frame-Options` | `DENY` |
| `X-Content-Type-Options` | `nosniff` |
| `Referrer-Policy` | `strict-origin-when-cross-origin` |
| `Permissions-Policy` | `geolocation=(), microphone=(), camera=()` |

```cpp
nova::SecurityHeaders headers;
headers.setCsp("default-src 'self'; img-src 'self' data:")
       .setHsts(63072000, /*includeSubDomains*/ true, /*preload*/ true)
       .setXFrameOptions("SAMEORIGIN")
       .setReferrerPolicy("no-referrer")
       .setPermissionsPolicy("geolocation=(), camera=()")
       .setHeader("Cross-Origin-Opener-Policy", "same-origin")
       .hstsOnlyOnHttps(false);

router.use(headers.middleware());       // global
headers.apply(res);                     // ya seedha response par
```

Band karna: `disableCsp()`, `disableHsts()`, `disableXFrameOptions()`,
`disableXContentTypeOptions()`, `disableReferrerPolicy()`, `disablePermissionsPolicy()`.

HSTS sirf HTTPS par jaata hai jab tak `hstsOnlyOnHttps(false)` na karo;
`req.isSecure()` ya `X-Forwarded-Proto: https` dono check hote hain.

---

## 7. HTML sanitizer — `nova::HtmlSanitizer`

Allowlist model: jo tag/attribute list me hai wahi bachta hai.

```cpp
nova::HtmlSanitizer clean;                        // safe defaults
clean.sanitize("<p>hi</p><script>alert(1)</script>");   // "<p>hi</p>"
clean.sanitize("<img src=x onerror=alert(1)>");          // "<img src=\"x\">"
clean.sanitize("<a href=\"javascript:alert(1)\">c</a>"); // "<a>c</a>"
clean.sanitize("<p>a < b & c</p>");                      // "<p>a &lt; b &amp; c</p>"
```

Kya strip hota hai:

- `<script>`, `<style>`, `<iframe>`, `<object>`, `<embed>`, `<svg>`, `<math>`,
  `<noscript>`, `<template>`, `<form>`, `<input>`, `<meta>`, `<link>` — tag **aur**
  andar ka content dono (`setStripDisallowedContent(false)` se sirf tag hatega)
- `on*` event handlers (`onclick`, `onerror`, `onmouseover`, ...) — kabhi allow nahi
- `javascript:`, `vbscript:`, `data:` URLs (href/src/action/...)
- `style`, `srcdoc`, `formaction` attributes
- comments `<!-- -->`, `<!doctype>`, `<?xml ...?>`
- baaki bache text aur attribute values escape hote hain (`& < > "`), pehle se
  escape hui entities (`&amp;`, `&lt;`) waisi hi rehti hain

Default allowlist tags: `a, abbr, b, blockquote, br, caption, code, dd, del, div,
dl, dt, em, figcaption, figure, h1-h6, hr, i, img, ins, li, ol, p, pre, s, small,
span, strong, sub, sup, table, tbody, td, tfoot, th, thead, tr, u, ul`.
Default attributes: global `title, class, id, dir, lang`; `a: href, target, rel, name`;
`img: src, alt, width, height`; `td/th: colspan, rowspan, ...`; `ol: start, type`;
`blockquote: cite`; `table: border, cellpadding, cellspacing`.

Apni marzi se kholo:

```cpp
nova::HtmlSanitizer custom;
custom.allowTag("iframe")
      .allowAttribute("data-id", "div")      // (attribute, tag) — tag "*" = sab
      .allowUrlScheme("ftp")
      .disallowTag("b");
custom.sanitize("<div data-id=\"7\">t</div>");   // "<div data-id=\"7\">t</div>"
```

Static helpers: `HtmlSanitizer::escape(text)`, `escapeText(text)`, `stripTags(html)`,
`isSafeUrl(url)`, `isVoidTag(tag)`.

---

## 8. Sab ek saath (pipeline)

```cpp
nova::SessionStore store;
nova::SessionAuth auth(store);
nova::Csrf csrf(store);
nova::SecurityHeaders headers;
nova::Cors cors;
cors.allowOrigin("https://app.example.com").allowCredentials(true).maxAge(600);

nova::Router router;
router.use(headers.middleware());     // global
router.use(cors.middleware());
router.use(csrf.middleware());
router.use("auth", auth.requireLogin());

router.get("/ping", [](const nova::Http::Request&, nova::Http::Response& res) {
    res.setBody("pong");
}).middleware("auth");
```

Order dhyan se rakho: headers + CORS pehle (taaki error responses par bhi headers
lagte rahein), phir CSRF, phir auth/authorize.

---

## Tests

`tests/Auth/AuthSecurityTest.cpp` — 250+ checks (API key, session, remember me,
RBAC, CSRF, CORS, security headers, sanitizer, aur ek poora router pipeline).

```bash
cmake --build build --target AuthSecurityTest -j4 && ./build/AuthSecurityTest
```

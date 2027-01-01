# Push — Push notifications (Section K)

`nova::Push::PushClient` + pluggable providers. FCM HTTP v1 (JSON + bearer
token), koi bhi apna webhook, aur tests ke liye fake.

```cpp
#include <nova/Push.hpp>

nova::Push::FcmConfig cfg;
cfg.projectId   = "my-app";          // .env: FCM_PROJECT_ID
cfg.bearerToken = "ya29.xxxx";       // .env se aata OAuth2 access token

auto provider = std::make_shared<nova::Push::FcmPushProvider>(cfg);
nova::Push::PushClient push(provider);

nova::Push::PushMessage msg;
msg.token = "device-token-abc";
msg.title = "Order shipped";
msg.body  = "Aapka parcel kal pahunchega";
msg.data["order_id"] = "42";

nova::Push::PushResult r = push.send(msg);

// ek saath kai:
nova::Push::BatchResult batch = push.sendToTokens({"t1", "t2", "t3"},
                                                  "Sale", "50% off", {{"kind", "promo"}});
batch.successCount(); batch.failureCount(); batch.allOk();
batch.results[0].ok; batch.results[1].error;
```

## FCM HTTP v1 ka body

```
POST {baseUrl}/v1/projects/{projectId}/messages:send
Authorization: Bearer <bearerToken>

{"message":{"token":"device-token-abc",
            "notification":{"title":"...","body":"...","image":"..."},
            "data":{"order_id":"42"},
            "android":{"notification":{"click_action":"OPEN_ORDER"}}}}
```

`token` na ho to `topic` use hota hai (`{"message":{"topic":"news",...}}`).
`click_action` diya ho to `android.notification.click_action` bhi jaata hai.

## Providers

| Provider | Bhejta hai | Zaroori config |
|---|---|---|
| `FcmPushProvider` | upar wala FCM v1 JSON, bearer token ke saath | `projectId`, `bearerToken` |
| `WebhookPushProvider` | JSON `{"token","topic","title","body","image","click_action","data"}` aapke URL par | `url`; optional `bearerToken`, `headers` |
| `FakePushProvider` | kuch nahi bhejta, `messages()` me yaad rakhta hai | — (tests / dry-run) |

`FakePushProvider::failNext(error, status)` — agla send fail karwa do.
`FakePushProvider::failToken(token, error)` — sirf us token wala send fail
(batch me ek fail karwane ke liye).

### `PushMessage`

| Field | Matlab |
|---|---|
| `token` | device token (FCM registration token) |
| `topic` | token ke bajaye topic par bhejna ho |
| `title` / `body` | notification ka text |
| `imageUrl` | optional image |
| `clickAction` | optional deep-link / route |
| `data` | extra key-value (sab string) |
| `hasTarget()` | token ya topic me se kuch hai? |

### `PushResult` / `BatchResult`

| Field | Matlab |
|---|---|
| `PushResult::ok` | message accept hua? |
| `status` | HTTP status (`0` = transport error) |
| `id` | provider ka message id (FCM: `projects/<p>/messages/<id>`) |
| `error` | fail ka reason |
| `index` | batch me kaun sa message tha |
| `BatchResult::successCount()` / `failureCount()` / `allOk()` | batch ka summary |

Batch me ek message fail hone se baaki nahi rukte — har message ka apna result
hota hai (isliye ek unregistered token poore broadcast ko nahi todta).

## API — `nova::Push::PushClient`

| Method | Kaam |
|---|---|
| `PushClient(provider = nullptr)` | provider ke saath banao |
| `provider(p)` | provider badlo |
| `send(PushMessage)` | ek message |
| `sendBatch(vector<PushMessage>)` | sab bhejo, per-message result |
| `sendToTokens(tokens, title, body, data = {})` | ek hi message kai tokens par |

Provider-specific: `FcmPushProvider::endpoint()` / `buildPayload(msg)`,
`WebhookPushProvider::buildPayload(msg)` — bhejne se pehle payload dekhne ke liye.

`PushError` tab throw hota hai jab galat use ho (jaise `FakePushProvider::last()`
khaali hone par). Fail hone par result me `error` aata hai, throw nahi hota.

## Kya configure karna padega

- FCM: `projectId` + OAuth2 **access token** (`bearerToken`). Token ~1 ghante me
  expire hota hai — service account (JSON key) se refresh karna aapka kaam hai
  (ya koi bhi OAuth2 library). Ye module token refresh nahi karta.
- Webhook: `url` + jo auth aapka endpoint maangta hai (`bearerToken` / `headers`).
- `timeoutSeconds` (default 15).
- Keys/tokens `.env` me rakho, code me nahi.

## Dhyan rakhne wali baatein

- `data` me sirf string values jaati hain (FCM ki requirement).
- Batch sequential hai (ek-ek karke) — bade broadcast ke liye apna worker/queue
  use karo (`nova::Queue` + `nova::Worker`).
- Tests offline hain: local `nova::Http::Server` fake FCM/webhook endpoint banata hai.

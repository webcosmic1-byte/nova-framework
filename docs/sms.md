# SMS — SMS bhejna (Section K)

`nova::Sms::SmsClient` ek patla layer hai jo `nova::Http::Client` ke upar
provider-specific HTTP call karta hai. Provider pluggable hai: Twilio-jaisa
form-encoded provider, koi bhi generic JSON endpoint, ya test ke liye fake.

```cpp
#include <nova/Sms.hpp>

nova::Sms::TwilioConfig tw;
tw.accountSid = "ACxxxxxxxx";      // .env: TWILIO_ACCOUNT_SID
tw.authToken  = "xxxxxxxx";        // .env: TWILIO_AUTH_TOKEN
tw.from       = "+15005550006";    // .env: TWILIO_FROM

auto provider = std::make_shared<nova::Sms::TwilioSmsProvider>(tw);
nova::Sms::SmsClient sms(provider);
sms.from("+15005550006").templateText("Hi {{name}}, aapka code {{code}} hai");

nova::Sms::SmsResult r = sms.sendTemplate("+919812345678",
                                         {{"name", "Ravi"}, {"code", "123456"}});
if (!r.ok) { /* r.error, r.status */ }
```

## Template placeholders

`{{name}}` / `{{ name }}` — spaces chalte hain. Anjaan placeholder waisa hi
rehta hai (chupchap khaali nahi hota), aur band na hua `{{` bhi text jaisa hi
chhoot jaata hai.

```cpp
nova::Sms::SmsClient::render("Hi {{name}}, your code is {{code}}", vars);
// -> "Hi Ravi, your code is 123456"
```

## Providers

| Provider | Bhejta hai | Zaroori config |
|---|---|---|
| `TwilioSmsProvider` | `POST {baseUrl}/Messages.json`, form-encoded `To`/`From`/`Body`, basic auth `AccountSid:AuthToken` | `accountSid`, `authToken`, `from` (ya message me `from`) |
| `HttpSmsProvider` | JSON POST aapke endpoint par (`{"to","from","body"}`, keys `fieldMap` se badal sakte hain) | `url`; optional `bearerToken`, basic auth, `authHeader`/`authValue`, `headers`, `idField` |
| `FakeSmsProvider` | kuch nahi bhejta, `messages()` me yaad rakhta hai | — (tests / dry-run) |

Har provider `SmsProvider` interface (`name()`, `send(const SmsMessage&)`)
implement karta hai — apna provider banana ho to wahi interface use karo.

### `SmsMessage`

| Field | Matlab |
|---|---|
| `to` | E.164 number, e.g. `+919812345678` |
| `from` | khaali -> client ka default `from` |
| `body` | final text (khaali + template set -> template se render) |
| `data` | template ke variables |

### `SmsResult`

| Field | Matlab |
|---|---|
| `ok` | `true` = provider ne accept kiya |
| `status` | HTTP status (`0` = transport error) |
| `id` | provider ka message id (`sid` Twilio me) |
| `error` | fail ka reason |
| `body` | raw response (debug) |

## API — `nova::Sms::SmsClient`

| Method | Kaam |
|---|---|
| `SmsClient(provider = nullptr)` | provider ke saath banao (null bhi chalega, send fail dega) |
| `provider(p)` | provider badlo |
| `from(address)` | default sender |
| `templateText(text)` | default template (`Hi {{name}}, ...`) |
| `retry(count, backoffMs = 100)` | fail par provider ko dobara call karo (linear backoff) |
| `send(SmsMessage)` / `send(to, body)` | bhejo |
| `sendTemplate(to, variables)` | template render karke bhejo |
| `render(text, variables)` (static) | placeholder replace (test/debug ke liye bhi useful) |

`SmsError` tab throw hota hai jab galat use ho (jaise `FakeSmsProvider::last()`
khaali hone par); network/HTTP fail sirf `SmsResult.error` me aata hai.

## Kya configure karna padega

- Twilio: `accountSid`, `authToken`, verified `from` number (India me DLT-registered
  sender id / template chahiye hota hai), `baseUrl` default `https://api.twilio.com`.
- Generic HTTP: `url`, aur jo bhi auth aapka gateway maangta hai (`bearerToken`,
  basic auth, ya custom header), plus `fieldMap` agar field ke naam alag hain.
- Timeout: `timeoutSeconds` (default 15).
- Keys `.env` me rakho, code me nahi.

## Dhyan rakhne wali baatein

- Tests offline hain: local `nova::Http::Server` fake provider banata hai
  (`tests/Integrations/IntegrationsKitTest.cpp`).
- `SmsClient::retry` provider ko dobara call karta hai — same message do baar
  jaa sakta hai, isliye SMS ke liye bada retry count mat rakho.
- Template engine `{{var}}` replace karta hai; escaping nahi karta (SMS plain
  text hai).

# MailTemplate — email templates + queued mail (Section K)

`nova::MailTemplate` = subject + HTML + text, ek chhote `{{var}}` /
`{{#if}}` / `{{#each}}` renderer ke saath, layout support, aur `nova::MailJob`
jo rendered message ko `nova::Queue` par daal deta hai (worker baad me
`nova::Mail` transport se bhejta hai).

```cpp
#include <nova/MailTemplate.hpp>

nova::MailTemplate tpl("order-shipped",
    "Order {{ order.id }} nikal gaya",
    "<p>Hi {{ name }}, order {{ order.id }} kal pahunchega.</p>",
    "Hi {{ name }}, order {{ order.id }} kal pahunchega.");
tpl.from("no-reply@shop.in")
   .layout("<html><body>{{{content}}}</body></html>");

nova::Json data = nova::Json::object();
data["name"] = "Ravi";
data["order"] = nova::Json::object({{"id", "42"}});

nova::Mail::Message msg = tpl.build("ravi@example.com", data);

nova::Queue queue;
auto transport = std::make_shared<nova::Mail::LogTransport>();
std::string jobId = nova::MailJob::push(queue, tpl, "ravi@example.com", data);

nova::Worker worker(queue);
nova::MailJob::registerHandler(worker, transport);   // "mail.send" handler
worker.run(10);                                      // ab bhej dega
```

## Template syntax

| Syntax | Matlab |
|---|---|
| `{{ name }}` | value (HTML part me `& < > " '` escape hote hain) |
| `{{{ rawHtml }}}` | value, bina escape |
| `{{ a.b.c }}` | nested Json path; array index bhi: `{{ items.0.title }}` |
| `{{ this }}` | current scope ki value (`#each` ke andar) |
| `{{#if paid}} ... {{else}} ... {{/if}}` | truthy ho to pehla hissa |
| `{{#each items}} ... {{/each}}` | array/object par loop |
| `{{@index}}` `{{@first}}` `{{@last}}` `{{@key}}` | loop meta (object me `@key`) |
| `{{! comment }}` | hatta diya jaata hai |

- `{{#each}}` khaali list/object par `{{else}}` hissa chalta hai.
- `#each` ke andar element ke fields seedhe naam se milte hain (`{{title}}`),
  aur bahar ke variables bhi (scope chain upar jaati hai).
- Missing variable -> khaali string. Band na hua `{{#if}}` -> literal text
  reh jaata hai (crash nahi).
- Subject aur text part me escaping **nahi** hoti; HTML part me hoti hai
  (`escapeHtml(false)` se band).

## `nova::MailTemplate`

| Method | Kaam |
|---|---|
| `MailTemplate(name, subject, html, text = "")` | template banao |
| `subject(src)` / `html(src)` / `text(src)` | sources set karo |
| `layout(html)` | layout, `{{{content}}}` par rendered html aata hai |
| `from(address)` / `replyTo(address)` | message ke headers |
| `with(key, value)` / `data(Json)` | default data (render data se merge hota hai, caller jeetta hai) |
| `escapeHtml(bool)` | HTML escaping (default `true`) |
| `renderSubject(data)` / `renderHtml(data)` / `renderText(data)` | alag-alag parts |
| `build(to, data)` / `build(vector<to>, data)` | `nova::Mail::Message` |
| `applyTo(message, data)` | pehle se bane message par subject/body bhar do |
| `mergedData(data)` | default + caller data |
| `empty()` | subject/html/text sab khaali? |

Renderer alag se bhi use ho sakta hai:

| `nova::MailTemplateRenderer` | Kaam |
|---|---|
| `render(source, data, escapeHtml = false)` | string render |
| `variables(source)` | source me use hue variable ke naam (sorted, unique) |
| `truthy(value)` | `#if` ka truthiness rule |

`MailTemplateError` galat use par throw hota hai.

## `nova::MailJob`

| Method | Kaam |
|---|---|
| `jobName()` | `"mail.send"` (queue job ka naam) |
| `push(queue, tpl, to, data = {}, delaySeconds = 0)` | template render karke queue par; job id wapas |
| `push(queue, message, delaySeconds = 0)` | ready message queue par |
| `payloadFromMessage(msg)` / `messageFromPayload(payload)` | JSON round trip |
| `handle(payload, transport, error = nullptr)` | payload -> message -> transport (fail par `false` + error) |
| `registerHandler(registry, transport)` / `registerHandler(worker, transport)` | `"mail.send"` handler register |

Payload JSON me `from, to[], cc[], bcc[], replyTo, subject, text, html, headers{}`
jaate hain — isliye `nova::Queue::file()` ke saath process restart ke baad bhi
kaam karta hai. **Attachments payload me nahi jaate** (base64 bloat se bachne
ke liye) — unhe worker ke andar add karo.

Handler fail hone par throw karta hai, isliye `nova::Worker` job ko retry/failed
store me bhejta hai (queue ka normal behaviour).

## `nova::MailTemplateChannel`

`nova::Notifications::Channel` ka "mail" version jo body `MailTemplate` se
banata hai:

```cpp
nova::Notifications::NotificationManager manager;
manager.addChannel(std::make_shared<nova::MailTemplateChannel>(transport, tpl));

nova::Notifications::Notification n("order.shipped");
n.via("mail").with("order", nova::Json::object({{"id", "42"}}));
manager.send(n, nova::Notifications::Notifiable("ravi@example.com", "Ravi", "u-1"));
```

Render data = template ka default data + notification ka data bag +
`{"notification": <naam>, "notifiable": {"email","name","id"}}`.
Template me `{{ notifiable.name }}` aur `{{ order.id }}` dono milte hain.

## Kya configure karna padega

- `from` address (SPF/DKIM wale domain se), aur bhejne ke liye
  `nova::Mail::SmtpConfig` (`host`, `port`, `username`, `password`, TLS) —
  dekho `docs/mail.md`.
- Worker: `nova::Worker` + `nova::Queue` (memory ya `Queue::file(dir)`), aur
  `MailJob::registerHandler(worker, transport)`.
- Attachments chahiye to worker handler me message par `attach()` karo.
- Template files (`.nova`/`.html`) padhna ho to file padh kar `html(...)` me do —
  `MailTemplate` khud file load nahi karta.

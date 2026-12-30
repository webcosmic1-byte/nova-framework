# Mail + Notifications

Nova me email bhejne aur notification dispatch karne ka poora setup ek jagah hai.

- `#include <nova/Mail.hpp>` — `Message`, `MailBuilder`, `SmtpClient`, transports
- `#include <nova/Notification.hpp>` — `Notification`, `Channel`, `MailChannel`, `NotificationManager`

Sab kuch header + ek source me hai, koi extra dependency nahi (Base64 / Template / Uuid Nova ke andar se hi aate hain).

---

## 1. `nova::Mail::Message` — ek email

`Message` ek RFC 5322 + MIME message banata hai:

- `from`, `to`, `cc`, `bcc`, `replyTo`, `subject`, `text`, `html`
- `attachments` (filename + bytes + mime)
- extra `extraHeaders` (custom `X-...` headers)

```cpp
#include <nova/Mail.hpp>

nova::Mail::Message msg;
msg.from = "nova@example.com";
msg.to.push_back("ravi@example.com");
msg.cc.push_back("boss@example.com");
msg.replyTo = "support@example.com";
msg.subject = "Order shipped";
msg.text = "Namaste Ravi,\nAapka order #42 bhej diya gaya hai.\n";

std::string raw = msg.toRaw();     // poora message: headers + CRLF + body
```

Fluent style bhi chalta hai:

```cpp
nova::Mail::Message msg;
msg.setFrom("nova@example.com")
   .addTo("ravi@example.com")
   .setSubject("Hello")
   .setText("Namaste!")
   .addHeader("X-Trace-Id", "trace-9");
```

### Headers

`toRaw()` ye headers banata hai (sab **CRLF** — `\r\n`, kabhi akela `\n` nahi):

```
From: nova@example.com
To: ravi@example.com
Cc: boss@example.com
Reply-To: support@example.com
Subject: Order shipped
Date: Wed, 30 Dec 2026 04:33:14 +0000
Message-ID: <uuid@example.com>
MIME-Version: 1.0
Content-Type: text/plain; charset=UTF-8
Content-Transfer-Encoding: quoted-printable
X-Mailer: nova-framework
```

- **Folding** — 76 column se lambi header value `\r\n ` (CRLF + space) par fold hoti hai
  (`foldHeader(name, value)`).
- **Header injection** — value me CR/LF aaye to wo space ban jata hai
  (`sanitizeHeaderValue`), isliye `subject = "Hi\r\nBcc: attacker@evil.com"` se naya
  header nahi banega.
- **Non-ASCII subject** — `=?UTF-8?B?...?=` (RFC 2047) me encode hota hai
  (`encodeWord`).
- `Date` khali chhodo to abhi ka time (UTC, `+0000`), ya `msg.date = "..."` se khud do.
- `Message-ID` khali chhodo to `Uuid::v4()` se banega, ya `msg.messageId = "abc@example.com"`.

### Bcc aur `toRaw()`

```cpp
msg.toRaw();        // Bcc header bhi (default, "complete message")
msg.toRaw(false);   // Bcc header nahi — SMTP bhejte waqt yahi use hota hai
```

Bhejte waqt `RCPT TO` me bcc wale bhi jate hain, par message me `Bcc:` line nahi jaati (RFC 5322).

### Body encoding

| Kab | Kya hota hai |
|---|---|
| sirf `text` | `text/plain; charset=UTF-8` |
| sirf `html` | `text/html; charset=UTF-8` |
| `text` + `html` | `multipart/alternative` |
| koi attachment | `multipart/mixed` (andar alternative ya single part) |

Transfer encoding: `msg.encoding` se choose karo —

```cpp
msg.encoding = nova::Mail::Message::Encoding::Auto;             // default
msg.encoding = nova::Mail::Message::Encoding::QuotedPrintable;  // text ke liye
msg.encoding = nova::Mail::Message::Encoding::Base64;           // 8-bit safe
```

- **Quoted-printable** (`encodeQuotedPrintable`): `=3D`, 8-bit bytes `=C3=A9` jaise,
  75 column par soft break `=\r\n`, line ke end ka space `=20`. Text body ke liye default.
- **Base64** (`encodeBase64`): 76 char par wrap, attachment hamesha base64.
- Attachment part me `Content-Type`, `Content-Transfer-Encoding: base64` aur
  `Content-Disposition: attachment; filename="..."` aata hai (filename me quote/CRLF escape hota hai).

```cpp
msg.attach("report.txt", "hello world", "text/plain");   // filename, bytes, mime
msg.attach(nova::Mail::Attachment("logo.png", pngBytes, "image/png"));
```

`boundary()` / `contentType()` / `isMultipart()` se message ke top-level details nikal sakte ho.
`toRaw()` recipient ya `from` khali ho to `MailError` throw karta hai.

---

## 2. `MailBuilder` — fluent builder + template bodies

```cpp
nova::Mail::Message msg = nova::Mail::MailBuilder()
    .from("nova@example.com")
    .to("ravi@example.com")
    .cc("boss@example.com")
    .bcc("audit@example.com")
    .replyTo("support@example.com")
    .subject("Aapka order")
    .text("plain body")
    .html("<b>html body</b>")
    .attach("bill.txt", "Rs 100", "text/plain")
    .header("X-App", "nova")
    .build();                    // -> nova::Mail::Message
```

### Template se body (`nova::Template` + `Json` data)

```cpp
auto msg = nova::Mail::MailBuilder()
    .from("nova@example.com")
    .to("ravi@example.com")
    .subject("Order")
    .templateSource("Namaste {{ $name }}, order #{{ $id }} ready hai.")
    .with("name", "Ravi")
    .with("id", 42)
    .build();
// msg.text == "Namaste Ravi, order #42 ready hai."
```

- `templateSource(source, data)` — text body ka template
- `templateFile(path, data)` — file se template (`views/mail/welcome.nova`)
- `htmlTemplateSource(source, data)` / `htmlTemplateFile(path, data)` — HTML body
- `templateData(Json)` — poora data bag ek saath, `with(key, value)` — ek-ek key
- Template me `@if`, `@foreach`, `@include` sab chalte hain (dekho `docs/view.md`).
- Render **escape OFF** ke saath hota hai — plain-text mail me `&lt;` nahi chahiye.
- Template file na mile to `MailError` (ya `renderTemplateFile` se seedha).

```cpp
nova::Mail::renderTemplate("{{ $a }} + {{ $b }}", nova::Json::object({{"a", 1}, {"b", 2}})); // "1 + 2"
nova::Mail::renderTemplateFile("views/mail/otp.nova", data);
```

---

## 3. SMTP client

Plain TCP SMTP: **greeting → EHLO → AUTH (LOGIN/PLAIN) → MAIL FROM → RCPT TO → DATA → QUIT**.

```cpp
nova::Mail::SmtpConfig cfg;
cfg.host = "smtp.example.com";
cfg.port = 587;
cfg.username = "user";
cfg.password = "secret";
cfg.authMethod = "auto";      // auto | login | plain | none
cfg.timeoutSeconds = 10;
cfg.heloName = "localhost";
cfg.startTls = false;         // true -> STARTTLS (NOVA_HAS_TLS ke bina MailError)

nova::Mail::SmtpClient client(cfg);
client.send(msg);             // poori dialogue ek call me
```

Har step fail hone par **`nova::Mail::MailError`** throw hota hai:

```cpp
try {
    client.send(msg);
} catch (const nova::Mail::MailError& e) {
    // e.code()   -> server ka code (550, 421, ...); 0 = local error (socket/input)
    // e.reply()  -> server ka poora reply text (multi-line bhi)
    // e.what()   -> "smtp: RCPT TO fail hua: 550 5.1.1 no such user"
}
```

Low-level steps alag-alag bhi call kar sakte ho (tests me kaam aata hai):

```cpp
client.connect();                     // TCP + 220 greeting
client.ehlo();                        // EHLO <heloName>
client.authenticate();                // config ke hisaab se AUTH LOGIN / AUTH PLAIN
client.mailFrom("nova@example.com");
client.rcptTo("ravi@example.com");
client.data(msg.toRaw(false));        // DATA ... "." (dot-stuffing ke saath)
client.quit();                        // QUIT + socket band
```

Debug ke liye: `client.transcript()` (bheja/liya gaya har line), `client.lastCode()`,
`client.lastReply()`, `client.connected()`.

**Dot-stuffing**: DATA me jis line ke shuru me `.` hai uske aage ek aur `.` lagta hai,
aur end me `\r\n.\r\n`. (Fake server test isi ko check karta hai.)

**STARTTLS**: `cfg.startTls = true` par `STARTTLS` command jati hai, par handshake sirf
TLS-enabled build me hota hai. TLS off build me saaf `MailError` aata hai — chup-chaap
plain me downgrade nahi hota.

---

## 4. Transports — "message kaise jaaye"

`nova::Mail::Transport` ek chhota interface hai: `send(Message)` + `name()`.
Ek hi `send()` signature hone se notification channel me koi bhi transport lag sakta hai.

```cpp
// (a) SMTP
auto smtp = std::make_shared<nova::Mail::SmtpTransport>(cfg);
smtp->send(msg);                            // name() == "smtp"

// (b) log transport — kahin nahi jaata, yaad rakhta hai (tests / dry-run)
auto log = std::make_shared<nova::Mail::LogTransport>();
log->send(msg);
log->count();                               // 1
log->last().subject;                        // "Order shipped"
log->messages();  log->clear();             // name() == "log"

// (c) sendmail fallback — raw message file me likho
nova::Mail::SendmailTransport sendmail("/var/tmp/nova-outbox");
sendmail.send(msg);                         // <dir>/<uuid>.eml
sendmail.writtenFiles();                    // likhi gayi files

// (d) sendmail fallback — command hook (aap khud `sendmail -t` chalao)
nova::Mail::SendmailTransport hooked("", [](const std::string& raw) {
    // raw = poora RFC 5322 message
});
```

Na directory na hook di to `send()` `MailError` throw karta hai.

---

## 5. Notifications

`nova::Notifications` me teen cheezein hain: `Notification` (kya bhejna hai),
`Channel` (kahan bhejna hai), `NotificationManager` (dispatch + per-channel result).

```cpp
#include <nova/Notification.hpp>

using namespace nova::Notifications;

Notification n("order.shipped");
n.via("mail").via("sms").with("order", 42).with("name", "Ravi");
```

### Channels

`Channel` interface:

```cpp
class Channel {
public:
    virtual std::string name() const = 0;
    virtual ChannelResult send(const Notification&, const Notifiable&) = 0;
};
```

**MailChannel** — template render karke transport se bhejta hai:

```cpp
auto mail = std::make_shared<MailChannel>(smtpTransport);   // ya logTransport
mail->from("noreply@example.com");
mail->subjectTemplate("[Nova] {{ $notification }} — {{ $name }}");
mail->textTemplate("Namaste {{ $name }}, order #{{ $order }} ship ho gaya.");
mail->htmlTemplate("<p>Namaste {{ $name }}</p>");
mail->templateData(nova::Json::object({{"brand", "Nova"}}));
```

Template data me ye cheezein automatically aati hain:

- notification ka `data()` (jo `with()` se diya)
- `$notification` — notification ka naam
- `$notifiable` — `{ email, name, id }`

Subject/text/html me se koi template na diya ho to default text body ban jaata hai
(notification ka naam + data ka JSON dump).

**CallbackChannel** — custom channel hook (SMS, push, Slack... kuch bhi):

```cpp
auto sms = std::make_shared<CallbackChannel>("sms",
    [](const Notification& n, const Notifiable& to) {
        if (to.email.empty()) return ChannelResult::failure("email nahi hai");
        // ... apna gateway call karo ...
        return ChannelResult::success();
    });
sms->callCount();     // kitni baar chala
```

Handler jo bhi throw kare, wo `ChannelResult::failure(...)` ban jata hai — dispatch nahi rukta.

### Manager + result

```cpp
NotificationManager manager;
manager.addChannel(mail);        // naam se register hota hai (mail->name() == "mail")
manager.addChannel(sms);
manager.hasChannel("sms");       // true
manager.channel("sms");          // shared_ptr<Channel>
manager.channelNames();          // {"mail", "sms"}

DispatchResult r = manager.send(n, Notifiable("ravi@example.com", "Ravi", "u-1"));
// ya shortcut: manager.send(n, "ravi@example.com", "Ravi");

r.ok();                  // saare channels pass?
r.successCount();        // 2
r.failureCount();        // 0
r.outcomes();            // [{channel, ok, error}, ...]
r.has("sms");            // ye channel chala tha?
r.forChannel("mail").ok; // us channel ka result (na mile -> ok=false)
```

- `via()` me diya channel register nahi hai to us channel ka outcome fail hota hai
  (`"channel register nahi hai: pigeon"`) — baaki channels phir bhi chalte hain.
- `via()` hi nahi diya to ek `(none)` outcome fail aata hai.
- MailChannel me transport fail ho (SMTP down) to `r.forChannel("mail").error` me
  wahi `MailError` ka message aata hai.

---

## 6. End-to-end example

```cpp
#include <nova/Mail.hpp>
#include <nova/Notification.hpp>

nova::Mail::SmtpConfig cfg;
cfg.host = "127.0.0.1";
cfg.port = 2525;
cfg.authMethod = "none";

auto transport = std::make_shared<nova::Mail::SmtpTransport>(cfg);

nova::Notifications::NotificationManager manager;
auto mail = std::make_shared<nova::Notifications::MailChannel>(transport);
mail->from("noreply@example.com");
mail->subjectTemplate("Hello {{ $name }}");
mail->textTemplate("Body for {{ $name }}");
manager.addChannel(mail);

nova::Notifications::Notification n("welcome");
n.via("mail").with("name", "Ravi");

auto result = manager.send(n, "ravi@example.com", "Ravi");
if (!result.ok()) {
    // result.forChannel("mail").error dekho
}
```

---

## 7. Errors

- `nova::Mail::MailError` — mail module ka har error. `code()` (server code, 0 = local),
  `reply()` (server ka text).
- Notification channel kabhi throw nahi karta — har failure `ChannelResult` /
  `DispatchResult` me aata hai.

## 8. Tests

`tests/Mail/MailTest.cpp` (212 checks) me:

- MIME helpers: quoted-printable round-trip, base64 wrap, RFC 2047 word, folding, date, injection
- message building: headers, CRLF-only, Bcc on/off, multipart/alternative, multipart/mixed,
  attachment base64 decode-back
- `MailBuilder` + template bodies (`templateSource`, `templateFile`, `with`, `templateData`)
- transports: log, sendmail directory + hook
- SMTP dialogue ek **fake in-process server** (127.0.0.1, ephemeral port) ke saath —
  greeting, EHLO, AUTH LOGIN, AUTH PLAIN, MAIL FROM, RCPT TO, DATA (dot-stuffing), QUIT
- error path: server 550 -> `MailError` with code + reply; band port -> code 0
- notifications: mail + custom channel, unknown channel, khali email, transport fail
- end-to-end: notification -> mail channel -> SMTP -> fake server

// ============================================================
//  tests/Integrations/IntegrationsKitTest.cpp — Section K chunk 5
//  OTP, SMS, Push, Payment (Razorpay + Stripe), MailTemplate + MailJob
//
//  Sab OFFLINE hai: provider ke liye ek local nova::Http::Server
//  (127.0.0.1:0) fake endpoint banata hai, koi asli API call nahi.
// ============================================================

#include <nova/Http/Request.hpp>
#include <nova/Http/Response.hpp>
#include <nova/Http/Server.hpp>
#include <nova/MailTemplate.hpp>
#include <nova/Otp.hpp>
#include <nova/Payment.hpp>
#include <nova/Push.hpp>
#include <nova/Sms.hpp>
#include <nova/Test.hpp>

#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

using namespace nova;

namespace {

// fake provider server jo aakhri request yaad rakhta hai
struct FakeServerState {
    std::mutex mutex;
    std::string method;
    std::string path;
    std::string body;
    std::string authorization;
    std::string contentType;
    int hits = 0;
};

std::string jsonResponseText(const std::string& body)
{
    return body;
}

// sab routes ek hi handler me (path dekh kar jawab)
void installRoutes(Server& server, FakeServerState& state, const std::string& fcmProject)
{
    const std::string fcmPath = "/v1/projects/" + fcmProject + "/messages:send";

    server.onRequest([&state, fcmPath](const Http::Request& req, Http::Response& res) {
        {
            std::lock_guard<std::mutex> lock(state.mutex);
            state.method = req.method();
            state.path = req.path();
            state.body = req.body();
            state.authorization = req.header("Authorization");
            state.contentType = req.header("Content-Type");
            ++state.hits;
        }

        const std::string path = req.path();
        std::string payload;

        if (path == "/Messages.json") {
            payload = R"({"sid":"SM1234567890","status":"queued"})";
        } else if (path == "/sms/send") {
            payload = R"({"id":"sms-1","ok":true})";
        } else if (path == "/push/webhook") {
            payload = R"({"id":"hook-1"})";
        } else if (path == fcmPath) {
            payload = R"({"name":"projects/nova-app/messages/0:1234"})";
        } else if (path == "/v1/orders") {
            payload = R"({"id":"order_ABC123","entity":"order","amount":50000,"currency":"INR",)"
                      R"("receipt":"rcpt_42","status":"created"})";
        } else if (path == "/v1/payments/pay_XYZ789") {
            payload = R"({"id":"pay_XYZ789","order_id":"order_ABC123","amount":50000,)"
                      R"("amount_refunded":0,"currency":"INR","status":"captured","method":"upi",)"
                      R"("email":"ravi@example.com","contact":"+919812345678"})";
        } else if (path == "/v1/payment_intents") {
            payload = R"({"id":"pi_3NxAbC","client_secret":"pi_3NxAbC_secret_xyz",)"
                      R"("amount":50000,"currency":"inr","status":"requires_payment_method"})";
        } else if (path == "/v1/orders/bad") {
            res = Http::Response::text(R"({"error":{"description":"amount kam hai"}})", 400);
            res.setContentType("application/json");
            return;
        } else {
            res = Http::Response::notFound("no route");
            return;
        }

        res = Http::Response::text(jsonResponseText(payload), 200);
        res.setContentType("application/json");
    });
}

// ============================================================
//  1. OTP
// ============================================================
void testOtp()
{
    // ---- config validation ----
    {
        OtpConfig bad;
        NOVA_CHECK_THROWS(Otp{bad});                  // secret khaali

        OtpConfig badDigits;
        badDigits.secret = "s";
        badDigits.digits = 3;
        NOVA_CHECK_THROWS(Otp{badDigits});

        OtpConfig badTtl;
        badTtl.secret = "s";
        badTtl.ttlSeconds = 0;
        NOVA_CHECK_THROWS(Otp{badTtl});
    }

    OtpConfig cfg;
    cfg.secret = "otp-secret";
    cfg.digits = 6;
    cfg.ttlSeconds = 300;
    cfg.maxAttempts = 3;
    cfg.resendCooldownSeconds = 30;
    Otp otp(cfg);

    // ---- code generation ----
    const std::string code = otp.generateCode();
    NOVA_CHECK_EQ(code.size(), static_cast<std::size_t>(6));
    bool allDigits = true;
    for (char c : code) {
        if (c < '0' || c > '9') allDigits = false;
    }
    NOVA_CHECK_TRUE(allDigits);

    // do baar me ek hi code aane ka chance 1e-6 — practically alag honge
    const std::string codeA = otp.generateCode();
    const std::string codeB = otp.generateCode();
    NOVA_CHECK_TRUE(codeA != code || codeB != code);

    // ---- known vector: HMAC-SHA256("otp-secret", "123456") ----
    NOVA_CHECK_STR_EQ(Otp::hashCode("otp-secret", "123456"),
                      "e15bdb952908329aa94ef673398663e61d4df9d91847f29b912698b1636224f6");
    NOVA_CHECK_STR_EQ(otp.hashCode("123456"),
                      "e15bdb952908329aa94ef673398663e61d4df9d91847f29b912698b1636224f6");

    // ---- issue + verify (sahi code) ----
    const std::int64_t now = 1700000000;
    const Otp::Issued issued = otp.issueNew(now);
    NOVA_CHECK_EQ(issued.code.size(), static_cast<std::size_t>(6));
    NOVA_CHECK_FALSE(issued.token.empty());
    NOVA_CHECK_EQ(issued.expiresAt, now + 300);

    OtpToken parsed;
    NOVA_CHECK_TRUE(otp.parse(issued.token, parsed));
    NOVA_CHECK_EQ(parsed.expiresAt, now + 300);
    NOVA_CHECK_EQ(parsed.attempts, 0);
    NOVA_CHECK_STR_EQ(parsed.codeHash, otp.hashCode(issued.code));
    NOVA_CHECK_FALSE(parsed.expired(now));
    NOVA_CHECK_EQ(parsed.secondsLeft(now), static_cast<std::int64_t>(300));

    const OtpVerifyResult good = otp.verify(issued.token, issued.code, now + 5);
    NOVA_CHECK_TRUE(good.ok);
    NOVA_CHECK_STR_EQ(good.reason, "");
    NOVA_CHECK_EQ(good.attemptsLeft, 3);

    // token me code plain nahi hai
    NOVA_CHECK_TRUE(issued.token.find(issued.code) == std::string::npos);

    // ---- galat code: mismatch + naya token (attempts badha ke) ----
    const OtpVerifyResult bad1 = otp.verify(issued.token, "000000", now + 5);
    NOVA_CHECK_FALSE(bad1.ok);
    NOVA_CHECK_STR_EQ(bad1.reason, "mismatch");
    NOVA_CHECK_EQ(bad1.attemptsLeft, 2);
    NOVA_CHECK_FALSE(bad1.token.empty());

    OtpToken afterBad;
    NOVA_CHECK_TRUE(otp.parse(bad1.token, afterBad));
    NOVA_CHECK_EQ(afterBad.attempts, 1);
    NOVA_CHECK_EQ(otp.attemptsLeft(bad1.token), 2);

    // sahi code ab bhi chalega (naye token par)
    const OtpVerifyResult afterMismatch = otp.verify(bad1.token, issued.code, now + 5);
    NOVA_CHECK_TRUE(afterMismatch.ok);
    NOVA_CHECK_EQ(afterMismatch.attemptsLeft, 2);

    // ---- attempt limit ----
    const OtpVerifyResult bad2 = otp.verify(bad1.token, "111111", now + 5);
    NOVA_CHECK_STR_EQ(bad2.reason, "mismatch");
    NOVA_CHECK_EQ(bad2.attemptsLeft, 1);
    const OtpVerifyResult bad3 = otp.verify(bad2.token, "222222", now + 5);
    NOVA_CHECK_STR_EQ(bad3.reason, "mismatch");
    NOVA_CHECK_EQ(bad3.attemptsLeft, 0);

    const OtpVerifyResult locked = otp.verify(bad3.token, issued.code, now + 5);
    NOVA_CHECK_FALSE(locked.ok);
    NOVA_CHECK_STR_EQ(locked.reason, "too_many_attempts");

    // ---- expiry ----
    const OtpVerifyResult expired = otp.verify(issued.token, issued.code, now + 300);
    NOVA_CHECK_FALSE(expired.ok);
    NOVA_CHECK_STR_EQ(expired.reason, "expired");
    NOVA_CHECK_EQ(otp.expiresAt(issued.token), now + 300);

    // ---- tampered / galat token ----
    OtpVerifyResult tampered;
    NOVA_CHECK_FALSE(otp.verify("kuch.bhi", issued.code, now).ok);
    NOVA_CHECK_STR_EQ(otp.verify("kuch.bhi", issued.code, now).reason, "invalid_token");

    std::string flipped = issued.token;
    flipped[flipped.size() - 1] = flipped[flipped.size() - 1] == 'a' ? 'b' : 'a';
    NOVA_CHECK_FALSE(otp.verify(flipped, issued.code, now).ok);

    // doosre secret se bana token is otp par valid nahi
    OtpConfig otherCfg = cfg;
    otherCfg.secret = "koi-aur-secret";
    Otp other(otherCfg);
    const Otp::Issued otherIssued = other.issueNew(now);
    NOVA_CHECK_FALSE(otp.verify(otherIssued.token, otherIssued.code, now).ok);
    NOVA_CHECK_EQ(otp.expiresAt(otherIssued.token), static_cast<std::int64_t>(-1));
    NOVA_CHECK_EQ(otp.attemptsLeft(otherIssued.token), -1);

    // ---- resend throttle ----
    const std::string phone = "+919812345678";
    NOVA_CHECK_TRUE(otp.canResend(phone, now));
    NOVA_CHECK_EQ(otp.resendWait(phone, now), 0);
    otp.markSent(phone, now);
    NOVA_CHECK_FALSE(otp.canResend(phone, now + 10));
    NOVA_CHECK_EQ(otp.resendWait(phone, now + 10), 20);
    NOVA_CHECK_TRUE(otp.canResend(phone, now + 30));
    NOVA_CHECK_EQ(otp.resendWait(phone, now + 30), 0);
    // doosra number throttle se free hai
    NOVA_CHECK_TRUE(otp.canResend("+919800000000", now + 10));
    otp.clearThrottle(phone);
    NOVA_CHECK_TRUE(otp.canResend(phone, now));
    otp.markSent(phone, now);
    otp.clearAllThrottles();
    NOVA_CHECK_TRUE(otp.canResend(phone, now));
}

// ============================================================
//  2. SMS — template render, fake provider, Twilio + HTTP provider
// ============================================================
void testSms()
{
    // ---- template placeholder ----
    std::map<std::string, std::string> vars;
    vars["name"] = "Ravi";
    vars["code"] = "123456";
    NOVA_CHECK_STR_EQ(Sms::SmsClient::render("Hi {{name}}, your code is {{code}}", vars),
                      "Hi Ravi, your code is 123456");
    // spaces allowed
    NOVA_CHECK_STR_EQ(Sms::SmsClient::render("Hi {{ name }}!", vars), "Hi Ravi!");
    // anjaan placeholder waisa hi rehta hai
    NOVA_CHECK_STR_EQ(Sms::SmsClient::render("Hi {{naam}}", vars), "Hi {{naam}}");
    // band na hua tag -> text waisa hi
    NOVA_CHECK_STR_EQ(Sms::SmsClient::render("Hi {{name", vars), "Hi {{name");
    NOVA_CHECK_STR_EQ(Sms::SmsClient::render("koi placeholder nahi", vars),
                      "koi placeholder nahi");

    // ---- fake provider ----
    auto fake = std::make_shared<Sms::FakeSmsProvider>();
    Sms::SmsClient sms(fake);
    sms.from("+15005550006");
    sms.templateText("Hi {{name}}, aapka OTP {{code}} hai");

    const Sms::SmsResult sent = sms.sendTemplate("+919812345678", vars);
    NOVA_CHECK_TRUE(sent.ok);
    NOVA_CHECK_STR_EQ(sent.id, "fake-1");
    NOVA_CHECK_EQ(fake->count(), static_cast<std::size_t>(1));
    NOVA_CHECK_STR_EQ(fake->last().to, "+919812345678");
    NOVA_CHECK_STR_EQ(fake->last().from, "+15005550006");
    NOVA_CHECK_STR_EQ(fake->last().body, "Hi Ravi, aapka OTP 123456 hai");
    NOVA_CHECK_EQ(fake->last().data.size(), static_cast<std::size_t>(2));

    // seedha body
    const Sms::SmsResult plain = sms.send("+919800000000", "Namaste!");
    NOVA_CHECK_TRUE(plain.ok);
    NOVA_CHECK_STR_EQ(fake->last().body, "Namaste!");

    // khaali 'to' -> fail
    const Sms::SmsResult noTo = sms.send("", "kahin nahi jaayega");
    NOVA_CHECK_FALSE(noTo.ok);
    NOVA_CHECK_FALSE(noTo.error.empty());
    NOVA_CHECK_EQ(fake->count(), static_cast<std::size_t>(2));

    // provider fail -> error aata hai, aur retry se doosri koshish
    fake->failNext("network down");
    Sms::SmsClient retrying(fake);
    retrying.retry(1, 0);
    const Sms::SmsResult afterRetry = retrying.send("+919812345678", "retry test");
    NOVA_CHECK_TRUE(afterRetry.ok);          // pehli fail, doosri pass
    NOVA_CHECK_EQ(fake->count(), static_cast<std::size_t>(4));

    // provider set nahi -> graceful fail (throw nahi)
    Sms::SmsClient noProvider;
    const Sms::SmsResult none = noProvider.send("+919812345678", "x");
    NOVA_CHECK_FALSE(none.ok);
    NOVA_CHECK_FALSE(none.error.empty());

    // ---- local fake HTTP server ----
    FakeServerState state;
    Server server;
    server.setHost("127.0.0.1").setPort(0).setTimeout(10).setThreads(2);
    installRoutes(server, state, "nova-app");

    if (!server.startAsync()) {
        NOVA_CHECK_MSG(false, "fake provider server start nahi hua");
        return;
    }
    const std::string base = "http://127.0.0.1:" + std::to_string(server.boundPort());

    // Twilio-jaisa provider
    {
        Sms::TwilioConfig tw;
        tw.accountSid = "ACxxxxxxxxxxxxxxxx";
        tw.authToken = "twilio-auth-token";
        tw.from = "+15005550006";
        tw.baseUrl = base;
        tw.timeoutSeconds = 5;

        Sms::TwilioSmsProvider provider(tw);
        NOVA_CHECK_STR_EQ(provider.name(), "twilio");

        Sms::SmsMessage message;
        message.to = "+919812345678";
        message.body = "Hi Ravi, your code is 123456";
        const Sms::SmsResult res = provider.send(message);
        NOVA_CHECK_TRUE(res.ok);
        NOVA_CHECK_EQ(res.status, 200);
        NOVA_CHECK_STR_EQ(res.id, "SM1234567890");

        std::lock_guard<std::mutex> lock(state.mutex);
        NOVA_CHECK_STR_EQ(state.method, "POST");
        NOVA_CHECK_STR_EQ(state.path, "/Messages.json");
        // basic auth: AccountSid:AuthToken
        NOVA_CHECK_TRUE(state.authorization.rfind("Basic ", 0) == 0);
        NOVA_CHECK_TRUE(state.contentType.find("application/x-www-form-urlencoded") !=
                        std::string::npos);
        NOVA_CHECK_TRUE(state.body.find("To=%2B919812345678") != std::string::npos);
        NOVA_CHECK_TRUE(state.body.find("From=%2B15005550006") != std::string::npos);
        NOVA_CHECK_TRUE(state.body.find("Body=Hi+Ravi%2C+your+code+is+123456") != std::string::npos);
    }

    // from nahi mila -> fail (network par jaata hi nahi)
    {
        Sms::TwilioConfig tw;
        tw.accountSid = "ACx";
        tw.authToken = "token";
        tw.baseUrl = base;
        Sms::TwilioSmsProvider provider(tw);
        Sms::SmsMessage message;
        message.to = "+919812345678";
        message.body = "no from";
        const Sms::SmsResult res = provider.send(message);
        NOVA_CHECK_FALSE(res.ok);
        NOVA_CHECK_FALSE(res.error.empty());
    }

    // generic HTTP provider (JSON + bearer + fieldMap)
    {
        Sms::HttpProviderConfig cfg;
        cfg.url = base + "/sms/send";
        cfg.bearerToken = "sms-api-token";
        cfg.headers["X-Client"] = "nova";
        cfg.fieldMap["to"] = "mobile";
        cfg.fieldMap["body"] = "message";
        cfg.idField = "id";
        cfg.timeoutSeconds = 5;

        Sms::HttpSmsProvider provider(cfg);
        NOVA_CHECK_STR_EQ(provider.name(), "http");

        Sms::SmsMessage message;
        message.to = "+919812345678";
        message.from = "NOVA";
        message.body = "Hello from Nova";
        const Sms::SmsResult res = provider.send(message);
        NOVA_CHECK_TRUE(res.ok);
        NOVA_CHECK_STR_EQ(res.id, "sms-1");

        std::lock_guard<std::mutex> lock(state.mutex);
        NOVA_CHECK_STR_EQ(state.path, "/sms/send");
        NOVA_CHECK_STR_EQ(state.authorization, "Bearer sms-api-token");
        const Json sentBody = Json::parse(state.body);
        NOVA_CHECK_STR_EQ(sentBody["mobile"].asString(), "+919812345678");
        NOVA_CHECK_STR_EQ(sentBody["message"].asString(), "Hello from Nova");
        NOVA_CHECK_STR_EQ(sentBody["from"].asString(), "NOVA");
        NOVA_CHECK_FALSE(sentBody.contains("to"));
    }

    server.stop();
    server.wait();
}

// ============================================================
//  3. Push
// ============================================================
void testPush()
{
    // ---- fake provider + batch ----
    auto fake = std::make_shared<Push::FakePushProvider>();
    Push::PushClient push(fake);

    Push::PushMessage first;
    first.token = "token-1";
    first.title = "Order shipped";
    first.body = "Kal pahunchega";
    first.data["order_id"] = "42";
    const Push::PushResult single = push.send(first);
    NOVA_CHECK_TRUE(single.ok);
    NOVA_CHECK_STR_EQ(single.id, "fake-push-1");
    NOVA_CHECK_EQ(fake->count(), static_cast<std::size_t>(1));
    NOVA_CHECK_STR_EQ(fake->last().title, "Order shipped");

    // khaali token/topic -> provider fail (fake me bhi)
    Push::PushMessage noTarget;
    noTarget.title = "kis ko?";
    NOVA_CHECK_FALSE(push.send(noTarget).ok);

    // batch: ek token unregistered -> baaki pass
    fake->clear();
    fake->failToken("token-2", "unregistered token");
    std::map<std::string, std::string> data;
    data["kind"] = "promo";
    const Push::BatchResult batch =
        push.sendToTokens({"token-1", "token-2", "token-3"}, "Sale", "50% off", data);
    NOVA_CHECK_EQ(batch.size(), static_cast<std::size_t>(3));
    NOVA_CHECK_EQ(batch.successCount(), static_cast<std::size_t>(2));
    NOVA_CHECK_EQ(batch.failureCount(), static_cast<std::size_t>(1));
    NOVA_CHECK_FALSE(batch.allOk());
    NOVA_CHECK_TRUE(batch.results[0].ok);
    NOVA_CHECK_FALSE(batch.results[1].ok);
    NOVA_CHECK_STR_EQ(batch.results[1].error, "unregistered token");
    NOVA_CHECK_EQ(batch.results[1].index, static_cast<std::size_t>(1));
    NOVA_CHECK_TRUE(batch.results[2].ok);
    NOVA_CHECK_EQ(fake->count(), static_cast<std::size_t>(3));

    // provider set nahi
    Push::PushClient noProvider;
    NOVA_CHECK_FALSE(noProvider.send(first).ok);

    // ---- FCM payload ----
    {
        Push::FcmConfig cfg;
        cfg.projectId = "nova-app";
        cfg.bearerToken = "ya29.fake-access-token";
        cfg.baseUrl = "http://127.0.0.1:9";        // sirf URL banane ke liye
        Push::FcmPushProvider provider(cfg);
        NOVA_CHECK_STR_EQ(provider.name(), "fcm");
        NOVA_CHECK_STR_EQ(provider.endpoint(),
                          "http://127.0.0.1:9/v1/projects/nova-app/messages:send");

        Push::PushMessage msg;
        msg.token = "device-token-abc";
        msg.title = "Order shipped";
        msg.body = "Kal pahunchega";
        msg.imageUrl = "https://cdn.example.com/a.png";
        msg.data["order_id"] = "42";
        const Json payload = provider.buildPayload(msg);
        NOVA_CHECK_STR_EQ(payload["message"]["token"].asString(), "device-token-abc");
        NOVA_CHECK_STR_EQ(payload["message"]["notification"]["title"].asString(), "Order shipped");
        NOVA_CHECK_STR_EQ(payload["message"]["notification"]["body"].asString(), "Kal pahunchega");
        NOVA_CHECK_STR_EQ(payload["message"]["notification"]["image"].asString(),
                          "https://cdn.example.com/a.png");
        NOVA_CHECK_STR_EQ(payload["message"]["data"]["order_id"].asString(), "42");
        NOVA_CHECK_FALSE(payload["message"].contains("android"));

        // topic wala message token ke bajaye topic bhejta hai
        Push::PushMessage byTopic;
        byTopic.topic = "news";
        byTopic.title = "Hi";
        const Json topicPayload = provider.buildPayload(byTopic);
        NOVA_CHECK_STR_EQ(topicPayload["message"]["topic"].asString(), "news");
        NOVA_CHECK_FALSE(topicPayload["message"].contains("token"));

        // token/topic dono nahi -> fail (network par nahi jaata)
        Push::PushMessage empty;
        NOVA_CHECK_FALSE(provider.send(empty).ok);
    }

    // ---- local fake HTTP server: FCM + webhook ----
    FakeServerState state;
    Server server;
    server.setHost("127.0.0.1").setPort(0).setTimeout(10).setThreads(2);
    installRoutes(server, state, "nova-app");

    if (!server.startAsync()) {
        NOVA_CHECK_MSG(false, "fake push server start nahi hua");
        return;
    }
    const std::string base = "http://127.0.0.1:" + std::to_string(server.boundPort());

    {
        Push::FcmConfig cfg;
        cfg.projectId = "nova-app";
        cfg.bearerToken = "ya29.fake-access-token";
        cfg.baseUrl = base;
        cfg.timeoutSeconds = 5;

        auto provider = std::make_shared<Push::FcmPushProvider>(cfg);
        Push::PushClient client(provider);

        Push::PushMessage msg;
        msg.token = "device-token-abc";
        msg.title = "Order shipped";
        msg.body = "Kal pahunchega";
        msg.clickAction = "OPEN_ORDER";
        msg.data["order_id"] = "42";

        const Push::PushResult res = client.send(msg);
        NOVA_CHECK_TRUE(res.ok);
        NOVA_CHECK_EQ(res.status, 200);
        NOVA_CHECK_STR_EQ(res.id, "projects/nova-app/messages/0:1234");

        std::lock_guard<std::mutex> lock(state.mutex);
        NOVA_CHECK_STR_EQ(state.method, "POST");
        NOVA_CHECK_STR_EQ(state.path, "/v1/projects/nova-app/messages:send");
        NOVA_CHECK_STR_EQ(state.authorization, "Bearer ya29.fake-access-token");
        NOVA_CHECK_TRUE(state.contentType.find("application/json") != std::string::npos);
        const Json sent = Json::parse(state.body);
        NOVA_CHECK_STR_EQ(sent["message"]["token"].asString(), "device-token-abc");
        NOVA_CHECK_STR_EQ(sent["message"]["notification"]["title"].asString(), "Order shipped");
        NOVA_CHECK_STR_EQ(sent["message"]["data"]["order_id"].asString(), "42");
        NOVA_CHECK_STR_EQ(sent["message"]["android"]["notification"]["click_action"].asString(),
                          "OPEN_ORDER");
    }

    // webhook provider
    {
        Push::WebhookConfig cfg;
        cfg.url = base + "/push/webhook";
        cfg.bearerToken = "hook-token";
        cfg.headers["X-Source"] = "nova";
        cfg.timeoutSeconds = 5;

        Push::WebhookPushProvider provider(cfg);
        NOVA_CHECK_STR_EQ(provider.name(), "webhook");

        Push::PushMessage msg;
        msg.token = "device-token-abc";
        msg.title = "Hello";
        msg.body = "Namaste";
        msg.data["k"] = "v";

        const Push::PushResult res = provider.send(msg);
        NOVA_CHECK_TRUE(res.ok);
        NOVA_CHECK_STR_EQ(res.id, "hook-1");

        std::lock_guard<std::mutex> lock(state.mutex);
        NOVA_CHECK_STR_EQ(state.path, "/push/webhook");
        NOVA_CHECK_STR_EQ(state.authorization, "Bearer hook-token");
        const Json sent = Json::parse(state.body);
        NOVA_CHECK_STR_EQ(sent["token"].asString(), "device-token-abc");
        NOVA_CHECK_STR_EQ(sent["title"].asString(), "Hello");
        NOVA_CHECK_STR_EQ(sent["body"].asString(), "Namaste");
        NOVA_CHECK_STR_EQ(sent["data"]["k"].asString(), "v");
    }

    // url khaali -> graceful fail
    {
        Push::WebhookConfig cfg;
        Push::WebhookPushProvider provider(cfg);
        Push::PushMessage msg;
        msg.token = "t";
        NOVA_CHECK_FALSE(provider.send(msg).ok);
    }

    server.stop();
    server.wait();
}

// ============================================================
//  4. Payment — amounts, signatures (known vectors), gateways
// ============================================================
void testPayment()
{
    // ---- amount helpers (paise me, float nahi) ----
    NOVA_CHECK_EQ(Payment::amountToMinor("199.50"), static_cast<std::int64_t>(19950));
    NOVA_CHECK_EQ(Payment::amountToMinor("199"), static_cast<std::int64_t>(19900));
    NOVA_CHECK_EQ(Payment::amountToMinor("199.5"), static_cast<std::int64_t>(19950));
    NOVA_CHECK_EQ(Payment::amountToMinor("0.01"), static_cast<std::int64_t>(1));
    NOVA_CHECK_EQ(Payment::amountToMinor(".5"), static_cast<std::int64_t>(50));
    NOVA_CHECK_EQ(Payment::amountToMinor(" 1,000.00 "), static_cast<std::int64_t>(100000));
    NOVA_CHECK_EQ(Payment::amountToMinor("-50.25"), static_cast<std::int64_t>(-5025));
    NOVA_CHECK_EQ(Payment::amountToMinor("199.505"), static_cast<std::int64_t>(19951));   // round half up
    NOVA_CHECK_EQ(Payment::amountToMinor("1000", "JPY"), static_cast<std::int64_t>(1000));
    NOVA_CHECK_EQ(Payment::amountToMinor("199.6", "JPY"), static_cast<std::int64_t>(200));
    NOVA_CHECK_THROWS(Payment::amountToMinor("abc"));
    NOVA_CHECK_THROWS(Payment::amountToMinor(""));

    NOVA_CHECK_EQ(Payment::amountToMinor(199.50, "INR"), static_cast<std::int64_t>(19950));
    NOVA_CHECK_EQ(Payment::amountToMinor(19.99, "USD"), static_cast<std::int64_t>(1999));
    NOVA_CHECK_EQ(Payment::amountToMinor(1000.0, "JPY"), static_cast<std::int64_t>(1000));

    NOVA_CHECK_STR_EQ(Payment::formatMinor(19950), "199.50");
    NOVA_CHECK_STR_EQ(Payment::formatMinor(5), "0.05");
    NOVA_CHECK_STR_EQ(Payment::formatMinor(0), "0.00");
    NOVA_CHECK_STR_EQ(Payment::formatMinor(-5025), "-50.25");
    NOVA_CHECK_STR_EQ(Payment::formatMinor(1000, "JPY"), "1000");
    NOVA_CHECK_EQ(Payment::currencyExponent("inr"), 2);
    NOVA_CHECK_EQ(Payment::currencyExponent("JPY"), 0);

    // ---- Razorpay signatures (known vectors, python se compute kiye) ----
    NOVA_CHECK_STR_EQ(Payment::Razorpay::paymentSignature("order_ABC123", "pay_XYZ789",
                                                          "rzp_secret_key_123"),
                      "8027ddaf7aa1a6cfdb4754fee1749bc0d236ed4333dadad61d445ebfe28811ab");
    NOVA_CHECK_STR_EQ(Payment::Razorpay::webhookSignature(R"({"event":"payment.captured"})",
                                                          "whsec_razorpay"),
                      "b178d60f74f63fa9798e704832b7f229161ce322de878f1d397ee97d3267ad0f");

    Payment::RazorpayConfig rzpCfg;
    rzpCfg.keyId = "rzp_test_123";
    rzpCfg.keySecret = "rzp_secret_key_123";
    rzpCfg.webhookSecret = "whsec_razorpay";
    rzpCfg.baseUrl = "http://127.0.0.1:9";          // verify offline hai, network nahi chahiye
    Payment::Razorpay rzp(rzpCfg);

    NOVA_CHECK_TRUE(rzp.verifyPaymentSignature("order_ABC123", "pay_XYZ789",
                                               "8027ddaf7aa1a6cfdb4754fee1749bc0d236ed4333dadad61d445ebfe28811ab"));
    NOVA_CHECK_FALSE(rzp.verifyPaymentSignature("order_ABC123", "pay_XYZ789",
                                                "8027ddaf7aa1a6cfdb4754fee1749bc0d236ed4333dadad61d445ebfe28811aa"));
    // doosra order/payment -> signature match nahi
    NOVA_CHECK_FALSE(rzp.verifyPaymentSignature("order_OTHER", "pay_XYZ789",
                                                "8027ddaf7aa1a6cfdb4754fee1749bc0d236ed4333dadad61d445ebfe28811ab"));
    NOVA_CHECK_FALSE(rzp.verifyPaymentSignature("order_ABC123", "pay_XYZ789", ""));
    NOVA_CHECK_FALSE(rzp.verifyPaymentSignature("", "pay_XYZ789", "abc"));

    NOVA_CHECK_TRUE(rzp.verifyWebhook(R"({"event":"payment.captured"})",
                                      "b178d60f74f63fa9798e704832b7f229161ce322de878f1d397ee97d3267ad0f"));
    NOVA_CHECK_FALSE(rzp.verifyWebhook(R"({"event":"payment.failed"})",
                                       "b178d60f74f63fa9798e704832b7f229161ce322de878f1d397ee97d3267ad0f"));
    NOVA_CHECK_FALSE(rzp.verifyWebhook("{}", ""));

    // webhookSecret khaali -> kuch bhi verify nahi hoga
    Payment::RazorpayConfig noHook = rzpCfg;
    noHook.webhookSecret.clear();
    Payment::Razorpay rzpNoHook(noHook);
    NOVA_CHECK_FALSE(rzpNoHook.verifyWebhook(R"({"event":"payment.captured"})",
                                             "b178d60f74f63fa9798e704832b7f229161ce322de878f1d397ee97d3267ad0f"));

    // ---- Stripe webhook signature (known vector) ----
    const std::string stripePayload = R"({"id":"evt_1","type":"payment_intent.succeeded"})";
    const std::int64_t stripeTs = 1700000000;
    NOVA_CHECK_STR_EQ(Payment::Stripe::webhookSignature(stripePayload, "whsec_stripe", stripeTs),
                      "395127ef2b706aa704dabbca5ad26feee27efb852c415148354dd0aeebf2bfc4");

    Payment::StripeConfig stripeCfg;
    stripeCfg.secretKey = "sk_test_123";
    stripeCfg.webhookSecret = "whsec_stripe";
    stripeCfg.baseUrl = "http://127.0.0.1:9";
    Payment::Stripe stripe(stripeCfg);

    const std::string goodHeader =
        "t=1700000000,v1=395127ef2b706aa704dabbca5ad26feee27efb852c415148354dd0aeebf2bfc4";
    NOVA_CHECK_TRUE(stripe.verifyWebhook(stripePayload, goodHeader, stripeTs));
    NOVA_CHECK_TRUE(stripe.verifyWebhook(stripePayload, goodHeader, stripeTs + 299));
    // tolerance ke bahar -> replay maana jaata hai
    NOVA_CHECK_FALSE(stripe.verifyWebhook(stripePayload, goodHeader, stripeTs + 301));
    // payload badla -> fail
    NOVA_CHECK_FALSE(stripe.verifyWebhook(R"({"id":"evt_2"})", goodHeader, stripeTs));
    // galat signature
    NOVA_CHECK_FALSE(stripe.verifyWebhook(stripePayload, "t=1700000000,v1=deadbeef", stripeTs));
    // khaali / galat format header
    NOVA_CHECK_FALSE(stripe.verifyWebhook(stripePayload, "", stripeTs));
    NOVA_CHECK_FALSE(stripe.verifyWebhook(stripePayload, "v1=395127ef2b706aa704dabbca5ad26feee27efb852c415148354dd0aeebf2bfc4",
                                          stripeTs));
    // ek header me kai v1 (key rotation) — ek match ho gaya to pass
    NOVA_CHECK_TRUE(stripe.verifyWebhook(
        stripePayload,
        "t=1700000000,v1=0000000000000000000000000000000000000000000000000000000000000000,"
        "v1=395127ef2b706aa704dabbca5ad26feee27efb852c415148354dd0aeebf2bfc4",
        stripeTs));
    // tolerance 0 = window check band
    NOVA_CHECK_TRUE(stripe.verifyWebhook(stripePayload, goodHeader, stripeTs + 99999, 0));

    // ---- local fake HTTP server: create order / intent ----
    FakeServerState state;
    Server server;
    server.setHost("127.0.0.1").setPort(0).setTimeout(10).setThreads(2);
    installRoutes(server, state, "nova-app");

    if (!server.startAsync()) {
        NOVA_CHECK_MSG(false, "fake gateway server start nahi hua");
        return;
    }
    const std::string base = "http://127.0.0.1:" + std::to_string(server.boundPort());

    // Razorpay createOrder
    {
        Payment::RazorpayConfig cfg = rzpCfg;
        cfg.baseUrl = base;
        cfg.timeoutSeconds = 5;
        Payment::Razorpay gateway(cfg);

        Payment::RazorpayOrderRequest request;
        request.amount = Payment::amountToMinor("500.00");     // 50000 paise
        request.currency = "INR";
        request.receipt = "rcpt_42";
        request.notes["order_id"] = "42";

        const Payment::RazorpayOrder order = gateway.createOrder(request);
        NOVA_CHECK_TRUE(order.ok);
        NOVA_CHECK_STR_EQ(order.id, "order_ABC123");
        NOVA_CHECK_STR_EQ(order.receipt, "rcpt_42");
        NOVA_CHECK_EQ(order.amount, static_cast<std::int64_t>(50000));
        NOVA_CHECK_STR_EQ(order.currency, "INR");
        NOVA_CHECK_STR_EQ(order.status, "created");
        NOVA_CHECK_EQ(order.statusCode, 200);

        std::lock_guard<std::mutex> lock(state.mutex);
        NOVA_CHECK_STR_EQ(state.method, "POST");
        NOVA_CHECK_STR_EQ(state.path, "/v1/orders");
        NOVA_CHECK_TRUE(state.authorization.rfind("Basic ", 0) == 0);      // keyId:keySecret
        const Json sent = Json::parse(state.body);
        NOVA_CHECK_EQ(sent["amount"].toLong(), static_cast<long long>(50000));
        NOVA_CHECK_STR_EQ(sent["currency"].asString(), "INR");
        NOVA_CHECK_STR_EQ(sent["receipt"].asString(), "rcpt_42");
        NOVA_CHECK_STR_EQ(sent["notes"]["order_id"].asString(), "42");
    }

    // Razorpay fetchPayment
    {
        Payment::RazorpayConfig cfg = rzpCfg;
        cfg.baseUrl = base;
        cfg.timeoutSeconds = 5;
        Payment::Razorpay gateway(cfg);

        const Payment::RazorpayPayment payment = gateway.fetchPayment("pay_XYZ789");
        NOVA_CHECK_TRUE(payment.ok);
        NOVA_CHECK_STR_EQ(payment.id, "pay_XYZ789");
        NOVA_CHECK_STR_EQ(payment.orderId, "order_ABC123");
        NOVA_CHECK_EQ(payment.amount, static_cast<std::int64_t>(50000));
        NOVA_CHECK_STR_EQ(payment.status, "captured");
        NOVA_CHECK_STR_EQ(payment.method, "upi");
        NOVA_CHECK_STR_EQ(payment.email, "ravi@example.com");
        NOVA_CHECK_STR_EQ(payment.contact, "+919812345678");
        NOVA_CHECK_EQ(payment.amountRefunded, static_cast<std::int64_t>(0));

        std::lock_guard<std::mutex> lock(state.mutex);
        NOVA_CHECK_STR_EQ(state.method, "GET");
        NOVA_CHECK_STR_EQ(state.path, "/v1/payments/pay_XYZ789");
    }

    // Razorpay: amount <= 0 -> local fail (network par nahi jaata)
    {
        Payment::RazorpayConfig cfg = rzpCfg;
        cfg.baseUrl = base;
        Payment::Razorpay gateway(cfg);
        Payment::RazorpayOrderRequest request;
        request.amount = 0;
        const Payment::RazorpayOrder order = gateway.createOrder(request);
        NOVA_CHECK_FALSE(order.ok);
        NOVA_CHECK_FALSE(gateway.lastError().empty());
        // missing payment id
        NOVA_CHECK_FALSE(gateway.fetchPayment("").ok);
        // keys khaali
        Payment::RazorpayConfig emptyCfg;
        emptyCfg.baseUrl = base;
        Payment::Razorpay noKeys(emptyCfg);
        NOVA_CHECK_FALSE(noKeys.createOrder(request).ok);
    }

    // Stripe createPaymentIntent (form-encoded)
    {
        Payment::StripeConfig cfg = stripeCfg;
        cfg.baseUrl = base;
        cfg.timeoutSeconds = 5;
        Payment::Stripe gateway(cfg);

        std::map<std::string, std::string> metadata;
        metadata["order_id"] = "42";
        const Payment::StripePaymentIntent intent =
            gateway.createPaymentIntent(Payment::amountToMinor("500.00"), "inr", metadata,
                                        "Order #42", "ravi@example.com");
        NOVA_CHECK_TRUE(intent.ok);
        NOVA_CHECK_STR_EQ(intent.id, "pi_3NxAbC");
        NOVA_CHECK_STR_EQ(intent.clientSecret, "pi_3NxAbC_secret_xyz");
        NOVA_CHECK_EQ(intent.amount, static_cast<std::int64_t>(50000));
        NOVA_CHECK_STR_EQ(intent.currency, "inr");
        NOVA_CHECK_STR_EQ(intent.status, "requires_payment_method");

        std::lock_guard<std::mutex> lock(state.mutex);
        NOVA_CHECK_STR_EQ(state.method, "POST");
        NOVA_CHECK_STR_EQ(state.path, "/v1/payment_intents");
        NOVA_CHECK_STR_EQ(state.authorization, "Bearer sk_test_123");
        NOVA_CHECK_TRUE(state.contentType.find("application/x-www-form-urlencoded") !=
                        std::string::npos);
        NOVA_CHECK_TRUE(state.body.find("amount=50000") != std::string::npos);
        NOVA_CHECK_TRUE(state.body.find("currency=inr") != std::string::npos);
        NOVA_CHECK_TRUE(state.body.find("metadata%5Border_id%5D=42") != std::string::npos);
        NOVA_CHECK_TRUE(state.body.find("description=Order+%2342") != std::string::npos);
        NOVA_CHECK_TRUE(state.body.find("receipt_email=ravi%40example.com") != std::string::npos);
    }

    // Stripe: amount <= 0 / khaali key -> local fail
    {
        Payment::StripeConfig cfg = stripeCfg;
        cfg.baseUrl = base;
        Payment::Stripe gateway(cfg);
        NOVA_CHECK_FALSE(gateway.createPaymentIntent(0, "inr").ok);
        NOVA_CHECK_FALSE(gateway.lastError().empty());
        NOVA_CHECK_FALSE(gateway.retrievePaymentIntent("").ok);

        Payment::StripeConfig emptyCfg;
        emptyCfg.baseUrl = base;
        Payment::Stripe noKeys(emptyCfg);
        NOVA_CHECK_FALSE(noKeys.createPaymentIntent(50000, "inr").ok);
    }

    // dead endpoint -> graceful fail (throw nahi)
    {
        Payment::StripeConfig dead = stripeCfg;
        dead.baseUrl = "http://127.0.0.1:1";
        dead.timeoutSeconds = 2;
        Payment::Stripe gateway(dead);
        const Payment::StripePaymentIntent intent = gateway.createPaymentIntent(50000, "inr");
        NOVA_CHECK_FALSE(intent.ok);
        NOVA_CHECK_FALSE(intent.error.empty());
    }

    server.stop();
    server.wait();
}

// ============================================================
//  5. MailTemplate — renderer, layout, MailJob (queue), notification channel
// ============================================================
void testMailTemplate()
{
    // ---- renderer: variable + escape ----
    Json data = Json::object();
    data["name"] = "Ravi <admin>";
    data["order"] = Json::object();
    data["order"]["id"] = 42;
    data["order"]["paid"] = true;
    data["items"] = Json::array({Json::object({{"title", "Chai"}}),
                                 Json::object({{"title", "Samosa"}})});

    NOVA_CHECK_STR_EQ(MailTemplateRenderer::render("Hi {{ name }}!", data),
                      "Hi Ravi <admin>!");
    NOVA_CHECK_STR_EQ(MailTemplateRenderer::render("Hi {{ name }}!", data, true),
                      "Hi Ravi &lt;admin&gt;!");
    NOVA_CHECK_STR_EQ(MailTemplateRenderer::render("Hi {{{ name }}}!", data, true),
                      "Hi Ravi <admin>!");
    NOVA_CHECK_STR_EQ(MailTemplateRenderer::render("Order {{order.id}} paid={{order.paid}}", data),
                      "Order 42 paid=true");
    NOVA_CHECK_STR_EQ(MailTemplateRenderer::render("Item {{items.1.title}}", data), "Item Samosa");
    // missing key -> khaali
    NOVA_CHECK_STR_EQ(MailTemplateRenderer::render("[{{ nope }}]", data), "[]");
    // comment hatta hai
    NOVA_CHECK_STR_EQ(MailTemplateRenderer::render("a{{! ye comment hai }}b", data), "ab");

    // ---- {{#if}} / {{else}} ----
    NOVA_CHECK_STR_EQ(MailTemplateRenderer::render("{{#if order.paid}}PAID{{else}}PENDING{{/if}}", data),
                      "PAID");
    NOVA_CHECK_STR_EQ(
        MailTemplateRenderer::render("{{#if order.nahi}}PAID{{else}}PENDING{{/if}}", data),
        "PENDING");
    NOVA_CHECK_STR_EQ(MailTemplateRenderer::render("{{#if order.nahi}}x{{/if}}ok", data), "ok");
    // nested if
    NOVA_CHECK_STR_EQ(
        MailTemplateRenderer::render("{{#if order.paid}}{{#if order.nahi}}a{{else}}b{{/if}}{{/if}}",
                                     data),
        "b");
    // band na hua block -> literal rehta hai
    NOVA_CHECK_STR_EQ(MailTemplateRenderer::render("{{#if order.paid}}x", data),
                      "{{#if order.paid}}x");

    // ---- {{#each}} ----
    NOVA_CHECK_STR_EQ(
        MailTemplateRenderer::render("{{#each items}}{{@index}}:{{title}} "
                                     "{{/each}}",
                                     data),
        "0:Chai 1:Samosa ");
    NOVA_CHECK_STR_EQ(
        MailTemplateRenderer::render("{{#each items}}{{@index}}{{#if @last}}!{{/if}}{{/each}}",
                                     data),
        "01!");
    NOVA_CHECK_STR_EQ(
        MailTemplateRenderer::render("{{#each items}}{{#if @first}}({{this.title}}){{/if}}{{/each}}",
                                     data),
        "(Chai)");
    // khaali list -> {{else}}
    Json emptyData = Json::object();
    emptyData["items"] = Json::array();
    NOVA_CHECK_STR_EQ(
        MailTemplateRenderer::render("{{#each items}}{{title}}{{else}}koi item nahi{{/each}}",
                                     emptyData),
        "koi item nahi");
    // object par each -> @key
    Json mapData = Json::object();
    mapData["totals"] = Json::object();
    mapData["totals"]["chai"] = 3;
    mapData["totals"]["samosa"] = 5;
    NOVA_CHECK_STR_EQ(
        MailTemplateRenderer::render("{{#each totals}}{{@key}}={{this}};{{/each}}", mapData),
        "chai=3;samosa=5;");

    // truthy()
    NOVA_CHECK_TRUE(MailTemplateRenderer::truthy(Json(true)));
    NOVA_CHECK_FALSE(MailTemplateRenderer::truthy(Json(false)));
    NOVA_CHECK_FALSE(MailTemplateRenderer::truthy(Json("")));
    NOVA_CHECK_TRUE(MailTemplateRenderer::truthy(Json("x")));
    NOVA_CHECK_FALSE(MailTemplateRenderer::truthy(Json(0)));
    NOVA_CHECK_TRUE(MailTemplateRenderer::truthy(Json(7)));
    NOVA_CHECK_FALSE(MailTemplateRenderer::truthy(Json::array()));
    NOVA_CHECK_FALSE(MailTemplateRenderer::truthy(Json()));

    // variables()
    {
        const std::vector<std::string> names = MailTemplateRenderer::variables(
            "Hi {{name}}, {{#if paid}}paid{{else}}due{{/if}} {{#each items}}{{title}}{{/each}}"
            " {{{raw}}} {{@index}}");
        NOVA_CHECK_EQ(names.size(), static_cast<std::size_t>(5));   // items, name, paid, raw, title
    }

    // ---- MailTemplate: subject + html + text + layout ----
    MailTemplate tpl("welcome", "Namaste {{ name }}!",
                     "<p>Hi {{ name }}, order {{ order.id }} ready hai.</p>",
                     "Hi {{ name }}, order {{ order.id }} ready hai.");
    tpl.from("no-reply@shop.in")
        .layout("<html><body>{{{content}}}</body></html>")
        .with("company", "Nova Shop");
    tpl.subject("Namaste {{ name }}! - {{ company }}");

    NOVA_CHECK_STR_EQ(tpl.name(), "welcome");
    NOVA_CHECK_FALSE(tpl.empty());

    const std::string subject = tpl.renderSubject(data);
    NOVA_CHECK_STR_EQ(subject, "Namaste Ravi <admin>! - Nova Shop");

    const std::string html = tpl.renderHtml(data);
    NOVA_CHECK_TRUE(html.rfind("<html><body><p>Hi Ravi &lt;admin&gt;, order 42 ready hai.</p>",
                               0) == 0);
    NOVA_CHECK_TRUE(html.find("</body></html>") != std::string::npos);
    // text part me escape nahi hota
    NOVA_CHECK_STR_EQ(tpl.renderText(data), "Hi Ravi <admin>, order 42 ready hai.");

    // escape band
    MailTemplate rawTpl("raw", "s", "<p>{{ name }}</p>", "");
    rawTpl.escapeHtml(false);
    NOVA_CHECK_STR_EQ(rawTpl.renderHtml(data), "<p>Ravi <admin></p>");

    // message build
    const Mail::Message message = tpl.build("ravi@example.com", data);
    NOVA_CHECK_EQ(message.to.size(), static_cast<std::size_t>(1));
    NOVA_CHECK_STR_EQ(message.to[0], "ravi@example.com");
    NOVA_CHECK_STR_EQ(message.from, "no-reply@shop.in");
    NOVA_CHECK_STR_EQ(message.subject, "Namaste Ravi <admin>! - Nova Shop");
    NOVA_CHECK_TRUE(message.html.find("Nova Shop") == std::string::npos);   // company layout me nahi
    NOVA_CHECK_TRUE(message.text.find("order 42") != std::string::npos);

    // ---- MailJob: payload round trip ----
    const Json payload = MailJob::payloadFromMessage(message);
    NOVA_CHECK_STR_EQ(MailJob::jobName(), "mail.send");
    const Mail::Message back = MailJob::messageFromPayload(payload);
    NOVA_CHECK_STR_EQ(back.from, message.from);
    NOVA_CHECK_STR_EQ(back.subject, message.subject);
    NOVA_CHECK_STR_EQ(back.text, message.text);
    NOVA_CHECK_STR_EQ(back.html, message.html);
    NOVA_CHECK_EQ(back.to.size(), static_cast<std::size_t>(1));
    NOVA_CHECK_STR_EQ(back.to[0], "ravi@example.com");

    // galat payload se crash nahi
    NOVA_CHECK_TRUE(MailJob::messageFromPayload(Json()).to.empty());
    NOVA_CHECK_TRUE(MailJob::messageFromPayload(Json("text")).to.empty());

    // ---- MailJob: queue par daalo, worker se bhejo ----
    {
        Queue queue;
        auto transport = std::make_shared<Mail::LogTransport>();

        const std::string id = MailJob::push(queue, tpl, "ravi@example.com", data);
        NOVA_CHECK_FALSE(id.empty());
        NOVA_CHECK_EQ(queue.size(), static_cast<std::size_t>(1));

        Worker worker(queue);
        MailJob::registerHandler(worker, transport);
        NOVA_CHECK_TRUE(worker.registry().has(MailJob::jobName()));

        const int processed = worker.run(10);
        NOVA_CHECK_EQ(processed, 1);
        NOVA_CHECK_EQ(transport->count(), static_cast<std::size_t>(1));
        NOVA_CHECK_STR_EQ(transport->last().subject, "Namaste Ravi <admin>! - Nova Shop");
        NOVA_CHECK_STR_EQ(transport->last().to[0], "ravi@example.com");
        NOVA_CHECK_TRUE(transport->last().html.find("Hi Ravi &lt;admin&gt;") != std::string::npos);
        NOVA_CHECK_EQ(queue.size(), static_cast<std::size_t>(0));

        // seedha message bhi push ho sakta hai
        const std::string secondId = MailJob::push(queue, message);
        NOVA_CHECK_FALSE(secondId.empty());
        NOVA_CHECK_EQ(worker.run(10), 1);
        NOVA_CHECK_EQ(transport->count(), static_cast<std::size_t>(2));
    }

    // handle(): 'to' khaali -> false, transport fail -> false
    {
        Mail::LogTransport transport;
        std::string error;
        NOVA_CHECK_FALSE(MailJob::handle(Json::object(), transport, &error));
        NOVA_CHECK_FALSE(error.empty());

        class FailingTransport : public Mail::Transport {
        public:
            void send(const Mail::Message&) override { throw Mail::MailError("smtp down"); }
            std::string name() const override { return "failing"; }
        };
        FailingTransport failing;
        error.clear();
        NOVA_CHECK_FALSE(MailJob::handle(payload, failing, &error));
        NOVA_CHECK_STR_EQ(error, "smtp down");
        NOVA_CHECK_TRUE(MailJob::handle(payload, transport, &error));
        NOVA_CHECK_EQ(transport.count(), static_cast<std::size_t>(1));
    }

    // ---- MailTemplateChannel: Notification system ka bridge ----
    {
        auto transport = std::make_shared<Mail::LogTransport>();
        MailTemplate orderTpl("order-shipped", "Order {{ order.id }} shipped",
                              "<p>Hi {{ notifiable.name }}, order {{ order.id }} nikal gaya.</p>",
                              "Hi {{ notifiable.name }}, order {{ order.id }} nikal gaya.");
        orderTpl.from("no-reply@shop.in");

        auto channel = std::make_shared<MailTemplateChannel>(transport, orderTpl);
        channel->with("support", "help@shop.in");

        Notifications::NotificationManager manager;
        manager.addChannel(channel);
        NOVA_CHECK_TRUE(manager.hasChannel("mail"));

        Notifications::Notification notification("order.shipped");
        notification.via("mail").with("order", Json::object({{"id", "42"}}));

        const Notifications::DispatchResult result =
            manager.send(notification, Notifications::Notifiable("ravi@example.com", "Ravi", "u-1"));
        NOVA_CHECK_TRUE(result.ok());
        NOVA_CHECK_TRUE(result.forChannel("mail").ok);
        NOVA_CHECK_EQ(transport->count(), static_cast<std::size_t>(1));
        NOVA_CHECK_STR_EQ(transport->last().subject, "Order 42 shipped");
        NOVA_CHECK_STR_EQ(transport->last().to[0], "ravi@example.com");
        NOVA_CHECK_TRUE(transport->last().html.find("Hi Ravi, order 42 nikal gaya.") !=
                        std::string::npos);
        NOVA_CHECK_EQ(channel->sent(), static_cast<std::size_t>(1));
        NOVA_CHECK_EQ(channel->failed(), static_cast<std::size_t>(0));

        // email khaali -> channel failure (throw nahi)
        const Notifications::ChannelResult bad =
            channel->send(notification, Notifications::Notifiable("", "Ravi"));
        NOVA_CHECK_FALSE(bad.ok);
        NOVA_CHECK_EQ(channel->failed(), static_cast<std::size_t>(1));
    }
}

} // namespace

// ============================================================
//  main
// ============================================================
NOVA_TEST_MAIN("Section K chunk 5 — integrations kit")
{
    testOtp();
    testSms();
    testPush();
    testPayment();
    testMailTemplate();
}
NOVA_TEST_END();

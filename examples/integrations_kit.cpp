// ============================================================
//  examples/integrations_kit.cpp — Section K chunk 5 ka chhota demo
//  OTP + SMS, Push, Payment (Razorpay/Stripe), MailTemplate + MailJob
//
//  Sab kuch OFFLINE chalta hai: providers ki jagah Fake providers aur
//  mail ke liye LogTransport use hua hai. Asli keys .env se aayengi.
//
//  Build: cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON && cmake --build build
//  Run:   ./build/example_integrations_kit
// ============================================================

#include <nova/MailTemplate.hpp>
#include <nova/Otp.hpp>
#include <nova/Payment.hpp>
#include <nova/Push.hpp>
#include <nova/Sms.hpp>

#include <iostream>
#include <memory>

int main()
{
    const std::int64_t now = 1700000000;

    // ---------------- 1. OTP + SMS ----------------
    nova::OtpConfig otpCfg;
    otpCfg.secret = "otp-secret-demo";        // asli app me .env se
    otpCfg.digits = 6;
    otpCfg.ttlSeconds = 300;
    otpCfg.maxAttempts = 3;
    nova::Otp otp(otpCfg);

    auto smsProvider = std::make_shared<nova::Sms::FakeSmsProvider>();
    nova::Sms::SmsClient sms(smsProvider);
    sms.from("+15005550006").templateText("Hi {{name}}, aapka OTP {{code}} hai");

    const std::string phone = "+919812345678";
    if (!otp.canResend(phone, now)) {
        std::cout << "OTP abhi abhi bheja gaya, " << otp.resendWait(phone, now) << "s ruko\n";
    }

    const nova::Otp::Issued issued = otp.issueNew(now);
    const nova::Sms::SmsResult smsResult = sms.sendTemplate(phone, {{"name", "Ravi"}, {"code", issued.code}});
    std::cout << "SMS: " << (smsResult.ok ? "bhej diya" : smsResult.error)
              << " -> \"" << smsProvider->last().body << "\"\n";
    otp.markSent(phone, now);

    // user galat code daalta hai -> attempts badhte hain, naya token milta hai
    nova::OtpVerifyResult check = otp.verify(issued.token, "000000", now + 10);
    std::cout << "galat code: " << check.reason << " (attempts left " << check.attemptsLeft << ")\n";

    check = otp.verify(check.token, issued.code, now + 20);   // sahi code
    std::cout << "sahi code: " << (check.ok ? "login ho gaya" : check.reason) << "\n";

    // ---------------- 2. Push ----------------
    auto pushProvider = std::make_shared<nova::Push::FakePushProvider>();
    nova::Push::PushClient push(pushProvider);
    pushProvider->failToken("token-2", "unregistered token");

    std::map<std::string, std::string> pushData;
    pushData["order_id"] = "42";
    const nova::Push::BatchResult batch =
        push.sendToTokens({"token-1", "token-2", "token-3"}, "Order shipped",
                          "Aapka parcel kal pahunchega", pushData);
    std::cout << "push: " << batch.successCount() << " pass, " << batch.failureCount() << " fail\n";
    for (const nova::Push::PushResult& r : batch.results) {
        std::cout << "  #" << r.index << (r.ok ? " ok " + r.id : " fail " + r.error) << "\n";
    }

    // FCM payload ka dhancha (asli bhejne ke liye bearerToken + projectId chahiye)
    nova::Push::FcmConfig fcmCfg;
    fcmCfg.projectId = "nova-app";
    fcmCfg.bearerToken = "ya29.dummy";
    nova::Push::FcmPushProvider fcm(fcmCfg);
    nova::Push::PushMessage msg;
    msg.token = "device-token-abc";
    msg.title = "Hello";
    msg.body = "Namaste!";
    std::cout << "FCM endpoint: " << fcm.endpoint() << "\n";
    std::cout << "FCM body    : " << fcm.buildPayload(msg).dump() << "\n";

    // ---------------- 3. Payment ----------------
    std::cout << "amount 499.00 -> " << nova::Payment::amountToMinor("499.00") << " paise\n";
    std::cout << "formatMinor(49900) -> " << nova::Payment::formatMinor(49900) << "\n";

    nova::Payment::RazorpayConfig rzpCfg;
    rzpCfg.keyId = "rzp_test_demo";
    rzpCfg.keySecret = "rzp_secret_demo";
    rzpCfg.webhookSecret = "whsec_demo";
    nova::Payment::Razorpay rzp(rzpCfg);

    // checkout ke baad frontend se ye 3 cheezein aati hain
    const std::string orderId = "order_ABC123";
    const std::string paymentId = "pay_XYZ789";
    const std::string signature =
        nova::Payment::Razorpay::paymentSignature(orderId, paymentId, rzpCfg.keySecret);
    std::cout << "razorpay signature verify: "
              << (rzp.verifyPaymentSignature(orderId, paymentId, signature) ? "sahi" : "galat")
              << "\n";

    nova::Payment::StripeConfig stripeCfg;
    stripeCfg.secretKey = "sk_test_demo";
    stripeCfg.webhookSecret = "whsec_demo";
    nova::Payment::Stripe stripe(stripeCfg);
    const std::int64_t ts = 1700000000;
    const std::string body = R"({"id":"evt_1","type":"payment_intent.succeeded"})";
    const std::string header =
        "t=" + std::to_string(ts) + ",v1=" +
        nova::Payment::Stripe::webhookSignature(body, stripeCfg.webhookSecret, ts);
    std::cout << "stripe webhook verify: "
              << (stripe.verifyWebhook(body, header, ts) ? "sahi" : "galat")
              << " (5 min purana header -> "
              << (stripe.verifyWebhook(body, header, ts + 600) ? "sahi" : "reject") << ")\n";

    // ---------------- 4. MailTemplate + MailJob ----------------
    nova::MailTemplate tpl("order-shipped", "Order {{ order.id }} nikal gaya",
                           "<p>Hi {{ name }}, order {{ order.id }} kal pahunchega.</p>",
                           "Hi {{ name }}, order {{ order.id }} kal pahunchega.");
    tpl.from("no-reply@shop.in").layout("<html><body>{{{content}}}</body></html>");

    nova::Json data = nova::Json::object();
    data["name"] = "Ravi";
    data["order"] = nova::Json::object({{"id", "42"}});

    const nova::Mail::Message message = tpl.build("ravi@example.com", data);
    std::cout << "mail subject: " << message.subject << "\n";
    std::cout << "mail html   : " << message.html << "\n";

    // queue par daalo, worker se bhejo (asli app me SMTP transport hota hai)
    nova::Queue queue;
    auto transport = std::make_shared<nova::Mail::LogTransport>();
    const std::string jobId = nova::MailJob::push(queue, tpl, "ravi@example.com", data);
    nova::Worker worker(queue);
    nova::MailJob::registerHandler(worker, transport);
    const int processed = worker.run(10);
    std::cout << "queue job " << jobId << ": " << processed << " chal gaya, "
              << transport->count() << " mail bheja\n";

    // Notification system ke saath bridge
    nova::Notifications::NotificationManager manager;
    manager.addChannel(std::make_shared<nova::MailTemplateChannel>(transport, tpl));
    nova::Notifications::Notification notification("order.shipped");
    notification.via("mail").with("order", nova::Json::object({{"id", "42"}}));
    const nova::Notifications::DispatchResult dispatched = manager.send(
        notification, nova::Notifications::Notifiable("ravi@example.com", "Ravi", "u-1"));
    std::cout << "notification dispatch: " << (dispatched.ok() ? "ok" : "fail")
              << " (kul mail " << transport->count() << ")\n";

    return 0;
}

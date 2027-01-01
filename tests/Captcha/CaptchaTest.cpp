// ============================================================
//  nova::Captcha self-check — store-free token + verify
//
//  Sab tests offline + deterministic: rng seeded, nowEpoch fixed.
// ============================================================

#include <nova/Captcha.hpp>
#include <nova/Random.hpp>
#include <nova/Test.hpp>

#include <cstdint>
#include <string>

using namespace nova;

namespace {

const std::int64_t kNow = 1700000000;   // fixed epoch — wall clock use nahi
const std::string kSecret = "nova-test-secret";

} // namespace

NOVA_TEST_MAIN("nova::Captcha")

    // ============================================================
    //  answer normalization + hash
    // ============================================================
    {
        NOVA_CHECK_STR_EQ(Captcha::normalizeAnswer("  Mango "), "mango");
        NOVA_CHECK_STR_EQ(Captcha::normalizeAnswer(" 7  +  5 "), "7+5");
        NOVA_CHECK_STR_EQ(Captcha::normalizeAnswer(""), "");
        NOVA_CHECK_STR_EQ(Captcha::answerHash(" Mango "), Captcha::answerHash("mango"));
        NOVA_CHECK_EQ(Captcha::answerHash("mango").size(), 16u);
        NOVA_CHECK_TRUE(Captcha::answerHash("mango") != Captcha::answerHash("mangos"));
    }

    // ============================================================
    //  arithmetic challenge: generate -> verify
    // ============================================================
    {
        Random rng(12345);
        const Captcha::Challenge challenge = Captcha::generateArithmetic(kSecret, 300, kNow, &rng);
        NOVA_CHECK_EQ(challenge.id.size(), 8u);
        NOVA_CHECK_EQ(challenge.issuedAt, kNow);
        NOVA_CHECK_EQ(challenge.expiresAt, kNow + 300);
        NOVA_CHECK_TRUE(challenge.question.find("What is ") == 0);
        NOVA_CHECK_TRUE(!challenge.answer.empty());
        NOVA_CHECK_TRUE(!challenge.token.empty());
        NOVA_CHECK_TRUE(challenge.token.find('.') != std::string::npos);

        // sahi answer
        NOVA_CHECK_TRUE(Captcha::verify(challenge.answer, challenge.token, kSecret, 300, kNow));
        NOVA_CHECK_TRUE(Captcha::verify(challenge.answer, challenge.token, kSecret, 300, kNow + 10));
        // galti se extra space / case -> bhi chalega
        NOVA_CHECK_TRUE(Captcha::verify(" " + challenge.answer + " ", challenge.token, kSecret, 300, kNow));
        // galat answer
        NOVA_CHECK_FALSE(Captcha::verify("99999", challenge.token, kSecret, 300, kNow));
        NOVA_CHECK_FALSE(Captcha::verify("", challenge.token, kSecret, 300, kNow));
        // galat secret
        NOVA_CHECK_FALSE(Captcha::verify(challenge.answer, challenge.token, "doosra-secret", 300, kNow));
        // expire
        NOVA_CHECK_FALSE(Captcha::verify(challenge.answer, challenge.token, kSecret, 300, kNow + 301));
        // maxAge chhota
        NOVA_CHECK_FALSE(Captcha::verify(challenge.answer, challenge.token, kSecret, 5, kNow + 10));
        NOVA_CHECK_TRUE(Captcha::verify(challenge.answer, challenge.token, kSecret, 5, kNow + 5));
        // maxAge 0 -> sirf expiry dekho
        NOVA_CHECK_TRUE(Captcha::verify(challenge.answer, challenge.token, kSecret, 0, kNow + 299));

        NOVA_CHECK_EQ(Captcha::expiryOf(challenge.token, kSecret), kNow + 300);
        NOVA_CHECK_EQ(Captcha::expiryOf(challenge.token, "doosra-secret"), 0);
        NOVA_CHECK_TRUE(Captcha::decodePayload(challenge.token, kSecret).find("v1:" + challenge.id) == 0);
        NOVA_CHECK_STR_EQ(Captcha::decodePayload(challenge.token, "doosra-secret"), "");
    }

    // ============================================================
    //  token chhed-chhad -> reject
    // ============================================================
    {
        Random rng(777);
        const Captcha::Challenge challenge = Captcha::generateArithmetic(kSecret, 300, kNow, &rng);
        const std::string token = challenge.token;

        // signature ka ek character badal do
        std::string badSig = token;
        badSig[badSig.size() - 1] = (badSig[badSig.size() - 1] == 'a') ? 'b' : 'a';
        NOVA_CHECK_FALSE(Captcha::verify(challenge.answer, badSig, kSecret, 300, kNow));

        // payload ka ek character badal do
        std::string badPayload = token;
        badPayload[2] = (badPayload[2] == '0') ? '1' : '0';
        NOVA_CHECK_FALSE(Captcha::verify(challenge.answer, badPayload, kSecret, 300, kNow));

        // '.' hata do
        const std::string noDot = token.substr(0, token.find('.'));
        NOVA_CHECK_FALSE(Captcha::verify(challenge.answer, noDot, kSecret, 300, kNow));

        // signature ka '.' alag karke khaali
        NOVA_CHECK_FALSE(Captcha::verify(challenge.answer, token + ".", kSecret, 300, kNow));
        NOVA_CHECK_FALSE(Captcha::verify(challenge.answer, "", kSecret, 300, kNow));
        NOVA_CHECK_FALSE(Captcha::verify(challenge.answer, "not-a-token", kSecret, 300, kNow));
        NOVA_CHECK_FALSE(Captcha::verify(challenge.answer, "zzzz.zzzz", kSecret, 300, kNow));
        NOVA_CHECK_EQ(Captcha::expiryOf("not-a-token", kSecret), 0);
    }

    // ============================================================
    //  word challenge
    // ============================================================
    {
        Random rng(4242);
        const Captcha::Challenge challenge = Captcha::generateWord(kSecret, 6, 120, kNow, &rng);
        NOVA_CHECK_EQ(challenge.answer.size(), 6u);
        NOVA_CHECK_EQ(challenge.id.size(), 8u);
        NOVA_CHECK_EQ(challenge.expiresAt, kNow + 120);
        NOVA_CHECK_TRUE(challenge.question.find("image") != std::string::npos);

        // 0/O/1/l jaise confusing character nahi
        const std::string confusing = "01lo";
        NOVA_CHECK_TRUE(challenge.answer.find_first_of(confusing) == std::string::npos);

        NOVA_CHECK_TRUE(Captcha::verify(challenge.answer, challenge.token, kSecret, 120, kNow));
        // uppercase me type kiya -> bhi sahi
        std::string upper = challenge.answer;
        for (std::size_t i = 0; i < upper.size(); ++i) {
            if (upper[i] >= 'a' && upper[i] <= 'z') {
                upper[i] = static_cast<char>(upper[i] - 'a' + 'A');
            }
        }
        NOVA_CHECK_TRUE(Captcha::verify(upper, challenge.token, kSecret, 120, kNow));
        NOVA_CHECK_FALSE(Captcha::verify("zzzzzz", challenge.token, kSecret, 120, kNow));
        NOVA_CHECK_FALSE(Captcha::verify(challenge.answer, challenge.token, kSecret, 120, kNow + 121));

        // length clamp: bahut chhota / bahut bada
        Random rng2(11);
        NOVA_CHECK_EQ(Captcha::generateWord(kSecret, 1, 60, kNow, &rng2).answer.size(), 3u);
        NOVA_CHECK_EQ(Captcha::generateWord(kSecret, 100, 60, kNow, &rng2).answer.size(), 24u);
        // default length
        NOVA_CHECK_EQ(Captcha::generateWord(kSecret).answer.size(), 6u);
    }

    // ============================================================
    //  do challenge alag-alag hote hain; arithmetic ka answer sahi hai
    // ============================================================
    {
        Random rng(2026);
        const Captcha::Challenge first = Captcha::generateArithmetic(kSecret, 300, kNow, &rng, 9);
        const Captcha::Challenge second = Captcha::generateArithmetic(kSecret, 300, kNow, &rng, 9);
        NOVA_CHECK_TRUE(first.id != second.id);
        NOVA_CHECK_TRUE(first.token != second.token);

        // question se answer nikaal kar verify karo (answer field par bharosa kiye bina)
        const std::string q = first.question;   // "What is 3 + 4?"
        const std::size_t isPos = q.find(" is ");
        NOVA_CHECK_TRUE(isPos != std::string::npos);
        const std::string body = q.substr(isPos + 4, q.size() - isPos - 5);   // "3 + 4"
        const std::size_t opPos = body.find_first_of("+-x");
        NOVA_CHECK_TRUE(opPos != std::string::npos);
        const std::string leftText = body.substr(0, opPos);
        const std::string rightText = body.substr(opPos + 2);
        const int left = std::stoi(leftText);
        const int right = std::stoi(rightText);
        int expected = 0;
        if (body[opPos] == '+') {
            expected = left + right;
        } else if (body[opPos] == '-') {
            expected = left - right;
        } else {
            expected = left * right;
        }
        NOVA_CHECK_STR_EQ(std::to_string(expected), first.answer);
        NOVA_CHECK_TRUE(Captcha::verify(std::to_string(expected), first.token, kSecret, 300, kNow));
        // negative result nahi aata (bada - chhota hi hota hai)
        NOVA_CHECK_TRUE(expected >= 0);
        // operands maxOperand ke andar
        NOVA_CHECK_TRUE(left >= 1 && left <= 9);
        NOVA_CHECK_TRUE(right >= 1 && right <= 9);
    }

    // ============================================================
    //  ttl / nowEpoch defaults
    // ============================================================
    {
        Random rng(5);
        const Captcha::Challenge ttlZero = Captcha::generateArithmetic(kSecret, 0, kNow, &rng);
        NOVA_CHECK_EQ(ttlZero.expiresAt, kNow + 300);   // <= 0 -> default 300

        // nowEpoch = 0 -> current clock (sirf expiry ka rishta check karte hain)
        Random rng2(6);
        const Captcha::Challenge live = Captcha::generateArithmetic(kSecret, 300, 0, &rng2);
        NOVA_CHECK_TRUE(live.issuedAt > 1600000000);
        NOVA_CHECK_EQ(live.expiresAt, live.issuedAt + 300);
        NOVA_CHECK_TRUE(Captcha::verify(live.answer, live.token, kSecret));
    }

NOVA_TEST_END();

// ============================================================
//  nova::Jwt self-check
// ============================================================

#include <nova/Test.hpp>
#include <nova/Auth.hpp>

#include <chrono>
#include <string>

using namespace nova;

namespace {

long long nowSeconds()
{
    return std::chrono::duration_cast<std::chrono::seconds>(
                   std::chrono::system_clock::now().time_since_epoch())
            .count();
}

Json makeClaims()
{
    Json claims = Json::object();
    claims["sub"] = Json("user-42");
    claims["role"] = Json("admin");
    return claims;
}

} // namespace

NOVA_TEST_MAIN("nova::Jwt")

    // ---- create + verify ----
    {
        const std::string token = Jwt::create(makeClaims(), "secret", 3600);
        Json payload = Jwt::verify(token, "secret");
        NOVA_CHECK_STR_EQ(payload["sub"].asString(), "user-42");
        NOVA_CHECK_STR_EQ(payload["role"].asString(), "admin");
        NOVA_CHECK_TRUE(payload.contains("iat"));
        NOVA_CHECK_TRUE(payload.contains("exp"));
        NOVA_CHECK_GT(static_cast<long long>(payload["exp"].toLong()), nowSeconds());
    }

    // ---- token me 3 parts ----
    {
        const std::string token = Jwt::create(makeClaims(), "secret", 60);
        int dots = 0;
        for (char ch : token) {
            if (ch == '.') ++dots;
        }
        NOVA_CHECK_EQ(dots, 2);
    }

    // ---- galat secret -> error ----
    {
        const std::string token = Jwt::create(makeClaims(), "secret", 60);
        NOVA_CHECK_THROWS(Jwt::verify(token, "wrong-secret"));
    }

    // ---- payload badla -> signature fail ----
    {
        std::string token = Jwt::create(makeClaims(), "secret", 60);
        const std::size_t dot = token.find('.');
        token[dot + 1] = token[dot + 1] == 'a' ? 'b' : 'a';
        NOVA_CHECK_THROWS(Jwt::verify(token, "secret"));
    }

    // ---- alg "none" wala token reject ----
    {
        Json header = Json::object();
        header["alg"] = Json("none");
        header["typ"] = Json("JWT");
        const std::string token = Jwt::sign(makeClaims(), "secret", header);
        NOVA_CHECK_THROWS(Jwt::verify(token, "secret"));
    }

    // ---- expired token ----
    {
        Json claims = makeClaims();
        claims["exp"] = Json(static_cast<long long>(nowSeconds() - 60));
        const std::string token = Jwt::sign(claims, "secret");
        NOVA_CHECK_THROWS(Jwt::verify(token, "secret"));
        // leeway ke saath chal jata hai
        NOVA_CHECK_NO_THROW(Jwt::verify(token, "secret", 120));
    }

    // ---- nbf (abhi active nahi) ----
    {
        const std::string token = Jwt::create(makeClaims(), "secret", 3600, 300);
        NOVA_CHECK_THROWS(Jwt::verify(token, "secret"));
    }

    // ---- decode bina verify ----
    {
        const std::string token = Jwt::create(makeClaims(), "secret", 60);
        Json payload = Jwt::decode(token);
        NOVA_CHECK_STR_EQ(payload["sub"].asString(), "user-42");
        Json header = Jwt::decodeHeader(token);
        NOVA_CHECK_STR_EQ(header["alg"].asString(), "HS256");
        NOVA_CHECK_STR_EQ(header["typ"].asString(), "JWT");
    }

    // ---- tryVerify ----
    {
        const std::string token = Jwt::create(makeClaims(), "secret", 60);
        Json payload;
        std::string error;
        NOVA_CHECK_TRUE(Jwt::tryVerify(token, "secret", payload, &error));
        NOVA_CHECK_STR_EQ(payload["sub"].asString(), "user-42");

        Json other;
        std::string badError;
        NOVA_CHECK_FALSE(Jwt::tryVerify(token, "nope", other, &badError));
        NOVA_CHECK_TRUE(badError.find("signature") != std::string::npos);
    }

    // ---- malformed token ----
    {
        NOVA_CHECK_THROWS(Jwt::verify("not-a-token", "secret"));
        NOVA_CHECK_THROWS(Jwt::verify("a.b", "secret"));
        NOVA_CHECK_THROWS(Jwt::verify("a.b.c", "secret"));
    }

    // ---- refresh: naya iat/exp, claims wahi ----
    {
        Json claims = makeClaims();
        claims["iat"] = Json(static_cast<long long>(nowSeconds() - 100));
        claims["exp"] = Json(static_cast<long long>(nowSeconds() + 10));
        const std::string oldToken = Jwt::sign(claims, "secret");

        const std::string fresh = Jwt::refresh(oldToken, "secret", 3600);
        Json payload = Jwt::verify(fresh, "secret");
        NOVA_CHECK_STR_EQ(payload["sub"].asString(), "user-42");
        NOVA_CHECK_GT(payload["exp"].toLong(), nowSeconds() + 3000);
    }

    // ---- sign + verify seedha (bina exp ke) ----
    {
        const std::string token = Jwt::sign(makeClaims(), "secret");
        Json payload = Jwt::verify(token, "secret");
        NOVA_CHECK_STR_EQ(payload["role"].asString(), "admin");
        NOVA_CHECK_FALSE(payload.contains("exp"));
    }

    // ---- regression: exp/nbf string ho to bhi enforce ho ----
    // (pehle isNumber() false hone par poora check skip ho jata tha -> kabhi expire nahi hota tha)
    {
        Json claims = makeClaims();
        claims["exp"] = Json("0");   // number nahi, string
        const std::string token = Jwt::sign(claims, "secret");
        NOVA_CHECK_THROWS(Jwt::verify(token, "secret"));

        Json nbfClaims = makeClaims();
        nbfClaims["nbf"] = Json("not-a-number");
        const std::string nbfToken = Jwt::sign(nbfClaims, "secret");
        NOVA_CHECK_THROWS(Jwt::verify(nbfToken, "secret"));

        // numeric exp abhi bhi chalega
        Json okClaims = makeClaims();
        okClaims["exp"] = Json(static_cast<long long>(nowSeconds() + 60));
        const std::string okToken = Jwt::sign(okClaims, "secret");
        NOVA_CHECK_NO_THROW(Jwt::verify(okToken, "secret"));
    }

NOVA_TEST_END()

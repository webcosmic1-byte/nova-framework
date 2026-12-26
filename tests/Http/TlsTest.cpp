// ============================================================
//  nova::Server HTTPS (TLS) self-check
//  (self-signed test certificate ke saath asli TLS handshake)
// ============================================================

#include <nova/Http/Server.hpp>

#include <cstdio>
#include <fstream>
#include <string>

#include <openssl/ssl.h>

#if defined(_WIN32)
#  include <winsock2.h>
#  include <ws2tcpip.h>
#else
#  include <arpa/inet.h>
#  include <netinet/in.h>
#  include <sys/socket.h>
#  include <unistd.h>
#endif

using namespace nova;
using nova::Http::Request;
using nova::Http::Response;

namespace {

int gPass = 0;
int gFail = 0;
int gNum = 0;

void checkStr(const char* name, const std::string& got, const std::string& expected)
{
    ++gNum;
    if (got == expected) {
        ++gPass;
        std::printf("[PASS] %3d  %-30s %s\n", gNum, name, got.c_str());
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-30s got \"%s\", expected \"%s\"\n", gNum, name,
                    got.c_str(), expected.c_str());
    }
}

void checkBool(const char* name, bool got, bool expected)
{
    ++gNum;
    if (got == expected) {
        ++gPass;
        std::printf("[PASS] %3d  %-30s %s\n", gNum, name, got ? "true" : "false");
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-30s got %s, expected %s\n", gNum, name,
                    got ? "true" : "false", expected ? "true" : "false");
    }
}

// test ke liye self-signed certificate (localhost, 10 saal)
const char* kCertPem =
"-----BEGIN CERTIFICATE-----\n"
"MIIDCTCCAfGgAwIBAgIUB2zEgAJEPuRgw4/5CvyGp+BClgIwDQYJKoZIhvcNAQEL\n"
"BQAwFDESMBAGA1UEAwwJbG9jYWxob3N0MB4XDTI2MTIyNjA5NTk0N1oXDTM2MTIy\n"
"MzA5NTk0N1owFDESMBAGA1UEAwwJbG9jYWxob3N0MIIBIjANBgkqhkiG9w0BAQEF\n"
"AAOCAQ8AMIIBCgKCAQEAvLCJmN76dVGMeBYLuhwB08UajLsPayn/WNmyCABUCB+D\n"
"z9zPBRGjuBwedzYXNlxh5W4aDlxmW6ygY1r8Ih1OrTYvOfso8eMiiKS9n/9D917t\n"
"gaZkivi7UqXiH089aGqi6xjtmL/5tyYzfnZaI1JRcdN2vmC5JQZ/eVOaxtrJgHR1\n"
"/KaUX9Z0zlgVHHLlz9iJpMOHT4eVTWMK6ZO6INCNIwapdck8CM4rAfeh7T5ueP/q\n"
"Q40NeyrAL0gfvhuofcNyQkzcVgPf2VXb0AWpnCs9Grweaca3E0AvtbvdXefBZXyk\n"
"YjtJ0tB+ZuK608EcUebTYYPA5g036xDtH/2/02ZiEQIDAQABo1MwUTAdBgNVHQ4E\n"
"FgQUChsFip0f+PMV4QxCi4DNB+wVPT4wHwYDVR0jBBgwFoAUChsFip0f+PMV4QxC\n"
"i4DNB+wVPT4wDwYDVR0TAQH/BAUwAwEB/zANBgkqhkiG9w0BAQsFAAOCAQEANxC4\n"
"U/ycBF7BbZn15Umd7CjWFgD8s+EGttw/Te7hEn8t4LIF6cB+I+c0zpaJ0H+AEyS7\n"
"MR6205AvujCYjSxHCKfoQirsmcpRL9bJDWSghZu6naGD7UOtJutUhSMZNY8ETH91\n"
"Pq9dMrmZB4hCl01cGGHlFxVFHY9brClZN9yu6tWhudkOcCl2lMxGMlKDoQUDfn/+\n"
"puKKYSQhu5X5AQ5OqzcG8uENid1E9eo3CBVR3cMU5ye4gYkiOFeJWKET463zBKhY\n"
"6keEDp/HjHY23EjiI6IOwBnWuTbgeV//5ot+khVT89rL1WfKClTsI6Uc9gHDyT2R\n"
"3R2B89/LeBo6pEmUgQ==\n"
"-----END CERTIFICATE-----\n";

const char* kKeyPem =
"-----BEGIN PRIVATE KEY-----\n"
"MIIEvQIBADANBgkqhkiG9w0BAQEFAASCBKcwggSjAgEAAoIBAQC8sImY3vp1UYx4\n"
"Fgu6HAHTxRqMuw9rKf9Y2bIIAFQIH4PP3M8FEaO4HB53Nhc2XGHlbhoOXGZbrKBj\n"
"WvwiHU6tNi85+yjx4yKIpL2f/0P3Xu2BpmSK+LtSpeIfTz1oaqLrGO2Yv/m3JjN+\n"
"dlojUlFx03a+YLklBn95U5rG2smAdHX8ppRf1nTOWBUccuXP2Imkw4dPh5VNYwrp\n"
"k7og0I0jBql1yTwIzisB96HtPm54/+pDjQ17KsAvSB++G6h9w3JCTNxWA9/ZVdvQ\n"
"BamcKz0avB5pxrcTQC+1u91d58FlfKRiO0nS0H5m4rrTwRxR5tNhg8DmDTfrEO0f\n"
"/b/TZmIRAgMBAAECggEAAmzBh0FF+567CkUx7KKk69373xHdgHwt+RbKxMijS9Dt\n"
"h9eaYfdrG2fiGi2r5fG75ipwbjLmCQN6iAMAm+bKRBZ+4XT+tAATdCkre4GYvnZd\n"
"9pVHCWmpokXki7rgFZt5i+xPtlow48zbVc1Vz8p5po0IA5Q44OF43ya8cGsvR9CB\n"
"oLGRVTawgTxXvOIKgixa8sRRowe3q57KIMhO/1XO31V8IOufwKfKrE/y1J8gusKk\n"
"6efgGp24+iYguQyGoUQhYZYYytTqFZSrLdm2sKPg5sVNwTguYiBI+i4sG4qrjI5S\n"
"fhxfYtsmNuNpclswusGYpRLGwdZux4q07aU3sKhNAQKBgQD7T1ay1+Zc2Bzq5KmF\n"
"ubA5dBKZGqI4p1RCCT4s8IdQXgCwzRX/0mB9zXesk/hHXim5zpLYIOck2MnBk9nf\n"
"oroYWHn0H/x78GoCUbQOCXJ4d8KM8EN2nYqS/bmC4qmpOqJ+TUrk7O2yIgmGooJf\n"
"abYmt5io8ZvqGuoAP6doZpZgkQKBgQDANgXyVzvT8pRI4zZ+M89XgvIia41d9ulP\n"
"IUZbYjhuVfFm4w9o9lEbBJ0yXFBKx0kIyYsLMWiSwIG5necMSNpEqKSnKM6WYb7f\n"
"bXTENZMGrYaf5KdaqL/Tq6p4qSHsyLLYyBcPyEBfKQKXzEmqzKiRNHKv6gzVgJGT\n"
"HOh/DeCpgQKBgEIslQ7IzQ77lTnA9maRC7dFOjR4j+jNHuG4n1ekCm1+Iz5q8nUH\n"
"h4L43J9j40efousbWw1wNI0+THodnYxGxCvu+EXxOkHEf5WWwAvGLw9Lsb388jbE\n"
"qx2jk/rEBpraJrmNTsBTJw/16H48QoovQtiVFay+2ihd5+oi2Mkj4ksRAoGBAIrd\n"
"fOZcx8iUlTUjkpcS71WWMUFU2slsPZsBu0cCayqrxMBEgzmd23LdnoRn1UpxN/61\n"
"PVNU2uxLUG29+tMRP0AjZvGttbNH4xKgjZ/D5PkKHR0foRkKmaxfdcW+y9e6GBwu\n"
"Uxr/3iHiCxGIciCHw7FEZydYvPTy8jmKxR4l9I4BAoGATtqzzX1SNl9sIA0SFJ4F\n"
"A04p4DT9pWhh0V+/j34UdSxIAQEIiWbOY3JZsI0MosyGuSCEZEX2F6gHuQ+3LaNO\n"
"F/PK0/a/Z0B3VEjxORZi2KXY8WV+V6wX+W+j++zawU+5c8lVp4JSyYSDBz/LEVM1\n"
"dRHewBXQZ1E1vzBh4WWWxr4=\n"
"-----END PRIVATE KEY-----\n";

void writeFile(const std::string& path, const std::string& text)
{
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << text;
}

// TLS client: connect + handshake + ek HTTP request bhejo, response padho
std::string httpsGet(int port, const std::string& path)
{
    SSL_CTX* ctx = SSL_CTX_new(TLS_client_method());
    if (ctx == nullptr) return "";
    SSL_CTX_set_verify(ctx, SSL_VERIFY_NONE, nullptr);

#if defined(_WIN32)
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
    SOCKET fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd == INVALID_SOCKET) { SSL_CTX_free(ctx); return ""; }
#else
    int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) { SSL_CTX_free(ctx); return ""; }
#endif

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<unsigned short>(port));
    ::inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
    if (::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
#if defined(_WIN32)
        ::closesocket(fd);
#else
        ::close(fd);
#endif
        SSL_CTX_free(ctx);
        return "";
    }

    SSL* ssl = SSL_new(ctx);
    SSL_set_fd(ssl, static_cast<int>(fd));
    std::string response;
    if (SSL_connect(ssl) == 1) {
        const std::string req = "GET " + path + " HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n";
        SSL_write(ssl, req.data(), static_cast<int>(req.size()));
        char buf[4096];
        for (;;) {
            const int n = SSL_read(ssl, buf, sizeof(buf));
            if (n <= 0) break;
            response.append(buf, static_cast<std::size_t>(n));
        }
    }
    SSL_shutdown(ssl);
    SSL_free(ssl);
    SSL_CTX_free(ctx);
#if defined(_WIN32)
    ::closesocket(fd);
#else
    ::close(fd);
#endif
    return response;
}

std::string bodyOf(const std::string& raw)
{
    const std::size_t sep = raw.find("\r\n\r\n");
    return sep == std::string::npos ? std::string() : raw.substr(sep + 4);
}

} // namespace

int main()
{
    std::printf("nova::Server HTTPS (TLS) self-check\n");
    std::printf("===================================\n\n");

    const std::string certPath = "nova_tls_test_cert.pem";
    const std::string keyPath = "nova_tls_test_key.pem";
    writeFile(certPath, kCertPem);
    writeFile(keyPath, kKeyPem);

    // ---- galat certificate path -> start fail + error ----
    {
        Server server;
        server.setHost("127.0.0.1").setPort(0).setTimeout(5);
        server.setCertificate("does-not-exist.pem", "also-missing.pem");
        checkBool("bad cert -> start false", server.startAsync(), false);
        checkBool("tlsError set", !server.tlsError().empty(), true);
        server.wait();
    }

    // ---- asli TLS server ----
    {
        Router router;
        router.get("/secure", [](const Request&, Response& res) {
            res.setBody("secret ok");
        });

        Server server(router);
        server.setHost("127.0.0.1").setPort(0).setTimeout(5);
        server.setCertificate(certPath, keyPath);
        checkBool("isTls true", server.isTls(), true);
        checkBool("tls server start", server.startAsync(), true);
        checkStr("address is https", server.address().substr(0, 8), "https://");

        const std::string raw = httpsGet(server.boundPort(), "/secure");
        checkBool("TLS response not empty", !raw.empty(), true);
        checkBool("TLS 200 OK", raw.rfind("HTTP/1.1 200 OK", 0) == 0, true);
        checkStr("TLS body", bodyOf(raw), "secret ok");

        // dusri request bhi chale
        const std::string raw2 = httpsGet(server.boundPort(), "/secure");
        checkStr("TLS body (2nd)", bodyOf(raw2), "secret ok");

        server.stop();
        server.wait();
    }

    std::remove(certPath.c_str());
    std::remove(keyPath.c_str());

    std::printf("\n====================\n");
    std::printf("Total: %d checks | PASS: %d | FAIL: %d\n", gPass + gFail, gPass, gFail);
    std::printf("%s\n", gFail == 0 ? "ALL CHECKS PASSED" : "SOME CHECKS FAILED");
    return gFail == 0 ? 0 : 1;
}

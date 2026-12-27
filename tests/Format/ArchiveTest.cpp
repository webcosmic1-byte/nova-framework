// ============================================================
//  nova::Gzip / nova::Zip / nova::Tar self-check
// ============================================================

#include <nova/Format.hpp>
#include <nova/Test.hpp>

#include <string>

using namespace nova;

NOVA_TEST_MAIN("nova::Gzip / Zip / Tar")

    // ---- Gzip ----
    {
        const std::string text = "hello world hello world hello world";
        const std::string gz = Gzip::compress(text);
        NOVA_CHECK(gz.size() > 18u);
        NOVA_CHECK(gz.size() < text.size());          // compress hua
        NOVA_CHECK_STR_EQ(Gzip::decompress(gz), text);
    }
    {
        // bada, repeat wala data (LZ77 matches)
        std::string big;
        for (int i = 0; i < 500; ++i) big += "line " + std::to_string(i % 10) + "\n";
        const std::string gz = Gzip::compress(big);
        NOVA_CHECK(gz.size() < big.size());
        NOVA_CHECK_STR_EQ(Gzip::decompress(gz), big);
    }
    {
        const std::string empty;
        NOVA_CHECK_STR_EQ(Gzip::decompress(Gzip::compress(empty)), empty);
    }
    {
        const std::string gz = Gzip::compress("abc");
        std::string bad = gz;
        bad[bad.size() - 5] = static_cast<char>(bad[bad.size() - 5] ^ 0x01);   // CRC/body badal do
        NOVA_CHECK_THROWS(Gzip::decompress(bad));
        NOVA_CHECK_THROWS(Gzip::decompress("not gzip data at all"));
    }

    // ---- Zip ----
    {
        const std::vector<Zip::Entry> entries = {{"hello.txt", "Hello, Nova!"}, {"docs/readme.md", "# Nova"}};
        const std::string bytes = Zip::writeBytes(entries);
        const auto read = Zip::readBytes(bytes);
        NOVA_CHECK_EQ(read.size(), 2u);
        NOVA_CHECK_STR_EQ(read[0].name, "hello.txt");
        NOVA_CHECK_STR_EQ(read[0].data, "Hello, Nova!");
        NOVA_CHECK_STR_EQ(read[1].name, "docs/readme.md");
        NOVA_CHECK_STR_EQ(read[1].data, "# Nova");

        const auto names = Zip::names(bytes);
        NOVA_CHECK_EQ(names.size(), 2u);
    }
    {
        std::string big;
        for (int i = 0; i < 200; ++i) big += "line " + std::to_string(i) + "\n";
        const std::string bytes = Zip::writeBytes({{"big.txt", big}});
        NOVA_CHECK_STR_EQ(Zip::readBytes(bytes)[0].data, big);
        NOVA_CHECK(bytes.size() < big.size());
    }
    NOVA_CHECK_THROWS(Zip::readBytes("not a zip"));
    NOVA_CHECK_THROWS(Zip::readBytes(""));

    // ---- Tar ----
    {
        const std::vector<Tar::Entry> entries = {{"hello.txt", "Hello, Nova!"}, {"a/b.txt", "second"}};
        const std::string bytes = Tar::writeBytes(entries);
        const auto read = Tar::readBytes(bytes);
        NOVA_CHECK_EQ(read.size(), 2u);
        NOVA_CHECK_STR_EQ(read[0].name, "hello.txt");
        NOVA_CHECK_STR_EQ(read[0].data, "Hello, Nova!");
        NOVA_CHECK_STR_EQ(read[1].name, "a/b.txt");
        NOVA_CHECK_STR_EQ(read[1].data, "second");
    }
    {
        std::string big(1000, 'z');
        const auto read = Tar::readBytes(Tar::writeBytes({{"big.bin", big}}));
        NOVA_CHECK_STR_EQ(read[0].data, big);
    }
    NOVA_CHECK_THROWS(Tar::writeBytes({{std::string(120, 'x'), "data"}}));   // name 100 se lamba
    NOVA_CHECK_EQ(Tar::readBytes("").size(), 0u);

NOVA_TEST_END()

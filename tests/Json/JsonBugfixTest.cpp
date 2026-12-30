// ============================================================
//  JsonBugfixTest — Json review findings ke regression tests
//  (5: parse depth limit, 7: patch move prefix, 14: JsonSchema)
// ============================================================

#include <nova/Json/Json.hpp>
#include <nova/Json/JsonError.hpp>
#include <nova/Json/JsonSchema.hpp>
#include <nova/Test.hpp>

#include <string>

using namespace nova;

namespace {

std::string nestedArrays(std::size_t depth)
{
    std::string text;
    for (std::size_t i = 0; i < depth; ++i) text += '[';
    for (std::size_t i = 0; i < depth; ++i) text += ']';
    return text;
}

} // namespace

NOVA_TEST_MAIN("Json bugfix regressions")
{
    // ---- 5. parse / tryParse / isValid: nesting depth limit ----
    {
        const std::string tooDeep = nestedArrays(600);
        bool parseError = false;
        try {
            (void)Json::parse(tooDeep);
        } catch (const JsonParseError&) {
            parseError = true;
        } catch (...) {
        }
        NOVA_CHECK_TRUE(parseError);
        NOVA_CHECK_THROWS(Json::parse(tooDeep));

        Json out;
        NOVA_CHECK_FALSE(Json::tryParse(tooDeep, out));
        NOVA_CHECK_FALSE(Json::isValid(tooDeep));

        // limit ke andar theek
        const std::string fine = nestedArrays(400);
        NOVA_CHECK_TRUE(Json::isValid(fine));
        NOVA_CHECK_NO_THROW(Json::parse(fine));

        // string ke andar ke brackets depth me nahi gine jate
        std::string inString = "[";
        for (int i = 0; i < 200; ++i) {
            if (i > 0) inString += ",";
            inString += "\"[[[[\"";
        }
        inString += "]";
        NOVA_CHECK_TRUE(Json::isValid(inString));
    }

    // ---- 7. patch: move me from, path ka proper prefix nahi ho sakta ----
    {
        Json doc = Json::parse("{\"a\":{\"b\":1}}");
        Json badPatch = Json::parse("[{\"op\":\"move\",\"from\":\"/a\",\"path\":\"/a/b\"}]");
        NOVA_CHECK_THROWS(doc.patch(badPatch));
        NOVA_CHECK_STR_EQ(doc.dump(), "{\"a\":{\"b\":1}}");       // document waisa hi

        // theek move chalta hai
        Json goodPatch = Json::parse("[{\"op\":\"move\",\"from\":\"/a/b\",\"path\":\"/a/c\"}]");
        Json docOk = doc;
        docOk.patch(goodPatch);
        NOVA_CHECK_STR_EQ(docOk.dump(), "{\"a\":{\"c\":1}}");

        // copy me from prefix hona legal hai (RFC 6902)
        Json doc2 = Json::parse("{\"a\":{\"x\":1}}");
        Json copyPatch = Json::parse("[{\"op\":\"copy\",\"from\":\"/a\",\"path\":\"/a/b\"}]");
        NOVA_CHECK_NO_THROW(doc2.patch(copyPatch));
        NOVA_CHECK_STR_EQ(doc2.dump(), "{\"a\":{\"b\":{\"x\":1},\"x\":1}}");
    }

    // ---- 14. JsonSchema: patternProperties + additionalProperties ----
    {
        const Json schema =
            Json::parse("{\"type\":\"object\",\"patternProperties\":{\"^x-\":{\"type\":\"string\"}},"
                        "\"additionalProperties\":false}");
        JsonSchema check(schema);
        NOVA_CHECK_TRUE(check.validate(Json::parse("{\"x-a\":\"ok\"}")));
        NOVA_CHECK_FALSE(check.validate(Json::parse("{\"y\":\"no\"}")));
        NOVA_CHECK_FALSE(check.validate(Json::parse("{\"x-a\":1}")));
    }

    // ---- 14. JsonSchema: draft-04 boolean exclusiveMinimum / exclusiveMaximum ----
    {
        JsonSchema minCheck(Json::parse("{\"minimum\":5,\"exclusiveMinimum\":true}"));
        NOVA_CHECK_FALSE(minCheck.validate(Json::parse("5")));
        NOVA_CHECK_TRUE(minCheck.validate(Json::parse("6")));

        JsonSchema maxCheck(Json::parse("{\"maximum\":5,\"exclusiveMaximum\":true}"));
        NOVA_CHECK_FALSE(maxCheck.validate(Json::parse("5")));
        NOVA_CHECK_TRUE(maxCheck.validate(Json::parse("4")));

        // draft-07 numeric form bhi chalta rahe
        JsonSchema numCheck(Json::parse("{\"exclusiveMinimum\":5}"));
        NOVA_CHECK_FALSE(numCheck.validate(Json::parse("5")));
        NOVA_CHECK_TRUE(numCheck.validate(Json::parse("6")));
    }

    // ---- 14. JsonSchema: additionalItems ----
    {
        JsonSchema tupleCheck(
            Json::parse("{\"items\":[{\"type\":\"integer\"}],\"additionalItems\":false}"));
        NOVA_CHECK_TRUE(tupleCheck.validate(Json::parse("[1]")));
        NOVA_CHECK_FALSE(tupleCheck.validate(Json::parse("[1,2]")));

        JsonSchema typedExtra(
            Json::parse("{\"items\":[{\"type\":\"integer\"}],\"additionalItems\":{\"type\":\"string\"}}"));
        NOVA_CHECK_TRUE(typedExtra.validate(Json::parse("[1,\"a\"]")));
        NOVA_CHECK_FALSE(typedExtra.validate(Json::parse("[1,2]")));
    }
}
NOVA_TEST_END()

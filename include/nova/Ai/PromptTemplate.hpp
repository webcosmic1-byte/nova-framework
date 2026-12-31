#pragma once

// ============================================================
//  nova::Ai::PromptTemplate — {{variable}} wala chhota template engine
//
//  Syntax (Mustache jaisa, bas apna):
//
//      {{name}}                 -> value (HTML-escaped by default)
//      {{{name}}}               -> raw value (bina escape)
//      {{ name }}               -> spaces chalte hain
//      {{user.city}}            -> dotted path
//      {{name | default:"anon"}}  -> filter (default / upper / lower / trim / json)
//      {{! ye comment hai }}
//      {{#if premium}}...{{else}}...{{/if}}
//      {{#each items}}{{@index}}. {{this}}{{/each}}
//
//  Usage:
//      nova::Ai::PromptTemplate tpl("Tum {{role}} ho. Naam: {{name}}");
//      tpl.set("role", "teacher").set("name", "Nova");
//      std::string prompt = tpl.render();
//
//  Chat ke liye ChatPromptBuilder:
//      nova::Ai::ChatPromptBuilder builder;
//      builder.system("Tum {{lang}} me jawab do")
//             .example("2+2?", "4")                 // few-shot
//             .user("{{question}}")
//             .set("lang", "Hindi").set("question", "3+3?");
//      nova::Ai::ChatRequest req = builder.toRequest("gpt-4o-mini");
// ============================================================

#include <string>
#include <utility>
#include <vector>

#include <nova/Ai/Types.hpp>
#include <nova/Json/Json.hpp>

namespace nova {
namespace Ai {

class PromptTemplate {
public:
    enum class EscapeMode {
        Html = 0,     // {{x}} me &, <, >, ", ' escape hote hain (default)
        None = 1      // jaisa hai waisa
    };

    PromptTemplate() = default;
    explicit PromptTemplate(const std::string& source);

    PromptTemplate& setSource(const std::string& source);
    const std::string& source() const { return source_; }

    // ---- variables ----
    PromptTemplate& set(const std::string& key, const Json& value);
    PromptTemplate& set(const std::string& key, const std::string& value);
    PromptTemplate& set(const std::string& key, const char* value);
    PromptTemplate& setDefault(const std::string& key, const Json& value);
    PromptTemplate& clearVariables();

    PromptTemplate& setEscapeMode(EscapeMode mode);
    EscapeMode escapeMode() const { return escape_; }

    // strict: koi variable missing ho to render() throw kare
    PromptTemplate& strict(bool on = true);
    bool strictMode() const { return strict_; }

    // ---- render ----
    std::string render() const;                    // apne variables ke saath
    std::string render(const Json& vars) const;    // extra vars (upar likh jaate hain)

    std::vector<std::string> variables() const;          // template me jo maanga gaya
    std::vector<std::string> missingVariables() const;   // jo diya hi nahi
    bool hasMissingVariables() const { return !missingVariables().empty(); }

    // ---- helpers ----
    static std::string renderString(const std::string& source, const Json& vars,
                                    EscapeMode mode = EscapeMode::Html, bool strict = false);
    static std::string htmlEscape(const std::string& text);
    static bool truthy(const Json& value);

private:
    std::string source_;
    Json variables_ = Json::object();
    Json defaults_ = Json::object();
    EscapeMode escape_ = EscapeMode::Html;
    bool strict_ = false;
};

// ============================================================
//  ChatPromptBuilder — template se chat messages banata hai
//
//  Har turn ek template hai; build() par saare render hoke Message
//  ban jaate hain (system pehle, phir jis order me add kiya).
// ============================================================
class ChatPromptBuilder {
public:
    ChatPromptBuilder() = default;

    ChatPromptBuilder& system(const std::string& source);
    ChatPromptBuilder& user(const std::string& source);
    ChatPromptBuilder& assistant(const std::string& source);
    ChatPromptBuilder& message(Role role, const std::string& source);

    // few-shot: ek user + assistant ka joda
    ChatPromptBuilder& example(const std::string& userSource, const std::string& assistantSource);
    ChatPromptBuilder& examples(const std::vector<std::pair<std::string, std::string>>& pairs);

    ChatPromptBuilder& set(const std::string& key, const Json& value);
    ChatPromptBuilder& set(const std::string& key, const std::string& value);
    ChatPromptBuilder& set(const std::string& key, const char* value);
    ChatPromptBuilder& setEscapeMode(PromptTemplate::EscapeMode mode);
    ChatPromptBuilder& strict(bool on = true);

    std::vector<Message> build() const;
    ChatRequest toRequest(const std::string& model = "") const;

private:
    struct Turn {
        Role role = Role::User;
        std::string source;
    };

    std::vector<Turn> turns_;
    Json variables_ = Json::object();
    PromptTemplate::EscapeMode escape_ = PromptTemplate::EscapeMode::Html;
    bool strict_ = false;
};

} // namespace Ai
} // namespace nova

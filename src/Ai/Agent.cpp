// ============================================================
//  src/Ai/Agent.cpp — tool registry, memory, planner, agent loop
//
//  Sab kuch local hai: LLM calls nova::Ai::AiClient ke through jaate
//  hain (jisme Transport inject hota hai), aur builtin tools bilkul
//  offline chalte hain (calculator, time, string helpers).
// ============================================================

#include <nova/Ai/Agent.hpp>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <set>
#include <sstream>
#include <utility>

namespace nova {
namespace Ai {

namespace {

// ---------- chhote helpers ----------

std::string toLowerCopy(const std::string& text)
{
    std::string out = text;
    for (char& ch : out) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return out;
}

std::string trimCopy(const std::string& text)
{
    std::size_t start = 0;
    std::size_t end = text.size();
    while (start < end && std::isspace(static_cast<unsigned char>(text[start]))) ++start;
    while (end > start && std::isspace(static_cast<unsigned char>(text[end - 1]))) --end;
    return text.substr(start, end - start);
}

// "hi" / non-ASCII byte (Hindi UTF-8) dono word char maane jaate hain
bool isWordByte(unsigned char ch)
{
    return std::isalnum(ch) != 0 || ch >= 0x80;
}

// text ko char budget me kaato (word boundary par) — Rag::truncate jaisa hi
std::string truncateText(const std::string& text, std::size_t maxChars)
{
    if (maxChars == 0 || text.size() <= maxChars) return text;
    std::size_t cut = maxChars;
    while (cut > 0 && !std::isspace(static_cast<unsigned char>(text[cut]))) --cut;
    if (cut == 0) cut = maxChars;
    return text.substr(0, cut);
}

long long nowNs()
{
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

// ---------- calculator ka chhota parser ----------
// grammar: expr = term (('+'|'-') term)*
//          term = factor (('*'|'/'|'%') factor)*
//          factor = ('-'|'+') factor | number | '(' expr ')'
class CalcParser {
public:
    explicit CalcParser(const std::string& text) : text_(text) {}

    double parse()
    {
        const double value = expr();
        skipSpace();
        if (pos_ != text_.size()) {
            throw AiError("calculator: expression samajh nahi aaya (position " +
                          std::to_string(pos_) + ")");
        }
        if (std::isnan(value) || std::isinf(value)) {
            throw AiError("calculator: result finite nahi hai");
        }
        return value;
    }

private:
    void skipSpace()
    {
        while (pos_ < text_.size() && std::isspace(static_cast<unsigned char>(text_[pos_]))) ++pos_;
    }

    bool eat(char ch)
    {
        skipSpace();
        if (pos_ < text_.size() && text_[pos_] == ch) {
            ++pos_;
            return true;
        }
        return false;
    }

    double expr()
    {
        double value = term();
        while (true) {
            if (eat('+')) {
                value += term();
            } else if (eat('-')) {
                value -= term();
            } else {
                return value;
            }
        }
    }

    double term()
    {
        double value = factor();
        while (true) {
            if (eat('*')) {
                value *= factor();
            } else if (eat('/')) {
                const double rhs = factor();
                if (rhs == 0.0) throw AiError("calculator: zero se bhaag nahi dete");
                value /= rhs;
            } else if (eat('%')) {
                const double rhs = factor();
                if (rhs == 0.0) throw AiError("calculator: zero se modulo nahi hota");
                value = std::fmod(value, rhs);
            } else {
                return value;
            }
        }
    }

    double factor()
    {
        skipSpace();
        if (eat('-')) return -factor();
        if (eat('+')) return factor();
        if (eat('(')) {
            const double value = expr();
            if (!eat(')')) throw AiError("calculator: ')' missing");
            return value;
        }
        skipSpace();
        const std::size_t start = pos_;
        while (pos_ < text_.size() &&
               (std::isdigit(static_cast<unsigned char>(text_[pos_])) || text_[pos_] == '.')) {
            ++pos_;
        }
        if (start == pos_) throw AiError("calculator: number ya '(' chahiye tha");
        const std::string number = text_.substr(start, pos_ - start);
        try {
            return std::stod(number);
        } catch (const std::exception&) {
            throw AiError("calculator: number galat hai: " + number);
        }
    }

    const std::string& text_;
    std::size_t pos_ = 0;
};

// ---------- builtin tool handlers ----------

Json calcHandler(const Json& args)
{
    const std::string expression = args.value("expression", Json("")).asString();
    if (trimCopy(expression).empty()) {
        throw AiError("calculator: 'expression' chahiye");
    }
    CalcParser parser(expression);
    const double value = parser.parse();
    Json out = Json::object();
    out["expression"] = expression;
    out["result"] = value;
    return out;
}

Json timeHandler(const Json& args)
{
    const std::string format = toLowerCopy(args.value("format", Json("iso")).asString());
    const int offsetMinutes = args.value("offset_minutes", Json(0)).toInt();

    std::time_t now = std::time(nullptr) + static_cast<std::time_t>(offsetMinutes) * 60;

    Json out = Json::object();
    out["format"] = format;
    out["offset_minutes"] = offsetMinutes;

    if (format == "unix") {
        out["value"] = static_cast<long long>(now);
        return out;
    }
    if (format == "epoch_ms") {
        out["value"] = static_cast<long long>(now) * 1000LL;
        return out;
    }

    std::tm parts{};
#if defined(_WIN32)
    gmtime_s(&parts, &now);
#else
    gmtime_r(&now, &parts);
#endif
    char buffer[64];
    std::strftime(buffer, sizeof(buffer), "%Y-%m-%dT%H:%M:%SZ", &parts);
    out["value"] = std::string(buffer);
    return out;
}

Json stringTransform(const Json& args, const std::string& mode)
{
    const std::string text = args.value("text", Json("")).asString();
    std::string out = text;
    if (mode == "upper") {
        for (char& ch : out) {
            ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
        }
    } else {
        for (char& ch : out) {
            ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        }
    }
    Json json = Json::object();
    json["text"] = out;
    json["mode"] = mode;
    json["length"] = static_cast<long long>(out.size());
    return json;
}

Json wordCountHandler(const Json& args)
{
    const std::string text = args.value("text", Json("")).asString();
    long long words = 0;
    bool inWord = false;
    for (unsigned char ch : text) {
        const bool space = std::isspace(ch) != 0;
        if (!space && !inWord) {
            ++words;
            inWord = true;
        } else if (space) {
            inWord = false;
        }
    }
    Json out = Json::object();
    out["words"] = words;
    out["characters"] = static_cast<long long>(text.size());
    return out;
}

} // namespace

// ============================================================
//  ToolRegistry
// ============================================================

ToolDef ToolRegistry::toolDefFromSchema(const std::string& name, const std::string& description,
                                        const Json& schema)
{
    ToolDef def(name, description);
    if (schema.isObject()) {
        const Json properties = schema.value("properties", Json::object());
        if (properties.isObject()) def.properties = properties;
        const Json required = schema.value("required", Json::array());
        if (required.isArray()) {
            for (const Json& item : required.getArray()) {
                if (item.isString()) def.requiredFields.push_back(item.asString());
            }
        }
    }
    return def;
}

ToolRegistry& ToolRegistry::add(const ToolDef& def, AgentToolHandler handler)
{
    if (def.name.empty()) throw AiError("ToolRegistry: tool ka naam khali nahi ho sakta");
    if (!handler) throw AiError("ToolRegistry: '" + def.name + "' ka handler khali hai");

    Entry entry;
    entry.def = def;
    entry.handler = std::move(handler);

    for (Entry& existing : entries_) {
        if (existing.def.name == def.name) {
            existing = std::move(entry);        // same naam -> replace
            return *this;
        }
    }
    entries_.push_back(std::move(entry));
    return *this;
}

ToolRegistry& ToolRegistry::add(const std::string& name, const std::string& description,
                                const Json& schema, AgentToolHandler handler)
{
    return add(toolDefFromSchema(name, description, schema), std::move(handler));
}

ToolRegistry& ToolRegistry::add(const std::string& name, const std::string& description,
                                AgentToolHandler handler)
{
    return add(ToolDef(name, description), std::move(handler));
}

bool ToolRegistry::remove(const std::string& name)
{
    for (std::size_t i = 0; i < entries_.size(); ++i) {
        if (entries_[i].def.name == name) {
            entries_.erase(entries_.begin() + static_cast<std::ptrdiff_t>(i));
            return true;
        }
    }
    return false;
}

void ToolRegistry::clear()
{
    entries_.clear();
}

bool ToolRegistry::has(const std::string& name) const
{
    return find(name) != nullptr;
}

const ToolRegistry::Entry* ToolRegistry::entry(const std::string& name) const
{
    for (const Entry& item : entries_) {
        if (item.def.name == name) return &item;
    }
    return nullptr;
}

const ToolDef* ToolRegistry::find(const std::string& name) const
{
    const Entry* found = entry(name);
    return found == nullptr ? nullptr : &found->def;
}

std::vector<std::string> ToolRegistry::names() const
{
    std::vector<std::string> out;
    out.reserve(entries_.size());
    for (const Entry& item : entries_) out.push_back(item.def.name);
    return out;
}

std::vector<ToolDef> ToolRegistry::toolDefs() const
{
    std::vector<ToolDef> out;
    out.reserve(entries_.size());
    for (const Entry& item : entries_) out.push_back(item.def);
    return out;
}

Json ToolRegistry::call(const std::string& name, const Json& args) const
{
    const Entry* found = entry(name);
    if (found == nullptr) {
        throw AiError("ToolRegistry: '" + name + "' naam ka tool nahi hai");
    }
    if (!found->handler) {
        throw AiError("ToolRegistry: '" + name + "' ka handler khali hai");
    }
    const Json safeArgs = args.isObject() ? args : Json::object();
    return found->handler(safeArgs);
}

Json ToolRegistry::invoke(const ToolCall& toolCall) const
{
    return call(toolCall.name, toolCall.argumentsJson());
}

ToolRegistry ToolRegistry::builtins()
{
    ToolRegistry registry;

    registry.add("calculator", "Simple arithmetic: + - * / % aur brackets",
                 Json{{"type", "object"},
                      {"properties",
                       Json{{"expression",
                             Json{{"type", "string"},
                                  {"description", "jaise '2 + 3 * 4'"}}}}},
                      {"required", Json::array({"expression"})}},
                 calcHandler);

    registry.add("current_time", "Abhi ka time (UTC). format: iso | unix | epoch_ms",
                 Json{{"type", "object"},
                      {"properties",
                       Json{{"format",
                             Json{{"type", "string"},
                                  {"description", "iso (default), unix ya epoch_ms"}}},
                            {"offset_minutes",
                             Json{{"type", "integer"},
                                  {"description", "UTC se minute ka farak"}}}}}},
                 timeHandler);

    registry.add("string_upper", "Text ko CAPITAL letters me badlo",
                 Json{{"type", "object"},
                      {"properties",
                       Json{{"text", Json{{"type", "string"}, {"description", "input text"}}}}},
                      {"required", Json::array({"text"})}},
                 [](const Json& args) { return stringTransform(args, "upper"); });

    registry.add("string_lower", "Text ko small letters me badlo",
                 Json{{"type", "object"},
                      {"properties",
                       Json{{"text", Json{{"type", "string"}, {"description", "input text"}}}}},
                      {"required", Json::array({"text"})}},
                 [](const Json& args) { return stringTransform(args, "lower"); });

    registry.add("word_count", "Text me kitne words / characters hain",
                 Json{{"type", "object"},
                      {"properties",
                       Json{{"text", Json{{"type", "string"}, {"description", "input text"}}}}},
                      {"required", Json::array({"text"})}},
                 wordCountHandler);

    return registry;
}

// ============================================================
//  MemoryFact
// ============================================================

Json MemoryFact::toJson() const
{
    Json out = Json::object();
    out["id"] = id;
    out["text"] = text;
    Json meta = Json::object();
    for (const auto& item : metadata) meta[item.first] = item.second;
    out["metadata"] = meta;
    out["score"] = score;
    return out;
}

MemoryFact MemoryFact::fromJson(const Json& json)
{
    MemoryFact fact;
    fact.id = json.value("id", Json("")).asString();
    fact.text = json.value("text", Json("")).asString();
    fact.score = json.value("score", Json(0.0)).toDouble();
    const Json meta = json.value("metadata", Json::object());
    if (meta.isObject()) {
        for (const auto& item : meta.items()) {
            if (item.second.isString()) fact.metadata[item.first] = item.second.asString();
        }
    }
    return fact;
}

// ============================================================
//  Memory
// ============================================================

Memory::Memory(const std::string& systemPrompt) : short_(systemPrompt) {}

Memory& Memory::setSystem(const std::string& prompt)
{
    short_.setSystem(prompt);
    return *this;
}

Memory& Memory::addUser(const std::string& text)
{
    short_.addUser(text);
    return *this;
}

Memory& Memory::addAssistant(const std::string& text)
{
    short_.addAssistant(text);
    return *this;
}

Memory& Memory::addMessage(const Message& message)
{
    short_.add(message);
    return *this;
}

Memory& Memory::trim(std::size_t maxMessages, std::size_t maxTokens)
{
    short_.trim(maxMessages, maxTokens);
    return *this;
}

Memory& Memory::clearShortTerm()
{
    short_.clearTurns();
    return *this;
}

MemoryFact* Memory::findFact(const std::string& id)
{
    for (MemoryFact& fact : facts_) {
        if (fact.id == id) return &fact;
    }
    return nullptr;
}

Memory& Memory::remember(const std::string& text, const std::string& id,
                         std::map<std::string, std::string> metadata)
{
    if (trimCopy(text).empty()) return *this;         // khali fact bekaar hai

    if (!id.empty()) {
        MemoryFact* existing = findFact(id);
        if (existing != nullptr) {
            existing->text = text;
            existing->metadata = std::move(metadata);
            return *this;
        }
    }

    MemoryFact fact;
    fact.text = text;
    fact.metadata = std::move(metadata);
    if (id.empty()) {
        do {
            ++factCounter_;
            fact.id = "fact-" + std::to_string(factCounter_);
        } while (findFact(fact.id) != nullptr);
    } else {
        fact.id = id;
    }
    facts_.push_back(std::move(fact));
    return *this;
}

bool Memory::forget(const std::string& id)
{
    for (std::size_t i = 0; i < facts_.size(); ++i) {
        if (facts_[i].id == id) {
            facts_.erase(facts_.begin() + static_cast<std::ptrdiff_t>(i));
            return true;
        }
    }
    return false;
}

void Memory::clearLongTerm()
{
    facts_.clear();
}

std::vector<std::string> Memory::tokenize(const std::string& text)
{
    std::vector<std::string> out;
    std::string current;
    for (unsigned char ch : text) {
        if (isWordByte(ch)) {
            current.push_back(static_cast<char>(std::tolower(ch)));
        } else if (!current.empty()) {
            out.push_back(current);
            current.clear();
        }
    }
    if (!current.empty()) out.push_back(current);
    return out;
}

std::vector<MemoryFact> Memory::recall(const std::string& query, std::size_t k) const
{
    std::vector<MemoryFact> hits;
    if (k == 0 || facts_.empty()) return hits;

    std::vector<std::string> queryTokens = tokenize(query);
    if (queryTokens.empty()) return hits;
    std::sort(queryTokens.begin(), queryTokens.end());
    queryTokens.erase(std::unique(queryTokens.begin(), queryTokens.end()), queryTokens.end());

    struct Scored {
        std::size_t index = 0;
        double score = 0.0;
    };
    std::vector<Scored> scored;

    for (std::size_t i = 0; i < facts_.size(); ++i) {
        const std::vector<std::string> factTokens = tokenize(facts_[i].text);
        const std::set<std::string> factSet(factTokens.begin(), factTokens.end());

        std::size_t matched = 0;
        for (const std::string& token : queryTokens) {
            if (factSet.count(token) != 0) ++matched;
        }
        if (matched == 0) continue;
        scored.push_back({i, static_cast<double>(matched) / static_cast<double>(queryTokens.size())});
    }

    std::stable_sort(scored.begin(), scored.end(),
                     [](const Scored& a, const Scored& b) { return a.score > b.score; });

    const std::size_t limit = std::min(k, scored.size());
    hits.reserve(limit);
    for (std::size_t i = 0; i < limit; ++i) {
        MemoryFact fact = facts_[scored[i].index];
        fact.score = scored[i].score;
        hits.push_back(std::move(fact));
    }
    return hits;
}

std::string Memory::recallContext(const std::string& query, std::size_t k,
                                  std::size_t maxChars) const
{
    const std::vector<MemoryFact> hits = recall(query, k);
    if (hits.empty()) return "";

    std::string out = "Relevant facts:\n";
    for (const MemoryFact& fact : hits) {
        out += "- " + fact.text + "\n";
    }
    if (maxChars > 0) out = truncateText(out, maxChars);
    return trimCopy(out);
}

std::string Memory::buildSystemPrompt(const std::string& query, std::size_t k,
                                      std::size_t maxChars) const
{
    const std::string base = short_.systemPrompt();
    const std::string context = recallContext(query, k, maxChars);
    if (context.empty()) return base;
    if (base.empty()) return context;
    return base + "\n\n" + context;
}

Json Memory::toJson() const
{
    Json out = Json::object();
    out["conversation"] = short_.toJson();
    Json facts = Json::array();
    for (const MemoryFact& fact : facts_) facts.pushBack(fact.toJson());
    out["facts"] = facts;
    out["fact_counter"] = static_cast<long long>(factCounter_);
    return out;
}

std::string Memory::dump() const
{
    return toJson().dump(2);
}

Memory Memory::fromJson(const Json& json)
{
    Memory memory;
    if (json.contains("conversation")) {
        memory.short_ = Conversation::fromJson(json["conversation"]);
    }
    const Json facts = json.value("facts", Json::array());
    if (facts.isArray()) {
        for (const Json& item : facts.getArray()) {
            MemoryFact fact = MemoryFact::fromJson(item);
            if (!fact.id.empty() && !fact.text.empty()) memory.facts_.push_back(std::move(fact));
        }
    }
    memory.factCounter_ = static_cast<std::size_t>(json.value("fact_counter", Json(0)).toLong());
    return memory;
}

// ============================================================
//  PlanStep / Plan
// ============================================================

Json PlanStep::toJson() const
{
    Json out = Json::object();
    out["id"] = id;
    out["description"] = description;
    out["tool"] = tool;
    out["args"] = args;
    out["done"] = done;
    return out;
}

PlanStep PlanStep::fromJson(const Json& json)
{
    PlanStep step;
    step.id = json.value("id", Json("")).asString();
    step.description = json.value("description", Json("")).asString();
    step.tool = json.value("tool", Json("")).asString();
    if (step.tool.empty()) step.tool = json.value("name", Json("")).asString();

    const Json args = json.value("args", Json());
    if (args.isObject()) {
        step.args = args;
    } else if (args.isString()) {
        Json parsed;
        if (Json::tryParse(args.asString(), parsed) && parsed.isObject()) step.args = parsed;
    } else {
        const Json arguments = json.value("arguments", Json());
        if (arguments.isObject()) {
            step.args = arguments;
        } else if (arguments.isString() && Json::tryParse(arguments.asString(), step.args)) {
            // string me diya hua arguments — parse ho gaya
        }
    }
    if (!step.args.isObject()) step.args = Json::object();
    step.done = json.value("done", Json(false)).toBool();
    return step;
}

Plan& Plan::add(const PlanStep& step)
{
    steps.push_back(step);
    if (steps.back().id.empty()) steps.back().id = "step-" + std::to_string(steps.size());
    return *this;
}

Json Plan::toJson() const
{
    Json out = Json::object();
    out["goal"] = goal;
    Json list = Json::array();
    for (const PlanStep& step : steps) list.pushBack(step.toJson());
    out["steps"] = list;
    return out;
}

Plan Plan::fromJson(const Json& json)
{
    Plan plan;
    plan.goal = json.value("goal", Json("")).asString();
    const Json steps = json.value("steps", Json::array());
    if (steps.isArray()) {
        for (const Json& item : steps.getArray()) plan.add(PlanStep::fromJson(item));
    }
    return plan;
}

Plan Plan::fromSteps(const std::string& goal, const std::vector<PlanStep>& steps)
{
    Plan plan;
    plan.goal = goal;
    for (const PlanStep& step : steps) plan.add(step);
    return plan;
}

// ============================================================
//  Planner
// ============================================================

Planner::Planner(ThinkFn think) : think_(std::move(think)) {}

std::string Planner::planPrompt(const std::string& goal, const std::vector<ToolDef>& tools,
                                std::size_t maxSteps)
{
    std::ostringstream out;
    out << "Tum ek planner ho. Goal ko chhote-chhote steps me todo.\n";
    out << "Available tools:\n";
    if (tools.empty()) {
        out << "- (koi tool nahi)\n";
    }
    for (const ToolDef& tool : tools) {
        out << "- " << tool.name << ": " << tool.description << "\n";
        const Json schema = tool.schema();
        const Json properties = schema.value("properties", Json::object());
        if (properties.isObject() && !properties.empty()) {
            out << "  params: ";
            bool first = true;
            for (const auto& item : properties.items()) {
                if (!first) out << ", ";
                first = false;
                out << item.first << ":"
                    << item.second.value("type", Json("string")).asString();
            }
            out << "\n";
        }
    }
    out << "Sirf JSON do, koi extra text nahi:\n";
    out << "{\"steps\":[{\"tool\":\"<tool ka naam>\",\"args\":{},\"description\":\"<kya karna hai>\"}]}\n";
    out << "Zyada se zyada " << maxSteps << " steps.\n";
    out << "Goal: " << goal << "\n";
    return out.str();
}

Plan Planner::parsePlan(const std::string& goal, const std::string& modelText,
                        std::size_t maxSteps)
{
    Plan plan;
    plan.goal = goal;

    std::string text = trimCopy(modelText);
    if (text.empty()) throw AiError("Planner: model ka jawab khali hai");

    // ```json fence hata do
    const std::size_t fence = text.find("```");
    if (fence != std::string::npos) {
        const std::size_t lineEnd = text.find('\n', fence);
        const std::size_t close = text.find("```", fence + 3);
        if (lineEnd != std::string::npos && close != std::string::npos && close > lineEnd) {
            text = trimCopy(text.substr(lineEnd + 1, close - lineEnd - 1));
        }
    }

    Json root;
    bool parsed = Json::tryParse(text, root);
    if (!parsed) {
        // text ke beech me pada JSON nikalo
        const std::size_t start = text.find_first_of("{["); 
        const std::size_t end = text.find_last_of("}]");
        if (start != std::string::npos && end != std::string::npos && end > start) {
            parsed = Json::tryParse(text.substr(start, end - start + 1), root);
        }
    }
    if (!parsed) throw AiError("Planner: model ka jawab JSON nahi hai");

    Json list = Json::array();
    if (root.isArray()) {
        list = root;
    } else if (root.isObject()) {
        if (root.contains("steps") && root["steps"].isArray()) {
            list = root["steps"];
        } else if (root.contains("plan") && root["plan"].isArray()) {
            list = root["plan"];
        } else if (root.contains("tool") || root.contains("name")) {
            list.pushBack(root);          // ek hi step ka object
        }
    }

    for (const Json& item : list.getArray()) {
        if (!item.isObject()) continue;
        if (maxSteps > 0 && plan.steps.size() >= maxSteps) break;
        PlanStep step = PlanStep::fromJson(item);
        if (step.description.empty() && step.tool.empty()) continue;
        if (step.description.empty()) step.description = step.tool + " chalao";
        plan.add(step);
    }
    return plan;
}

Plan Planner::plan(const std::string& goal, const std::vector<ToolDef>& tools,
                   std::size_t maxSteps) const
{
    if (!think_) throw AiError("Planner: think function set nahi hai");
    const std::string prompt = planPrompt(goal, tools, maxSteps == 0 ? 6 : maxSteps);
    const std::string answer = think_(prompt);
    return parsePlan(goal, answer, maxSteps);
}

Plan Planner::plan(const std::string& goal, const ToolRegistry& tools, std::size_t maxSteps) const
{
    return plan(goal, tools.toolDefs(), maxSteps);
}

ThinkFn Planner::clientThink(AiClient& client, const std::string& model)
{
    // client ka address capture — caller ka client utni der zinda rehna chahiye
    return [&client, model](const std::string& prompt) -> std::string {
        ChatRequest req;
        if (!model.empty()) req.withModel(model);
        req.withSystem("tum sirf valid JSON me jawab dete ho, koi extra baat nahi");
        req.withUser(prompt);
        const ChatResponse res = client.chat(req);
        return res.text;
    };
}

// ============================================================
//  AgentStep / AgentResult
// ============================================================

Json AgentStep::toJson() const
{
    Json out = Json::object();
    out["index"] = index;
    out["kind"] = kind;
    out["text"] = text;
    Json calls = Json::array();
    for (const ToolCall& call : toolCalls) calls.pushBack(call.toJson());
    out["tool_calls"] = calls;
    Json results = Json::array();
    for (const Json& item : toolResults) results.pushBack(item);
    out["tool_results"] = results;
    out["usage"] = usage.toJson();
    out["elapsed_ms"] = elapsedMs;
    return out;
}

Json AgentResult::toJson() const
{
    Json out = Json::object();
    out["answer"] = answer;
    out["finished"] = finished;
    out["stopped"] = stopped;
    out["stop_reason"] = stopReason;
    out["tool_call_count"] = toolCallCount;
    Json list = Json::array();
    for (const AgentStep& step : steps) list.pushBack(step.toJson());
    out["steps"] = list;
    out["usage"] = usage.toJson();
    return out;
}

// ============================================================
//  Agent
// ============================================================

Agent::Agent(AiClient& client, ToolRegistry tools, AgentConfig config)
    : client_(client), tools_(std::move(tools)), config_(std::move(config))
{
}

Agent& Agent::setConfig(const AgentConfig& config)
{
    config_ = config;
    return *this;
}

Agent& Agent::setTools(ToolRegistry tools)
{
    tools_ = std::move(tools);
    return *this;
}

Agent& Agent::setPlanner(Planner planner)
{
    planner_ = std::move(planner);
    return *this;
}

Agent& Agent::setMemory(Memory memory)
{
    memory_ = std::move(memory);
    return *this;
}

Agent& Agent::onStep(AgentStepCallback callback)
{
    callback_ = std::move(callback);
    return *this;
}

Agent& Agent::setCallback(AgentStepCallback callback)
{
    return onStep(std::move(callback));
}

Agent& Agent::setMaxSteps(int steps)
{
    config_.maxSteps = steps;
    return *this;
}

Agent& Agent::setTimeoutSeconds(int seconds)
{
    config_.timeoutSeconds = seconds;
    return *this;
}

long long Agent::elapsedMs(long long startNs)
{
    return (nowNs() - startNs) / 1000000LL;
}

bool Agent::timedOut(long long startNs) const
{
    if (config_.timeoutSeconds <= 0) return false;
    return elapsedMs(startNs) >= static_cast<long long>(config_.timeoutSeconds) * 1000LL;
}

ChatRequest Agent::buildRequest(const std::string& memoryQuery) const
{
    ChatRequest req;
    if (!config_.model.empty()) req.withModel(config_.model);
    if (config_.temperature >= 0.0) req.withTemperature(config_.temperature);

    std::string system = memory_.shortTerm().systemPrompt();
    if (config_.useMemory && config_.memoryTopK > 0) {
        const std::string context = memory_.recallContext(memoryQuery, config_.memoryTopK);
        if (!context.empty()) {
            system = system.empty() ? context : system + "\n\n" + context;
        }
    }
    if (!system.empty()) req.addMessage(Message::system(system));

    for (const Message& message : memory_.shortTerm().messages()) req.addMessage(message);

    const std::vector<ToolDef> defs = tools_.toolDefs();
    if (!defs.empty()) req.withTools(defs);
    if (!config_.toolChoice.empty()) req.withToolChoice(config_.toolChoice);
    return req;
}

void Agent::recordStep(AgentResult& result, const AgentStep& step) const
{
    result.steps.push_back(step);
    if (callback_) callback_(result.steps.back());
}

AgentResult Agent::run(const std::string& goal)
{
    const long long startNs = nowNs();
    AgentResult result;

    memory_.shortTerm().addUser(goal);

    bool stop = false;
    for (int index = 0; index < config_.maxSteps && !stop; ++index) {
        if (timedOut(startNs)) {
            result.stopped = true;
            result.stopReason = "timeout";
            break;
        }

        const ChatRequest request = buildRequest(goal);
        const ChatResponse response = client_.chat(request);
        result.usage.add(response.usage);

        AgentStep step;
        step.index = index;
        step.kind = "llm";
        step.text = response.text;
        step.toolCalls = response.toolCalls;
        step.usage = response.usage;

        if (!response.hasToolCalls()) {
            // final jawab mil gaya
            result.answer = response.text;
            result.finished = true;
            result.stopReason = "final_answer";
            memory_.shortTerm().addAssistant(response.text);
            step.elapsedMs = elapsedMs(startNs);
            recordStep(result, step);
            break;
        }

        // assistant ne jo tool maange wo history me jod do
        memory_.shortTerm().addResponse(response);

        for (const ToolCall& call : response.toolCalls) {
            if (result.toolCallCount >= config_.maxToolCalls) {
                result.stopped = true;
                result.stopReason = "max_tool_calls";
                stop = true;
                break;
            }

            Json output;
            try {
                output = tools_.invoke(call);
            } catch (const std::exception& error) {
                // tool fail hua -> model ko error wapas, loop chalu rehta hai
                Json failed = Json::object();
                failed["error"] = std::string(error.what());
                output = failed;
            }

            step.toolResults.push_back(output);
            result.toolCalls.push_back(call);
            ++result.toolCallCount;
            memory_.shortTerm().addToolResult(call.id, output.dump(), call.name);
        }

        step.elapsedMs = elapsedMs(startNs);
        recordStep(result, step);

        if (!stop && timedOut(startNs)) {
            result.stopped = true;
            result.stopReason = "timeout";
            stop = true;
        }
    }

    if (!result.finished && result.stopReason.empty()) {
        result.stopped = true;
        result.stopReason = "max_steps";
    }
    return result;
}

AgentResult Agent::run(const Plan& plan)
{
    const long long startNs = nowNs();
    AgentResult result;
    bool stop = false;

    for (std::size_t index = 0; index < plan.steps.size() && !stop; ++index) {
        if (timedOut(startNs)) {
            result.stopped = true;
            result.stopReason = "timeout";
            break;
        }

        const PlanStep& planStep = plan.steps[index];
        AgentStep step;
        step.index = static_cast<int>(index);
        step.text = planStep.description;

        if (!planStep.tool.empty()) {
            // seedha tool chalao (koi LLM call nahi)
            if (result.toolCallCount >= config_.maxToolCalls) {
                result.stopped = true;
                result.stopReason = "max_tool_calls";
                stop = true;
                break;
            }
            step.kind = "tool";

            ToolCall call;
            call.id = planStep.id.empty() ? "plan-" + std::to_string(index + 1) : planStep.id;
            call.name = planStep.tool;
            call.arguments = planStep.args.dump();

            Json output;
            try {
                output = tools_.call(call.name, planStep.args);
            } catch (const std::exception& error) {
                Json failed = Json::object();
                failed["error"] = std::string(error.what());
                output = failed;
            }

            step.toolCalls.push_back(call);
            step.toolResults.push_back(output);
            result.toolCalls.push_back(call);
            ++result.toolCallCount;
            result.answer = output.dump();
            memory_.shortTerm().addToolResult(call.id, result.answer, call.name);
        } else {
            // sochne wala step — LLM se poochho
            step.kind = "llm";
            ChatRequest request = buildRequest(plan.goal);
            request.withUser(planStep.description);
            const ChatResponse response = client_.chat(request);
            step.text = response.text;
            step.usage = response.usage;
            result.usage.add(response.usage);
            result.answer = response.text;
        }

        step.elapsedMs = elapsedMs(startNs);
        recordStep(result, step);
    }

    if (result.stopReason.empty()) {
        result.finished = true;
        result.stopReason = "final_answer";
        if (!plan.goal.empty()) memory_.shortTerm().addUser(plan.goal);
        if (!result.answer.empty()) memory_.shortTerm().addAssistant(result.answer);
    }
    return result;
}

AgentResult Agent::runWithPlan(const std::string& goal, std::size_t maxPlanSteps)
{
    const std::size_t limit = maxPlanSteps == 0 ? static_cast<std::size_t>(config_.maxSteps)
                                                : maxPlanSteps;
    if (planner_.hasThink()) {
        const Plan plan = planner_.plan(goal, tools_, limit);
        if (!plan.empty()) return run(plan);
    }
    return run(goal);                    // plan nahi bana -> normal loop
}

} // namespace Ai
} // namespace nova

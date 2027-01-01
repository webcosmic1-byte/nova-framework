// ============================================================
//  nova::MailTemplate — implementation
//  chhota {{var}} / {{#if}} / {{#each}} renderer + MailJob (nova::Queue)
// ============================================================

#include <nova/MailTemplate/MailTemplate.hpp>

#include <nova/View/Template.hpp>      // Template::escape() reuse (escape logic duplicate na ho)

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <utility>

namespace nova {

namespace {

std::string trimmed(const std::string& text)
{
    std::size_t begin = 0;
    std::size_t end = text.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(text[begin])) != 0) ++begin;
    while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1])) != 0) --end;
    return text.substr(begin, end - begin);
}

std::string jsonStr(const Json& value)
{
    return value.isString() ? value.asString() : std::string();
}

bool allDigits(const std::string& text)
{
    if (text.empty()) return false;
    for (char c : text) {
        if (std::isdigit(static_cast<unsigned char>(c)) == 0) return false;
    }
    return true;
}

// ek tag: {{ ... }} ya {{{ ... }}}
struct Tag {
    bool valid = false;
    bool raw = false;
    std::string inner;          // trimmed content
    std::size_t start = 0;      // "{{" ki jagah
    std::size_t end = 0;        // band hone ke baad
};

Tag nextTag(const std::string& src, std::size_t from)
{
    Tag tag;
    const std::size_t open = src.find("{{", from);
    if (open == std::string::npos) return tag;

    bool raw = false;
    std::size_t contentStart = open + 2;
    if (open + 2 < src.size() && src[open + 2] == '{') {
        raw = true;
        contentStart = open + 3;
    }
    const std::string closer = raw ? "}}}" : "}}";
    const std::size_t close = src.find(closer, contentStart);
    if (close == std::string::npos) return tag;

    tag.valid = true;
    tag.raw = raw;
    tag.inner = trimmed(src.substr(contentStart, close - contentStart));
    tag.start = open;
    tag.end = close + closer.size();
    return tag;
}

// ek block ka ant (aur uska {{else}})
struct BlockScan {
    bool found = false;
    bool hasElse = false;
    std::size_t elsePos = 0;
    std::size_t elseTagEnd = 0;
    std::size_t closePos = 0;
    std::size_t closeTagEnd = 0;
};

// tag.inner ka pehla word + baaki: "if paid" -> ("if", "paid")
void splitKeyword(const std::string& inner, std::string& keyword, std::string& rest)
{
    const std::string body = trimmed(inner.substr(1));     // '#'/'/' ke baad
    const std::size_t space = body.find_first_of(" \t\r\n");
    if (space == std::string::npos) {
        keyword = body;
        rest.clear();
    } else {
        keyword = body.substr(0, space);
        rest = trimmed(body.substr(space + 1));
    }
}

BlockScan findBlockEnd(const std::string& src, std::size_t from, std::size_t limit,
                       const std::string& keyword)
{
    BlockScan scan;
    std::size_t pos = from;
    int depth = 0;

    while (pos < limit) {
        const Tag tag = nextTag(src, pos);
        if (!tag.valid || tag.start >= limit) break;
        if (!tag.inner.empty()) {
            if (tag.inner[0] == '#') {
                ++depth;
            } else if (tag.inner[0] == '/') {
                std::string closeKeyword;
                std::string closeRest;
                splitKeyword(tag.inner, closeKeyword, closeRest);
                if (depth == 0) {
                    if (closeKeyword == keyword) {
                        scan.found = true;
                        scan.closePos = tag.start;
                        scan.closeTagEnd = tag.end;
                        return scan;
                    }
                    // galat close tag — ise literal maan kar aage badh jao
                } else {
                    --depth;
                }
            } else if (depth == 0 && tag.inner == "else") {
                scan.hasElse = true;
                scan.elsePos = tag.start;
                scan.elseTagEnd = tag.end;
            }
        }
        pos = tag.end;
    }
    return scan;
}

// ---- scope / lookup ----

struct Scope {
    const Json* value = nullptr;
    const Scope* parent = nullptr;
    bool inLoop = false;
    std::size_t index = 0;
    std::size_t total = 0;
    std::string key;                // #each object ke liye
};

bool stepInto(const Json& node, const std::string& segment, Json& out)
{
    if (node.isObject()) {
        if (!node.contains(segment)) return false;
        out = node[segment];
        return true;
    }
    if (node.isArray()) {
        if (!allDigits(segment)) return false;
        const std::size_t index = static_cast<std::size_t>(std::strtoul(segment.c_str(), nullptr, 10));
        if (index >= node.size()) return false;
        out = node[index];
        return true;
    }
    return false;
}

bool lookupPath(const Json& root, const std::string& path, Json& out)
{
    Json current = root;
    std::size_t pos = 0;
    while (pos <= path.size()) {
        std::size_t dot = path.find('.', pos);
        if (dot == std::string::npos) dot = path.size();
        const std::string segment = path.substr(pos, dot - pos);
        if (segment.empty()) return false;
        Json next;
        if (!stepInto(current, segment, next)) return false;
        current = next;
        if (dot == path.size()) break;
        pos = dot + 1;
    }
    out = current;
    return true;
}

bool resolveName(const Scope& scope, const std::string& name, Json& out)
{
    if (name.empty()) return false;

    if (name == "this" || name == ".") {
        if (scope.value == nullptr) return false;
        out = *scope.value;
        return true;
    }

    if (name[0] == '@') {
        // loop ke andar ka meta: @index / @first / @last / @key
        for (const Scope* s = &scope; s != nullptr; s = s->parent) {
            if (!s->inLoop) continue;
            if (name == "@index") {
                out = Json(static_cast<long long>(s->index));
                return true;
            }
            if (name == "@first") {
                out = Json(s->index == 0);
                return true;
            }
            if (name == "@last") {
                out = Json(s->total > 0 && s->index + 1 >= s->total);
                return true;
            }
            if (name == "@key") {
                out = Json(s->key);
                return true;
            }
            return false;
        }
        return false;
    }

    // pehla segment sabse andar ke scope se bahar ki taraf dhoondo
    std::size_t dot = name.find('.');
    const std::string head = dot == std::string::npos ? name : name.substr(0, dot);
    const std::string tail = dot == std::string::npos ? std::string() : name.substr(dot + 1);

    // "this.title" / ".title" -> current value ke andar
    if ((head == "this" || head == ".") && scope.value != nullptr) {
        if (tail.empty()) {
            out = *scope.value;
            return true;
        }
        return lookupPath(*scope.value, tail, out);
    }

    for (const Scope* s = &scope; s != nullptr; s = s->parent) {
        if (s->value == nullptr) continue;
        Json found;
        if (!stepInto(*s->value, head, found)) continue;
        if (tail.empty()) {
            out = found;
            return true;
        }
        if (lookupPath(found, tail, out)) return true;
    }
    return false;
}

std::string valueText(const Json& value)
{
    if (value.isNull()) return "";
    if (value.isString()) return value.asString();
    if (value.isBoolean()) return value.toBool() ? "true" : "false";
    if (value.isNumberInteger()) return std::to_string(value.toLong());
    if (value.isNumber()) return value.dump();
    if (value.isArray() || value.isObject()) return value.dump();
    return value.dump();
}

void renderInto(const std::string& src, std::size_t begin, std::size_t end, const Scope& scope,
                bool escapeHtml, std::string& out);

void renderBody(const std::string& src, std::size_t begin, std::size_t end, const Scope& scope,
                bool escapeHtml, std::string& out)
{
    renderInto(src, begin, end, scope, escapeHtml, out);
}

void renderInto(const std::string& src, std::size_t begin, std::size_t end, const Scope& scope,
                bool escapeHtml, std::string& out)
{
    std::size_t pos = begin;
    while (pos < end) {
        const Tag tag = nextTag(src, pos);
        if (!tag.valid || tag.start >= end) {
            out.append(src, pos, end - pos);
            return;
        }
        out.append(src, pos, tag.start - pos);

        const std::string& inner = tag.inner;
        if (!inner.empty() && inner[0] == '#') {
            std::string keyword;
            std::string name;
            splitKeyword(inner, keyword, name);
            const BlockScan scan = findBlockEnd(src, tag.end, end, keyword);
            if (!scan.found) {                     // band nahi hua -> jaisa hai waisa hi
                out.append(src, tag.start, tag.end - tag.start);
                pos = tag.end;
                continue;
            }
            const std::size_t bodyEnd = scan.hasElse ? scan.elsePos : scan.closePos;
            const std::size_t elseBegin = scan.hasElse ? scan.elseTagEnd : scan.closePos;

            if (keyword == "if") {
                Json value;
                const bool truthy = resolveName(scope, name, value) &&
                                    MailTemplateRenderer::truthy(value);
                if (truthy) renderBody(src, tag.end, bodyEnd, scope, escapeHtml, out);
                else if (scan.hasElse) renderBody(src, elseBegin, scan.closePos, scope, escapeHtml, out);
            } else if (keyword == "each") {
                Json value;
                const bool found = resolveName(scope, name, value);
                bool iterated = false;

                if (found && value.isArray() && !value.empty()) {
                    iterated = true;
                    const std::size_t total = value.size();
                    for (std::size_t i = 0; i < total; ++i) {
                        const Json element = value[i];
                        Scope child;
                        child.value = &element;
                        child.parent = &scope;
                        child.inLoop = true;
                        child.index = i;
                        child.total = total;
                        renderBody(src, tag.end, bodyEnd, child, escapeHtml, out);
                    }
                } else if (found && value.isObject() && !value.empty()) {
                    iterated = true;
                    const std::vector<std::pair<std::string, Json>> items = value.items();
                    const std::size_t total = items.size();
                    for (std::size_t i = 0; i < total; ++i) {
                        const Json element = items[i].second;
                        Scope child;
                        child.value = &element;
                        child.parent = &scope;
                        child.inLoop = true;
                        child.index = i;
                        child.total = total;
                        child.key = items[i].first;
                        renderBody(src, tag.end, bodyEnd, child, escapeHtml, out);
                    }
                }
                if (!iterated && scan.hasElse) {
                    renderBody(src, elseBegin, scan.closePos, scope, escapeHtml, out);
                }
            }
            // anjaan block (#unless ...) -> chupchap ignore

            pos = scan.closeTagEnd;
            continue;
        }

        if (!inner.empty() && inner[0] == '!') {        // comment
            pos = tag.end;
            continue;
        }
        if (!inner.empty() && inner[0] == '/') {        // akela close tag -> literal
            out.append(src, tag.start, tag.end - tag.start);
            pos = tag.end;
            continue;
        }

        // variable
        Json value;
        if (resolveName(scope, inner, value)) {
            const std::string text = valueText(value);
            if (escapeHtml && !tag.raw) out += Template::escape(text);
            else out += text;
        }
        pos = tag.end;
    }
}

} // namespace

// ---- renderer ----

bool MailTemplateRenderer::truthy(const Json& value)
{
    if (value.isNull()) return false;
    if (value.isBoolean()) return value.toBool();
    if (value.isString()) return !value.asString().empty();
    if (value.isNumber()) {
        if (value.isNumberInteger()) return value.toLong() != 0;
        return value.toDouble() != 0.0;
    }
    if (value.isArray() || value.isObject()) return !value.empty();
    return true;
}

std::string MailTemplateRenderer::render(const std::string& source, const Json& data,
                                         bool escapeHtml)
{
    Scope root;
    root.value = &data;
    std::string out;
    out.reserve(source.size() + 32);
    renderInto(source, 0, source.size(), root, escapeHtml, out);
    return out;
}

std::vector<std::string> MailTemplateRenderer::variables(const std::string& source)
{
    std::vector<std::string> names;
    std::size_t pos = 0;
    while (pos < source.size()) {
        const Tag tag = nextTag(source, pos);
        if (!tag.valid) break;
        const std::string& inner = tag.inner;
        if (!inner.empty() && (inner[0] == '#' || inner[0] == '/' || inner[0] == '!')) {
            if (inner[0] == '#') {
                std::string keyword;
                std::string name;
                splitKeyword(inner, keyword, name);
                if (!name.empty() && name[0] != '@') names.push_back(name);
            }
        } else if (!inner.empty() && inner[0] != '@' && inner != "else") {
            names.push_back(inner);
        }
        pos = tag.end;
    }
    std::sort(names.begin(), names.end());
    names.erase(std::unique(names.begin(), names.end()), names.end());
    return names;
}

// ---- MailTemplate ----

MailTemplate::MailTemplate() = default;

MailTemplate::MailTemplate(std::string name, std::string subject, std::string html,
                           std::string text)
    : name_(std::move(name)), subject_(std::move(subject)), html_(std::move(html)),
      text_(std::move(text))
{
}

MailTemplate& MailTemplate::name(const std::string& value)
{
    name_ = value;
    return *this;
}

MailTemplate& MailTemplate::subject(const std::string& source)
{
    subject_ = source;
    return *this;
}

MailTemplate& MailTemplate::html(const std::string& source)
{
    html_ = source;
    return *this;
}

MailTemplate& MailTemplate::text(const std::string& source)
{
    text_ = source;
    return *this;
}

MailTemplate& MailTemplate::layout(const std::string& layoutHtml)
{
    layout_ = layoutHtml;
    return *this;
}

MailTemplate& MailTemplate::from(const std::string& address)
{
    from_ = address;
    return *this;
}

MailTemplate& MailTemplate::replyTo(const std::string& address)
{
    replyTo_ = address;
    return *this;
}

MailTemplate& MailTemplate::escapeHtml(bool on)
{
    escapeHtml_ = on;
    return *this;
}

MailTemplate& MailTemplate::with(const std::string& key, const Json& value)
{
    if (!data_.isObject()) data_ = Json::object();
    data_[key] = value;
    return *this;
}

MailTemplate& MailTemplate::data(const Json& values)
{
    if (!data_.isObject()) data_ = Json::object();
    if (values.isObject()) data_.update(values);
    return *this;
}

Json MailTemplate::mergedData(const Json& data) const
{
    Json merged = data_.isObject() ? data_ : Json::object();
    if (data.isObject()) merged.update(data);
    return merged;
}

std::string MailTemplate::renderSubject(const Json& data) const
{
    return MailTemplateRenderer::render(subject_, mergedData(data), false);
}

std::string MailTemplate::renderHtml(const Json& data) const
{
    Json merged = mergedData(data);
    const std::string body = MailTemplateRenderer::render(html_, merged, escapeHtml_);
    if (layout_.empty()) return body;
    Json layoutData = merged.isObject() ? merged : Json::object();
    layoutData["content"] = body;                    // {{{content}}} par aata hai
    return MailTemplateRenderer::render(layout_, layoutData, false);
}

std::string MailTemplate::renderText(const Json& data) const
{
    return MailTemplateRenderer::render(text_, mergedData(data), false);
}

Mail::Message MailTemplate::applyTo(Mail::Message message, const Json& data) const
{
    if (!subject_.empty()) message.subject = renderSubject(data);
    if (!text_.empty()) message.text = renderText(data);
    if (!html_.empty()) message.html = renderHtml(data);
    if (!from_.empty()) message.from = from_;
    if (!replyTo_.empty()) message.replyTo = replyTo_;
    return message;
}

Mail::Message MailTemplate::build(const std::string& to, const Json& data) const
{
    Mail::Message message;
    if (!to.empty()) message.to.push_back(to);
    return applyTo(message, data);
}

Mail::Message MailTemplate::build(const std::vector<std::string>& to, const Json& data) const
{
    Mail::Message message;
    message.to = to;
    return applyTo(message, data);
}

// ---- MailJob ----

std::string MailJob::jobName()
{
    return "mail.send";
}

Json MailJob::payloadFromMessage(const Mail::Message& message)
{
    Json payload = Json::object();
    payload["from"] = message.from;
    Json to = Json::array();
    for (const std::string& address : message.to) to.pushBack(address);
    payload["to"] = to;
    Json cc = Json::array();
    for (const std::string& address : message.cc) cc.pushBack(address);
    payload["cc"] = cc;
    Json bcc = Json::array();
    for (const std::string& address : message.bcc) bcc.pushBack(address);
    payload["bcc"] = bcc;
    payload["replyTo"] = message.replyTo;
    payload["subject"] = message.subject;
    payload["text"] = message.text;
    payload["html"] = message.html;
    Json headers = Json::object();
    for (const auto& header : message.extraHeaders) headers[header.first] = header.second;
    payload["headers"] = headers;
    return payload;
}

Mail::Message MailJob::messageFromPayload(const Json& payload)
{
    Mail::Message message;
    if (!payload.isObject()) return message;

    message.from = jsonStr(payload["from"]);
    const auto addAll = [&payload](const std::string& key, std::vector<std::string>& out) {
        const Json list = payload[key];
        if (!list.isArray()) return;
        for (const Json& item : list.getArray()) out.push_back(jsonStr(item));
    };
    addAll("to", message.to);
    addAll("cc", message.cc);
    addAll("bcc", message.bcc);
    message.replyTo = jsonStr(payload["replyTo"]);
    message.subject = jsonStr(payload["subject"]);
    message.text = jsonStr(payload["text"]);
    message.html = jsonStr(payload["html"]);

    const Json headers = payload["headers"];
    if (headers.isObject()) {
        for (const auto& item : headers.items()) {
            message.extraHeaders.emplace_back(item.first, jsonStr(item.second));
        }
    }
    return message;
}

std::string MailJob::push(Queue& queue, const MailTemplate& tpl, const std::string& to,
                          const Json& data, int delaySeconds)
{
    const Mail::Message message = tpl.build(to, data);
    return push(queue, message, delaySeconds);
}

std::string MailJob::push(Queue& queue, const Mail::Message& message, int delaySeconds)
{
    return queue.push(jobName(), payloadFromMessage(message), delaySeconds);
}

bool MailJob::handle(const Json& payload, Mail::Transport& transport, std::string* error)
{
    const Mail::Message message = messageFromPayload(payload);
    if (message.to.empty()) {
        if (error != nullptr) *error = "MailJob: payload me 'to' khaali hai";
        return false;
    }
    try {
        transport.send(message);
    } catch (const std::exception& e) {
        if (error != nullptr) *error = e.what();
        return false;
    } catch (...) {
        if (error != nullptr) *error = "MailJob: transport ne anjaan exception throw kiya";
        return false;
    }
    return true;
}

void MailJob::registerHandler(JobRegistry& registry, std::shared_ptr<Mail::Transport> transport)
{
    registry.on(jobName(), [transport](const Json& payload) {
        if (!transport) throw MailTemplateError("MailJob: transport null hai");
        std::string error;
        if (!MailJob::handle(payload, *transport, &error)) {
            throw MailTemplateError(error.empty() ? "MailJob: send fail" : error);
        }
    });
}

void MailJob::registerHandler(Worker& worker, std::shared_ptr<Mail::Transport> transport)
{
    worker.on(jobName(), [transport](const Json& payload) {
        if (!transport) throw MailTemplateError("MailJob: transport null hai");
        std::string error;
        if (!MailJob::handle(payload, *transport, &error)) {
            throw MailTemplateError(error.empty() ? "MailJob: send fail" : error);
        }
    });
}

// ---- MailTemplateChannel ----

MailTemplateChannel::MailTemplateChannel(std::shared_ptr<Mail::Transport> transport,
                                         MailTemplate tpl)
    : transport_(std::move(transport)), tpl_(std::move(tpl))
{
}

MailTemplateChannel& MailTemplateChannel::from(const std::string& address)
{
    tpl_.from(address);
    return *this;
}

MailTemplateChannel& MailTemplateChannel::with(const std::string& key, const Json& value)
{
    if (!extraData_.isObject()) extraData_ = Json::object();
    extraData_[key] = value;
    return *this;
}

Notifications::ChannelResult MailTemplateChannel::send(const Notifications::Notification& notification,
                                                       const Notifications::Notifiable& notifiable)
{
    if (!transport_) {
        lastError_ = "MailTemplateChannel: transport null hai";
        ++failed_;
        return Notifications::ChannelResult::failure(lastError_);
    }
    if (notifiable.email.empty()) {
        lastError_ = "MailTemplateChannel: notifiable ka email khaali hai";
        ++failed_;
        return Notifications::ChannelResult::failure(lastError_);
    }

    Json data = tpl_.mergedData(Json());
    if (!data.isObject()) data = Json::object();
    if (notification.data().isObject()) data.update(notification.data());
    if (extraData_.isObject()) data.update(extraData_);

    data["notification"] = notification.name();
    Json who = Json::object();
    who["email"] = notifiable.email;
    who["name"] = notifiable.name;
    who["id"] = notifiable.id;
    data["notifiable"] = who;

    try {
        const Mail::Message message = tpl_.build(notifiable.email, data);
        transport_->send(message);
    } catch (const std::exception& e) {
        lastError_ = e.what();
        ++failed_;
        return Notifications::ChannelResult::failure(lastError_);
    } catch (...) {
        lastError_ = "MailTemplateChannel: anjaan exception";
        ++failed_;
        return Notifications::ChannelResult::failure(lastError_);
    }

    ++sent_;
    return Notifications::ChannelResult::success();
}

} // namespace nova

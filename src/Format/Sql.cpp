// ============================================================
//  nova::Sql — implementation (basic SQL parser)
// ============================================================

#include <nova/Format/Sql.hpp>
#include <nova/Format/FormatError.hpp>

#include <cctype>

namespace nova {

namespace {

std::string upper(std::string s)
{
    for (char& ch : s) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    return s;
}

bool isKeyword(const std::string& token, const char* keyword) { return upper(token) == keyword; }

} // namespace

std::vector<std::string> Sql::tokenize(std::string_view sql)
{
    std::vector<std::string> tokens;
    std::size_t i = 0;

    while (i < sql.size()) {
        const char ch = sql[i];

        if (std::isspace(static_cast<unsigned char>(ch))) {
            ++i;
            continue;
        }

        // string literal: '...' ('' -> ')
        if (ch == '\'') {
            ++i;
            std::string value;
            bool closed = false;
            while (i < sql.size()) {
                if (sql[i] == '\'') {
                    if (i + 1 < sql.size() && sql[i + 1] == '\'') {
                        value += '\'';
                        i += 2;
                        continue;
                    }
                    ++i;
                    closed = true;
                    break;
                }
                value += sql[i++];
            }
            if (!closed) throw FormatError("Sql: string literal band nahi hua");
            tokens.push_back("'" + value + "'");   // quotes ke saath rakho (parser pehchane)
            continue;
        }

        // quoted identifier: "..." ya `...`
        if (ch == '"' || ch == '`') {
            const char quote = ch;
            ++i;
            std::string name;
            bool closed = false;
            while (i < sql.size()) {
                if (sql[i] == quote) {
                    ++i;
                    closed = true;
                    break;
                }
                name += sql[i++];
            }
            if (!closed) throw FormatError("Sql: quoted identifier band nahi hua");
            tokens.push_back(name);
            continue;
        }

        // multi-char operators
        if (i + 1 < sql.size()) {
            const std::string two(sql.substr(i, 2));
            if (two == ">=" || two == "<=" || two == "!=" || two == "<>" || two == "||") {
                tokens.push_back(two);
                i += 2;
                continue;
            }
        }

        // numbers
        if (std::isdigit(static_cast<unsigned char>(ch))) {
            std::size_t start = i;
            while (i < sql.size() && (std::isdigit(static_cast<unsigned char>(sql[i])) || sql[i] == '.')) ++i;
            tokens.push_back(std::string(sql.substr(start, i - start)));
            continue;
        }

        // identifier / keyword
        if (std::isalpha(static_cast<unsigned char>(ch)) || ch == '_') {
            std::size_t start = i;
            while (i < sql.size() && (std::isalnum(static_cast<unsigned char>(sql[i])) || sql[i] == '_' ||
                                      sql[i] == '.' || sql[i] == '*')) {
                ++i;
            }
            tokens.push_back(std::string(sql.substr(start, i - start)));
            continue;
        }

        // single char: , ( ) * = < > ; .
        tokens.push_back(std::string(1, ch));
        ++i;
    }

    // aakhir me ';' ho to hata do
    while (!tokens.empty() && tokens.back() == ";") tokens.pop_back();
    return tokens;
}

namespace {

class TokenStream {
public:
    explicit TokenStream(std::vector<std::string> tokens) : tokens_(std::move(tokens)) {}

    bool eof() const { return pos_ >= tokens_.size(); }
    const std::string& peek(std::size_t ahead = 0) const
    {
        static const std::string empty;
        return (pos_ + ahead < tokens_.size()) ? tokens_[pos_ + ahead] : empty;
    }
    std::string next()
    {
        if (eof()) throw FormatError("Sql: achanak SQL khatam ho gayi");
        return tokens_[pos_++];
    }
    bool accept(const char* keyword)
    {
        if (!eof() && isKeyword(tokens_[pos_], keyword)) {
            ++pos_;
            return true;
        }
        return false;
    }
    void expect(const char* keyword)
    {
        if (!accept(keyword)) throw FormatError(std::string("Sql: '") + keyword + "' expected, mila: " + peek());
    }
    bool acceptSymbol(const char* symbol)
    {
        if (!eof() && tokens_[pos_] == symbol) {
            ++pos_;
            return true;
        }
        return false;
    }
    void expectSymbol(const char* symbol)
    {
        if (!acceptSymbol(symbol)) throw FormatError(std::string("Sql: '") + symbol + "' expected, mila: " + peek());
    }

private:
    std::vector<std::string> tokens_;
    std::size_t pos_ = 0;
};

// token se value: string literal ('...') -> bina quotes; warna jaisa hai
std::string valueOf(const std::string& token)
{
    if (token.size() >= 2 && token.front() == '\'' && token.back() == '\'') {
        return token.substr(1, token.size() - 2);
    }
    return token;
}

std::vector<nova::Sql::Condition> parseWhere(TokenStream& ts)
{
    std::vector<nova::Sql::Condition> conditions;

    do {
        nova::Sql::Condition condition;
        condition.column = ts.next();
        condition.op = ts.next();
        if (condition.op != "=" && condition.op != "!=" && condition.op != "<>" && condition.op != "<" &&
            condition.op != ">" && condition.op != "<=" && condition.op != ">=" &&
            upper(condition.op) != "LIKE") {
            throw FormatError("Sql: galat operator: " + condition.op);
        }
        condition.value = valueOf(ts.next());
        conditions.push_back(condition);
    } while (ts.accept("AND"));

    return conditions;
}

} // namespace

namespace {
// LIMIT/OFFSET ke liye strict non-negative integer (std::stoll "10abc" bhi leta tha)
long long parseNonNegative(const std::string& text, const char* what)
{
    if (text.empty()) throw FormatError(std::string("Sql: ") + what + " khaali hai");
    long long v = 0;
    for (char ch : text) {
        if (ch < '0' || ch > '9') throw FormatError(std::string("Sql: galat ") + what + ": " + text);
        if (v > 1000000000000LL) throw FormatError(std::string("Sql: ") + what + " bahut bada");
        v = v * 10 + (ch - '0');
    }
    return v;
}
} // namespace

Sql::Select Sql::parseSelect(std::string_view sql)
{
    TokenStream ts(tokenize(sql));
    Select select;

    ts.expect("SELECT");

    // columns
    do {
        Column column;
        const std::string name = ts.next();
        if (name == "*") {
            column.name = "*";
        } else {
            column.name = name;
            if (ts.accept("AS")) column.alias = ts.next();
        }
        select.columns.push_back(column);
    } while (ts.acceptSymbol(","));

    ts.expect("FROM");
    select.table = ts.next();

    if (ts.accept("WHERE")) select.where = parseWhere(ts);

    if (ts.accept("ORDER")) {
        ts.expect("BY");
        select.orderBy = ts.next();
        if (ts.accept("DESC")) select.descending = true;
        else ts.accept("ASC");
    }

    if (ts.accept("LIMIT")) {
        select.limit = parseNonNegative(ts.next(), "LIMIT");
        if (ts.accept("OFFSET")) select.offset = parseNonNegative(ts.next(), "OFFSET");
    }

    if (!ts.eof()) throw FormatError("Sql: SELECT ke aakhir me faltu token: " + ts.peek());
    return select;
}

Sql::Insert Sql::parseInsert(std::string_view sql)
{
    TokenStream ts(tokenize(sql));
    Insert insert;

    ts.expect("INSERT");
    ts.expect("INTO");
    insert.table = ts.next();

    if (ts.acceptSymbol("(")) {
        do {
            insert.columns.push_back(ts.next());
        } while (ts.acceptSymbol(","));
        ts.expectSymbol(")");
    }

    ts.expect("VALUES");

    do {
        ts.expectSymbol("(");
        std::vector<std::string> row;
        do {
            row.push_back(valueOf(ts.next()));
        } while (ts.acceptSymbol(","));
        ts.expectSymbol(")");
        insert.values.push_back(row);
    } while (ts.acceptSymbol(","));

    if (!ts.eof()) throw FormatError("Sql: INSERT ke aakhir me faltu token: " + ts.peek());
    return insert;
}

Sql::Update Sql::parseUpdate(std::string_view sql)
{
    TokenStream ts(tokenize(sql));
    Update update;

    ts.expect("UPDATE");
    update.table = ts.next();
    ts.expect("SET");

    do {
        const std::string column = ts.next();
        ts.expectSymbol("=");
        const std::string value = valueOf(ts.next());
        update.assignments.emplace_back(column, value);
    } while (ts.acceptSymbol(","));

    if (ts.accept("WHERE")) update.where = parseWhere(ts);

    if (!ts.eof()) throw FormatError("Sql: UPDATE ke aakhir me faltu token: " + ts.peek());
    return update;
}

Sql::Delete Sql::parseDelete(std::string_view sql)
{
    TokenStream ts(tokenize(sql));
    Delete del;

    ts.expect("DELETE");
    ts.expect("FROM");
    del.table = ts.next();

    if (ts.accept("WHERE")) del.where = parseWhere(ts);

    if (!ts.eof()) throw FormatError("Sql: DELETE ke aakhir me faltu token: " + ts.peek());
    return del;
}

std::string Sql::quote(std::string_view identifier)
{
    std::string out = "`";
    for (char ch : identifier) {
        if (ch == '`') out += '`';   // backtick escape
        out += ch;
    }
    out += '`';
    return out;
}

std::string Sql::escape(std::string_view value)
{
    std::string out;
    out.reserve(value.size() + 8);
    for (char ch : value) {
        if (ch == '\\') { out += "\\\\"; continue; }   // MySQL default sql_mode: backslash bhi escape
        if (ch == '\'') { out += "''"; continue; }       // quote double
        out += ch;
    }
    return out;
}

} // namespace nova

// KEPT COPY, do not edit: modules/sv_recipe/src/StrictJson.cpp of commit 6b1e3487 (recipe schema 1.0), made by tools/make_compat10.py.
#include "compat10/StrictJson.h"
#include <cstdint>

namespace sv::recipe10::detail {

const char* kindName (JNode::Kind k)
{
    switch (k)
    {
        case JNode::Kind::null: return "null";
        case JNode::Kind::boolean: return "boolean";
        case JNode::Kind::number: return "number";
        case JNode::Kind::string: return "string";
        case JNode::Kind::array: return "array";
        case JNode::Kind::object: return "object";
    }
    return "?";
}

namespace {

// Decodes one UTF-8 sequence at s[i]; returns its length, or 0 if it is malformed.
std::size_t utf8Sequence (std::string_view s, std::size_t i, std::uint32_t& cp)
{
    const auto b0 = (unsigned char) s[i];
    if (b0 < 0x80) { cp = b0; return 1; }
    std::size_t n = 0; std::uint32_t min = 0;
    if ((b0 & 0xE0) == 0xC0) { n = 2; cp = b0 & 0x1F; min = 0x80; }
    else if ((b0 & 0xF0) == 0xE0) { n = 3; cp = b0 & 0x0F; min = 0x800; }
    else if ((b0 & 0xF8) == 0xF0) { n = 4; cp = b0 & 0x07; min = 0x10000; }
    else return 0;
    if (i + n > s.size()) return 0;
    for (std::size_t k = 1; k < n; ++k)
    {
        const auto b = (unsigned char) s[i + k];
        if ((b & 0xC0) != 0x80) return 0;
        cp = (cp << 6) | (b & 0x3F);
    }
    if (cp < min || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) return 0;
    return n;
}

void appendUtf8 (std::string& o, std::uint32_t c)
{
    if (c < 0x80) o += (char) c;
    else if (c < 0x800) { o += (char) (0xC0 | (c >> 6)); o += (char) (0x80 | (c & 63)); }
    else if (c < 0x10000) { o += (char) (0xE0 | (c >> 12)); o += (char) (0x80 | ((c >> 6) & 63)); o += (char) (0x80 | (c & 63)); }
    else { o += (char) (0xF0 | (c >> 18)); o += (char) (0x80 | ((c >> 12) & 63)); o += (char) (0x80 | ((c >> 6) & 63)); o += (char) (0x80 | (c & 63)); }
}

struct Parser
{
    std::string_view s;
    std::size_t i = 0;
    int depth = 0;
    JError err;
    bool failed = false;

    bool fail (std::string m, std::size_t at)
    {
        if (! failed) { failed = true; err.offset = at; err.message = std::move (m); }
        return false;
    }
    void ws() { while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r')) ++i; }
    bool literal (std::string_view w)
    {
        if (s.substr (i, w.size()) == w) { i += w.size(); return true; }
        return false;
    }
    bool hex4 (std::uint32_t& c)
    {
        if (i + 4 > s.size()) return fail ("incomplete \\u escape", i);
        c = 0;
        for (int k = 0; k < 4; ++k)
        {
            const char h = s[i++];
            c <<= 4;
            if (h >= '0' && h <= '9') c |= (std::uint32_t) (h - '0');
            else if (h >= 'a' && h <= 'f') c |= (std::uint32_t) (h - 'a' + 10);
            else if (h >= 'A' && h <= 'F') c |= (std::uint32_t) (h - 'A' + 10);
            else return fail ("invalid \\u escape", i - 1);
        }
        return true;
    }
    bool string (std::string& o)
    {
        const std::size_t start = i;
        ++i;   // opening quote
        while (i < s.size())
        {
            const auto c = (unsigned char) s[i];
            if (c == '"') { ++i; return true; }
            if (c < 0x20) return fail ("control character in string", i);
            if (c == '\\')
            {
                ++i;
                if (i >= s.size()) break;
                const char e = s[i++];
                switch (e)
                {
                    case '"': o += '"'; break;
                    case '\\': o += '\\'; break;
                    case '/': o += '/'; break;
                    case 'b': o += '\b'; break;
                    case 'f': o += '\f'; break;
                    case 'n': o += '\n'; break;
                    case 'r': o += '\r'; break;
                    case 't': o += '\t'; break;
                    case 'u':
                    {
                        std::uint32_t c1 = 0;
                        if (! hex4 (c1)) return false;
                        if (c1 >= 0xDC00 && c1 <= 0xDFFF) return fail ("lone low surrogate", i - 6);
                        if (c1 >= 0xD800 && c1 <= 0xDBFF)
                        {
                            std::uint32_t c2 = 0;
                            if (! literal ("\\u")) return fail ("lone high surrogate", i);
                            if (! hex4 (c2)) return false;
                            if (c2 < 0xDC00 || c2 > 0xDFFF) return fail ("invalid surrogate pair", i - 6);
                            c1 = 0x10000 + ((c1 - 0xD800) << 10) + (c2 - 0xDC00);
                        }
                        appendUtf8 (o, c1);
                        break;
                    }
                    default: return fail ("invalid escape", i - 1);
                }
                continue;
            }
            std::uint32_t cp = 0;
            const std::size_t n = utf8Sequence (s, i, cp);
            if (n == 0) return fail ("invalid UTF-8", i);
            o.append (s.substr (i, n));
            i += n;
        }
        return fail ("unterminated string", start);
    }
    bool number (JNode& v)
    {
        const std::size_t start = i;
        auto digit = [&] { return i < s.size() && s[i] >= '0' && s[i] <= '9'; };
        if (i < s.size() && s[i] == '-') ++i;
        if (! digit()) return fail ("invalid number", start);
        if (s[i] == '0') { ++i; if (digit()) return fail ("leading zero in number", start); }
        else while (digit()) ++i;
        if (i < s.size() && s[i] == '.')
        {
            ++i;
            if (! digit()) return fail ("invalid number (digit expected after '.')", start);
            while (digit()) ++i;
        }
        if (i < s.size() && (s[i] == 'e' || s[i] == 'E'))
        {
            ++i;
            if (i < s.size() && (s[i] == '+' || s[i] == '-')) ++i;
            if (! digit()) return fail ("invalid number (digit expected in exponent)", start);
            while (digit()) ++i;
        }
        v.kind = JNode::Kind::number;
        v.text = std::string (s.substr (start, i - start));
        return true;
    }
    bool value (JNode& v)
    {
        ws();
        v.offset = i;
        if (i >= s.size()) return fail ("unexpected end of document", i);
        if (++depth > 64) return fail ("nesting too deep", i);
        bool ok = true;
        const char c = s[i];
        if (c == '{')
        {
            v.kind = JNode::Kind::object;
            ++i; ws();
            if (i < s.size() && s[i] == '}') ++i;
            else for (;;)
            {
                ws();
                if (i >= s.size() || s[i] != '"') { ok = fail ("object key expected", i); break; }
                const std::size_t keyAt = i;
                std::string key;
                if (! string (key)) { ok = false; break; }
                for (auto& [k, unused] : v.members)
                    if (k == key) return fail ("duplicate key \"" + key + "\"", keyAt);
                ws();
                if (i >= s.size() || s[i] != ':') { ok = fail ("':' expected", i); break; }
                ++i;
                JNode m;
                if (! value (m)) { ok = false; break; }
                v.members.push_back (JMember { std::move (key), std::move (m) });
                ws();
                if (i < s.size() && s[i] == ',') { ++i; continue; }
                if (i < s.size() && s[i] == '}') { ++i; break; }
                ok = fail ("',' or '}' expected", i);
                break;
            }
        }
        else if (c == '[')
        {
            v.kind = JNode::Kind::array;
            ++i; ws();
            if (i < s.size() && s[i] == ']') ++i;
            else for (;;)
            {
                JNode m;
                if (! value (m)) { ok = false; break; }
                v.items.push_back (std::move (m));
                ws();
                if (i < s.size() && s[i] == ',') { ++i; continue; }
                if (i < s.size() && s[i] == ']') { ++i; break; }
                ok = fail ("',' or ']' expected", i);
                break;
            }
        }
        else if (c == '"') { v.kind = JNode::Kind::string; ok = string (v.text); }
        else if (literal ("true")) { v.kind = JNode::Kind::boolean; v.boolean = true; }
        else if (literal ("false")) { v.kind = JNode::Kind::boolean; v.boolean = false; }
        else if (literal ("null")) v.kind = JNode::Kind::null;
        else if (c == '-' || (c >= '0' && c <= '9')) ok = number (v);
        else ok = fail ("unexpected character", i);
        --depth;
        return ok;
    }
};

} // namespace

bool parseStrict (std::string_view text, JNode& out, JError& error)
{
    if (text.size() >= 3 && (unsigned char) text[0] == 0xEF && (unsigned char) text[1] == 0xBB && (unsigned char) text[2] == 0xBF)
    {
        error = { 0, "byte-order mark before the document" };
        return false;
    }
    Parser p;
    p.s = text;
    out = JNode();
    bool ok = p.value (out);
    if (ok)
    {
        p.ws();
        if (p.i != text.size()) ok = p.fail ("text after the document", p.i);
    }
    if (! ok) error = p.err;
    return ok;
}

bool isValidUtf8 (std::string_view s)
{
    for (std::size_t i = 0; i < s.size();)
    {
        std::uint32_t cp = 0;
        const std::size_t n = utf8Sequence (s, i, cp);
        if (n == 0) return false;
        i += n;
    }
    return true;
}

std::size_t codePointCount (std::string_view s)
{
    std::size_t n = 0;
    for (unsigned char c : s) if ((c & 0xC0) != 0x80) ++n;
    return n;
}

} // namespace sv::recipe10::detail

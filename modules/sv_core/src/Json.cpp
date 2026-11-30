#include "sv/core/Json.h"
#include <algorithm>
#include <cctype>
#include <iomanip>
#include <locale>
#include <sstream>
#include <cmath>
#include <cstdio>

namespace sv::json {

const Value& Value::operator[] (std::string_view key) const
{
    static const Value null;
    if (type_ == Type::object)
        for (auto& [k, v] : obj_) if (k == key) return v;
    return null;
}
Value& Value::set (std::string key, Value v)
{
    if (type_ != Type::object) { *this = object(); }
    for (auto& [k, existing] : obj_) if (k == key) { existing = std::move (v); return existing; }
    obj_.emplace_back (std::move (key), std::move (v));
    return obj_.back().second;
}
Value& Value::push (Value v)
{
    if (type_ != Type::array) { *this = array(); }
    arr_.push_back (std::move (v));
    return arr_.back();
}

namespace {
struct Parser
{
    std::string_view s; std::size_t i = 0; std::string err; int depth = 0;
    void ws() { while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r')) ++i; }
    bool fail (const char* m) { if (err.empty()) err = m; return false; }
    bool lit (std::string_view w) { if (s.substr (i, w.size()) == w) { i += w.size(); return true; } return false; }
    static void utf8 (std::string& o, std::uint32_t c)
    {
        if (c < 0x80) o += (char) c;
        else if (c < 0x800) { o += (char) (0xC0 | (c >> 6)); o += (char) (0x80 | (c & 63)); }
        else if (c < 0x10000) { o += (char) (0xE0 | (c >> 12)); o += (char) (0x80 | ((c >> 6) & 63)); o += (char) (0x80 | (c & 63)); }
        else { o += (char) (0xF0 | (c >> 18)); o += (char) (0x80 | ((c >> 12) & 63)); o += (char) (0x80 | ((c >> 6) & 63)); o += (char) (0x80 | (c & 63)); }
    }
    bool hex4 (std::uint32_t& c)
    {
        if (i + 4 > s.size()) return fail ("short \\u escape");
        c = 0;
        for (int k = 0; k < 4; ++k)
        {
            const char h = s[i++]; c <<= 4;
            if (h >= '0' && h <= '9') c |= (std::uint32_t) (h - '0');
            else if (h >= 'a' && h <= 'f') c |= (std::uint32_t) (h - 'a' + 10);
            else if (h >= 'A' && h <= 'F') c |= (std::uint32_t) (h - 'A' + 10);
            else return fail ("bad \\u escape");
        }
        return true;
    }
    bool str (std::string& o)
    {
        ++i; // opening quote
        while (i < s.size())
        {
            const char c = s[i++];
            if (c == '"') return true;
            if ((unsigned char) c < 0x20) return fail ("control character in string");
            if (c != '\\') { o += c; continue; }
            if (i >= s.size()) break;
            const char e = s[i++];
            switch (e)
            {
                case '"': o += '"'; break;  case '\\': o += '\\'; break; case '/': o += '/'; break;
                case 'b': o += '\b'; break; case 'f': o += '\f'; break;  case 'n': o += '\n'; break;
                case 'r': o += '\r'; break; case 't': o += '\t'; break;
                case 'u':
                {
                    std::uint32_t c1; if (! hex4 (c1)) return false;
                    if (c1 >= 0xD800 && c1 <= 0xDBFF)
                    {
                        std::uint32_t c2;
                        if (! lit ("\\u") || ! hex4 (c2) || c2 < 0xDC00 || c2 > 0xDFFF) return fail ("bad surrogate pair");
                        c1 = 0x10000 + ((c1 - 0xD800) << 10) + (c2 - 0xDC00);
                    }
                    utf8 (o, c1); break;
                }
                default: return fail ("bad escape");
            }
        }
        return fail ("unterminated string");
    }
    bool value (Value& v)
    {
        if (++depth > 256) return fail ("nesting too deep");
        ws();
        if (i >= s.size()) return fail ("unexpected end");
        const char c = s[i];
        bool ok = true;
        if (c == '{')
        {
            v = Value::object(); ++i; ws();
            if (i < s.size() && s[i] == '}') { ++i; }
            else for (;;)
            {
                ws(); if (i >= s.size() || s[i] != '"') { ok = fail ("expected key"); break; }
                std::string k; if (! str (k)) { ok = false; break; }
                ws(); if (i >= s.size() || s[i] != ':') { ok = fail ("expected ':'"); break; }
                ++i; Value m; if (! value (m)) { ok = false; break; }
                v.set (std::move (k), std::move (m));
                ws(); if (i < s.size() && s[i] == ',') { ++i; continue; }
                if (i < s.size() && s[i] == '}') { ++i; break; }
                ok = fail ("expected ',' or '}'"); break;
            }
        }
        else if (c == '[')
        {
            v = Value::array(); ++i; ws();
            if (i < s.size() && s[i] == ']') { ++i; }
            else for (;;)
            {
                Value m; if (! value (m)) { ok = false; break; }
                v.push (std::move (m));
                ws(); if (i < s.size() && s[i] == ',') { ++i; continue; }
                if (i < s.size() && s[i] == ']') { ++i; break; }
                ok = fail ("expected ',' or ']'"); break;
            }
        }
        else if (c == '"') { std::string t; ok = str (t); v = Value (std::move (t)); }
        else if (lit ("true")) v = Value (true);
        else if (lit ("false")) v = Value (false);
        else if (lit ("null")) v = Value();
        else
        {
            const std::size_t start = i;
            while (i < s.size() && (std::isdigit ((unsigned char) s[i]) || s[i] == '-' || s[i] == '+' || s[i] == '.' || s[i] == 'e' || s[i] == 'E')) ++i;
            // Locale-independent parse (std::from_chars for double needs macOS 26; D-05 is macOS 13).
            double d = 0;
            std::istringstream in (std::string (s.substr (start, i - start)));
            in.imbue (std::locale::classic());
            in >> d;
            if (start == i || in.fail() || ! in.eof()) ok = fail ("bad number");
            else v = Value (d);
        }
        --depth;
        return ok;
    }
};

// Shortest of 15, 16 or 17 significant digits that round-trips: deterministic on every platform,
// locale-independent (canonical JSON is hashed).
std::string formatDouble (double d)
{
    for (int precision = 15; precision <= 17; ++precision)
    {
        std::ostringstream out;
        out.imbue (std::locale::classic());
        out << std::setprecision (precision) << d;
        std::istringstream back (out.str());
        back.imbue (std::locale::classic());
        double r = 0;
        back >> r;
        if (r == d || precision == 17) return out.str();
    }
    return {};
}

void writeString (std::string& o, const std::string& s)
{
    o += '"';
    for (unsigned char c : s)
    {
        switch (c)
        {
            case '"': o += "\\\""; break; case '\\': o += "\\\\"; break;
            case '\n': o += "\\n"; break; case '\r': o += "\\r"; break; case '\t': o += "\\t"; break;
            case '\b': o += "\\b"; break; case '\f': o += "\\f"; break;
            default:
                if (c < 0x20) { char b[8]; std::snprintf (b, sizeof b, "\\u%04x", c); o += b; }
                else o += (char) c;
        }
    }
    o += '"';
}

void writeValue (std::string& o, const Value& v, bool canonical)
{
    switch (v.type())
    {
        case Value::Type::null: o += "null"; break;
        case Value::Type::boolean: o += v.asBool() ? "true" : "false"; break;
        case Value::Type::number:
        {
            const double d = v.asNumber();
            if (! std::isfinite (d)) { o += "null"; break; }
            if (d == std::floor (d) && std::abs (d) < 9.0e15) { o += std::to_string ((long long) d); break; }
            o += formatDouble (d); break;
        }
        case Value::Type::string: writeString (o, v.asString()); break;
        case Value::Type::array:
        {
            o += '['; bool first = true;
            for (auto& m : v.items()) { if (! first) o += ','; first = false; writeValue (o, m, canonical); }
            o += ']'; break;
        }
        case Value::Type::object:
        {
            std::vector<const std::pair<std::string, Value>*> ms;
            for (auto& m : v.members()) ms.push_back (&m);
            if (canonical) std::sort (ms.begin(), ms.end(), [] (auto* a, auto* b) { return a->first < b->first; });
            o += '{'; bool first = true;
            for (auto* m : ms) { if (! first) o += ','; first = false; writeString (o, m->first); o += ':'; writeValue (o, m->second, canonical); }
            o += '}'; break;
        }
    }
}
} // namespace

std::optional<Value> parse (std::string_view text, ParseError* error)
{
    Parser p; p.s = text;
    Value v;
    bool ok = p.value (v);
    if (ok) { p.ws(); if (p.i != text.size()) ok = p.fail ("trailing characters"); }
    if (! ok) { if (error) { error->offset = p.i; error->message = p.err; } return std::nullopt; }
    return v;
}

std::string write (const Value& v, bool canonical) { std::string o; writeValue (o, v, canonical); return o; }

} // namespace sv::json

#include "sv/export/NamingTemplate.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>

namespace sv::exp {

const std::map<std::string, TemplateValue::Kind, std::less<>>& NamingTemplate::tokens()
{
    using K = TemplateValue::Kind;
    static const std::map<std::string, K, std::less<>> t {
        { "name", K::text }, { "original", K::text }, { "category", K::text }, { "section", K::text },
        { "folder", K::text }, { "key", K::text }, { "type", K::text }, { "pack", K::text },
        { "pack_short", K::text }, { "manufacturer", K::text }, { "version", K::text }, { "channels", K::text },
        { "n", K::integer }, { "global", K::integer }, { "count", K::integer }, { "root_midi", K::integer },
        { "tempo", K::decimal }, { "root", K::note },
    };
    return t;
}

namespace {
Error templateError (std::size_t pos, const std::string& what)
{
    return { errc::invalidTemplate, "position " + std::to_string (pos) + ": " + what };
}

bool isSeparator (char c) { return c == '_' || c == '-' || c == ' ' || c == '.'; }
} // namespace

Result<NamingTemplate> NamingTemplate::parse (std::string_view s)
{
    NamingTemplate t;
    t.src_ = std::string (s);
    if (s.empty()) return templateError (0, "empty template");
    std::string literal;
    auto flushLiteral = [&]
    {
        if (! literal.empty()) { Piece p; p.literal = literal; t.pieces_.push_back (std::move (p)); literal.clear(); }
    };
    std::size_t i = 0;
    while (i < s.size())
    {
        const char c = s[i];
        if (c == '{' && i + 1 < s.size() && s[i + 1] == '{') { literal += '{'; i += 2; continue; }
        if (c == '}' && i + 1 < s.size() && s[i + 1] == '}') { literal += '}'; i += 2; continue; }
        if (c == '}') return templateError (i, "unmatched '}' (write '}}' for a literal brace)");
        if (c == '/' || c == '\\') return templateError (i, "path separators are not allowed; folders come from the hierarchy");
        if (c != '{') { literal += c; ++i; continue; }

        const std::size_t open = i;
        const std::size_t close = s.find ('}', open + 1);
        if (close == std::string_view::npos) return templateError (open, "unclosed '{'");
        const std::string_view body = s.substr (open + 1, close - open - 1);
        if (body.find ('{') != std::string_view::npos) return templateError (open, "nested '{'");

        Field f;
        std::string_view rest = body;
        // default
        if (auto eq = rest.find ('='); eq != std::string_view::npos)
        {
            f.fallback = std::string (rest.substr (eq + 1));
            if (f.fallback->find_first_of ("/\\") != std::string::npos) return templateError (open, "path separator in a default value");
            rest = rest.substr (0, eq);
        }
        // filters
        std::vector<std::string_view> parts;
        {
            std::size_t start = 0;
            while (true)
            {
                auto bar = rest.find ('|', start);
                parts.push_back (rest.substr (start, bar == std::string_view::npos ? std::string_view::npos : bar - start));
                if (bar == std::string_view::npos) break;
                start = bar + 1;
            }
        }
        std::string_view head = parts[0];
        for (std::size_t k = 1; k < parts.size(); ++k)
        {
            if (parts[k] == "upper") f.filters.push_back (Filter::upper);
            else if (parts[k] == "lower") f.filters.push_back (Filter::lower);
            else if (parts[k] == "nospace") f.filters.push_back (Filter::nospace);
            else return templateError (open, "unknown filter '" + std::string (parts[k]) + "'");
        }
        std::string_view format;
        if (auto colon = head.find (':'); colon != std::string_view::npos)
        {
            format = head.substr (colon + 1);
            head = head.substr (0, colon);
        }
        f.token = std::string (head);
        auto known = tokens().find (head);
        if (known == tokens().end()) return templateError (open, "unknown token '" + f.token + "'");
        f.kind = known->second;
        if (! format.empty())
        {
            auto allDigits = [] (std::string_view d) { return ! d.empty() && std::all_of (d.begin(), d.end(), [] (char ch) { return ch >= '0' && ch <= '9'; }); };
            if (f.kind == TemplateValue::Kind::integer && allDigits (format) && format.size() <= 2)
                f.width = std::atoi (std::string (format).c_str());
            else if (f.kind == TemplateValue::Kind::decimal && format.size() >= 2 && format[0] == '.' && allDigits (format.substr (1)) && format.size() <= 2)
                f.decimals = format[1] - '0';
            else
                return templateError (open, "format '" + std::string (format) + "' does not apply to token '" + f.token + "'");
        }
        flushLiteral();
        Piece p;
        p.isField = true;
        p.field = std::move (f);
        t.pieces_.push_back (std::move (p));
        i = close + 1;
    }
    flushLiteral();
    return t;
}

std::string noteName (int midi, sv::NoteNaming naming, Accidental acc)
{
    static const char* hash[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    static const char* sharpS[] = { "C", "Cs", "D", "Ds", "E", "F", "Fs", "G", "Gs", "A", "As", "B" };
    static const char* flat[] = { "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B" };
    if (midi < 0 || midi > 127) return {};
    const char* const* names = acc == Accidental::sharpS ? sharpS : acc == Accidental::flat ? flat : hash;
    const int octave = midi / 12 - (naming == sv::NoteNaming::c3IsMiddleC ? 2 : 1);
    return std::string (names[midi % 12]) + std::to_string (octave);
}

std::string formatDecimal (double v, int decimals)
{
    if (! std::isfinite (v)) return {};
    int d = decimals;
    if (d < 0)
    {
        const double whole = std::round (v);
        d = std::fabs (v - whole) < 1e-9 ? 0 : 2;
    }
    long long scale = 1;
    for (int k = 0; k < d; ++k) scale *= 10;
    const long long scaled = std::llround (v * (double) scale);
    const bool negative = scaled < 0;
    const unsigned long long mag = (unsigned long long) (negative ? -scaled : scaled);
    std::string out = (negative ? "-" : "") + std::to_string (mag / (unsigned long long) scale);
    if (d > 0)
    {
        std::string frac = std::to_string (mag % (unsigned long long) scale);
        frac.insert (0, (std::size_t) d - frac.size(), '0');
        if (decimals < 0) while (! frac.empty() && frac.back() == '0') frac.pop_back();
        if (! frac.empty()) out += "." + frac;
    }
    return out;
}

RenderedName NamingTemplate::render (const TemplateValues& values, const TemplateOptions& options) const
{
    RenderedName r;
    std::string out;
    std::vector<std::size_t> emptyAt;
    for (const auto& p : pieces_)
    {
        if (! p.isField) { out += p.literal; continue; }
        const Field& f = p.field;
        std::string text;
        auto it = values.find (f.token);
        const bool present = it != values.end() && it->second.kind != TemplateValue::Kind::none
                             && ! (it->second.kind == TemplateValue::Kind::text && it->second.text.empty());
        if (present)
        {
            const TemplateValue& v = it->second;
            switch (v.kind)
            {
                case TemplateValue::Kind::text: text = v.text; break;
                case TemplateValue::Kind::integer:
                {
                    text = std::to_string (v.integer < 0 ? -v.integer : v.integer);
                    if (f.width > 0 && (int) text.size() < f.width) text.insert (0, (std::size_t) f.width - text.size(), '0');
                    if (v.integer < 0) text.insert (0, "-");
                    break;
                }
                case TemplateValue::Kind::decimal: text = formatDecimal (v.decimal, f.decimals); break;
                case TemplateValue::Kind::note: text = noteName (v.midi, options.noteNaming, options.accidental); break;
                case TemplateValue::Kind::none: break;
            }
        }
        else if (f.fallback)
            text = *f.fallback;
        else
            r.missing.push_back (f.token);

        for (auto filter : f.filters)
            for (auto& ch : text)
            {
                if (filter == Filter::upper) ch = (char) std::toupper ((unsigned char) ch);
                else if (filter == Filter::lower) ch = (char) std::tolower ((unsigned char) ch);
                else if (filter == Filter::nospace && ch == ' ') ch = '_';
            }
        if (text.empty()) emptyAt.push_back (out.size());
        out += text;
    }
    // One separator next to an empty value is dropped, so "{category}_{name}" without a category gives
    // "name". Right to left keeps earlier positions valid.
    for (auto it = emptyAt.rbegin(); it != emptyAt.rend(); ++it)
    {
        const std::size_t p = *it;
        const bool leftSep = p > 0 && p <= out.size() && isSeparator (out[p - 1]);
        const bool rightSep = p < out.size() && isSeparator (out[p]);
        if (leftSep && rightSep) out.erase (p, 1);
        else if (p == 0 && rightSep) out.erase (0, 1);
        else if (p == out.size() && leftSep) out.erase (p - 1, 1);
    }
    r.text = std::move (out);
    return r;
}

} // namespace sv::exp

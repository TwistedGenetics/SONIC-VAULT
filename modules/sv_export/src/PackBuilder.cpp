// The pack builder's model (PackBuilder.h): pack details, naming-template editing, pitched variations.
#include "sv/export/PackBuilder.h"

#include "sv/core/Json.h"
#include "sv/export/Unicode.h"

#include <algorithm>
#include <cstdlib>
#include <map>
#include <set>

namespace sv::exp {

namespace {

bool hasControlCharacter (const std::string& s, bool allowNewlines)
{
    for (unsigned char c : s)
        if (c == 0x7F || (c < 0x20 && ! (allowNewlines && (c == '\n' || c == '\t')))) return true;
    return false;
}

std::size_t chars (const std::string& s) { return unicode::decode (s).size(); }

/** One to three groups of digits separated by dots, each at most nine digits: "1", "1.0", "1.0.12". */
bool isVersionText (const std::string& s)
{
    int groups = 1, digits = 0;
    for (char c : s)
    {
        if (c >= '0' && c <= '9') { if (++digits > 9) return false; }
        else if (c == '.') { if (digits == 0 || ++groups > 3) return false; digits = 0; }
        else return false;
    }
    return digits > 0;
}

} // namespace

bool hasErrors (const std::vector<DetailIssue>& issues)
{
    return std::any_of (issues.begin(), issues.end(), [] (const DetailIssue& i) { return i.severity == DetailIssue::Severity::error; });
}

std::vector<DetailIssue> checkPackDetails (const PackDetails& d, const NameRules& rules)
{
    using S = DetailIssue::Severity;
    std::vector<DetailIssue> out;
    struct Field { const char* id; const std::string* text; std::size_t limit; bool lines; };
    const Field fields[] = {
        { "name", &d.pack.name, packNameMaxChars, false },
        { "short_name", &d.pack.shortName, packShortNameMaxChars, false },
        { "manufacturer", &d.pack.manufacturer, packNameMaxChars, false },
        { "version", &d.pack.version, 32, false },
        { "description", &d.pack.description, packDescriptionMaxChars, true },
        { "genre", &d.pack.genre, packNameMaxChars, false },
        { "file_template", &d.fileTemplate, 400, false },
    };
    for (const auto& f : fields)
    {
        bool valid = true;
        (void) unicode::decode (*f.text, &valid);
        if (! valid) { out.push_back ({ S::error, f.id, "not-utf8", std::string (f.id) + " is not valid UTF-8 text" }); continue; }
        if (hasControlCharacter (*f.text, f.lines))
            out.push_back ({ S::error, f.id, "control-character", std::string (f.id) + " holds a control character" });
        if (chars (*f.text) > f.limit)
            out.push_back ({ S::error, f.id, "too-long", std::string (f.id) + " is longer than " + std::to_string (f.limit) + " characters" });
    }
    if (d.pack.name.empty())
        out.push_back ({ S::warning, "name", "name-empty", "no pack name: the export uses the project's name" });
    if (! d.pack.version.empty() && ! isVersionText (d.pack.version))
        out.push_back ({ S::error, "version", "version-format", "the version is one to three numbers separated by dots, for example 1.0.2" });
    if (! d.pack.shortName.empty())
    {
        const auto clean = sanitiseComponent (d.pack.shortName, rules);
        if (clean.text != d.pack.shortName)
            out.push_back ({ S::warning, "short_name", "short-name-changed",
                             "the target writes the short name as '" + clean.text + "' in file names" });
    }
    if (auto t = NamingTemplate::parse (d.fileTemplate); ! t)
        out.push_back ({ S::error, "file_template", "template-invalid", t.error().message });
    return out;
}

std::string packDetailsToJson (const PackDetails& d)
{
    auto pack = json::Value::object();
    pack.set ("name", d.pack.name);
    pack.set ("short_name", d.pack.shortName);
    pack.set ("manufacturer", d.pack.manufacturer);
    pack.set ("version", d.pack.version);
    pack.set ("description", d.pack.description);
    pack.set ("genre", d.pack.genre);
    auto root = json::Value::object();
    root.set ("format", packDetailsVersion);
    root.set ("pack", std::move (pack));
    root.set ("file_template", d.fileTemplate);
    return json::write (root, true);
}

Result<PackDetails> packDetailsFromJson (std::string_view text)
{
    json::ParseError pe;
    const auto v = json::parse (text, &pe);
    if (! v) return fail (errc::invalidArgument, "pack details: not JSON (offset " + std::to_string (pe.offset) + ": " + pe.message + ")");
    if (! v->isObject()) return fail (errc::invalidArgument, "pack details: not an object");
    if ((*v)["format"].asString() != packDetailsVersion)
        return fail (errc::invalidArgument, std::string ("pack details: format is not ") + packDetailsVersion);
    const auto& pack = (*v)["pack"];
    if (! pack.isObject()) return fail (errc::invalidArgument, "pack details: 'pack' is missing or not an object");
    PackDetails d;
    struct Member { const char* key; std::string* into; };
    const Member members[] = { { "name", &d.pack.name }, { "short_name", &d.pack.shortName }, { "manufacturer", &d.pack.manufacturer },
                               { "version", &d.pack.version }, { "description", &d.pack.description }, { "genre", &d.pack.genre } };
    for (const auto& m : members)
    {
        if (! pack[m.key].isString()) return fail (errc::invalidArgument, std::string ("pack details: pack.") + m.key + " is missing or not text");
        *m.into = pack[m.key].asString();
    }
    if (! (*v)["file_template"].isString()) return fail (errc::invalidArgument, "pack details: file_template is missing or not text");
    d.fileTemplate = (*v)["file_template"].asString();
    return d;
}

ExportSettings withPackDetails (ExportSettings base, const PackDetails& d)
{
    base.pack = d.pack;
    base.fileTemplate = d.fileTemplate;
    return base;
}

// ---- naming-template editing --------------------------------------------------------------------------------

const std::vector<TokenInfo>& templateTokens()
{
    using K = TemplateValue::Kind;
    static const std::vector<TokenInfo> t {
        { "name", K::text, "the sample's name", "{name}" },
        { "original", K::text, "the source file's name, without its extension", "{original}" },
        { "pack", K::text, "the pack's name", "{pack}" },
        { "pack_short", K::text, "the pack's short name", "{pack_short|upper}" },
        { "manufacturer", K::text, "the manufacturer", "{manufacturer}" },
        { "version", K::text, "the pack's version", "{version}" },
        { "section", K::text, "the top folder of the pack the sample is in", "{section}" },
        { "folder", K::text, "the folder the sample is in", "{folder}" },
        { "category", K::text, "the sample's category", "{category=Other}" },
        { "type", K::text, "one-shot or loop", "{type}" },
        { "key", K::text, "the musical key", "{key}" },
        { "root", K::note, "the root note, as a note name", "{root}" },
        { "root_midi", K::integer, "the root note, as a MIDI number", "{root_midi:03}" },
        { "tempo", K::decimal, "the tempo in BPM", "{tempo}" },
        { "channels", K::text, "mono or stereo, as written", "{channels}" },
        { "n", K::integer, "the sample's number in its folder, from 1", "{n:03}" },
        { "global", K::integer, "the sample's number in the pack, from 1", "{global:03}" },
        { "count", K::integer, "how many samples its folder holds", "{count}" },
    };
    return t;
}

Result<std::vector<PreviewName>> previewNames (std::string_view templateText, const std::vector<PreviewItem>& items,
                                               const NameRules& rules, const TemplateOptions& options)
{
    auto t = NamingTemplate::parse (templateText);
    if (! t) return t.error();
    std::vector<PreviewName> out;
    out.reserve (items.size());
    std::map<std::string, std::size_t> seen;
    std::vector<std::string> keys;
    for (const auto& item : items)
    {
        PreviewName n;
        auto r = t->render (item.values, options);
        n.rendered = std::move (r.text);
        n.missing = std::move (r.missing);
        auto clean = sanitiseComponent (n.rendered, rules);
        n.notes = std::move (clean.notes);
        n.fileName = fitComponent (clean.text, {}, item.extension, rules, &n.fits);
        keys.push_back (collisionKey (n.fileName, rules));
        ++seen[keys.back()];
        out.push_back (std::move (n));
    }
    for (std::size_t i = 0; i < out.size(); ++i) out[i].clashes = seen[keys[i]] - 1;
    return out;
}

// ---- pitched variations -------------------------------------------------------------------------------------

Result<std::vector<Variation>> planVariations (std::string_view sourceName, const VariationSpec& s, const TemplateOptions& options)
{
    auto inMidi = [] (int n) { return n >= 0 && n <= 127; };
    if (! inMidi (s.sourceRootMidi)) return fail (errc::invalidArgument, "the source's root note is outside 0..127");
    std::set<int> notes;
    switch (s.steps)
    {
        case VariationSpec::Steps::chromatic:
        case VariationSpec::Steps::scale:
        {
            if (! inMidi (s.lowMidi) || ! inMidi (s.highMidi)) return fail (errc::invalidArgument, "the range is outside 0..127");
            if (s.lowMidi > s.highMidi) return fail (errc::invalidArgument, "the range's lowest note is above its highest");
            std::set<int> classes;
            if (s.steps == VariationSpec::Steps::scale)
            {
                for (int pc : s.pitchClasses)
                {
                    if (pc < 0 || pc > 11) return fail (errc::invalidArgument, "a pitch class is outside 0..11");
                    classes.insert (pc);
                }
                if (classes.empty()) return fail (errc::invalidArgument, "a scale needs at least one note");
            }
            for (int n = s.lowMidi; n <= s.highMidi; ++n)
                if (classes.empty() || classes.count (n % 12)) notes.insert (n);
            break;
        }
        case VariationSpec::Steps::pick:
            if (s.notes.empty()) return fail (errc::invalidArgument, "no notes were picked");
            for (int n : s.notes)
            {
                if (! inMidi (n)) return fail (errc::invalidArgument, "a picked note is outside 0..127");
                notes.insert (n);
            }
            break;
    }
    if (! s.includeSource) notes.erase (s.sourceRootMidi);
    if (notes.empty()) return fail (errc::invalidArgument, "nothing to make: no note is left");
    if (notes.size() > variationMaxCount)
        return fail (errc::invalidArgument, "more than " + std::to_string (variationMaxCount) + " variations");
    for (int n : notes)
        if (std::abs (n - s.sourceRootMidi) > variationMaxSemitones)
            return fail (errc::invalidArgument, noteName (n, options.noteNaming, options.accidental) + " is more than "
                                                + std::to_string (variationMaxSemitones) + " semitones from the source");
    auto t = NamingTemplate::parse (s.nameTemplate);
    if (! t) return t.error();

    std::vector<Variation> out;
    std::set<std::string> names;
    std::int64_t index = 0;
    for (int n : notes)
    {
        TemplateValues v;
        v["name"] = TemplateValue::ofText (std::string (sourceName));
        v["root"] = TemplateValue::ofNote (n);
        v["root_midi"] = TemplateValue::ofInteger (n);
        v["n"] = TemplateValue::ofInteger (++index);
        v["count"] = TemplateValue::ofInteger ((std::int64_t) notes.size());
        const auto r = t->render (v, options);
        if (! r.missing.empty())
            return fail (errc::invalidTemplate, "a variation's name can use {name}, {root}, {root_midi}, {n} and {count}; not {" + r.missing.front() + "}");
        if (r.text.empty()) return fail (errc::invalidTemplate, "the name template gives an empty name");
        if (! names.insert (r.text).second)
            return fail (errc::nameCollision, "two variations would be named '" + r.text + "': add {root} or {n} to the name");
        out.push_back ({ n, n - s.sourceRootMidi, r.text });
    }
    return out;
}

} // namespace sv::exp

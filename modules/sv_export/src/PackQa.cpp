#include "sv/export/PackQa.h"
#include "sv/export/Profiles.h"
#include "sv/export/Unicode.h"

#include "sv/contracts/PcmAccess.h"
#include "sv/contracts/Render.h"
#include "sv/core/Hash.h"
#include "sv/core/Json.h"
#include "sv/core/Util.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>

namespace sv::exp {

namespace fs = std::filesystem;
using Sev = QaFinding::Severity;

const char* qaCheckName (QaCheck c)
{
    switch (c)
    {
        case QaCheck::nameCollision: return "name_collision";
        case QaCheck::nameInvalid: return "name_invalid";
        case QaCheck::nameTooLong: return "name_too_long";
        case QaCheck::pathTooLong: return "path_too_long";
        case QaCheck::missingSource: return "missing_source";
        case QaCheck::sourceChanged: return "source_changed";
        case QaCheck::formatNotAccepted: return "format_not_accepted";
        case QaCheck::duplicateContent: return "duplicate_content";
        case QaCheck::missingFile: return "missing_file";
        case QaCheck::changedFile: return "changed_file";
        case QaCheck::unlistedFile: return "unlisted_file";
        case QaCheck::unreadableFile: return "unreadable_file";
        case QaCheck::mixedSampleRates: return "mixed_sample_rates";
        case QaCheck::missingTempo: return "missing_tempo";
        case QaCheck::missingRootNote: return "missing_root_note";
        case QaCheck::notMeasured: return "not_measured";
        case QaCheck::clipping: return "clipping";
        case QaCheck::truePeakOver: return "true_peak_over";
        case QaCheck::dcOffset: return "dc_offset";
        case QaCheck::leadingSilence: return "leading_silence";
        case QaCheck::loudnessSpread: return "loudness_spread";
    }
    return "?";
}

std::size_t QaReport::count (QaCheck c) const
{
    return (std::size_t) std::count_if (findings.begin(), findings.end(), [c] (const QaFinding& f) { return f.check == c; });
}

bool QaReport::hasErrors() const
{
    return std::any_of (findings.begin(), findings.end(), [] (const QaFinding& f) { return f.severity == Sev::error; });
}

QaTarget qaTargetForFs (TargetFs f) { return { targetFsName (f), NameRules::forFs (f), {} }; }

Result<QaTarget> qaTargetFromProfile (std::string_view text)
{
    ProfileInfo info;
    auto settings = settingsFromProfile (text, {}, &info);
    if (! settings) return settings.error();
    auto doc = json::parse (text);
    if (! doc) return fail (errc::invalidProfile, "not JSON");
    QaTarget t;
    t.name = info.id + " " + info.version + " (" + info.status + ")";
    t.rules = settings->rules;
    const auto& facts = (*doc)["facts"];
    auto verified = [&] (const char* key) { return facts[key]["status"].asString() == "verified"; };
    for (const auto& v : facts["audio.containers"]["value"].items())
        if (v.isString()) t.formats.containers.allowed.push_back (toLower (v.asString()));
    t.formats.containers.verified = verified ("audio.containers");
    for (const auto& v : facts["audio.sample_rates"]["value"].items())
        if (v.isNumber()) t.formats.sampleRates.allowed.push_back (v.asNumber());
    t.formats.sampleRates.verified = verified ("audio.sample_rates");
    for (const auto& v : facts["audio.bit_depths"]["value"].items())
        if (v.isNumber()) t.formats.bitDepths.allowed.push_back ((int) v.asNumber());
    t.formats.bitDepths.verified = verified ("audio.bit_depths");
    for (const auto& v : facts["audio.channels"]["value"].items())
        if (v.isNumber()) t.formats.channels.allowed.push_back ((int) v.asNumber());
    t.formats.channels.verified = verified ("audio.channels");
    if (facts["audio.uniform_sample_rate"]["value"].isBool())
    {
        t.formats.uniformSampleRate = facts["audio.uniform_sample_rate"]["value"].asBool();
        t.formats.uniformSampleRateVerified = verified ("audio.uniform_sample_rate");
    }
    if (facts["audio.max_length_seconds"]["value"].isNumber())
    {
        t.formats.maxSeconds = facts["audio.max_length_seconds"]["value"].asNumber();
        t.formats.maxSecondsVerified = verified ("audio.max_length_seconds");
    }
    return t;
}

namespace {

std::vector<std::string> components (const std::string& path)
{
    std::vector<std::string> out;
    for (auto& c : sv::split (path, '/')) if (! c.empty()) out.push_back (c);
    return out;
}

std::string joinFirst (const std::vector<std::string>& parts, std::size_t n, char sep = '/')
{
    std::string s;
    for (std::size_t i = 0; i < n; ++i) { if (i) s += sep; s += parts[i]; }
    return s;
}

std::string limitText (std::size_t bytes, std::size_t units, std::size_t chars, bool charsIncludeExt)
{
    std::vector<std::string> parts;
    if (bytes) parts.push_back (std::to_string (bytes) + " UTF-8 bytes");
    if (units) parts.push_back (std::to_string (units) + " UTF-16 units");
    if (chars) parts.push_back (std::to_string (chars) + " characters" + (charsIncludeExt ? "" : " before the extension"));
    std::string s;
    for (std::size_t i = 0; i < parts.size(); ++i) { if (i) s += ", "; s += parts[i]; }
    return s;
}

/** Name checks of a set of paths (files and folders, '/'-separated, first component the pack folder). */
void checkNames (const std::vector<std::string>& paths, const QaTarget& t, std::vector<QaFinding>& out)
{
    const auto& r = t.rules;
    // A leading dot is valid on every file system; the planner removes it only because macOS hides such
    // files. Here a dot file is not "invalid"; in a written pack it is reported as an unlisted file.
    NameRules validity = r;
    validity.noLeadingDot = false;
    // Every distinct path and every folder above it.
    std::set<std::string> all;
    for (const auto& p : paths)
    {
        const auto parts = components (p);
        for (std::size_t n = 1; n <= parts.size(); ++n) all.insert (joinFirst (parts, n));
    }
    // Collisions: group by the key path; report each group once, at the shallowest level that collides.
    std::map<std::string, std::set<std::string>> byKey;
    std::map<std::string, std::string> keyOf;
    for (const auto& p : all)
    {
        const auto parts = components (p);
        std::string key;
        for (std::size_t i = 0; i < parts.size(); ++i) { if (i) key += '/'; key += collisionKey (parts[i], r); }
        byKey[key].insert (p);
        keyOf[p] = key;
    }
    std::set<std::string> collidingKeys;
    for (const auto& [key, group] : byKey)   // std::map: parents sort before their children
    {
        if (group.size() < 2) continue;
        bool parentCollides = false;
        for (auto pos = key.rfind ('/'); pos != std::string::npos; pos = pos == 0 ? std::string::npos : key.rfind ('/', pos - 1))
            if (collidingKeys.count (key.substr (0, pos))) { parentCollides = true; break; }
        collidingKeys.insert (key);
        if (parentCollides) continue;
        std::vector<std::string> names (group.begin(), group.end());
        QaFinding f { QaCheck::nameCollision, Sev::error, t.name, names.front(), { names.begin() + 1, names.end() },
                      std::to_string (names.size()) + " names are one name on " + t.name + " (" + (r.caseInsensitive ? "case-insensitive, " : "")
                      + "Unicode-normalised comparison); one would overwrite or hide the other" };
        out.push_back (std::move (f));
    }
    // Each name, each path.
    for (const auto& p : all)
    {
        const auto parts = components (p);
        const auto& name = parts.back();
        const auto clean = sanitiseComponent (name, validity);
        if (clean.text != name)
        {
            std::string why;
            for (const auto& n : clean.notes) { if (! why.empty()) why += "; "; why += n; }
            if (why.empty()) why = "not in the target's normal form";
            out.push_back ({ QaCheck::nameInvalid, Sev::error, t.name, p, {},
                             "'" + name + "' is not a valid name on " + t.name + ": " + why + " (it would be written as '" + clean.text + "')" });
        }
        if (! componentFits (name, r))
            out.push_back ({ QaCheck::nameTooLong, Sev::error, t.name, p, {},
                             "'" + name + "' is longer than " + t.name + " allows (" + limitText (r.maxNameUtf8Bytes, r.maxNameUtf16Units, r.maxNameChars, r.charLimitIncludesExtension) + ")" });
        if (r.maxPathUtf16Units && pathUtf16Units (p) > r.maxPathUtf16Units)
        {
            // Report the path once, at the shallowest component that crosses the limit.
            const bool parentOver = parts.size() > 1 && pathUtf16Units (joinFirst (parts, parts.size() - 1)) > r.maxPathUtf16Units;
            if (! parentOver)
                out.push_back ({ QaCheck::pathTooLong, Sev::error, t.name, p, {},
                                 "the path is " + std::to_string (pathUtf16Units (p)) + " UTF-16 units; " + t.name + " allows "
                                 + std::to_string (r.maxPathUtf16Units) + " (everything below it is too long as well)" });
        }
    }
}

struct AudioFormat
{
    std::string container;   // lower case, no dot
    double sampleRate = 0;
    int bitDepth = 0;
    bool isFloat = false;
    int channels = 0;
    double seconds = -1;     // < 0: unknown
};

std::string trimNumber (double v)
{
    return std::fabs (v - std::round (v)) < 1e-9 ? std::to_string ((long long) std::llround (v)) : std::to_string (v);
}

/** A measured value for a reason: fixed decimals, no trailing noise ("-0.40", "0.0123"). */
std::string measuredText (double v, int decimals)
{
    char buf[48];
    std::snprintf (buf, sizeof buf, "%.*f", decimals, v);
    return buf;
}

/** Second part (F-21): metadata and Phase 1 content checks over the items a plan writes. */
struct WrittenItem
{
    const PlannedItem* item;
    std::string where;
    double outputRate;
};

void checkMetadataAndContent (const std::string& root, const std::vector<WrittenItem>& written, const std::vector<QaTarget>& targets,
                              const QaOptions& o, QaReport& rep)
{
    // Mixed sample rates, as written (F-21 "mixed rates"). Review 02: a warning, unless a target's format
    // needs one rate per pack and that fact is verified; then an error for that target.
    std::map<double, std::size_t> rates;
    for (const auto& w : written) ++rates[w.outputRate];
    if (rates.size() > 1)
    {
        std::string list;
        for (const auto& [rate, n] : rates) list += (list.empty() ? "" : ", ") + trimNumber (rate) + " Hz (" + std::to_string (n) + ")";
        const std::string what = "the pack's files are written at " + std::to_string (rates.size()) + " sample rates: " + list;
        bool byTarget = false;
        for (const auto& t : targets)
        {
            if (! t.formats.uniformSampleRate) continue;
            byTarget = true;
            rep.findings.push_back ({ QaCheck::mixedSampleRates, t.formats.uniformSampleRateVerified ? Sev::error : Sev::warning, t.name, root, {},
                                      what + "; " + t.name + " needs one sample rate per pack"
                                      + (t.formats.uniformSampleRateVerified ? std::string() : " (a fact still to verify)")
                                      + "; a conversion target writes them at one" });
        }
        if (! byTarget)
            rep.findings.push_back ({ QaCheck::mixedSampleRates, Sev::warning, {}, root, {}, what + "; a conversion target writes them at one" });
    }
    for (const auto& w : written)
    {
        const auto& i = w.item->info;
        if (i.type && toLower (*i.type) == "loop" && ! i.tempo)
            rep.findings.push_back ({ QaCheck::missingTempo, Sev::warning, {}, w.where, {}, "'" + i.name + "' is a loop without a tempo" });
        if (o.requireRootNotes && ! i.rootMidi)
            rep.findings.push_back ({ QaCheck::missingRootNote, Sev::warning, {}, w.where, {}, "'" + i.name + "' has no root note" });
    }
    if (! o.contentChecks) return;

    // Content, from the catalogue's Phase 1 measurements. Unset thresholds: the check does not run.
    if (! o.truePeakMaxDbtp) rep.notRun.push_back ("true_peak_over: no limit was set");
    if (! o.dcOffsetMax) rep.notRun.push_back ("dc_offset: no limit was set");
    if (! o.leadSilenceMaxMs) rep.notRun.push_back ("leading_silence: no limit was set");
    if (! o.loudnessSpreadMaxLu) rep.notRun.push_back ("loudness_spread: no limit was set");
    std::vector<std::pair<double, std::string>> loudness;   // (loudness_max_momentary, path)
    for (const auto& w : written)
    {
        const auto& i = w.item->info;
        if (w.item->method != PlannedItem::Method::copy)
        {
            rep.findings.push_back ({ QaCheck::notMeasured, Sev::error, {}, w.where, {},
                                      "'" + i.name + "' is rendered: Phase 1 measured its source, not this output, so the content checks cannot judge it" });
            continue;
        }
        const SourceMeasurements none;
        const auto& m = i.measured ? *i.measured : none;
        std::vector<std::string> missing;
        if (! m.clippedSamples) missing.push_back ("clipped_samples");
        if (o.truePeakMaxDbtp && ! m.truePeakDbtp) missing.push_back ("true_peak_dbtp");
        if (o.dcOffsetMax && ! m.dcOffset) missing.push_back ("dc_offset");
        if (o.leadSilenceMaxMs && ! m.leadSilenceMs) missing.push_back ("lead_silence_ms");
        if (o.loudnessSpreadMaxLu && ! m.loudnessMaxMomentary) missing.push_back ("loudness_max_momentary");
        if (! missing.empty())
        {
            std::string list;
            for (const auto& x : missing) list += (list.empty() ? "" : ", ") + x;
            rep.findings.push_back ({ QaCheck::notMeasured, Sev::error, {}, w.where, {},
                                      "the catalogue has no " + list + " for '" + i.name + "' (analyse it first); those checks cannot pass it" });
        }
        if (m.clippedSamples && *m.clippedSamples > 0)
            rep.findings.push_back ({ QaCheck::clipping, Sev::warning, {}, w.where, {},
                                      "Phase 1 counted " + std::to_string (*m.clippedSamples) + " clipped run(s) at or above full scale in '" + i.name + "'" });
        if (o.truePeakMaxDbtp && m.truePeakDbtp && *m.truePeakDbtp > *o.truePeakMaxDbtp)
            rep.findings.push_back ({ QaCheck::truePeakOver, Sev::warning, {}, w.where, {},
                                      "true peak " + measuredText (*m.truePeakDbtp, 2) + " dBTP is above the limit of " + measuredText (*o.truePeakMaxDbtp, 2) + " dBTP" });
        if (o.dcOffsetMax && m.dcOffset && std::fabs (*m.dcOffset) > *o.dcOffsetMax)
            rep.findings.push_back ({ QaCheck::dcOffset, Sev::warning, {}, w.where, {},
                                      "DC offset " + measuredText (*m.dcOffset, 4) + " is above the limit of " + measuredText (*o.dcOffsetMax, 4) });
        if (o.leadSilenceMaxMs && m.leadSilenceMs && *m.leadSilenceMs > *o.leadSilenceMaxMs)
            rep.findings.push_back ({ QaCheck::leadingSilence, Sev::warning, {}, w.where, {},
                                      measuredText (*m.leadSilenceMs, 1) + " ms of leading silence is longer than the limit of " + measuredText (*o.leadSilenceMaxMs, 1) + " ms" });
        if (o.loudnessSpreadMaxLu && m.loudnessMaxMomentary) loudness.emplace_back (*m.loudnessMaxMomentary, w.where);
    }
    if (o.loudnessSpreadMaxLu && loudness.size() >= 2)
    {
        const auto [lo, hi] = std::minmax_element (loudness.begin(), loudness.end());
        const double spread = hi->first - lo->first;
        if (spread > *o.loudnessSpreadMaxLu)
            rep.findings.push_back ({ QaCheck::loudnessSpread, Sev::warning, {}, hi->second, { lo->second },
                                      "the loudest item (" + measuredText (hi->first, 1) + " LUFS, momentary maximum) and the quietest ("
                                      + measuredText (lo->first, 1) + ") differ by " + measuredText (spread, 1) + " LU, more than the limit of "
                                      + measuredText (*o.loudnessSpreadMaxLu, 1) + " LU" });
    }
}

void checkFormat (const AudioFormat& a, const std::string& path, const QaTarget& t, std::vector<QaFinding>& out)
{
    const auto& L = t.formats;
    auto add = [&] (bool verified, const std::string& what)
    {
        out.push_back ({ QaCheck::formatNotAccepted, verified ? Sev::error : Sev::warning, t.name, path, {},
                         what + (verified ? "" : " (the profile's fact is still to verify against the vendor's documentation)") });
    };
    if (L.containers.known() && ! a.container.empty()
        && std::find (L.containers.allowed.begin(), L.containers.allowed.end(), a.container) == L.containers.allowed.end())
        add (L.containers.verified, a.container + " is not among the containers " + t.name + " lists");
    if (L.sampleRates.known() && a.sampleRate > 0
        && std::none_of (L.sampleRates.allowed.begin(), L.sampleRates.allowed.end(), [&] (double r) { return std::fabs (r - a.sampleRate) < 0.5; }))
        add (L.sampleRates.verified, trimNumber (a.sampleRate) + " Hz is not among the sample rates " + t.name + " lists");
    if (L.bitDepths.known() && a.bitDepth > 0)
    {
        if (a.isFloat && ! L.floatAllowed)
            add (L.bitDepths.verified, "32-bit float is not among the bit depths " + t.name + " lists");
        else if (! a.isFloat && std::find (L.bitDepths.allowed.begin(), L.bitDepths.allowed.end(), a.bitDepth) == L.bitDepths.allowed.end())
            add (L.bitDepths.verified, std::to_string (a.bitDepth) + "-bit is not among the bit depths " + t.name + " lists");
    }
    if (L.channels.known() && a.channels > 0
        && std::find (L.channels.allowed.begin(), L.channels.allowed.end(), a.channels) == L.channels.allowed.end())
        add (L.channels.verified, std::to_string (a.channels) + " channel" + (a.channels == 1 ? "" : "s") + " is not among the channel counts " + t.name + " lists");
    if (L.maxSeconds && a.seconds > *L.maxSeconds)
        add (L.maxSecondsVerified, trimNumber (a.seconds) + " s is longer than the " + trimNumber (*L.maxSeconds) + " s " + t.name + " lists");
}

/** Groups of identical content: report each group once, first path as the finding's path. */
void reportDuplicates (const std::map<std::string, std::vector<std::string>>& byContent, const std::string& what, std::vector<QaFinding>& out)
{
    for (const auto& [content, paths] : byContent)
    {
        if (paths.size() < 2) continue;
        out.push_back ({ QaCheck::duplicateContent, Sev::warning, {}, paths.front(), { paths.begin() + 1, paths.end() },
                         std::to_string (paths.size()) + " files in the pack have the same " + what + "; keep one unless the copies are meant" });
    }
}

std::string lowerExt (const std::string& name)
{
    const auto dot = name.rfind ('.');
    return dot == std::string::npos || dot == 0 ? std::string() : toLower (name.substr (dot + 1));
}

bool isAudioExtension (const std::string& ext)
{
    static const std::set<std::string> audio { "wav", "wave", "aif", "aiff", "aifc", "flac", "mp3", "ogg", "m4a", "caf", "w64", "rf64" };
    return audio.count (ext) > 0;
}

/** Format of a WAV from its own header (RIFF chunks walked; nothing else trusted). */
Result<AudioFormat> wavFormat (const std::string& head, std::uint64_t fileSize)
{
    auto u16 = [&] (std::size_t at) { return (unsigned) (unsigned char) head[at] | ((unsigned) (unsigned char) head[at + 1] << 8); };
    auto u32 = [&] (std::size_t at) { return (std::uint32_t) u16 (at) | ((std::uint32_t) u16 (at + 2) << 16); };
    if (head.size() < 12 || head.compare (0, 4, "RIFF") != 0 || head.compare (8, 4, "WAVE") != 0)
        return fail (errc::ioError, "not a RIFF/WAVE file");
    AudioFormat a;
    a.container = "wav";
    std::size_t pos = 12;
    bool haveFmt = false;
    unsigned blockAlign = 0;
    while (pos + 8 <= head.size())
    {
        const auto id = head.substr (pos, 4);
        const auto size = u32 (pos + 4);
        if (id == "fmt ")
        {
            if (size < 16 || pos + 8 + 16 > head.size()) return fail (errc::ioError, "fmt chunk too short");
            unsigned tag = u16 (pos + 8);
            a.channels = (int) u16 (pos + 10);
            a.sampleRate = u32 (pos + 12);
            blockAlign = u16 (pos + 20);
            a.bitDepth = (int) u16 (pos + 22);
            if (tag == 0xFFFE && size >= 40 && pos + 8 + 26 <= head.size()) tag = u16 (pos + 8 + 24);
            a.isFloat = tag == 3;
            if (tag != 1 && tag != 3) return fail (errc::ioError, "format tag " + std::to_string (tag) + " is neither PCM nor float");
            haveFmt = true;
        }
        else if (id == "data")
        {
            if (! haveFmt) return fail (errc::ioError, "data chunk before fmt chunk");
            if (blockAlign == 0 || a.sampleRate <= 0) return fail (errc::ioError, "fmt chunk has no frame size or rate");
            const std::uint64_t available = fileSize > pos + 8 ? fileSize - pos - 8 : 0;
            if (size > available) return fail (errc::ioError, "data chunk runs past the end of the file");
            a.seconds = (double) (size / blockAlign) / a.sampleRate;
            return a;
        }
        pos += 8 + size + (size & 1);
    }
    return fail (errc::ioError, haveFmt ? "no data chunk" : "no fmt chunk");
}

struct FileRead
{
    std::uint64_t bytes = 0;
    std::string sha256;
    std::string head;   // first bytes, for headers
};

Result<FileRead> readFile (ExportFs& fsys, const fs::path& p, std::size_t headBytes)
{
    auto in = fsys.openRead (p);
    if (! in) return in.error();
    FileRead r;
    Sha256 sha;
    std::vector<char> buf (1 << 16);
    while (true)
    {
        auto n = (*in)->read (buf.data(), buf.size());
        if (! n) return n.error();
        if (*n == 0) break;
        sha.update (buf.data(), *n);
        if (r.head.size() < headBytes) r.head.append (buf.data(), std::min (*n, headBytes - r.head.size()));
        r.bytes += *n;
    }
    const auto d = sha.digest();
    r.sha256 = toHex (d.data(), d.size());
    return r;
}

} // namespace

QaReport checkPlan (const ExportPlan& plan, const std::vector<QaTarget>& targets, ExportFs& fsys, const QaOptions& options)
{
    QaReport rep;
    std::vector<std::string> paths;
    for (const auto& f : plan.folders) paths.push_back (plan.rootName + "/" + f);
    std::map<std::string, std::vector<std::string>> byContent;
    std::vector<WrittenItem> written;
    for (const auto& p : plan.items)
    {
        ++rep.itemsChecked;
        const std::string where = p.relativePath.empty() ? plan.rootName + "/(" + p.info.name + ")" : plan.rootName + "/" + p.relativePath;
        if (p.skipped)
        {
            if (p.skipReason.rfind ("item unavailable", 0) == 0)
                rep.findings.push_back ({ QaCheck::missingSource, Sev::error, {}, where, {}, "'" + p.info.name + "' cannot be exported: " + p.skipReason });
            continue;   // collision-skipped items are the planner's own, already reported decision
        }
        paths.push_back (where);

        // Sources: present, unchanged.
        const auto& i = p.info;
        if (! i.online)
            rep.findings.push_back ({ QaCheck::missingSource, Sev::error, {}, where, {}, "the source of '" + i.name + "' is offline (" + pathToUtf8 (i.sourcePath) + ")" });
        else if (! fsys.exists (i.sourcePath))
            rep.findings.push_back ({ QaCheck::missingSource, Sev::error, {}, where, {}, "the source of '" + i.name + "' is not at " + pathToUtf8 (i.sourcePath) });
        else
        {
            auto listing = fsys.list (i.sourcePath);
            if (listing && listing->size() == 1 && ! (*listing)[0].isDirectory && i.bytes > 0 && (*listing)[0].size != i.bytes)
                rep.findings.push_back ({ QaCheck::sourceChanged, Sev::error, {}, where, {},
                                          "the source of '" + i.name + "' is " + std::to_string ((*listing)[0].size) + " bytes; the catalogue pinned "
                                          + std::to_string (i.bytes) + " (re-scan it before exporting)" });
            else if (options.verifySourceHashes && p.method == PlannedItem::Method::copy && contracts::isHashText (i.sourceContentHash))
            {
                auto in = fsys.openRead (i.sourcePath);
                Xxh3Stream xh;
                std::vector<char> buf (1 << 16);
                bool readOk = static_cast<bool> (in);
                while (readOk)
                {
                    auto n = (*in)->read (buf.data(), buf.size());
                    if (! n) { readOk = false; break; }
                    if (*n == 0) break;
                    xh.update (buf.data(), *n);
                }
                if (! readOk)
                    rep.findings.push_back ({ QaCheck::missingSource, Sev::error, {}, where, {}, "the source of '" + i.name + "' cannot be read" });
                else if (contracts::hashText (xh.digest().hex()) != i.sourceContentHash)
                    rep.findings.push_back ({ QaCheck::sourceChanged, Sev::error, {}, where, {},
                                              "the source of '" + i.name + "' has other content than the catalogue pinned (re-scan it before exporting)" });
            }
        }

        // Formats, as this export will write them.
        const auto of = outputFormatFor (p, plan.settings.audio);
        AudioFormat a { toLower (of.container), of.sampleRate, of.bitDepth, of.isFloat, of.channels,
                        i.sampleRate > 0 ? (double) i.frames / i.sampleRate : -1 };
        for (const auto& t : targets) checkFormat (a, where, t, rep.findings);
        written.push_back ({ &p, where, of.sampleRate });

        // Duplicates: copies by the source's content, renders by source, recipe and output format.
        std::string content;
        if (p.method == PlannedItem::Method::copy && ! i.sourceContentHash.empty())
            content = "copy " + i.sourceContentHash;
        else if (p.method == PlannedItem::Method::render && ! i.sourcePcmHash.empty())
            content = "render " + i.sourcePcmHash + " " + (i.recipeHash.empty() ? std::string (contracts::conversionOnlyRecipeHash) : i.recipeHash)
                      + " " + of.container + " " + trimNumber (of.sampleRate) + " " + std::to_string (of.bitDepth) + (of.isFloat ? "f" : "i")
                      + " " + std::to_string (of.channels) + " " + of.dither;
        if (! content.empty()) byContent[content].push_back (where);
    }
    for (const auto& t : targets) checkNames (paths, t, rep.findings);
    reportDuplicates (byContent, "source audio (and the same processing)", rep.findings);
    checkMetadataAndContent (plan.rootName, written, targets, options, rep);
    return rep;
}

QaReport checkPack (const fs::path& packFolder, const std::vector<QaTarget>& targets, ExportFs& fsys)
{
    QaReport rep;
    const std::string root = pathToUtf8 (packFolder.filename());
    auto listing = fsys.list (packFolder);
    if (! listing)
    {
        rep.findings.push_back ({ QaCheck::missingFile, Sev::error, {}, root, {}, "the pack folder cannot be listed: " + listing.error().message });
        return rep;
    }

    // The manifest: inside the pack, else beside it.
    std::optional<json::Value> manifest;
    std::string manifestWhere;
    for (const auto& candidate : { packFolder / manifestFileName, packFolder.parent_path() / utf8ToPath (root + ".sonic-vault-manifest.json") })
    {
        if (! fsys.exists (candidate)) continue;
        auto text = readFile (fsys, candidate, 1u << 24);
        if (text && text->bytes <= (1u << 24)) manifest = json::parse (text->head);
        manifestWhere = pathToUtf8 (candidate.filename());
        if (! manifest)
            rep.findings.push_back ({ QaCheck::unreadableFile, Sev::error, {}, root + "/" + manifestWhere, {}, "the manifest cannot be read as JSON" });
        break;
    }
    if (manifestWhere.empty())
        rep.findings.push_back ({ QaCheck::missingFile, Sev::warning, {}, root, {},
                                  "no manifest inside or beside the pack: files cannot be checked against what the export wrote" });

    std::map<std::string, const json::Value*> listed;   // relative path -> manifest entry (items and programs)
    if (manifest)
    {
        for (const auto& it : (*manifest)["items"].items())
        {
            const auto state = it["state"].asString();
            const auto path = it["path"].asString();
            if (state == "done") listed[path] = &it;
            else if (state == "failed" || state == "cancelled")
                rep.findings.push_back ({ QaCheck::missingSource, Sev::error, {}, root + "/" + (path.empty() ? "(" + it["name"].asString() + ")" : path), {},
                                          "the export could not write '" + it["name"].asString() + "' (" + it["error"].asString() + ": " + it["detail"].asString() + ")" });
        }
        for (const auto& pr : (*manifest)["programs"].items()) listed[pr["path"].asString()] = &pr;
    }

    std::vector<std::string> paths;
    std::map<std::string, std::vector<std::string>> byContent;
    std::set<std::string> present;
    for (const auto& e : *listing)
    {
        const std::string where = root + "/" + e.relativePath;
        paths.push_back (where);
        if (e.isDirectory) continue;
        ++rep.itemsChecked;
        present.insert (e.relativePath);
        if (e.relativePath == manifestFileName) continue;
        const auto ext = lowerExt (e.relativePath);
        auto file = readFile (fsys, packFolder / utf8ToPath (e.relativePath), 1u << 20);
        if (! file)
        {
            rep.findings.push_back ({ QaCheck::unreadableFile, Sev::error, {}, where, {}, "cannot be read: " + file.error().message });
            continue;
        }
        if (manifest)
        {
            auto m = listed.find (e.relativePath);
            if (m == listed.end())
                rep.findings.push_back ({ QaCheck::unlistedFile, Sev::warning, {}, where, {},
                                          "not listed in the manifest (" + manifestWhere + "): added after the export, or left by another program" });
            else if ((std::uint64_t) (*m->second)["output_bytes"].asNumber() != file->bytes || (*m->second)["output_sha256"].asString() != file->sha256)
                rep.findings.push_back ({ QaCheck::changedFile, Sev::error, {}, where, {},
                                          "differs from what the export wrote (" + std::to_string (file->bytes) + " bytes now, "
                                          + std::to_string ((std::uint64_t) (*m->second)["output_bytes"].asNumber()) + " in the manifest, or another SHA-256)" });
        }
        if (! isAudioExtension (ext)) continue;
        byContent[file->sha256].push_back (where);
        if (ext == "wav" || ext == "wave")
        {
            auto a = wavFormat (file->head, file->bytes);
            if (! a)
            {
                rep.findings.push_back ({ QaCheck::unreadableFile, Sev::error, {}, where, {}, "the WAV header cannot be read: " + a.error().message });
                continue;
            }
            for (const auto& t : targets) checkFormat (*a, where, t, rep.findings);
        }
        else
        {
            AudioFormat a;
            a.container = ext == "aif" || ext == "aifc" ? std::string ("aiff") : ext;
            for (const auto& t : targets) checkFormat (a, where, t, rep.findings);   // container only: no reader for this format here
        }
    }
    for (const auto& [path, entry] : listed)
        if (! present.count (path))
            rep.findings.push_back ({ QaCheck::missingFile, Sev::error, {}, root + "/" + path, {}, "the manifest lists it as written, but it is not in the pack" });
    for (const auto& t : targets) checkNames (paths, t, rep.findings);
    reportDuplicates (byContent, "audio content (SHA-256)", rep.findings);
    return rep;
}

} // namespace sv::exp

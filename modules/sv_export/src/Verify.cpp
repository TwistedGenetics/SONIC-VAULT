#include "sv/export/Verify.h"

#include "sv/core/Hash.h"
#include "sv/core/Json.h"
#include "sv/core/Util.h"
#include "sv/export/ZipWriter.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>

namespace sv::exp {

namespace fs = std::filesystem;

const char* verifyOutcomeName (VerifyOutcome o)
{
    switch (o)
    {
        case VerifyOutcome::pass: return "pass";
        case VerifyOutcome::fail: return "fail";
        case VerifyOutcome::error: return "error";
    }
    return "error";
}

bool VerifiedFile::passed() const
{
    return ! checks.empty() && std::all_of (checks.begin(), checks.end(), [] (const VerifyCheck& c) { return c.outcome == VerifyOutcome::pass; });
}

std::size_t VerifyReport::filesPassed() const
{
    return (std::size_t) std::count_if (files.begin(), files.end(), [] (const VerifiedFile& f) { return f.passed(); });
}

bool VerifyReport::passed() const { return ! files.empty() && failed == 0 && errors == 0 && filesPassed() == files.size(); }

std::string VerifyReport::summary() const
{
    return std::to_string (files.size()) + (files.size() == 1 ? " file" : " files") + " read back: " + std::to_string (filesPassed()) + " passed, "
         + std::to_string (failed) + (failed == 1 ? " check" : " checks") + " failed, " + std::to_string (errors) + (errors == 1 ? " error" : " errors");
}

std::string VerifyReport::json() const
{
    json::Value v = json::Value::object();
    v.set ("version", version);
    v.set ("passed", passed());
    v.set ("checks", (double) checks);
    v.set ("failed", (double) failed);
    v.set ("errors", (double) errors);
    json::Value nr = json::Value::array();
    for (const auto& n : notRun) nr.push (n);
    v.set ("not_run", std::move (nr));
    json::Value fl = json::Value::array();
    for (const auto& f : files)
    {
        json::Value o = json::Value::object();
        o.set ("path", f.path);
        o.set ("kind", f.kind);
        if (f.item) o.set ("item", (double) *f.item);
        o.set ("passed", f.passed());
        json::Value cs = json::Value::array();
        for (const auto& c : f.checks)
        {
            json::Value cv = json::Value::object();
            cv.set ("check", c.check);
            cv.set ("outcome", verifyOutcomeName (c.outcome));
            cv.set ("expected", c.expected);
            cv.set ("found", c.found);
            cs.push (std::move (cv));
        }
        o.set ("checks", std::move (cs));
        fl.push (std::move (o));
    }
    v.set ("files", std::move (fl));
    return json::write (v);
}

std::int64_t convertedLength (std::int64_t frames, double fromRate, double toRate)
{
    // Integer rates (every decoder gives one): exact round half to even of frames * to / from.
    const auto from = (std::int64_t) std::llround (fromRate), to = (std::int64_t) std::llround (toRate);
    if (from <= 0 || to <= 0) return -1;
    const std::int64_t num = frames * to, q = num / from, r = num % from;
    if (2 * r > from || (2 * r == from && (q & 1) != 0)) return q + 1;
    return q;
}

namespace {

/** What one written file holds, read once. */
struct FileFacts
{
    bool present = false;
    std::string readError;
    std::uint64_t bytes = 0;
    std::string sha256, xxh3Text;
    std::string head;                       // the first bytes, for the header
    std::optional<std::uint32_t> crc, storedCrc;   // ZIP entries
};

constexpr std::size_t headBytes = 1u << 20;

/** A WAV's format from its own RIFF header. */
struct WavHeader
{
    std::string container = "wav";
    double sampleRate = 0;
    int bitDepth = 0;
    bool isFloat = false;
    int channels = 0;
    std::int64_t frames = -1;
};

Result<WavHeader> readWavHeader (const std::string& head, std::uint64_t fileSize)
{
    auto u16 = [&] (std::size_t at) { return (unsigned) (unsigned char) head[at] | ((unsigned) (unsigned char) head[at + 1] << 8); };
    auto u32 = [&] (std::size_t at) { return (std::uint32_t) u16 (at) | ((std::uint32_t) u16 (at + 2) << 16); };
    if (head.size() < 12 || head.compare (0, 4, "RIFF") != 0 || head.compare (8, 4, "WAVE") != 0) return fail (errc::ioError, "not a RIFF/WAVE file");
    WavHeader h;
    std::size_t pos = 12;
    unsigned blockAlign = 0;
    bool haveFmt = false;
    while (pos + 8 <= head.size())
    {
        const auto id = head.substr (pos, 4);
        const std::uint64_t size = u32 (pos + 4);
        if (id == "fmt ")
        {
            if (size < 16 || pos + 8 + 16 > head.size()) return fail (errc::ioError, "fmt chunk too short");
            unsigned tag = u16 (pos + 8);
            h.channels = (int) u16 (pos + 10);
            h.sampleRate = (double) u32 (pos + 12);
            blockAlign = u16 (pos + 20);
            h.bitDepth = (int) u16 (pos + 22);
            if (tag == 0xFFFE && size >= 40 && pos + 8 + 26 <= head.size()) tag = u16 (pos + 8 + 24);
            if (tag != 1 && tag != 3) return fail (errc::ioError, "format tag " + std::to_string (tag) + " is neither PCM nor float");
            h.isFloat = tag == 3;
            haveFmt = true;
        }
        else if (id == "data")
        {
            if (! haveFmt) return fail (errc::ioError, "data chunk before fmt chunk");
            if (blockAlign == 0 || h.sampleRate <= 0) return fail (errc::ioError, "fmt chunk has no frame size or rate");
            if (size > (fileSize > pos + 8 ? fileSize - pos - 8 : 0)) return fail (errc::ioError, "data chunk runs past the end of the file");
            if (size % blockAlign != 0) return fail (errc::ioError, "data chunk is not a whole number of frames");
            h.frames = (std::int64_t) (size / blockAlign);
            return h;
        }
        pos += 8 + size + (size & 1);
    }
    return fail (errc::ioError, haveFmt ? "no data chunk" : "no fmt chunk");
}

/** Reads exactly `size` bytes unless the file ends first; returns how many were read. */
Result<std::size_t> readExact (InputFile& in, char* data, std::size_t size)
{
    std::size_t got = 0;
    while (got < size)
    {
        auto n = in.read (data + got, size - got);
        if (! n) return n.error();
        if (*n == 0) break;
        got += *n;
    }
    return got;
}

struct Digests
{
    Sha256 sha;
    Xxh3Stream xxh;
    std::uint32_t crc = 0;
    FileFacts* facts = nullptr;
    void update (const char* p, std::size_t n)
    {
        sha.update (p, n);
        xxh.update (p, n);
        crc = crc32 (p, n, crc);
        if (facts->head.size() < headBytes) facts->head.append (p, std::min (n, headBytes - facts->head.size()));
        facts->bytes += n;
    }
    void finish()
    {
        const auto d = sha.digest();
        facts->sha256 = toHex (d.data(), d.size());
        facts->xxh3Text = std::string ("xxh3-128:") + xxh.digest().hex();
    }
};

FileFacts readFileFacts (ExportFs& fsys, const fs::path& p)
{
    FileFacts f;
    if (! fsys.exists (p)) return f;
    f.present = true;
    auto in = fsys.openRead (p);
    if (! in) { f.readError = in.error().message; return f; }
    Digests d;
    d.facts = &f;
    std::vector<char> buf (1 << 16);
    while (true)
    {
        auto n = (*in)->read (buf.data(), buf.size());
        if (! n) { f.readError = n.error().message; return f; }
        if (*n == 0) break;
        d.update (buf.data(), *n);
    }
    d.finish();
    return f;
}

/** Every file entry of a STORE-only ZIP, read front to back through its local headers. */
Result<std::map<std::string, FileFacts>> readZipEntries (ExportFs& fsys, const fs::path& zip)
{
    auto in = fsys.openRead (zip);
    if (! in) return in.error();
    std::map<std::string, FileFacts> out;
    std::vector<char> buf (1 << 16);
    while (true)
    {
        char h[30];
        auto got = readExact (**in, h, 4);
        if (! got) return got.error();
        if (*got < 4) return fail (errc::ioError, "the ZIP ends before its central directory");
        auto u16 = [&] (std::size_t at) { return (unsigned) (unsigned char) h[at] | ((unsigned) (unsigned char) h[at + 1] << 8); };
        auto u32 = [&] (std::size_t at) { return (std::uint32_t) u16 (at) | ((std::uint32_t) u16 (at + 2) << 16); };
        const auto sig = u32 (0);
        if (sig == 0x02014b50u || sig == 0x06054b50u) break;   // the central directory: every entry was read
        if (sig != 0x04034b50u) return fail (errc::ioError, "unexpected record in the ZIP");
        got = readExact (**in, h + 4, 26);
        if (! got) return got.error();
        if (*got < 26) return fail (errc::ioError, "truncated local header");
        const auto flags = u16 (6), method = u16 (8);
        const auto crc = u32 (14), csize = u32 (18), usize = u32 (22);
        const auto nameLen = u16 (26), extraLen = u16 (28);
        if ((flags & 0x08) != 0) return fail (errc::ioError, "an entry with a data descriptor (not written by Sonic Vault)");
        if (method != 0 || csize != usize) return fail (errc::ioError, "a compressed entry (Sonic Vault writes STORE only)");
        std::string name (nameLen, '\0');
        got = readExact (**in, name.data(), nameLen);
        if (! got || *got < nameLen) return fail (errc::ioError, "truncated entry name");
        std::string extra (extraLen, '\0');
        got = readExact (**in, extra.data(), extraLen);
        if (! got || *got < extraLen) return fail (errc::ioError, "truncated extra field");
        FileFacts f;
        f.present = true;
        f.storedCrc = crc;
        Digests d;
        d.facts = &f;
        std::uint64_t left = csize;
        while (left > 0)
        {
            const auto want = (std::size_t) std::min<std::uint64_t> (left, buf.size());
            auto n = readExact (**in, buf.data(), want);
            if (! n) return n.error();
            if (*n < want) return fail (errc::ioError, "'" + name + "' is cut short");
            d.update (buf.data(), *n);
            left -= *n;
        }
        d.finish();
        f.crc = d.crc;
        if (name.empty() || name.back() != '/') out[name] = std::move (f);
    }
    return out;
}

std::string numberText (double v)
{
    if (std::fabs (v - std::round (v)) < 1e-9) return std::to_string ((long long) std::llround (v));
    char b[32];
    std::snprintf (b, sizeof b, "%.3f", v);
    return b;
}

std::string xmlUnescape (std::string s)
{
    const std::pair<const char*, const char*> table[] = { { "&lt;", "<" }, { "&gt;", ">" }, { "&quot;", "\"" }, { "&apos;", "'" }, { "&amp;", "&" } };
    for (const auto& [from, to] : table)
        for (std::size_t at = s.find (from); at != std::string::npos; at = s.find (from, at + std::string (to).size()))
            s.replace (at, std::string (from).size(), to);
    return s;
}

/** The sample paths a program names, relative to the program's folder. */
std::vector<std::string> programReferences (const std::string& kind, const std::string& text)
{
    std::vector<std::string> refs;
    if (kind == "sfz")
    {
        std::size_t at = 0;
        while ((at = text.find (" sample=", at)) != std::string::npos)
        {
            const auto start = at + 8, end = text.find_first_of ("\r\n", start);
            refs.push_back (text.substr (start, (end == std::string::npos ? text.size() : end) - start));
            at = start;
        }
    }
    else
    {
        const std::string open = kind == "xpm" ? "<SampleFile>" : "path=\"";
        const std::string close = kind == "xpm" ? "</SampleFile>" : "\"";
        std::size_t at = 0;
        while ((at = text.find (open, at)) != std::string::npos)
        {
            const auto start = at + open.size(), end = text.find (close, start);
            if (end == std::string::npos) break;
            refs.push_back (xmlUnescape (text.substr (start, end - start)));
            at = end;
        }
    }
    return refs;
}

class Checker
{
public:
    explicit Checker (VerifyReport& r) : rep (r) {}
    void add (VerifiedFile& f, std::string check, VerifyOutcome o, std::string expected, std::string found)
    {
        ++rep.checks;
        if (o == VerifyOutcome::fail) ++rep.failed;
        if (o == VerifyOutcome::error) ++rep.errors;
        f.checks.push_back ({ std::move (check), o, std::move (expected), std::move (found) });
    }
    void equal (VerifiedFile& f, std::string check, const std::string& expected, const std::string& found)
    {
        add (f, std::move (check), expected == found ? VerifyOutcome::pass : VerifyOutcome::fail, expected, found);
    }
private:
    VerifyReport& rep;
};

} // namespace

VerifyReport verifyExport (const ExportPlan& plan, const ExportReport& report, TargetKind kind, ExportFs& fsys, const AudioDecoder& decode)
{
    VerifyReport rep;
    Checker c (rep);
    if (report.state == JobState::failed || report.target.empty())
    {
        rep.notRun.push_back ("everything: the export failed (" + report.destinationError.code + "), so nothing was written to read back");
        return rep;
    }
    const bool zip = kind == TargetKind::zip;
    std::map<std::string, FileFacts> entries;
    if (zip)
    {
        auto e = readZipEntries (fsys, report.target);
        if (! e)
        {
            VerifiedFile f;
            f.path = pathToUtf8 (report.target.filename());
            f.kind = "archive";
            c.add (f, "present", VerifyOutcome::error, "a readable ZIP", e.error().message);
            rep.files.push_back (std::move (f));
            return rep;
        }
        entries = std::move (*e);
        rep.notRun.push_back ("decode: ZIP entries are checked from their bytes (RIFF header, length, CRC-32, SHA-256); they are not decoded");
    }
    else if (! decode)
        rep.notRun.push_back ("decode: no decoder was given; files are checked from their bytes and headers only");

    const std::string root = plan.rootName;
    auto factsFor = [&] (const std::string& rel) -> FileFacts
    {
        if (zip)
        {
            const auto it = entries.find (root + "/" + rel);
            return it == entries.end() ? FileFacts {} : it->second;
        }
        return readFileFacts (fsys, report.target / utf8ToPath (rel));
    };
    auto presence = [&] (VerifiedFile& f, const FileFacts& facts) -> bool
    {
        if (! facts.present) { c.add (f, "present", VerifyOutcome::fail, "written", "not found"); return false; }
        if (! facts.readError.empty()) { c.add (f, "present", VerifyOutcome::error, "readable", facts.readError); return false; }
        c.add (f, "present", VerifyOutcome::pass, "written", "found");
        if (facts.crc && facts.storedCrc)
            c.add (f, "crc32", *facts.crc == *facts.storedCrc ? VerifyOutcome::pass : VerifyOutcome::fail, std::to_string (*facts.storedCrc), std::to_string (*facts.crc));
        return true;
    };

    std::vector<std::string> unread;      // exact copies whose format was not read
    for (const auto& item : plan.items)
    {
        if (item.index >= report.items.size() || report.items[item.index].state != ItemState::done) continue;
        const auto& out = report.items[item.index];
        VerifiedFile f;
        f.item = item.index;
        f.kind = "audio";
        f.path = root + "/" + item.relativePath;
        const auto facts = factsFor (item.relativePath);
        if (! presence (f, facts)) { rep.files.push_back (std::move (f)); continue; }
        c.equal (f, "bytes", std::to_string (out.outputBytes), std::to_string (facts.bytes));
        if (out.outputSha256.empty()) c.add (f, "sha256", VerifyOutcome::error, "a recorded SHA-256", "none recorded");
        else c.equal (f, "sha256", out.outputSha256, facts.sha256);

        const bool copy = item.method == PlannedItem::Method::copy;
        const auto want = outputFormatFor (item, plan.settings.audio);
        bool identical = false;
        if (copy)
        {
            if (item.info.sourceContentHash.empty()) c.add (f, "content_hash", VerifyOutcome::error, "the source's pinned content hash", "none pinned");
            else { c.equal (f, "content_hash", item.info.sourceContentHash, facts.xxh3Text); identical = item.info.sourceContentHash == facts.xxh3Text; }
        }
        auto header = want.container == "wav" ? readWavHeader (facts.head, facts.bytes) : Result<WavHeader> (fail (errc::ioError, "no header reader for " + want.container));
        if (! header && want.container != "wav" && copy)
        {
            // AIFF, FLAC and other copies: their format is shown by their bytes being the source's.
            for (const char* check : { "container", "sample_rate", "bit_depth", "float", "channels", "frames" })
                c.add (f, check, identical ? VerifyOutcome::pass : VerifyOutcome::error, "the source's (" + want.container + ")",
                       identical ? "identical bytes (content hash)" : "not shown: no header reader for " + want.container + " and the bytes differ");
            rep.files.push_back (std::move (f));
            continue;
        }
        if (! header && copy && identical)
        {
            // An exact copy (the size, the SHA-256 and the source's own hash, checked above) of a WAV this module does
            // not read, such as ADPCM: nothing is wrong with it. Its format is neither passed nor failed: said below.
            unread.push_back (item.relativePath);
            rep.files.push_back (std::move (f));
            continue;
        }
        if (! header)
        {
            c.add (f, "container", VerifyOutcome::fail, want.container, header.error().message);
            rep.files.push_back (std::move (f));
            continue;
        }
        const auto& h = *header;
        c.equal (f, "container", want.container, h.container);
        if (want.sampleRate <= 0) c.add (f, "sample_rate", VerifyOutcome::error, "a known rate", "the plan has none");
        else c.equal (f, "sample_rate", numberText (want.sampleRate), numberText (h.sampleRate));
        if (want.bitDepth <= 0) c.add (f, "bit_depth", VerifyOutcome::error, "a known word length", "the plan has none");
        else c.equal (f, "bit_depth", std::to_string (want.bitDepth), std::to_string (h.bitDepth));
        c.equal (f, "float", want.isFloat ? "float" : "integer", h.isFloat ? "float" : "integer");
        if (want.channels <= 0) c.add (f, "channels", VerifyOutcome::error, "a known channel count", "the plan has none");
        else c.equal (f, "channels", std::to_string (want.channels), std::to_string (h.channels));

        const bool virtualSample = item.info.ref.kind == ItemRef::Kind::virtualSample;
        if (virtualSample && ! copy)
            c.add (f, "frames", h.frames > 0 ? VerifyOutcome::pass : VerifyOutcome::fail, "more than 0 (the render's own length)", std::to_string (h.frames));
        else
        {
            std::int64_t expected = item.info.frames;
            if (! copy && item.info.sampleRate > 0 && want.sampleRate > 0 && std::fabs (want.sampleRate - item.info.sampleRate) > 1e-9)
                expected = convertedLength (item.info.frames, item.info.sampleRate, want.sampleRate);
            if (item.info.frames <= 0 || expected < 0) c.add (f, "frames", VerifyOutcome::error, "the source's length", "the catalogue has none");
            else c.equal (f, "frames", std::to_string (expected), std::to_string (h.frames));
        }
        if (! zip && decode)
        {
            auto d = decode (report.target / utf8ToPath (item.relativePath));
            if (! d) c.add (f, "decode", VerifyOutcome::fail, "decodes", d.error().code + ": " + d.error().message);
            else
            {
                const auto got = std::to_string (d->channels) + " ch, " + numberText (d->sampleRate) + " Hz, " + std::to_string (d->frames) + " frames";
                const auto exp = std::to_string (h.channels) + " ch, " + numberText (h.sampleRate) + " Hz, " + std::to_string (h.frames) + " frames";
                c.equal (f, "decode", exp, got);
            }
        }
        rep.files.push_back (std::move (f));
    }

    if (unread.size() == 1) rep.notRun.push_back ("format: \"" + unread.front() + "\" was copied exactly; its format is not checked");
    else if (! unread.empty())
        rep.notRun.push_back ("format: " + std::to_string (unread.size()) + " files were copied exactly; their format is not checked (the first is \"" + unread.front() + "\")");

    // Programs: as recorded, and every sample they name is in the pack beside them (looked for in the pack
    // itself, not in the report).
    auto presentInPack = [&] (const std::string& rel)
    {
        return zip ? entries.count (root + "/" + rel) > 0 : (fsys.exists (report.target / utf8ToPath (rel)) && ! fsys.isDirectory (report.target / utf8ToPath (rel)));
    };
    for (const auto& x : report.extraFiles)
    {
        VerifiedFile f;
        f.kind = "program";
        f.path = root + "/" + x.relativePath;
        const auto facts = factsFor (x.relativePath);
        if (! presence (f, facts)) { rep.files.push_back (std::move (f)); continue; }
        c.equal (f, "bytes", std::to_string (x.outputBytes), std::to_string (facts.bytes));
        c.equal (f, "sha256", x.outputSha256, facts.sha256);
        if (x.kind == midiProgramKind)                          // a MIDI file names no sample: its beginning is checked instead
        {
            c.equal (f, "midi_header", "MThd", facts.head.substr (0, 4));
            rep.files.push_back (std::move (f));
            continue;
        }
        const auto slash = x.relativePath.rfind ('/');
        const std::string folder = slash == std::string::npos ? std::string() : x.relativePath.substr (0, slash + 1);
        std::string missing;
        std::size_t refs = 0;
        if (facts.bytes <= headBytes)
            for (const auto& r : programReferences (x.kind, facts.head))
            {
                ++refs;
                if (! presentInPack (folder + r)) missing += (missing.empty() ? "" : ", ") + r;
            }
        if (facts.bytes > headBytes) c.add (f, "references", VerifyOutcome::error, "every sample named is in the pack", "the program is too large to read here");
        else if (refs == 0) c.add (f, "references", VerifyOutcome::fail, "at least one sample", "the program names none");
        else c.add (f, "references", missing.empty() ? VerifyOutcome::pass : VerifyOutcome::fail, std::to_string (refs) + " samples in the pack beside it",
                    missing.empty() ? "all present" : "not in the pack: " + missing);
        rep.files.push_back (std::move (f));
    }

    // The manifest, where the settings put it.
    if (plan.settings.manifest == ManifestPlacement::none) rep.notRun.push_back ("manifest: not written (the settings say none)");
    else
    {
        VerifiedFile f;
        f.kind = "manifest";
        FileFacts facts;
        if (plan.settings.manifest == ManifestPlacement::inside)
        {
            f.path = root + "/" + manifestFileName;
            facts = factsFor (manifestFileName);
        }
        else
        {
            const auto beside = report.target.parent_path() / utf8ToPath (besideManifestName (root));
            f.path = besideManifestName (root);
            facts = readFileFacts (fsys, beside);
        }
        if (presence (f, facts))
        {
            auto m = facts.bytes <= headBytes ? json::parse (facts.head) : std::nullopt;
            if (! m) c.add (f, "manifest", VerifyOutcome::fail, "JSON of format " + std::string (manifestVersion), "not readable as JSON");
            else
            {
                c.equal (f, "manifest", manifestVersion, (*m)["format"].asString());
                c.equal (f, "items", std::to_string (plan.items.size()), std::to_string ((*m)["items"].items().size()));
                c.equal (f, "sha256", sha256Hex (report.manifestJson), facts.sha256);
            }
        }
        rep.files.push_back (std::move (f));
    }
    return rep;
}

} // namespace sv::exp

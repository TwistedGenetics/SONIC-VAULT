#include "sv/export/Exporter.h"
#include "sv/export/ZipWriter.h"

#include "sv/core/Hash.h"
#include "sv/core/Json.h"
#include "sv/core/Util.h"

#include <algorithm>
#include <string_view>
#include <fstream>
#include <memory>
#include <sstream>
#include <vector>

namespace sv::exp {

namespace fs = std::filesystem;

const char* errcName (Errc e)
{
    switch (e)
    {
        case Errc::ok: return "ok";
        case Errc::invalidTemplate: return "invalid_template";
        case Errc::missingValue: return "missing_value";
        case Errc::nameCollision: return "name_collision";
        case Errc::pathTooLong: return "path_too_long";
        case Errc::invalidPlan: return "invalid_plan";
        case Errc::destinationInsideLibrary: return "destination_inside_library";
        case Errc::libraryInsideDestination: return "library_inside_destination";
        case Errc::destinationExists: return "destination_exists";
        case Errc::confirmationStale: return "confirmation_stale";
        case Errc::destinationMissing: return "destination_missing";
        case Errc::notEnoughSpace: return "not_enough_space";
        case Errc::permissionDenied: return "permission_denied";
        case Errc::diskFull: return "disk_full";
        case Errc::ioError: return "io_error";
        case Errc::sourceMissing: return "source_missing";
        case Errc::sourceChanged: return "source_changed";
        case Errc::renderFailed: return "render_failed";
        case Errc::renderUnavailable: return "render_unavailable";
        case Errc::cancelled: return "cancelled";
        case Errc::zipLimit: return "zip_limit";
        case Errc::invalidProfile: return "invalid_profile";
        case Errc::notFound: return "not_found";
    }
    return "?";
}

const char* jobStateName (JobState s)
{
    switch (s)
    {
        case JobState::completed: return "completed";
        case JobState::completedWithErrors: return "completed_with_errors";
        case JobState::failed: return "failed";
        case JobState::cancelled: return "cancelled";
    }
    return "?";
}

const char* itemStateName (ItemState s)
{
    switch (s)
    {
        case ItemState::pending: return "pending";
        case ItemState::done: return "done";
        case ItemState::skipped: return "skipped";
        case ItemState::failed: return "failed";
        case ItemState::cancelled: return "cancelled";
    }
    return "?";
}

std::size_t ExportReport::count (ItemState s) const
{
    return (std::size_t) std::count_if (items.begin(), items.end(), [s] (const ItemOutcome& o) { return o.state == s; });
}

Result<std::unique_ptr<InputFile>> CopyItemSource::open (const PlannedItem& p)
{
    if (p.method == PlannedItem::Method::render)
        return Error { Errc::renderUnavailable, "rendering is not integrated yet (contract C4)" };
    if (! p.info.online) return Error { Errc::sourceMissing, "source is offline" };
    return fs_.openRead (p.info.sourcePath);
}

bool pathWithin (const fs::path& inner, const fs::path& outer, const NameRules& rules)
{
    const auto a = inner.lexically_normal();
    const auto b = outer.lexically_normal();
    auto ia = a.begin();
    for (auto ib = b.begin(); ib != b.end(); ++ib)
    {
        if (ib->empty()) continue;   // trailing separator
        if (ia == a.end()) return false;
        if (collisionKey (pathToUtf8 (*ia), rules) != collisionKey (pathToUtf8 (*ib), rules)) return false;
        ++ia;
    }
    return true;
}

namespace {

std::string listingDigest (ExportFs& fs, const fs::path& p)
{
    auto entries = fs.list (p);
    std::string text;
    if (! entries) text = "unlistable:" + entries.error().detail;
    else
        for (const auto& e : *entries)
            text += e.relativePath + '\t' + (e.isDirectory ? "D" : "F") + '\t' + std::to_string (e.size) + '\n';
    return sha256Hex (text);
}

std::string lowerHex (std::string s)
{
    for (auto& c : s) if (c >= 'A' && c <= 'F') c = (char) (c - 'A' + 'a');
    return s;
}

/** Destination of the item bytes: a staging folder or a ZIP being written. */
class Sink
{
public:
    virtual ~Sink() = default;
    virtual Status open() = 0;
    virtual Status beginItem (const std::string& relativePath) = 0;
    virtual Status write (const void*, std::size_t) = 0;
    virtual Status endItem() = 0;
    virtual void abandonItem() = 0;
    virtual Status finish() = 0;
    /** Removes everything written; returns false if something could not be removed. */
    virtual bool discard() = 0;
};

class FolderSink final : public Sink
{
public:
    FolderSink (ExportFs& fs, fs::path staging, const ExportPlan& plan) : fs_ (fs), staging_ (std::move (staging)), plan_ (plan) {}
    Status open() override
    {
        if (auto s = fs_.createDirectory (staging_); ! s.ok()) return s;
        created_ = true;
        for (const auto& f : plan_.folders)
            if (auto s = fs_.createDirectory (staging_ / utf8ToPath (f)); ! s.ok()) return s;
        return {};
    }
    Status beginItem (const std::string& rel) override
    {
        current_ = staging_ / utf8ToPath (rel);
        auto f = fs_.createFile (current_);
        if (! f) return f.status();
        out_ = std::move (*f);
        return {};
    }
    Status write (const void* d, std::size_t n) override { return out_->write (d, n); }
    Status endItem() override
    {
        if (auto s = out_->sync(); ! s.ok()) return s;
        auto s = out_->close();
        out_.reset();
        return s;
    }
    void abandonItem() override
    {
        if (out_) { (void) out_->close(); out_.reset(); }
        (void) fs_.removeFile (current_);
    }
    Status finish() override
    {
        for (auto it = plan_.folders.rbegin(); it != plan_.folders.rend(); ++it)
            if (auto s = fs_.syncDirectory (staging_ / utf8ToPath (*it)); ! s.ok()) return s;
        return fs_.syncDirectory (staging_);
    }
    bool discard() override
    {
        if (out_) { (void) out_->close(); out_.reset(); }
        if (! created_ && ! fs_.exists (staging_)) return true;
        return fs_.removeTree (staging_).ok() && ! fs_.exists (staging_);
    }
private:
    ExportFs& fs_;
    fs::path staging_;
    const ExportPlan& plan_;
    std::unique_ptr<OutputFile> out_;
    fs::path current_;
    bool created_ = false;
};

class ZipSink final : public Sink
{
public:
    ZipSink (ExportFs& fs, fs::path staging, const ExportPlan& plan, DosTimestamp ts) : fs_ (fs), staging_ (std::move (staging)), plan_ (plan), ts_ (ts) {}
    Status open() override
    {
        auto f = fs_.createFile (staging_);
        if (! f) return f.status();
        out_ = std::move (*f);
        created_ = true;
        zip_ = std::make_unique<ZipWriter> (*out_, ts_);
        if (auto s = zip_->addDirectory (plan_.rootName + "/"); ! s.ok()) return s;
        for (const auto& folder : plan_.folders)
            if (auto s = zip_->addDirectory (plan_.rootName + "/" + folder + "/"); ! s.ok()) return s;
        return {};
    }
    Status beginItem (const std::string& rel) override { return zip_->beginFile (plan_.rootName + "/" + rel); }
    Status write (const void* d, std::size_t n) override { return zip_->write (d, n); }
    Status endItem() override { return zip_->endFile(); }
    void abandonItem() override { (void) zip_->abandonFile(); }
    Status finish() override
    {
        auto len = zip_->finish();
        if (! len) return len.status();
        if (auto s = out_->sync(); ! s.ok()) return s;
        auto s = out_->close();
        out_.reset();
        if (! s.ok()) return s;
        return fs_.resizeFile (staging_, *len);   // drops bytes of a rolled-back last entry, if any
    }
    bool discard() override
    {
        if (out_) { (void) out_->close(); out_.reset(); }
        if (! created_ && ! fs_.exists (staging_)) return true;
        return fs_.removeFile (staging_).ok() && ! fs_.exists (staging_);
    }
private:
    ExportFs& fs_;
    fs::path staging_;
    const ExportPlan& plan_;
    DosTimestamp ts_;
    std::unique_ptr<OutputFile> out_;
    std::unique_ptr<ZipWriter> zip_;
    bool created_ = false;
};

} // namespace

Preflight preflight (const ExportPlan& plan, const fs::path& destinationParent, TargetKind kind, const LibraryGuard& guard, ExportFs& fs)
{
    Preflight pf;
    auto setFirst = [&] (Errc c, std::string d) { if (pf.status.ok()) pf.status = Status::failure (c, std::move (d)); };

    if (plan.hasErrors())
    {
        const auto it = std::find_if (plan.issues.begin(), plan.issues.end(), [] (const PlanIssue& i) { return i.severity == PlanIssue::Severity::error; });
        setFirst (Errc::invalidPlan, "the plan has errors: " + it->code + ": " + it->detail);
    }
    auto parent = fs.resolve (destinationParent);
    if (! parent || ! fs.isDirectory (*parent))
    {
        setFirst (Errc::destinationMissing, "destination folder does not exist: " + pathToUtf8 (destinationParent));
        return pf;
    }
    pf.target = *parent / utf8ToPath (plan.rootName + (kind == TargetKind::zip ? ".zip" : ""));

    // Library guard: compared case- and normalisation-insensitively (conservative), with links resolved.
    NameRules guardRules = NameRules::forFs (TargetFs::apfs);
    guardRules.caseInsensitive = true;
    for (const auto& lib : guard.libraryRoots)
    {
        auto root = fs.resolve (lib);
        const fs::path r = root ? *root : lib;
        if (pathWithin (pf.target, r, guardRules))
            setFirst (Errc::destinationInsideLibrary, "the export would be written inside the library " + pathToUtf8 (r));
        else if (pathWithin (r, pf.target, guardRules))
            setFirst (Errc::libraryInsideDestination, "the library " + pathToUtf8 (r) + " is inside the export target");
    }

    if (kind == TargetKind::zip)
    {
        std::size_t entries = 2 + plan.folders.size();
        for (const auto& p : plan.items) if (! p.skipped) ++entries;
        if (entries > ZipWriter::maxEntries) setFirst (Errc::zipLimit, std::to_string (entries) + " entries; ZIP64 is not implemented");
        if (plan.estimatedBytes > ZipWriter::limit32 - (64u << 20)) setFirst (Errc::zipLimit, "estimated size over 4 GiB; ZIP64 is not implemented");
    }

    pf.requiredBytes = plan.estimatedBytes + plan.estimatedBytes / 10 + (64u << 10);
    if (auto free = fs.freeSpace (*parent); free)
    {
        pf.availableBytes = *free;
        if (*free < pf.requiredBytes)
            setFirst (Errc::notEnoughSpace, "needs " + std::to_string (pf.requiredBytes) + " bytes, " + std::to_string (*free) + " free");
    }
    else
        setFirst (free.error().code, free.error().detail);

    if (plan.settings.manifest == ManifestPlacement::beside)
        pf.besideManifest = *parent / utf8ToPath (besideManifestName (plan.rootName));
    const bool targetThere = fs.exists (pf.target);
    const bool manifestThere = ! pf.besideManifest.empty() && fs.exists (pf.besideManifest);
    if (targetThere || manifestThere)
    {
        pf.targetExists = true;
        pf.existingDigest = sha256Hex ((targetThere ? listingDigest (fs, pf.target) : std::string ("-")) + "|"
                                       + (manifestThere ? listingDigest (fs, pf.besideManifest) : std::string ("-")));
        setFirst (Errc::destinationExists, pathToUtf8 (targetThere ? pf.target : pf.besideManifest) + " exists; replacing it needs the user's confirmation");
    }
    return pf;
}

std::string besideManifestName (const std::string& rootName) { return rootName + ".sonic-vault-manifest.json"; }

ReplaceConfirmation confirmReplace (const Preflight& pf) { return { pf.target, pf.existingDigest }; }

std::string buildManifest (const ExportPlan& plan, const std::vector<ItemOutcome>& outcomes, const ExportRequest& req,
                           const std::vector<ExtraFileOutcome>& extraFiles)
{
    using json::Value;
    const auto& s = plan.settings;
    Value m = Value::object();
    m.set ("format", manifestVersion);
    Value job = Value::object();
    job.set ("id", req.jobId);
    job.set ("created_at", req.createdAt);
    job.set ("app_version", req.appVersion);
    job.set ("target", req.kind == TargetKind::zip ? "zip" : "folder");
    m.set ("job", std::move (job));
    Value pack = Value::object();
    pack.set ("name", s.pack.name);
    pack.set ("short_name", s.pack.shortName);
    pack.set ("manufacturer", s.pack.manufacturer);
    pack.set ("version", s.pack.version);
    pack.set ("description", s.pack.description);
    pack.set ("genre", s.pack.genre);
    m.set ("pack", std::move (pack));
    m.set ("root", plan.rootName);

    Value st = Value::object();
    st.set ("naming", namingTemplateVersion);
    st.set ("template", s.fileTemplate);
    st.set ("file_system", targetFsName (s.rules.fs));
    st.set ("charset", s.rules.charset == Charset::ascii ? "ascii" : "unicode");
    st.set ("hierarchy", hierarchyName (s.hierarchy));
    st.set ("collisions", collisionPolicyName (s.collisions));
    st.set ("note_naming", s.templateOptions.noteNaming == sv::NoteNaming::c3IsMiddleC ? "C3" : "C4");
    st.set ("manifest", manifestPlacementName (s.manifest));
    Value audio = Value::object();
    audio.set ("mode", s.audio.mode == AudioTarget::Mode::convert ? "convert" : "keep");
    audio.set ("container", s.audio.container);
    audio.set ("sample_rate", s.audio.sampleRate);
    audio.set ("bit_depth", s.audio.bitDepth);
    audio.set ("float", s.audio.floatOutput);
    audio.set ("channels", s.audio.channels);
    audio.set ("dither", s.audio.ditherMode);
    st.set ("audio", std::move (audio));
    Value profile = Value::object();
    profile.set ("id", s.profileId);
    profile.set ("version", s.profileVersion);
    st.set ("profile", std::move (profile));
    m.set ("settings", std::move (st));

    Value items = Value::array();
    for (const auto& p : plan.items)
    {
        const ItemOutcome* o = p.index < outcomes.size() ? &outcomes[p.index] : nullptr;
        Value it = Value::object();
        it.set ("path", p.relativePath);
        it.set ("kind", p.info.ref.kind == ItemRef::Kind::virtualSample ? "virtual" : "original");
        it.set ("item_id", (std::int64_t) p.info.ref.id);
        it.set ("name", p.info.name);
        it.set ("original_file", p.info.originalFileName);
        it.set ("method", p.method == PlannedItem::Method::render ? "render" : "copy");
        it.set ("state", o ? itemStateName (o->state) : "pending");
        if (o && o->code != Errc::ok) { it.set ("error", errcName (o->code)); it.set ("detail", o->detail); }
        if (p.skipped) it.set ("skip_reason", p.skipReason);
        auto formatJson = [] (const std::string& container, double rate, int bits, bool isFloat, int channels)
        {
            Value f = Value::object();
            f.set ("container", container);
            f.set ("sample_rate", rate);
            f.set ("bit_depth", bits);
            f.set ("float", isFloat);
            f.set ("channels", channels);
            return f;
        };
        auto sf = formatJson (p.info.container, p.info.sampleRate, p.info.bitDepth, p.info.isFloat, p.info.channels);
        sf.set ("frames", (std::int64_t) p.info.frames);
        it.set ("source_format", std::move (sf));
        const auto of = outputFormatFor (p, s.audio);
        auto ofj = formatJson (of.container, of.sampleRate, of.bitDepth, of.isFloat, of.channels);
        ofj.set ("dither", of.dither);
        it.set ("output_format", std::move (ofj));
        it.set ("source_content_hash", p.info.sourceContentHash);
        it.set ("recipe_hash", p.info.recipeHash);
        if (o && o->state == ItemState::done)
        {
            it.set ("output_bytes", (std::int64_t) o->outputBytes);
            it.set ("output_sha256", o->outputSha256);
        }
        items.push (std::move (it));
    }
    m.set ("items", std::move (items));

    Value programs = Value::array();
    for (const auto& x : extraFiles)
    {
        Value v = Value::object();
        v.set ("path", x.relativePath);
        v.set ("kind", x.kind);
        v.set ("zones", (std::int64_t) x.zones);
        v.set ("output_bytes", (std::int64_t) x.outputBytes);
        v.set ("output_sha256", x.outputSha256);
        Value notes = Value::array();
        for (const auto& n : x.notes) notes.push (n);
        v.set ("notes", std::move (notes));
        programs.push (std::move (v));
    }
    m.set ("programs", std::move (programs));

    Value issues = Value::array();
    for (const auto& i : plan.issues)
    {
        Value v = Value::object();
        v.set ("severity", i.severity == PlanIssue::Severity::error ? "error" : "warning");
        v.set ("code", i.code);
        v.set ("detail", i.detail);
        if (i.item) v.set ("item", (std::int64_t) *i.item);
        issues.push (std::move (v));
    }
    m.set ("issues", std::move (issues));

    Value summary = Value::object();
    auto count = [&] (ItemState s2) { return (std::int64_t) std::count_if (outcomes.begin(), outcomes.end(), [s2] (const ItemOutcome& o) { return o.state == s2; }); };
    summary.set ("items", (std::int64_t) plan.items.size());
    summary.set ("done", count (ItemState::done));
    summary.set ("failed", count (ItemState::failed));
    summary.set ("skipped", count (ItemState::skipped));
    m.set ("summary", std::move (summary));
    return json::write (m) + "\n";
}

namespace {
/** 8-4-4-4-12 hexadecimal digits (export_jobs.uuid). */
bool isUuid (std::string_view s)
{
    if (s.size() != 36) return false;
    for (std::size_t i = 0; i < s.size(); ++i)
    {
        const char c = s[i];
        if (i == 8 || i == 13 || i == 18 || i == 23) { if (c != '-') return false; }
        else if (! ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) return false;
    }
    return true;
}

Status writeWholeFile (ExportFs& fs, const fs::path& p, const std::string& text)
{
    auto f = fs.createFile (p);
    if (! f) return f.status();
    if (auto s = (*f)->write (text.data(), text.size()); ! s.ok()) return s;
    if (auto s = (*f)->sync(); ! s.ok()) return s;
    return (*f)->close();
}
} // namespace

ExportReport runExport (const ExportPlan& plan, const ExportRequest& req, ExportFs& fs, ItemSource& source)
{
    ExportReport rep;
    for (const auto& p : plan.items) rep.items.push_back ({ p.index, ItemState::pending, Errc::ok, {}, {}, 0 });

    auto failJob = [&] (Status why, JobState state = JobState::failed)
    {
        rep.state = state;
        rep.destinationError = std::move (why);
        for (auto& o : rep.items)
            if (o.state != ItemState::failed && o.state != ItemState::skipped)
            {
                o.state = ItemState::cancelled;
                o.outputSha256.clear();
                o.outputBytes = 0;
            }
        rep.extraFiles.clear();
        return rep;
    };

    const Preflight pf = preflight (plan, req.destinationParent, req.kind, req.guard, fs);
    rep.target = pf.target;
    if (! pf.status.ok() && pf.status.code != Errc::destinationExists) return failJob (pf.status);
    bool replacing = false;
    if (pf.targetExists)
    {
        if (! req.replace || req.replace->target != pf.target) return failJob (pf.status);
        if (req.replace->digest != pf.existingDigest)
            return failJob (Status::failure (Errc::confirmationStale, pathToUtf8 (pf.target) + " changed after the replace was confirmed"));
        replacing = true;
    }
    if (! isUuid (req.jobId)) return failJob (Status::failure (Errc::ioError, "the job id must be a UUID (export_jobs.uuid)"));

    const fs::path parent = pf.target.parent_path();
    const fs::path staging = parent / utf8ToPath (stagingPrefix + req.jobId);
    if (fs.exists (staging)) return failJob (Status::failure (Errc::ioError, "staging path already exists: " + pathToUtf8 (staging)));
    const fs::path payload = staging / pf.target.filename();
    const bool beside = plan.settings.manifest == ManifestPlacement::beside;
    const fs::path besidePayload = beside ? staging / pf.besideManifest.filename() : fs::path();

    // The staging folder and its marker come first: from here on, whatever happens, start-up cleanup can
    // recognise the folder as ours.
    if (auto s = fs.createDirectory (staging); ! s.ok()) return failJob (s);
    {
        json::Value marker = json::Value::object();
        marker.set ("format", stagingMarkerFormat);
        marker.set ("job_id", req.jobId);
        marker.set ("target", pathToUtf8 (pf.target.filename()));
        marker.set ("kind", req.kind == TargetKind::zip ? "zip" : "folder");
        marker.set ("created_at", req.createdAt);
        marker.set ("app_version", req.appVersion);
        if (auto s = writeWholeFile (fs, staging / stagingMarkerName, json::write (marker) + "\n"); ! s.ok())
        {
            if (! fs.removeTree (staging).ok() || fs.exists (staging)) rep.leftover = staging;
            return failJob (s);
        }
    }

    std::unique_ptr<Sink> sink;
    if (req.kind == TargetKind::zip) sink = std::make_unique<ZipSink> (fs, payload, plan, dosTimestampFromIso (req.createdAt));
    else sink = std::make_unique<FolderSink> (fs, payload, plan);

    bool keepStaging = false;   // set when the staging folder holds the user's previous export
    auto abort = [&] (Status why, JobState state = JobState::failed)
    {
        (void) sink->discard();
        if (keepStaging || ! fs.removeTree (staging).ok() || fs.exists (staging)) rep.leftover = staging;
        return failJob (std::move (why), state);
    };
    auto cancelled = [&] { return req.cancel && req.cancel->cancelled(); };

    if (auto s = sink->open(); ! s.ok()) return abort (s);

    std::vector<char> buffer (std::max<std::size_t> (req.chunkBytes, 4096));
    for (const auto& p : plan.items)
    {
        if (cancelled()) return abort (Status::failure (Errc::cancelled, "cancelled"), JobState::cancelled);
        ItemOutcome& o = rep.items[p.index];
        if (p.skipped)
        {
            const bool unavailable = p.skipReason.rfind ("item unavailable", 0) == 0;
            o.state = unavailable ? ItemState::failed : ItemState::skipped;
            o.code = unavailable ? Errc::notFound : Errc::ok;
            o.detail = p.skipReason;
            continue;
        }
        if (p.method == PlannedItem::Method::copy && req.requireSourceHash && p.info.sourceContentHash.empty())
        {
            o.state = ItemState::failed; o.code = Errc::sourceChanged; o.detail = "no pinned content hash to verify the source against";
            continue;
        }
        auto in = source.open (p);
        if (! in)
        {
            o.state = ItemState::failed; o.code = in.error().code; o.detail = in.error().detail;
            continue;
        }
        if (auto s = sink->beginItem (p.relativePath); ! s.ok()) return abort (s);
        Xxh3Stream xh;
        Sha256 sha;
        std::uint64_t bytes = 0;
        bool itemFailed = false;
        while (true)
        {
            auto n = (*in)->read (buffer.data(), buffer.size());
            if (! n)
            {
                sink->abandonItem();
                o.state = ItemState::failed; o.code = Errc::sourceMissing; o.detail = "read failed: " + n.error().detail;
                itemFailed = true;
                break;
            }
            if (*n == 0) break;
            if (cancelled()) { sink->abandonItem(); return abort (Status::failure (Errc::cancelled, "cancelled"), JobState::cancelled); }
            xh.update (buffer.data(), *n);
            sha.update (buffer.data(), *n);
            bytes += *n;
            if (auto s = sink->write (buffer.data(), *n); ! s.ok()) { sink->abandonItem(); return abort (s); }
        }
        if (itemFailed) continue;
        if (p.method == PlannedItem::Method::copy && ! p.info.sourceContentHash.empty()
            && xh.digest().hex() != lowerHex (p.info.sourceContentHash))
        {
            sink->abandonItem();
            o.state = ItemState::failed; o.code = Errc::sourceChanged;
            o.detail = "content hash " + xh.digest().hex() + " differs from the planned " + lowerHex (p.info.sourceContentHash);
            continue;
        }
        if (auto s = sink->endItem(); ! s.ok()) { sink->abandonItem(); return abort (s); }
        const auto digest = sha.digest();
        o.state = ItemState::done;
        o.outputSha256 = toHex (digest.data(), digest.size());
        o.outputBytes = bytes;
    }

    // Programs (SFZ, Decent Sampler) from the items actually written.
    if (req.extraFiles)
        for (auto& x : req.extraFiles (plan, rep.items))
        {
            if (auto s = sink->beginItem (x.relativePath); ! s.ok()) return abort (s);
            if (auto s = sink->write (x.content.data(), x.content.size()); ! s.ok()) { sink->abandonItem(); return abort (s); }
            if (auto s = sink->endItem(); ! s.ok()) { sink->abandonItem(); return abort (s); }
            ExtraFileOutcome out;
            out.relativePath = x.relativePath;
            out.kind = x.kind;
            out.zones = x.zones;
            out.notes = x.notes;
            out.outputBytes = x.content.size();
            out.outputSha256 = sha256Hex (x.content);
            rep.extraFiles.push_back (std::move (out));
        }

    rep.manifestJson = buildManifest (plan, rep.items, req, rep.extraFiles);
    if (plan.settings.manifest == ManifestPlacement::inside)
    {
        if (auto s = sink->beginItem (manifestFileName); ! s.ok()) return abort (s);
        if (auto s = sink->write (rep.manifestJson.data(), rep.manifestJson.size()); ! s.ok()) { sink->abandonItem(); return abort (s); }
        if (auto s = sink->endItem(); ! s.ok()) { sink->abandonItem(); return abort (s); }
    }
    if (auto s = sink->finish(); ! s.ok()) return abort (s);
    if (beside)
        if (auto s = writeWholeFile (fs, besidePayload, rep.manifestJson); ! s.ok()) return abort (s);
    if (auto s = fs.syncDirectory (staging); ! s.ok()) return abort (s);
    if (cancelled()) return abort (Status::failure (Errc::cancelled, "cancelled"), JobState::cancelled);

    // Commit. The previous export (if confirmed for replacing) is moved aside into the staging folder,
    // the new payload is renamed into place, the manifest beside it last; any failure puts things back.
    const fs::path aside = staging / "replaced";
    std::vector<std::pair<fs::path, fs::path>> movedAside;   // original place, place in staging
    auto restoreAside = [&]
    {
        bool allBack = true;
        for (auto it = movedAside.rbegin(); it != movedAside.rend(); ++it)
            if (fs.exists (it->first) || ! fs.renameNoReplace (it->second, it->first).ok()) allBack = false;
        if (! allBack) keepStaging = true;   // the user's previous export is still in the staging folder
        movedAside.clear();
    };
    if (replacing)
    {
        if (auto s = fs.createDirectory (aside); ! s.ok()) return abort (s);
        for (const auto& old : { pf.target, pf.besideManifest })
        {
            if (old.empty() || ! fs.exists (old)) continue;
            const auto to = aside / old.filename();
            if (auto s = fs.renameNoReplace (old, to); ! s.ok()) { restoreAside(); return abort (s); }
            movedAside.push_back ({ old, to });
        }
    }
    if (auto s = fs.renameNoReplace (payload, pf.target); ! s.ok()) { restoreAside(); return abort (s); }
    if (beside)
        if (auto s = fs.renameNoReplace (besidePayload, pf.besideManifest); ! s.ok())
        {
            (void) fs.renameNoReplace (pf.target, payload);
            restoreAside();
            return abort (s);
        }
    // Committed: what was moved aside may now go (the user confirmed replacing it).
    if (auto s = writeWholeFile (fs, staging / "committed", req.jobId + "\n"); ! s.ok()) keepStaging = true;
    if (keepStaging || ! fs.removeTree (staging).ok() || fs.exists (staging)) rep.leftover = staging;
    (void) fs.syncDirectory (parent);

    rep.state = rep.count (ItemState::failed) > 0 ? JobState::completedWithErrors : JobState::completed;
    return rep;
}

StagingCleanupReport cleanUpStaging (const std::vector<fs::path>& destinations, const std::set<std::string>& running,
                                     const LibraryGuard& guard, ExportFs& efs)
{
    StagingCleanupReport rep;
    NameRules rules = NameRules::forFs (TargetFs::apfs);
    rules.caseInsensitive = true;
    std::set<fs::path> seen;
    for (const auto& d : destinations)
    {
        auto dir = efs.resolve (d);
        if (! dir || ! efs.isDirectory (*dir)) { rep.left.push_back ({ d, "not a folder" }); continue; }
        if (! seen.insert (*dir).second) continue;
        bool inLibrary = false;
        for (const auto& lib : guard.libraryRoots)
        {
            auto l = efs.resolve (lib);
            if (pathWithin (*dir, l ? *l : lib, rules)) inLibrary = true;
        }
        if (inLibrary) { rep.left.push_back ({ *dir, "inside a registered library: never cleaned by export" }); continue; }
        std::error_code ec;
        for (auto& child : fs::directory_iterator (*dir, ec))
        {
            const auto name = pathToUtf8 (child.path().filename());
            if (name.rfind (stagingPrefix, 0) != 0) continue;   // not ours: not even listed
            const std::string id = name.substr (std::string (stagingPrefix).size());
            const auto st = child.symlink_status (ec);
            if (fs::is_symlink (st)) { rep.left.push_back ({ child.path(), "a link, not a staging folder" }); continue; }
            if (! fs::is_directory (st) || ! isUuid (id)) { rep.left.push_back ({ child.path(), "not a staging folder of this app" }); continue; }
            const auto markerPath = child.path() / stagingMarkerName;
            if (! fs::is_regular_file (fs::symlink_status (markerPath, ec))) { rep.left.push_back ({ child.path(), "no marker file" }); continue; }
            std::ifstream in (markerPath, std::ios::binary);
            std::stringstream text;
            text << in.rdbuf();
            auto marker = json::parse (text.str());
            if (! marker || (*marker)["format"].asString() != stagingMarkerFormat || (*marker)["job_id"].asString() != id)
            {
                rep.left.push_back ({ child.path(), "the marker does not name this job" });
                continue;
            }
            if (running.count (id)) { rep.left.push_back ({ child.path(), "the job is running" }); continue; }
            if (fs::exists (child.path() / "replaced") && ! fs::exists (child.path() / "committed"))
            {
                rep.left.push_back ({ child.path(), "holds a previous export moved aside by an interrupted replace; restore it by hand" });
                continue;
            }
            if (auto s = efs.removeTree (child.path()); ! s.ok() || fs::exists (child.path()))
                rep.left.push_back ({ child.path(), "could not be removed: " + s.detail });
            else
                rep.removed.push_back (child.path());
        }
    }
    return rep;
}

} // namespace sv::exp

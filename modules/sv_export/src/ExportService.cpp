#include "sv/export/ExportService.h"

#include "sv/audio_io/PcmReader.h"
#include "sv/core/Embedded.h"
#include "sv/core/Json.h"
#include "sv/core/Util.h"
#include "sv/db/Database.h"
#include "sv/editor/RecipeStore.h"
#include "sv/export/DatabaseCatalogue.h"
#include "sv/export/Persistence.h"
#include "sv/export/Profiles.h"
#include "sv/export/Rendering.h"
#include "sv/library/Library.h"
#include "sv/library/NameParser.h"
#include "sv/recipe/RecipeIO.h"
#include "sv/render/Renderer.h"
#include "sv/virtual/CollectionStore.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iterator>
#include <set>

SV_DECLARE_EMBEDDED (export_profiles)

namespace sv::exp {

namespace fs = std::filesystem;

// ---- profiles --------------------------------------------------------------------------------------------

std::string profileScreenLabel (const ProfileChoice& p)
{
    if (p.verified() || p.kind == "generic") return {};
    return p.device() ? "Untested on the device" : "Untested in a player";
}

std::string profileUnverifiedIssueCode (const ProfileChoice& p)
{
    if (p.verified() || p.kind == "generic") return {};
    return p.device() ? unverifiedIssueCode : formatUnverifiedIssueCode;
}

std::string profileUnverifiedNote (const ProfileChoice& p)
{
    if (p.verified() || p.kind == "generic") return {};
    const std::string facts = std::to_string (p.factsToVerify) + " of its " + std::to_string (p.facts) + " facts are still to verify";
    return p.device() ? p.name + " " + p.version + ": untested on the device; " + facts + ", and Sonic Vault does not claim that this export loads"
                      : p.name + " " + p.version + ": untested in a player; " + facts + ", and Sonic Vault does not claim that a player reads this export as intended";
}

const std::vector<ProfileChoice>& builtInProfiles()
{
    static const std::vector<ProfileChoice> all = []
    {
        std::vector<ProfileChoice> v;
        for (const auto* f = embedded::export_profiles::all(); f->name != nullptr; ++f)
        {
            const std::string_view text (reinterpret_cast<const char*> (f->data), f->size);
            auto j = json::parse (text);
            if (! j || (*j)["format"].asString() != "export-profile/1.0") continue;   // the JSON schema itself
            ProfileChoice p;
            p.id = (*j)["id"].asString();
            p.name = (*j)["name"].asString();
            p.version = (*j)["version"].asString();
            p.kind = (*j)["kind"].asString();
            p.status = (*j)["status"].asString();
            p.compatibility = (*j)["compatibility"]["status"].asString();
            for (const auto& [key, fact] : (*j)["facts"].members())
            {
                ++p.facts;
                if (fact["status"].asString() != "verified") ++p.factsToVerify;
            }
            p.json = std::string (text);
            v.push_back (std::move (p));
        }
        std::sort (v.begin(), v.end(), [] (const ProfileChoice& a, const ProfileChoice& b)
        {
            if ((a.id == "generic-folder") != (b.id == "generic-folder")) return a.id == "generic-folder";
            if (a.device() != b.device()) return ! a.device();   // formats before devices
            return a.name < b.name;
        });
        return v;
    }();
    return all;
}

const ProfileChoice* findProfile (const std::string& id)
{
    for (const auto& p : builtInProfiles()) if (p.id == id) return &p;
    return nullptr;
}

Result<ExportSettings> settingsForProfile (const std::string& profileId, const ExportSettings& base)
{
    const auto* p = findProfile (profileId);
    if (! p) return fail (errc::invalidProfile, "no built-in profile '" + profileId + "'");
    return settingsFromProfile (p->json, base);
}

// ---- method text -----------------------------------------------------------------------------------------

namespace {

std::string khz (double hz)
{
    const double k = hz / 1000.0;
    char b[32];
    if (std::fabs (k - std::round (k)) < 1e-9) std::snprintf (b, sizeof b, "%d", (int) std::lround (k));
    else std::snprintf (b, sizeof b, "%.2f", k);
    std::string s (b);
    while (s.find ('.') != std::string::npos && (s.back() == '0' || s.back() == '.')) { const bool dot = s.back() == '.'; s.pop_back(); if (dot) break; }
    return s;
}

std::string depthText (int bits, bool isFloat) { return isFloat ? std::to_string (bits) + "-bit float" : std::to_string (bits) + "-bit"; }

} // namespace

std::string methodText (const PlannedItem& p, const AudioTarget& target)
{
    if (p.skipped) return "not exported: " + p.skipReason;
    if (p.method == PlannedItem::Method::copy) return "copied as it is";
    const auto f = outputFormatFor (p, target);
    // What is done about dither is said for every file written as integers (D-55): applied (once, by the
    // last step), switched off, or not needed because the samples are exact at this word length.
    const std::string dither = f.isFloat ? std::string() : f.dither == "tpdf" ? ", TPDF dither"
                             : reducesWordLength (p, f) ? ", dither off" : ", no dither (exact)";
    const auto word = wordLengthNote (p, target);
    if (p.info.ref.kind == ItemRef::Kind::virtualSample) return "rendered from its recipe" + (word.empty() ? "" : ", " + word) + dither;
    std::vector<std::string> parts;
    if (std::fabs (f.sampleRate - p.info.sampleRate) > 1e-9) parts.push_back (khz (p.info.sampleRate) + " \xE2\x86\x92 " + khz (f.sampleRate) + " kHz");
    if (! word.empty()) parts.push_back (word);
    else if (f.bitDepth != p.info.bitDepth || f.isFloat != p.info.isFloat)
        parts.push_back (depthText (p.info.bitDepth, p.info.isFloat) + " \xE2\x86\x92 " + depthText (f.bitDepth, f.isFloat));
    if (f.channels != p.info.channels) parts.push_back (std::to_string (p.info.channels) + " \xE2\x86\x92 " + std::to_string (f.channels) + " ch");
    if (f.container != p.info.container) parts.push_back (p.info.container + " \xE2\x86\x92 " + f.container);
    std::string s = "converted";
    for (std::size_t i = 0; i < parts.size(); ++i) s += (i == 0 ? " " : ", ") + parts[i];
    return s + dither;
}

// ---- scopes of the app's own ------------------------------------------------------------------------------

namespace {

/** A tree in memory: a selection (one node with the items) or a library folder (its sub-folders as nodes). */
class MemoryStore final : public contracts::CollectionStore
{
public:
    NodeId add (std::string name, std::optional<NodeId> parent, NodeKind kind)
    {
        const NodeId id { (std::int64_t) nodes_.size() + 1 };
        Node n;
        n.info.id = id;
        n.info.uuid = "scope-" + std::to_string (id.value);
        n.info.parent = parent;
        n.info.kind = kind;
        n.info.name = std::move (name);
        if (parent) { n.info.position = (int) nodes_[(std::size_t) parent->value - 1].children.size(); nodes_[(std::size_t) parent->value - 1].children.push_back (id); }
        else { n.info.position = (int) roots_.size(); roots_.push_back (id); }
        nodes_.push_back (std::move (n));
        return id;
    }
    void addItem (NodeId n, ItemRef r) { nodes_[(std::size_t) n.value - 1].items.push_back (r); }
    Result<std::vector<NodeId>> children (std::optional<NodeId> parent) const override
    {
        if (! parent) return roots_;
        if (! valid (*parent)) return fail (errc::notFound, "no such node");
        return nodes_[(std::size_t) parent->value - 1].children;
    }
    Result<std::vector<ItemRef>> items (NodeId node) const override
    {
        if (! valid (node)) return fail (errc::notFound, "no such node");
        return nodes_[(std::size_t) node.value - 1].items;
    }
    Result<NodeInfo> info (NodeId node) const override
    {
        if (! valid (node)) return fail (errc::notFound, "no such node");
        return nodes_[(std::size_t) node.value - 1].info;
    }

private:
    struct Node { NodeInfo info; std::vector<NodeId> children; std::vector<ItemRef> items; };
    bool valid (NodeId n) const { return n.value >= 1 && n.value <= (std::int64_t) nodes_.size(); }
    std::vector<Node> nodes_;
    std::vector<NodeId> roots_;
};

std::string folderName (db::Database& db, std::int64_t libraryId, std::string relPath)
{
    while (! relPath.empty() && relPath.back() == '/') relPath.pop_back();
    if (! relPath.empty()) return relPath.substr (relPath.rfind ('/') == std::string::npos ? 0 : relPath.rfind ('/') + 1);
    for (const auto& l : library::listLibraries (db, false)) if (l.id == libraryId) return l.name;
    return {};
}

/** Why the converter would refuse to write this item in the pack's format (empty: it would not), with what would work.
 *  The renderer's own rules decide (resolveConversionSettings, as convert() applies them); only the words are ours. */
std::string conversionProblem (const PlannedItem& item, const AudioTarget& audio)
{
    const auto& i = item.info;
    if (item.method != PlannedItem::Method::render || i.sampleRate <= 0 || i.channels <= 0) return {};
    const auto f = outputFormatFor (item, audio);
    auto settings = renderSettingsFor (f);
    if (audio.channels == 1) settings.channels = 0;      // mono has its own reason (monoNotAvailableReason)
    const auto refused = render::resolveConversionSettings (settings, (int) i.sampleRate, i.channels, {});
    if (refused) return {};
    const bool original = i.ref.kind == ItemRef::Kind::sample;
    const std::string keepAll = original ? ", or keep every file exactly as it is" : "";
    const auto offered = [&] (double hz) { return std::find (std::begin (render::exportRates), std::end (render::exportRates), hz) != std::end (render::exportRates); };
    if (f.sampleRate != i.sampleRate)
    {
        if (! offered (f.sampleRate))
            return "it is " + khz (i.sampleRate) + " kHz and cannot be converted to " + khz (f.sampleRate) + " kHz; choose 44.1, 48 or 96 kHz, or keep its sample rate";
        if (i.sampleRate < render::minConvertSourceRate || i.sampleRate > render::maxConvertSourceRate)
            return "it is " + khz (i.sampleRate) + " kHz, and only files of 8 to 192 kHz can be converted to another rate; keep its sample rate" + keepAll;
    }
    const bool word = f.isFloat ? f.bitDepth == 32 : f.bitDepth == 16 || f.bitDepth == 24 || f.bitDepth == 32;
    if (! word)
        return (f.bitDepth > 0 ? "it is " + depthText (f.bitDepth, f.isFloat) + ", which cannot be written to a new file" : "a new file made from ." + i.container + " needs a bit depth")
               + "; choose a bit depth of 16 or 24" + keepAll;
    return refused.error().message;
}

/** Every sample of a library folder and its sub-folders that the scanner did not reject, as nodes per folder. */
Result<NodeId> buildFolderScope (db::Database& db, const ExportScope& scope, MemoryStore& store)
{
    std::string prefix = scope.relPath;
    while (! prefix.empty() && prefix.back() == '/') prefix.pop_back();
    std::string label = scope.label;
    if (label.empty()) label = folderName (db, scope.libraryId, prefix);
    const auto root = store.add (label.empty() ? std::string ("Library folder") : label, std::nullopt, NodeKind::folder);
    auto st = db.prepare ("SELECT id, rel_path FROM sample_files WHERE library_id = ?1"
                          " AND status NOT IN ('corrupt', 'unsupported', 'quarantined', 'trashed')"
                          " AND (?2 = '' OR substr (rel_path, 1, length (?2) + 1) = ?2 || '/') ORDER BY rel_path");
    st.bind (1, scope.libraryId).bind (2, prefix);
    std::map<std::string, NodeId> folders { { std::string(), root } };
    std::size_t count = 0;
    while (st.step())
    {
        std::string rel = st.text (1);
        if (! prefix.empty()) rel = rel.substr (prefix.size() + 1);
        const auto slash = rel.rfind ('/');
        const std::string dir = slash == std::string::npos ? std::string() : rel.substr (0, slash);
        // the folder's node, and its parents', made in path order
        NodeId at = root;
        std::string walked;
        std::size_t from = 0;
        while (from < dir.size())
        {
            const auto next = dir.find ('/', from);
            const auto part = dir.substr (from, next == std::string::npos ? std::string::npos : next - from);
            walked += (walked.empty() ? "" : "/") + part;
            auto it = folders.find (walked);
            if (it == folders.end()) it = folders.emplace (walked, store.add (part, at, NodeKind::folder)).first;
            at = it->second;
            if (next == std::string::npos) break;
            from = next + 1;
        }
        store.addItem (at, { ItemRef::Kind::sample, st.int64 (0) });
        ++count;
    }
    if (count == 0) return fail (errc::notFound, "the folder holds no sample that can be exported");
    return root;
}

std::vector<fs::path> libraryRootsOf (db::Database& db)
{
    std::vector<fs::path> roots;
    for (const auto& l : library::listLibraries (db, false)) roots.push_back (l.root);
    return roots;
}

std::string issueLine (const PlanIssue& i, const ExportPlan& plan)
{
    std::string s = i.detail;
    if (i.item && *i.item < plan.items.size()) s = "'" + plan.items[*i.item].info.name + "': " + s;
    return s;
}

std::vector<ProgramOptions> programOptions (const std::vector<ProgramFormat>& formats)
{
    std::vector<ProgramOptions> v;
    for (auto f : formats) { ProgramOptions o; o.format = f; v.push_back (o); }
    return v;
}

/** Why a file that is not there is not there: its library is not connected, or it is missing (empty). */
std::string whyGone (const PlannedItem& item, const std::vector<fs::path>& roots, const NameRules& rules, ExportFs& fsys)
{
    for (const auto& root : roots)
        if (pathWithin (item.info.sourcePath, root, rules) && ! fsys.exists (root)) return "its library is not connected";
    return {};
}

/** ExportRequest::sourceProblem: what the disk says of an item's source now. The bytes themselves are compared as they are read. */
std::optional<Error> sourceProblemNow (const PlannedItem& item, const std::vector<fs::path>& roots, const NameRules& rules, ExportFs& fsys)
{
    if (! fsys.exists (item.info.sourcePath)) return fail (errc::sourceMissing, whyGone (item, roots, rules, fsys));
    const auto listed = fsys.list (item.info.sourcePath);
    if (listed && listed->size() == 1 && ! (*listed)[0].isDirectory && item.info.bytes > 0 && (*listed)[0].size != item.info.bytes)
        return fail (errc::sourceChanged, "it is not as long as it was; scan its library again");
    return std::nullopt;
}

/** The samples whose file is not there now, and why. `roots`: the registered libraries. */
std::map<std::size_t, std::string> unavailableItems (const ExportPlan& plan, const std::vector<fs::path>& roots, ExportFs& fsys)
{
    std::map<std::size_t, std::string> out;
    for (std::size_t k = 0; k < plan.items.size(); ++k)
    {
        const auto& item = plan.items[k];
        if (item.skipped)
        {
            if (item.skipReason.rfind ("item unavailable", 0) == 0) out[k] = "it is no longer in the library";
            continue;
        }
        const bool there = fsys.exists (item.info.sourcePath);
        if (there && item.info.online) continue;
        const auto gone = there ? std::string() : whyGone (item, roots, plan.settings.rules, fsys);
        out[k] = there ? "the last scan did not find it; scan its library again" : gone.empty() ? "its file is missing" : gone;
    }
    return out;
}

/** Takes them out of the plan: nothing is written for them, and the manifest and the report say why. */
void leaveOut (ExportPlan& plan, std::map<std::size_t, std::string> which)
{
    for (std::size_t k = 0; k < plan.items.size(); ++k)       // the further places of a sample that would have been written once go with it
        if (auto& same = plan.items[k].sameAs; same && which.count (*same)) { which[k] = which[*same]; same.reset(); }
    plan.issues.erase (std::remove_if (plan.issues.begin(), plan.issues.end(), [&] (const PlanIssue& i) { return i.item && which.count (*i.item) && i.severity == PlanIssue::Severity::warning; }), plan.issues.end());
    for (const auto& [k, why] : which)
    {
        auto& item = plan.items[k];
        if (! item.skipped) plan.estimatedBytes -= std::min (plan.estimatedBytes, item.estimatedBytes);
        item.skipped = true;
        item.skipReason = why + " (left out)";
        plan.issues.push_back ({ PlanIssue::Severity::warning, "left-out", "'" + (item.info.name.empty() ? std::string ("a sample") : item.info.name) + "' is left out: " + why, k });
    }
    if (plan.settings.keepEmptyFolders) return;
    std::vector<std::string> kept;
    for (auto& folder : plan.folders)
    {
        if (std::any_of (plan.items.begin(), plan.items.end(), [&] (const PlannedItem& i) { return ! i.skipped && (i.folder == folder || i.folder.rfind (folder + "/", 0) == 0); }))
        {
            kept.push_back (std::move (folder));
            continue;
        }
        ++plan.emptyFolders;                                  // nothing is left to go into it
        plan.emptyFolderNames.push_back (std::move (folder));
    }
    plan.folders = std::move (kept);
}

/** Counts the items the exporter opens (each is written next), for the progress. */
class CountingSource final : public ItemSource
{
public:
    CountingSource (ItemSource& inner, ExportProgress& p, std::function<int()> renders) : inner_ (inner), progress_ (p), renders_ (std::move (renders)) {}
    Result<std::unique_ptr<InputFile>> open (const PlannedItem& item) override
    {
        auto r = inner_.open (item);
        progress_.done.fetch_add (1);
        progress_.renders.store (renders_());
        return r;
    }
    std::vector<std::string> notesFor (const PlannedItem& item) const override { return inner_.notesFor (item); }
private:
    ItemSource& inner_;
    ExportProgress& progress_;
    std::function<int()> renders_;
};

void insertJobRows (db::Database& db, const ExportJobRow& job, const std::vector<ExportItemRow>& items)
{
    db::Transaction t (db);
    db.prepare ("INSERT INTO export_jobs (uuid, source_node_id, destination_path, settings_json, state, started_at, finished_at, report_json)"
                " VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8)")
        .bind (1, job.uuid).bindOpt (2, job.sourceNodeId).bind (3, job.destinationPath).bind (4, job.settingsJson).bind (5, job.state)
        .bindOpt (6, job.startedAt).bindOpt (7, job.finishedAt).bindOpt (8, job.reportJson).exec();
    const auto jobId = db.lastInsertId();
    for (const auto& r : items)
    {
        auto st = db.prepare ("INSERT INTO export_items (job_id, item_kind, sample_id, virtual_id, recipe_hash, method, output_rel_path, state,"
                              " error_code, error_detail, output_hash, output_bytes) VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11, ?12)");
        st.bind (1, jobId).bind (2, r.itemKind).bindOpt (3, r.sampleId).bindOpt (4, r.virtualId);
        if (r.recipeHash) st.bindBlob (5, r.recipeHash->data(), r.recipeHash->size()); else st.bindNull (5);
        st.bind (6, r.method).bind (7, r.outputRelPath).bind (8, r.state).bindOpt (9, r.errorCode).bindOpt (10, r.errorDetail);
        if (r.outputHash) st.bindBlob (11, r.outputHash->data(), r.outputHash->size()); else st.bindNull (11);
        st.bindOpt (12, r.outputBytes);
        st.exec();
    }
    t.commit();
}

void finishJobRows (db::Database& db, const ExportJobRow& job, const std::vector<ExportItemRow>& items)
{
    db::Transaction t (db);
    db.prepare ("UPDATE export_jobs SET state = ?2, finished_at = ?3, report_json = ?4 WHERE uuid = ?1")
        .bind (1, job.uuid).bind (2, job.state).bindOpt (3, job.finishedAt).bindOpt (4, job.reportJson).exec();
    auto q = db.prepare ("SELECT id FROM export_jobs WHERE uuid = ?1");
    q.bind (1, job.uuid);
    if (! q.step()) throw std::runtime_error ("the job row has gone");
    const auto jobId = q.int64 (0);
    db.prepare ("DELETE FROM export_items WHERE job_id = ?1").bind (1, jobId).exec();
    for (const auto& r : items)
    {
        auto st = db.prepare ("INSERT INTO export_items (job_id, item_kind, sample_id, virtual_id, recipe_hash, method, output_rel_path, state,"
                              " error_code, error_detail, output_hash, output_bytes) VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11, ?12)");
        st.bind (1, jobId).bind (2, r.itemKind).bindOpt (3, r.sampleId).bindOpt (4, r.virtualId);
        if (r.recipeHash) st.bindBlob (5, r.recipeHash->data(), r.recipeHash->size()); else st.bindNull (5);
        st.bind (6, r.method).bind (7, r.outputRelPath).bind (8, r.state).bindOpt (9, r.errorCode).bindOpt (10, r.errorDetail);
        if (r.outputHash) st.bindBlob (11, r.outputHash->data(), r.outputHash->size()); else st.bindNull (11);
        st.bindOpt (12, r.outputBytes);
        st.exec();
    }
    t.commit();
}

std::vector<QaTarget> qaTargets (const ExportOptions& o)
{
    std::vector<QaTarget> t { qaTargetForFs (o.settings.rules.fs) };
    if (const auto* p = findProfile (o.profileId); p && p->device())
        if (auto pt = qaTargetFromProfile (p->json)) t.push_back (std::move (*pt));
    return t;
}

} // namespace

// ---- the service ------------------------------------------------------------------------------------------

ExportService::ExportService (ExportServiceConfig c) : config_ (std::move (c)) {}
ExportService::~ExportService() = default;

Result<std::unique_ptr<ExportService>> ExportService::open (ExportServiceConfig c)
{
    std::unique_ptr<ExportService> s (new ExportService (std::move (c)));
    RenderCacheConfig rc;
    rc.cacheRoot = s->config_.cacheRoot;
    rc.keptRoot = s->config_.keptRoot;
    rc.indexDir = s->config_.indexDir;
    rc.budgetBytes = s->config_.cacheBudgetBytes;
    try
    {
        auto db = db::Database::open (s->config_.database, db::Database::Mode::readOnly);
        rc.libraryRoots = libraryRootsOf (*db);
    }
    catch (const std::exception& e) { return fail (errc::ioError, std::string ("library database: ") + e.what()); }
    auto cache = RenderCache::open (rc);
    if (! cache) return cache.error();
    s->cache_ = std::move (*cache);
    // Previews of a selection or folder belong to the sheet that made them; a sheet that never closed (the app
    // stopped) left its pins: they are released now, as the store drops export jobs' pins at start-up.
    std::set<std::string> stale;
    for (const auto& e : s->cache_->indexed())
        for (const auto& pin : e.entry.pins)
            if (pin.kind == contracts::PinOwner::Kind::packProject && pin.ref.rfind ("session-", 0) == 0) stale.insert (pin.ref);
    for (const auto& ref : stale) s->cache_->releaseOwner ({ contracts::PinOwner::Kind::packProject, ref });
    s->recoverInterruptedExports();
    return s;
}

std::unique_ptr<ExportFs> ExportService::newFs() const { return config_.makeFs ? config_.makeFs() : makeRealExportFs(); }

// Start-up recovery (export-transaction/1; D-55). An export job still "running" in the library database was being
// written when the app stopped. Its staging folder at its destination is put right (rolled back before the commit
// point, tidied after it: cleanUpStaging), and the job is recorded as failed with what was found. Never completed:
// nothing read it back. A destination that is not there now (a card not plugged in) is tried again at the next
// start: such a job is recorded as failed with "recovery": "pending".
void ExportService::recoverInterruptedExports()
{
    try
    {
        auto db = db::Database::open (config_.database);
        struct Job { std::int64_t id; std::string uuid; fs::path destination; };
        std::vector<Job> jobs;
        {
            auto st = db->prepare ("SELECT id, uuid, destination_path FROM export_jobs WHERE state = 'running'"
                                   " OR (state = 'failed' AND report_json LIKE '%\"recovery\":\"pending\"%') ORDER BY id");
            while (st.step()) jobs.push_back ({ st.int64 (0), st.text (1), utf8ToPath (st.text (2)) });
        }
        if (jobs.empty()) return;
        std::vector<fs::path> destinations;
        for (const auto& j : jobs) destinations.push_back (j.destination);
        auto fsys = newFs();
        LibraryGuard guard;
        guard.libraryRoots = libraryRootsOf (*db);
        const auto cleaned = cleanUpStaging (destinations, {}, guard, *fsys);
        for (const auto& j : jobs)
        {
            RecoveredJob r;
            r.jobUuid = j.uuid;
            r.destination = j.destination;
            std::error_code ec;
            const auto found = std::find_if (cleaned.recovered.begin(), cleaned.recovered.end(), [&] (const StagingRecovery& x) { return x.jobId == j.uuid; });
            if (! fs::is_directory (j.destination, ec))
            {
                r.outcome = "pending";
                r.detail = "the app stopped while this export was being written, and its destination is not available now; "
                           "what was half-written there is put right when the destination is seen again";
            }
            else if (found == cleaned.recovered.end())
            {
                r.outcome = "none_found";
                r.detail = "the app stopped while this export was being written; nothing unfinished was found at its destination. "
                           "If a pack is there, it was not read back: export again to have it checked";
            }
            else
            {
                r.outcome = stagingOutcomeName (found->outcome);
                switch (found->outcome)
                {
                    case StagingRecovery::Outcome::removedIncomplete:
                        r.detail = "the app stopped while this export was being written; nothing had been put at the destination, and what was half-written was removed";
                        break;
                    case StagingRecovery::Outcome::rolledBack:
                        r.detail = "the app stopped while this export was being put in place; the destination was put back as it was"
                                   + (found->restored ? " (the previous export was restored)" : std::string())
                                   + (found->detail.empty() ? std::string() : ". " + found->detail);
                        break;
                    case StagingRecovery::Outcome::committed:
                        r.detail = "the app stopped just after the pack was put in place; the pack is complete at the destination, but it was not read back "
                                   "or recorded: export again to have it checked";
                        break;
                    case StagingRecovery::Outcome::left:
                        r.outcome = "pending";
                        r.detail = "the app stopped while this export was being put in place, and it could not be put right: " + found->detail
                                   + " (" + pathToUtf8 (found->staging) + ")";
                        break;
                }
            }
            json::Value report = json::Value::object();
            report.set ("format", "export-report/1");
            report.set ("state", "failed");
            json::Value e = json::Value::object();
            e.set ("code", "interrupted");
            e.set ("detail", r.detail);
            report.set ("destination_error", std::move (e));
            report.set ("recovery", r.outcome);
            db::Transaction t (*db);
            db->prepare ("UPDATE export_jobs SET state = 'failed', finished_at = ?2, report_json = ?3 WHERE id = ?1")
                .bind (1, j.id).bind (2, nowIso()).bind (3, json::write (report)).exec();
            db->prepare ("UPDATE export_items SET state = 'cancelled' WHERE job_id = ?1 AND state = 'pending'").bind (1, j.id).exec();
            t.commit();
            recovered_.push_back (std::move (r));
        }
    }
    catch (const std::exception&) {}   // recovery is tried again at the next start; opening the service never fails for it
}

PackNameCheck checkPackName (const std::string& typed, const NameRules& rules, TargetKind kind)
{
    PackNameCheck c;
    c.typed = typed;
    if (typed.find_first_not_of (" \t\r\n") == std::string::npos) { c.problem = "Type a name for the pack."; return c; }
    auto safe = packRootName (typed, rules);
    // Only replacement characters left ("///", or a script a device's ASCII names cannot hold): no name either.
    const bool onlyReplaced = ! safe.notes.empty() && safe.text.find_first_not_of (std::string (" _") + rules.replacement) == std::string::npos;
    if (safe.nothingLeft || onlyReplaced) { c.problem = "This name has no characters a file name can use."; return c; }
    if (! safe.fits) { c.problem = "The target's limit on names leaves no room for a pack name. Choose other name rules."; return c; }
    c.outputName = safe.text + (kind == TargetKind::zip ? ".zip" : "");
    c.notes = std::move (safe.notes);
    return c;
}

Result<std::string> ExportService::suggestedPackName (const ExportScope& scope) const
{
    if (scope.kind == ExportScope::Kind::kit) return scope.kit.name;
    try
    {
        auto db = db::Database::open (config_.database, db::Database::Mode::readOnly);
        if (scope.kind != ExportScope::Kind::libraryFolder && scope.node.value != 0)
        {
            const auto vocabulary = library::Vocabulary::load (*db);
            const auto info = virt::makeDatabaseStore (*db, vocabulary)->info (scope.node);
            if (! info) return info.error();
            return info->name;
        }
        return scope.libraryId != 0 ? folderName (*db, scope.libraryId, scope.relPath) : std::string();
    }
    catch (const std::exception& e) { return fail (errc::ioError, std::string ("library database: ") + e.what()); }
}

Result<PreparedExport> ExportService::prepare (const ExportScope& scope, const ExportOptions& options) const
{
    try
    {
        auto db = db::Database::open (config_.database, db::Database::Mode::readOnly);
        PreparedExport p;
        p.scope = scope;
        p.options = options;
        if (scope.neverReplace) p.options.replace.reset();
        p.libraryRoots = libraryRootsOf (*db);
        const auto* profile = findProfile (options.profileId);
        p.profileName = profile ? profile->name + " " + profile->version + (profile->status == "draft" ? " (draft)" : "") : options.profileId;

        auto& s = p.options.settings;
        // The pack's name: the caller's, else the scope's label; a node or a library folder without one is
        // named after itself by the planner (its root node's name); a selection is "Selection".
        if (options.packName) s.pack.name = *options.packName;       // as typed; refused below when it cannot be used
        if (s.pack.name.empty()) s.pack.name = scope.label;
        if (s.pack.name.empty() && scope.kind == ExportScope::Kind::items) s.pack.name = "Selection";
        s.profileId = profile ? profile->id : std::string();
        s.profileVersion = profile ? profile->version : std::string();
        s.programFormats.clear();
        if (scope.kind == ExportScope::Kind::kit) s.programFormats.push_back (programFormatName (scope.kit.format));
        else for (auto f : options.programs) s.programFormats.push_back (programFormatName (f));

        const auto vocabulary = library::Vocabulary::load (*db);
        DatabaseCatalogue catalogue (*db);
        catalogue.setUnsaved (scope.unsaved);
        MemoryStore memory;
        std::unique_ptr<contracts::CollectionStore> organisation;
        const contracts::CollectionStore* store = &memory;
        NodeId root;
        switch (scope.kind)
        {
            case ExportScope::Kind::items:
            {
                if (scope.items.empty()) return fail (errc::invalidArgument, "nothing is selected to export");
                root = memory.add (s.pack.name.empty() ? std::string ("Selection") : s.pack.name, std::nullopt, NodeKind::packProject);
                for (const auto& r : scope.items) memory.addItem (root, r);
                break;
            }
            case ExportScope::Kind::node:
            {
                organisation = virt::makeDatabaseStore (*db, vocabulary);
                store = organisation.get();
                root = scope.node;
                p.sourceNodeId = scope.node.value;
                if (auto info = store->info (root); info && info->kind == NodeKind::packProject) p.packProjectUuid = info->uuid;
                break;
            }
            case ExportScope::Kind::libraryFolder:
            {
                auto r = buildFolderScope (*db, scope, memory);
                if (! r) return r.error();
                root = *r;
                break;
            }
            case ExportScope::Kind::kit:
                if (scope.kit.pads.empty()) return fail (errc::invalidArgument, "the kit has no pads");
                break;   // planned by planKit below
        }
        if (s.pack.name.empty() && scope.kind != ExportScope::Kind::kit)
            if (auto rootInfo = store->info (root)) s.pack.name = rootInfo->name;   // named after itself
        if (scope.kind == ExportScope::Kind::kit)
        {
            auto spec = scope.kit;
            if (options.packName && ! options.packName->empty()) spec.name = *options.packName;
            if (spec.name.empty()) spec.name = s.pack.name.empty() ? std::string ("Kit") : s.pack.name;
            p.scope.kit = spec;
            auto kp = planKit (spec, catalogue, s);
            if (! kp) return kp.error();
            p.plan = kp->plan;
            p.kit = std::move (*kp);
            for (const auto& i : p.kit->issues)
                if (i.severity == KitIssue::Severity::error) p.blockers.push_back ("kit: " + i.detail);
        }
        else
        {
            auto plan = planExport (*store, catalogue, root, s);
            if (! plan) return plan.error();
            p.plan = std::move (*plan);
        }

        auto fsys = newFs();
        p.unavailable = unavailableItems (p.plan, p.libraryRoots, *fsys);
        if (options.leaveOutUnavailable && ! p.kit) leaveOut (p.plan, p.unavailable);

        // D-59: what is refused by name, stage or format. Joined to the plan's issues after the pre-flight, which then
        // still says what it finds at the destination instead of repeating the first of these.
        std::vector<PlanIssue> refusals;
        for (auto i = p.plan.issues.begin(); i != p.plan.issues.end();)
            if (i->code == tooDeepIssueCode) { refusals.push_back (std::move (*i)); i = p.plan.issues.erase (i); } else ++i;
        // D-63 (R06-03): in the manifest and the job's report, by name.
        if (! p.plan.emptyFolderNames.empty())
        {
            const auto n = p.plan.emptyFolderNames.size();
            std::string names;
            for (const auto& f : p.plan.emptyFolderNames) names += (names.empty() ? "'" : ", '") + f + "'";
            p.plan.issues.push_back ({ PlanIssue::Severity::warning, emptyFolderIssueCode, std::to_string (n) + (n == 1 ? " empty folder is" : " empty folders are") + " not written: " + names, std::nullopt });
        }
        if (options.packName)
            if (const auto name = checkPackName (*options.packName, s.rules, options.kind); ! name.ok())
                refusals.push_back ({ PlanIssue::Severity::error, "pack-name", name.problem, std::nullopt });

        // Hardware compatibility is never claimed (D-51): said in the plan, so in the manifest and the report.
        if (profile)
            if (const auto code = profileUnverifiedIssueCode (*profile); ! code.empty())
                p.plan.issues.push_back ({ PlanIssue::Severity::warning, code, profileUnverifiedNote (*profile), std::nullopt });
        // Every program format written, once each: the kit's own, and those chosen for the pack.
        std::vector<ProgramFormat> written = options.programs;
        if (p.kit) written.push_back (p.scope.kit.format);
        for (auto format : allProgramFormats())
            if (std::find (written.begin(), written.end(), format) != written.end() && ! programFormatVerified (format))
                p.plan.issues.push_back ({ PlanIssue::Severity::warning, programUnverifiedIssueCode (format), programUnverifiedNote (format), std::nullopt });

        // D-59: what the converter would refuse, by item, before the export.
        for (const auto& item : p.plan.items)
            if (! item.skipped)
                if (const auto why = conversionProblem (item, p.plan.settings.audio); ! why.empty())
                    refusals.push_back ({ PlanIssue::Severity::error, "unsupported-settings", why, item.index });

        // The recipes exported are the ones pinned now (rule 2): each must still be the virtual sample's current one.
        editor::RecipeStore recipes (*db);
        for (const auto& item : p.plan.items)
        {
            if (item.skipped) { ++p.skipped; if (item.sameAs) ++p.writtenOnce; continue; }
            if (item.method == PlannedItem::Method::copy) { ++p.copies; continue; }
            if (item.info.ref.kind == ItemRef::Kind::sample) { ++p.conversions; continue; }
            ++p.renders;
            Result<recipe::Recipe> r = fail (errc::recipeUnavailable, "no recipe");
            if (item.info.unsavedOf) r = *scope.unsaved.at (item.info.ref.id).recipe;
            else
            {
                auto v = recipes.virtualSample (item.info.ref.id);
                if (! v) { p.blockers.push_back ("'" + item.info.name + "': " + v.error().message); continue; }
                r = recipes.recipe (v->recipeId);
            }
            if (! r) { p.blockers.push_back ("'" + item.info.name + "': its recipe cannot be read (" + r.error().message + ")"); continue; }
            if (recipe::recipeHash (*r) != item.info.recipeHash)
            {
                p.blockers.push_back ("'" + item.info.name + "' was saved again while the export was planned; plan it again");
                continue;
            }
            // D-59: what the renderer would refuse is said here, by item, not found during the export. The same checks
            // as the render's own (default options, as run() renders), without reading audio.
            const auto refused = render::checkRenderable (*r);
            for (const auto& e : refused)
            {
                auto code = e.code;
                std::replace (code.begin(), code.end(), '_', '-');
                const auto plain = render::inPlainWords (e, *r);
                refusals.push_back ({ PlanIssue::Severity::error, code, plain, item.index, plain == e.message ? std::string() : e.message });
            }
            if (refused.empty() && ! item.info.sourcePcmHash.empty() && item.info.sourcePcmHash != r->source.audioHash)
                refusals.push_back ({ PlanIssue::Severity::error, "source-changed",
                                           "this edit was made on another version of \"" + item.info.originalFileName + "\" (the file's audio has changed since); "
                                           "it is not rendered from the version that is there now", item.index });
            p.recipes[item.info.ref.id] = std::make_shared<const recipe::Recipe> (std::move (*r));
        }

        if (p.kit)
        {
            p.programPaths.push_back (kitProgramPath (p.scope.kit, *p.kit));
            for (const auto& f : p.scope.alongside) p.programPaths.push_back (f.relativePath);
        }
        else
            for (const auto& o : programOptions (options.programs))
                for (auto& path : programPaths (p.plan, o)) p.programPaths.push_back (std::move (path));

        LibraryGuard guard { p.libraryRoots };
        // An export goes only where the person chose (rule 1): no destination, or a relative one (which would
        // resolve against the process's current folder), is refused here, before the pre-flight looks at it.
        if (options.preflightChecks && (options.destination.empty() || ! options.destination.is_absolute()))
            p.preflight.status = fail (errc::destinationMissing, options.destination.empty() ? std::string ("choose the folder the pack goes into")
                                                                                             : "the destination must be a full path: " + pathToUtf8 (options.destination));
        else if (options.preflightChecks)
            p.preflight = preflight (p.plan, options.destination, options.kind, guard, *fsys, defaultAbsolutePathLimits(), p.programPaths);
        p.qa = checkPlan (p.plan, qaTargets (p.options), *fsys, options.qa);

        p.plan.issues.insert (p.plan.issues.begin(), std::make_move_iterator (refusals.begin()), std::make_move_iterator (refusals.end()));
        for (const auto& i : p.plan.issues)
            if (i.severity == PlanIssue::Severity::error) p.blockers.push_back (issueLine (i, p.plan));
        if (! isNone (p.preflight.status) && ! (p.preflight.status.code == errc::destinationExists && p.options.replace))
            p.blockers.push_back (p.preflight.status.message);
        if (options.qaErrorsBlock)
            for (const auto& f : p.qa.findings)
                if (f.severity == QaFinding::Severity::error) p.blockers.push_back ("pack QA: " + f.path + ": " + f.reason);
        if (p.plan.items.size() == p.skipped) p.blockers.push_back ("no item can be exported");
        // Mono is never written until its channel method is validated (D-52): refused here, whoever asks.
        if (! monoConversionValidated && p.plan.settings.audio.mode == AudioTarget::Mode::convert && p.plan.settings.audio.channels == 1)
            p.blockers.push_back (monoNotAvailableReason);
        return p;
    }
    catch (const std::exception& e) { return fail (errc::ioError, std::string ("library database: ") + e.what()); }
}

Result<ExportOutcome> ExportService::run (const PreparedExport& p, const contracts::CancelToken& cancel, ExportProgress& progress)
{
    if (! p.canExport()) return fail (errc::invalidPlan, p.blockers.front());
    if (! p.options.preflightChecks) return fail (errc::invalidPlan, "this preparation was planned without its pre-flight checks; plan it for a destination first");
    const auto started = std::chrono::steady_clock::now();
    ExportOutcome out;
    out.jobUuid = newUuid();
    progress.stage = ExportProgress::preparing;
    progress.done = 0;
    progress.total = p.plan.items.size() - p.skipped;
    progress.renders = 0;

    std::unique_ptr<db::Database> db;
    try { db = db::Database::open (config_.database); }
    catch (const std::exception& e) { return fail (errc::ioError, std::string ("library database: ") + e.what()); }

    ExportRequest req;
    req.destinationParent = p.options.destination;
    req.kind = p.options.kind;
    req.guard.libraryRoots = p.libraryRoots;
    req.replace = p.options.replace;
    req.jobId = out.jobUuid;
    req.createdAt = nowIso();
    req.appVersion = config_.appVersion;
    req.cancel = &cancel;
    req.plannedExtraFiles = p.programPaths;
    if (p.kit)
    {
        const auto spec = p.scope.kit;
        const auto kp = *p.kit;
        const auto alongside = p.scope.alongside;
        req.extraFiles = [spec, kp, alongside] (const ExportPlan&, const std::vector<ItemOutcome>& outcomes)
        {
            auto files = kitPrograms (spec, kp, outcomes);
            files.insert (files.end(), alongside.begin(), alongside.end());
            return files;
        };
    }
    else if (! p.options.programs.empty())
    {
        const auto opts = programOptions (p.options.programs);
        req.extraFiles = [opts] (const ExportPlan& plan, const std::vector<ItemOutcome>& outcomes)
        {
            std::vector<ExtraFile> all;
            for (const auto& o : opts)
                for (auto& f : buildPrograms (plan, outcomes, o)) all.push_back (std::move (f));
            return all;
        };
    }

    // The job's rows first (state running), so an interrupted export is found at the next start.
    try { insertJobRows (*db, jobRowAtStart (p.plan, req, p.sourceNodeId, req.createdAt), itemRowsAtStart (p.plan)); }
    catch (const std::exception& e) { out.recordError = std::string ("the job could not be recorded: ") + e.what(); }

    auto fsys = newFs();
    render::FileRenderer renderer (p.libraryRoots);
    PcmOpener opener = [] (const ItemInfo& i) -> Result<std::unique_ptr<contracts::PcmSource>>
    {
        auto reader = audio::PcmReader::open (i.sourcePath);
        if (! reader) return reader.error();
        return std::unique_ptr<contracts::PcmSource> (std::move (*reader));
    };
    req.sourceProblem = [&p, &fsys] (const PlannedItem& i) { return sourceProblemNow (i, p.libraryRoots, p.plan.settings.rules, *fsys); };
    auto recipes = p.recipes;   // shared, immutable: the pointers stay valid for the whole export
    RecipeLookup lookup = [recipes] (const ItemInfo& i) -> const recipe::Recipe*
    {
        const auto it = recipes.find (i.ref.id);
        return it == recipes.end() || i.ref.kind != ItemRef::Kind::virtualSample ? nullptr : it->second.get();
    };
    RenderingItemSource source (*fsys, *cache_, renderer, opener, lookup, p.plan.settings.audio, out.jobUuid, &cancel);
    CountingSource counting (source, progress, [&source] { return source.rendersRequested(); });
    progress.stage = ExportProgress::writing;
    out.report = runExport (p.plan, req, *fsys, counting);
    out.renders = source.rendersRequested();
    progress.renders = out.renders;
    source.releasePins();

    progress.stage = ExportProgress::verifying;
    const AudioDecoder decoder = [] (const fs::path& file) -> Result<DecodedAudio>
    {
        auto r = audio::PcmReader::open (file);
        if (! r) return r.error();
        return DecodedAudio { (*r)->info().channels, (*r)->info().sampleRate, (*r)->info().frames };
    };
    out.verify = verifyExport (p.plan, out.report, p.options.kind, *fsys, decoder);

    progress.stage = ExportProgress::recording;
    try
    {
        auto job = jobRowAtStart (p.plan, req, p.sourceNodeId, req.createdAt);
        finishJobRow (job, p.plan, out.report, nowIso());
        if (job.reportJson)
            if (auto r = json::parse (*job.reportJson))
                if (auto v = json::parse (out.verify.json()))
                {
                    r->set ("verification", std::move (*v));
                    job.reportJson = json::write (*r);
                }
        if (out.recordError.empty()) finishJobRows (*db, job, itemRowsAtEnd (p.plan, out.report));
    }
    catch (const std::exception& e) { out.recordError = std::string ("the job's result could not be recorded: ") + e.what(); }
    auto mirror = mirrorRenderCache (*cache_, *db, nowIso());
    if (mirror) out.mirror = std::move (*mirror);
    else out.mirrorError = mirror.error().message;

    out.seconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - started).count();
    progress.stage = ExportProgress::finished;
    return out;
}

namespace {

Result<PreviewAudio> decodeForPreview (const fs::path& file)
{
    auto r = audio::PcmReader::open (file);
    if (! r) return r.error();
    const auto& info = (*r)->info();
    PreviewAudio a;
    a.sampleRate = info.sampleRate;
    a.totalFrames = info.frames;
    a.frames = std::min<std::int64_t> (info.frames, (std::int64_t) std::llround (previewMaxSeconds * info.sampleRate));
    a.channels.assign ((std::size_t) std::max (1, info.channels), std::vector<float> ((std::size_t) a.frames));
    std::vector<float*> ptrs;
    for (auto& c : a.channels) ptrs.push_back (c.data());
    if (a.frames > 0)
        if (auto n = (*r)->read (0, a.frames, ptrs.data()); ! n) return n.error();
    double sum = 0;
    std::size_t count = 0;
    for (const auto& c : a.channels) for (float v : c) { sum += (double) v * v; ++count; }
    a.rms = count ? std::sqrt (sum / (double) count) : 0;
    return a;
}

} // namespace

std::string ExportService::sessionPreviewOwner() { return "session-" + newUuid(); }

Result<PreviewResult> ExportService::preview (const PreparedExport& p, std::size_t index, const std::string& owner, const contracts::CancelToken& cancel,
                                              bool decode)
{
    if (index >= p.plan.items.size()) return fail (errc::invalidArgument, "no such item in the plan");
    if (owner.empty()) return fail (errc::invalidArgument, "previews need an owner for their pins");
    const auto& item = p.plan.items[index];
    if (item.skipped) return fail (errc::notFound, "'" + item.info.name + "' is not in the export: " + item.skipReason);
    if (! item.info.online) return fail (errc::sourceMissing, "the source of '" + item.info.name + "' is offline");
    PreviewResult out;
    out.item = index;
    out.preview.method = item.method;
    out.preview.format = outputFormatFor (item, p.plan.settings.audio);
    if (item.method == PlannedItem::Method::copy) out.preview.file = item.info.sourcePath;
    else
    {
        render::FileRenderer renderer (p.libraryRoots);
        PcmOpener opener = [] (const ItemInfo& i) -> Result<std::unique_ptr<contracts::PcmSource>>
        {
            auto reader = audio::PcmReader::open (i.sourcePath);
            if (! reader) return reader.error();
            return std::unique_ptr<contracts::PcmSource> (std::move (*reader));
        };
        auto recipes = p.recipes;
        RecipeLookup lookup = [recipes] (const ItemInfo& i) -> const recipe::Recipe*
        {
            const auto it = recipes.find (i.ref.id);
            return it == recipes.end() || i.ref.kind != ItemRef::Kind::virtualSample ? nullptr : it->second.get();
        };
        std::atomic<int> renders { 0 };
        auto entry = renderToCache (item, p.plan.settings.audio, *cache_, renderer, opener, lookup,
                                    contracts::PinOwner { contracts::PinOwner::Kind::packProject, owner }, cancel, &renders);
        if (! entry) return entry.error();
        {
            // The sheet closed while this was rendering: its pins were released then, so this one goes too.
            std::lock_guard lk (sessionsMutex_);
            if (endedSessions_.count (owner))
            {
                cache_->releaseOwner ({ contracts::PinOwner::Kind::packProject, owner });
                return fail (errc::cancelled, "the previews' sheet was closed");
            }
        }
        out.preview.file = entry->file;
        out.preview.cacheEntry = *entry;
        out.madeNow = renders.load() > 0;
    }
    if (! decode) return out;
    auto src = decodeForPreview (item.info.sourcePath);
    if (! src) return src.error();
    out.source = std::move (*src);
    if (item.method == PlannedItem::Method::copy) out.exported = out.source;
    else
    {
        auto ex = decodeForPreview (out.preview.file);
        if (! ex) return ex.error();
        out.exported = std::move (*ex);
        if (out.source.rms > 0 && out.exported.rms > 0)
            out.levelMatchDb = std::clamp (20.0 * std::log10 (out.source.rms / out.exported.rms), -24.0, 24.0);
    }
    return out;
}

std::size_t ExportService::releasePreviews (const std::string& owner)
{
    return owner.empty() ? 0 : cache_->releaseOwner ({ contracts::PinOwner::Kind::packProject, owner });
}

std::size_t ExportService::endPreviewSession (const std::string& owner)
{
    if (owner.empty()) return 0;
    std::lock_guard lk (sessionsMutex_);
    if (owner.rfind ("session-", 0) == 0) endedSessions_.insert (owner);
    return cache_->releaseOwner ({ contracts::PinOwner::Kind::packProject, owner });
}

Result<recipe::Recipe> variationRecipe (const recipe::Recipe& base, const Variation& v, bool keepLength)
{
    recipe::Recipe r = base;
    r.pitch.transposeSemitones += v.semitones;
    if (r.pitch.targetNote.hasValue()) r.pitch.targetNote = recipe::Nullable<std::int64_t>::of (*r.pitch.targetNote.value + v.semitones);
    r.pitch.mode = keepLength ? recipe::PitchMode::shift : recipe::PitchMode::repitch;
    if (const auto problems = recipe::validate (r); ! problems.empty())
        return fail (errc::invalidArgument, "the variation '" + v.name + "' is not a valid recipe: " + problems.front().path + " " + problems.front().message);
    return r;
}

PreviewStats ExportService::previewStats (const std::string& owner) const
{
    PreviewStats s;
    const contracts::PinOwner o { contracts::PinOwner::Kind::packProject, owner };
    for (const auto& e : cache_->indexed())
        if (std::find (e.entry.pins.begin(), e.entry.pins.end(), o) != e.entry.pins.end()) { ++s.entries; s.bytes += e.entry.bytes; }
    return s;
}

QaReport ExportService::checkWritten (const PreparedExport& p, const ExportOutcome& o)
{
    auto fsys = makeRealExportFs();
    if (p.options.kind != TargetKind::folder || o.report.target.empty())
    {
        QaReport r;
        r.notRun.push_back ("pack QA after writing reads a folder; this export is a ZIP (its entries were read back by the validation)");
        return r;
    }
    return checkPack (o.report.target, qaTargets (p.options), *fsys);
}

} // namespace sv::exp

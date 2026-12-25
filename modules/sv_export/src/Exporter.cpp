#include "sv/export/Exporter.h"
#include "sv/export/ZipWriter.h"

#include "sv/core/Hash.h"
#include "sv/core/Json.h"
#include "sv/core/Util.h"

#include <algorithm>
#include <map>
#include <string_view>
#include <fstream>
#include <memory>
#include <sstream>
#include <vector>

namespace sv::exp {

namespace fs = std::filesystem;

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
        return Error { errc::renderUnavailable, "rendering is not integrated yet (contract C4)" };
    if (! p.info.online) return Error { errc::sourceMissing, "source is offline" };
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
    if (! entries) text = "unlistable:" + entries.error().message;
    else
        for (const auto& e : *entries)
            text += e.relativePath + '\t' + (e.isDirectory ? "D" : "F") + '\t' + std::to_string (e.size) + '\n';
    return sha256Hex (text);
}

/** Destination of the item bytes: a staging folder or a ZIP being written. */
class Sink
{
public:
    virtual ~Sink() = default;
    virtual Result<void> open() = 0;
    virtual Result<void> beginItem (const std::string& relativePath) = 0;
    virtual Result<void> write (const void*, std::size_t) = 0;
    virtual Result<void> endItem() = 0;
    virtual void abandonItem() = 0;
    virtual Result<void> finish() = 0;
    /** Removes everything written; returns false if something could not be removed. */
    virtual bool discard() = 0;
};

class FolderSink final : public Sink
{
public:
    FolderSink (ExportFs& fs, fs::path staging, const ExportPlan& plan) : fs_ (fs), staging_ (std::move (staging)), plan_ (plan) {}
    Result<void> open() override
    {
        if (auto s = fs_.createDirectory (staging_); ! s.ok()) return s;
        created_ = true;
        for (const auto& f : plan_.folders)
            if (auto s = fs_.createDirectory (staging_ / utf8ToPath (f)); ! s.ok()) return s;
        return {};
    }
    Result<void> beginItem (const std::string& rel) override
    {
        current_ = staging_ / utf8ToPath (rel);
        auto f = fs_.createFile (current_);
        if (! f) return f.error();
        out_ = std::move (*f);
        return {};
    }
    Result<void> write (const void* d, std::size_t n) override { return out_->write (d, n); }
    Result<void> endItem() override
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
    Result<void> finish() override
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
    Result<void> open() override
    {
        auto f = fs_.createFile (staging_);
        if (! f) return f.error();
        out_ = std::move (*f);
        created_ = true;
        zip_ = std::make_unique<ZipWriter> (*out_, ts_);
        if (auto s = zip_->addDirectory (plan_.rootName + "/"); ! s.ok()) return s;
        for (const auto& folder : plan_.folders)
            if (auto s = zip_->addDirectory (plan_.rootName + "/" + folder + "/"); ! s.ok()) return s;
        return {};
    }
    Result<void> beginItem (const std::string& rel) override { return zip_->beginFile (plan_.rootName + "/" + rel); }
    Result<void> write (const void* d, std::size_t n) override { return zip_->write (d, n); }
    Result<void> endItem() override { return zip_->endFile(); }
    void abandonItem() override { (void) zip_->abandonFile(); }
    Result<void> finish() override
    {
        auto len = zip_->finish();
        if (! len) return len.error();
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

/** E-114: whether `dir`'s file system treats names that differ only in case as one. Through the port, so a
 *  test file system can emulate either kind. The probe is created exclusively (never replacing anything),
 *  closed, looked up under its own name and an upper-case one, and removed; its removal is checked. */
Result<bool> probeCaseInsensitive (ExportFs& fs, const fs::path& dir)
{
    std::string lower = ".sv-case-probe-" + newUuid();
    for (auto& c : lower) if (c >= 'A' && c <= 'Z') c = (char) (c - 'A' + 'a');
    std::string upper = lower;
    for (auto& c : upper) if (c >= 'a' && c <= 'z') c = (char) (c - 'a' + 'A');
    const auto probe = dir / utf8ToPath (lower);
    auto why = [&] (const std::string& what)
    {
        return fail (errc::caseProbeFailed, "cannot tell whether " + pathToUtf8 (dir) + " treats names that differ only in case as one name: " + what);
    };
    {
        auto f = fs.createFile (probe);
        if (! f) return why ("the probe file " + pathToUtf8 (probe) + " could not be created (" + f.error().code + ": " + f.error().message + ")");
        if (auto s = (*f)->close(); ! s.ok())
        {
            (void) fs.removeFile (probe);
            return why ("the probe file could not be closed (" + s.error().message + ")");
        }
    }
    const bool found = fs.exists (probe);
    const bool foundUnderOtherCase = fs.exists (dir / utf8ToPath (upper));
    const auto removed = fs.removeFile (probe);
    if (! removed.ok() || fs.exists (probe))
        return why ("the probe file " + pathToUtf8 (probe) + " could not be removed" + (removed.ok() ? std::string() : " (" + removed.error().message + ")")
                    + "; remove it by hand");
    if (! found) return why ("the probe file was created but cannot be found under its own name");
    return foundUnderOtherCase;
}

/** The features of `name` that some file systems refuse or change: each of " * : < > ? \ |, "a trailing dot",
 *  "a trailing space". Windows device names (CON, NUL, ...) are not probed: creating one opens the device. */
std::vector<std::string> riskyNameFeatures (const std::string& name)
{
    std::vector<std::string> out;
    for (char c : std::string ("\"*:<>?\\|"))
        if (name.find (c) != std::string::npos) out.push_back (std::string (1, c));
    if (! name.empty() && name.back() == '.') out.push_back ("a trailing dot");
    if (! name.empty() && name.back() == ' ') out.push_back ("a trailing space");
    return out;
}

/** Whether `dir`'s file system writes a name with `feature` as it is: a probe file with the feature is created,
 *  looked for under its own name and under the name the feature would be changed to, and removed. */
Result<bool> probeNameFeature (ExportFs& fs, const fs::path& dir, const std::string& feature)
{
    const std::string base = ".sv-name-probe-" + newUuid() + "-a";
    const bool trailing = feature.size() > 1;
    const std::string name = trailing ? base + (feature == "a trailing dot" ? "." : " ") : base + feature + "b";
    const auto probe = dir / utf8ToPath (name);
    const auto changed = dir / utf8ToPath (base);    // what a stripped trailing character, or an NTFS stream "a:b", leaves
    bool accepted = false;
    {
        auto f = fs.createFile (probe);
        if (f)
        {
            (void) (*f)->close();
            accepted = fs.exists (probe) && ! fs.exists (changed);
        }
    }
    // Remove whatever was made, under either name.
    Result<void> removed {};
    if (fs.exists (changed)) removed = fs.removeFile (changed);
    if (fs.exists (probe)) removed = fs.removeFile (probe);
    if (fs.exists (probe) || fs.exists (changed))
        return fail (errc::caseProbeFailed, "the probe file " + pathToUtf8 (probe) + " could not be removed"
                                            + (removed.ok() ? std::string() : " (" + removed.error().message + ")") + "; remove it by hand");
    return accepted;
}

/** The plan's names with a feature the destination does not take, one entry per feature (the first name that
 *  has it, and how many do). A ZIP export writes only the archive (and a manifest beside it) at the destination. */
Result<std::vector<UnacceptedName>> unacceptedNamesAt (const ExportPlan& plan, TargetKind kind, ExportFs& fs, const fs::path& dir,
                                                       const std::vector<std::string>& extraFiles)
{
    struct Seen { std::string path; std::size_t names = 0; };
    std::map<std::string, Seen> features;
    Seen deviceNames;
    auto note = [&] (const std::string& component, const std::string& path)
    {
        if (isWindowsDeviceName (component) && deviceNames.names++ == 0) deviceNames.path = path;
        for (const auto& f : riskyNameFeatures (component))
        {
            auto& s = features[f];
            if (s.names++ == 0) s.path = path;
        }
    };
    auto noteParts = [&] (const std::string& relative)
    {
        for (const auto& part : sv::split (relative, '/')) if (! part.empty()) note (part, plan.rootName + "/" + relative);
    };
    note (plan.rootName, plan.rootName);
    if (kind == TargetKind::folder)
    {
        for (const auto& folder : plan.folders) noteParts (folder);
        for (const auto& item : plan.items) if (! item.skipped) note (item.fileName, plan.rootName + "/" + item.relativePath);
        for (const auto& extra : extraFiles) noteParts (extra);
    }
    std::vector<UnacceptedName> out;
    // Windows device names (CON, NUL, COM1 ...), by rule and never by probing: creating one opens the device.
    if (fs.refusesDeviceNames() && deviceNames.names > 0)
        out.push_back ({ deviceNames.path, "a Windows device name", deviceNames.names,
                         "'" + deviceNames.path + "' is a Windows device name, which this system does not write as a file or folder"
                         + (deviceNames.names > 1 ? " (" + std::to_string (deviceNames.names) + " names are)" : std::string()) });
    if (features.empty()) return out;
    {
        // A control first: when even a plain name cannot be made here (a read-only or missing folder), that is not
        // a matter of names, and the export's own checks report it.
        const auto control = dir / utf8ToPath (".sv-name-probe-" + newUuid());
        auto f = fs.createFile (control);
        if (! f) return out;
        (void) (*f)->close();
        const auto removed = fs.removeFile (control);
        if (! removed.ok() || fs.exists (control))
            return fail (errc::caseProbeFailed, "the probe file " + pathToUtf8 (control) + " could not be removed; remove it by hand");
    }
    for (const auto& [feature, seen] : features)
    {
        auto ok = probeNameFeature (fs, dir, feature);
        if (! ok) return ok.error();
        if (*ok) continue;
        const std::string what = feature.size() > 1 ? feature : "the character " + feature;
        out.push_back ({ seen.path, feature, seen.names,
                         "'" + seen.path + "' has " + what + ", which this destination's file system does not write as it is"
                         + (seen.names > 1 ? " (" + std::to_string (seen.names) + " names have it)" : std::string()) });
    }
    return out;
}

/** The plan's paths that are one name on a case-insensitive file system: the later path of each pair, in
 *  plan order (folders first, as they are created), and every item inside a clashing folder. */
std::vector<NameClash> caseClashes (const ExportPlan& plan)
{
    NameRules folded = plan.settings.rules;
    folded.caseInsensitive = true;
    auto keyOf = [&] (const std::string& rel)
    {
        std::string k;
        for (std::size_t start = 0;;)
        {
            const auto slash = rel.find ('/', start);
            k += collisionKey (rel.substr (start, slash == std::string::npos ? std::string::npos : slash - start), folded) + "/";
            if (slash == std::string::npos) break;
            start = slash + 1;
        }
        return k;
    };
    const std::string root = plan.rootName + "/";
    const std::string why = " on the destination, which does not tell names apart by case";
    std::vector<NameClash> out;
    std::map<std::string, std::string> seen;                 // key -> first relative path
    std::vector<std::pair<std::string, std::string>> folders; // clashing folder -> the folder it is
    for (const auto& f : plan.folders)
    {
        const auto [it, fresh] = seen.emplace (keyOf (f), f);
        if (fresh || it->second == f) continue;
        folders.emplace_back (f, it->second);
        out.push_back ({ std::nullopt, root + f, root + it->second, "the folder '" + root + f + "' is '" + root + it->second + "'" + why });
    }
    for (const auto& p : plan.items)
    {
        if (p.skipped || p.relativePath.empty()) continue;
        const auto inFolder = std::find_if (folders.begin(), folders.end(), [&] (const auto& c) { return p.relativePath.rfind (c.first + "/", 0) == 0; });
        if (inFolder != folders.end())
        {
            out.push_back ({ p.index, root + p.relativePath, root + inFolder->second,
                             "its folder '" + root + inFolder->first + "' is '" + root + inFolder->second + "'" + why });
            continue;
        }
        const auto [it, fresh] = seen.emplace (keyOf (p.relativePath), p.relativePath);
        if (fresh || it->second == p.relativePath) continue;
        out.push_back ({ p.index, root + p.relativePath, root + it->second, "'" + root + p.relativePath + "' is '" + root + it->second + "'" + why });
    }
    return out;
}

/** Every path the export would write, rename or remove that is over `lim`, counted as given and in its
 *  longest form (inside the staging folder; a replaced target under `replaced/`). */
std::vector<LongPath> longPaths (const ExportPlan& plan, TargetKind kind, const fs::path& target, ExportFs& fs, const AbsolutePathLimits& lim,
                                 const std::vector<std::string>& extraFiles)
{
    std::vector<LongPath> out;
    const fs::path staging = target.parent_path() / utf8ToPath (stagingPrefix + std::string (36, '0'));   // a job id is 36 characters
    auto over = [&] (std::optional<std::size_t> item, const fs::path& path, bool folder, const std::string& why = {})
    {
        const auto limit = folder ? lim.folder : lim.file;
        const auto text = pathToUtf8 (path);
        const auto units = pathUtf16Units (text);
        if (limit == 0 || units <= limit) return false;
        out.push_back ({ item, text, units, limit,
                         (why.empty() ? (folder ? "the folder '" : "'") + text + "' is " + std::to_string (units) + " UTF-16 units" : why)
                         + " while it is written (inside the staging folder); this system's file functions take at most "
                         + std::to_string (limit) + (folder ? " for a folder" : " for a file") + ". Choose a shorter destination or shorter names." });
        return true;
    };
    (void) over (std::nullopt, staging, true);
    (void) over (std::nullopt, staging / stagingMarkerName, false);
    if (plan.settings.manifest == ManifestPlacement::beside)
        (void) over (std::nullopt, staging / utf8ToPath (besideManifestName (plan.rootName)), false);
    if (kind == TargetKind::zip)
        (void) over (std::nullopt, staging / target.filename(), false);
    else
    {
        const fs::path root = staging / target.filename();
        (void) over (std::nullopt, root, true);
        if (plan.settings.manifest == ManifestPlacement::inside) (void) over (std::nullopt, root / manifestFileName, false);
        std::vector<std::string> longFolders;
        for (const auto& f : plan.folders)
            if (over (std::nullopt, root / utf8ToPath (f), true)) longFolders.push_back (f);
        for (const auto& p : plan.items)
        {
            if (p.skipped || p.relativePath.empty()) continue;
            const auto file = root / utf8ToPath (p.relativePath);
            const auto in = std::find_if (longFolders.begin(), longFolders.end(), [&] (const std::string& f) { return p.relativePath.rfind (f + "/", 0) == 0; });
            if (in != longFolders.end())
            {
                const auto folder = pathToUtf8 (root / utf8ToPath (*in));
                out.push_back ({ p.index, pathToUtf8 (file), pathUtf16Units (pathToUtf8 (file)), lim.folder,
                                 "its folder '" + folder + "' is " + std::to_string (pathUtf16Units (folder)) + " UTF-16 units while it is written"
                                 " (inside the staging folder); this system's file functions take at most " + std::to_string (lim.folder)
                                 + " for a folder. Choose a shorter destination or shorter names." });
            }
            else (void) over (p.index, file, false);
        }
        for (const auto& x : extraFiles)   // programs: written last, inside the pack
            (void) over (std::nullopt, root / utf8ToPath (x), false,
                         "the program '" + pathToUtf8 (root / utf8ToPath (x)) + "' is " + std::to_string (pathUtf16Units (pathToUtf8 (root / utf8ToPath (x)))) + " UTF-16 units");
    }
    // A replace moves the existing target into the staging folder's `replaced/` folder and later removes it.
    if (fs.exists (target))
    {
        const fs::path aside = staging / "replaced";
        (void) over (std::nullopt, aside, true);
        (void) over (std::nullopt, aside / target.filename(), fs.isDirectory (target));
        if (auto entries = fs.list (target); entries && fs.isDirectory (target))
            for (const auto& e : *entries)
                (void) over (std::nullopt, aside / target.filename() / utf8ToPath (e.relativePath), e.isDirectory,
                             "'" + pathToUtf8 (aside / target.filename() / utf8ToPath (e.relativePath)) + "', a file of the export being replaced, is "
                             + std::to_string (pathUtf16Units (pathToUtf8 (aside / target.filename() / utf8ToPath (e.relativePath)))) + " UTF-16 units");
    }
    return out;
}

} // namespace

AbsolutePathLimits windowsPathLimits() { return { 259, 247 }; }

AbsolutePathLimits defaultAbsolutePathLimits()
{
#if defined(_WIN32)
    return windowsPathLimits();
#else
    return {};
#endif
}

Preflight preflight (const ExportPlan& plan, const fs::path& destinationParent, TargetKind kind, const LibraryGuard& guard, ExportFs& fs,
                     const AbsolutePathLimits& limits, const std::vector<std::string>& plannedExtraFiles)
{
    Preflight pf;
    auto setFirst = [&] (std::string c, std::string d) { if (isNone (pf.status)) pf.status = fail (std::move (c), std::move (d)); };

    if (plan.hasErrors())
    {
        const auto it = std::find_if (plan.issues.begin(), plan.issues.end(), [] (const PlanIssue& i) { return i.severity == PlanIssue::Severity::error; });
        setFirst (errc::invalidPlan, "the plan has errors: " + it->code + ": " + it->detail);
    }
    auto parent = fs.resolve (destinationParent);
    if (! parent || ! fs.isDirectory (*parent))
    {
        setFirst (errc::destinationMissing, "destination folder does not exist: " + pathToUtf8 (destinationParent));
        return pf;
    }
    const auto targetName = utf8ToPath (plan.rootName + (kind == TargetKind::zip ? ".zip" : ""));
    std::error_code absEc;
    const auto givenParent = std::filesystem::absolute (destinationParent, absEc);
    pf.target = (absEc ? *parent : givenParent) / targetName;   // as given (absolute, not resolved)
    pf.resolvedTarget = *parent / targetName;

    // Library guard: compared case- and normalisation-insensitively (conservative), with links resolved.
    NameRules guardRules = NameRules::forFs (TargetFs::apfs);
    guardRules.caseInsensitive = true;
    for (const auto& lib : guard.libraryRoots)
    {
        auto root = fs.resolve (lib);
        const fs::path r = root ? *root : lib;
        if (pathWithin (pf.resolvedTarget, r, guardRules))
            setFirst (errc::destinationInsideLibrary, "the export would be written inside the library " + pathToUtf8 (r));
        else if (pathWithin (r, pf.resolvedTarget, guardRules))
            setFirst (errc::libraryInsideDestination, "the library " + pathToUtf8 (r) + " is inside the export target");
    }

    if (kind == TargetKind::zip)
    {
        std::size_t entries = 2 + plan.folders.size();
        for (const auto& p : plan.items) if (! p.skipped) ++entries;
        if (entries > ZipWriter::maxEntries) setFirst (errc::zipLimit, std::to_string (entries) + " entries; ZIP64 is not implemented");
        if (plan.estimatedBytes > ZipWriter::limit32 - (64u << 20)) setFirst (errc::zipLimit, "estimated size over 4 GiB; ZIP64 is not implemented");
    }

    pf.requiredBytes = plan.estimatedBytes + plan.estimatedBytes / 10 + (64u << 10);
    if (auto free = fs.freeSpace (*parent); free)
    {
        pf.availableBytes = *free;
        if (*free < pf.requiredBytes)
            setFirst (errc::notEnoughSpace, "needs " + std::to_string (pf.requiredBytes) + " bytes, " + std::to_string (*free) + " free");
    }
    else
        setFirst (free.error().code, free.error().message);

    // Absolute path lengths (E-114, item 3): before the case probe (a refused export writes no probe) and
    // before the existing-target check (so a replace is refused too).
    if (limits.file || limits.folder)
    {
        pf.longPaths = longPaths (plan, kind, pf.target, fs, limits, plannedExtraFiles);
        if (! pf.longPaths.empty())
        {
            const auto& first = pf.longPaths.front();
            const std::string summary = std::to_string (pf.longPaths.size()) + (pf.longPaths.size() == 1 ? " path is" : " paths are") + " too long: " + first.reason;
            setFirst (errc::pathTooLong, summary);
        }
    }

    // Names the destination takes (name_not_accepted): probed only for the features the plan's names have, and
    // only when nothing else blocks the export, so a refused export writes no probe.
    if (isNone (pf.status))
    {
        bool probeInLibrary = false;
        for (const auto& lib : guard.libraryRoots)
        {
            auto root = fs.resolve (lib);
            if (pathWithin (*parent, root ? *root : lib, guardRules)) probeInLibrary = true;
        }
        if (! probeInLibrary)
        {
            if (auto names = unacceptedNamesAt (plan, kind, fs, pf.target.parent_path(), plannedExtraFiles); ! names)
                setFirst (names.error().code, names.error().message);
            else if (! names->empty())
            {
                pf.unacceptedNames = std::move (*names);
                std::size_t total = 0;
                for (const auto& n : pf.unacceptedNames) total += n.names;
                setFirst (errc::nameNotAccepted, "the destination does not take " + std::to_string (total) + (total == 1 ? " name" : " names")
                                                 + " of this export: " + pf.unacceptedNames.front().reason
                                                 + ". Plan with the destination's file system (for example exFAT or FAT32), or rename them."
                                                   " Nothing was written.");
            }
        }
    }

    // Destination case (E-114): only a folder export planned with case-sensitive rules can clash by case,
    // and it is checked only when nothing else blocks the export, so a refused export writes no probe.
    if (kind == TargetKind::folder && ! plan.settings.rules.caseInsensitive && isNone (pf.status))
    {
        bool probeInLibrary = false;   // never true here (the target would be inside it too); checked anyway
        for (const auto& lib : guard.libraryRoots)
        {
            auto root = fs.resolve (lib);
            if (pathWithin (*parent, root ? *root : lib, guardRules)) probeInLibrary = true;
        }
        if (probeInLibrary)
            setFirst (errc::destinationInsideLibrary, "the destination folder is inside a library; no probe is written there");
        else if (auto probed = probeCaseInsensitive (fs, pf.target.parent_path()); ! probed)
            setFirst (probed.error().code, probed.error().message);
        else
        {
            pf.destinationCaseInsensitive = *probed;
            if (*probed) pf.clashes = caseClashes (plan);
            if (! pf.clashes.empty())
                setFirst (errc::nameCollision, std::to_string (pf.clashes.size()) + (pf.clashes.size() == 1 ? " path" : " paths")
                                               + " of the plan would be written over another: " + pf.clashes.front().reason
                                               + ". Plan with case-insensitive rules, or rename them.");
        }
    }

    if (plan.settings.manifest == ManifestPlacement::beside)
        pf.besideManifest = pf.target.parent_path() / utf8ToPath (besideManifestName (plan.rootName));
    const bool targetThere = fs.exists (pf.target);
    const bool manifestThere = ! pf.besideManifest.empty() && fs.exists (pf.besideManifest);
    if (targetThere || manifestThere)
    {
        pf.targetExists = true;
        pf.existingDigest = sha256Hex ((targetThere ? listingDigest (fs, pf.target) : std::string ("-")) + "|"
                                       + (manifestThere ? listingDigest (fs, pf.besideManifest) : std::string ("-")));
        setFirst (errc::destinationExists, pathToUtf8 (targetThere ? pf.target : pf.besideManifest) + " exists; replacing it needs the user's confirmation");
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
        if (o && ! o->code.empty()) { it.set ("error", o->code); it.set ("detail", o->detail); }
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
        // The manifest stores bare hex (C1: formats that store bare hex convert at the boundary).
        it.set ("source_content_hash", std::string (contracts::hashHexOf (p.info.sourceContentHash)));
        it.set ("source_pcm_hash", std::string (contracts::hashHexOf (p.info.sourcePcmHash)));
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
    // What was left out of a written file (SV-ENG-002), as an issue of that item: the manifest's schema is unchanged.
    for (const auto& p : plan.items)
        if (p.index < outcomes.size())
            for (const auto& n : outcomes[p.index].notes)
            {
                Value v = Value::object();
                v.set ("severity", "warning");
                v.set ("code", loopLeftOutIssueCode);
                v.set ("detail", n);
                v.set ("item", (std::int64_t) p.index);
                issues.push (std::move (v));
            }
    // A word length that was chosen because the source's cannot be written (D-59), in words, for the files written.
    for (const auto& p : plan.items)
        if (! p.skipped && p.index < outcomes.size() && outcomes[p.index].state == ItemState::done)
            if (const auto note = wordLengthNote (p, s.audio); ! note.empty())
            {
                Value v = Value::object();
                v.set ("severity", "warning");
                v.set ("code", wordLengthIssueCode);
                v.set ("detail", note);
                v.set ("item", (std::int64_t) p.index);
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

Result<void> writeWholeFile (ExportFs& fs, const fs::path& p, const std::string& text)
{
    auto f = fs.createFile (p);
    if (! f) return f.error();
    if (auto s = (*f)->write (text.data(), text.size()); ! s.ok()) return s;
    if (auto s = (*f)->sync(); ! s.ok()) return s;
    return (*f)->close();
}
} // namespace

namespace {
/** "'Kick': the source file is missing", for a job that ends because of it. The hashes of a changed file stay with the item. */
std::string stoppedBy (const ExportPlan& plan, const ItemOutcome& o, std::size_t more)
{
    return "'" + plan.items[o.index].info.name + "': " + errorText (o.code, o.code == errc::sourceChanged ? std::string() : o.detail)
         + (more > 0 ? "; and " + std::to_string (more) + " more" : std::string()) + ". The export was stopped and no pack was written.";
}
} // namespace

ExportReport runExport (const ExportPlan& plan, const ExportRequest& req, ExportFs& fs, ItemSource& source)
{
    ExportReport rep;
    for (const auto& p : plan.items) rep.items.push_back ({ p.index, ItemState::pending, {}, {}, {}, 0 });

    auto failJob = [&] (Error why, JobState state = JobState::failed)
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
        rep.manifestJson.clear();   // a job that did not finish has no manifest, in the report either
        return rep;
    };

    const Preflight pf = preflight (plan, req.destinationParent, req.kind, req.guard, fs, req.pathLimits, req.plannedExtraFiles);
    rep.target = pf.target;
    for (const auto& l : pf.longPaths)   // E-114: each refused item says why, before anything is written
        if (l.item && *l.item < rep.items.size() && rep.items[*l.item].state != ItemState::failed)
        {
            auto& o = rep.items[*l.item];
            o.state = ItemState::failed;
            o.code = errc::pathTooLong;
            o.detail = l.reason;
        }
    for (const auto& c : pf.clashes)   // E-114: each refused item says why, before anything is written
        if (c.item && *c.item < rep.items.size())
        {
            auto& o = rep.items[*c.item];
            o.state = ItemState::failed;
            o.code = errc::nameCollision;
            o.detail = c.reason;
        }
    if (! isNone (pf.status) && pf.status.code != errc::destinationExists) return failJob (pf.status);
    bool replacing = false;
    if (pf.targetExists)
    {
        if (! req.replace || req.replace->target != pf.target) return failJob (pf.status);
        if (req.replace->digest != pf.existingDigest)
            return failJob (fail (errc::confirmationStale, pathToUtf8 (pf.target) + " changed after the replace was confirmed"));
        replacing = true;
    }
    if (! isUuid (req.jobId)) return failJob (fail (errc::ioError, "the job id must be a UUID (export_jobs.uuid)"));

    if (req.sourceProblem)
    {
        for (const auto& p : plan.items)
            if (! p.skipped)
                if (auto why = req.sourceProblem (p))
                {
                    auto& o = rep.items[p.index];
                    o.state = ItemState::failed;
                    o.code = why->code;
                    o.detail = why->message;
                }
        const auto first = std::find_if (rep.items.begin(), rep.items.end(), [] (const ItemOutcome& o) { return o.state == ItemState::failed; });
        if (first != rep.items.end()) return failJob (fail (first->code, stoppedBy (plan, *first, rep.count (ItemState::failed) - 1)));
    }

    const fs::path parent = pf.target.parent_path();
    const fs::path staging = parent / utf8ToPath (stagingPrefix + req.jobId);
    if (fs.exists (staging)) return failJob (fail (errc::ioError, "staging path already exists: " + pathToUtf8 (staging)));
    const fs::path payload = staging / pf.target.filename();
    const bool beside = plan.settings.manifest == ManifestPlacement::beside;
    const fs::path besidePayload = beside ? staging / pf.besideManifest.filename() : fs::path();

    // The staging folder and its marker come first: from here on, whatever happens, start-up cleanup can
    // recognise the folder as ours.
    if (auto s = fs.createDirectory (staging); ! s.ok()) return failJob (s.error());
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
            return failJob (s.error());
        }
    }

    std::unique_ptr<Sink> sink;
    if (req.kind == TargetKind::zip) sink = std::make_unique<ZipSink> (fs, payload, plan, dosTimestampFromIso (req.createdAt));
    else sink = std::make_unique<FolderSink> (fs, payload, plan);

    bool keepStaging = false;   // set when the staging folder holds the user's previous export
    auto abort = [&] (Error why, JobState state = JobState::failed)
    {
        (void) sink->discard();
        if (keepStaging || ! fs.removeTree (staging).ok() || fs.exists (staging)) rep.leftover = staging;
        return failJob (std::move (why), state);
    };
    auto cancelled = [&] { return req.cancel && req.cancel->cancelled(); };

    // The pack is whole or not there (req.sourceProblem): this item ends the job.
    auto stopAt = [&] (const PlannedItem& p)
    {
        auto& o = rep.items[p.index];
        if (cancelled()) { o = { p.index, ItemState::pending, {}, {}, {}, 0 }; return abort (fail (errc::cancelled, "cancelled"), JobState::cancelled); }
        if (auto why = req.sourceProblem (p)) { o.code = why->code; o.detail = why->message; }
        return abort (fail (o.code, stoppedBy (plan, o, 0)));
    };

    if (auto s = sink->open(); ! s.ok()) return abort (s.error());

    std::vector<char> buffer (std::max<std::size_t> (req.chunkBytes, 4096));
    for (const auto& p : plan.items)
    {
        if (cancelled()) return abort (fail (errc::cancelled, "cancelled"), JobState::cancelled);
        ItemOutcome& o = rep.items[p.index];
        if (p.skipped)
        {
            const bool unavailable = p.skipReason.rfind ("item unavailable", 0) == 0;
            o.state = unavailable ? ItemState::failed : ItemState::skipped;
            o.code = unavailable ? errc::notFound : "";
            o.detail = p.skipReason;
            continue;
        }
        if (p.method == PlannedItem::Method::copy && req.requireSourceHash && ! contracts::isHashText (p.info.sourceContentHash))
        {
            o.state = ItemState::failed; o.code = errc::sourceChanged; o.detail = "no pinned content hash (C1 hash text) to verify the source against";
            if (req.sourceProblem) return stopAt (p);
            continue;
        }
        if (req.sourceProblem)
            if (auto why = req.sourceProblem (p)) { o.state = ItemState::failed; o.code = why->code; o.detail = why->message; return stopAt (p); }
        auto in = source.open (p);
        if (! in)
        {
            o.state = ItemState::failed; o.code = in.error().code; o.detail = in.error().message;
            if (req.sourceProblem) return stopAt (p);
            continue;
        }
        if (auto s = sink->beginItem (p.relativePath); ! s.ok()) return abort (s.error());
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
                o.state = ItemState::failed; o.code = errc::sourceMissing; o.detail = "read failed: " + n.error().message;
                itemFailed = true;
                break;
            }
            if (*n == 0) break;
            if (cancelled()) { sink->abandonItem(); return abort (fail (errc::cancelled, "cancelled"), JobState::cancelled); }
            xh.update (buffer.data(), *n);
            sha.update (buffer.data(), *n);
            bytes += *n;
            if (auto s = sink->write (buffer.data(), *n); ! s.ok()) { sink->abandonItem(); return abort (s.error()); }
        }
        if (itemFailed && req.sourceProblem) return stopAt (p);
        if (itemFailed) continue;
        const std::string copiedHash = contracts::hashText (xh.digest().hex());
        if (p.method == PlannedItem::Method::copy && contracts::isHashText (p.info.sourceContentHash)
            && copiedHash != p.info.sourceContentHash)
        {
            sink->abandonItem();
            o.state = ItemState::failed; o.code = errc::sourceChanged;
            o.detail = "content hash " + copiedHash + " differs from the planned " + p.info.sourceContentHash;
            if (req.sourceProblem) return stopAt (p);
            continue;
        }
        if (auto s = sink->endItem(); ! s.ok()) { sink->abandonItem(); return abort (s.error()); }
        const auto digest = sha.digest();
        o.state = ItemState::done;
        o.outputSha256 = toHex (digest.data(), digest.size());
        o.outputBytes = bytes;
        o.notes = source.notesFor (p);
    }

    // Programs (SFZ, Decent Sampler) from the items actually written.
    // A pack none of whose files could be written is not written at all (D-52): a folder or archive holding
    // only a manifest would look like an export. The job fails, and each item keeps its own reason.
    if (rep.count (ItemState::done) == 0 && rep.count (ItemState::failed) > 0)
    {
        const auto first = std::find_if (rep.items.begin(), rep.items.end(), [] (const ItemOutcome& o) { return o.state == ItemState::failed; });
        const auto failed = rep.count (ItemState::failed);
        return abort (fail (errc::nothingWritten, "none of the " + std::to_string (failed) + (failed == 1 ? " file" : " files")
                                                  + " could be written; the first: '" + plan.items[first->index].info.name + "': " + first->code + ": "
                                                  + first->detail + ". No pack was written."));
    }

    if (req.extraFiles)
        for (auto& x : req.extraFiles (plan, rep.items))
        {
            // Every extra file is counted before it is written, planned or not (E-114): nothing over the
            // limit reaches the target.
            if (req.kind == TargetKind::folder && req.pathLimits.file)
            {
                const auto staged = pathToUtf8 (payload / utf8ToPath (x.relativePath));
                if (const auto units = pathUtf16Units (staged); units > req.pathLimits.file)
                    return abort (fail (errc::pathTooLong, "the program '" + staged + "' is " + std::to_string (units)
                                                           + " UTF-16 units while it is written (inside the staging folder); this system's file functions take at most "
                                                           + std::to_string (req.pathLimits.file) + " for a file. Choose a shorter destination or shorter names."));
            }
            if (auto s = sink->beginItem (x.relativePath); ! s.ok()) return abort (s.error());
            if (auto s = sink->write (x.content.data(), x.content.size()); ! s.ok()) { sink->abandonItem(); return abort (s.error()); }
            if (auto s = sink->endItem(); ! s.ok()) { sink->abandonItem(); return abort (s.error()); }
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
        if (auto s = sink->beginItem (manifestFileName); ! s.ok()) return abort (s.error());
        if (auto s = sink->write (rep.manifestJson.data(), rep.manifestJson.size()); ! s.ok()) { sink->abandonItem(); return abort (s.error()); }
        if (auto s = sink->endItem(); ! s.ok()) { sink->abandonItem(); return abort (s.error()); }
    }
    if (auto s = sink->finish(); ! s.ok()) return abort (s.error());
    if (beside)
        if (auto s = writeWholeFile (fs, besidePayload, rep.manifestJson); ! s.ok()) return abort (s.error());
    if (auto s = fs.syncDirectory (staging); ! s.ok()) return abort (s.error());
    if (cancelled()) return abort (fail (errc::cancelled, "cancelled"), JobState::cancelled);

    // ---- The commit (export-transaction/1; D-55) -------------------------------------------------------------
    // Everything the export writes is in the staging folder and flushed. From here the destination changes, in
    // this order, and the PACK IS THE LAST THING PUT IN PLACE:
    //   1. "sealed" is written in the staging folder: what is about to be put where, and the manifest's SHA-256.
    //   2. A previous export the person confirmed for replacing is moved aside, into the staging folder.
    //   3. The manifest that goes beside the pack is put in place (if the manifest goes beside).
    //   4. The pack (folder or archive) is put in place. THIS IS THE COMMIT POINT: one rename.
    //   5. "committed" is written, and the staging folder (with what was moved aside) is removed.
    // So a pack at the destination means every required file is there. Before step 4 there is no pack: at most a
    // manifest without its pack, which nothing takes for an export, and which recovery removes. Any failure
    // before step 4 puts back what was moved; a process that ends anywhere is put right by recoverStaging at the
    // next start (cleanUpStaging): rolled back before the commit point, tidied after it. Never completed silently.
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
    {
        json::Value sealed = json::Value::object();
        sealed.set ("format", stagingSealFormat);
        sealed.set ("job_id", req.jobId);
        sealed.set ("target", pathToUtf8 (pf.target.filename()));
        sealed.set ("beside_manifest", beside ? pathToUtf8 (pf.besideManifest.filename()) : std::string());
        sealed.set ("manifest_sha256", sha256Hex (rep.manifestJson));
        sealed.set ("replacing", replacing);
        if (auto s = writeWholeFile (fs, staging / stagingSealName, json::write (sealed) + "\n"); ! s.ok()) return abort (s.error());
        if (auto s = fs.syncDirectory (staging); ! s.ok()) return abort (s.error());
    }
    if (replacing)
    {
        if (auto s = fs.createDirectory (aside); ! s.ok()) return abort (s.error());
        for (const auto& old : { pf.target, pf.besideManifest })
        {
            if (old.empty() || ! fs.exists (old)) continue;
            const auto to = aside / old.filename();
            if (auto s = fs.renameNoReplace (old, to); ! s.ok()) { restoreAside(); return abort (s.error()); }
            movedAside.push_back ({ old, to });
        }
        // 2s. The moves are flushed before anything is put in their place (the order on the medium is the
        // order here only if each step is flushed before the next: FAT and exFAT keep no journal).
        if (! movedAside.empty())
            if (auto s = fs.syncDirectory (parent); ! s.ok()) { restoreAside(); return abort (s.error()); }
    }
    auto manifestBack = [&]
    {
        if (beside && (! fs.renameNoReplace (pf.besideManifest, besidePayload).ok() || fs.exists (pf.besideManifest))) keepStaging = true;
    };
    if (beside)
    {
        if (auto s = fs.renameNoReplace (besidePayload, pf.besideManifest); ! s.ok()) { restoreAside(); return abort (s.error()); }
        // 3s. The manifest is flushed into place before the pack is: the pack's rename must never be on the
        // medium without the manifest's.
        if (auto s = fs.syncDirectory (parent); ! s.ok()) { manifestBack(); restoreAside(); return abort (s.error()); }
    }
    if (auto s = fs.renameNoReplace (payload, pf.target); ! s.ok())
    {
        // The pack did not go into place: the manifest comes back, then the previous export.
        manifestBack();
        restoreAside();
        return abort (s.error());
    }
    // 4s. Committed. The pack's rename is flushed BEFORE "committed" is written and before the staging folder
    // (which holds the previous export) is removed: the previous export's removal must never be on the medium
    // without the new pack. If this flush fails the pack is in place and complete as far as this process can
    // see, but that is not confirmed: the staging folder is kept (no "committed" note, the previous export
    // still in it), and the export is not reported as plainly completed.
    if (auto s = fs.syncDirectory (parent); ! s.ok())
    {
        rep.leftover = staging;
        rep.destinationError.code = errc::commitNotFlushed;
        rep.destinationError.message = "the pack is in place, but the system could not confirm that it is written to the storage ("
                                       + s.error().message + "). Do not remove the storage yet; check the pack there, or export again."
                                       + (movedAside.empty() ? std::string() : " The export it replaced is kept in the hidden folder '" + pathToUtf8 (staging.filename()) + "' beside it.");
        rep.state = JobState::completedWithErrors;
        return rep;
    }
    // What was moved aside may now go (the user confirmed replacing it).
    if (auto s = writeWholeFile (fs, staging / stagingCommittedName, req.jobId + "\n"); ! s.ok()) keepStaging = true;
    if (keepStaging || ! fs.removeTree (staging).ok() || fs.exists (staging)) rep.leftover = staging;
    (void) fs.syncDirectory (parent);

    rep.state = rep.count (ItemState::failed) > 0 ? JobState::completedWithErrors : JobState::completed;
    return rep;
}

namespace {
/** The whole marker file, read through the port; the file is closed when this returns, before anything
 *  in its folder is removed (Windows cannot remove a folder that holds an open file). */
/** SHA-256 (hex) of a whole file, read through the port; empty when it cannot be read. */
std::string fileSha256 (ExportFs& efs, const fs::path& file)
{
    auto in = efs.openRead (file);
    if (! in) return {};
    Sha256 sha;
    std::vector<char> buf (1 << 16);
    while (true)
    {
        auto n = (*in)->read (buf.data(), buf.size());
        if (! n) return {};
        if (*n == 0) break;
        sha.update (buf.data(), *n);
    }
    const auto digest = sha.digest();
    return toHex (digest.data(), digest.size());
}

std::optional<std::string> readMarker (ExportFs& efs, const fs::path& file)
{
    auto in = efs.openRead (file);
    if (! in) return std::nullopt;
    std::string text;
    char buf[4096];
    while (true)
    {
        auto n = (*in)->read (buf, sizeof buf);
        if (! n) return std::nullopt;
        if (*n == 0) break;
        text.append (buf, *n);
        if (text.size() > (1u << 16)) return std::nullopt;   // a marker is a few hundred bytes
    }
    return text;
}
} // namespace

const char* stagingOutcomeName (StagingRecovery::Outcome o)
{
    switch (o)
    {
        case StagingRecovery::Outcome::removedIncomplete: return "removed_incomplete";
        case StagingRecovery::Outcome::rolledBack: return "rolled_back";
        case StagingRecovery::Outcome::committed: return "committed";
        case StagingRecovery::Outcome::left: return "left";
    }
    return "left";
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
        // Reported as given (made absolute); resolved only to compare (library check, duplicates).
        std::error_code ec;
        const auto given = fs::absolute (d, ec);
        auto dir = efs.resolve (d);
        if (ec || ! dir || ! efs.isDirectory (*dir)) { rep.left.push_back ({ d, "not a folder" }); continue; }
        if (! seen.insert (*dir).second) continue;
        bool inLibrary = false;
        for (const auto& lib : guard.libraryRoots)
        {
            auto l = efs.resolve (lib);
            if (pathWithin (*dir, l ? *l : lib, rules)) inLibrary = true;
        }
        if (inLibrary) { rep.left.push_back ({ given, "inside a registered library: never cleaned by export" }); continue; }
        for (auto& child : fs::directory_iterator (given, ec))
        {
            const auto name = pathToUtf8 (child.path().filename());
            if (name.rfind (stagingPrefix, 0) != 0) continue;   // not ours: not even listed
            const std::string id = name.substr (std::string (stagingPrefix).size());
            const auto st = child.symlink_status (ec);
            if (fs::is_symlink (st)) { rep.left.push_back ({ child.path(), "a link, not a staging folder" }); continue; }
            if (! fs::is_directory (st) || ! isUuid (id)) { rep.left.push_back ({ child.path(), "not a staging folder of this app" }); continue; }
            const auto markerPath = child.path() / stagingMarkerName;
            // An export that was ended while its marker was being written left the folder with nothing in it, or
            // with only an empty marker (D-52). Such a folder holds nothing of anyone's: it is removed, unless the
            // job is running. Anything else without a marker is left, as before.
            {
                std::size_t entries = 0;
                bool onlyEmptyMarker = true;
                for (auto& inside : fs::directory_iterator (child.path(), ec))
                {
                    ++entries;
                    std::error_code sizeEc;
                    if (inside.path().filename() != fs::path (stagingMarkerName) || ! fs::is_regular_file (inside.symlink_status (sizeEc))
                        || fs::file_size (inside.path(), sizeEc) != 0 || sizeEc)
                        onlyEmptyMarker = false;
                }
                if (! ec && (entries == 0 || (entries == 1 && onlyEmptyMarker)))
                {
                    if (running.count (id)) { rep.left.push_back ({ child.path(), "the job is running" }); continue; }
                    if (auto s = efs.removeTree (child.path()); ! s.ok() || fs::exists (child.path()))
                        rep.left.push_back ({ child.path(), "could not be removed: " + errorOf (s).message });
                    else
                    {
                        rep.removed.push_back (child.path());
                        rep.recovered.push_back ({ id, child.path(), StagingRecovery::Outcome::removedIncomplete, 0, {} });
                    }
                    continue;
                }
            }
            if (! fs::is_regular_file (fs::symlink_status (markerPath, ec))) { rep.left.push_back ({ child.path(), "no marker file" }); continue; }
            const auto text = readMarker (efs, markerPath);
            auto marker = text ? json::parse (*text) : std::nullopt;
            if (! marker || (*marker)["format"].asString() != stagingMarkerFormat || (*marker)["job_id"].asString() != id)
            {
                rep.left.push_back ({ child.path(), "the marker does not name this job" });
                continue;
            }
            if (running.count (id)) { rep.left.push_back ({ child.path(), "the job is running" }); continue; }
            // Recovery (export-transaction/1). Where did the export stop?
            StagingRecovery rec;
            rec.jobId = id;
            rec.staging = child.path();
            const fs::path here = child.path();
            const fs::path dest = given;
            const std::string targetName = (*marker)["target"].asString();
            const auto sealText = readMarker (efs, here / stagingSealName);
            auto seal = sealText ? json::parse (*sealText) : std::nullopt;
            const bool sealed = seal && (*seal)["format"].asString() == stagingSealFormat && (*seal)["job_id"].asString() == id
                                && (*seal)["target"].asString() == targetName && ! targetName.empty();
            bool keep = false;
            std::string keepWhy;
            if (! sealed)
            {
                // Never sealed: nothing was put at the destination, so there is nothing to undo. (A folder of
                // an older build that holds a previous export moved aside is not touched.)
                if (fs::exists (here / "replaced")) { keep = true; keepWhy = "holds a previous export moved aside by an interrupted replace; restore it by hand"; }
                rec.outcome = StagingRecovery::Outcome::removedIncomplete;
            }
            else
            {
                const fs::path target = dest / utf8ToPath (targetName);
                const bool payloadStaged = fs::exists (here / utf8ToPath (targetName));
                const bool committedNote = fs::exists (here / stagingCommittedName);
                const std::string besideName = (*seal)["beside_manifest"].asString();
                if (committedNote || (! payloadStaged && fs::exists (target)))
                {
                    // Past the commit point: the pack is in place, so every required file is. Only tidy up.
                    rec.outcome = StagingRecovery::Outcome::committed;
                }
                else
                {
                    // Before the commit point: put the destination back as it was. First our manifest, if it
                    // was put beside the place the pack never reached: it is ours only if its bytes are the
                    // manifest this export sealed.
                    rec.outcome = StagingRecovery::Outcome::rolledBack;
                    if (! besideName.empty())
                    {
                        const fs::path placed = dest / utf8ToPath (besideName);
                        const bool stagedCopy = fs::exists (here / utf8ToPath (besideName));
                        if (! stagedCopy && fs::is_regular_file (fs::symlink_status (placed, ec)))
                        {
                            const std::string found = fileSha256 (efs, placed);
                            if (found == (*seal)["manifest_sha256"].asString())
                            {
                                if (! efs.removeFile (placed).ok() || fs::exists (placed)) { keep = true; keepWhy = "its manifest at the destination could not be removed"; }
                            }
                            else
                                // Not provably this export's: never removed, and said (the report and the job's record carry it).
                                rec.detail = "'" + besideName + "' at the destination was left in place: "
                                             + (found.empty() ? "it could not be read, so it cannot be told whether it is this export's manifest"
                                                              : "its contents are not this export's manifest")
                                             + "; no pack belongs to it";
                        }
                    }
                    // Then the previous export, back where it was. A place that is taken is never written over.
                    const fs::path replaced = here / "replaced";
                    if (fs::is_directory (fs::symlink_status (replaced, ec)))
                    {
                        std::vector<fs::path> entries;
                        for (auto& e : fs::directory_iterator (replaced, ec)) entries.push_back (e.path());
                        for (const auto& e : entries)
                        {
                            const fs::path back = dest / e.filename();
                            if (fs::exists (back) || ! efs.renameNoReplace (e, back).ok())
                            {
                                keep = true;
                                keepWhy = "the previous export could not be put back (its place is taken); it is in this folder, under 'replaced'";
                            }
                            else ++rec.restored;
                        }
                    }
                }
            }
            if (keep)
            {
                rec.outcome = StagingRecovery::Outcome::left;
                rec.detail = rec.detail.empty() ? keepWhy : keepWhy + "; " + rec.detail;
                rep.left.push_back ({ child.path(), keepWhy });
            }
            else if (auto s = efs.removeTree (child.path()); ! s.ok() || fs::exists (child.path()))
            {
                rec.outcome = StagingRecovery::Outcome::left;
                rec.detail = "could not be removed: " + errorOf (s).message;
                rep.left.push_back ({ child.path(), rec.detail });
            }
            else
                rep.removed.push_back (child.path());
            rep.recovered.push_back (std::move (rec));
        }
    }
    return rep;
}

} // namespace sv::exp

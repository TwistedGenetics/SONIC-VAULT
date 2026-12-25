#pragma once
// Stream F test support: an in-memory C3 collection tree and catalogue (the C3 mock of the integration
// contracts), a fault-injecting file system, and fixture helpers. Synthetic material only.
#include "sv/audio_io/PcmReader.h"
#include "sv/export/Exporter.h"
#include "sv/export/Ports.h"

#include "RunProgram.h"
#include "TestSupport.h"
#include "sv/core/Hash.h"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <iterator>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace svtest::exp {

using namespace sv::exp;
namespace fs = std::filesystem;

// ---- C3 mock: in-memory tree ----
class MockTree final : public CollectionStore
{
public:
    struct Node { std::string name; NodeKind kind = NodeKind::folder; std::optional<std::int64_t> parent; std::vector<std::int64_t> children; std::vector<ItemRef> items; };

    NodeId add (std::string name, std::optional<NodeId> parent = {}, NodeKind kind = NodeKind::folder)
    {
        const std::int64_t id = next_++;
        nodes_[id] = { std::move (name), kind, parent ? std::optional<std::int64_t> (parent->value) : std::nullopt, {}, {} };
        if (parent) nodes_[parent->value].children.push_back (id);
        else roots_.push_back (id);
        return { id };
    }
    void addItem (NodeId n, ItemRef r) { nodes_[n.value].items.push_back (r); }
    void failItemsOf (NodeId n) { failing_ = n.value; }

    Result<std::vector<NodeId>> children (std::optional<NodeId> parent) const override
    {
        std::vector<NodeId> out;
        const auto& ids = parent ? nodes_.at (parent->value).children : roots_;
        for (auto id : ids) out.push_back ({ id });
        return out;
    }
    Result<std::vector<ItemRef>> items (NodeId n) const override
    {
        if (n.value == failing_) return Error { errc::ioError, "mock failure" };
        auto it = nodes_.find (n.value);
        if (it == nodes_.end()) return Error { errc::notFound, "no node " + std::to_string (n.value) };
        return it->second.items;
    }
    Result<NodeInfo> info (NodeId n) const override
    {
        auto it = nodes_.find (n.value);
        if (it == nodes_.end()) return Error { errc::notFound, "no node " + std::to_string (n.value) };
        NodeInfo info;   // C3's full shape; the fields the mock does not model stay at their defaults
        info.id = n;
        info.uuid = "00000000-0000-7000-8000-" + std::string (12 - std::min<std::size_t> (12, std::to_string (n.value).size()), '0') + std::to_string (n.value);
        info.parent = it->second.parent ? std::optional<NodeId> (NodeId { *it->second.parent }) : std::nullopt;
        info.kind = it->second.kind;
        info.name = it->second.name;
        const auto& siblings = it->second.parent ? nodes_.at (*it->second.parent).children : roots_;
        info.position = (int) (std::find (siblings.begin(), siblings.end(), n.value) - siblings.begin());
        return info;
    }

private:
    std::map<std::int64_t, Node> nodes_;
    std::vector<std::int64_t> roots_;
    std::int64_t next_ = 1;
    std::int64_t failing_ = -1;
};

class MockCatalogue final : public ItemCatalogue
{
public:
    ItemRef add (ItemInfo info)
    {
        infos_[{ (int) info.ref.kind, info.ref.id }] = info;
        return info.ref;
    }
    ItemInfo& at (ItemRef r) { return infos_.at ({ (int) r.kind, r.id }); }
    void remove (ItemRef r) { infos_.erase ({ (int) r.kind, r.id }); }
    Result<ItemInfo> describe (const ItemRef& r) const override
    {
        auto it = infos_.find ({ (int) r.kind, r.id });
        if (it == infos_.end()) return Error { errc::notFound, "no catalogue row for item " + std::to_string (r.id) };
        return it->second;
    }
private:
    std::map<std::pair<int, std::int64_t>, ItemInfo> infos_;
};

/** "ok", or the error's code and message: printed with every result a test requires (REQUIRE_OK). */
template <class T>
std::string resultText (const sv::Result<T>& r) { return r.ok() ? std::string ("ok") : r.error().code + ": " + r.error().message; }

/** Every item an export did not write, with its code and detail (printed before a state check). */
inline std::string itemErrors (const ExportReport& rep)
{
    std::string s = "job: " + std::string (jobStateName (rep.state)) + (rep.destinationError.code.empty() ? "" : " (" + rep.destinationError.code + ": " + rep.destinationError.message + ")");
    for (const auto& o : rep.items)
        if (o.state != ItemState::done) s += "\n  item " + std::to_string (o.index) + " " + itemStateName (o.state) + " " + o.code + ": " + o.detail;
    return s;
}

// Require or check a Result, printing its error when it fails (Catch2 must be included where used).
#define REQUIRE_OK(expr) do { const auto& svResult_ = (expr); INFO (svtest::exp::resultText (svResult_)); REQUIRE (svResult_.ok()); } while (false)
#define CHECK_OK(expr) do { const auto& svResult_ = (expr); INFO (svtest::exp::resultText (svResult_)); CHECK (svResult_.ok()); } while (false)

inline std::string readBytes (const fs::path& p)
{
    std::ifstream f (p, std::ios::binary);
    return std::string (std::istreambuf_iterator<char> (f), {});
}

inline std::string contentHashHex (const fs::path& p)
{
    const auto b = readBytes (p);
    return sv::xxh3_128 (b.data(), b.size()).hex();
}

/** C1 PCM hash text of a file, from the real C1 provider (sv::audio::PcmReader); empty if it cannot open. */
inline std::string pcmHashOf (const fs::path& p)
{
    auto r = sv::audio::PcmReader::open (p);
    return r ? (*r)->info().pcmHash : std::string();
}

/** Byte snapshot of every file under a folder: the "hash before and after" check, by exact comparison. */
inline std::map<std::string, std::string> snapshot (const fs::path& root)
{
    std::map<std::string, std::string> out;
    for (auto& e : fs::recursive_directory_iterator (root))
        if (e.is_regular_file()) out[sv::relativeUtf8 (e.path(), root)] = readBytes (e.path());
    return out;
}

inline std::vector<std::string> listNames (const fs::path& dir)
{
    std::vector<std::string> out;
    if (! fs::exists (dir)) return out;
    for (auto& e : fs::directory_iterator (dir)) out.push_back (sv::pathToUtf8 (e.path().filename()));
    std::sort (out.begin(), out.end());
    return out;
}

/** An original sample: a generated WAV in the fixture library, described as the catalogue would. */
inline ItemInfo makeOriginal (std::int64_t id, const fs::path& file, const std::vector<float>& interleaved, int rate, int channels, int bits = 16)
{
    WavOptions o;
    o.bits = bits;
    writeWav (file, interleaved, rate, channels, o);
    ItemInfo i;
    i.ref = { ItemRef::Kind::sample, id };
    i.originalFileName = sv::pathToUtf8 (file.filename());
    i.name = sv::pathToUtf8 (file.stem());
    i.sourcePath = file;
    i.sourceContentHash = sv::contracts::hashText (contentHashHex (file));
    i.sourcePcmHash = pcmHashOf (file);
    i.container = "wav";
    i.sampleRate = rate;
    i.bitDepth = bits;
    i.channels = channels;
    i.frames = (std::int64_t) (interleaved.size() / (std::size_t) channels);
    i.bytes = (std::uint64_t) fs::file_size (file);
    return i;
}

inline ItemInfo makeVirtual (std::int64_t id, std::string name, const ItemInfo& source)
{
    ItemInfo v = source;
    v.ref = { ItemRef::Kind::virtualSample, id };
    v.name = std::move (name);
    v.recipeHash = sv::sha256Hex ("recipe-" + std::to_string (id));
    return v;
}

// ---- Windows sharing rule, emulated where it can be checked ----
// Windows cannot delete or rename a file (or a folder holding one) while it is open; Linux and macOS can.
// On Linux the open files of this process are listed in /proc/self/fd, so the tests can refuse what
// Windows would refuse and catch the mistake on every platform the tests run on. Elsewhere it returns none.
inline std::optional<fs::path> openFileWithin (const fs::path& p)
{
#if defined(__linux__)
    std::error_code ec;
    const auto root = fs::weakly_canonical (p, ec).string();
    if (ec || root.empty()) return std::nullopt;
    for (auto& e : fs::directory_iterator ("/proc/self/fd", ec))
    {
        std::error_code e2;
        const auto target = fs::read_symlink (e.path(), e2).string();
        if (e2) continue;
        if (target == root || (target.size() > root.size() && target.compare (0, root.size(), root) == 0 && target[root.size()] == '/'))
            return fs::path (target);
    }
#else
    (void) p;
#endif
    return std::nullopt;
}

// ---- Fault-injecting file system (decorator over the real one) ----
struct Faults
{
    std::optional<std::uint64_t> diskFullAfterBytes;   // total bytes written through output files
    std::string denyCreateContaining;                   // createFile/createDirectory on matching paths → permission denied
    bool failFinalRename = false;                       // renaming the payload out of the staging folder
    bool failRestore = false;                           // putting a previous export back after a failed commit
    bool failSync = false;
    bool failRemove = false;                            // removeTree/removeFile fail (cleanup failure)
    std::optional<std::uint64_t> freeSpace;
    std::function<void (const fs::path&)> onCreateFile;
    bool refuseWhileOpen = true;                        // Windows sharing rule, emulated on Linux (openFileWithin)
    /** A case-insensitive file system (NTFS, APFS by default), emulated over a case-sensitive one: a name
     *  that differs from an entry of its folder only in ASCII case is that entry. Only creating and testing
     *  names is emulated (exists, isDirectory, createDirectory, createFile, renameNoReplace), not opening
     *  an existing entry under another case, and only ASCII case (not Unicode case or normalisation). */
    bool caseInsensitive = false;
    /** Windows and FAT-family names, emulated: a name with " * < > ? | cannot be created; a trailing dot or
     *  space is dropped; "a:b" is the entry "a" (an NTFS stream); device names (CON, NUL ...) are refused by rule. Only the last
     *  component of a path is looked at. */
    bool windowsNames = false;
    /** The volume is removed (a card pulled out) once this many bytes have been written: from then on every
     *  operation through this file system fails, the clean-up included, so whatever was written stays. */
    std::optional<std::uint64_t> volumeGoneAfterBytes;   // counted as diskFullAfterBytes is: bytes written through output files
    /** The export transaction's renames, counted from 1 as they are asked for (D-55). `onRename` is called
     *  before (after = false) and after (after = true) each; the others fail the N-th rename, or remove the
     *  volume just before or just after it. */
    std::function<void (int number, const fs::path& from, const fs::path& to, bool after)> onRename;
    std::optional<int> failRenameNumber;
    /** Directory flushes (syncDirectory), counted from 1 as they are asked for: `onSyncDirectory` is called before
     *  each; `failSyncWhen` makes the ones it answers true for fail (D-55: a flush between the commit's renames). */
    std::function<void (int number, const fs::path&)> onSyncDirectory;
    std::function<bool (int number, const fs::path&)> failSyncWhen;
    std::function<void (const fs::path&)> onRemoveTree;
    std::function<void (const fs::path&)> onOpenRead;   // before a file is opened for reading (D-63: a source that goes away while a pack is written)
    std::string denyReadContaining;                     // openRead on matching paths fails (a file that cannot be read)
    std::optional<int> volumeGoneAtRename;
    std::optional<int> volumeGoneAfterRename;
};

/** Whether `dir`'s file system tells names apart by case: a probe file is created and looked up under
 *  another case, then removed. */
inline bool caseSensitiveAt (const fs::path& dir)
{
    const auto probe = dir / ("sv-case-probe-" + sv::newUuid() + "-a");
    std::ofstream (probe) << "probe";
    auto upper = sv::pathToUtf8 (probe.filename());
    for (auto& c : upper) if (c >= 'a' && c <= 'z') c = (char) (c - 'a' + 'A');
    std::error_code ec;
    const bool sensitive = ! fs::exists (dir / sv::utf8ToPath (upper), ec);
    fs::remove (probe, ec);
    return sensitive;
}

class FaultFs final : public ExportFs
{
public:
    explicit FaultFs (Faults f = {}) : real_ (makeRealExportFs()), f_ (std::move (f)) {}
    Faults& faults() { return f_; }
    std::uint64_t written() const { return written_; }

    bool refusesDeviceNames() const override { return f_.windowsNames || real_->refusesDeviceNames(); }
    bool exists (const fs::path& q) override { bool bad = false; const auto p = win (q, bad); return ! bad && (real_->exists (p) || caseTwin (p).has_value()); }
    bool isDirectory (const fs::path& q) override
    {
        bool bad = false;
        const auto p = win (q, bad);
        if (bad) return false;
        if (real_->isDirectory (p)) return true;
        auto twin = caseTwin (p);
        return twin && real_->isDirectory (*twin);
    }
    Result<void> createDirectory (const fs::path& q) override
    {
        if (gone_) return fail (errc::ioError, "injected: the volume is gone");
        bool bad = false;
        const auto p = win (q, bad);
        if (bad) return fail (errc::ioError, "emulated Windows: the name is not allowed: " + sv::pathToUtf8 (q));
        if (denied (p)) return fail (errc::permissionDenied, "injected: permission denied creating " + sv::pathToUtf8 (p));
        if (caseTwin (p)) return fail (errc::destinationExists, "exists: " + sv::pathToUtf8 (p));   // as the real one reports it
        return real_->createDirectory (p);
    }
    Result<std::unique_ptr<OutputFile>> createFile (const fs::path& q) override
    {
        if (gone_) return Error { errc::ioError, "injected: the volume is gone" };
        bool bad = false;
        const auto p = win (q, bad);
        if (bad) return Error { errc::ioError, "emulated Windows: the name is not allowed: " + sv::pathToUtf8 (q) };
        if (f_.onCreateFile) f_.onCreateFile (p);
        if (denied (p)) return Error { errc::permissionDenied, "injected: permission denied creating " + sv::pathToUtf8 (p) };
        if (caseTwin (p)) return Error { errc::destinationExists, "exists: " + sv::pathToUtf8 (p) };
        auto r = real_->createFile (p);
        if (! r) return r;
        return std::unique_ptr<OutputFile> (new Out (std::move (*r), *this));
    }
    Result<std::unique_ptr<InputFile>> openRead (const fs::path& p) override
    {
        if (f_.onOpenRead) f_.onOpenRead (p);
        if (! f_.denyReadContaining.empty() && sv::pathToUtf8 (p).find (f_.denyReadContaining) != std::string::npos) return fail (errc::ioError, "injected: cannot be read");
        return real_->openRead (p);
    }
    Result<void> renameNoReplace (const fs::path& a, const fs::path& b) override
    {
        const int number = ++renames_;
        if (f_.onRename) f_.onRename (number, a, b, false);
        if (f_.volumeGoneAtRename && number == *f_.volumeGoneAtRename) gone_ = true;
        if (gone_) return fail (errc::ioError, "injected: the volume is gone");
        if (f_.failRenameNumber && number == *f_.failRenameNumber) return fail (errc::ioError, "injected: rename " + std::to_string (number) + " failed");
        auto done = renameChecked (a, b);
        if (done.ok())
        {
            if (f_.volumeGoneAfterRename && number == *f_.volumeGoneAfterRename) gone_ = true;
            if (f_.onRename) f_.onRename (number, a, b, true);
        }
        return done;
    }
    int renames() const { return renames_; }

private:
    Result<void> renameChecked (const fs::path& a, const fs::path& b)
    {
        if (auto s = sharingCheck (a, "rename"); ! s.ok()) return s;
        const auto parentName = sv::pathToUtf8 (a.parent_path().filename());
        if (f_.failFinalRename && parentName.rfind (stagingPrefix, 0) == 0)
            return fail (errc::ioError, "injected: rename failed");
        if (f_.failRestore && parentName == "replaced")
            return fail (errc::ioError, "injected: restore failed");
        if (caseTwin (b)) return fail (errc::destinationExists, "exists: " + sv::pathToUtf8 (b));
        return real_->renameNoReplace (a, b);
    }

public:
    Result<void> removeFile (const fs::path& q) override
    {
        if (gone_) return fail (errc::ioError, "injected: the volume is gone");
        bool bad = false;
        const auto p = win (q, bad);
        if (f_.failRemove) return fail (errc::ioError, "injected: remove failed");
        if (auto s = sharingCheck (p, "remove"); ! s.ok()) return s;
        return real_->removeFile (p);
    }
    Result<void> removeTree (const fs::path& p) override
    {
        if (gone_) return fail (errc::ioError, "injected: the volume is gone");
        if (f_.failRemove) return fail (errc::ioError, "injected: remove failed");
        if (auto s = sharingCheck (p, "remove"); ! s.ok()) return s;
        if (f_.onRemoveTree) f_.onRemoveTree (p);
        return real_->removeTree (p);
    }
    Result<void> resizeFile (const fs::path& p, std::uint64_t n) override { return real_->resizeFile (p, n); }
    Result<void> syncDirectory (const fs::path& p) override
    {
        const int number = ++dirSyncs_;
        if (f_.onSyncDirectory) f_.onSyncDirectory (number, p);
        if (gone_) return fail (errc::ioError, "injected: the volume is gone");
        if (f_.failSync || (f_.failSyncWhen && f_.failSyncWhen (number, p))) return fail (errc::ioError, "injected: sync failed");
        return real_->syncDirectory (p);
    }
    Result<std::uint64_t> freeSpace (const fs::path& p) override { if (f_.freeSpace) return *f_.freeSpace; return real_->freeSpace (p); }
    Result<std::vector<DirEntry>> list (const fs::path& p) override { return real_->list (p); }
    Result<fs::path> resolve (const fs::path& p) override { return real_->resolve (p); }

private:
    Result<void> sharingCheck (const fs::path& p, const char* what) const
    {
        if (f_.refuseWhileOpen)
            if (auto open = openFileWithin (p))
                return fail (errc::ioError, std::string ("emulated Windows sharing violation: ") + what + " " + sv::pathToUtf8 (p)
                                            + " while " + sv::pathToUtf8 (*open) + " is open");
        return {};
    }

    /** With windowsNames: the path as Windows would take it (`bad`: it would refuse the name). */
    fs::path win (const fs::path& p, bool& bad) const
    {
        if (! f_.windowsNames) return p;
        auto name = sv::pathToUtf8 (p.filename());
        if (name.find_first_of ("\"*<>?|") != std::string::npos) { bad = true; return p; }
        if (const auto colon = name.find (':'); colon != std::string::npos) name.erase (colon);
        while (! name.empty() && (name.back() == '.' || name.back() == ' ')) name.pop_back();
        if (name.empty()) { bad = true; return p; }
        return p.parent_path() / sv::utf8ToPath (name);
    }

    /** With caseInsensitive: another entry of p's folder whose name differs from p's only in ASCII case. */
    std::optional<fs::path> caseTwin (const fs::path& p) const
    {
        if (! f_.caseInsensitive) return std::nullopt;
        auto fold = [] (std::string t) { for (auto& c : t) if (c >= 'A' && c <= 'Z') c = (char) (c - 'A' + 'a'); return t; };
        const auto name = sv::pathToUtf8 (p.filename());
        const auto key = fold (name);
        std::error_code ec;
        for (auto& e : fs::directory_iterator (p.parent_path(), ec))
        {
            const auto other = sv::pathToUtf8 (e.path().filename());
            if (other != name && fold (other) == key) return e.path();
        }
        return std::nullopt;
    }

    bool denied (const fs::path& p) const
    {
        return ! f_.denyCreateContaining.empty() && sv::pathToUtf8 (p).find (f_.denyCreateContaining) != std::string::npos;
    }

    class Out final : public OutputFile
    {
    public:
        Out (std::unique_ptr<OutputFile> o, FaultFs& owner) : o_ (std::move (o)), fs_ (owner) {}
        Result<void> write (const void* d, std::size_t n) override
        {
            if (fs_.f_.volumeGoneAfterBytes && fs_.written_ + n > *fs_.f_.volumeGoneAfterBytes) fs_.gone_ = true;
            if (fs_.gone_) return fail (errc::ioError, "injected: the volume is gone");
            if (fs_.f_.diskFullAfterBytes)
            {
                const auto budget = *fs_.f_.diskFullAfterBytes;
                if (fs_.written_ + n > budget)
                {
                    const auto allowed = budget > fs_.written_ ? budget - fs_.written_ : 0;
                    if (allowed) { (void) o_->write (d, (std::size_t) allowed); fs_.written_ += allowed; }
                    return fail (errc::diskFull, "injected: no space left on device");
                }
            }
            fs_.written_ += n;
            return o_->write (d, n);
        }
        Result<std::uint64_t> position() override { return o_->position(); }
        Result<void> seek (std::uint64_t off) override { return o_->seek (off); }
        Result<void> sync() override { if (fs_.gone_) return fail (errc::ioError, "injected: the volume is gone"); if (fs_.f_.failSync) return fail (errc::ioError, "injected: sync failed"); return o_->sync(); }
        Result<void> close() override { return o_->close(); }
    private:
        std::unique_ptr<OutputFile> o_;
        FaultFs& fs_;
    };

    std::unique_ptr<ExportFs> real_;
    Faults f_;
    std::uint64_t written_ = 0;
    int renames_ = 0;
    int dirSyncs_ = 0;
    bool gone_ = false;
};

/** In-memory output file (for ZipWriter unit tests). */
class MemoryOutput final : public OutputFile
{
public:
    std::string bytes;
    Result<void> write (const void* d, std::size_t n) override
    {
        if (pos_ + n > bytes.size()) bytes.resize (pos_ + n);
        std::memcpy (bytes.data() + pos_, d, n);
        pos_ += n;
        return {};
    }
    Result<std::uint64_t> position() override { return (std::uint64_t) pos_; }
    Result<void> seek (std::uint64_t o) override { pos_ = (std::size_t) o; return {}; }
    Result<void> sync() override { return {}; }
    Result<void> close() override { return {}; }
private:
    std::size_t pos_ = 0;
};

} // namespace svtest::exp

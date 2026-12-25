#include "sv/export/Planner.h"
#include <cmath>

#include <algorithm>
#include <map>
#include <set>
#include <tuple>

namespace sv::exp {

const char* hierarchyName (Hierarchy h)
{
    switch (h) { case Hierarchy::tree: return "tree"; case Hierarchy::flat: return "flat"; case Hierarchy::sections: return "sections"; }
    return "?";
}

const char* collisionPolicyName (CollisionPolicy c)
{
    switch (c) { case CollisionPolicy::suffix: return "suffix"; case CollisionPolicy::skip: return "skip"; case CollisionPolicy::fail: return "fail"; }
    return "?";
}

const char* manifestPlacementName (ManifestPlacement m)
{
    switch (m) { case ManifestPlacement::inside: return "inside"; case ManifestPlacement::beside: return "beside"; case ManifestPlacement::none: return "none"; }
    return "?";
}

int writableWordLength (int bits, bool isFloat)
{
    if (isFloat) return bits;
    if (bits <= 0) return 24;
    return bits <= 16 ? 16 : bits <= 24 ? 24 : bits;
}

std::string wordLengthNote (const PlannedItem& p, const AudioTarget& a)
{
    if (p.method == PlannedItem::Method::copy || a.bitDepth > 0) return {};
    const auto& i = p.info;
    const auto bits = outputFormatFor (p, a).bitDepth;
    if (bits == i.bitDepth) return {};
    std::string kind = i.container;
    for (auto& ch : kind) if (ch >= 'a' && ch <= 'z') ch = (char) (ch - 'a' + 'A');
    return (i.bitDepth > 0 ? std::to_string (i.bitDepth) + "-bit source" : (kind.empty() || kind == "WAV" ? std::string ("Compressed") : kind) + " source")
           + ", written as " + std::to_string (bits) + "-bit";
}

OutputFormat outputFormatFor (const PlannedItem& p, const AudioTarget& a)
{
    const auto& i = p.info;
    OutputFormat f { i.container, i.sampleRate, i.bitDepth, i.isFloat, i.channels, "none" };
    if (p.method == PlannedItem::Method::copy) return f;
    f.container = a.container;
    if (a.sampleRate > 0) f.sampleRate = a.sampleRate;
    if (a.bitDepth > 0) { f.bitDepth = a.bitDepth; f.isFloat = a.floatOutput; }
    else
    {
        if (f.bitDepth <= 0) f.isFloat = false;     // no word length of its own: written as integers
        f.bitDepth = writableWordLength (f.bitDepth, f.isFloat);
    }
    if (a.channels > 0) f.channels = a.channels;
    // Dither policy (D-55, proposed, not accepted; docs/parallel/review-04/stream-3.md): dither only where
    // the word length is really reduced, once, at the final quantisation. The renderer applies exactly
    // the mode it is given (sv_render Encode.h), and a two-step export gives it to the last step only.
    f.dither = reducesWordLength (p, f) ? a.ditherMode : "none";
    return f;
}

bool reducesWordLength (const PlannedItem& p, const OutputFormat& f)
{
    if (p.method == PlannedItem::Method::copy || f.isFloat) return false;   // bytes copied; float is not quantised
    const auto& i = p.info;
    // A recipe's result is float64 (doc 11 §2.3): writing it as integers is a word-length reduction. Not
    // examined: a recipe that leaves every sample value as it was (a trim only); it is dithered too.
    if (i.ref.kind == ItemRef::Kind::virtualSample) return true;
    // Sources reach the renderer as float32 (C1): integers of up to 24 bits are exact there, others are not.
    if (i.isFloat || i.bitDepth <= 0 || i.bitDepth > 24) return true;
    std::string c = i.container;
    for (auto& ch : c) if (ch >= 'A' && ch <= 'Z') ch = (char) (ch - 'A' + 'a');
    if (c == "mp3" || c == "ogg" || c == "oga" || c == "m4a") return true;   // decoded lossy audio is not on integer steps
    if (std::fabs (f.sampleRate - i.sampleRate) > 1e-9 || f.channels != i.channels) return true;   // resampled or mixed: new values
    return f.bitDepth < i.bitDepth;   // same samples: exact at the same or a longer word, reduced at a shorter one
}

bool ExportPlan::hasErrors() const
{
    return std::any_of (issues.begin(), issues.end(), [] (const PlanIssue& i) { return i.severity == PlanIssue::Severity::error; });
}

namespace {

struct Candidate
{
    std::string stem, ext;
    std::string name, key;
    bool skipped = false;
    std::string skipReason;
    std::optional<std::size_t> item;   // for issues
};

std::string joinPath (const std::vector<std::string>& parts)
{
    std::string s;
    for (const auto& p : parts) { if (! s.empty()) s += '/'; s += p; }
    return s;
}

/** Deterministic two-pass collision resolution (architecture §5.5). `reserved` holds keys that already
 *  exist in the same folder (sub-folder names, for files). Folders are never skipped. */
void resolveCollisions (std::vector<Candidate*>& cands, const std::set<std::string>& reserved, const ExportSettings& s,
                        bool folders, const std::string& where, std::vector<PlanIssue>& issues)
{
    const NameRules& rules = s.rules;
    std::set<std::string> bareKeys;
    for (auto* c : cands)
    {
        bool fits = true;
        c->name = fitComponent (c->stem, "", c->ext, rules, &fits);
        if (! fits)
            issues.push_back ({ PlanIssue::Severity::error, "name-too-long", "'" + c->name + "' cannot be shortened to the target's limit", c->item });
        c->key = collisionKey (c->name, rules);
        bareKeys.insert (c->key);
    }
    std::set<std::string> taken = reserved;
    std::map<std::string, std::string> firstHolder;   // key -> name that kept it
    for (auto* c : cands)
    {
        if (! taken.count (c->key))
        {
            taken.insert (c->key);
            firstHolder[c->key] = c->name;
            continue;
        }
        const std::string clash = firstHolder.count (c->key) ? firstHolder[c->key] : c->name;
        const auto policy = (folders && s.collisions == CollisionPolicy::skip) ? CollisionPolicy::suffix : s.collisions;
        if (policy == CollisionPolicy::fail)
        {
            issues.push_back ({ PlanIssue::Severity::error, "collision",
                                "'" + c->name + "' collides with '" + clash + "' in '" + where + "'", c->item });
            continue;
        }
        if (policy == CollisionPolicy::skip)
        {
            c->skipped = true;
            c->skipReason = "name collides with '" + clash + "'";
            issues.push_back ({ PlanIssue::Severity::warning, "collision-skipped",
                                "'" + c->name + "' collides with '" + clash + "' in '" + where + "' and is left out", c->item });
            continue;
        }
        const std::string original = c->name;
        for (int k = 2;; ++k)
        {
            bool fits = true;
            const std::string candidate = fitComponent (c->stem, s.collisionSeparator + std::to_string (k), c->ext, rules, &fits);
            const std::string key = collisionKey (candidate, rules);
            if (! bareKeys.count (key) && ! taken.count (key))
            {
                c->name = candidate;
                c->key = key;
                taken.insert (key);
                break;
            }
        }
        issues.push_back ({ PlanIssue::Severity::warning, "collision-renamed",
                            "'" + original + "' collides with '" + clash + "' in '" + where + "'; written as '" + c->name + "'", c->item });
    }
}

struct Entry
{
    ItemRef ref;
    std::vector<std::string> rawPath;   // node names below the root
    std::vector<std::string> outDir;    // output folder components
    std::string nodeName;
    std::int64_t n = 0, count = 0;
};

/** A guard for the recursion only: Groups allows 256 levels, and what a pack can hold is maxPackFolders. */
constexpr int maxWalk = 256;

struct Walker
{
    const CollectionStore& view;
    const ExportSettings& s;
    std::string rootNodeName;
    std::vector<Entry> entries;
    std::vector<std::vector<std::string>> dirs, rawDirs;   // every output folder, pre-order; the same as the tree calls them
    std::vector<PlanIssue> issues;
    std::set<std::int64_t> visiting;

    bool makesFolder (int depth) const
    {
        return s.hierarchy == Hierarchy::tree || (s.hierarchy == Hierarchy::sections && depth == 1);
    }

    void walk (NodeId node, const std::string& nodeName, const std::vector<std::string>& rawPath,
               const std::vector<std::string>& outDir, int depth)
    {
        if (depth > maxWalk || visiting.count (node.value))
        {
            issues.push_back ({ PlanIssue::Severity::error, "tree-invalid", depth > maxWalk ? "'" + nodeName + "' is more than " + std::to_string (maxWalk) + " levels down"
                                                                                            : "'" + nodeName + "' is inside itself", {} });
            return;
        }
        visiting.insert (node.value);
        auto items = view.items (node);
        if (! items)
            issues.push_back ({ PlanIssue::Severity::error, "node-unreadable", "items of '" + nodeName + "': " + items.error().message, {} });
        else
        {
            const auto count = (std::int64_t) items->size();
            std::int64_t n = 0;
            for (const auto& ref : *items)
                entries.push_back ({ ref, rawPath, outDir, nodeName, ++n, count });
        }
        auto children = view.children (node);
        if (! children)
        {
            issues.push_back ({ PlanIssue::Severity::error, "node-unreadable", "children of '" + nodeName + "': " + children.error().message, {} });
            visiting.erase (node.value);
            return;
        }
        std::vector<NodeInfo> infos;
        for (auto c : *children)
        {
            auto info = view.info (c);
            if (! info) { issues.push_back ({ PlanIssue::Severity::error, "node-unreadable", info.error().message, {} }); NodeInfo unknown; unknown.id = c; unknown.name = "?"; infos.push_back (unknown); }
            else infos.push_back (*info);
        }
        std::vector<Candidate> cands (children->size());
        if (makesFolder (depth + 1))
        {
            std::vector<Candidate*> ptrs;
            for (std::size_t i = 0; i < cands.size(); ++i)
            {
                auto clean = sanitiseComponent (infos[i].name, s.rules);
                cands[i].stem = clean.text;
                if (! clean.notes.empty())
                    issues.push_back ({ PlanIssue::Severity::warning, "name-changed", "folder '" + infos[i].name + "': " + clean.notes.front(), {} });
                ptrs.push_back (&cands[i]);
            }
            resolveCollisions (ptrs, {}, s, true, outDir.empty() ? "/" : joinPath (outDir), issues);
        }
        for (std::size_t i = 0; i < children->size(); ++i)
        {
            auto childRaw = rawPath;
            childRaw.push_back (infos[i].name);
            auto childOut = outDir;
            if (makesFolder (depth + 1))
            {
                childOut.push_back (cands[i].name);
                dirs.push_back (childOut);
                rawDirs.push_back (childRaw);
            }
            walk ((*children)[i], infos[i].name, childRaw, childOut, depth + 1);
        }
        visiting.erase (node.value);
    }
};

/** The folders that are one too deep for a pack and lead to something that would be written. */
void refuseTooDeep (const Walker& w, bool emptyToo, std::vector<PlanIssue>& issues)
{
    std::vector<std::pair<std::string, std::string>> found;      // the folder, the one it is in
    std::set<std::vector<std::string>> seen;
    const auto look = [&] (const std::vector<std::string>& out, const std::vector<std::string>& raw)
    {
        constexpr auto most = (std::size_t) maxPackFolders;
        if (out.size() <= most || ! seen.insert ({ out.begin(), out.begin() + maxPackFolders + 1 }).second) return;
        found.push_back ({ raw[most], raw[most - 1] });
    };
    for (const auto& e : w.entries) look (e.outDir, e.rawPath);
    if (emptyToo) for (std::size_t i = 0; i < w.dirs.size(); ++i) look (w.dirs[i], w.rawDirs[i]);
    if (found.empty()) return;
    const auto most = std::to_string (maxPackFolders);
    issues.push_back ({ PlanIssue::Severity::error, tooDeepIssueCode,
                        "The folder '" + found[0].first + "' (in '" + found[0].second + "') "
                        + (found.size() == 1 ? "is" : "and " + std::to_string (found.size() - 1) + " more are") + " too deep: a pack can have " + most
                        + " folders one inside the other. Write all files in one folder, or move " + (found.size() == 1 ? "it" : "them") + " up.", {} });
}

std::string placeOf (const PlannedItem& p) { return p.nodePath.empty() ? std::string ("the pack itself") : "'" + joinPath (p.nodePath) + "'"; }

std::string lowerAscii (std::string s)
{
    for (auto& c : s) if (c >= 'A' && c <= 'Z') c = (char) (c - 'A' + 'a');
    return s;
}

std::string extensionOf (const std::string& fileName)
{
    const auto dot = fileName.rfind ('.');
    if (dot == std::string::npos || dot == 0) return {};
    return fileName.substr (dot);
}

std::string stemOf (const std::string& fileName)
{
    const auto dot = fileName.rfind ('.');
    if (dot == std::string::npos || dot == 0) return fileName;
    return fileName.substr (0, dot);
}

} // namespace

PackRootName packRootName (std::string_view name, const NameRules& rules)
{
    PackRootName r;
    auto clean = sanitiseComponent (name, rules);
    r.nothingLeft = clean.text == "untitled" && ! clean.notes.empty() && clean.notes.back() == "empty name replaced by 'untitled'";
    // Leave room for ".zip" so the folder and the archive share one name.
    const std::string fitted = fitComponent (clean.text, "", ".zip", rules, &r.fits);
    r.text = fitted.substr (0, fitted.size() - 4);
    r.notes = std::move (clean.notes);
    if (r.text != clean.text) r.notes.push_back ("shortened to the target's limit");
    return r;
}

Result<ExportPlan> planExport (const CollectionStore& view, const ItemCatalogue& catalogue, NodeId root, const ExportSettings& s)
{
    auto tmpl = NamingTemplate::parse (s.fileTemplate);
    if (! tmpl) return tmpl.error();
    auto rootInfo = view.info (root);
    if (! rootInfo) return Error { errc::notFound, "root node: " + rootInfo.error().message };

    ExportPlan plan;
    plan.settings = s;
    {
        const auto safe = packRootName (s.pack.name.empty() ? rootInfo->name : s.pack.name, s.rules);
        plan.rootName = safe.text;
        for (const auto& n : safe.notes)
            plan.issues.push_back ({ PlanIssue::Severity::warning, "name-changed", "export root: " + n, {} });
    }

    Walker w { view, s, rootInfo->name, {}, {}, {}, {}, {} };
    w.walk (root, rootInfo->name, {}, {}, 0);
    for (auto& i : w.issues) plan.issues.push_back (std::move (i));
    refuseTooDeep (w, s.keepEmptyFolders, plan.issues);

    const std::string packShort = s.pack.shortName.empty() ? s.pack.name : s.pack.shortName;
    std::int64_t global = 0;
    const bool once = s.identicalOnce && s.hierarchy == Hierarchy::flat;
    std::map<std::tuple<ItemRef::Kind, std::int64_t, std::string>, std::size_t> firstOf;      // what a sample is, by the library: never by its sound or name
    for (std::size_t idx = 0; idx < w.entries.size(); ++idx)
    {
        const Entry& e = w.entries[idx];
        PlannedItem p;
        p.index = idx;
        p.nodePath = e.rawPath;
        p.folder = joinPath (e.outDir);
        auto info = catalogue.describe (e.ref);
        if (info && once)
        {
            const auto [at, fresh] = firstOf.emplace (std::tuple { e.ref.kind, e.ref.id, info->recipeHash }, idx);
            if (! fresh)                               // its reason is given below, when the name of the one written is known
            {
                p.info = *info;
                p.skipped = true;
                p.sameAs = at->second;
                plan.items.push_back (std::move (p));
                continue;
            }
        }
        ++global;
        if (! info)
        {
            p.info.ref = e.ref;
            p.skipped = true;
            p.skipReason = "item unavailable: " + info.error().message;
            plan.issues.push_back ({ PlanIssue::Severity::warning, "item-unavailable", p.skipReason, idx });
            plan.items.push_back (std::move (p));
            continue;
        }
        p.info = *info;
        const ItemInfo& it = p.info;
        if (! it.online)
            plan.issues.push_back ({ PlanIssue::Severity::warning, "source-offline", "'" + it.name + "' is offline; it will be reported as failed", idx });

        // Method and output format.
        const auto& a = s.audio;
        const bool isVirtual = it.ref.kind == ItemRef::Kind::virtualSample;
        bool conforms = true;
        if (a.mode == AudioTarget::Mode::convert)
        {
            const auto& accepted = a.acceptedContainers.empty() ? std::vector<std::string> { a.container } : a.acceptedContainers;
            conforms = std::find (accepted.begin(), accepted.end(), lowerAscii (it.container)) != accepted.end()
                       && (a.sampleRate <= 0 || a.sampleRate == it.sampleRate)
                       && (a.bitDepth <= 0 || (a.bitDepth == it.bitDepth && a.floatOutput == it.isFloat))
                       && (a.channels <= 0 || a.channels == it.channels);
        }
        p.method = (isVirtual || ! conforms) ? PlannedItem::Method::render : PlannedItem::Method::copy;
        if (! isVirtual && ! conforms)
            p.notes.push_back ("converted (conversion-only render)");
        p.outputChannels = (p.method == PlannedItem::Method::render && a.channels > 0) ? a.channels : it.channels;
        const double outRate = (p.method == PlannedItem::Method::render && a.sampleRate > 0) ? a.sampleRate : it.sampleRate;
        const int outBits = (p.method == PlannedItem::Method::render && a.bitDepth > 0) ? a.bitDepth
                          : p.method == PlannedItem::Method::render ? writableWordLength (it.bitDepth, it.isFloat && it.bitDepth > 0) : it.bitDepth;
        if (p.method == PlannedItem::Method::copy)
            p.estimatedBytes = it.bytes;
        else
        {
            const double frames = it.sampleRate > 0 ? (double) it.frames * outRate / it.sampleRate : (double) it.frames;
            p.estimatedBytes = (std::uint64_t) (frames * p.outputChannels * (outBits / 8)) + 512;   // + header and chunks
        }

        // Template values.
        TemplateValues v;
        v["name"] = TemplateValue::ofText (it.name);
        v["original"] = TemplateValue::ofText (stemOf (it.originalFileName));
        if (it.category) v["category"] = TemplateValue::ofText (*it.category);
        if (! e.rawPath.empty()) v["section"] = TemplateValue::ofText (e.rawPath.front());
        v["folder"] = TemplateValue::ofText (e.nodeName);
        if (it.key) v["key"] = TemplateValue::ofText (*it.key);
        if (it.type) v["type"] = TemplateValue::ofText (*it.type);
        if (! s.pack.name.empty()) v["pack"] = TemplateValue::ofText (s.pack.name);
        if (! packShort.empty()) v["pack_short"] = TemplateValue::ofText (packShort);
        if (! s.pack.manufacturer.empty()) v["manufacturer"] = TemplateValue::ofText (s.pack.manufacturer);
        if (! s.pack.version.empty()) v["version"] = TemplateValue::ofText (s.pack.version);
        v["channels"] = TemplateValue::ofText (p.outputChannels == 1 ? "mono" : p.outputChannels == 2 ? "stereo" : std::to_string (p.outputChannels) + "ch");
        v["n"] = TemplateValue::ofInteger (e.n);
        v["global"] = TemplateValue::ofInteger (global);
        v["count"] = TemplateValue::ofInteger (e.count);
        if (it.rootMidi) { v["root_midi"] = TemplateValue::ofInteger (*it.rootMidi); v["root"] = TemplateValue::ofNote (*it.rootMidi); }
        if (it.tempo) v["tempo"] = TemplateValue::ofDecimal (*it.tempo);

        const auto rendered = tmpl->render (v, s.templateOptions);
        for (const auto& m : rendered.missing)
            plan.issues.push_back ({ s.strictTemplate ? PlanIssue::Severity::error : PlanIssue::Severity::warning, "missing-value",
                                     "'" + it.name + "' has no value for {" + m + "}", idx });
        auto clean = sanitiseComponent (rendered.text, s.rules);
        for (const auto& n : clean.notes) p.notes.push_back (n);
        if (! clean.notes.empty())
            plan.issues.push_back ({ PlanIssue::Severity::warning, "name-changed", "'" + rendered.text + "': " + clean.notes.front(), idx });
        p.fileName = clean.text;   // stem for now; the extension is added by collision resolution
        const std::string ext = p.method == PlannedItem::Method::copy ? extensionOf (it.originalFileName) : "." + lowerAscii (a.container);
        p.relativePath = ext;      // temporary carrier of the extension
        plan.items.push_back (std::move (p));
    }

    // File names per output folder, with that folder's sub-folders reserved.
    std::map<std::string, std::vector<std::size_t>> byFolder;
    for (std::size_t i = 0; i < plan.items.size(); ++i)
        if (! plan.items[i].skipped) byFolder[plan.items[i].folder].push_back (i);
    std::map<std::string, std::set<std::string>> subfolderKeys;
    if (s.manifest == ManifestPlacement::inside) subfolderKeys[""].insert (collisionKey (manifestFileName, s.rules));
    for (const auto& d : w.dirs)
    {
        std::vector<std::string> parent (d.begin(), d.end() - 1);
        subfolderKeys[joinPath (parent)].insert (collisionKey (d.back(), s.rules));
    }
    for (auto& [folder, indices] : byFolder)
    {
        std::vector<Candidate> cands (indices.size());
        std::vector<Candidate*> ptrs;
        for (std::size_t k = 0; k < indices.size(); ++k)
        {
            auto& p = plan.items[indices[k]];
            cands[k].stem = p.fileName;
            cands[k].ext = p.relativePath;
            cands[k].item = indices[k];
            ptrs.push_back (&cands[k]);
        }
        resolveCollisions (ptrs, subfolderKeys[folder], s, false, folder.empty() ? "/" : folder, plan.issues);
        for (std::size_t k = 0; k < indices.size(); ++k)
        {
            auto& p = plan.items[indices[k]];
            p.fileName = cands[k].name;
            p.relativePath = folder.empty() ? p.fileName : folder + "/" + p.fileName;
            if (cands[k].skipped) { p.skipped = true; p.skipReason = cands[k].skipReason; }
        }
    }
    for (auto& p : plan.items)
        if (p.skipped && p.fileName.empty()) p.relativePath.clear();
    for (auto& p : plan.items)
    {
        if (! p.sameAs) continue;
        const auto& kept = plan.items[*p.sameAs];
        if (kept.skipped) { p.skipReason = kept.skipReason; p.sameAs.reset(); continue; }        // the collision policy left that one out
        p.skipReason = "the same sample is written once, as '" + kept.relativePath + "'";
        plan.issues.push_back ({ PlanIssue::Severity::warning, writtenOnceIssueCode,
                                 "'" + p.info.name + "' in " + placeOf (p) + " is not written again: it is the same sample as '" + kept.relativePath + "', from " + placeOf (kept), p.index });
    }

    // Folders: every node folder if asked, otherwise only those that lead to a written item.
    std::set<std::string> needed;
    for (const auto& p : plan.items)
    {
        if (p.skipped || p.folder.empty()) continue;
        std::size_t pos = 0;
        while (true)
        {
            pos = p.folder.find ('/', pos);
            needed.insert (p.folder.substr (0, pos));
            if (pos == std::string::npos) break;
            ++pos;
        }
    }
    for (std::size_t i = 0; i < w.dirs.size(); ++i)
    {
        const auto path = joinPath (w.dirs[i]);
        if (s.keepEmptyFolders || needed.count (path)) { plan.folders.push_back (path); continue; }
        ++plan.emptyFolders;
        plan.emptyFolderNames.push_back (joinPath (w.rawDirs[i]));
    }

    // Path limits and the estimate.
    for (const auto& p : plan.items)
    {
        if (p.skipped) continue;
        plan.estimatedBytes += p.estimatedBytes;
        if (s.rules.maxPathUtf16Units)
        {
            const auto full = plan.rootName + "/" + p.relativePath;
            if (pathUtf16Units (full) > s.rules.maxPathUtf16Units)
                plan.issues.push_back ({ PlanIssue::Severity::error, "path-too-long",
                                         "'" + full + "' is longer than " + std::to_string (s.rules.maxPathUtf16Units) + " UTF-16 units", p.index });
        }
    }
    return plan;
}

} // namespace sv::exp

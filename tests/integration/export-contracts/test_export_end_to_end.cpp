// Integration branch only (INTEGRATION-TESTS.md row "Export"; D-48). Not on develop or a stream branch.
//
// A pack project made with Stream B's real organisation (Organiser; contract C3 served by B's
// DatabaseStore), holding originals scanned by Phase 1 and virtual samples saved by Stream C's
// RecipeStore, is rendered by Stream C's FileRenderer (C4) through Stream F's render cache (C6), written
// by Stream F's exporter, and checked by Stream F's independent validator (prototypes/export/validate_export.py).
// Every file and folder of the library is hashed after the sources are written and again at the end:
// nothing may be written inside a library (rule 1, INV-01). It runs on a fresh library and on a released
// library (schema 7) migrated by sv_db through every built-in migration.
//
// The catalogue adapter below (sample_files and virtual_samples to sv::exp::ItemInfo) is test glue: the
// product adapter (Ports.h: "filled at integration by the lead's adapter") does not exist yet.
#include "IntegrationLibrary.h"
#include "RunProgram.h"
#include "sv/audio_io/PcmReader.h"
#include "sv/core/Json.h"
#include "sv/editor/RecipeStore.h"
#include "sv/export/ExportFs.h"
#include "sv/export/Exporter.h"
#include "sv/export/Planner.h"
#include "sv/export/RenderCache.h"
#include "sv/export/Rendering.h"
#include "sv/library/NameParser.h"
#include "sv/recipe/Recipe.h"
#include "sv/recipe/RecipeIO.h"
#include "sv/render/Renderer.h"
#include "sv/virtual/CollectionStore.h"
#include "sv/virtual/Organiser.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <algorithm>
#include <functional>
#include <map>
#include <set>

using namespace svtest;
using namespace svtest::integration;
namespace ex = sv::exp;
namespace c = sv::contracts;
namespace rc = sv::recipe;

namespace {

std::string lower (std::string s)
{
    for (auto& ch : s) if (ch >= 'A' && ch <= 'Z') ch = (char) (ch - 'A' + 'a');
    return s;
}

/** sample_files and virtual_samples as sv::exp::ItemInfo (test glue; see the file comment). */
class DbCatalogue final : public ex::ItemCatalogue
{
public:
    explicit DbCatalogue (sv::db::Database& database) : db (database)
    {
        for (const auto& l : sv::library::listLibraries (db)) roots[l.id] = l.root;
    }
    sv::Result<ex::ItemInfo> describe (const ex::ItemRef& ref) const override
    {
        if (ref.kind == ex::ItemRef::Kind::sample) return sample (ref.id, ref);
        auto st = db.prepare ("SELECT v.source_sample_id, v.name, lower(hex(r.hash)) FROM virtual_samples v JOIN recipes r ON r.id = v.recipe_id WHERE v.id = ?1");
        st.bind (1, ref.id);
        if (! st.step()) return sv::Error { "not_found", "no virtual sample " + std::to_string (ref.id) };
        auto info = sample (st.int64 (0), ref);
        if (! info) return info.error();
        info->name = st.text (1);
        info->recipeHash = st.text (2);
        return info;
    }

private:
    sv::Result<ex::ItemInfo> sample (std::int64_t id, const ex::ItemRef& ref) const
    {
        auto st = db.prepare ("SELECT library_id, rel_path, filename, extension, size_bytes, lower(hex(content_hash)), lower(hex(audio_hash)),"
                              " sample_rate, bit_depth, is_float, channels, frames, status FROM sample_files WHERE id = ?1");
        st.bind (1, id);
        if (! st.step()) return sv::Error { "not_found", "no sample " + std::to_string (id) };
        const auto root = roots.find (st.int64 (0));
        if (root == roots.end()) return sv::Error { "not_found", "no library for sample " + std::to_string (id) };
        ex::ItemInfo i;
        i.ref = ref;
        i.sourcePath = root->second / sv::utf8ToPath (st.text (1));
        i.originalFileName = st.text (2);
        i.name = sv::pathToUtf8 (sv::utf8ToPath (i.originalFileName).stem());
        i.container = lower (st.text (3));
        i.bytes = (std::uint64_t) st.int64 (4);
        i.sourceContentHash = c::hashText (st.text (5));
        i.sourcePcmHash = c::hashText (st.text (6));
        i.sampleRate = (double) st.int64 (7);
        i.bitDepth = st.isNull (8) ? 0 : st.int32 (8);
        i.isFloat = ! st.isNull (9) && st.int64 (9) != 0;
        i.channels = st.int32 (10);
        i.frames = st.int64 (11);
        const auto status = st.text (12);
        i.online = status != "offline" && status != "missing";
        return i;
    }
    sv::db::Database& db;
    std::map<std::int64_t, fs::path> roots;
};

/** Every registered library's root, as the database records it (the migrated fixture's own, offline,
 *  library included): the folders the renderer, the cache and the exporter must never write into. */
std::vector<fs::path> libraryRoots (sv::db::Database& db)
{
    std::vector<fs::path> roots;
    for (const auto& l : sv::library::listLibraries (db)) roots.push_back (l.root);
    return roots;
}

std::vector<SourceSpec> pipelineSources()
{
    WavOptions smpl;  smpl.smplRoot = 36;
    WavOptions acid;  acid.bits = 24; acid.acidTempo = 174.0f; acid.acidRoot = 41;
    WavOptions b24;   b24.bits = 24;
    WavOptions f32;   f32.bits = 32; f32.isFloat = true;
    return {
        { "Drums/Kick 44k1 16 mono smpl.wav",   sine (55, 0.8, 0.3, 44100),     44100, 1, smpl },
        { "Drums/Break 48k 24 stereo acid.wav", sine (110, 0.5, 0.5, 48000, 2), 48000, 2, acid },
        { "Tones/Pad 96k 24 stereo.wav",        sine (220, 0.5, 0.4, 96000, 2), 96000, 2, b24 },
        { "Tones/Air 44k1 float stereo.wav",    sine (440, 0.5, 0.3, 44100, 2), 44100, 2, f32 },
    };
}

int validate (const fs::path& exportPath, const fs::path& sourceMap)
{
    const std::string python = svtest::exp::configuredPython();
    if (python.empty()) return -1;
    const auto script = sourceDir() / "prototypes" / "export" / "validate_export.py";
    return svtest::exp::runProgram ({ python, "-I", sv::pathToUtf8 (script), sv::pathToUtf8 (exportPath), "--source-map", sv::pathToUtf8 (sourceMap) });
}

std::string itemErrors (const ex::ExportReport& rep)
{
    std::string s = "job: " + std::string (ex::jobStateName (rep.state))
                  + (rep.destinationError.code.empty() ? "" : " (" + rep.destinationError.code + ": " + rep.destinationError.message + ")");
    for (const auto& o : rep.items)
        if (o.state != ex::ItemState::done) s += "\n  item " + std::to_string (o.index) + " " + ex::itemStateName (o.state) + " " + o.code + ": " + o.detail;
    return s;
}

/** Everything one integrated export needs, built on one library. */
struct Pipeline
{
    IntegrationLibrary lib;
    sv::virt::Organiser organiser;
    sv::library::Vocabulary vocabulary;
    std::unique_ptr<sv::virt::CollectionStore> store;            // C3: Stream B's DatabaseStore
    DbCatalogue catalogue;
    std::map<std::string, std::int64_t> samples;                 // rel_path -> sample id
    std::map<std::int64_t, rc::Recipe> recipes;                  // virtual sample id -> its stored recipe
    std::map<std::string, std::int64_t> virtuals;                // name -> virtual sample id
    sv::render::FileRenderer renderer;                           // C4: Stream C's renderer
    std::unique_ptr<ex::RenderCache> cache;                      // C6: Stream F's render store
    std::unique_ptr<ex::ExportFs> fsys = ex::makeRealExportFs();
    fs::path out, sourceMap;

    explicit Pipeline (LibraryOrigin origin, const std::vector<SourceSpec>& sources = pipelineSources())
        : lib (origin, sources), organiser (*lib.db), vocabulary (sv::library::Vocabulary::load (*lib.db)),
          store (sv::virt::makeDatabaseStore (*lib.db, vocabulary)), catalogue (*lib.db), renderer (libraryRoots (*lib.db))
    {
        const auto roots = libraryRoots (*lib.db);
        REQUIRE (std::any_of (roots.begin(), roots.end(), [&] (const fs::path& r) { std::error_code ec; return fs::equivalent (r, lib.root, ec); }));
        for (const auto& s : sources) samples[s.rel] = lib.sampleId (s.rel);
        out = lib.tmp.path / "Exports";
        fs::create_directories (out);
        ex::RenderCacheConfig cfg;
        cfg.cacheRoot = lib.tmp.path / "Caches";
        cfg.keptRoot = lib.tmp.path / "Rendered";
        cfg.indexDir = lib.tmp.path / "AppData";
        cfg.libraryRoots = libraryRoots (*lib.db);
        auto opened = ex::RenderCache::open (cfg);
        INFO ((opened.ok() ? std::string ("ok") : opened.error().code + ": " + opened.error().message));
        REQUIRE (opened.ok());
        cache = std::move (*opened);
        sv::json::Value m = sv::json::Value::object();
        for (const auto& [rel, id] : samples) m.set (std::to_string (id), sv::pathToUtf8 (lib.root / sv::utf8ToPath (rel)));
        sourceMap = lib.tmp.path / "source-map.json";
        std::ofstream (sourceMap) << sv::json::write (m);
    }

    /** A virtual sample saved by Stream C's RecipeStore, its recipe made for the scanned source. */
    std::int64_t addVirtual (const std::string& sourceRel, const std::string& name, const std::function<void (rc::Recipe&)>& edit)
    {
        const auto id = samples.at (sourceRel);
        auto st = lib.db->prepare ("SELECT uuid, lower(hex(audio_hash)), sample_rate, channels, frames FROM sample_files WHERE id = ?1");
        st.bind (1, id);
        REQUIRE (st.step());
        auto r = rc::makeNeutral ({ st.text (0), c::hashText (st.text (1)), st.int64 (2), st.int64 (3), st.int64 (4) });
        edit (r);
        sv::editor::RecipeStore recipesDb (*lib.db);
        auto made = recipesDb.create (id, name, r);
        INFO ((made.ok() ? std::string ("ok") : made.error().code + ": " + made.error().message));
        REQUIRE (made.ok());
        auto stored = recipesDb.recipe (made->recipeId);
        REQUIRE (stored.ok());
        recipes.insert_or_assign (made->id, *stored);
        virtuals[name] = made->id;
        return made->id;
    }

    /** A pack project with one collection per section, made with Stream B's Organiser. */
    ex::NodeId packProject (const std::string& name, const std::vector<std::pair<std::string, std::vector<ex::ItemRef>>>& sections)
    {
        sv::virt::NewNode pack;
        pack.kind = ex::NodeKind::packProject;
        pack.name = name;
        auto root = organiser.create (pack);
        INFO ((root.ok() ? std::string ("ok") : root.error().code + ": " + root.error().message));
        REQUIRE (root.ok());
        for (const auto& [section, refs] : sections)
        {
            sv::virt::NewNode col;
            col.kind = ex::NodeKind::collection;
            col.name = section;
            col.parent = *root;
            auto node = organiser.create (col);
            REQUIRE (node.ok());
            auto added = organiser.addItems (*node, refs);
            INFO ((added.ok() ? std::string ("ok") : added.error().code + ": " + added.error().message));
            REQUIRE (added.ok());
            REQUIRE (added->added.size() == refs.size());
        }
        return *root;
    }

    ex::ItemRef sample (const std::string& rel) { return { ex::ItemRef::Kind::sample, samples.at (rel) }; }
    ex::ItemRef virtualSample (const std::string& name) { return { ex::ItemRef::Kind::virtualSample, virtuals.at (name) }; }

    ex::PcmOpener opener() const
    {
        return [] (const ex::ItemInfo& i) -> sv::Result<std::unique_ptr<c::PcmSource>>
        {
            auto reader = sv::audio::PcmReader::open (i.sourcePath);   // C1: the real provider
            if (! reader) return reader.error();
            return std::unique_ptr<c::PcmSource> (std::move (*reader));
        };
    }
    ex::RecipeLookup recipeLookup()
    {
        return [this] (const ex::ItemInfo& i) -> const rc::Recipe*
        {
            const auto it = recipes.find (i.ref.id);
            return it == recipes.end() ? nullptr : &it->second;
        };
    }

    struct Run { ex::ExportReport report; int renders = 0; };
    Run exportPack (ex::NodeId root, const std::string& packName, const ex::AudioTarget& target, ex::TargetKind kind, const std::string& job)
    {
        ex::ExportSettings s;
        s.pack.name = packName;
        s.audio = target;
        auto plan = ex::planExport (*store, catalogue, root, s);
        INFO ((plan.ok() ? std::string ("ok") : plan.error().code + ": " + plan.error().message));
        REQUIRE (plan.ok());
        REQUIRE_FALSE (plan->hasErrors());
        ex::ExportRequest r;
        r.destinationParent = out;
        r.kind = kind;
        r.guard.libraryRoots = libraryRoots (*lib.db);          // every registered library, as the database records it
        r.jobId = job;
        r.createdAt = "2026-12-14T12:00:00.000Z";
        ex::RenderingItemSource src (*fsys, *cache, renderer, opener(), recipeLookup(), plan->settings.audio, job);
        Run run { ex::runExport (*plan, r, *fsys, src), 0 };
        run.renders = src.rendersRequested();
        src.releasePins();
        return run;
    }
};

std::vector<std::pair<std::string, std::string>> methods (const ex::ExportReport& rep)
{
    std::vector<std::pair<std::string, std::string>> v;
    const auto m = sv::json::parse (rep.manifestJson);
    REQUIRE (m.has_value());
    for (const auto& item : (*m)["items"].items()) v.emplace_back (item["name"].asString(), item["method"].asString());
    return v;
}

} // namespace

TEST_CASE ("integration, export end to end: B's collections, C's renderer through F's cache, F's exporter and validator; nothing written in the library",
           "[integration][export][INV-01]")
{
    const auto origin = GENERATE (LibraryOrigin::fresh, LibraryOrigin::migratedSchema7);
    INFO (originName (origin));
    Pipeline p (origin);
    const int newest = sv::db::builtinMigrations().back().version;
    CHECK (p.lib.schemaVersion == newest);
    CHECK (newest >= 12);                                        // 0009 to 0012 are built in on the integration branch
    if (origin == LibraryOrigin::migratedSchema7) CHECK (p.lib.initialSchema == 7);
    CHECK (p.lib.db->scalarInt ("SELECT count(*) FROM sqlite_master WHERE name = 'cache_pins'") == 1);   // migration 12

    // C1 across streams: the PCM hash the scanner stored is the hash the C1 reader gives (the export refuses
    // a source whose PCM is not the catalogue's, and C's recipes name it).
    for (const auto& [rel, id] : p.samples)
    {
        INFO (rel);
        const auto info = p.catalogue.describe ({ ex::ItemRef::Kind::sample, id });
        REQUIRE (info.ok());
        auto reader = sv::audio::PcmReader::open (info->sourcePath);
        REQUIRE (reader.ok());
        CHECK ((*reader)->info().pcmHash == info->sourcePcmHash);
        CHECK ((*reader)->info().contentHash == info->sourceContentHash);
    }

    p.addVirtual ("Drums/Kick 44k1 16 mono smpl.wav", "Kick reversed", [] (rc::Recipe& r)
                  { r.level.gainDb = -6.0; r.region.reverse = true; r.envelope.fadeIn = { 441, rc::Curve::exponential, 0.4 }; });
    p.addVirtual ("Drums/Break 48k 24 stereo acid.wav", "Break up a fifth", [] (rc::Recipe& r) { r.pitch.transposeSemitones = 7; });
    const auto keepPack = p.packProject ("Keep Pack", {
        { "Drums", { p.sample ("Drums/Kick 44k1 16 mono smpl.wav"), p.sample ("Drums/Break 48k 24 stereo acid.wav"),
                     p.virtualSample ("Kick reversed"), p.virtualSample ("Break up a fifth") } },
        { "Tones", { p.sample ("Tones/Pad 96k 24 stereo.wav"), p.sample ("Tones/Air 44k1 float stereo.wav") } } });
    const auto convertPack = p.packProject ("Convert Pack", {
        { "Drums", { p.sample ("Drums/Kick 44k1 16 mono smpl.wav"), p.sample ("Drums/Break 48k 24 stereo acid.wav"), p.virtualSample ("Kick reversed") } },
        { "Tones", { p.sample ("Tones/Pad 96k 24 stereo.wav"), p.sample ("Tones/Air 44k1 float stereo.wav") } } });

    // C3 from B's store: the pack project's sections in user order, with their items.
    const auto sections = p.store->children (keepPack);
    REQUIRE (sections.ok());
    REQUIRE (sections->size() == 2);
    CHECK (p.store->info ((*sections)[0])->name == "Drums");
    CHECK (p.store->items ((*sections)[0])->size() == 4);

    SECTION ("keep the sources' formats, as a folder: originals copied byte for byte, virtual samples rendered")
    {
        const auto run = p.exportPack (keepPack, "Keep Pack", {}, ex::TargetKind::folder, "0190c2a1-7e00-7000-8000-00000000f001");
        INFO (itemErrors (run.report));
        REQUIRE (run.report.state == ex::JobState::completed);
        CHECK (run.report.count (ex::ItemState::done) == 6);
        CHECK (run.renders == 2);                                  // the two virtual samples
        for (const auto& [name, method] : methods (run.report))
        {
            INFO (name);
            CHECK (method == (name == "Kick reversed" || name == "Break up a fifth" ? "render" : "copy"));
        }
        const int rc = validate (run.report.target, p.sourceMap);
        if (rc == -1) WARN ("python3 was not found when configuring: the independent validator did not run");
        else CHECK (rc == 0);

        // The same pack again, to another folder: every render comes from the cache (C6, once per key).
        fs::create_directories (p.out / "again");
        p.out = p.out / "again";
        const auto again = p.exportPack (keepPack, "Keep Pack", {}, ex::TargetKind::folder, "0190c2a1-7e00-7000-8000-00000000f002");
        INFO (itemErrors (again.report));
        REQUIRE (again.report.state == ex::JobState::completed);
        CHECK (again.renders == 0);
    }
    SECTION ("convert to 44.1 kHz 16-bit, as a ZIP: conforming originals copied, the others converted by C's renderer")
    {
        ex::AudioTarget t;
        t.mode = ex::AudioTarget::Mode::convert;
        t.sampleRate = 44100;
        t.bitDepth = 16;
        const auto run = p.exportPack (convertPack, "Convert Pack", t, ex::TargetKind::zip, "0190c2a1-7e00-7000-8000-00000000f003");
        INFO (itemErrors (run.report));
        REQUIRE (run.report.state == ex::JobState::completed);
        CHECK (run.report.count (ex::ItemState::done) == 5);
        CHECK (run.renders == 4);                                  // 48 kHz, 96 kHz and float converted; the virtual sample rendered
        const auto m = sv::json::parse (run.report.manifestJson);
        REQUIRE (m.has_value());
        for (const auto& item : (*m)["items"].items())
        {
            INFO (item["name"].asString());
            CHECK (item["output_format"]["sample_rate"].asNumber() == 44100);
            CHECK (item["output_format"]["bit_depth"].asNumber() == 16);
            CHECK (item["method"].asString() == (item["name"].asString() == "Kick 44k1 16 mono smpl" ? "copy" : "render"));
        }
        const int rc = validate (run.report.target, p.sourceMap);
        if (rc == -1) WARN ("python3 was not found when configuring: the independent validator did not run");
        else CHECK (rc == 0);
    }
    SECTION ("a destination inside the library is refused before anything is written")
    {
        p.out = p.lib.root / "Drums";                               // a folder of the library
        const auto run = p.exportPack (keepPack, "Keep Pack", {}, ex::TargetKind::folder, "0190c2a1-7e00-7000-8000-00000000f004");
        CHECK (run.report.state == ex::JobState::failed);
        CHECK (run.report.destinationError.code == "destination_inside_library");
        CHECK (run.renders == 0);
    }

    // INV-01: after scanning, organising, saving virtual samples, rendering, exporting and releasing the
    // pins, every file and folder of the library is as it was written, and nothing was added to it.
    CHECK (hashTree (p.lib.root) == p.lib.sourcesBefore);
    CHECK (p.lib.sourcesBefore.size() == 6);                     // 4 files and their 2 folders
    CHECK (p.cache->stats().pinnedEntries == 0);                  // every job's pins released
}

TEST_CASE ("integration, export end to end: a virtual sample of a 48 kHz source in a pack converted to 44.1 kHz",
           "[integration][export][conversion]")
{
    // Stream F plans a virtual sample under a converting target as one render at the target rate; Stream
    // C's FileRenderer renders at the source's rate (rate conversion is in convert(), not render()). This
    // checks that the combination exports the item, as a person exporting such a pack would expect.
    Pipeline p (LibraryOrigin::fresh);
    p.addVirtual ("Drums/Break 48k 24 stereo acid.wav", "Break up a fifth", [] (rc::Recipe& r) { r.pitch.transposeSemitones = 7; });
    const auto pack = p.packProject ("Mixed Rate Pack", { { "Drums", { p.virtualSample ("Break up a fifth") } } });
    ex::AudioTarget t;
    t.mode = ex::AudioTarget::Mode::convert;
    t.sampleRate = 44100;
    t.bitDepth = 16;
    const auto run = p.exportPack (pack, "Mixed Rate Pack", t, ex::TargetKind::folder, "0190c2a1-7e00-7000-8000-00000000f005");
    INFO (itemErrors (run.report));
    CHECK (run.report.state == ex::JobState::completed);
    CHECK (hashTree (p.lib.root) == p.lib.sourcesBefore);
}

TEST_CASE ("integration, export end to end: originals and virtual samples of 32 kHz and 22.05 kHz sources converted to 44.1 kHz",
           "[integration][export][conversion]")
{
    // Old break and sampler-era material is often at rates other than 44.1, 48 and 96 kHz. F's export converts an
    // original with convert() and renders a virtual sample at its source's rate, then converts that render
    // (ADR-0030); C's convert() changed rates only between 44.1, 48 and 96 kHz, so these items failed (lead, 20:55).
    auto sources = pipelineSources();
    sources.push_back ({ "Breaks/Amen 32k 16 mono.wav", sine (110, 0.5, 0.5, 32000), 32000, 1, WavOptions {} });
    sources.push_back ({ "Breaks/Think 22k05 16 stereo.wav", sine (220, 0.5, 0.5, 22050, 2), 22050, 2, WavOptions {} });
    Pipeline p (LibraryOrigin::fresh, sources);
    p.addVirtual ("Breaks/Amen 32k 16 mono.wav", "Amen down an octave", [] (rc::Recipe& r) { r.pitch.transposeSemitones = -12; });
    p.addVirtual ("Breaks/Think 22k05 16 stereo.wav", "Think reversed", [] (rc::Recipe& r) { r.region.reverse = true; });
    const auto pack = p.packProject ("Old Rates Pack", { { "Breaks", { p.sample ("Breaks/Amen 32k 16 mono.wav"), p.sample ("Breaks/Think 22k05 16 stereo.wav"),
                                                                       p.virtualSample ("Amen down an octave"), p.virtualSample ("Think reversed") } } });
    ex::AudioTarget t;
    t.mode = ex::AudioTarget::Mode::convert;
    t.sampleRate = 44100;
    t.bitDepth = 16;
    const auto run = p.exportPack (pack, "Old Rates Pack", t, ex::TargetKind::folder, "0190c2a1-7e00-7000-8000-00000000f006");
    INFO (itemErrors (run.report));
    CHECK (run.report.state == ex::JobState::completed);
    CHECK (run.report.count (ex::ItemState::done) == 4);
    // every file written is at 44.1 kHz and as long as round-half-even (frames x 44100 / source rate): the originals
    // (0.5 s) 22,050 frames each, the octave-down virtual sample (32,000 frames at 32 kHz) 44,100, the reversed one 22,050
    std::multiset<std::int64_t> lengths;
    bool rates = true;
    if (! run.report.target.empty() && fs::exists (run.report.target))
        for (const auto& e : fs::recursive_directory_iterator (run.report.target))
        {
            if (e.path().extension() != ".wav") continue;
            auto reader = sv::audio::PcmReader::open (e.path());
            REQUIRE (reader.ok());
            const auto info = (*reader)->info();
            rates = rates && info.sampleRate == 44100;
            lengths.insert (info.frames);
        }
    CHECK (rates);
    CHECK (lengths == std::multiset<std::int64_t> { 22050, 22050, 22050, 44100 });
    CHECK (hashTree (p.lib.root) == p.lib.sourcesBefore);
}

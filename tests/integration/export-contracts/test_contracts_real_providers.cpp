// Integration branch only (INTEGRATION-TESTS.md row "Contracts"; D-48). Not on develop or a stream branch.
//
// The guarantee tests of tests/contracts/test_contracts.cpp, which run there against trivial mocks, run
// here against each contract's real provider:
//   C1 pcm-access/1.2      sv::audio::PcmReader (Phase 1 / Stream A)
//   C2 embedding/1.2       sv::ml::testing::BandEnergyProvider (Stream D's reference provider; D has no
//                          production model yet, D-13)
//   C3 collections/1.1     sv::virt::makeDatabaseStore (Stream B), over nodes made with B's Organiser
//   C4 render/1.2          sv::render::FileRenderer (Stream C)
//   C6 render-cache/1.0    sv::exp::RenderCache (Stream F), filled by C's FileRenderer with C's real keys
//   C7 organisation-backup sv::virt makeBackup / readBackup / writeBackupFile / restore (Stream B)
// The same steps and expectations as the mock tests wherever the contract states them; where a mock test
// depends on the mock (sizes, a 1.1 renderer), the step is adapted or listed in
// docs/parallel/integration/EXPORT-CONTRACTS-2026-12-14.md.
#include "IntegrationLibrary.h"
#include "RunProgram.h"
#include "sv/audio_io/PcmReader.h"
#include "sv/contracts/Collections.h"
#include "sv/contracts/Embedding.h"
#include "sv/contracts/OrganisationBackup.h"
#include "sv/contracts/PcmAccess.h"
#include "sv/contracts/Render.h"
#include "sv/contracts/RenderCache.h"
#include "sv/core/Json.h"
#include "sv/editor/RecipeStore.h"
#include "sv/export/RenderCache.h"
#include "sv/library/NameParser.h"
#include "sv/ml/testing/BandEnergyProvider.h"
#include "sv/recipe/Recipe.h"
#include "sv/recipe/RecipeIO.h"
#include "sv/render/Render.h"
#include "sv/render/Renderer.h"
#include "sv/virtual/Backup.h"
#include "sv/virtual/CollectionStore.h"
#include "sv/virtual/Organiser.h"

#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <cmath>
#include <cstring>

using namespace svtest;
using namespace svtest::integration;
namespace c = sv::contracts;

namespace {

/** The C1 PCM hash, written out from PcmAccess.h's definition independently of any provider (as in
 *  tests/contracts/test_contracts.cpp). */
std::string pcmHashOf (const std::vector<std::vector<float>>& planar, int rate)
{
    sv::Xxh3Stream h;
    const std::string header = "sv-pcm-f32le/1:" + std::to_string (rate) + ":" + std::to_string (planar.size());
    h.update (header.data(), header.size());
    for (std::size_t i = 0; i < planar[0].size(); ++i)
        for (const auto& ch : planar)
        {
            std::uint32_t u;
            std::memcpy (&u, &ch[i], 4);
            const unsigned char le[4] = { (unsigned char) u, (unsigned char) (u >> 8), (unsigned char) (u >> 16), (unsigned char) (u >> 24) };
            h.update (le, 4);
        }
    return c::hashText (h.digest().hex());
}

std::string fileBytes (const fs::path& p)
{
    std::ifstream f (p, std::ios::binary);
    return std::string ((std::istreambuf_iterator<char> (f)), std::istreambuf_iterator<char>());
}

template <class T>
std::string resultText (const sv::Result<T>& r) { return r.ok() ? std::string ("ok") : r.error().code + ": " + r.error().message; }

/** Reads a whole C1 source into planar buffers. */
std::vector<std::vector<float>> readAll (const c::PcmSource& s)
{
    std::vector<std::vector<float>> planar ((std::size_t) s.info().channels, std::vector<float> ((std::size_t) s.info().frames));
    std::vector<float*> ptrs;
    for (auto& ch : planar) ptrs.push_back (ch.data());
    auto got = s.read (0, s.info().frames, ptrs.data());
    REQUIRE (got.ok());
    REQUIRE (*got == s.info().frames);
    return planar;
}

std::vector<SourceSpec> fourSources()
{
    WavOptions b24; b24.bits = 24;
    return {
        { "Kicks/Kick A.wav", sine (55, 0.8, 0.2, 44100), 44100, 1, {} },
        { "Kicks/Kick B.wav", sine (60, 0.8, 0.2, 44100), 44100, 1, {} },
        { "Snares/Snare A.wav", noise (0.5, 0.2, 44100, 3), 44100, 1, b24 },
        { "Snares/Snare B.wav", noise (0.5, 0.2, 44100, 4), 44100, 1, b24 },
    };
}

/** A virtual sample of a scanned source, saved by Stream C's RecipeStore. */
std::int64_t saveVirtual (IntegrationLibrary& lib, std::int64_t sampleId, const std::string& name, double gainDb)
{
    auto st = lib.db->prepare ("SELECT uuid, lower(hex(audio_hash)), sample_rate, channels, frames FROM sample_files WHERE id = ?1");
    st.bind (1, sampleId);
    REQUIRE (st.step());
    auto r = sv::recipe::makeNeutral ({ st.text (0), c::hashText (st.text (1)), st.int64 (2), st.int64 (3), st.int64 (4) });
    r.level.gainDb = gainDb;
    auto made = sv::editor::RecipeStore (*lib.db).create (sampleId, name, r);
    INFO (resultText (made));
    REQUIRE (made.ok());
    return made->id;
}

sv::virt::NodeId makeNode (sv::virt::Organiser& o, sv::virt::NodeKind kind, const std::string& name, std::optional<sv::virt::NodeId> parent = std::nullopt)
{
    sv::virt::NewNode n;
    n.kind = kind;
    n.name = name;
    n.parent = parent;
    auto id = o.create (n);
    INFO (resultText (id));
    REQUIRE (id.ok());
    return *id;
}

} // namespace

// ---- C1: Stream A's PcmReader ---------------------------------------------------------------------------

TEST_CASE ("C1 against the real provider (PcmReader): hash texts, exact frames, range errors, decoder", "[integration][contracts][c1]")
{
    TempDir t;
    const std::vector<std::vector<float>> planar { { 0.0f, 0.25f, 0.5f, 0.75f, -0.5f }, { -0.25f, 0.125f, -0.125f, 0.375f, 1.0f } };
    std::vector<float> interleaved;
    for (std::size_t i = 0; i < planar[0].size(); ++i) for (const auto& ch : planar) interleaved.push_back (ch[i]);
    WavOptions f32; f32.bits = 32; f32.isFloat = true;
    const auto file = t.path / "exact.wav";
    writeWav (file, interleaved, 48000, 2, f32);

    auto reader = sv::audio::PcmReader::open (file);
    INFO (resultText (reader));
    REQUIRE (reader.ok());
    const c::PcmSource& src = **reader;
    CHECK (src.info().channels == 2);
    CHECK (src.info().sampleRate == 48000);
    CHECK (src.info().frames == 5);
    CHECK (c::isHashText (src.info().pcmHash));
    CHECK (src.info().pcmHash == pcmHashOf (planar, 48000));                          // the definition, computed independently
    const auto bytes = fileBytes (file);
    CHECK (src.info().contentHash == c::hashText (sv::xxh3_128 (bytes.data(), bytes.size()).hex()));
    CHECK_FALSE (src.info().decoder.empty());                                         // 1.2: decoder provenance
    CHECK_FALSE (src.sourceFileUtf8().empty());

    float a[8] = {}, b[8] = {};
    float* out[2] = { a, b };
    auto r = src.read (3, 8, out);
    REQUIRE (r.ok());
    CHECK (*r == 2);
    CHECK (a[0] == 0.75f); CHECK (a[1] == -0.5f); CHECK (b[0] == 0.375f); CHECK (b[1] == 1.0f);
    CHECK (*src.read (5, 4, out) == 0);
    CHECK (src.read (6, 1, out).error().code == c::pcmErrorReadRange);
    CHECK (src.read (-1, 1, out).error().code == c::pcmErrorReadRange);
    CHECK (src.read (0, -1, out).error().code == c::pcmErrorReadRange);
}

// ---- C2: Stream D's reference provider ------------------------------------------------------------------

TEST_CASE ("C2 against the real provider (D's BandEnergyProvider): input identity, normalisation, decoder, regions, errors", "[integration][contracts][c2]")
{
    TempDir t;
    const auto file = t.path / "tone.wav";
    writeWav (file, sine (440, 0.5, 0.5, 44100), 44100, 1);
    auto reader = sv::audio::PcmReader::open (file);                                  // a real C1 source, so the decoder is real
    REQUIRE (reader.ok());
    const auto info = (*reader)->info();
    const auto planar = readAll (**reader);
    const float* cp[1] = { planar[0].data() };

    sv::ml::testing::BandEnergyProvider prov;
    c::EmbeddingProvider& asContract = prov;
    auto e = asContract.embed (info, cp, info.frames);
    INFO (resultText (e));
    REQUIRE (e.ok());
    CHECK ((int) e->values.size() == asContract.dimension());
    double norm = 0;
    for (float v : e->values) norm += (double) v * v;
    CHECK (std::abs (std::sqrt (norm) - 1.0) <= 1e-5);
    CHECK (e->inputHash == info.pcmHash + "/" + asContract.preprocessingVersion());
    CHECK (c::inputHashSource (e->inputHash) == info.pcmHash);
    CHECK (c::preprocessingOf (e->inputHash) == asContract.preprocessingVersion());
    CHECK (e->model == asContract.model());
    CHECK (e->decoder == info.decoder);                                               // 1.2
    CHECK_FALSE (info.decoder.empty());
    CHECK_FALSE (e->region.has_value());                                              // the whole source

    auto same = asContract.embed (info, cp, info.frames);
    REQUIRE (same.ok());
    CHECK (same->values == e->values);                                                // reproducible
    CHECK (c::comparable (*e, *same));
    CHECK (c::sameInput (*e, *same));

    const std::int64_t half = info.frames / 2;
    auto first = prov.embedRegion (info, cp, 0, half);
    const float* secondPtr[1] = { planar[0].data() + half };
    auto second = prov.embedRegion (info, secondPtr, half, info.frames - half);
    auto firstAgain = prov.embedRegion (info, cp, 0, half);
    REQUIRE (first.ok()); REQUIRE (second.ok()); REQUIRE (firstAgain.ok());
    CHECK (first->region == c::EmbeddingRegion { 0, half });
    CHECK (first->inputHash == second->inputHash);                                    // the region is not part of inputHash
    CHECK (c::sameInput (*first, *firstAgain));
    CHECK_FALSE (c::sameInput (*first, *second));
    CHECK_FALSE (c::sameInput (*e, *first));
    CHECK (c::comparable (*first, *second));

    const std::vector<float> zeros ((std::size_t) info.frames, 0.f);
    const float* zp[1] = { zeros.data() };
    CHECK (asContract.embed (info, zp, info.frames).error().code == "silent_input");
    auto badInfo = info;
    badInfo.pcmHash = "not-a-hash";
    CHECK (asContract.embed (badInfo, cp, info.frames).error().code == "invalid_input");
    CHECK (asContract.embed (info, cp, 10).error().code == "too_short");
}

// ---- C3: Stream B's store over a real library database -------------------------------------------------

TEST_CASE ("C3 against the real provider (B's DatabaseStore): user order, items, node info, count and paging", "[integration][contracts][c3]")
{
    IntegrationLibrary lib (LibraryOrigin::fresh, fourSources());
    sv::virt::Organiser o (*lib.db);
    const auto vocabulary = sv::library::Vocabulary::load (*lib.db);
    const auto store = sv::virt::makeDatabaseStore (*lib.db, vocabulary);
    const c::CollectionStore& s = *store;

    // The mock test's tree: Bass (folder) before Drums (group), Kicks (collection) in Drums.
    const auto drums = makeNode (o, c::NodeKind::group, "Drums");
    const auto bass = makeNode (o, c::NodeKind::folder, "Bass");
    REQUIRE (o.move (bass, std::nullopt, 0).ok());                                   // the person puts Bass first
    const auto kicks = makeNode (o, c::NodeKind::collection, "Kicks", drums);
    std::vector<c::ItemRef> refs;
    for (const auto& src : fourSources()) refs.push_back ({ c::ItemRef::Kind::sample, lib.sampleId (src.rel) });
    for (int i = 0; i < 3; ++i) refs.push_back ({ c::ItemRef::Kind::virtualSample, saveVirtual (lib, refs[(std::size_t) i].id, "Variation " + std::to_string (i), -3.0 * (i + 1)) });
    std::reverse (refs.begin(), refs.end());                                         // user order, not id order
    auto added = o.addItems (kicks, refs);
    INFO (resultText (added));
    REQUIRE (added.ok());

    auto roots = s.children (std::nullopt);
    REQUIRE (roots.ok());
    CHECK (*roots == std::vector<c::NodeId> { bass, drums });
    CHECK (*s.children (drums) == std::vector<c::NodeId> { kicks });
    CHECK (s.items (drums)->empty());                                                // a group has no items: empty, not an error
    CHECK (*s.items (kicks) == refs);
    CHECK (s.info (kicks)->name == "Kicks");
    CHECK (s.info (kicks)->parent == drums);
    CHECK (s.info (kicks)->kind == c::NodeKind::collection);
    CHECK_FALSE (s.info (kicks)->uuid.empty());
    CHECK (s.info (c::NodeId { 999999 }).error().code == "not_found");

    // 1.1: count and paging.
    CHECK (*s.count (kicks) == 7);
    CHECK (*s.count (drums) == 0);
    CHECK (s.count (c::NodeId { 999999 }).error().code == "not_found");
    CHECK (*s.items (kicks, 0, 3) == std::vector<c::ItemRef> (refs.begin(), refs.begin() + 3));
    CHECK (*s.items (kicks, 3, 3) == std::vector<c::ItemRef> (refs.begin() + 3, refs.begin() + 6));
    CHECK (*s.items (kicks, 6, 3) == std::vector<c::ItemRef> (refs.begin() + 6, refs.end()));
    CHECK (s.items (kicks, 7, 3)->empty());
    CHECK (s.items (kicks, 50, 3)->empty());
    CHECK (s.items (kicks, 2, 0)->empty());
    CHECK (s.items (kicks, -1, 3).error().code == "invalid_argument");
    CHECK (s.items (kicks, 0, -1).error().code == "invalid_argument");
    CHECK (s.items (c::NodeId { 999999 }, 0, 3).error().code == "not_found");
    std::vector<c::ItemRef> joined;
    for (std::int64_t off = 0;; off += 2)
    {
        auto page = s.items (kicks, off, 2);
        REQUIRE (page.ok());
        if (page->empty()) break;
        joined.insert (joined.end(), page->begin(), page->end());
    }
    CHECK (joined == refs);
    CHECK (hashTree (lib.root) == lib.sourcesBefore);
}

// ---- C4: Stream C's FileRenderer -----------------------------------------------------------------------

TEST_CASE ("C4 against the real provider (C's FileRenderer): keys before rendering, file names, determinism, cancellation, where it writes", "[integration][contracts][c4]")
{
    TempDir t;
    const auto sources = t.path / "Sources";
    const auto out = t.path / "Out";
    fs::create_directories (out);
    writeWav (sources / "tone.wav", sine (220, 0.5, 0.25, 44100), 44100, 1);
    auto reader = sv::audio::PcmReader::open (sources / "tone.wav");
    REQUIRE (reader.ok());
    const c::PcmSource& src = **reader;
    sv::render::FileRenderer renderer ({ sources });                                  // `sources` stands in for a registered library
    const c::Renderer& asContract = renderer;
    const c::CancelToken go;

    c::RenderSettings s;
    auto before = asContract.conversionKeyFor (src.info(), s);
    INFO (resultText (before));
    REQUIRE (before.ok());
    auto rendered = renderer.convert (src, s, out, go);
    INFO (resultText (rendered));
    REQUIRE (rendered.ok());
    CHECK (*before == rendered->key);
    CHECK (rendered->key.sourcePcmHash == src.info().pcmHash);
    CHECK (rendered->key.recipeHash == c::conversionOnlyRecipeHash);
    CHECK (rendered->file == out / (c::renderKeyDigest (rendered->key) + ".wav"));
    CHECK (fs::exists (rendered->file));
    auto again = renderer.convert (src, s, out, go);
    REQUIRE (again.ok());
    CHECK (again->key == rendered->key);
    CHECK (again->outputSha256 == rendered->outputSha256);                            // same key, same bytes
    CHECK (again->outputSha256 == sv::sha256Hex (fileBytes (again->file)));

    auto flac = s;
    flac.format = "flac";                                                             // the key refuses what the render refuses
    CHECK (asContract.conversionKeyFor (src.info(), flac).error().code == "unsupported_settings");
    CHECK (renderer.convert (src, flac, out, go).error().code == "unsupported_settings");

    // A recipe: keyFor equals the render's key.
    const auto recipe = sv::recipe::makeNeutral ({ "4bf21da7-2d14-5401-b704-60a0eaa88772", src.info().pcmHash, static_cast<std::int64_t> (src.info().sampleRate),
                                                   src.info().channels, src.info().frames });
    auto rk = asContract.keyFor (src.info(), recipe, s);
    REQUIRE (rk.ok());
    auto rr = renderer.render (src, recipe, s, out, go);
    INFO (resultText (rr));
    REQUIRE (rr.ok());
    CHECK (*rk == rr->key);
    CHECK (rr->key.recipeHash == sv::recipe::recipeHash (recipe));

    // Cancellation and where it may write: nothing is left behind.
    c::CancelToken stop;
    stop.cancel();
    const auto empty = t.path / "Empty";
    fs::create_directories (empty);
    CHECK (renderer.convert (src, s, empty, stop).error().code == "cancelled");
    CHECK (fs::is_empty (empty));
    CHECK (renderer.convert (src, s, t.path / "missing", go).error().code == "output_directory_missing");
    const auto inLibrary = sources / "Renders";
    fs::create_directories (inLibrary);
    CHECK (renderer.convert (src, s, inLibrary, go).error().code == "output_in_library");
    CHECK (fs::is_empty (inLibrary));
    sv::render::FileRenderer unprotected;                                             // no library roots: only the source's own folder is refused
    CHECK (unprotected.convert (src, s, sources, go).error().code == "output_next_to_source");
    CHECK (fs::is_empty (inLibrary));
    std::size_t inSources = 0;
    for (auto& e : fs::recursive_directory_iterator (sources)) if (e.is_regular_file()) ++inSources;
    CHECK (inSources == 1);                                                           // only the source itself
}

// ---- C6: Stream F's render store, filled by Stream C's renderer -----------------------------------------

TEST_CASE ("C6 against the real provider (F's RenderCache with C's FileRenderer): once per key, pins per owner, eviction, kept area", "[integration][contracts][c6]")
{
    TempDir t;
    auto planarOf = [] (float v) { sv::render::SourcePcm p; p.sampleRate = 44100; p.channels = { std::vector<float> (64, v) }; return p; };
    const sv::render::MemoryPcmSource a (planarOf (0.25f)), b (planarOf (0.5f)), d (planarOf (0.75f)), e (planarOf (0.875f));
    sv::render::FileRenderer renderer;
    const c::CancelToken go;
    const c::RenderSettings settings;
    int renders = 0;
    auto keyOf = [&] (const c::PcmSource& s) { auto k = renderer.conversionKeyFor (s.info(), settings); REQUIRE (k.ok()); return *k; };
    auto via = [&] (const c::PcmSource& s)
    { return [&renderer, &go, &settings, &renders, src = &s] (const fs::path& dir) { ++renders; return renderer.convert (*src, settings, dir, go); }; };

    // The real render size sets the budget: room for two cache renders, as in the mock test.
    fs::create_directories (t.path / "probe");
    auto probe = renderer.convert (a, settings, t.path / "probe", go);
    REQUIRE (probe.ok());
    const auto size = (std::uint64_t) fs::file_size (probe->file);
    sv::exp::RenderCacheConfig cfg;
    cfg.cacheRoot = t.path / "Caches";
    cfg.keptRoot = t.path / "Rendered";
    cfg.indexDir = t.path / "AppData";
    cfg.budgetBytes = size * 2 + size / 2;
    auto opened = sv::exp::RenderCache::open (cfg);
    INFO (resultText (opened));
    REQUIRE (opened.ok());
    c::RenderCache& cache = **opened;

    const c::PinOwner job1 { c::PinOwner::Kind::exportJob, "job-1" }, job2 { c::PinOwner::Kind::exportJob, "job-2" };
    const c::PinOwner pack { c::PinOwner::Kind::packProject, "pack-1" };
    auto ea = cache.acquire (keyOf (a), c::CacheArea::cache, job1, via (a));
    INFO (resultText (ea));
    REQUIRE (ea.ok());
    CHECK (ea->id == c::renderKeyDigest (keyOf (a)));
    CHECK (ea->file.filename().string() == ea->id + ".wav");
    CHECK (cache.acquire (keyOf (a), c::CacheArea::cache, job2, via (a)).ok());
    CHECK (renders == 1);                                                             // the second request reuses the render
    CHECK (cache.find (keyOf (a))->pins.size() == 2);
    CHECK (cache.release (keyOf (a), job1).ok());
    CHECK (cache.find (keyOf (a))->pins == std::vector<c::PinOwner> { job2 });       // job1's release kept job2's pin
    CHECK (cache.release (keyOf (a), job1).error().code == "not_found");

    // A render whose key differs from the request is refused and leaves nothing staged.
    CHECK (cache.acquire (keyOf (b), c::CacheArea::cache, job1, via (a)).error().code == "render_mismatch");

    CHECK (cache.acquire (keyOf (b), c::CacheArea::cache, pack, via (b)).ok());
    CHECK (cache.releaseOwner (pack) == 1);
    CHECK (cache.acquire (keyOf (d), c::CacheArea::kept, pack, via (d)).ok());
    const int rendersSoFar = renders;
    // A cache request for a key that is already kept reuses that entry ("an existing entry is reused"):
    // no render. (The mock test makes a second, cache-area copy here; the contract does not ask for one,
    // and F serves the kept entry, so eviction is checked below with a new key.)
    CHECK (cache.acquire (keyOf (d), c::CacheArea::cache, job1, via (d)).ok());
    CHECK (renders == rendersSoFar);
    // A third cache render goes over the budget: the least recently used unpinned entry (b) is evicted;
    // the pinned ones (a, e) and the kept one (d) stay.
    CHECK (cache.acquire (keyOf (e), c::CacheArea::cache, job1, via (e)).ok());
    CHECK (renders == rendersSoFar + 1);
    CHECK (cache.find (keyOf (a)).has_value());
    CHECK_FALSE (cache.find (keyOf (b)).has_value());
    CHECK (cache.find (keyOf (e)).has_value());
    CHECK (cache.find (keyOf (d)).has_value());
    CHECK (cache.releaseOwner (job1) == 2);                                           // e's pin, and the recorded pin on kept d
    const auto rep = cache.enforceBudget();
    CHECK (rep.evicted == 0);                                                         // a and e fit the budget
    CHECK_FALSE (rep.overBudget);
    CHECK (cache.clearCacheArea().evicted == 1);                                      // e; a is still pinned by job2
    CHECK (cache.find (keyOf (a)).has_value());
    REQUIRE (cache.find (keyOf (d)).has_value());
    CHECK (cache.find (keyOf (d))->area == c::CacheArea::kept);

    const auto plan = cache.planKeptCleanup ({ c::renderKeyDigest (keyOf (d)) });
    REQUIRE (plan.items.size() == 1);
    CHECK (fs::exists (plan.items[0].file));
    CHECK (*cache.removeKept (plan) == 1);
    CHECK_FALSE (fs::exists (plan.items[0].file));

    // The area folders never lie inside a registered library (refused at open).
    sv::exp::RenderCacheConfig inside = cfg;
    inside.cacheRoot = t.path / "Library" / "Caches";
    inside.keptRoot = t.path / "Library" / "Rendered";
    inside.indexDir = t.path / "AppData2";
    inside.libraryRoots = { t.path / "Library" };
    fs::create_directories (t.path / "Library");
    CHECK (sv::exp::RenderCache::open (inside).error().code == "inside_library");
}

// ---- C7: Stream B's organisation backup -----------------------------------------------------------------

TEST_CASE ("C7 against the real provider (B's backup): document constants, read order, integrity, limits, restore never touches audio or drops items",
           "[integration][contracts][c7]")
{
    IntegrationLibrary lib (LibraryOrigin::fresh, fourSources());
    sv::virt::Organiser o (*lib.db);
    const auto group = makeNode (o, c::NodeKind::group, "Drums");
    const auto kicks = makeNode (o, c::NodeKind::collection, "All drums", group);
    std::vector<c::ItemRef> refs;
    for (const auto& src : fourSources()) refs.push_back ({ c::ItemRef::Kind::sample, lib.sampleId (src.rel) });
    REQUIRE (o.addItems (kicks, refs).ok());

    sv::virt::BackupOptions opts;
    opts.iconFolder = lib.tmp.path / "icons";
    auto doc = sv::virt::makeBackup (o, opts);
    INFO (resultText (doc));
    REQUIRE (doc.ok());
    CHECK ((*doc)["format"].asString() == c::backupFormat);
    CHECK ((*doc)["version"].asString() == c::backupVersionText);
    CHECK ((*doc)[c::backupIntegrityMember]["algorithm"].asString() == c::backupIntegrityAlgorithm);
    const auto value = (*doc)[c::backupIntegrityMember]["value"].asString();
    CHECK (value.size() == 64);
    CHECK (std::all_of (value.begin(), value.end(), [] (char ch) { return (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f'); }));

    const auto text = sv::virt::backupText (*doc);
    const auto read = sv::virt::readBackup (text);
    INFO (resultText (read));
    REQUIRE (read.ok());
    CHECK (read->summary.items == 4);

    // Read order: JSON, format, version (before integrity), integrity.
    CHECK (sv::virt::readBackup ("{ not json").error().code == "damaged");
    CHECK (sv::virt::readBackup ("{\"format\":\"something-else\",\"version\":\"1.0\"}").error().code == "damaged");
    auto newerMinor = *doc;
    newerMinor.set ("version", std::string ("1.1"));                                  // its checksum is now wrong too: version is checked first
    CHECK (sv::virt::readBackup (sv::virt::backupText (newerMinor)).error().code == "newer_version");
    auto newerMajor = *doc;
    newerMajor.set ("version", std::string ("2.0"));
    CHECK (sv::virt::readBackup (sv::virt::backupText (newerMajor)).error().code == "newer_version");
    auto edited = *doc;
    edited.set ("created_by", std::string ("someone else"));                          // any edit breaks the checksum
    CHECK (sv::virt::readBackup (sv::virt::backupText (edited)).error().code == "damaged");

    // Files: never written inside a library; larger than the limit refused before reading.
    CHECK (sv::virt::writeBackupFile (o, lib.root / "Kicks" / "backup.json", opts).error().code == "not_allowed");
    const auto file = lib.tmp.path / "Backups" / "organisation.json";
    fs::create_directories (file.parent_path());
    REQUIRE (sv::virt::writeBackupFile (o, file, opts).ok());
    CHECK (sv::virt::readBackupFile (file).ok());
    const auto huge = lib.tmp.path / "Backups" / "huge.json";
    std::ofstream (huge).put ('{');
    fs::resize_file (huge, c::maxBackupBytes + 1);                                    // sparse where the file system allows
    CHECK (sv::virt::readBackupFile (huge).error().code == "too_large");
    fs::remove (huge);

    // Restore into another library that holds only two of the four samples: the two are matched by
    // content, the other two are kept as pending items, never dropped; no audio is read, written or moved.
    const auto all = fourSources();
    const std::vector<SourceSpec> two (all.begin(), all.begin() + 2);
    IntegrationLibrary other (LibraryOrigin::fresh, two);
    sv::virt::Organiser o2 (*other.db);
    REQUIRE (sv::virt::probeCapabilities (*other.db).pendingItems);                   // B's migration (0009) is built in
    auto plan = sv::virt::planRestore (o2, *read);
    INFO (resultText (plan));
    REQUIRE (plan.ok());
    CHECK (plan->unresolved == 2);
    sv::virt::RestoreOptions ro;
    ro.iconFolder = other.tmp.path / "icons";
    auto restored = sv::virt::restore (o2, *plan, ro);
    INFO (resultText (restored));
    REQUIRE (restored.ok());
    CHECK (restored->items == 2);
    CHECK (restored->unresolved.size() == 2);
    CHECK (restored->pending == 2);
    CHECK (hashTree (lib.root) == lib.sourcesBefore);
    CHECK (hashTree (other.root) == other.sourcesBefore);
}

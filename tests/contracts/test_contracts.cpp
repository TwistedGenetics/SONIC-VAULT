// Integration contracts C1-C7 (modules/sv_contracts): compile-time checks of each interface, and a
// small test per contract against a trivial mock written here. The mocks show that each contract can be
// implemented and used as documented; they are not the providers' implementations.
#include <catch2/catch_test_macros.hpp>
#include "TestSupport.h"
#include "sv/contracts/Collections.h"
#include "sv/contracts/Embedding.h"
#include "sv/contracts/OrganisationBackup.h"
#include "sv/contracts/PcmAccess.h"
#include "sv/contracts/Provenance.h"
#include "sv/contracts/Render.h"
#include "sv/contracts/RenderCache.h"
#include "sv/core/Hash.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <map>
#include <regex>
#include <set>
#include <sstream>
#include <type_traits>

namespace c = sv::contracts;
using namespace svtest;

// ---- compile-time shape -------------------------------------------------------------------------------
static_assert (std::is_abstract_v<c::PcmSource> && std::has_virtual_destructor_v<c::PcmSource>);
static_assert (std::is_abstract_v<c::EmbeddingProvider> && std::has_virtual_destructor_v<c::EmbeddingProvider>);
static_assert (std::is_abstract_v<c::CollectionStore> && std::has_virtual_destructor_v<c::CollectionStore>);
static_assert (std::is_abstract_v<c::Renderer> && std::has_virtual_destructor_v<c::Renderer>);
static_assert (std::is_abstract_v<c::RenderCache> && std::has_virtual_destructor_v<c::RenderCache>);
static_assert (std::is_same_v<decltype (&c::PcmSource::read),
                              sv::Result<std::int64_t> (c::PcmSource::*) (std::int64_t, std::int64_t, float* const*) const>);
static_assert (std::is_same_v<decltype (&c::EmbeddingProvider::embed),
                              sv::Result<c::Embedding> (c::EmbeddingProvider::*) (const c::PcmInfo&, const float* const*, std::int64_t)>);
static_assert (std::is_same_v<decltype (&c::EmbeddingProvider::preprocessingVersion), std::string (c::EmbeddingProvider::*)() const>);
static_assert (std::is_same_v<decltype (&c::CollectionStore::children),
                              sv::Result<std::vector<c::NodeId>> (c::CollectionStore::*) (std::optional<c::NodeId>) const>);
static_assert (std::is_same_v<decltype (&c::Renderer::render),
                              sv::Result<c::RenderResult> (c::Renderer::*) (const c::PcmSource&, const sv::recipe::Recipe&, const c::RenderSettings&,
                                                                            const std::filesystem::path&, const c::CancelToken&)>);
static_assert (std::is_same_v<decltype (&c::Renderer::convert),
                              sv::Result<c::RenderResult> (c::Renderer::*) (const c::PcmSource&, const c::RenderSettings&,
                                                                            const std::filesystem::path&, const c::CancelToken&)>);
static_assert (c::isHashText ("xxh3-128:0123456789abcdef0123456789abcdef"));
static_assert (! c::isHashText ("xxh3-128:0123456789ABCDEF0123456789abcdef"));    // upper case
static_assert (! c::isHashText ("0123456789abcdef0123456789abcdef"));             // bare hex
static_assert (c::hashHexOf ("xxh3-128:0123456789abcdef0123456789abcdef") == "0123456789abcdef0123456789abcdef");
static_assert (c::preprocessingOf ("xxh3-128:00000000000000000000000000000000/clap-48k-mono-10s/1+ort-coreml-fp16")
               == "clap-48k-mono-10s/1+ort-coreml-fp16");
static_assert (c::automaticMayReplace ({ c::ValueSource::dsp, false, false }));
static_assert (! c::automaticMayReplace ({ c::ValueSource::userConfirmed, false, false }));
static_assert (c::canReadBackupVersion (1, 0) && ! c::canReadBackupVersion (1, 1) && ! c::canReadBackupVersion (2, 0)
               && ! c::canReadBackupVersion (0, 9));

namespace {

// "name/MAJOR.MINOR" with a lower-case kebab name and decimal numbers.
bool isContractVersion (std::string_view v)
{
    static const std::regex re ("^[a-z][a-z0-9-]*/[0-9]+\\.[0-9]+$");
    return std::regex_match (std::string (v), re);
}

std::string pcmHashOf (const std::vector<std::vector<float>>& planar, int rate)
{
    // The definition in PcmAccess.h, written out independently of any provider.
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

// ---- C1 mock: an in-memory source -----------------------------------------------------------------------
class MemorySource final : public c::PcmSource
{
public:
    MemorySource (std::vector<std::vector<float>> planar, int rate) : data (std::move (planar))
    {
        i.channels = (int) data.size();
        i.sampleRate = rate;
        i.frames = (std::int64_t) data[0].size();
        i.pcmHash = pcmHashOf (data, rate);
    }
    const c::PcmInfo& info() const override { return i; }
    sv::Result<std::int64_t> read (std::int64_t start, std::int64_t count, float* const* out) const override
    {
        if (start < 0 || count < 0 || start > i.frames) return sv::Error { c::pcmErrorReadRange, "frames out of range" };
        const std::int64_t n = std::min (count, i.frames - start);
        for (int ch = 0; ch < i.channels; ++ch) std::copy_n (data[(std::size_t) ch].data() + start, n, out[ch]);
        return n;
    }
private:
    std::vector<std::vector<float>> data;
    c::PcmInfo i;
};

// ---- C2 mock: a deterministic provider ------------------------------------------------------------------
class MockProvider final : public c::EmbeddingProvider
{
public:
    explicit MockProvider (std::string preprocessing) : prep (std::move (preprocessing)) {}
    int dimension() const override { return 4; }
    c::ModelId model() const override { return { "sv-test-mock", "1.0", std::string (64, '0') }; }
    std::string preprocessingVersion() const override { return prep; }
    sv::Result<c::Embedding> embed (const c::PcmInfo& info, const float* const* ch, std::int64_t frames) override
    {
        if (info.channels <= 0 || frames <= 0) return sv::Error { "invalid_input", "no audio" };
        double sum[4] = { 0, 0, 0, 0 };
        for (std::int64_t k = 0; k < frames; ++k) sum[k % 4] += std::abs ((double) ch[0][k]);
        double norm = 0;
        for (double s : sum) norm += s * s;
        if (! (norm > 0)) return sv::Error { "silent_input", "all zero" };
        c::Embedding e { model(), {}, c::makeInputHash (info.pcmHash, prep), info.decoder, std::nullopt };
        for (double s : sum) e.values.push_back ((float) (s / std::sqrt (norm)));
        return e;
    }
private:
    std::string prep;
};

// ---- C3 mock: an in-memory tree -------------------------------------------------------------------------
class TreeStore final : public c::CollectionStore
{
public:
    std::map<std::int64_t, c::NodeInfo> nodes;
    std::map<std::int64_t, std::vector<c::ItemRef>> itemLists;
    sv::Result<std::vector<c::NodeId>> children (std::optional<c::NodeId> parent) const override
    {
        if (parent && ! nodes.count (parent->value)) return sv::Error { "not_found", "no such node" };
        std::vector<const c::NodeInfo*> v;
        for (auto& [id, n] : nodes) if (n.parent == parent) v.push_back (&n);
        std::sort (v.begin(), v.end(), [] (auto* a, auto* b) { return a->position < b->position; });
        std::vector<c::NodeId> out;
        for (auto* n : v) out.push_back (n->id);
        return out;
    }
    sv::Result<std::vector<c::ItemRef>> items (c::NodeId id) const override
    {
        const auto it = nodes.find (id.value);
        if (it == nodes.end()) return sv::Error { "not_found", "no such node" };
        if (it->second.kind == c::NodeKind::group) return std::vector<c::ItemRef> {};
        const auto l = itemLists.find (id.value);
        return l == itemLists.end() ? std::vector<c::ItemRef> {} : l->second;
    }
    sv::Result<c::NodeInfo> info (c::NodeId id) const override
    {
        const auto it = nodes.find (id.value);
        if (it == nodes.end()) return sv::Error { "not_found", "no such node" };
        return it->second;
    }
};

// ---- C4 mock: a conversion-only renderer writing a deterministic file ---------------------------------
class MockRenderer final : public c::Renderer
{
public:
    sv::Result<c::RenderResult> render (const c::PcmSource&, const sv::recipe::Recipe&, const c::RenderSettings&,
                                        const std::filesystem::path&, const c::CancelToken&) override
    {
        return sv::Error { "unsupported_stage", "the mock renders no recipes" };
    }
    sv::Result<c::RenderResult> convert (const c::PcmSource& source, const c::RenderSettings& s,
                                         const std::filesystem::path& dir, const c::CancelToken& cancel) override
    {
        std::error_code ec;
        if (! std::filesystem::is_directory (dir, ec)) return sv::Error { "output_directory_missing", "no such folder" };
        if (cancel.cancelled()) return sv::Error { "cancelled", "the render was cancelled" };
        const auto& info = source.info();
        std::vector<std::vector<float>> planar ((std::size_t) info.channels, std::vector<float> ((std::size_t) info.frames));
        std::vector<float*> ptrs;
        for (auto& ch : planar) ptrs.push_back (ch.data());
        auto got = source.read (0, info.frames, ptrs.data());
        if (! got) return got.error();
        // "Encoding": the first channel's float bytes (deterministic, not a real WAV).
        std::string bytes ((const char*) planar[0].data(), planar[0].size() * sizeof (float));
        c::RenderResult r;
        auto key = conversionKeyFor (info, s);
        if (! key) return key.error();
        r.key = *key;
        r.frames = info.frames;
        r.outputSha256 = sv::sha256Hex (bytes);
        r.file = dir / (c::renderKeyDigest (r.key) + "." + s.format);
        const auto temp = dir / ("." + c::renderKeyDigest (r.key) + ".partial");
        std::ofstream (temp, std::ios::binary).write (bytes.data(), (std::streamsize) bytes.size());
        std::filesystem::rename (temp, r.file, ec);
        if (ec) return sv::Error { "write_failed", ec.message() };
        return r;
    }
    sv::Result<c::RenderKey> conversionKeyFor (const c::PcmInfo& info, const c::RenderSettings& s) const override
    {
        if (s.format != "wav") return sv::Error { "unsupported_settings", "the mock writes wav only" };
        return c::RenderKey { info.pcmHash, c::conversionOnlyRecipeHash, sv::sha256Hex ("mock-settings:" + s.format), "0.0.1-mock" };
    }
};

/** A 1.1-style provider that implements neither 1.2 function: it must still compile and refuse them. */
class RendererWithoutKeys final : public c::Renderer
{
public:
    sv::Result<c::RenderResult> render (const c::PcmSource&, const sv::recipe::Recipe&, const c::RenderSettings&,
                                        const std::filesystem::path&, const c::CancelToken&) override
    { return sv::Error { "unsupported_stage", "none" }; }
    sv::Result<c::RenderResult> convert (const c::PcmSource&, const c::RenderSettings&,
                                         const std::filesystem::path&, const c::CancelToken&) override
    { return sv::Error { "unsupported_settings", "none" }; }
};

// ---- C6 mock: an in-memory index over real files, with LRU and per-owner pins --------------------------
class MockCache final : public c::RenderCache
{
public:
    MockCache (std::filesystem::path folder, std::uint64_t budgetBytes) : root (std::move (folder)), budget (budgetBytes)
    {
        std::filesystem::create_directories (root / "cache");
        std::filesystem::create_directories (root / "kept");
    }
    int renders = 0;

    std::optional<c::CacheEntry> find (const c::RenderKey& key) override
    {
        for (auto area : { c::CacheArea::kept, c::CacheArea::cache })
            if (auto it = entries.find ({ c::renderKeyDigest (key), area }); it != entries.end()) { it->second.lastUse = ++clock; return it->second.entry; }
        return std::nullopt;
    }
    sv::Result<c::CacheEntry> acquire (const c::RenderKey& key, c::CacheArea area, const c::PinOwner& owner, const RenderInto& render) override
    {
        const std::string id = c::renderKeyDigest (key);
        auto it = entries.find ({ id, area });
        if (it == entries.end())
        {
            const auto staging = root / ".staging" / std::to_string (++clock);
            std::filesystem::create_directories (staging);
            ++renders;
            auto r = render (staging);
            if (! r) { std::filesystem::remove_all (staging); return r.error(); }
            if (! (r->key == key) || r->file.parent_path() != staging)
            { std::filesystem::remove_all (staging); return sv::Error { "render_mismatch", "the render does not match the request" }; }
            Slot s;
            s.entry = { id, key, area, root / (area == c::CacheArea::kept ? "kept" : "cache") / (id + r->file.extension().string()),
                        (std::uint64_t) std::filesystem::file_size (r->file), r->outputSha256, {} };
            std::filesystem::rename (r->file, s.entry.file);
            std::filesystem::remove_all (staging);
            it = entries.emplace (std::make_pair (id, area), std::move (s)).first;
        }
        auto& pins = it->second.entry.pins;
        if (! std::binary_search (pins.begin(), pins.end(), owner)) pins.insert (std::lower_bound (pins.begin(), pins.end(), owner), owner);
        it->second.lastUse = ++clock;
        auto out = it->second.entry;
        enforceBudget();
        return out;
    }
    sv::Result<void> release (const c::RenderKey& key, const c::PinOwner& owner) override
    {
        for (auto& [k, s] : entries)
            if (k.first == c::renderKeyDigest (key))
                if (auto p = std::find (s.entry.pins.begin(), s.entry.pins.end(), owner); p != s.entry.pins.end()) { s.entry.pins.erase (p); return {}; }
        return sv::Error { "not_found", "no such pin" };
    }
    std::size_t releaseOwner (const c::PinOwner& owner) override
    {
        std::size_t n = 0;
        for (auto& [k, s] : entries) n += (std::size_t) std::erase (s.entry.pins, owner);
        return n;
    }
    c::EvictionReport enforceBudget() override { return evict (false); }
    c::EvictionReport clearCacheArea() override { return evict (true); }
    c::KeptCleanupPlan planKeptCleanup (const std::vector<std::string>& ids) const override
    {
        c::KeptCleanupPlan p;
        for (auto& id : ids)
            if (auto it = entries.find ({ id, c::CacheArea::kept }); it != entries.end())
            { p.items.push_back ({ id, it->second.entry.file, it->second.entry.bytes }); p.bytes += it->second.entry.bytes; }
        return p;
    }
    sv::Result<std::size_t> removeKept (const c::KeptCleanupPlan& plan) override
    {
        std::size_t n = 0;
        for (auto& item : plan.items)
        {
            std::error_code ec;
            if (std::filesystem::file_size (item.file, ec) != item.bytes || ec) continue;
            std::filesystem::remove (item.file, ec);
            entries.erase ({ item.id, c::CacheArea::kept });
            ++n;
        }
        return n;
    }

private:
    struct Slot { c::CacheEntry entry; std::uint64_t lastUse = 0; };
    c::EvictionReport evict (bool all)
    {
        c::EvictionReport rep;
        auto cacheBytes = [&] { std::uint64_t b = 0; for (auto& [k, s] : entries) if (k.second == c::CacheArea::cache) b += s.entry.bytes; return b; };
        std::vector<std::pair<std::uint64_t, std::pair<std::string, c::CacheArea>>> order;
        for (auto& [k, s] : entries)
            if (k.second == c::CacheArea::cache && s.entry.pins.empty()) order.push_back ({ s.lastUse, k });
        std::sort (order.begin(), order.end());
        for (auto& [use, k] : order)
        {
            if (! all && cacheBytes() <= budget) break;
            auto& e = entries.at (k).entry;
            std::filesystem::remove (e.file);
            rep.bytesFreed += e.bytes;
            ++rep.evicted;
            entries.erase (k);
        }
        rep.cacheBytesAfter = cacheBytes();
        for (auto& [k, s] : entries) if (k.second == c::CacheArea::cache && ! s.entry.pins.empty()) rep.pinnedBytes += s.entry.bytes;
        rep.overBudget = rep.cacheBytesAfter > budget;
        return rep;
    }
    std::filesystem::path root;
    std::uint64_t budget;
    std::uint64_t clock = 0;
    std::map<std::pair<std::string, c::CacheArea>, Slot> entries;
};

std::set<std::string> checkList (const std::string& schema, const std::string& table)
{
    const auto at = schema.find ("CREATE TABLE " + table + " (");
    REQUIRE (at != std::string::npos);
    const std::string body = schema.substr (at, schema.find (");", at) - at);
    std::smatch m;
    static const std::regex re ("source\\s+TEXT\\s+NOT NULL CHECK \\(source IN \\(([^)]*)\\)\\)");
    REQUIRE (std::regex_search (body, m, re));
    std::set<std::string> names;
    static const std::regex item ("'([a-z_]+)'");
    const std::string list = m[1];
    for (auto it = std::sregex_iterator (list.begin(), list.end(), item); it != std::sregex_iterator(); ++it) names.insert ((*it)[1]);
    return names;
}

} // namespace

TEST_CASE ("Every contract carries a version of the form name/MAJOR.MINOR", "[contracts]")
{
    CHECK (std::string (c::pcmAccessContractVersion) == "pcm-access/1.2");
    CHECK (std::string (c::embeddingContractVersion) == "embedding/1.2");
    CHECK (std::string (c::collectionsContractVersion) == "collections/1.1");
    CHECK (std::string (c::renderContractVersion) == "render/1.2");
    CHECK (std::string (c::provenanceContractVersion) == "provenance/1.0");
    CHECK (std::string (c::renderCacheContractVersion) == "render-cache/1.0");
    CHECK (std::string (c::organisationBackupContractVersion) == "organisation-backup/1.0");
    for (const char* v : { c::pcmAccessContractVersion, c::embeddingContractVersion, c::collectionsContractVersion, c::renderContractVersion,
                           c::provenanceContractVersion, c::renderCacheContractVersion, c::organisationBackupContractVersion })
    {
        INFO (v);
        CHECK (isContractVersion (v));
    }
}

TEST_CASE ("C1: hash texts, and an in-memory source reads exact frames with range errors", "[contracts][c1]")
{
    CHECK (c::hashText ("0123456789abcdef0123456789abcdef") == "xxh3-128:0123456789abcdef0123456789abcdef");
    CHECK (c::hashText ("0123").empty());
    CHECK (c::hashText ("0123456789ABCDEF0123456789ABCDEF").empty());
    CHECK (c::hashHexOf ("sha256:00").empty());
    // The definition's header text and byte order, checked on a value computed by hand: one mono
    // frame of 1.0f is the bytes 00 00 80 3F after "sv-pcm-f32le/1:8000:1".
    {
        sv::Xxh3Stream h;
        const char bytes[] = "sv-pcm-f32le/1:8000:1\x00\x00\x80\x3F";
        h.update (bytes, sizeof bytes - 1);
        CHECK (pcmHashOf ({ { 1.0f } }, 8000) == c::hashText (h.digest().hex()));
    }

    MemorySource src ({ { 0.f, 1.f, 2.f, 3.f, 4.f }, { 10.f, 11.f, 12.f, 13.f, 14.f } }, 48000);
    CHECK (c::isHashText (src.info().pcmHash));
    CHECK (src.info().contentHash.empty());
    CHECK (src.sourceFileUtf8().empty());
    float a[8] = {}, b[8] = {};
    float* out[2] = { a, b };
    auto r = src.read (3, 8, out);
    REQUIRE (r.ok());
    CHECK (*r == 2);
    CHECK (a[0] == 3.f); CHECK (a[1] == 4.f); CHECK (b[0] == 13.f); CHECK (b[1] == 14.f);
    CHECK (*src.read (5, 4, out) == 0);
    CHECK (src.read (6, 1, out).error().code == "read_range");
    CHECK (src.read (-1, 1, out).error().code == "read_range");
    CHECK (src.read (0, -1, out).error().code == "read_range");
}

TEST_CASE ("C2: inputHash is the PCM hash and the preprocessing version, split at the first slash", "[contracts][c2]")
{
    MemorySource src ({ { 0.5f, -0.25f, 0.125f, 1.0f, -1.0f, 0.75f } }, 44100);
    std::vector<float> ch (6);
    float* p[1] = { ch.data() };
    REQUIRE (src.read (0, 6, p).ok());
    const float* cp[1] = { ch.data() };

    MockProvider prov ("mock-preproc/1+cpu-fp32");
    auto e = prov.embed (src.info(), cp, 6);
    REQUIRE (e.ok());
    CHECK ((int) e->values.size() == prov.dimension());
    double norm = 0;
    for (float v : e->values) norm += (double) v * v;
    CHECK (std::abs (std::sqrt (norm) - 1.0) <= 1e-5);
    CHECK (e->inputHash == src.info().pcmHash + "/mock-preproc/1+cpu-fp32");
    CHECK (c::inputHashSource (e->inputHash) == src.info().pcmHash);
    CHECK (c::preprocessingOf (e->inputHash) == "mock-preproc/1+cpu-fp32");

    auto same = MockProvider ("mock-preproc/1+cpu-fp32").embed (src.info(), cp, 6);
    auto otherPrep = MockProvider ("mock-preproc/1+ane-fp16").embed (src.info(), cp, 6);
    REQUIRE (same.ok()); REQUIRE (otherPrep.ok());
    CHECK (c::comparable (*e, *same));
    CHECK_FALSE (c::comparable (*e, *otherPrep));
    auto otherWeights = *same;
    otherWeights.model.weightsSha256 = std::string (64, '1');
    CHECK_FALSE (c::comparable (*e, otherWeights));
    auto noPrep = *same;
    noPrep.inputHash = src.info().pcmHash;
    CHECK_FALSE (c::comparable (noPrep, noPrep));
    CHECK (c::inputHashSource (noPrep.inputHash).empty());

    std::vector<float> zeros (6, 0.f);
    const float* zp[1] = { zeros.data() };
    CHECK (prov.embed (src.info(), zp, 6).error().code == "silent_input");
}

TEST_CASE ("C2 1.2: decoder provenance is recorded and the input identity includes the region", "[contracts][c2]")
{
    MemorySource src ({ { 0.5f, -0.25f, 0.125f, 1.0f, -1.0f, 0.75f, 0.25f, -0.5f } }, 44100);
    auto info = src.info();
    info.decoder = "dr_wav/0.14.7";
    std::vector<float> ch (8);
    float* p[1] = { ch.data() };
    REQUIRE (src.read (0, 8, p).ok());
    const float* cp[1] = { ch.data() };

    MockProvider prov ("mock-preproc/1+cpu-fp32");
    auto whole = prov.embed (info, cp, 8);
    REQUIRE (whole.ok());
    CHECK (whole->decoder == "dr_wav/0.14.7");
    CHECK_FALSE (whole->region.has_value());               // whole source

    auto first = *whole;   first.region = c::EmbeddingRegion { 0, 4 };
    auto second = *whole;  second.region = c::EmbeddingRegion { 4, 4 };
    auto firstAgain = *whole; firstAgain.region = c::EmbeddingRegion { 0, 4 };
    CHECK (first.inputHash == second.inputHash);           // the region is not part of inputHash
    CHECK (c::sameInput (*whole, *whole));
    CHECK (c::sameInput (first, firstAgain));
    CHECK_FALSE (c::sameInput (first, second));
    CHECK_FALSE (c::sameInput (*whole, first));
    CHECK (c::comparable (first, second));                 // comparability is about model and preprocessing only

    auto otherDecoder = *whole;
    otherDecoder.decoder = "dr_wav/0.15.0";
    CHECK (c::sameInput (*whole, otherDecoder));           // recorded, not compared: a PCM change changes pcmHash
}

TEST_CASE ("C3: a store lists children in user order, items, and node info", "[contracts][c3]")
{
    TreeStore s;
    auto node = [&] (std::int64_t id, std::optional<std::int64_t> parent, c::NodeKind kind, std::string name, int pos)
    {
        c::NodeInfo n;
        n.id = { id }; n.uuid = "uuid-" + std::to_string (id); n.kind = kind; n.name = std::move (name); n.position = pos;
        if (parent) n.parent = c::NodeId { *parent };
        s.nodes[id] = n;
    };
    node (1, std::nullopt, c::NodeKind::group, "Drums", 1);
    node (2, std::nullopt, c::NodeKind::folder, "Bass", 0);
    node (3, 1, c::NodeKind::collection, "Kicks", 0);
    s.itemLists[3] = { { c::ItemRef::Kind::sample, 7 }, { c::ItemRef::Kind::virtualSample, 2 } };

    CHECK (*s.children (std::nullopt) == std::vector<c::NodeId> { { 2 }, { 1 } });
    CHECK (*s.children (c::NodeId { 1 }) == std::vector<c::NodeId> { { 3 } });
    CHECK (s.items (c::NodeId { 1 })->empty());           // a group has no items: empty, not an error
    CHECK (s.items (c::NodeId { 3 })->size() == 2);
    CHECK (s.info (c::NodeId { 3 })->name == "Kicks");
    CHECK (s.info (c::NodeId { 3 })->parent == c::NodeId { 1 });
    CHECK (s.info (c::NodeId { 99 }).error().code == "not_found");
}

TEST_CASE ("C3 1.1: count and paged items, by their defaults over items(node)", "[contracts][c3]")
{
    TreeStore s;
    c::NodeInfo folder;
    folder.id = { 5 }; folder.uuid = "uuid-5"; folder.kind = c::NodeKind::folder; folder.name = "Breaks"; folder.position = 0;
    s.nodes[5] = folder;
    c::NodeInfo group = folder;
    group.id = { 6 }; group.uuid = "uuid-6"; group.kind = c::NodeKind::group; group.name = "Kits"; group.position = 1;
    s.nodes[6] = group;
    std::vector<c::ItemRef> all;
    for (std::int64_t i = 0; i < 7; ++i) all.push_back ({ i % 2 ? c::ItemRef::Kind::virtualSample : c::ItemRef::Kind::sample, 100 + i });
    s.itemLists[5] = all;

    // Consumers use the interface; a provider that overrides items(node) and wants the paging overload on
    // its own type adds `using CollectionStore::items;`.
    const c::CollectionStore& store = s;
    CHECK (*store.count (c::NodeId { 5 }) == 7);
    CHECK (*store.count (c::NodeId { 6 }) == 0);                        // a group: no items
    CHECK (store.count (c::NodeId { 99 }).error().code == "not_found");
    CHECK (*store.items (c::NodeId { 5 }, 0, 3) == std::vector<c::ItemRef> (all.begin(), all.begin() + 3));
    CHECK (*store.items (c::NodeId { 5 }, 3, 3) == std::vector<c::ItemRef> (all.begin() + 3, all.begin() + 6));
    CHECK (*store.items (c::NodeId { 5 }, 6, 3) == std::vector<c::ItemRef> (all.begin() + 6, all.end()));  // short last page
    CHECK (store.items (c::NodeId { 5 }, 7, 3)->empty());                // offset at the end
    CHECK (store.items (c::NodeId { 5 }, 50, 3)->empty());               // offset past the end
    CHECK (store.items (c::NodeId { 5 }, 2, 0)->empty());                // limit 0
    CHECK (store.items (c::NodeId { 5 }, -1, 3).error().code == "invalid_argument");
    CHECK (store.items (c::NodeId { 5 }, 0, -1).error().code == "invalid_argument");
    CHECK (store.items (c::NodeId { 99 }, 0, 3).error().code == "not_found");
    std::vector<c::ItemRef> joined;                                     // pages of 2 rebuild the whole list in order
    for (std::int64_t off = 0;; off += 2)
    {
        auto page = store.items (c::NodeId { 5 }, off, 2);
        REQUIRE (page.ok());
        if (page->empty()) break;
        joined.insert (joined.end(), page->begin(), page->end());
    }
    CHECK (joined == all);
}

TEST_CASE ("C4 1.2: the key given before rendering equals the key of the render", "[contracts][c4]")
{
    TempDir t;
    MemorySource src ({ { 0.25f, 0.5f, -0.5f } }, 44100);
    MockRenderer renderer;
    const c::Renderer& asContract = renderer;
    c::RenderSettings s;
    auto before = asContract.conversionKeyFor (src.info(), s);
    REQUIRE (before.ok());
    c::CancelToken cancel;
    auto rendered = renderer.convert (src, s, t.path, cancel);
    REQUIRE (rendered.ok());
    CHECK (*before == rendered->key);
    CHECK (rendered->file.filename().string() == c::renderKeyDigest (*before) + ".wav");
    s.format = "flac";                                                   // same errors as the render itself
    CHECK (asContract.conversionKeyFor (src.info(), s).error().code == "unsupported_settings");

    RendererWithoutKeys old;                                             // a 1.1 provider still compiles
    const c::Renderer& oldContract = old;
    CHECK (oldContract.conversionKeyFor (src.info(), c::RenderSettings {}).error().code == "unsupported_operation");
}

TEST_CASE ("C4: the render key text and digest, and a conversion-only render", "[contracts][c4]")
{
    const c::RenderKey k { "xxh3-128:0123456789abcdef0123456789abcdef", c::conversionOnlyRecipeHash, std::string (32, 'a') + std::string (32, 'b'), "0.1.0" };
    c::RenderKey kk = k;
    kk.settingsHash.clear();
    for (int i = 0; i < 32; ++i) kk.settingsHash += "ab";
    CHECK (c::renderKeyText (kk) == "sv-render-key/1\nxxh3-128:0123456789abcdef0123456789abcdef\nsv-conversion-only/1\n"
                                    "abababababababababababababababababababababababababababababababab\n0.1.0\n");
    // Expected digest computed independently with Python's hashlib.sha256 over the text above.
    CHECK (c::renderKeyDigest (kk) == "05b74e9028e504ad82f3c379d701f36ffbce1051cadb078a11eaef06b8bf8070");
    CHECK_FALSE (k == kk);

    TempDir t;
    MemorySource src ({ { 0.25f, 0.5f, -0.5f } }, 44100);
    MockRenderer renderer;
    c::CancelToken go;
    auto r = renderer.convert (src, {}, t.path, go);
    REQUIRE (r.ok());
    CHECK (r->key.sourcePcmHash == src.info().pcmHash);
    CHECK (r->key.recipeHash == "sv-conversion-only/1");
    CHECK (r->file == t.path / (c::renderKeyDigest (r->key) + ".wav"));
    CHECK (std::filesystem::exists (r->file));
    auto again = renderer.convert (src, {}, t.path, go);
    REQUIRE (again.ok());
    CHECK (again->key == r->key);
    CHECK (again->outputSha256 == r->outputSha256);       // determinism: same key, same bytes

    c::CancelToken stop;
    stop.cancel();
    TempDir t2;
    CHECK (renderer.convert (src, {}, t2.path, stop).error().code == "cancelled");
    CHECK (std::filesystem::is_empty (t2.path));          // a cancelled render leaves nothing
    CHECK (renderer.convert (src, {}, t.path / "missing", go).error().code == "output_directory_missing");
}

TEST_CASE ("C5: source names are the schema's, and automatic values never replace the user's", "[contracts][c5]")
{
    std::ifstream in (sourceDir() / "schema" / "sonic_vault.sql");
    std::stringstream ss;
    ss << in.rdbuf();
    const std::string schema = ss.str();
    std::set<std::string> all, automatic;
    for (auto s : { c::ValueSource::filename, c::ValueSource::folder, c::ValueSource::embedded, c::ValueSource::dsp, c::ValueSource::ai,
                    c::ValueSource::fused, c::ValueSource::userConfirmed, c::ValueSource::userOverride })
    {
        const std::string name (c::sourceName (s));
        all.insert (name);
        CHECK (c::sourceFromName (name) == s);
        c::Assertion a { "bpm", std::nullopt, std::nullopt, 174.0, s, 0.9, "tempo/0.1.0-proto", "{}" };
        if (c::assertionViolation (a).empty()) automatic.insert (name);
    }
    CHECK_FALSE (c::sourceFromName ("ml").has_value());
    CHECK (all == checkList (schema, "sample_attributes"));
    CHECK (all == checkList (schema, "sample_labels"));
    // An automatic assertion's sources are exactly the assertions table's, minus the user's own.
    auto assertionSources = checkList (schema, "assertions");
    assertionSources.erase ("user_confirmed");
    assertionSources.erase ("user_override");
    CHECK (automatic == assertionSources);

    CHECK (c::assertionViolation ({ "label", std::nullopt, std::nullopt, std::nullopt, c::ValueSource::ai, 0.5, "classifier/0.1.0-proto", "" }) != "");
    CHECK (c::assertionViolation ({ "label", "drums.kick", std::nullopt, std::nullopt, c::ValueSource::ai, 0.5, "classifier/0.1.0-proto", "" }) == "");
    CHECK (c::assertionViolation ({ "bpm", std::nullopt, std::nullopt, 174.0, c::ValueSource::dsp, 1.5, "tempo/0.1.0-proto", "" }) != "");
    CHECK (c::assertionViolation ({ "bpm", std::nullopt, std::nullopt, 174.0, c::ValueSource::dsp, std::nullopt, "tempo", "" }) != "");

    for (auto s : { c::ValueSource::filename, c::ValueSource::folder, c::ValueSource::embedded, c::ValueSource::dsp, c::ValueSource::ai,
                    c::ValueSource::fused, c::ValueSource::userConfirmed, c::ValueSource::userOverride })
        for (bool locked : { false, true })
            for (bool rejected : { false, true })
                CHECK (c::automaticMayReplace ({ s, locked, rejected }) == (! c::isUserSource (s) && ! locked && ! rejected));
}

TEST_CASE ("C6: renders once per key, pins per owner, evicts only unpinned cache entries", "[contracts][c6]")
{
    TempDir t;
    MemorySource a ({ std::vector<float> (64, 0.25f) }, 44100), b ({ std::vector<float> (64, 0.5f) }, 44100), d ({ std::vector<float> (64, 0.75f) }, 44100);
    MockRenderer renderer;
    c::CancelToken go;
    MockCache cache (t.path / "store", 600);               // room for two 256-byte renders
    const c::PinOwner job1 { c::PinOwner::Kind::exportJob, "job-1" }, job2 { c::PinOwner::Kind::exportJob, "job-2" };
    const c::PinOwner pack { c::PinOwner::Kind::packProject, "pack-1" };
    auto keyOf = [&] (const MemorySource& s) { return c::RenderKey { s.info().pcmHash, c::conversionOnlyRecipeHash, sv::sha256Hex ("mock-settings:wav"), "0.0.1-mock" }; };
    auto via = [&renderer, &go] (const MemorySource& s)
    { return [&renderer, &go, src = &s] (const std::filesystem::path& dir) { return renderer.convert (*src, {}, dir, go); }; };

    auto ea = cache.acquire (keyOf (a), c::CacheArea::cache, job1, via (a));
    REQUIRE (ea.ok());
    CHECK (ea->id == c::renderKeyDigest (keyOf (a)));
    CHECK (cache.acquire (keyOf (a), c::CacheArea::cache, job2, via (a)).ok());
    CHECK (cache.renders == 1);                            // the second request reuses the render
    CHECK (cache.find (keyOf (a))->pins.size() == 2);
    CHECK (cache.release (keyOf (a), job1).ok());
    CHECK (cache.find (keyOf (a))->pins == std::vector<c::PinOwner> { job2 });   // job1's release kept job2's pin
    CHECK (cache.release (keyOf (a), job1).error().code == "not_found");

    // A render whose key differs from the request is refused and leaves nothing staged.
    auto wrong = cache.acquire (keyOf (b), c::CacheArea::cache, job1, via (a));
    CHECK (wrong.error().code == "render_mismatch");

    CHECK (cache.acquire (keyOf (b), c::CacheArea::cache, pack, via (b)).ok());
    CHECK (cache.releaseOwner (pack) == 1);
    CHECK (cache.acquire (keyOf (d), c::CacheArea::kept, pack, via (d)).ok());
    // A third cache render goes over the budget: the unpinned entry (b) is evicted; the pinned one (a)
    // and the kept one (d) stay.
    CHECK (cache.acquire (keyOf (d), c::CacheArea::cache, job1, via (d)).ok());
    CHECK (cache.find (keyOf (a)).has_value());
    CHECK_FALSE (cache.find (keyOf (b)).has_value());
    CHECK (cache.releaseOwner (job1) == 1);
    const auto rep = cache.enforceBudget();
    CHECK (rep.evicted == 0);                              // within the budget again: nothing more to evict
    CHECK_FALSE (rep.overBudget);
    CHECK (cache.clearCacheArea().evicted == 1);           // d's cache copy; a is still pinned by job2
    CHECK (cache.find (keyOf (a)).has_value());
    REQUIRE (cache.find (keyOf (d)).has_value());
    CHECK (cache.find (keyOf (d))->area == c::CacheArea::kept);

    const auto plan = cache.planKeptCleanup ({ c::renderKeyDigest (keyOf (d)) });
    REQUIRE (plan.items.size() == 1);
    CHECK (std::filesystem::exists (plan.items[0].file));
    CHECK (*cache.removeKept (plan) == 1);
    CHECK_FALSE (std::filesystem::exists (plan.items[0].file));
}

TEST_CASE ("C7: the backup constants match the organisation-backup version", "[contracts][c7]")
{
    CHECK (std::string (c::backupFormat) == "sonic-vault/organisation-backup");
    CHECK (std::string (c::organisationBackupContractVersion) == "organisation-backup/" + std::string (c::backupVersionText));
    CHECK (std::string (c::backupVersionText) == std::to_string (c::backupMajor) + "." + std::to_string (c::backupMinor));
    CHECK (std::string (c::backupIntegrityMember) == "integrity");
    CHECK (std::string (c::backupIntegrityAlgorithm) == "sha256");
    CHECK (c::maxBackupBytes == 1073741824ull);
}

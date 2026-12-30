// Shared by the gate's two drivers (gate.cpp: recipe 1.1; akai.cpp: the Classic Akai stage of a 1.0 recipe). Compiled against this branch and against the
// libraries of the fallback builds.
#pragma once
#include "sv/contracts/Render.h"
#include "sv/db/Database.h"
#include "sv/editor/EditorDocument.h"
#include "sv/editor/RecipeStore.h"
#include "sv/export/ExportService.h"
#include "sv/library/Library.h"
#include "sv/library/SamplePaths.h"
#include "sv/recipe/RecipeIO.h"
#include "sv/render/Render.h"
#include "sv/virtual/Backup.h"
#include "sv/virtual/Collection.h"
#include "sv/virtual/Organiser.h"
#include "sv/virtual/RecipeStoreAdapters.h"
#include "sv/virtual/Slices.h"
#include "sv/virtual/VirtualSamples.h"
#if __has_include("sv/render/SliceStage.h")
#include "sv/render/SliceStage.h"
#endif
#if __has_include("sv/editor/SaveAndAdd.h")
#include "sv/editor/SaveAndAdd.h"
#endif
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <functional>
#include <stdexcept>
#include <string>

namespace fs = std::filesystem;
using namespace sv;

namespace {

template <typename T> T must (Result<T> r, const std::string& what) { if (! r) throw std::runtime_error (what + ": " + r.error().code + " " + r.error().message); return std::move (*r); }
void must (Result<void> r, const std::string& what) { if (! r) throw std::runtime_error (what + ": " + r.error().code + " " + r.error().message); }
void say (const std::string& what, bool ok, const std::string& detail = {}) { std::printf ("%-42s %-8s %s\n", what.c_str(), ok ? "done" : "REFUSED", detail.c_str()); }

std::vector<std::pair<std::int64_t, std::string>> list (db::Database& db, const std::string& sql)
{
    std::vector<std::pair<std::int64_t, std::string>> out;
    auto st = db.prepare (sql);
    while (st.step()) out.emplace_back (st.int64 (0), st.text (1));
    return out;
}
const char* const edits = "SELECT id, name FROM virtual_samples WHERE trashed_at IS NULL ORDER BY id";
std::int64_t idOf (db::Database& db, const std::string& name)
{
    for (auto& [id, n] : list (db, edits)) if (n == name) return id;
    throw std::runtime_error ("no edit " + name);
}
virt::NodeId nodeOf (db::Database& db, const std::string& name)
{
    auto st = db.prepare ("SELECT id FROM collection_nodes WHERE name = ?1"); st.bind (1, name);
    if (! st.step()) throw std::runtime_error ("no folder " + name);
    return { st.int64 (0) };
}

[[maybe_unused]] void writeBreak (const fs::path& file, int seed)      // 2 s, 16 bit, two channels, 8 decaying hits
{
    const int rate = 44100, frames = 88200;
    std::string data;
    auto put = [&] (std::string& s, std::uint32_t v, int bytes) { for (int i = 0; i < bytes; ++i) s += (char) (v >> (8 * i)); };
    std::uint32_t x = (std::uint32_t) seed * 7919u + 1;
    for (int i = 0; i < frames; ++i)
        for (int c = 0; c < 2; ++c)
        {
            x = x * 1664525u + 1013904223u;
            const double t = (double) (i % 11025) / rate, noise = (double) (x >> 16) / 32768.0 - 1.0;
            const double v = (0.6 * std::sin (6.2831853 * (60 + 40 * ((i / 11025 + seed) % 5)) * t) + 0.3 * noise) * std::exp (-t / 0.05);
            put (data, (std::uint32_t) (std::int32_t) std::lround (v * 30000), 2);
        }
    std::string h = "RIFF"; put (h, 36 + (std::uint32_t) data.size(), 4); h += "WAVEfmt "; put (h, 16, 4); put (h, 1, 2); put (h, 2, 2); put (h, rate, 4); put (h, rate * 4, 4); put (h, 4, 2); put (h, 16, 2);
    h += "data"; put (h, (std::uint32_t) data.size(), 4);
    std::ofstream (file, std::ios::binary) << h << data;
}

struct Opened { std::unique_ptr<editor::EditorDocument> doc; std::string error; };
Opened open (db::Database& db, std::int64_t source, std::optional<std::int64_t> edit, bool original = false)
{
    const auto file = library::SamplePaths (db).sample (source).path;
    auto info = must (editor::EditorDocument::sourceInfo (db, source, file), "source");
    auto decoded = must (editor::EditorDocument::decode (info), "decode");
#if __has_include("sv/editor/Opening.h")
    auto d = editor::EditorDocument::open (db, info, decoded, edit, original ? editor::OpenRule::originalIsNew : editor::openRuleInForce);
#else
    (void) original;
    auto d = editor::EditorDocument::open (db, info, decoded, edit);
#endif
    if (! d) return { nullptr, d.error().code + ": " + d.error().message };
    return { std::move (*d), {} };
}
std::int64_t sourceOf (db::Database& db, std::int64_t edit) { return db.scalarInt ("SELECT source_sample_id FROM virtual_samples WHERE id = " + std::to_string (edit)); }

/** The markers as EditorHost::loadSlices() puts them in the session. */
[[maybe_unused]] void loadSlices (db::Database& db, editor::EditorDocument& d, std::int64_t id)
{
    const auto stored = must (virt::sliceMarkers (db, id), "markers");
    auto& s = d.controller().session();
    std::vector<editor::SliceMarker> inner;
    std::vector<std::optional<std::int64_t>> ids { std::nullopt };
    for (const auto& m : stored)
    {
        if (m.startFrame == s.recipe().region.startFrame) ids[0] = m.sliceVirtualId;
        else { inner.push_back ({ m.startFrame, m.detector, m.sensitivity, m.strength, m.sliceVirtualId }); ids.push_back (m.sliceVirtualId); }
    }
    if (! s.loadSliceMarkers (inner).ok()) throw std::runtime_error ("markers refused");
    s.setSliceIds (ids);
}

/** EditorHost::movedSlices() of both fallback builds, word for word where it decides. */
[[maybe_unused]] std::vector<virt::SliceVersion> movedSlices (db::Database& db, editor::EditorDocument& d, std::int64_t id)
{
    const auto stored = must (virt::sliceMarkers (db, id), "markers");
    const auto ids = d.controller().session().sliceIds();
    const auto recipes = d.controller().session().sliceRecipes();
    editor::RecipeStore store (db);
    std::vector<virt::SliceVersion> out;
    for (std::size_t i = 0; i < ids.size() && i < recipes.size(); ++i)
    {
        if (! ids[i]) continue;
        std::optional<std::int64_t> at;
        for (const auto& m : stored) if (m.sliceVirtualId == ids[i]) at = m.startFrame;
        if (! at) continue;
        auto q = db.prepare ("SELECT recipe_id, name FROM virtual_samples WHERE id = ?"); q.bind (1, *ids[i]);
        if (! q.step()) continue;
        const auto current = store.recipe (q.int64 (0));
        if (current && current->region.startFrame == recipes[i].region.startFrame && current->region.endFrame == recipes[i].region.endFrame) continue;
        std::printf ("taken for moved: \"%s\" (%s)\n", q.text (1).c_str(), current ? "another region" : current.error().message.c_str());
        out.push_back ({ *at, recipes[i] });
    }
    return out;
}

#ifdef SV_GATE_NEW
/** What every edit sounds like: "id|name|hash or refusal|stored ms|true ms". */
[[maybe_unused]] int renderAll (const fs::path& file, const fs::path& out)
{
    auto db = db::openLibraryDatabase (file);
    std::ofstream o (out);
    editor::RecipeStore store (*db);
    for (auto& [id, name] : list (*db, edits))
    {
        const auto path = library::SamplePaths (*db).sample (sourceOf (*db, id)).path;
        auto info = must (editor::EditorDocument::sourceInfo (*db, sourceOf (*db, id), path), "source");
        auto decoded = must (editor::EditorDocument::decode (info), "decode");
        auto r = store.recipe (db->scalarInt ("SELECT recipe_id FROM virtual_samples WHERE id = " + std::to_string (id)));
        o << id << "|" << name << "|";
        if (! r) { o << "unreadable|||\n"; continue; }
        auto plain = *r;
        if (recipe::usesSchema11 (*r)) recipe::clearSlices (plain);              // the slice stage is not connected: it follows here, on what the renderer makes of the rest
        auto a = render::renderAudio (*decoded.pcm, plain);
        if (a && recipe::usesSchema11 (*r)) if (auto s = render::applySliceStage (*r, a->channels, a->methods); ! s) a = s.error();
        if (! a) { o << a.error().message << "||\n"; continue; }
        render::SourcePcm p; p.sampleRate = a->sampleRate;
        for (auto& c : a->channels) p.channels.emplace_back (c.begin(), c.end());
        o << render::pcmHash (p) << "|" << db->scalarInt ("SELECT out_duration_ms FROM virtual_samples WHERE id = " + std::to_string (id)) << "|"
          << std::llround ((double) a->frames() * 1000 / a->sampleRate) << "\n";
    }
    return 0;
}
#endif

} // namespace

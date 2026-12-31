#pragma once
// What the tests of the filter (tg.svf/1) and the transient shaper (tg.transient/1) share. Everything goes through renderAudio, as the app's audition does.
#include "EditorTestSupport.h"
#include "sv/recipe/RecipeIO.h"
#include "sv/render/Render.h"
#include "sv/render/Renderer.h"
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <limits>

namespace svtest::effects {

namespace rc = sv::recipe;
namespace rd = sv::render;
using Channels = std::vector<std::vector<double>>;

inline rd::SourcePcm toPcm (std::vector<std::vector<float>> c, int rate = 44100) { rd::SourcePcm p; p.sampleRate = rate; p.channels = std::move (c); return p; }
/** The same 16-bit noise on every platform, full scale. */
inline std::vector<float> noise (int frames, std::int64_t seed, float level = 1)
{
    std::vector<float> v;
    for (auto s : editor::integerSignal ("lcg", frames, 1, seed)) v.push_back ((float) s / 32768.0f * level);
    return v;
}
inline rc::Recipe recipeFor (const rd::SourcePcm& p)
{
    return rc::makeNeutral ({ "4bf21da7-2d14-5401-b704-60a0eaa88772", rd::pcmHash (p), p.sampleRate, (std::int64_t) p.channels.size(), p.frames() });
}
inline sv::Result<rd::RenderedAudio> renderWith (const rd::SourcePcm& p, const std::vector<rc::Effect>& effects)
{
    auto r = recipeFor (p);
    r.effects = effects;
    return rd::renderAudio (p, r);
}
/** Equal to the last bit: -0 is not 0. */
inline bool sameBits (const std::vector<double>& a, const std::vector<double>& b)
{ return a.size() == b.size() && (a.empty() || std::memcmp (a.data(), b.data(), a.size() * sizeof (double)) == 0); }
inline std::string hashOf (const Channels& c)
{
    std::string bytes;
    for (const auto& ch : c) for (double v : ch)
    {
        std::uint64_t u; std::memcpy (&u, &v, 8);
        for (int i = 0; i < 8; ++i) bytes.push_back ((char) (u >> (8 * i)));
    }
    return sv::sha256Hex (bytes);
}
/** The renderer and keyFor() refuse the recipe with the same words; returns them ("code: message"), or "RENDERED". */
inline std::string refusal (const rd::SourcePcm& p, const rc::Recipe& r)
{
    const rd::MemoryPcmSource src (p);
    rd::FileRenderer f;
    TempDir tmp;
    sv::contracts::CancelToken never;
    const auto key = f.keyFor (src.info(), r, {});
    const auto out = f.render (src, r, {}, tmp.path, never);
    const auto heard = rd::renderAudio (p, r);
    CHECK (key.ok() == out.ok());
    CHECK (heard.ok() == out.ok());
    if (out.ok()) { CHECK (*key == out->key); return "RENDERED"; }
    if (key.ok() || heard.ok()) return "one refuses, one does not";
    CHECK (key.error().message == out.error().message);
    CHECK (heard.error().message == out.error().message);
    CHECK (key.error().code == out.error().code);
    return out.error().code + ": " + out.error().message;
}
/** Every hash against the recorded ones in data/<file> (recorded on Linux x86-64); a missing one fails. SV_WRITE_EFFECT_GOLDEN=<folder> records. */
inline void checkGolden (const std::string& file, const std::vector<std::pair<std::string, std::string>>& made)
{
    const auto path = editor::dataDir() / file;
    sv::json::Value golden, record = sv::json::Value::object();
    if (std::filesystem::exists (path)) golden = editor::readJson (path);
    std::size_t identical = 0;
    std::cout << "\n| " << file << ", float64 output | SHA-256 | recording |\n|---|---|---|\n";
    for (const auto& [name, hash] : made)
    {
        const auto& want = golden[name];
        record.set (name, hash);
        const bool same = want.isString() && want.asString() == hash;
        std::cout << "| " << name << " | " << hash << " | " << (same ? "identical" : want.isString() ? "DIFFERS" : "NO RECORDING") << " |\n";
        identical += same;
    }
    if (const char* dir = std::getenv ("SV_WRITE_EFFECT_GOLDEN")) std::ofstream (std::filesystem::path (dir) / file, std::ios::binary) << sv::json::write (record) << "\n";
    CHECK (identical == made.size());
}

} // namespace svtest::effects

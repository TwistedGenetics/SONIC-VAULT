#pragma once
// C4 render/1.2 conformance (Review 02, item F-8): the key a renderer gives before rendering (keyFor,
// conversionKeyFor) must equal the key of the render itself (RenderResult.key), the file must be named
// after that key's digest, and two renders with different resolved inputs must not share a key. Export
// relies on this: C6 looks the precomputed key up, and refuses a render whose key differs.
// Provider-neutral: it takes any contracts::Renderer, so Stream C's FileRenderer can be run through the
// same check over its golden set when it lands. Here it runs over the C4 mock (test_rendering.cpp).
#include "sv/contracts/Render.h"
#include "sv/core/Util.h"

#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace svtest::exp {

struct KeyCase
{
    std::string label;
    const sv::contracts::PcmSource* source = nullptr;
    const sv::recipe::Recipe* recipe = nullptr;       // null: a conversion-only render (convert)
    sv::contracts::RenderSettings settings;
    std::optional<std::string> sameKeyAs;             // label of a case whose resolved inputs are the same
};

struct KeyProblem
{
    std::string label, what;
};

/** Renders every case into its own folder below `scratch` and lists every disagreement; an empty list is
 *  the only pass. A provider that cannot give a key (a 1.1 renderer) fails every case. */
inline std::vector<KeyProblem> checkRenderKeys (sv::contracts::Renderer& renderer, const std::vector<KeyCase>& cases,
                                                const std::filesystem::path& scratch)
{
    namespace fs = std::filesystem;
    std::vector<KeyProblem> out;
    std::map<std::string, std::string> digestOf;    // label -> digest
    std::map<std::string, std::string> labelOf;     // digest -> first label
    const sv::contracts::CancelToken never;
    int n = 0;
    for (const auto& c : cases)
    {
        const auto& info = c.source->info();
        auto key = c.recipe ? renderer.keyFor (info, *c.recipe, c.settings) : renderer.conversionKeyFor (info, c.settings);
        if (! key) { out.push_back ({ c.label, "no key before rendering: " + key.error().code + ": " + key.error().message }); continue; }
        const auto dir = scratch / ("case-" + std::to_string (++n));
        std::error_code ec;
        fs::create_directories (dir, ec);
        auto r = c.recipe ? renderer.render (*c.source, *c.recipe, c.settings, dir, never) : renderer.convert (*c.source, c.settings, dir, never);
        if (! r) { out.push_back ({ c.label, "render failed: " + r.error().code + ": " + r.error().message }); continue; }
        const auto& a = *key;
        const auto& b = r->key;
        if (a.sourcePcmHash != b.sourcePcmHash) out.push_back ({ c.label, "sourcePcmHash: predicted " + a.sourcePcmHash + ", rendered " + b.sourcePcmHash });
        if (a.recipeHash != b.recipeHash) out.push_back ({ c.label, "recipeHash: predicted " + a.recipeHash + ", rendered " + b.recipeHash });
        if (a.settingsHash != b.settingsHash) out.push_back ({ c.label, "settingsHash: predicted " + a.settingsHash + ", rendered " + b.settingsHash });
        if (a.rendererVersion != b.rendererVersion) out.push_back ({ c.label, "rendererVersion: predicted " + a.rendererVersion + ", rendered " + b.rendererVersion });
        if (a.sourcePcmHash != info.pcmHash) out.push_back ({ c.label, "the key's sourcePcmHash is not the source's PCM hash" });
        const std::string expectedRecipe = c.recipe ? std::string() : std::string (sv::contracts::conversionOnlyRecipeHash);
        if (! c.recipe && a.recipeHash != expectedRecipe) out.push_back ({ c.label, "a conversion's recipeHash is not " + expectedRecipe });
        std::string format = c.settings.format;
        for (auto& ch : format) if (ch >= 'A' && ch <= 'Z') ch = (char) (ch - 'A' + 'a');
        const auto digest = sv::contracts::renderKeyDigest (a);
        if (sv::pathToUtf8 (r->file.filename()) != digest + "." + format)
            out.push_back ({ c.label, "file name " + sv::pathToUtf8 (r->file.filename()) + " is not <digest>." + format });
        digestOf[c.label] = digest;
        if (c.sameKeyAs)
        {
            const auto it = digestOf.find (*c.sameKeyAs);
            if (it == digestOf.end()) out.push_back ({ c.label, "sameKeyAs names a case that is not before it or has no key: " + *c.sameKeyAs });
            else if (it->second != digest) out.push_back ({ c.label, "the same resolved inputs as " + *c.sameKeyAs + " gave another key" });
        }
        else if (const auto [it, fresh] = labelOf.emplace (digest, c.label); ! fresh)
            out.push_back ({ c.label, "shares its key with " + it->second + " although its inputs differ" });
    }
    return out;
}

} // namespace svtest::exp

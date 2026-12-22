// The only file in the GUI allowed to turn text into colours (see tests/gui/check_theme_literals.cmake).
#include "Theme.h"
#include "MacSystem.h"
#include "sv/core/Embedded.h"
#include "sv/core/Json.h"
#include <memory>
#include <mutex>

SV_DECLARE_EMBEDDED (gui)

namespace sv::gui {

namespace {
const char* colourNames[] = {
    "base", "panel", "raised", "line", "well", "ink", "ink2", "ink3", "sel", "selInk", "amber", "coral", "violet", "sky", "gold", "focus",
    "tileSelected", "waveTile", "waveMid", "waveOverview", "waveOverviewMid", "waveSelection",
    "chipCategoryBg", "chipCategoryInk", "chipTempoBg", "chipTempoInk", "warnBg", "warnBorder", "warnInk",
    "badgeInk", "categoryInk", "moduleHeaderInk", "keyWhite", "keyWhiteBorder", "keyBlack", "keyLabel", "knobTrack", "knobCap", "scrollThumb",
    "chipGenreBg", "chipGenreInk", "chipNoteBg", "chipNoteInk", "scrim",
    "dangerBg", "dangerBorder", "dangerInk", "safeBg", "safeBorder", "safeInk", "swatchGreen", "swatchPink", "dropFill", "denyFill" };
const char* fontNames[] = { "body", "secondary", "label", "brand", "heading", "evidence", "result", "module", "transport" };
const char* sizeNames[] = {
    "railWidth", "sidebarWidth", "inspectorWidth", "topBarHeight", "rackHeight", "auditionHeight", "gap", "topBarPadding", "topBarGap",
    "tabHeight", "tabPadding", "tabRadius", "searchHeight", "searchRadius", "chipHeight", "chipRadius", "railButton", "railRadius", "railIcon",
    "railTop", "railGap", "treeTop", "treeHeadingHeight", "treeRowHeight", "treeIndent", "treeSwatch", "browserPadding", "browserToolbarHeight",
    "tileHeight", "tileGap", "tileRadius", "tileWaveHeight", "listRowHeight", "compactRowHeight", "waveRowHeight", "cardHeight",
    "inspectorPadding", "inspectorTabsHeight", "evidenceRadius", "evidenceRowHeight", "evidenceLabelWidth", "evidenceValueWidth",
    "rackPadding", "overviewWidth", "moduleRadius", "transportWidth", "midiWidth", "transportButtonWidth", "transportButtonHeight",
    "keyboardHeight", "keyboardTop" };
static_assert (std::size (colourNames) == (size_t) C::count);
static_assert (std::size (fontNames) == (size_t) F::count);
static_assert (std::size (sizeNames) == (size_t) S::count);

std::unique_ptr<Theme> current;
float previewTextScale = 1.0f;   // owner item 43 preview only (Theme::setTextScaleForPreview)
std::mutex iconMutex;
std::map<std::string, std::unique_ptr<juce::Drawable>> iconCache;

juce::Colour parseHex (const std::string& s)
{
    // #RRGGBB or #RRGGBBAA
    if (s.size() != 7 && s.size() != 9) throw std::runtime_error ("bad colour token " + s);
    const auto v = juce::String (s.substr (1)).getHexValue64();
    if (s.size() == 7) return juce::Colour ((juce::uint8) (v >> 16), (juce::uint8) (v >> 8), (juce::uint8) v);
    return juce::Colour ((juce::uint8) (v >> 24), (juce::uint8) (v >> 16), (juce::uint8) (v >> 8), (juce::uint8) v);
}
} // namespace

void Theme::load (const std::string& text)
{
    json::ParseError e;
    auto doc = json::parse (text, &e);
    if (! doc) throw std::runtime_error ("theme tokens: " + e.message);
    auto t = std::make_unique<Theme>();
    t->themeName = (*doc)["name"].asString();
    for (size_t i = 0; i < (size_t) C::count; ++i)
    {
        const auto& v = (*doc)["colour"][colourNames[i]];
        if (! v.isString()) throw std::runtime_error (std::string ("theme tokens: missing colour ") + colourNames[i]);
        t->colours[i] = parseHex (v.asString());
    }
    for (size_t i = 0; i < (size_t) F::count; ++i)
    {
        const auto& v = (*doc)["font"][fontNames[i]];
        if (! v.isNumber()) throw std::runtime_error (std::string ("theme tokens: missing font size ") + fontNames[i]);
        t->fontSizes[i] = (float) v.asNumber();
    }
    for (size_t i = 0; i < (size_t) S::count; ++i)
    {
        const auto& v = (*doc)["size"][sizeNames[i]];
        if (! v.isNumber()) throw std::runtime_error (std::string ("theme tokens: missing size ") + sizeNames[i]);
        t->sizes[i] = (float) v.asNumber();
    }
    for (auto& [slug, ref] : (*doc)["categoryColour"].members())
        for (size_t i = 0; i < (size_t) C::count; ++i)
            if (ref.asString() == colourNames[i]) t->categoryColours[slug] = (C) i;
    const char* files[] = { "DMSans-Regular.ttf", "DMSans-Medium.ttf", "DMSans-SemiBold.ttf", "DMSans-Bold.ttf" };
    for (size_t i = 0; i < 4; ++i)
        if (auto* f = embedded::gui::find (files[i]))
            t->typefaces[i] = juce::Typeface::createSystemTypefaceFor (f->data, f->size);
    { std::lock_guard<std::mutex> l (iconMutex); iconCache.clear(); }
    current = std::move (t);
}

void Theme::releaseResources()
{
    { std::lock_guard<std::mutex> l (iconMutex); iconCache.clear(); }
    current.reset();
}

void Theme::loadDefault() { load (std::string (embedded::gui::text ("modular-dark.json"))); }

const Theme& Theme::get()
{
    if (! current) loadDefault();
    return *current;
}

juce::Font Theme::fontPx (float px, Weight w) const
{
    auto tf = typefaces[(size_t) w];
    auto opts = tf != nullptr ? juce::FontOptions().withTypeface (tf) : juce::FontOptions();
    return juce::Font (opts.withPointHeight (px * previewTextScale));
}

void Theme::setTextScaleForPreview (float scale) { previewTextScale = scale > 0 ? scale : 1.0f; }
float Theme::textScaleForPreview() { return previewTextScale; }

juce::Font Theme::font (F f, Weight w) const { return fontPx (fontSizes[(size_t) f], w); }

juce::Colour Theme::categoryColour (const std::string& slug) const
{
    const auto top = slug.substr (0, slug.find ('.'));
    auto it = categoryColours.find (top);
    return it == categoryColours.end() ? colour (C::ink3) : colour (it->second);
}

std::unique_ptr<juce::Drawable> Theme::icon (const std::string& name, juce::Colour tint) const
{
    const std::string key = name + "/" + tint.toString().toStdString();
    std::lock_guard<std::mutex> l (iconMutex);
    auto it = iconCache.find (key);
    if (it == iconCache.end())
    {
        auto svg = std::string (embedded::gui::text (name + ".svg"));
        if (svg.empty()) return nullptr;
        const std::string hex = "#" + tint.toDisplayString (false).toStdString();
        for (std::size_t p; (p = svg.find ("currentColor")) != std::string::npos;) svg.replace (p, 12, hex);
        auto xml = juce::XmlDocument::parse (juce::String (svg));
        auto d = xml ? juce::Drawable::createFromSVG (*xml) : nullptr;
        it = iconCache.emplace (key, std::move (d)).first;
    }
    return it->second ? it->second->createCopy() : nullptr;
}

void Theme::drawIcon (juce::Graphics& g, const std::string& name, juce::Rectangle<float> area, juce::Colour tint) const
{
    if (auto d = icon (name, tint)) d->drawWithin (g, area, juce::RectanglePlacement::centred, 1.0f);
}

namespace { bool refinementsOn = true; Theme::ScrollBars scrollMode = Theme::ScrollBars::followSystem; }
void Theme::setProposedRefinements (bool on) { refinementsOn = on; }
bool Theme::proposedRefinements() { return refinementsOn; }
void Theme::setScrollBars (ScrollBars m) { scrollMode = m; }
Theme::ScrollBars Theme::scrollBars() { return scrollMode; }
bool Theme::scrollThumbAlwaysVisible()
{
    switch (scrollMode)
    {
        case ScrollBars::always: return true;
        case ScrollBars::onHover: return false;
        case ScrollBars::followSystem: return ! systemPrefersOverlayScrollbars();
    }
    return true;
}

} // namespace sv::gui

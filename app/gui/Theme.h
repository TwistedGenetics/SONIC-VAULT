#pragma once
// Centralised theme (ADR-0008, AP-04). Every colour, font size and dimension the interface uses comes
// from a token file (design/tokens/*.json) loaded here; components never contain colour literals.
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <map>
#include <string>

namespace sv::gui {

enum class C
{
    base, panel, raised, line, well, ink, ink2, ink3, sel, selInk, amber, coral, violet, sky, gold, focus,
    tileSelected, waveTile, waveMid, waveOverview, waveOverviewMid, waveSelection,
    chipCategoryBg, chipCategoryInk, chipTempoBg, chipTempoInk, warnBg, warnBorder, warnInk,
    badgeInk, categoryInk, moduleHeaderInk, keyWhite, keyWhiteBorder, keyBlack, keyLabel, knobTrack, knobCap, scrollThumb,
    // Library organisation (Stream B, approved screens D-34): genre and note chips (proposal 3), the dialogue scrim.
    chipGenreBg, chipGenreInk, chipNoteBg, chipNoteInk, scrim,
    dangerBg, dangerBorder, dangerInk, safeBg, safeBorder, safeInk, swatchGreen, swatchPink, dropFill, denyFill,
    count
};

enum class F { body, secondary, label, brand, heading, evidence, result, module, transport, count };

enum class S
{
    railWidth, sidebarWidth, inspectorWidth, topBarHeight, rackHeight, auditionHeight, gap, topBarPadding, topBarGap,
    tabHeight, tabPadding, tabRadius, searchHeight, searchRadius, chipHeight, chipRadius, railButton, railRadius, railIcon,
    railTop, railGap, treeTop, treeHeadingHeight, treeRowHeight, treeIndent, treeSwatch, browserPadding, browserToolbarHeight,
    tileHeight, tileGap, tileRadius, tileWaveHeight, listRowHeight, compactRowHeight, waveRowHeight, cardHeight,
    inspectorPadding, inspectorTabsHeight, evidenceRadius, evidenceRowHeight, evidenceLabelWidth, evidenceValueWidth,
    rackPadding, overviewWidth, moduleRadius, transportWidth, midiWidth, transportButtonWidth, transportButtonHeight,
    keyboardHeight, keyboardTop,
    count
};

enum class Weight { regular, medium, semibold, bold };

class Theme
{
public:
    /** Loads a token file's text. Throws std::runtime_error naming any missing token. */
    static void load (const std::string& tokenJson);
    static void loadDefault();          // the embedded Modular Dark tokens
    static const Theme& get();
    /** Frees cached icons (JUCE components) and typefaces while JUCE is still running; call from shutdown(). */
    static void releaseResources();

    juce::Colour colour (C c) const { return colours[(size_t) c]; }
    float size (S s) const { return sizes[(size_t) s]; }
    int px (S s) const { return juce::roundToInt (sizes[(size_t) s]); }
    juce::Font font (F f, Weight w = Weight::regular) const;
    juce::Font fontPx (float px, Weight w = Weight::regular) const;
    /** Owner item 43 (D-55), PREVIEW ONLY: every type size multiplied by this (1 = the approved sizes). Set only
     *  by the hidden --larger-text-preview rendering; no menu, preference or shipped path changes it. */
    static void setTextScaleForPreview (float scale);
    static float textScaleForPreview();
    /** Colour for a taxonomy slug's top-level category ('bass.reese' -> amber). */
    juce::Colour categoryColour (const std::string& slug) const;
    /** An embedded SVG icon tinted with a colour (cached). */
    std::unique_ptr<juce::Drawable> icon (const std::string& name, juce::Colour tint) const;
    void drawIcon (juce::Graphics& g, const std::string& name, juce::Rectangle<float> area, juce::Colour tint) const;
    const std::string& name() const { return themeName; }

    /** Visual refinements V-1 to V-4 from the mockup comparison (docs/phase-1/visual-comparison.md).
        Approved by the owner (D-24, round 4) and on by default; the screenshot mode can render the
        earlier design with --original-design for comparison. */
    static void setProposedRefinements (bool on);
    static bool proposedRefinements();

    /** Scroll bars (D-24): follow the macOS setting, always show, or show only under the pointer. */
    enum class ScrollBars { followSystem, always, onHover };
    static void setScrollBars (ScrollBars mode);
    static ScrollBars scrollBars();
    /** Whether a scroll bar's thumb is drawn when the pointer is not over it. */
    static bool scrollThumbAlwaysVisible();

private:
    std::array<juce::Colour, (size_t) C::count> colours;
    std::array<float, (size_t) S::count> sizes {};
    std::array<float, (size_t) F::count> fontSizes {};
    std::map<std::string, C> categoryColours;
    std::array<juce::Typeface::Ptr, 4> typefaces;
    std::string themeName;
};

inline const Theme& theme() { return Theme::get(); }
inline juce::Colour col (C c) { return Theme::get().colour (c); }

} // namespace sv::gui

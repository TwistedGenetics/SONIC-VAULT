#include "Panels.h"
#include "MainComponent.h"
#include "Widgets.h"
#include "sv/core/Util.h"
#include "sv/db/Database.h"
#include <map>

#ifndef SV_PRODUCT_NAME
  #define SV_PRODUCT_NAME "SONIC-VAULT"
#endif

namespace sv::gui {

/** Duration as shown in the browser and rack (SV-R20): a measured length, or what is known instead. */
juce::String durationText (const search::Row& r)
{
    if (r.durationMs >= 0 && r.status == "analysed") return juce::String ((double) r.durationMs / 1000.0, 2) + " s";
    if (r.status == "corrupt") return "unreadable";
    if (r.status == "unsupported") return "not analysed";
    if (r.status == "missing") return "missing";
    if (r.durationMs >= 0) return juce::String ((double) r.durationMs / 1000.0, 2) + " s";
    return "pending";
}


// ============================================================================================= TopBar
static const char* tabNames[] = { "Browse", "Collections", "Pack builder", "Review" };

TopBar::TopBar (AppModel& m) : model (m)
{
    const auto& t = theme();
    search.setFont (t.font (F::body));
    search.setColour (juce::TextEditor::backgroundColourId, juce::Colours::transparentBlack);
    search.setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
    search.setColour (juce::TextEditor::focusedOutlineColourId, juce::Colours::transparentBlack);
    search.setColour (juce::TextEditor::textColourId, t.colour (C::ink));
    search.setColour (juce::CaretComponent::caretColourId, t.colour (C::sel));
    search.setTextToShowWhenEmpty ("Search samples: names, categories, \"breaks 165-180\", \"reese F#\"", t.colour (C::ink3));
    search.setIndents (0, 0);
    search.setJustification (juce::Justification::centredLeft);
    search.addListener (this);
    addAndMakeVisible (search);
}

void TopBar::textEditorTextChanged (juce::TextEditor&) { model.setQueryText (search.getText()); resized(); repaint(); }
void TopBar::textEditorReturnKeyPressed (juce::TextEditor&) { model.setQueryText (search.getText()); }

void TopBar::updateFromModel()
{
    // SV-R26: no database work here (it ran on every status tick). The review count is the model's,
    // counted when the data changes; the tabs are laid out again only when it changes.
    const juce::String status = model.statusText();
    const juce::String cpu = model.audioDevices() != nullptr ? "CPU " + juce::String ((int) std::lround (model.cpuPercent())) + " %" : juce::String();
    const auto review = model.reviewCount();
    const juce::String scope (model.scopeLabel());
    if (status == statusLine && cpu == cpuLine && review == reviewCount && scope == scopeText) return;
    const bool relayout = review != reviewCount || scope != scopeText;
    scopeText = scope;
    statusLine = status;
    cpuLine = cpu;
    reviewCount = review;
    if (relayout) resized();
    repaint();
}

juce::Rectangle<float> TopBar::tabArea (int i) const
{
    const auto& t = theme();
    const auto brandFont = t.font (F::brand, Weight::bold);
    float x = t.size (S::topBarPadding) + 30 + 10 + textWidth (brandFont, SV_PRODUCT_NAME) + t.size (S::topBarGap);
    const auto f = t.font (F::body, Weight::medium);
    for (int k = 0; k < 4; ++k)
    {
        float w = textWidth (f, tabNames[k]) + 2 * t.size (S::tabPadding);
        if (k == 3 && reviewCount > 0) w += 6 + pillWidth (juce::String (reviewCount), t.font (F::label, Weight::bold), 7);
        if (k == i) return { x, ((float) getHeight() - t.size (S::tabHeight)) / 2, w, t.size (S::tabHeight) };
        x += w + 4;
    }
    return {};
}

/** SV-R43: the compact scope selector's width for its current label. */
static float scopeWidth (const juce::String& label)
{
    const auto& t = theme();
    return std::min (240.0f, textWidth (t.font (F::secondary, Weight::semibold), label) + 46.0f);
}

void TopBar::resized()
{
    const auto& t = theme();
    // SV-R43: the scope selector sits immediately left of the search box.
    const float scopeLeft = tabArea (3).getRight() + t.size (S::topBarGap);
    const juce::String scopeText (model.scopeLabel());
    scopeBox = juce::Rectangle<float> (scopeLeft, ((float) getHeight() - t.size (S::searchHeight)) / 2, scopeWidth (scopeText), t.size (S::searchHeight)).toNearestInt();
    const float left = (float) scopeBox.getRight() + 6;
    // Right-hand status block width.
    const auto mf = t.font (F::secondary);
    const auto midi = model.midiDeviceName();
    float metaW = textWidth (mf, statusLine) + 4 + (cpuLine.isEmpty() ? 0 : textWidth (mf, cpuLine) + 14)
                + (midi.isEmpty() ? textWidth (mf, "No MIDI device") : 16 + textWidth (mf, midi)) + 14;
    metaW = juce::jlimit (180.0f, 560.0f, metaW);
    const float right = (float) getWidth() - t.size (S::topBarPadding) - metaW - t.size (S::topBarGap);
    searchBox = juce::Rectangle<float> (left, ((float) getHeight() - t.size (S::searchHeight)) / 2, std::max (200.0f, right - left), t.size (S::searchHeight)).toNearestInt();
    // Text first, chips after it (as in the mockup).
    const float textW = search.getText().isEmpty() ? (float) searchBox.getWidth() - 44
                                                   : std::min ((float) searchBox.getWidth() * 0.55f, textWidth (t.font (F::body), search.getText()) + 18);
    search.setBounds (searchBox.getX() + 36, searchBox.getY() + 1, (int) textW, searchBox.getHeight() - 2);
}

void TopBar::paint (juce::Graphics& g)
{
    const auto& t = theme();
    g.fillAll (t.colour (C::panel));
    // Brand: the helix mark from the mockup, then the product name.
    const float pad = t.size (S::topBarPadding), cy = (float) getHeight() / 2;
    juce::Path helix = juce::Drawable::parseSVGPath ("M1 10C6 0 10 0 16 10S26 20 31 10M1 10C6 20 10 20 16 10S26 0 31 10");
    juce::Path rungs = juce::Drawable::parseSVGPath ("M6 4.6v10.8M11 3.4v13.2M21 3.4v13.2M26 4.6v10.8");
    const auto tr = juce::AffineTransform::scale (30.0f / 32.0f, 19.0f / 20.0f).translated (pad, cy - 9.5f);
    g.setColour (t.colour (C::sel));
    g.strokePath (helix, juce::PathStrokeType (2.4f), tr);
    g.strokePath (rungs, juce::PathStrokeType (1.4f), tr);
    g.setColour (t.colour (C::ink));
    g.setFont (t.font (F::brand, Weight::bold));
    g.drawText (SV_PRODUCT_NAME, juce::Rectangle<float> (pad + 40, 0, 300, (float) getHeight()), juce::Justification::centredLeft);

    // Tabs.
    for (int i = 0; i < 4; ++i)
    {
        auto r = tabArea (i);
        if (i == activeTab)
        {
            g.setColour (t.colour (C::raised));
            g.fillRoundedRectangle (r, t.size (S::tabRadius));
            g.setColour (t.colour (C::sel));
            g.fillRect (r.getX() + 2, r.getBottom() - 3, r.getWidth() - 4, 3.0f);
        }
        g.setColour (i == activeTab ? t.colour (C::ink) : t.colour (C::ink2));
        g.setFont (t.font (F::body, Weight::medium));
        auto textR = r.withTrimmedLeft (t.size (S::tabPadding));
        g.drawText (tabNames[i], textR, juce::Justification::centredLeft);
        if (i == 3 && reviewCount > 0)
        {
            const auto bf = t.font (F::label, Weight::bold);
            const float tw = textWidth (t.font (F::body, Weight::medium), tabNames[i]);
            const float w = pillWidth (juce::String (reviewCount), bf, 7);
            drawPill (g, { textR.getX() + tw + 6, cy - 9, w, 18 }, juce::String (reviewCount), t.colour (C::coral), t.colour (C::badgeInk), bf);
        }
    }

    // SV-R43: search scope selector (All libraries / This library / This folder).
    {
        auto r = scopeBox.toFloat();
        const bool all = model.source().kind == SourceKind::all;
        g.setColour (t.colour (all ? C::well : C::raised));
        g.fillRoundedRectangle (r, t.size (S::searchRadius));
        g.setColour (t.colour (all ? C::line : C::sel));
        g.drawRoundedRectangle (r.reduced (0.5f), t.size (S::searchRadius), 1.0f);
        g.setColour (t.colour (C::ink));
        g.setFont (t.font (F::secondary, Weight::semibold));
        g.drawText (juce::String (model.scopeLabel()), r.withTrimmedLeft (12).withTrimmedRight (22), juce::Justification::centredLeft, true);
        juce::Path chev;
        const float cx = r.getRight() - 13, ccy = r.getCentreY();
        chev.startNewSubPath (cx - 4, ccy - 2); chev.lineTo (cx, ccy + 2); chev.lineTo (cx + 4, ccy - 2);
        g.setColour (t.colour (C::ink2));
        g.strokePath (chev, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    // Search box with chips.
    auto sb = searchBox.toFloat();
    g.setColour (t.colour (C::well));
    g.fillRoundedRectangle (sb, t.size (S::searchRadius));
    g.setColour (t.colour (C::line));
    g.drawRoundedRectangle (sb.reduced (0.5f), t.size (S::searchRadius), 1.0f);
    t.drawIcon (g, "ui.search", { sb.getX() + 12, cy - 9, 18, 18 }, t.colour (C::ink2));
    float x = (float) search.getRight() + 8;
    const auto cf = t.font (F::secondary, Weight::semibold);
    for (auto& chip : model.chips())
    {
        const juce::String label (chip.label);
        const float w = pillWidth (label, cf, 9);
        if (x + w > sb.getRight() - 8) break;
        const bool tempo = chip.kind != "category";
        drawPill (g, { x, cy - t.size (S::chipHeight) / 2, w, t.size (S::chipHeight) }, label,
                  tempo ? t.colour (C::chipTempoBg) : t.colour (C::chipCategoryBg), tempo ? t.colour (C::chipTempoInk) : t.colour (C::chipCategoryInk), cf);
        x += w + 8;
    }

    // Status: MIDI device, CPU, analysis.
    const auto mf = t.font (F::secondary);
    g.setFont (mf);
    float rx = sb.getRight() + t.size (S::topBarGap);
    const auto midi = model.midiDeviceName();
    if (midi.isNotEmpty())
    {
        g.setColour (t.colour (C::sel));
        g.fillEllipse (rx, cy - 5, 10, 10);
        rx += 16;
    }
    g.setColour (t.colour (C::ink2));
    const juce::String m = midi.isNotEmpty() ? midi : juce::String ("No MIDI device");
    g.drawText (m, juce::Rectangle<float> (rx, 0, textWidth (mf, m) + 2, (float) getHeight()), juce::Justification::centredLeft);
    rx += textWidth (mf, m) + 14;
    if (cpuLine.isNotEmpty())
    {
        g.drawText (cpuLine, juce::Rectangle<float> (rx, 0, textWidth (mf, cpuLine) + 2, (float) getHeight()), juce::Justification::centredLeft);
        rx += textWidth (mf, cpuLine) + 14;
    }
    g.drawText (statusLine, juce::Rectangle<float> (rx, 0, (float) getWidth() - rx - pad, (float) getHeight()), juce::Justification::centredLeft, true);
}

void TopBar::showScopeMenu()
{
    // SV-R43: the search text and its filters stay; only where it searches changes.
    juce::PopupMenu m;
    const auto choices = model.scopeChoices();
    for (int i = 0; i < (int) choices.size(); ++i)
    {
        auto label = juce::String (choices[(size_t) i].label);
        if (i == 0) label << "  (" << juce::String (model.allSamplesCount()) << " files)";
        m.addItem (i + 1, label, choices[(size_t) i].enabled, choices[(size_t) i].current);
    }
    juce::Component::SafePointer<TopBar> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (scopeBox)),
                     [safe, choices] (int r)
    {
        if (! safe || r <= 0) return;
        safe->model.setSource (choices[(size_t) (r - 1)].source);
        safe->updateFromModel();
        if (safe->onScopeChanged) safe->onScopeChanged();
    });
}

void TopBar::mouseUp (const juce::MouseEvent& e)
{
    if (scopeBox.contains (e.getPosition())) { showScopeMenu(); return; }
    for (int i = 0; i < 4; ++i)
        if (tabArea (i).contains (e.position)) { activeTab = i; if (onTab) onTab (i); repaint(); return; }
    if (searchBox.contains (e.getPosition())) search.grabKeyboardFocus();
}

// =============================================================================================== Rail
juce::Rectangle<float> Rail::button (int i) const
{
    const auto& t = theme();
    const float s = t.size (S::railButton);
    return { ((float) getWidth() - s) / 2, t.size (S::railTop) + (float) i * (s + t.size (S::railGap)), s, s };
}

void Rail::paint (juce::Graphics& g)
{
    const auto& t = theme();
    g.fillAll (t.colour (C::panel));
    for (int i = 0; i < 6; ++i)
    {
        auto r = button (i);
        if (i == active) { g.setColour (t.colour (C::raised)); g.fillRoundedRectangle (r, t.size (S::railRadius)); }
        const float s = t.size (S::railIcon);
        t.drawIcon (g, icons[i], r.withSizeKeepingCentre (s, s), i == active ? t.colour (C::sel) : t.colour (C::ink2));
    }
}

void Rail::mouseUp (const juce::MouseEvent& e)
{
    for (int i = 0; i < 6; ++i)
        if (button (i).contains (e.position)) { active = i; if (onSelect) onSelect (i); repaint(); }
}

// ============================================================================================ Sidebar
int Sidebar::rowHeight (const TreeItem& t) const
{
    const auto& th = theme();
    if (model.organisationSidebar() && t.kind == TreeItem::Kind::heading)
        return t.subgroup ? th.px (S::treeRowHeight) : th.px (S::treeRowHeight) + 2 + 6;   // screen 01: 30 px headings, 6 px above
    return t.kind == TreeItem::Kind::heading ? th.px (S::treeHeadingHeight) + 6 : th.px (S::treeRowHeight);
}

void Sidebar::paint (juce::Graphics& g)
{
    if (model.organisationSidebar()) { paintOrganisation (g); return; }
    const auto& t = theme();
    g.fillAll (t.colour (C::panel));
    const auto& items = model.tree();
    float y = t.size (S::treeTop) - scroll;
    const auto& src = model.source();
    for (int i = 0; i < (int) items.size(); ++i)
    {
        const auto& it = items[(size_t) i];
        const float h = (float) rowHeight (it);
        if (y + h < 0) { y += h; continue; }
        if (y > (float) getHeight()) break;
        auto r = juce::Rectangle<float> (0, y, (float) getWidth(), h);
        if (it.kind == TreeItem::Kind::heading)
        {
            g.setColour (t.colour (C::ink3));
            g.setFont (t.font (F::secondary, Weight::semibold));
            g.drawText (it.label, r.withTrimmedLeft (14).withTrimmedTop (8).withTrimmedBottom (6), juce::Justification::centredLeft);
            if (it.id != 0)
            {
                juce::Path chev;
                const float cx = (float) getWidth() - 20, cy = r.getY() + 8 + (h - 14) / 2;
                if (it.collapsed) { chev.startNewSubPath (cx - 2, cy - 4); chev.lineTo (cx + 2, cy); chev.lineTo (cx - 2, cy + 4); }
                else { chev.startNewSubPath (cx - 4, cy - 2); chev.lineTo (cx, cy + 2); chev.lineTo (cx + 4, cy - 2); }
                g.strokePath (chev, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }
            y += h;
            continue;
        }
        const bool selected = (it.kind == TreeItem::Kind::all && src.kind == SourceKind::all)
                           || (it.kind == TreeItem::Kind::folder && src.kind == SourceKind::folder && src.libraryId == it.libraryId && src.relPath == it.relPath)
                           || (it.kind == TreeItem::Kind::library && src.kind == SourceKind::folder && src.libraryId == it.libraryId && src.relPath.empty())
                           || ((it.kind == TreeItem::Kind::collection) && src.kind == SourceKind::collection && src.nodeId == it.id)
                           || (it.kind == TreeItem::Kind::smart && src.kind == SourceKind::smart && src.nodeId == it.id);
        if (selected)
        {
            g.setColour (t.colour (C::raised));
            g.fillRect (r);
            g.setColour (t.colour (C::sel));
            g.fillRect (r.getX(), r.getY(), 3.0f, r.getHeight());
        }
        const float indent = it.depth == 0 ? 14.0f : 32.0f + (float) (it.depth - 1) * t.size (S::treeIndent);
        float x = indent;
        const float sw = t.size (S::treeSwatch);
        if (it.iconKey.size() > 0)
        {
            t.drawIcon (g, it.iconKey, { x - 2, r.getCentreY() - 8, 16, 16 }, it.colour.value_or (t.colour (C::ink2)));
            x += 22;
        }
        else if (it.colour)
        {
            g.setColour (*it.colour);
            g.fillRoundedRectangle (x, r.getCentreY() - sw / 2, sw, sw, 3.0f);
            x += sw + 8;
        }
        if (it.hasChildren && it.depth > 0)
        {
            juce::Path chev;
            const float cx = indent - 9, cy = r.getCentreY();
            if (it.collapsed) { chev.startNewSubPath (cx - 2, cy - 4); chev.lineTo (cx + 2, cy); chev.lineTo (cx - 2, cy + 4); }
            else { chev.startNewSubPath (cx - 4, cy - 2); chev.lineTo (cx, cy + 2); chev.lineTo (cx + 4, cy - 2); }
            g.setColour (t.colour (C::ink3));
            g.strokePath (chev, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        juce::String count;
        if (it.count >= 0)
        {
            auto s = juce::String (it.count);
            for (int k = s.length() - 3; k > 0; k -= 3) s = s.substring (0, k) + "," + s.substring (k);   // 1,384
            count = s;
        }
        const auto cf = t.font (F::secondary);
        const float cw = count.isEmpty() ? 0 : textWidth (cf, count) + 4;
        g.setColour (it.offline ? t.colour (C::ink3) : t.colour (C::ink));
        g.setFont (t.font (F::body));
        g.drawText (juce::String (it.label) + (it.offline ? " (offline)" : ""), juce::Rectangle<float> (x, r.getY(), (float) getWidth() - x - 12 - cw - 6, h),
                    juce::Justification::centredLeft, true);
        if (count.isNotEmpty())
        {
            g.setColour (t.colour (C::ink3));
            g.setFont (cf);
            g.drawText (count, juce::Rectangle<float> ((float) getWidth() - 12 - cw, r.getY(), cw, h), juce::Justification::centredRight);
        }
        y += h;
    }
    if (std::none_of (items.begin(), items.end(), [] (const TreeItem& i) { return i.kind == TreeItem::Kind::library; }))
    {
        g.setColour (t.colour (C::ink2));
        g.setFont (t.font (F::secondary));
        g.drawFittedText (juce::String::fromUTF8 ("No library folders yet. Choose File \xE2\x80\xBA Add Library Folder\xE2\x80\xA6 to scan one; your files are only read, never changed."),
                          juce::Rectangle<int> (14, (int) y + 4, getWidth() - 28, 90), juce::Justification::topLeft, 5);
    }
}

void Sidebar::mouseUp (const juce::MouseEvent& e)
{
    if (model.organisationSidebar()) { organisationClick (e); return; }
    if (e.mods.isPopupMenu())
    {
        if (const auto* it = itemAt (e.position.y); it && it->kind == TreeItem::Kind::library) showLibraryMenu (it->libraryId);
        return;
    }
    const auto& t = theme();
    const auto& items = model.tree();
    float y = t.size (S::treeTop) - scroll;
    for (const auto& it : items)
    {
        const float h = (float) rowHeight (it);
        if (e.position.y >= y && e.position.y < y + h)
        {
            const float indent = it.depth == 0 ? 14.0f : 32.0f + (float) (it.depth - 1) * t.size (S::treeIndent);
            const bool onChevron = (it.kind == TreeItem::Kind::heading && it.id != 0) || (it.hasChildren && it.depth > 0 && e.position.x < indent);
            if (onChevron || (it.kind == TreeItem::Kind::library && e.getNumberOfClicks() == 2)) { model.toggleCollapsed (it); repaint(); return; }
            Source s;
            switch (it.kind)
            {
                // SV-R43: All Samples always shows every library (a second click keeps it).
                case TreeItem::Kind::all: model.setSource (Source()); repaint(); return;
                case TreeItem::Kind::library: s.kind = SourceKind::folder; s.libraryId = it.libraryId; break;
                case TreeItem::Kind::folder: s.kind = SourceKind::folder; s.libraryId = it.libraryId; s.relPath = it.relPath; break;
                case TreeItem::Kind::collection: s.kind = SourceKind::collection; s.nodeId = it.id; break;
                case TreeItem::Kind::smart: s.kind = SourceKind::smart; s.nodeId = it.id; s.smartText = it.relPath; break;
                default: return;
            }
            s.label = it.label;
            model.setSource (model.source() == s ? Source() : s);   // clicking again shows everything
            repaint();
            return;
        }
        y += h;
    }
}

// ---- organisation sidebar (Stream B, D-34 screen 01) ---------------------------------------------------
// Metrics of the approved screen (design/organisation/src/org.css, .tree): headings 30 px high with 6 px
// above, text at 14 px; rows 28 px high, indented 6 + 18 per level, a 14 px disclosure slot, 7 px gaps, an
// 18 px icon slot, the name, and the count right-aligned 12 px from the edge; the selected row is raised
// with a 3 px bar in the selection colour.
namespace {
constexpr float rowPad = 6.0f, rowStep = 18.0f, slot = 14.0f, gapX = 7.0f, iconSlot = 18.0f, rightPad = 12.0f;

void drawChevron (juce::Graphics& g, juce::Rectangle<float> box, bool open, float stroke)
{
    // The mockup's chevrons: "M9 6l6 6-6 6" (right) and "M6 9l6 6 6-6" (down) in a 24-unit box.
    const float s = box.getWidth() / 24.0f;
    juce::Path p;
    if (open) { p.startNewSubPath (box.getX() + 6 * s, box.getY() + 9 * s); p.lineTo (box.getX() + 12 * s, box.getY() + 15 * s); p.lineTo (box.getX() + 18 * s, box.getY() + 9 * s); }
    else { p.startNewSubPath (box.getX() + 9 * s, box.getY() + 6 * s); p.lineTo (box.getX() + 15 * s, box.getY() + 12 * s); p.lineTo (box.getX() + 9 * s, box.getY() + 18 * s); }
    g.strokePath (p, juce::PathStrokeType (stroke * s, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

// Where a heading's "+" goes: like the mockup's flex row (name, "+", chevron, 6 px gaps), where the "+" and
// the chevron both take margin-left: auto, so the "+" sits halfway into the free space.
float plusX (float width, float textW)
{
    const float free = (width - 14.0f - rightPad) - textW - 16.0f - 16.0f - 12.0f;
    return 14.0f + textW + 6.0f + std::max (0.0f, free / 2.0f);
}

juce::String withThousands (std::int64_t n)
{
    auto s = juce::String (n);
    for (int k = s.length() - 3; k > 0; k -= 3) s = s.substring (0, k) + "," + s.substring (k);
    return s;
}
} // namespace

// The first row of the organisation sidebar: 2 px above the Phase 1 tree top, measured against screen 01
// (the "All Samples" text at y 76-89 in the mockup).
float Sidebar::organisationTop() const { return theme().size (S::treeTop) - 2.0f - scroll; }

void Sidebar::paintOrganisation (juce::Graphics& g)
{
    const auto& t = theme();
    g.fillAll (t.colour (C::panel));
    const auto& items = model.tree();
    const auto& src = model.source();
    float y = organisationTop();
    const float w = (float) getWidth();
    for (int i = 0; i < (int) items.size(); ++i)
    {
        const auto& it = items[(size_t) i];
        const float h = (float) rowHeight (it);
        if (y + h < 0) { y += h; continue; }
        if (y > (float) getHeight()) break;
        if (it.kind == TreeItem::Kind::heading && ! it.subgroup)
        {
            const auto r = juce::Rectangle<float> (0, y + 6, w, h - 6);
            g.setColour (t.colour (C::ink3));
            const auto font = t.font (F::secondary, Weight::semibold);
            g.setFont (font);
            const juce::String label = juce::String::fromUTF8 (it.label.c_str());
            g.drawText (label, r.withTrimmedLeft (14).withTrimmedRight (40), juce::Justification::centredLeft, true);
            if (i == hoverRow && it.id > 0)
                t.drawIcon (g, "ui.plus", { plusX (w, textWidth (font, label)), r.getCentreY() - 8, 16, 16 }, t.colour (C::ink3));
            drawChevron (g, { w - rightPad - 16, r.getCentreY() - 8, 16, 16 }, ! it.collapsed, 2.0f);
            y += h;
            continue;
        }
        const auto r = juce::Rectangle<float> (0, y, w, h);
        const bool selected = (it.kind == TreeItem::Kind::all && src.kind == SourceKind::all)
                           || (it.kind == TreeItem::Kind::folder && src.kind == SourceKind::folder && src.libraryId == it.libraryId && src.relPath == it.relPath)
                           || (it.kind == TreeItem::Kind::library && src.kind == SourceKind::folder && src.libraryId == it.libraryId && src.relPath.empty())
                           || (it.kind == TreeItem::Kind::collection && src.kind == SourceKind::collection && src.nodeId == it.id)
                           || (it.kind == TreeItem::Kind::smart && src.kind == SourceKind::smart && src.nodeId == it.id);
        if (selected)
        {
            g.setColour (t.colour (C::raised));
            g.fillRect (r);
            g.setColour (t.colour (C::sel));
            g.fillRect (r.getX(), r.getY(), 3.0f, r.getHeight());
        }
        const float pad = rowPad + (float) it.depth * rowStep;
        float x = pad;
        if (it.hasChildren)
        {
            g.setColour (t.colour (C::ink3));
            drawChevron (g, { x, r.getCentreY() - slot / 2, slot, slot }, ! it.collapsed, 2.4f);
        }
        x += slot + gapX;
        const auto iconArea = juce::Rectangle<float> (x, r.getCentreY() - iconSlot / 2, iconSlot, iconSlot);
        if (! it.customIcon.empty())
        {
            // Only Sonic Vault's stored canonical re-encoding is ever decoded here (B-libpng-review.md).
            const auto image = juce::ImageCache::getFromFile (juce::File (juce::String::fromUTF8 (it.customIcon.c_str())));
            if (image.isValid())
            {
                g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
                g.drawImage (image, iconArea);
            }
        }
        else if (! it.iconKey.empty())
            t.drawIcon (g, it.iconKey, iconArea, it.colour.value_or (t.colour (C::ink2)));
        else if (it.colour)
        {
            g.setColour (*it.colour);
            g.fillRoundedRectangle (iconArea.withSizeKeepingCentre (10, 10), 3.0f);
        }
        x += iconSlot + gapX;
        const juce::String count = it.count >= 0 ? withThousands (it.count) : juce::String();
        const auto countFont = t.font (F::secondary);
        const float countWidth = count.isEmpty() ? 0.0f : textWidth (countFont, count) + 8;
        g.setColour (it.offline ? t.colour (C::ink3) : it.subgroup ? t.colour (C::ink2) : t.colour (C::ink));
        g.setFont (it.subgroup ? t.font (F::body, Weight::semibold) : t.font (F::body));
        g.drawText (juce::String::fromUTF8 (it.label.c_str()) + (it.offline ? " (offline)" : ""),
                    juce::Rectangle<float> (x, r.getY(), w - x - rightPad - countWidth, h), juce::Justification::centredLeft, true);
        if (count.isNotEmpty())
        {
            g.setColour (t.colour (C::ink3));
            g.setFont (countFont);
            g.drawText (count, juce::Rectangle<float> (w - rightPad - countWidth, r.getY(), countWidth, h), juce::Justification::centredRight);
        }
        y += h;
    }
}

void Sidebar::organisationClick (const juce::MouseEvent& e)
{
    const auto& t = theme();
    const auto& items = model.tree();
    float y = organisationTop();
    for (int i = 0; i < (int) items.size(); ++i)
    {
        const auto& it = items[(size_t) i];
        const float h = (float) rowHeight (it);
        if (e.position.y < y || e.position.y >= y + h) { y += h; continue; }
        if (e.mods.isPopupMenu())
        {
            if (it.kind == TreeItem::Kind::library) showLibraryMenu (it.libraryId);
            else if (it.kind == TreeItem::Kind::heading && it.id > 0) showAddMenu (it);
            else if (it.id > 0) showNodeMenu (it);
            return;
        }
        if (it.kind == TreeItem::Kind::heading && ! it.subgroup)
        {
            // "+" (right of the name, where it is drawn) adds inside the group; anywhere else folds the group.
            const juce::String label = juce::String::fromUTF8 (it.label.c_str());
            const float px = plusX ((float) getWidth(), textWidth (t.font (F::secondary, Weight::semibold), label));
            if (it.id > 0 && e.position.x >= px - 4 && e.position.x <= px + 20) { showAddMenu (it); return; }
            model.toggleCollapsed (it);
            repaint();
            return;
        }
        const float pad = rowPad + (float) it.depth * rowStep;
        const bool onDisclosure = it.hasChildren && e.position.x >= pad - 4 && e.position.x < pad + slot + 3;
        if (onDisclosure || it.subgroup || (it.kind == TreeItem::Kind::library && e.getNumberOfClicks() == 2)) { model.toggleCollapsed (it); repaint(); return; }
        Source s;
        switch (it.kind)
        {
            case TreeItem::Kind::all: model.setSource (Source()); repaint(); return;
            case TreeItem::Kind::library: s.kind = SourceKind::folder; s.libraryId = it.libraryId; break;
            case TreeItem::Kind::folder: s.kind = SourceKind::folder; s.libraryId = it.libraryId; s.relPath = it.relPath; break;
            case TreeItem::Kind::collection: s.kind = SourceKind::collection; s.nodeId = it.id; break;
            case TreeItem::Kind::smart: s.kind = SourceKind::smart; s.nodeId = it.id; s.smartText = it.relPath; break;
            default: return;
        }
        s.label = it.label;
        model.setSource (model.source() == s ? Source() : s);
        repaint();
        return;
    }
}

void Sidebar::showAddMenu (const TreeItem& heading)
{
    juce::PopupMenu m;
    m.addSectionHeader (juce::String::fromUTF8 (("New in \xE2\x80\x9C" + heading.label + "\xE2\x80\x9D").c_str()));
    m.addItem (1, "Folder");
    m.addItem (2, "Collection", model.organisation().capabilities().collectionKind);
    m.addItem (3, "Song project");
    m.addItem (4, "Sample pack project");
    m.addItem (5, "Group");
    m.addItem (6, juce::String::fromUTF8 ("Smart folder\xE2\x80\xA6"));
    const auto id = heading.id;
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [this, id] (int r)
    {
        if (r <= 0) return;
        if (r == 6) { openSmartFolderEditor (SmartFolderEditor::forNew (model, id)); return; }
        const virt::NodeKind kinds[] = { virt::NodeKind::folder, virt::NodeKind::collection, virt::NodeKind::songProject, virt::NodeKind::packProject, virt::NodeKind::group };
        if (auto created = model.createNode (id, kinds[r - 1]))
        {
            Source s;
            s.kind = SourceKind::collection;
            s.nodeId = *created;
            if (r != 5) model.setSource (s);
        }
        repaint();
    });
}

// Interim right-click menu of an organisation row, until the context menu of screen 02 is built: the smart
// folder editor (screen 05) for a smart folder, and a new smart folder inside the places that can hold one.
void Sidebar::showNodeMenu (const TreeItem& item)
{
    juce::PopupMenu m;
    const auto id = item.id;
    const bool smart = item.kind == TreeItem::Kind::smart;
    const bool holds = item.nodeKind == "group" || item.nodeKind == "folder" || item.nodeKind == "song_project";
    if (smart) m.addItem (1, juce::String::fromUTF8 ("Edit smart folder\xE2\x80\xA6"));
    if (holds) m.addItem (2, juce::String::fromUTF8 ("New smart folder inside\xE2\x80\xA6"));
    if (m.getNumItems() == 0) return;
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [this, id] (int r)
    {
        if (r == 1) { if (auto s = SmartFolderEditor::forExisting (model, id)) openSmartFolderEditor (*s); }
        else if (r == 2) openSmartFolderEditor (SmartFolderEditor::forNew (model, id));
    });
}

void Sidebar::openSmartFolderEditor (SmartFolderEditor::Setup setup)
{
    juce::Component* owner = findParentComponentOfClass<MainComponent>();
    if (owner == nullptr) owner = getTopLevelComponent();
    if (owner != nullptr) SmartFolderEditor::show (*owner, model, std::move (setup));
}

void Sidebar::mouseMove (const juce::MouseEvent& e)
{
    if (! model.organisationSidebar()) return;
    const auto& items = model.tree();
    float y = organisationTop();
    int row = -1;
    for (int i = 0; i < (int) items.size(); ++i)
    {
        const float h = (float) rowHeight (items[(size_t) i]);
        if (e.position.y >= y && e.position.y < y + h) { row = i; break; }
        y += h;
    }
    if (row != hoverRow) { hoverRow = row; repaint(); }
}

void Sidebar::mouseExit (const juce::MouseEvent&)
{
    if (hoverRow != -1) { hoverRow = -1; repaint(); }
}

void Sidebar::setHoverLabel (const std::string& label)
{
    const auto& items = model.tree();
    hoverRow = -1;
    for (int i = 0; i < (int) items.size(); ++i)
        if (items[(size_t) i].label == label) { hoverRow = i; break; }
    repaint();
}

const TreeItem* Sidebar::itemAt (float py) const
{
    const auto& t = theme();
    float y = model.organisationSidebar() ? organisationTop() : t.size (S::treeTop) - scroll;
    for (const auto& it : const_cast<AppModel&> (model).tree())
    {
        const float h = (float) rowHeight (it);
        if (py >= y && py < y + h) return &it;
        y += h;
    }
    return nullptr;
}

juce::String Sidebar::getTooltip()
{
    const auto* it = itemAt ((float) getMouseXYRelative().y);
    if (! it) return {};
    if (it->kind == TreeItem::Kind::all)
        return "Search and browse every enabled library at once, on any drive. Complete tracks and mixes are left out of ordinary searches, "
               "as everywhere; search \"tracks\" to see them.";
    if (it->kind == TreeItem::Kind::library)
        if (auto l = model.libraryInfo (it->libraryId))
        {
            const juce::String purpose = l->purpose == "reference" ? "reference music" : l->purpose == "mixed" ? "mixed samples and music" : "sample library";
            return juce::String::fromUTF8 (l->name.c_str()) + "\n" + juce::String::fromUTF8 (l->root.string().c_str()) + "\n" + purpose
                 + (l->enabled ? "" : ", disabled") + (l->online ? "" : ", offline") + "\nRight-click for library options.";
        }
    return juce::String::fromUTF8 (it->label.c_str());
}

void Sidebar::showLibraryMenu (std::int64_t id)
{
    auto info = model.libraryInfo (id);
    if (! info) return;
    juce::PopupMenu purpose;
    purpose.addItem (11, "Sample library", true, info->purpose == "samples");
    purpose.addItem (12, "Reference music (left out of sample searches)", true, info->purpose == "reference");
    purpose.addItem (13, "Mixed samples and music", true, info->purpose == "mixed");
    juce::PopupMenu m;
    m.addSectionHeader (juce::String::fromUTF8 (info->name.c_str()));
    m.addItem (1, juce::String::fromUTF8 ("Rename\xE2\x80\xA6"));
    m.addSubMenu ("Purpose", purpose);
    m.addSeparator();
    m.addItem (2, "Rescan New and Changed Files", info->enabled && ! model.scanRunning());
    m.addItem (3, "Re-analyse Every File", info->enabled && ! model.scanRunning());
    m.addItem (4, "Reveal in Finder", info->online);
    m.addItem (5, juce::String::fromUTF8 ("Change Location\xE2\x80\xA6"));
    m.addSeparator();
    m.addItem (6, info->enabled ? "Disable (keep, but do not scan or search)" : "Enable");
    m.addItem (7, juce::String::fromUTF8 ("Remove from SONIC-VAULT\xE2\x80\xA6"));
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [this, id, info] (int r)
    {
        auto fail = [] (const std::exception& e) { juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Library", e.what()); };
        try
        {
            if (r == 1)
            {
                auto* w = new juce::AlertWindow ("Rename library", "The folder on disk keeps its name.", juce::MessageBoxIconType::NoIcon);
                w->addTextEditor ("name", juce::String::fromUTF8 (info->name.c_str()));
                w->addButton ("Rename", 1, juce::KeyPress (juce::KeyPress::returnKey));
                w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
                w->enterModalState (true, juce::ModalCallbackFunction::create ([this, id, w] (int rr)
                {
                    if (rr == 1) try { model.renameLibrary (id, w->getTextEditorContents ("name").toStdString()); repaint(); }
                                 catch (const std::exception& e) { juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Library", e.what()); }
                }), true);
            }
            else if (r >= 11 && r <= 13) { model.setLibraryPurpose (id, r == 11 ? "samples" : r == 12 ? "reference" : "mixed"); repaint(); }
            else if (r == 2 || r == 3) model.rescanLibrary (id, r == 3);
            else if (r == 4) juce::File (juce::String::fromUTF8 (info->root.string().c_str())).revealToUser();
            else if (r == 5)
            {
                chooser = std::make_unique<juce::FileChooser> ("Where is \"" + juce::String::fromUTF8 (info->name.c_str()) + "\" now?");
                chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [this, id] (const juce::FileChooser& fc)
                {
                    const auto dir = fc.getResult();
                    if (dir == juce::File()) return;
                    try
                    {
                        const auto c = model.relocateLibrary (id, dir.getFullPathName().toStdString(), false);
                        juce::String msg; msg << c.found << " of " << c.checked << " sampled files are in the new folder.";
                        if (c.checked > 0 && c.found * 2 < c.checked)
                        { juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Not the same library", msg + " The library was not moved."); return; }
                        model.relocateLibrary (id, dir.getFullPathName().toStdString(), true);
                        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Library location changed", msg + " A scan checks the rest.");
                        repaint();
                    }
                    catch (const std::exception& e) { juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Library", e.what()); }
                });
            }
            else if (r == 6) { model.setLibraryEnabled (id, ! info->enabled); repaint(); }
            else if (r == 7)
            {
                const auto im = model.libraryImpact (id);
                juce::String msg;
                msg << "SONIC-VAULT forgets " << (int) im.samples << " files from this library. The audio files on disk are not touched, "
                       "and a copy of the catalogue is saved first (in the app data folder, \"backups\").\n\n";
                if (im.collectionItems > 0 || im.virtualSamples > 0 || im.exportRecords > 0)
                {
                    msg << (int) im.collectionItems << " collection items, " << (int) im.virtualSamples << " virtual samples and " << (int) im.exportRecords
                        << " export records refer to it, so it cannot be removed. Disable it instead to keep everything.";
                    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "This library is in use", msg);
                    return;
                }
                if (im.userEdited > 0) msg << "Your ratings, tags, notes and edits on " << (int) im.userEdited << " of its files will be lost. Disable it instead to keep them.\n\n";
                juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::WarningIcon, "Remove \"" + juce::String::fromUTF8 (info->name.c_str()) + "\"?", msg,
                    "Remove", "Cancel", this, juce::ModalCallbackFunction::create ([this, id] (int ok)
                    {
                        if (ok) try { model.removeLibrary (id); repaint(); }
                                catch (const std::exception& e) { juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Library", e.what()); }
                    }));
            }
        }
        catch (const std::exception& e) { fail (e); }
    });
}

void Sidebar::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w)
{
    float total = theme().size (S::treeTop);
    for (auto& it : model.tree()) total += (float) rowHeight (it);
    scroll = juce::jlimit (0.0f, std::max (0.0f, total - (float) getHeight() + 40), scroll - w.deltaY * 120.0f);
    repaint();
}

void Sidebar::scrollTo (TreeItem::Kind kind, const std::string& label)
{
    float y = 0;
    for (auto& it : model.tree())
    {
        if (it.kind == kind && (label.empty() || it.label == label)) { scroll = std::max (0.0f, y - 4); repaint(); return; }
        y += (float) rowHeight (it);
    }
}

// ============================================================================================ Browser
static const char* viewNames[] = { "List", "Compact", "Waveforms", "Grid", "Cards" };

Browser::Browser (AppModel& m) : model (m)
{
    addAndMakeVisible (scrollBar);
    scrollBar.addListener (this);
    scrollBar.setAutoHide (true);
    scrollBar.setColour (juce::ScrollBar::thumbColourId, theme().colour (C::scrollThumb));
    setWantsKeyboardFocus (true);
}

juce::Rectangle<int> Browser::content() const
{
    const auto& t = theme();
    return getLocalBounds().withTrimmedTop (t.px (S::browserToolbarHeight)).reduced (t.px (S::browserPadding), 0).withTrimmedBottom (t.px (S::browserPadding));
}

int Browser::columns() const
{
    const auto v = model.currentView();
    if (v == View::grid) return std::max (1, (content().getWidth() + theme().px (S::tileGap)) / (240 + theme().px (S::tileGap)));
    if (v == View::cards) return std::max (1, (content().getWidth() + theme().px (S::tileGap)) / (360 + theme().px (S::tileGap)));
    return 1;
}

float Browser::itemHeight() const
{
    const auto& t = theme();
    switch (model.currentView())
    {
        case View::list: return t.size (S::listRowHeight);
        case View::compact: return t.size (S::compactRowHeight);
        case View::waveforms: return t.size (S::waveRowHeight) * (model.prefs.waveformRowSize == 3 ? 2.4f : model.prefs.waveformRowSize == 2 ? 1.6f : 1.0f);
        case View::grid: return t.size (S::tileHeight);
        case View::cards: return t.size (S::cardHeight);
    }
    return 32;
}

juce::Rectangle<float> Browser::itemBounds (int index) const
{
    const auto c = content().toFloat();
    const int cols = columns();
    const bool tiles = model.currentView() == View::grid || model.currentView() == View::cards;
    const float gap = tiles ? theme().size (S::tileGap) : 0.0f;
    const float header = model.currentView() == View::list ? 30.0f : 0.0f;
    const float w = (c.getWidth() - gap * (float) (cols - 1)) / (float) cols;
    const int r = index / cols, k = index % cols;
    return { c.getX() + (float) k * (w + gap), c.getY() + header + (float) r * (itemHeight() + gap) - (float) scrollY, w, itemHeight() };
}

int Browser::indexAt (juce::Point<int> p) const
{
    const int n = (int) model.resultCount();
    const int cols = columns();
    const bool tiles = model.currentView() == View::grid || model.currentView() == View::cards;
    const float gap = tiles ? theme().size (S::tileGap) : 0.0f;
    const float header = model.currentView() == View::list ? 30.0f : 0.0f;
    const int row = (int) (((float) p.y - (float) content().getY() - header + (float) scrollY) / (itemHeight() + gap));
    for (int i = std::max (0, row * cols); i < std::min (n, (row + 1) * cols); ++i)
        if (itemBounds (i).contains (p.toFloat())) return i;
    return -1;
}

juce::Rectangle<float> Browser::viewButton (int i) const
{
    const auto& t = theme();
    const auto f = t.font (F::secondary);
    float total = 6;
    for (auto* n : viewNames) total += textWidth (f, n) + 20 + 2;
    float x = (float) getWidth() - t.size (S::browserPadding) - total + 3;
    for (int k = 0; k < 5; ++k)
    {
        const float w = textWidth (f, viewNames[k]) + 20;
        if (k == i) return { x, (t.size (S::browserToolbarHeight) - 26) / 2 + 3, w, 22 };
        x += w + 2;
    }
    return {};
}

void Browser::resized()
{
    const auto c = content();
    scrollBar.setBounds (getWidth() - 10, c.getY(), 8, c.getHeight());
    updateFromModel();
}

void Browser::updateFromModel()
{
    const int cols = columns();
    const bool tiles = model.currentView() == View::grid || model.currentView() == View::cards;
    const float gap = tiles ? theme().size (S::tileGap) : 0.0f;
    const auto rows = ((int) model.resultCount() + cols - 1) / cols;
    const double totalH = (double) rows * (itemHeight() + gap) + (model.currentView() == View::list ? 30 : 0);
    scrollBar.setRangeLimits (0, std::max (totalH, (double) content().getHeight()));
    scrollBar.setCurrentRange (scrollY, content().getHeight());
    scrollY = scrollBar.getCurrentRangeStart();
    repaint();
}

void Browser::scrollBarMoved (juce::ScrollBar*, double start) { scrollY = start; repaint(); }

void Browser::ensureSelectionVisible()
{
    const int i = model.selectedIndex();
    if (i < 0) return;
    const auto b = itemBounds (i);
    const auto c = content().toFloat();
    if (b.getY() < c.getY() + (model.currentView() == View::list ? 30 : 0)) scrollY += b.getY() - c.getY() - (model.currentView() == View::list ? 30 : 0);
    else if (b.getBottom() > c.getBottom()) scrollY += b.getBottom() - c.getBottom();
    scrollBar.setCurrentRangeStart (scrollY);
    scrollY = scrollBar.getCurrentRangeStart();
    repaint();
}

namespace {
/** List view with extra columns (SV-R17, View > List Columns). With no extra columns the list keeps
    the approved layout exactly; this layout is only used when the user turns columns on. */
struct ListCol { int id; const char* title; float x, w; };
std::vector<ListCol> listColumns (const BrowserPrefs& p, float x0, float width)
{
    enum { name, category, pitch, length, type, format, rate, library, folder };
    struct Want { int id; const char* title; float min, pref; };
    std::vector<Want> want { { name, "Name", 120, 240 }, { category, "Category", 90, 130 }, { pitch, "Key / BPM", 56, 90 }, { length, "Length", 56, 76 } };
    if (p.colType) want.push_back ({ type, "Type", 70, 100 });
    if (p.colFormat) want.push_back ({ format, "Format", 46, 66 });
    if (p.colRate) want.push_back ({ rate, "Rate / bits", 80, 108 });
    if (p.colLibrary) want.push_back ({ library, "Library", 70, 140 });
    if (p.colFolder) want.push_back ({ folder, "Folder", 80, 200 });
    const float lead = 38, trail = 122;            // category icon on the left; rating and favourite on the right
    const float avail = std::max (100.0f, width - lead - trail);
    float sumMin = 0, sumPref = 0;
    for (auto& w : want) { sumMin += w.min; sumPref += w.pref; }
    std::vector<float> widths;
    if (sumPref <= avail)
    {
        // Room to spare: Name takes it, shared with Folder when that column is on.
        const float spare = avail - sumPref;
        for (auto& w : want)
            widths.push_back (w.pref + (w.id == name ? (p.colFolder ? spare * 0.55f : spare) : w.id == folder ? spare * 0.45f : 0.0f));
    }
    else if (sumMin <= avail)
    {
        const float k = (avail - sumMin) / (sumPref - sumMin);
        for (auto& w : want) widths.push_back (w.min + (w.pref - w.min) * k);
    }
    else
        for (auto& w : want) widths.push_back (w.min * avail / sumMin);   // very narrow: everything shrinks, text is shortened
    std::vector<ListCol> v;
    float x = x0 + lead;
    for (size_t i = 0; i < want.size(); ++i) { v.push_back ({ want[i].id, want[i].title, x, widths[i] }); x += widths[i]; }
    return v;
}

juce::String contentTypeLabel (const std::string& t)
{
    if (t.empty() || t == "unknown") return juce::String::fromUTF8 ("\xE2\x80\x94");
    if (t == "one_shot") return "One-shot";
    if (t == "dj_mix") return "DJ mix";
    if (t == "long_recording") return "Long recording";
    auto s = juce::String (t).replace ("_", " ");
    return s.substring (0, 1).toUpperCase() + s.substring (1);
}
} // namespace

void Browser::paint (juce::Graphics& g)
{
    const auto& t = theme();
    g.fillAll (t.colour (C::base));
    // Toolbar: result count, where from, view switcher.
    const float th = t.size (S::browserToolbarHeight), pad = t.size (S::browserPadding);
    juce::String count (model.resultCount());
    for (int k = count.length() - 3; k > 0; k -= 3) count = count.substring (0, k) + "," + count.substring (k);
    count << (model.resultCount() == 1 ? " result" : " results");
    const auto bf = t.font (F::body, Weight::semibold);
    g.setColour (t.colour (C::ink));
    g.setFont (bf);
    g.drawText (count, juce::Rectangle<float> (pad, 0, 400, th), juce::Justification::centredLeft);
    g.setColour (t.colour (C::ink2));
    g.setFont (t.font (F::body));
    const auto from = model.source().kind == SourceKind::all ? juce::String (model.resultSummary()) : juce::String ("in ") + juce::String (model.source().label.empty() ? std::string ("this view") : model.source().label);
    const float viewsLeft = viewButton (0).getX() - 8;
    g.drawText (from, juce::Rectangle<float> (pad + textWidth (bf, count) + 12, 0, viewsLeft - pad - textWidth (bf, count) - 20, th), juce::Justification::centredLeft, true);
    {
        auto first = viewButton (0), last = viewButton (4);
        auto group = first.getUnion (last).expanded (3, 3);
        g.setColour (t.colour (C::panel));
        g.fillRoundedRectangle (group, 7);
        for (int i = 0; i < 5; ++i)
        {
            const bool on = (int) model.currentView() == i;
            auto r = viewButton (i);
            if (on) { g.setColour (t.colour (C::raised)); g.fillRoundedRectangle (r, 5); }
            g.setColour (on ? t.colour (C::ink) : t.colour (C::ink2));
            g.setFont (t.font (F::secondary));
            g.drawText (viewNames[i], r, juce::Justification::centred);
        }
    }

    const auto c = content();
    juce::Graphics::ScopedSaveState s (g);
    g.reduceClipRegion (c.withTrimmedRight (-2));
    const int n = (int) model.resultCount();
    if (n == 0)
    {
        g.setColour (t.colour (C::ink2));
        g.setFont (t.font (F::body));
        g.drawFittedText (model.queryText().isEmpty() && model.source().kind == SourceKind::all ? "No samples yet. Add a library folder from the File menu."
                                                                                              : "No samples match. Try fewer words or a wider tempo range.",
                          c.withTrimmedTop (24), juce::Justification::centredTop, 3);
        return;
    }
    if (model.currentView() == View::list && model.prefs.anyExtraColumn())
    {
        g.setColour (t.colour (C::ink3));
        g.setFont (t.font (F::secondary, Weight::semibold));
        const float y = (float) c.getY();
        for (const auto& col : listColumns (model.prefs, (float) c.getX(), (float) c.getWidth()))
            g.drawText (col.title, juce::Rectangle<float> (col.x, y, col.w - 6, 28), juce::Justification::centredLeft, true);
        g.drawText ("Rating", juce::Rectangle<float> ((float) c.getRight() - 96, y, 90, 28), juce::Justification::centredLeft);
        g.setColour (t.colour (C::line));
        g.fillRect ((float) c.getX(), y + 29, (float) c.getWidth(), 1.0f);
    }
    else if (model.currentView() == View::list)
    {
        // Column headings.
        g.setColour (t.colour (C::ink3));
        g.setFont (t.font (F::secondary, Weight::semibold));
        const float w = (float) c.getWidth();
        const float y = (float) c.getY();
        g.drawText ("Name", juce::Rectangle<float> ((float) c.getX() + 34, y, w * 0.4f, 28), juce::Justification::centredLeft);
        g.drawText ("Category", juce::Rectangle<float> ((float) c.getX() + 34 + w * 0.40f, y, 120, 28), juce::Justification::centredLeft);
        g.drawText ("Key / BPM", juce::Rectangle<float> ((float) c.getX() + 34 + w * 0.58f, y, 90, 28), juce::Justification::centredLeft);
        g.drawText ("Length", juce::Rectangle<float> ((float) c.getX() + 34 + w * 0.70f, y, 70, 28), juce::Justification::centredLeft);
        g.drawText ("Rating", juce::Rectangle<float> ((float) c.getRight() - 96, y, 90, 28), juce::Justification::centredLeft);
        g.setColour (t.colour (C::line));
        g.fillRect ((float) c.getX(), y + 29, w, 1.0f);
    }
    const int cols = columns();
    const bool tiles = model.currentView() == View::grid || model.currentView() == View::cards;
    const float gap = tiles ? t.size (S::tileGap) : 0.0f;
    const float header = model.currentView() == View::list ? 30.0f : 0.0f;
    const int firstRow = std::max (0, (int) ((scrollY - header) / (itemHeight() + gap)));
    const int lastRow = (int) ((scrollY + c.getHeight()) / (itemHeight() + gap)) + 1;
    for (int i = firstRow * cols; i < std::min (n, (lastRow + 1) * cols); ++i)
        paintItem (g, i, itemBounds (i), i == model.selectedIndex());
}

void Browser::paintItem (juce::Graphics& g, int index, juce::Rectangle<float> r, bool selected)
{
    const auto& t = theme();
    const auto* row = model.row (index);
    if (! row) return;
    const juce::String name (row->filename);
    const auto catColour = t.categoryColour (row->categorySlug);
    // SV-R28: what the file is when it has no instrument category: complete music shows its content
    // type (it is never given an instrument category), a category you cleared shows that.
    const juce::String cat = ! row->categoryName.empty() ? shortCategoryName (row->categoryName, row->categorySlug)
                           : row->categoryCleared ? juce::String ("No category")
                           : row->contentType == "dj_mix" ? juce::String ("DJ mix")
                           : row->contentType == "track" ? juce::String ("Track")
                           : row->contentType == "long_recording" ? juce::String ("Long recording")
                           // Round 6: in a reference library but not identified as a track or mix;
                           // never presented as a positively identified track.
                           : row->isMusic ? juce::String ("Unidentified (reference)")
                           : juce::String ("Unclassified");
    const auto naming = model.c4IsMiddleC() ? NoteNaming::c4IsMiddleC : NoteNaming::c3IsMiddleC;
    // SV-R34: a pitch class with no established octave is shown without one ("F#"), never as F#0.
    static const char* pcNames[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    juce::String pitchOrTempo = row->rootMidi ? juce::String (midiNoteName (*row->rootMidi, naming))
                              : row->pitchClassOnly ? juce::String (pcNames[((*row->pitchClassOnly % 12) + 12) % 12])
                              : row->bpm ? juce::String (juce::roundToInt (*row->bpm)) + " BPM" : juce::String::fromUTF8 ("\xE2\x80\x94");
    // SV-R20: a duration that is not established is never shown as 0.00 s.
    const juce::String dur = durationText (*row);
    const bool review = ! row->categoryName.empty() && row->categoryConfidence < 0.5;
    // SV-R32, SV-R37: levels from memory only; generated off this thread when missing.
    const auto levels = model.waveform (*row, 1);
    const auto pf = t.font (F::label, Weight::semibold);
    const bool missing = row->status == "missing" || ! row->libraryOnline || ! row->linkAvailable;

    switch (model.currentView())
    {
        case View::grid:
        case View::cards:
        {
            const bool card = model.currentView() == View::cards;
            g.setColour (selected ? t.colour (C::tileSelected) : t.colour (C::panel));
            g.fillRoundedRectangle (r, t.size (S::tileRadius));
            if (selected) { g.setColour (t.colour (C::sel)); g.drawRoundedRectangle (r.reduced (0.5f), t.size (S::tileRadius), 1.0f); }
            auto in = r.reduced (12, 10);
            g.setColour (missing ? t.colour (C::ink3) : t.colour (C::ink));
            g.setFont (t.font (F::body, Weight::semibold));
            g.drawText (name, in.removeFromTop (20), juce::Justification::centredLeft, true);
            in.removeFromTop (6);
            const float waveH = card ? 104.0f : t.size (S::tileWaveHeight);
            {
                const auto wa = in.removeFromTop (waveH);
                drawWaveform (g, wa, levels.get(), wa.getHeight() < 48.0f ? WaveDetail::thumbnail : WaveDetail::browser,
                              selected ? t.colour (C::sel) : t.colour (C::waveTile), t.colour (C::waveMid));
            }
            in.removeFromTop (6);
            auto info = in.removeFromTop (22);
            const float pw = pillWidth (cat, pf, 8);
            drawPill (g, info.removeFromLeft (pw).withSizeKeepingCentre (pw, 20), cat, row->categoryName.empty() ? t.colour (C::raised) : catColour,
                      row->categoryName.empty() ? t.colour (C::ink2) : t.colour (C::categoryInk), pf);
            const auto sf = t.font (F::secondary);
            g.setFont (sf);
            g.setColour (t.colour (C::ink2));
            info.removeFromLeft (10);
            const float ptw = textWidth (sf, pitchOrTempo) + 2;
            g.drawText (pitchOrTempo, info.removeFromLeft (ptw), juce::Justification::centredLeft);
            info.removeFromLeft (10);
            g.drawText (dur, info.removeFromLeft (textWidth (sf, dur) + 2), juce::Justification::centredLeft);
            if (review)
            {
                g.setColour (t.colour (C::coral));
                g.setFont (t.font (F::secondary, Weight::bold));
                g.drawText ("Review", info, juce::Justification::centredRight);
            }
            else if (info.getWidth() >= 88) drawStars (g, info.removeFromRight (82).withSizeKeepingCentre (82, 14), row->rating, t.colour (C::gold), t.colour (C::gold));
            else if (Theme::proposedRefinements() && info.getWidth() >= 64)
                // Proposed refinement V-2: the mockup always shows the rating; use smaller stars rather than none.
                drawStars (g, info.removeFromRight (62).withSizeKeepingCentre (62, 11), row->rating, t.colour (C::gold), t.colour (C::gold));
            if (card)
            {
                in.removeFromTop (6);
                g.setColour (t.colour (C::ink3));
                g.setFont (sf);
                g.drawText (juce::String (row->libraryName) + juce::String::fromUTF8 (" \xE2\x80\xBA ") + juce::String (row->folder).replace ("/", juce::String::fromUTF8 (" \xE2\x80\xBA ")), in.removeFromTop (20), juce::Justification::centredLeft, true);
            }
            break;
        }
        case View::list:
        case View::compact:
        case View::waveforms:
        {
            if (selected)
            {
                g.setColour (t.colour (C::raised));
                g.fillRoundedRectangle (r.reduced (0, 1), 6);
                g.setColour (t.colour (C::sel));
                g.fillRect (r.getX(), r.getY() + 3, 3.0f, r.getHeight() - 6);
            }
            else { g.setColour (t.colour (C::line).withAlpha (0.5f)); g.fillRect (r.getX(), r.getBottom() - 1, r.getWidth(), 1.0f); }
            auto in = r.reduced (10, 0);
            const auto top = row->categorySlug.substr (0, row->categorySlug.find ('.'));
            const float ic = model.currentView() == View::compact ? 14.0f : 18.0f;
            if (! top.empty()) t.drawIcon (g, "category." + top, in.removeFromLeft (ic).withSizeKeepingCentre (ic, ic), catColour);
            else in.removeFromLeft (ic);
            in.removeFromLeft (10);
            const float w = r.getWidth();
            if (model.currentView() == View::waveforms)
            {
                auto left = in.removeFromLeft (w * 0.30f);
                g.setColour (t.colour (C::ink));
                g.setFont (t.font (F::body, Weight::semibold));
                g.drawText (name, left.removeFromTop (r.getHeight() / 2).withTrimmedTop (6), juce::Justification::centredLeft, true);
                g.setColour (t.colour (C::ink2));
                g.setFont (t.font (F::secondary));
                g.drawText (cat + "  " + pitchOrTempo + "  " + dur, left.withTrimmedBottom (6), juce::Justification::centredLeft, true);
                auto rating = in.removeFromRight (90);
                drawStars (g, rating.withSizeKeepingCentre (82, 14), row->rating, t.colour (C::gold), t.colour (C::gold));
                {
                    const auto wa = in.reduced (8, 6);
                    drawWaveform (g, wa, levels.get(), wa.getHeight() < 48.0f ? WaveDetail::thumbnail : WaveDetail::browser,
                                  selected ? t.colour (C::sel) : t.colour (C::waveTile), t.colour (C::waveMid));
                }
                break;
            }
            if (model.currentView() == View::list && model.prefs.anyExtraColumn())
            {
                for (const auto& col : listColumns (model.prefs, r.getX(), w))
                {
                    const juce::Rectangle<float> cell (col.x, r.getY(), col.w - 8, r.getHeight());
                    g.setColour (col.id == 0 ? (missing ? t.colour (C::ink3) : t.colour (C::ink)) : t.colour (C::ink2));
                    g.setFont (col.id == 0 ? t.font (F::body) : t.font (F::secondary));
                    switch (col.id)
                    {
                        case 0: g.drawText (name, cell, juce::Justification::centredLeft, true); break;
                        case 1:
                        {
                            const float pw = std::min (pillWidth (cat, pf, 8), cell.getWidth());
                            drawPill (g, cell.withWidth (pw).withSizeKeepingCentre (pw, 20), cat, row->categoryName.empty() ? t.colour (C::raised) : catColour,
                                      row->categoryName.empty() ? t.colour (C::ink2) : t.colour (C::categoryInk), pf);
                            break;
                        }
                        case 2: g.drawText (pitchOrTempo, cell, juce::Justification::centredLeft, true); break;
                        case 3: g.drawText (dur, cell, juce::Justification::centredLeft, true); break;
                        case 4:
                            // SV-R33: an automatic type decided on weak evidence is marked as uncertain.
                            g.drawText (contentTypeLabel (row->contentType)
                                            + (! row->contentType.empty() && row->contentType != "unknown" && row->contentTypeConfidence < 0.55 ? "?" : ""),
                                        cell, juce::Justification::centredLeft, true);
                            break;
                        case 5: g.drawText (juce::String (row->extension).toUpperCase(), cell, juce::Justification::centredLeft, true); break;
                        case 6:
                            g.drawText (row->sampleRate > 0 ? juce::String (row->sampleRate / 1000.0, row->sampleRate % 1000 == 0 ? 0 : 1) + " kHz"
                                                              + (row->bitDepth > 0 ? " / " + juce::String (row->bitDepth) : juce::String())
                                                            : juce::String::fromUTF8 ("\xE2\x80\x94"), cell, juce::Justification::centredLeft, true);
                            break;
                        case 7: g.drawText (juce::String::fromUTF8 (row->libraryName.c_str()), cell, juce::Justification::centredLeft, true); break;
                        case 8: g.drawText (juce::String::fromUTF8 (row->folder.c_str()).replace ("/", juce::String::fromUTF8 (" \xE2\x80\xBA ")), cell, juce::Justification::centredLeft, true); break;
                        default: break;
                    }
                }
                auto right = r.reduced (10, 0);
                auto fav = right.removeFromRight (22);
                drawHeart (g, fav.withSizeKeepingCentre (14, 13), row->favourite, row->favourite ? t.colour (C::coral) : t.colour (C::ink3));
                drawStars (g, right.removeFromRight (90).withSizeKeepingCentre (82, 14), row->rating, t.colour (C::gold), t.colour (C::gold));
                break;
            }
            const bool compact = model.currentView() == View::compact;
            g.setColour (missing ? t.colour (C::ink3) : t.colour (C::ink));
            g.setFont (compact ? t.font (F::secondary) : t.font (F::body));
            g.drawText (name, in.removeFromLeft (w * 0.40f - 38), juce::Justification::centredLeft, true);
            if (compact)
            {
                g.setColour (t.colour (C::ink2));
                g.drawText (cat + "   " + pitchOrTempo + "   " + dur, in, juce::Justification::centredLeft, true);
                break;
            }
            auto catArea = in.removeFromLeft (w * 0.18f);
            const float pw = pillWidth (cat, pf, 8);
            drawPill (g, catArea.removeFromLeft (pw).withSizeKeepingCentre (pw, 20), cat, row->categoryName.empty() ? t.colour (C::raised) : catColour,
                      row->categoryName.empty() ? t.colour (C::ink2) : t.colour (C::categoryInk), pf);
            g.setColour (t.colour (C::ink2));
            g.setFont (t.font (F::secondary));
            g.drawText (pitchOrTempo, in.removeFromLeft (w * 0.12f), juce::Justification::centredLeft, true);
            g.drawText (dur, in.removeFromLeft (w * 0.10f), juce::Justification::centredLeft, true);
            auto fav = in.removeFromRight (22);
            drawHeart (g, fav.withSizeKeepingCentre (14, 13), row->favourite, row->favourite ? t.colour (C::coral) : t.colour (C::ink3));
            drawStars (g, in.removeFromRight (90).withSizeKeepingCentre (82, 14), row->rating, t.colour (C::gold), t.colour (C::gold));
            break;
        }
    }
}

juce::String Browser::getTooltip()
{
    const int i = indexAt (getMouseXYRelative());
    const auto* r = i >= 0 ? model.row (i) : nullptr;
    if (! r) return {};
    juce::String tip = juce::String::fromUTF8 (r->filename.c_str()) + "\n" + juce::String::fromUTF8 (r->libraryName.c_str())
                     + (r->folder.empty() ? juce::String() : juce::String::fromUTF8 (" \xE2\x80\xBA ") + juce::String::fromUTF8 (r->folder.c_str()).replace ("/", juce::String::fromUTF8 (" \xE2\x80\xBA ")));
    if (! r->contentType.empty() && r->contentType != "unknown") tip << "\nType: " << juce::String (r->contentType).replace ("_", " ");
    return tip;
}

void Browser::mouseDown (const juce::MouseEvent& e)
{
    dragStarted = false;
    for (int i = 0; i < 5; ++i)
        if (viewButton (i).contains (e.position)) { model.setView ((View) i); scrollY = 0; updateFromModel(); return; }
    const int i = indexAt (e.getPosition());
    if (i >= 0 && e.mods.isPopupMenu()) { model.select (i, false); grabKeyboardFocus(); repaint(); showItemMenu (i); return; }
    if (i >= 0) { model.select (i, true); grabKeyboardFocus(); repaint(); }
}

void Browser::showItemMenu (int index)
{
    const auto* r = model.row (index);
    if (! r) return;
    const auto id = r->id;
    static const char* types[] = { "one_shot", "loop", "break", "multisample", "track", "dj_mix", "long_recording" };
    static const char* names[] = { "One-shot", "Loop", "Break", "Multisample", "Track (reference music)", "DJ mix", "Long recording" };
    juce::PopupMenu type;
    type.addItem (100, "Automatic (from name, folder, length and library purpose)");
    type.addSeparator();
    for (int k = 0; k < 7; ++k) type.addItem (101 + k, names[k], true, r->contentType == types[k]);
    juce::PopupMenu m;
    m.addSectionHeader (juce::String::fromUTF8 (r->filename.c_str()));
    m.addItem (1, "Reveal in Finder");
    m.addSubMenu ("Content Type", type);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [this, id] (int c)
    {
        if (c == 1)
        {
            // SV-R44: the file itself (through a Finder alias's target); when its target is away, the
            // alias or link it was found through; then the nearest folder that exists.
            juce::File f (juce::String::fromUTF8 (pathToUtf8 (model.samplePath (id).revealPath()).c_str()));
            while (! f.exists() && f.getParentDirectory() != f) f = f.getParentDirectory();
            f.revealToUser();
        }
        else if (c == 100) model.setUserContentType (id, std::nullopt);
        else if (c > 100 && c <= 107) model.setUserContentType (id, std::string (types[c - 101]));
        repaint();
    });
}

void Browser::mouseDrag (const juce::MouseEvent& e)
{
    // Drag original files into a DAW or Finder (read-only: the file itself is offered, never moved).
    if (dragStarted || e.getDistanceFromDragStart() < 6) return;
    const int i = indexAt (e.getMouseDownPosition());
    if (i < 0) return;
    if (auto* r = model.row (i))
    {
        // SV-R44: the file itself (a Finder alias's target, never a path through the alias); a file whose
        // alias or link target is away is not offered (that drive is not asked).
        const auto where = model.samplePath (r->id);
        const auto& path = where.path;
        std::error_code ec;
        if (where.access != library::FileAccess::targetUnavailable && where.access != library::FileAccess::targetBroken
            && std::filesystem::exists (path, ec))
        {
            dragStarted = true;
            juce::DragAndDropContainer::performExternalDragDropOfFiles ({ juce::String (pathToUtf8 (path)) }, false, this);
        }
    }
}

void Browser::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w)
{
    scrollBar.setCurrentRangeStart (scrollY - w.deltaY * 220.0);
    scrollY = scrollBar.getCurrentRangeStart();
    repaint();
}

bool Browser::keyPressed (const juce::KeyPress& k)
{
    const int cols = columns();
    const int i = model.selectedIndex();
    int next = i;
    if (k == juce::KeyPress::downKey) next = i + cols;
    else if (k == juce::KeyPress::upKey) next = i - cols;
    else if (k == juce::KeyPress::rightKey && cols > 1) next = i + 1;
    else if (k == juce::KeyPress::leftKey && cols > 1) next = i - 1;
    else if (k == juce::KeyPress::spaceKey) { model.togglePlay(); return true; }
    else if (k == juce::KeyPress::returnKey) { model.auditionSelected(); return true; }
    else return false;
    if (next >= 0 && next < model.resultCount()) { model.select (next, true); ensureSelectionVisible(); }
    return true;
}

// =============================================================================================== Rack
void Rack::paint (juce::Graphics& g)
{
    const auto& t = theme();
    g.fillAll (t.colour (C::panel));
    const float pad = t.size (S::rackPadding);
    auto area = getLocalBounds().toFloat().reduced (12, pad);
    // View > Waveform in Module Rack (proposed V-6, SV-R17): until the Phase 3 modules exist, the
    // overview may use the whole rack instead of leaving the module area empty.
    const bool wide = model.prefs.rackWaveform;
    auto ov = wide ? area : area.removeFromLeft (t.size (S::overviewWidth));
    g.setColour (t.colour (C::well));
    g.fillRoundedRectangle (ov, t.size (S::moduleRadius));
    auto in = ov.reduced (10, 8);
    const auto id = model.selectedId();
    const auto* row = model.row (model.selectedIndex());
    g.setColour (t.colour (C::ink));
    g.setFont (t.font (F::body, Weight::bold));
    g.drawText (row ? juce::String (row->filename) : juce::String ("Nothing selected"), in.removeFromTop (22), juce::Justification::centredLeft, true);
    auto foot = in.removeFromBottom (20);
    in.removeFromBottom (6);
    in.removeFromTop (6);
    const bool playingThis = id && model.playing();
    const float playhead = playingThis && model.lengthSeconds() > 0 ? (float) (model.positionSeconds() / model.lengthSeconds()) : -1.0f;
    {
        // SV-R32: the large display, one lane per channel, at device-pixel resolution; asked for ahead
        // of the browser rows.
        const auto levels = row ? model.waveform (*row, 10) : nullptr;
        juce::String note;
        if (row && ! levels)
        {
            const auto why = model.waveformFailure (*row);
            note = row->status == "missing" || ! row->libraryOnline || ! row->linkAvailable ? juce::String ("The file is not available")
                 : why.empty() ? juce::String ("Drawing the waveform") : juce::String ("No waveform: ") + juce::String (why);
        }
        drawWaveform (g, in, levels.get(), WaveDetail::large, t.colour (C::waveOverview), t.colour (C::waveOverviewMid), playhead, t.colour (C::amber),
                      note, t.colour (C::ink2));
    }
    if (row)
    {
        g.setColour (t.colour (C::ink2));
        g.setFont (t.font (F::secondary));
        g.drawText (wide ? "Original (never modified). Processing modules take this space in Phase 3." : "Original (never modified)", foot, juce::Justification::centredLeft);
        g.drawText (durationText (*row), foot, juce::Justification::centredRight);
    }
    if (wide) return;

    // Processing modules arrive with the editor (Phase 3); their place in the layout is kept.
    area.removeFromLeft (8);
    juce::Path box;
    box.addRoundedRectangle (area, t.size (S::moduleRadius));
    juce::Path dashed;
    const float dashes[] = { 5.0f, 4.0f };
    juce::PathStrokeType (1.0f).createDashedStroke (dashed, box, dashes, 2);
    g.setColour (t.colour (C::line));
    g.fillPath (dashed);
    g.setColour (t.colour (C::ink2));
    g.setFont (t.font (F::body));
    g.drawFittedText ("Processing modules (Region, Time, Filter, Pitch, sampler character) arrive with the sample editor in Phase 3.\n"
                      "Edits will be saved as recipes; your original files are never changed.",
                      area.reduced (40, 20).toNearestInt(), juce::Justification::centred, 4);
}

// ========================================================================================= AuditionBar
AuditionBar::AuditionBar (AppModel& m) : model (m)
{
    volume.setSliderStyle (juce::Slider::LinearHorizontal);
    volume.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    volume.setRange (0.0, 1.0);
    volume.setValue (model.getVolume(), juce::dontSendNotification);
    volume.onValueChange = [this] { model.setVolume ((float) volume.getValue()); };
    volume.setTooltip ("Audition volume");
    addAndMakeVisible (volume);
}

juce::Rectangle<float> AuditionBar::transportButton (int i) const
{
    const auto& t = theme();
    const float w = t.size (S::transportButtonWidth), h = t.size (S::transportButtonHeight);
    return { 14 + (float) i * (w + 6), ((float) getHeight() - h) / 2, w, h };
}

juce::Rectangle<float> AuditionBar::keyboardArea() const
{
    const auto& t = theme();
    const float x = 14 + t.size (S::transportWidth) + 14;
    const float w = (float) getWidth() - x - 14 - t.size (S::midiWidth) - 14;
    return { x, t.size (S::keyboardTop) + ((float) getHeight() - 108) / 2, w, t.size (S::keyboardHeight) };
}

juce::Rectangle<float> AuditionBar::midiArea() const
{
    const auto& t = theme();
    return { (float) getWidth() - 14 - t.size (S::midiWidth), 0, t.size (S::midiWidth), (float) getHeight() };
}

void AuditionBar::resized()
{
    auto m = midiArea();
    volume.setBounds (juce::Rectangle<float> (m.getX() + 62, m.getCentreY() + 26, m.getWidth() - 62, 18).toNearestInt());
}

void AuditionBar::paint (juce::Graphics& g)
{
    const auto& t = theme();
    g.fillAll (t.colour (C::panel));
    // Transport: play, stop, loop, tempo sync (Phase 3), position.
    const bool playing = model.playing();
    for (int i = 0; i < 4; ++i)
    {
        auto r = transportButton (i);
        const bool on = (i == 0 && playing) || (i == 2 && model.looping());
        g.setColour (on ? t.colour (C::sel) : t.colour (C::raised));
        g.fillRoundedRectangle (r, 7);
        const auto ink = i == 3 ? t.colour (C::ink3) : on ? t.colour (C::selInk) : t.colour (C::ink);
        g.setColour (ink);
        const auto c = r.getCentre();
        juce::Path p;
        if (i == 0) { p.addTriangle (c.x - 5, c.y - 7, c.x - 5, c.y + 7, c.x + 7, c.y); g.fillPath (p); }
        else if (i == 1) g.fillRect (juce::Rectangle<float> (11, 11).withCentre (c));
        else if (i == 2)
        {
            p.addCentredArc (c.x, c.y, 7, 7, 0, 0.6f, 5.6f, true);
            g.strokePath (p, juce::PathStrokeType (1.8f));
            juce::Path head; head.addTriangle (c.x - 1, c.y - 10, c.x + 4, c.y - 7, c.x - 1, c.y - 4);
            g.fillPath (head);
        }
        else
        {
            g.fillEllipse (c.x - 5, c.y + 1, 7, 5);
            g.fillRect (c.x + 1, c.y - 7, 1.6f, 10.0f);
        }
    }
    auto tm = transportButton (4).withWidth (t.size (S::transportWidth) - 4 * (t.size (S::transportButtonWidth) + 6));
    g.setColour (t.colour (C::well));
    g.fillRoundedRectangle (tm, 7);
    g.setColour (t.colour (C::ink));
    g.setFont (t.font (F::body));
    const auto* row = model.row (model.selectedIndex());
    const double len = playing ? model.lengthSeconds() : row && row->durationMs >= 0 ? (double) row->durationMs / 1000.0 : 0.0;
    g.drawText (juce::String (playing ? model.positionSeconds() : 0.0, 2) + " / " + juce::String (len, 2) + " s", tm, juce::Justification::centred);

    // Keyboard C (MIDI 36) to C (MIDI 96), as in the mockup.
    auto kb = keyboardArea();
    const int lo = 36, hi = 96;
    auto isBlack = [] (int n) { const int k = n % 12; return k == 1 || k == 3 || k == 6 || k == 8 || k == 10; };
    int whites = 0;
    for (int n = lo; n <= hi; ++n) if (! isBlack (n)) ++whites;
    const float ww = kb.getWidth() / (float) whites;
    const auto naming = model.c4IsMiddleC() ? NoteNaming::c4IsMiddleC : NoteNaming::c3IsMiddleC;
    const std::optional<int> root = row ? row->rootMidi : std::nullopt;
    std::map<int, juce::Rectangle<float>> whiteRects;
    float x = kb.getX();
    for (int n = lo; n <= hi; ++n)
    {
        if (isBlack (n)) continue;
        auto r = juce::Rectangle<float> (x, kb.getY(), ww, kb.getHeight());
        whiteRects[n] = r;
        g.setColour (model.noteHeld (n) ? t.colour (C::sel) : t.colour (C::keyWhite));
        g.fillRect (r.reduced (0.5f, 0));
        g.setColour (t.colour (C::keyWhiteBorder));
        g.drawRect (r, 1.0f);
        if (n % 12 == 0)
        {
            g.setColour (t.colour (C::keyLabel));
            g.setFont (t.font (F::label, Weight::semibold));
            g.drawText (juce::String (midiNoteName (n, naming)), r.withTrimmedBottom (3).withTrimmedLeft (3), juce::Justification::bottomLeft);
        }
        x += ww;
    }
    for (int n = lo; n <= hi; ++n)
    {
        if (! isBlack (n)) continue;
        const auto& left = whiteRects[n - 1];
        auto r = juce::Rectangle<float> (left.getRight() - ww * 0.32f, kb.getY(), ww * 0.64f, kb.getHeight() * 0.6f);
        g.setColour (model.noteHeld (n) ? t.colour (C::sel) : t.colour (C::keyBlack));
        g.fillRoundedRectangle (r, 2);
    }
    if (root && *root >= lo && *root <= hi)
    {
        juce::Rectangle<float> keyR = isBlack (*root) ? juce::Rectangle<float> (whiteRects[*root - 1].getRight() - ww * 0.32f, kb.getY(), ww * 0.64f, kb.getHeight() * 0.6f)
                                                       : whiteRects[*root];
        g.setColour (t.colour (C::amber));
        const float d = std::min (12.0f, keyR.getWidth() - 4);
        g.fillEllipse (keyR.getCentreX() - d / 2, keyR.getBottom() - d - (isBlack (*root) ? 4 : 22), d, d);
        g.setColour (t.colour (C::keyBlack));
        g.drawEllipse (keyR.getCentreX() - d / 2, keyR.getBottom() - d - (isBlack (*root) ? 4 : 22), d, d, 1.5f);
        g.setColour (t.colour (C::amber));
        g.setFont (t.font (F::secondary, Weight::semibold));
        g.drawText ("Root " + juce::String (midiNoteName (*root, naming)), juce::Rectangle<float> (keyR.getCentreX() - 80, kb.getY() - 24, 160, 20), juce::Justification::centred);
    }
    else if (row)
    {
        g.setColour (t.colour (C::ink3));
        g.setFont (t.font (F::secondary));
        g.drawText ("Keyboard and MIDI playback arrive in Phase 3", juce::Rectangle<float> (kb.getX(), kb.getY() - 24, kb.getWidth(), 20), juce::Justification::centred);
    }

    // MIDI in panel.
    auto m = midiArea();
    float y = m.getCentreY() - 44;
    g.setColour (t.colour (C::ink));
    g.setFont (t.font (F::secondary, Weight::bold));
    g.drawText ("MIDI in", juce::Rectangle<float> (m.getX(), y, m.getWidth(), 18), juce::Justification::centredLeft);
    y += 20;
    g.setColour (t.colour (C::ink2));
    g.setFont (t.font (F::secondary));
    const auto dev = model.midiDeviceName();
    g.drawText (dev.isNotEmpty() ? dev : juce::String ("No MIDI device"), juce::Rectangle<float> (m.getX(), y, m.getWidth(), 18), juce::Justification::centredLeft, true);
    y += 22;
    const auto act = model.midiActivity();
    for (int i = 0; i < 8; ++i)
    {
        g.setColour (act[(size_t) i] > 0.05f ? t.colour (C::sel) : t.colour (C::raised));
        g.fillRoundedRectangle (m.getX() + (float) i * 11, y, 8, 16, 2);
    }
    y += 24;
    g.setColour (t.colour (C::ink2));
    g.drawText ("Volume", juce::Rectangle<float> (m.getX(), y, 60, 18), juce::Justification::centredLeft);
}

void AuditionBar::mouseUp (const juce::MouseEvent& e)
{
    if (transportButton (0).contains (e.position)) model.togglePlay();
    else if (transportButton (1).contains (e.position)) model.stop();
    else if (transportButton (2).contains (e.position)) model.setLoop (! model.looping());
    repaint();
}

} // namespace sv::gui

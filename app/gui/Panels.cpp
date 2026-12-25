#include "Panels.h"
#include "MainComponent.h"
#include "StallMonitor.h"
#include "Widgets.h"
#include "sv/core/Util.h"
#include "sv/db/Database.h"
#include <algorithm>
#include <map>
#include <set>

#ifndef SV_PRODUCT_NAME
  #define SV_PRODUCT_NAME "SONIC-VAULT"
#endif

namespace sv::gui {

static bool candidateScopeHiding = false;   // A-Q9: candidate renders only
void setCandidateScopeHiding (bool on) { candidateScopeHiding = on; }
static bool scopeHidden (AppModel& model)
{
    return candidateScopeHiding && model.organisationSidebar() && model.source().kind == SourceKind::collection && model.queryText().isEmpty();
}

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
void TopBar::textEditorReturnKeyPressed (juce::TextEditor&) { model.setQueryText (search.getText()); model.noteRecentSearch (search.getText()); }

void TopBar::updateFromModel()
{
    const AppModel::ListScope here (model, ListId::library);     // the search field and the scope are the upper list's (D-61)
    // SV-R26: no database work here (it ran on every status tick). The review count is the model's,
    // counted when the data changes; the tabs are laid out again only when it changes.
    const juce::String status = model.statusText();
    const juce::String cpu = model.audioDevices() != nullptr ? "CPU " + juce::String ((int) std::lround (model.cpuPercent())) + " %" : juce::String();
    const auto review = model.reviewCount();
    const juce::String scope (model.scopeLabel());
    const juce::String midi = model.midiDeviceName();   // Stream D hook (SV-BETA-005): the MIDI input shown is live
    if (status == statusLine && cpu == cpuLine && review == reviewCount && scope == scopeText && midi == midiLine) return;
    const bool relayout = review != reviewCount || scope != scopeText || midi != midiLine;
    midiLine = midi;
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

void TopBar::removeFilter (const std::string& id)
{
    const AppModel::ListScope here (model, ListId::library);
    if (id == "offline") model.setOfflineHidden (false); else model.removeChip (id);
    resized(); repaint();
}

void TopBar::resized()
{
    const AppModel::ListScope here (model, ListId::library);
    const auto& t = theme();
    // SV-R43: the scope selector sits immediately left of the search box.
    const float scopeLeft = tabArea (3).getRight() + t.size (S::topBarGap);
    const juce::String scopeText (model.scopeLabel());
    scopeBox = juce::Rectangle<float> (scopeLeft, ((float) getHeight() - t.size (S::searchHeight)) / 2, scopeWidth (scopeText), t.size (S::searchHeight)).toNearestInt();
    if (scopeHidden (model)) scopeBox.setWidth (0);   // A-Q9 candidate
    const float left = scopeBox.getWidth() > 0 ? (float) scopeBox.getRight() + 6 : scopeLeft;
    // Right-hand status block width.
    const auto mf = t.font (F::secondary);
    const auto midi = model.midiDeviceName();
    float metaW = textWidth (mf, statusLine) + 4 + (cpuLine.isEmpty() ? 0 : textWidth (mf, cpuLine) + 14)
                + (midi.isEmpty() ? textWidth (mf, "No MIDI device") : 16 + textWidth (mf, midi)) + 14;
    metaW = juce::jlimit (180.0f, 560.0f, metaW);
    const float right = (float) getWidth() - t.size (S::topBarPadding) - metaW - t.size (S::topBarGap);
    searchBox = juce::Rectangle<float> (left, ((float) getHeight() - t.size (S::searchHeight)) / 2, std::max (200.0f, right - left), t.size (S::searchHeight)).toNearestInt();
    // SV-BETA-013: how the text is read, at the right end of the field.
    const int modeW = (int) std::ceil (textWidth (t.font (F::secondary, Weight::semibold), model.searchMode() == search::TypedMode::smart ? "Smart" : "Text")) + 26;
    modeBox = searchBox.withLeft (searchBox.getRight() - modeW - 4).reduced (0, 4);
    // Text first, chips after it (as in the mockup).
    const float textW = search.getText().isEmpty() ? (float) (searchBox.getWidth() - 44 - modeW)
                                                   : std::min ((float) searchBox.getWidth() * 0.55f, textWidth (t.font (F::body), search.getText()) + 18);
    search.setBounds (searchBox.getX() + 36, searchBox.getY() + 1, (int) textW, searchBox.getHeight() - 2);
}

void TopBar::paint (juce::Graphics& g)
{
    StallScope drawing ("draw the top bar");
    const AppModel::ListScope here (model, ListId::library);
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
        if (i == shownTab())
        {
            g.setColour (t.colour (C::raised));
            g.fillRoundedRectangle (r, t.size (S::tabRadius));
            g.setColour (t.colour (C::sel));
            g.fillRect (r.getX() + 2, r.getBottom() - 3, r.getWidth() - 4, 3.0f);
        }
        g.setColour (i == shownTab() ? t.colour (C::ink) : t.colour (C::ink2));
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
    if (scopeBox.getWidth() > 0)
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
    chipBoxes.clear();
    // SV-BETA-013: every filter has its own remove mark; "Offline hidden" is one of them.
    auto chips = model.chips();
    if (model.offlineHidden()) chips.push_back ({ "offline", "Offline hidden", "offline" });
    // Every filter in force can be seen and removed: those that do not fit are behind a "+N" at the end.
    const float chipsEnd = (float) modeBox.getX() - 6;
    float needed = 0;
    for (auto& chip : chips) needed += pillWidth (juce::String::fromUTF8 (chip.label.c_str()), cf, 9) + 14 + 8;
    const float moreW = x + needed - 8 > chipsEnd ? 44.0f : 0.0f;
    hiddenChips.clear();
    for (auto& chip : chips)
    {
        const auto label = juce::String::fromUTF8 (chip.label.c_str());
        const float w = pillWidth (label, cf, 9) + 14;
        if (! hiddenChips.empty() || x + w > chipsEnd - moreW) { hiddenChips.push_back (chip); continue; }
        const bool tempo = chip.kind != "category";
        const auto ink = tempo ? t.colour (C::chipTempoInk) : t.colour (C::chipCategoryInk);
        const auto box = juce::Rectangle<float> (x, cy - t.size (S::chipHeight) / 2, w, t.size (S::chipHeight));
        drawPill (g, box, {}, tempo ? t.colour (C::chipTempoBg) : t.colour (C::chipCategoryBg), ink, cf);
        g.setColour (ink);
        g.setFont (cf);
        g.drawText (label, box.withTrimmedLeft (9).withTrimmedRight (18), juce::Justification::centredLeft);
        const auto cross = juce::Rectangle<float> (box.getRight() - 18, cy - 4, 8, 8);
        g.drawLine ({ cross.getTopLeft(), cross.getBottomRight() }, 1.6f);
        g.drawLine ({ cross.getTopRight(), cross.getBottomLeft() }, 1.6f);
        chipBoxes.push_back ({ chip.id, box });
        x += w + 8;
    }
    if (! hiddenChips.empty())
    {
        const auto box = juce::Rectangle<float> (chipsEnd - 38, cy - t.size (S::chipHeight) / 2, 38, t.size (S::chipHeight));
        drawPill (g, box, "+" + juce::String ((int) hiddenChips.size()), t.colour (C::chipTempoBg), t.colour (C::chipTempoInk), cf);
        chipBoxes.push_back ({ "more", box });
    }
    {
        const auto r = modeBox.toFloat();
        const bool smart = model.searchMode() == search::TypedMode::smart;
        g.setColour (t.colour (C::line));
        g.fillRect (r.getX() - 2, r.getY() + 4, 1.0f, r.getHeight() - 8);
        g.setColour (t.colour (smart ? C::ink2 : C::ink));
        g.setFont (t.font (F::secondary, Weight::semibold));
        g.drawText (smart ? "Smart" : "Text", r.withTrimmedLeft (6), juce::Justification::centredLeft);
        juce::Path chev;
        chev.startNewSubPath (r.getRight() - 14, cy - 2); chev.lineTo (r.getRight() - 10, cy + 2); chev.lineTo (r.getRight() - 6, cy - 2);
        g.strokePath (chev, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // Status: MIDI device, CPU, analysis.
    const auto mf = t.font (F::secondary);
    g.setFont (mf);
    float rx = sb.getRight() + t.size (S::topBarGap);
    const auto midi = model.midiDeviceName();
    // SV-ENG-011: a message comes before the two idle notes. When it would be cut, "CPU" goes first, then "No MIDI device"
    // (never the name of a connected one). What still does not fit is shown whole when the pointer rests on it.
    const float room = (float) getWidth() - rx - pad, need = textWidth (mf, statusLine) + 2;
    const float midiW = midi.isNotEmpty() ? 16 + textWidth (mf, midi) + 14 : textWidth (mf, "No MIDI device") + 14;
    const float cpuW = cpuLine.isEmpty() ? 0 : textWidth (mf, cpuLine) + 14;
    const bool showCpu = cpuLine.isNotEmpty() && midiW + cpuW + need <= room;
    const bool showMidi = midi.isNotEmpty() || midiW + need <= room;
    if (midi.isNotEmpty())
    {
        g.setColour (t.colour (C::sel));
        g.fillEllipse (rx, cy - 5, 10, 10);
        rx += 16;
    }
    g.setColour (t.colour (C::ink2));
    const juce::String m = midi.isNotEmpty() ? midi : juce::String ("No MIDI device");
    if (showMidi)
    {
        g.drawText (m, juce::Rectangle<float> (rx, 0, textWidth (mf, m) + 2, (float) getHeight()), juce::Justification::centredLeft);
        rx += textWidth (mf, m) + 14;
    }
    if (showCpu)
    {
        g.drawText (cpuLine, juce::Rectangle<float> (rx, 0, textWidth (mf, cpuLine) + 2, (float) getHeight()), juce::Justification::centredLeft);
        rx += textWidth (mf, cpuLine) + 14;
    }
    statusArea = { rx, 0, (float) getWidth() - rx - pad, (float) getHeight() };
    statusCut = need > statusArea.getWidth();
    g.drawText (statusLine, statusArea, juce::Justification::centredLeft, true);
}

juce::String TopBar::getTooltip() { return statusCut && statusArea.contains (getMouseXYRelative().toFloat()) ? statusLine : juce::String(); }

/** SV-BETA-013: how the search text is read, and whether files on a drive that is away are listed. */
void TopBar::showModeMenu()
{
    const AppModel::ListScope here (model, ListId::library);
    juce::PopupMenu m;
    const bool smart = model.searchMode() == search::TypedMode::smart;
    m.addItem (1, "Smart: categories, tempo and notes become filters", true, smart);
    m.addItem (2, "Text: search for the words as typed", true, ! smart);
    m.addSeparator();
    m.addItem (3, "Hide files that are offline", true, model.offlineHidden());
    juce::Component::SafePointer<TopBar> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (modeBox)), [safe] (int r)
    {
        if (! safe || r <= 0) return;
        const AppModel::ListScope here (safe->model, ListId::library);
        if (r == 3) safe->model.setOfflineHidden (! safe->model.offlineHidden());
        else safe->model.setSearchMode (r == 1 ? search::TypedMode::smart : search::TypedMode::text);
        safe->resized();
        safe->repaint();
    });
}

void TopBar::showScopeMenu()
{
    const AppModel::ListScope here (model, ListId::library);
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
    const AppModel::ListScope here (model, ListId::library);
    if (scopeBox.contains (e.getPosition())) { showScopeMenu(); return; }
    for (int i = 0; i < 4; ++i)
        if (tabArea (i).contains (e.position))
        {
            if (i == shownTab() && i != activeTab) return;   // screen 07: the highlighted Collections tab already shows this collection
            activeTab = i; if (onTab) onTab (i); repaint(); return;
        }
    // Screen 06: the magnifier at the left of the search field opens the saved searches.
    if (model.organisationSidebar() && searchBox.contains (e.getPosition()) && e.position.x < (float) searchBox.getX() + 36)
    {
        juce::Component* owner = getParentComponent();
        if (owner != nullptr) SavedSearchPanel::show (*owner, model, owner->getLocalArea (this, searchBox));
        return;
    }
    if (modeBox.contains (e.getPosition())) { showModeMenu(); return; }
    for (const auto& [id, area] : chipBoxes)
        if (area.contains (e.position))
        {
            if (id == "more")
            {
                juce::PopupMenu m;
                m.addSectionHeader ("Remove a filter");
                for (int k = 0; k < (int) hiddenChips.size(); ++k) m.addItem (k + 1, juce::String::fromUTF8 (hiddenChips[(size_t) k].label.c_str()));
                juce::Component::SafePointer<TopBar> safe (this);
                m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (area.toNearestInt())), [safe, list = hiddenChips] (int r)
                {
                    if (! safe || r <= 0) return;
                    safe->removeFilter (list[(size_t) (r - 1)].id);
                });
                return;
            }
            removeFilter (std::string (id)); return;
        }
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
        if (button (i).contains (e.position)) { if (onSelect) onSelect (i); repaint(); }   // the highlight follows what is browsed (MainComponent::syncChromeToSource)
}

// ============================================================================================ Sidebar
Sidebar::Sidebar (AppModel& m) : model (m)
{
    setWantsKeyboardFocus (true);
    libraryDrop.onResultsChanged = [this] { placeLibraryDrop(); repaint(); };
    addAndMakeVisible (libraryDrop);
}

juce::Rectangle<int> Sidebar::libraryDropArea() const
{
    if (! model.organisationSidebar()) return {};
    float y = organisationTop();
    for (const auto& it : const_cast<AppModel&> (model).tree())
    {
        if (headingHeight() > 0) { y = (float) headingHeight(); break; }          // the heading stands still
        y += (float) rowHeight (it);
        if (it.kind == TreeItem::Kind::heading && it.id == -1) break;
    }
    // Never less than what the outline and the results need: with many groups above it, Libraries can be out of view, and
    // a drop's results would be too.
    return getLocalBounds().withTop (juce::jlimit (headingHeight(), std::max (headingHeight(), getHeight() - 260), juce::roundToInt (y)));
}

void Sidebar::placeLibraryDrop() { if (const auto r = libraryDropArea(); r != libraryDrop.getBounds()) libraryDrop.setBounds (r); }

int Sidebar::rowHeight (const TreeItem& t) const
{
    const auto& th = theme();
    if (model.organisationSidebar() && t.kind == TreeItem::Kind::heading)
        return t.subgroup ? th.px (S::treeRowHeight) : th.px (S::treeRowHeight) + 2 + 6;   // screen 01: 30 px headings, 6 px above
    return t.kind == TreeItem::Kind::heading ? th.px (S::treeHeadingHeight) + 6 : th.px (S::treeRowHeight);
}

void Sidebar::paint (juce::Graphics& g)
{
    StallScope drawing ("draw the sidebar");
    if (libraryDrop.getBounds() != libraryDropArea())          // the rows above it changed
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<Sidebar> (this)] { if (safe != nullptr) safe->placeLibraryDrop(); });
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
    if (model.organisationSidebar() && draggingNode)
    {
        // Screen 04: the drop. One undo step (a copy too: the duplicate and its move in one batch, D-51).
        const auto plan = planNodeDrop (pressedNode, e.position, e.mods.isAltDown());
        const auto node = pressedNode;
        endDragPreview();
        dropNode (model, node, plan, e.mods.isAltDown());
        pressedNode = 0;
        return;
    }
    pressedNode = 0;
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
float Sidebar::organisationTop() const { return (headingHeight() > 0 ? (float) headingHeight() + 4.0f : theme().size (S::treeTop) - 2.0f) - scroll; }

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
        if (drag.mode != DragView::Mode::none && drag.target == it.id && it.id > 0 && (drag.mode == DragView::Mode::into || drag.mode == DragView::Mode::deny))
        {
            // Screen 04: the drop target fills teal with an outline; a refusal is coral.
            const bool deny = drag.mode == DragView::Mode::deny;
            g.setColour (t.colour (deny ? C::denyFill : C::dropFill));
            g.fillRoundedRectangle (r.reduced (1.0f), 6.0f);
            g.setColour (t.colour (deny ? C::coral : C::sel));
            g.drawRoundedRectangle (r.reduced (2.0f), 6.0f, 2.0f);
        }
        if (contextNode != 0 && it.id == contextNode && it.kind != TreeItem::Kind::folder && it.kind != TreeItem::Kind::library)
        {
            // Screen 02: the row whose menu is open has a 2 px focus ring.
            g.setColour (t.colour (C::focus));
            g.drawRoundedRectangle (r.reduced (1.0f), 6.0f, 2.0f);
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
                g.drawImage (image, iconArea, juce::RectanglePlacement::centred);   // its proportions are kept (D-59)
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
        if (drag.dragged != 0 && it.id == drag.dragged && drag.mode != DragView::Mode::none && it.kind != TreeItem::Kind::folder && it.kind != TreeItem::Kind::library)
        {
            // The dragged row fades in place (opacity 0.4).
            g.setColour (t.colour (C::panel).withAlpha (0.6f));
            g.fillRect (r);
        }
        y += h;
    }
    if (drag.mode == DragView::Mode::insert && drag.insertY > 0)
    {
        // A teal line with a ring: where the row will land; its indent shows the level.
        g.setColour (t.colour (C::sel));
        g.fillRoundedRectangle (drag.insertX, drag.insertY - 1.5f, w - 8 - drag.insertX, 3.0f, 1.5f);
        const auto ring = juce::Rectangle<float> (drag.insertX - 5, drag.insertY - 5, 9, 9);
        g.setColour (t.colour (C::panel));
        g.fillEllipse (ring);
        g.setColour (t.colour (C::sel));
        g.drawEllipse (ring.reduced (1), 2);
    }
    if (const int hh = headingHeight(); hh > 0)
    {
        // Drawn last: the rows scroll under it. The same heading as Groups has.
        const auto head = getLocalBounds().removeFromTop (hh).toFloat();
        g.setColour (t.colour (C::panel));
        g.fillRect (head);
        g.setColour (t.colour (C::ink));
        g.setFont (t.font (F::heading, Weight::semibold));
        g.drawText ("Libraries", head.withTrimmedLeft (14).withTrimmedRight (67), juce::Justification::centredLeft, true);
        if (hoverButton > 0) { g.setColour (t.colour (C::raised)); g.fillRoundedRectangle ((hoverButton == 1 ? addButton() : moreButton()).toFloat(), 6); }
        t.drawIcon (g, "ui.plus", addButton().toFloat().withSizeKeepingCentre (18, 18), t.colour (C::ink2));
        g.setColour (t.colour (C::ink2));
        for (int i = -1; i <= 1; ++i) g.fillEllipse (juce::Rectangle<float> (3.4f, 3.4f).withCentre ({ (float) moreButton().getCentreX() + (float) i * 6.0f, (float) moreButton().getCentreY() }));
        g.setColour (t.colour (C::line));
        g.fillRect (head.withTop (head.getBottom() - 1));
    }
}

juce::PopupMenu Sidebar::librariesMenu()
{
    juce::PopupMenu m;
    juce::Component::SafePointer<Sidebar> safe (this);
    const auto all = model.libraries();
    if (onAddLibrary) { m.addItem (juce::String::fromUTF8 ("Add Library Folder\xE2\x80\xA6"), [safe] { if (safe != nullptr && safe->onAddLibrary) safe->onAddLibrary(); }); m.addSeparator(); }
    auto fold = [safe] (bool closed)
    {
        if (safe == nullptr) return;
        for (const auto& l : safe->model.libraries()) (void) safe->model.organisation().setLibraryCollapsed (l.id, closed);      // not an undo step (D-39)
        safe->model.rebuildTree();
        safe->scroll = 0;
        safe->repaint();
    };
    m.addItem ("Open all libraries", ! all.empty(), false, [fold] { fold (false); });
    m.addItem ("Close all libraries", ! all.empty(), false, [fold] { fold (true); });
    return m;
}

void Sidebar::organisationClick (const juce::MouseEvent& e)
{
    if (e.y < headingHeight())
    {
        if (addButton().contains (e.getPosition()) && onAddLibrary) onAddLibrary();
        else if (moreButton().contains (e.getPosition()) || e.mods.isPopupMenu())
            librariesMenu().showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (moreButton())));
        return;
    }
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
            else if (it.id > 0 && it.kind != TreeItem::Kind::folder) showNodeMenu (it.id, overlayOwner() != nullptr ? overlayOwner()->getLocalPoint (this, e.position.toInt()) : e.position.toInt());
            else if (it.kind == TreeItem::Kind::folder && onExportLibraryFolder && overlayOwner() != nullptr)   // Stream F hook (D-51): a library's folder
            {
                OrgMenu::Item ex;
                ex.icon = "ui.pack-project";
                ex.text = juce::String::fromUTF8 ("Export\xE2\x80\xA6");
                ex.action = [this, lib = it.libraryId, rel = it.relPath, name = it.label] { onExportLibraryFolder (lib, rel, name); };
                OrgMenu::show (*overlayOwner(), { ex }, overlayOwner()->getLocalPoint (this, e.position.toInt()), 220);
            }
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
        if (it.id == newRootRowId) { showAddRootMenu(); return; }
        if (it.id == recentlyDeletedRowId)
        {
            // Stream B (D-51; doc 10 §2): the list of deleted virtual samples, with Put Back and Delete Now.
            if (auto* owner = overlayOwner()) RecentlyDeletedDialog::show (*owner, model);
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

std::optional<std::int64_t> Sidebar::createAtRoot (virt::NodeKind kind)
{
    const auto created = model.createNode (std::nullopt, kind);
    repaint();
    if (! created) return created;
    if (kind != virt::NodeKind::group)
    {
        Source s;
        s.kind = SourceKind::collection;
        s.nodeId = *created;
        if (auto info = model.organisation().node (virt::NodeId { *created })) s.label = info->name;
        model.setSource (s);
    }
    if (const auto r = rowBounds (*created); ! r.isEmpty())
    {
        if (r.getBottom() > getHeight()) scroll += (float) (r.getBottom() - getHeight() + 8);   // made from the File menu: brought into view
        else if (r.getY() < 0) scroll = std::max (0.0f, scroll + (float) r.getY());
    }
    startRename (*created);          // "New group": its name is asked for where it is
    return created;
}

juce::PopupMenu Sidebar::addRootMenu()
{
    juce::PopupMenu m;
    m.addSectionHeader ("New at the top level");
    m.addItem ("Group", [this] { createAtRoot (virt::NodeKind::group); });
    m.addItem ("Collection", model.organisation().capabilities().collectionKind, false, [this] { createAtRoot (virt::NodeKind::collection); });
    m.addItem ("Folder", [this] { createAtRoot (virt::NodeKind::folder); });
    m.addItem ("Song project", [this] { createAtRoot (virt::NodeKind::songProject); });
    m.addItem ("Sample pack project", [this] { createAtRoot (virt::NodeKind::packProject); });
    m.addItem (juce::String::fromUTF8 ("Smart folder\xE2\x80\xA6"), [this] { openSmartFolderEditor (SmartFolderEditor::forNew (model, std::nullopt)); });
    return m;
}

void Sidebar::showAddRootMenu() { addRootMenu().showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition()); }

// ---- screen 02: the context menu of an organisation row ---------------------------------------------------
juce::Component* Sidebar::overlayOwner()
{
    juce::Component* owner = findParentComponentOfClass<MainComponent>();
    return owner != nullptr ? owner : getTopLevelComponent();
}

juce::Rectangle<int> Sidebar::rowBounds (std::int64_t node) const
{
    const auto& items = const_cast<AppModel&> (model).tree();
    float y = organisationTop();
    for (auto& it : items)
    {
        const float h = (float) rowHeight (it);
        if (it.id == node && it.kind != TreeItem::Kind::folder && it.kind != TreeItem::Kind::library && it.kind != TreeItem::Kind::all)
            return juce::Rectangle<float> (0, (it.kind == TreeItem::Kind::heading && ! it.subgroup) ? y + 6 : y, (float) getWidth(), (it.kind == TreeItem::Kind::heading && ! it.subgroup) ? h - 6 : h).toNearestInt();
        y += h;
    }
    return {};
}

OrgMenu* Sidebar::showNodeMenu (std::int64_t node, std::optional<juce::Point<int>> at)
{
    auto* owner = overlayOwner();
    auto info = model.organisation().node (virt::NodeId { node });
    if (owner == nullptr || ! info) return nullptr;
    juce::Component::SafePointer<Sidebar> safe (this);
    NodeView v;
    v.owner = [safe] { return safe != nullptr ? safe->overlayOwner() : nullptr; };
    v.rename = [safe] (std::int64_t n) { if (safe != nullptr) safe->startRename (n); };
    v.colourIcon = [safe] (std::int64_t n) { if (safe != nullptr) safe->showColourIcon (n); };
    v.smartFolder = [safe] (SmartFolderEditor::Setup s) { if (safe != nullptr) safe->openSmartFolderEditor (std::move (s)); };
    v.repaint = [safe] { if (safe != nullptr) safe->repaint(); };
    if (onExportNode) v.exportNode = [safe] (std::int64_t n, std::string name) { if (safe != nullptr && safe->onExportNode) safe->onExportNode (n, name); };
    auto items = nodeMenuItems (model, node, v);
    contextNode = node;
    repaint();
    const auto row = rowBounds (node);
    const auto where = at ? *at : owner->getLocalPoint (this, juce::Point<int> (getWidth() - 56, row.getBottom() + 1));
    auto* menu = OrgMenu::show (*owner, std::move (items), where);
    juce::Component::SafePointer<Sidebar> self (this);
    menu->onDismiss = [self] { if (self != nullptr) { self->contextNode = 0; self->repaint(); } };
    return menu;
}

ColourIconPopover* Sidebar::showColourIcon (std::int64_t node)
{
    auto* owner = overlayOwner();
    if (owner == nullptr) return nullptr;
    contextNode = node;
    repaint();
    const auto row = owner->getLocalArea (this, rowBounds (node));
    return ColourIconPopover::show (*owner, model, node, row);
}

void Sidebar::startRename (std::int64_t node)
{
    finishRename (false);
    auto info = model.organisation().node (virt::NodeId { node });
    const auto row = rowBounds (node);
    if (! info || row.isEmpty()) return;
    renaming = node;
    renameEditor = std::make_unique<juce::TextEditor>();
    auto& e = *renameEditor;
    const auto& t = theme();
    e.setFont (t.fontPx (15));
    e.setColour (juce::TextEditor::backgroundColourId, t.colour (C::well));
    e.setColour (juce::TextEditor::outlineColourId, t.colour (C::focus));
    e.setColour (juce::TextEditor::focusedOutlineColourId, t.colour (C::focus));
    e.setColour (juce::TextEditor::textColourId, t.colour (C::ink));
    e.setColour (juce::TextEditor::highlightColourId, t.colour (C::sel).withAlpha (0.4f));
    e.setIndents (6, 0);
    e.setJustification (juce::Justification::centredLeft);
    e.setText (juce::String::fromUTF8 (info->name.c_str()), false);
    e.onReturnKey = [this] { finishRename (true); };
    e.onEscapeKey = [this] { finishRename (false); };
    e.onFocusLost = [this] { finishRename (true); };
    int depth = 0;
    for (auto& it : model.tree()) if (it.id == node) depth = it.depth;
    const int x = (int) (6.0f + 18.0f * (float) depth + 14 + 7 + 18 + 4);
    e.setBounds (x, row.getY() + 2, getWidth() - x - 8, row.getHeight() - 4);
    addAndMakeVisible (e);
    e.grabKeyboardFocus();
    e.selectAll();
}

void Sidebar::finishRename (bool commit)
{
    if (! renameEditor || renaming == 0) return;
    const auto node = renaming;
    const auto text = trim (renameEditor->getText().toStdString());
    renaming = 0;
    auto editor = std::move (renameEditor);         // removed after this call returns, never inside its own callback
    editor->setVisible (false);
    juce::MessageManager::callAsync ([e = std::shared_ptr<juce::TextEditor> (editor.release())] {});
    if (commit && ! text.empty())
        if (auto info = model.organisation().node (virt::NodeId { node }); info && info->name != text)
            model.organise ("Could not rename it", [&] { return model.organisation().rename (virt::NodeId { node }, text); });
    repaint();
}

void Sidebar::openSmartFolderEditor (SmartFolderEditor::Setup setup)
{
    if (auto* owner = overlayOwner()) SmartFolderEditor::show (*owner, model, std::move (setup));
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
        if (e.position.y >= y && e.position.y < y + h && (headingHeight() == 0 || e.y >= headingHeight())) { row = i; break; }
        y += h;
    }
    const int button = headingHeight() == 0 ? 0 : addButton().contains (e.getPosition()) ? 1 : moreButton().contains (e.getPosition()) ? 2 : 0;
    if (row != hoverRow || button != hoverButton) { hoverRow = row; hoverButton = button; repaint(); }
}

void Sidebar::mouseExit (const juce::MouseEvent&)
{
    if (hoverRow != -1 || hoverButton != 0) { hoverRow = -1; hoverButton = 0; repaint(); }
}

void Sidebar::setHoverLabel (const std::string& label)
{
    const auto& items = model.tree();
    hoverRow = -1;
    for (int i = 0; i < (int) items.size(); ++i)
        if (items[(size_t) i].label == label) { hoverRow = i; break; }
    repaint();
}

// ---- screen 04: drag and drop ------------------------------------------------------------------------------
Sidebar::~Sidebar()
{
    stopTimer();
    if (overlay != nullptr)
        if (auto* p = overlay->getParentComponent()) p->removeChildComponent (overlay.get());
}

std::optional<NodeRow> Sidebar::nodeRowAt (float py, bool wholeRow) const
{
    if (headingHeight() > 0 && py < (float) headingHeight()) return std::nullopt;
    float y = organisationTop();
    for (const auto& it : const_cast<AppModel&> (model).tree())
    {
        const float h = (float) rowHeight (it);
        const bool heading = it.kind == TreeItem::Kind::heading && ! it.subgroup;
        const float gap = heading && ! wholeRow ? 6.0f : 0.0f;          // the space above a heading belongs to no row
        if (py >= y + gap && py < y + h)
        {
            NodeRow r;
            r.id = it.id;
            r.node = it.kind != TreeItem::Kind::folder && it.kind != TreeItem::Kind::library && it.kind != TreeItem::Kind::all;
            r.heading = heading; r.collapsed = it.collapsed; r.hasChildren = it.hasChildren;
            r.top = y + gap; r.height = h - gap;
            r.lineX = 6.0f + 18.0f * (float) it.depth + (heading ? 8.0f : 0.0f);
            return r;
        }
        y += h;
    }
    return std::nullopt;
}

DropPlan Sidebar::planNodeDrop (std::int64_t dragged, juce::Point<float> p, bool copy)
{
    const auto row = nodeRowAt (p.y, false);
    return row ? planNodeOn (model, dragged, *row, p.y, copy) : DropPlan();
}

DropPlan Sidebar::planSampleDrop (const std::vector<std::int64_t>& samples, juce::Point<float> p)
{
    const auto row = nodeRowAt (p.y, true);
    return row ? planSamplesOn (model, samples, *row) : DropPlan();
}

DropPlan Sidebar::planVirtualDrop (const juce::var& tile, juce::Point<float> p)
{
    if (! model.organisationSidebar()) return {};
    const auto row = nodeRowAt (p.y, true);
    return row ? planTileOn (model, tile, *row) : DropPlan();
}

void Sidebar::showDrag (const DropPlan& plan, juce::Point<float> at, const juce::String& chip, const std::string& icon, juce::Colour colour, int badge)
{
    auto* owner = overlayOwner();
    if (owner == nullptr) return;
    if (overlay == nullptr) overlay = std::make_unique<DragOverlay>();
    if (overlay->getParentComponent() != owner) { owner->addAndMakeVisible (*overlay); }
    overlay->setBounds (owner->getLocalBounds());
    overlay->toFront (false);
    drag.mode = plan.mode == DragView::Mode::none ? DragView::Mode::insert : plan.mode;
    if (plan.mode == DragView::Mode::none) drag.mode = DragView::Mode::none;
    drag.target = plan.target;
    drag.insertY = plan.lineY;
    drag.insertX = plan.lineX;
    drag.pointer = owner->getLocalPoint (this, at);
    drag.chip = chip; drag.chipIcon = icon; drag.chipColour = colour; drag.badge = badge;
    drag.tipTitle = plan.mode == DragView::Mode::insert ? juce::String() : plan.title;
    drag.tipText = plan.hint;
    auto view = drag;
    if (view.mode == DragView::Mode::none) view.mode = DragView::Mode::insert;   // the chip still follows the pointer
    overlay->setView (view);
    // Waiting on a closed folder opens it (0.8 s).
    if (plan.mode == DragView::Mode::into && plan.target != hoverOpenNode) { hoverOpenNode = plan.target; startTimer (800); }
    else if (plan.mode != DragView::Mode::into) { hoverOpenNode = 0; stopTimer(); }
    repaint();
}

void Sidebar::timerCallback()
{
    stopTimer();
    if (hoverOpenNode == 0) return;
    for (auto& it : model.tree())
        if (it.id == hoverOpenNode && it.collapsed && it.hasChildren && it.kind != TreeItem::Kind::folder && it.kind != TreeItem::Kind::library)
        {
            (void) model.organisation().setCollapsed (virt::NodeId { hoverOpenNode }, false);   // outside the undo history (D-39)
            model.rebuildTree();
            repaint();
        }
}

void Sidebar::endDragPreview()
{
    drag = {};
    draggingNode = false;
    hoverOpenNode = 0;
    stopTimer();
    if (overlay != nullptr) { overlay->setView ({}); if (auto* p = overlay->getParentComponent()) p->removeChildComponent (overlay.get()); }
    repaint();
}

void Sidebar::mouseDown (const juce::MouseEvent& e)
{
    pressedNode = 0;
    if (! model.organisationSidebar() || e.mods.isPopupMenu()) return;
    float y = organisationTop();
    for (auto& it : model.tree())
    {
        const float h = (float) rowHeight (it);
        if (e.position.y >= y && e.position.y < y + h)
        {
            if (it.id > 0 && it.kind != TreeItem::Kind::folder && it.kind != TreeItem::Kind::library && it.kind != TreeItem::Kind::all)
            {
                pressedNode = it.id;
                // D-51 (screen 02's ↩ for Rename): the pressed organisation row takes the keyboard focus, as in the
                // Finder; keys the sidebar does not use still reach the browser through MainComponent.
                grabKeyboardFocus();
            }
            break;
        }
        y += h;
    }
}

void Sidebar::mouseDrag (const juce::MouseEvent& e)
{
    if (pressedNode == 0 || (! draggingNode && e.getDistanceFromDragStart() < 6)) return;
    if (! draggingNode) { draggingNode = true; drag.dragged = pressedNode; grabKeyboardFocus(); }
    previewNodeDrag (pressedNode, e.position, e.mods.isAltDown());
}

void Sidebar::previewNodeDrag (std::int64_t node, juce::Point<float> at, bool copy)
{
    drag.dragged = node;
    const auto plan = planNodeDrop (node, at, copy);
    juce::String chip; std::string icon = "ui.folder"; juce::Colour colour = theme().colour (C::ink2);
    for (auto& it : model.tree())
        if (it.id == node && it.kind != TreeItem::Kind::folder && it.kind != TreeItem::Kind::library)
        {
            chip = juce::String::fromUTF8 (it.label.c_str());
            if (! it.iconKey.empty()) icon = it.iconKey;
            if (it.colour) colour = *it.colour;
        }
    showDrag (plan, at, chip, icon, colour, 0);
}

void Sidebar::previewSampleDrag (const std::vector<std::int64_t>& samples, const juce::String& firstName, juce::Point<float> at)
{
    drag.dragged = 0;
    const auto plan = planSampleDrop (samples, at);
    showDrag (plan, at, firstName, "category.loop", theme().colour (C::sel), (int) samples.size());
}

bool Sidebar::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::escapeKey && draggingNode) { endDragPreview(); pressedNode = 0; return true; }   // Esc cancels a drag
    return false;
}

bool Sidebar::isInterestedInFileDrag (const juce::StringArray& files) { return libraryDrop.wants (files) || model.organisationSidebar(); }

void Sidebar::fileDragMove (const juce::StringArray& files, int x, int y)
{
    if (libraryDrop.wants (files)) { libraryDrop.dragOver (files); return; }
    if (fileDragSamples.empty() || drag.mode == DragView::Mode::none)
    {
        fileDragSamples.clear();
        for (auto& f : files) if (auto id = model.sampleIdForPath (f.toStdString())) fileDragSamples.push_back (*id);
    }
    const auto first = files.isEmpty() ? juce::String() : juce::File (files[0]).getFileNameWithoutExtension();
    previewSampleDrag (fileDragSamples, first, { (float) x, (float) y });
}

void Sidebar::fileDragExit (const juce::StringArray&) { libraryDrop.dragEnded(); fileDragSamples.clear(); endDragPreview(); }

void Sidebar::filesDropped (const juce::StringArray& files, int x, int y)
{
    if (libraryDrop.wants (files)) { libraryDrop.drop (files); return; }
    std::vector<std::int64_t> ids;
    for (auto& f : files) if (auto id = model.sampleIdForPath (f.toStdString())) ids.push_back (*id);
    const auto plan = planSampleDrop (ids, { (float) x, (float) y });
    fileDragSamples.clear();
    endDragPreview();
    if (plan.mode != DragView::Mode::into || ! plan.parent) return;
    std::vector<virt::ItemRef> refs;
    for (auto id : ids) refs.push_back ({ virt::ItemRef::Kind::sample, id });
    model.organise ("Could not add the samples", [&]() -> sv::Result<void> { auto r = model.organisation().addItems (virt::NodeId { *plan.parent }, refs); if (! r) return r.error(); return {}; });
}

// ---- the sample editor's tile (doc 10; integration-work/A-virtual) ------------------------------------------
// The drag description is EditorHost's: { sonicVaultEditorTile: token, virtualId (0 before the first save), name, unsaved }.
bool Sidebar::isInterestedInDragSource (const SourceDetails& d) { return model.organisationSidebar() && isEditorTile (d.description); }

void Sidebar::itemDragMove (const SourceDetails& d)
{
    drag.dragged = 0;
    const auto at = d.localPosition.toFloat();
    showDrag (planVirtualDrop (d.description, at), at, d.description.getProperty ("name", "").toString(), "category.loop", theme().colour (C::sel), 1);
}

void Sidebar::itemDragExit (const SourceDetails&) { endDragPreview(); }

void Sidebar::itemDropped (const SourceDetails& d)
{
    const auto plan = planVirtualDrop (d.description, d.localPosition.toFloat());
    endDragPreview();
    if (plan.mode != DragView::Mode::into || ! plan.parent || ! onEditorTileDropped) return;
    onEditorTileDropped ((std::int64_t) (juce::int64) d.description.getProperty ("sonicVaultEditorTile", 0), *plan.parent);
}

const TreeItem* Sidebar::itemAt (float py) const
{
    if (headingHeight() > 0 && py < (float) headingHeight()) return nullptr;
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
    if (headingHeight() > 0 && addButton().contains (getMouseXYRelative())) return "Add a library folder";
    if (headingHeight() > 0 && moreButton().contains (getMouseXYRelative())) return "Open or close all libraries";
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
                        if (! ok) return;
                        // D-63 (stream I): an edit of one of its samples that is not saved could not be saved afterwards
                        auto remove = [safe = juce::Component::SafePointer<Sidebar> (this), id] (bool go)
                        {
                            if (! go || safe == nullptr) return;
                            try { safe->model.removeLibrary (id); safe->repaint(); }
                            catch (const std::exception& e) { juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Library", e.what()); }
                        };
                        if (model.beforeLibraryGoes) model.beforeLibraryGoes (id, remove); else remove (true);
                    }));
            }
        }
        catch (const std::exception& e) { fail (e); }
    });
}

void Sidebar::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w)
{
    float total = theme().size (S::treeTop) + (float) headingHeight();
    for (auto& it : model.tree()) total += (float) rowHeight (it);
    total += (float) libraryDrop.resultsHeight();                 // its results never hide the last rows
    scroll = juce::jlimit (0.0f, std::max (0.0f, total - (float) getHeight() + 40), scroll - w.deltaY * 120.0f);
    placeLibraryDrop();
    repaint();
}

void Sidebar::scrollTo (TreeItem::Kind kind, const std::string& label)
{
    float y = 0;
    for (auto& it : model.tree())
    {
        if (it.kind == kind && (label.empty() || it.label == label)) { scroll = std::max (0.0f, y - 4); placeLibraryDrop(); repaint(); return; }
        y += (float) rowHeight (it);
    }
}

// ============================================================================================ Browser
static const char* viewNames[] = { "List", "Compact", "Waveforms", "Grid", "Cards" };

Browser::Browser (AppModel& m, ListId l) : model (m), which (l)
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

bool Browser::drawsWaveforms() const
{
    const AppModel::ListScope here (model, which);
    const auto v = model.currentView();
    return v == View::grid || v == View::cards || v == View::waveforms;
}

void Browser::visibilityChanged()
{
    if (isVisible()) return;
    const AppModel::ListScope here (model, which);
    model.editedInView ({});
}

int Browser::columns() const
{
    const AppModel::ListScope here (model, which);
    const auto v = model.currentView();
    if (v == View::grid) return std::max (1, (content().getWidth() + theme().px (S::tileGap)) / (240 + theme().px (S::tileGap)));
    if (v == View::cards) return std::max (1, (content().getWidth() + theme().px (S::tileGap)) / (360 + theme().px (S::tileGap)));
    return 1;
}

float Browser::itemHeight() const
{
    const AppModel::ListScope here (model, which);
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
    const AppModel::ListScope here (model, which);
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
    const AppModel::ListScope here (model, which);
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

bool Browser::narrow() const { return model.groupsBelow() && (pathRoom > 0 || getWidth() < 700); }

int Browser::rowsIn (int height)
{
    const auto& t = theme();
    return std::max (0, (height - t.px (S::browserToolbarHeight) - 30 - t.px (S::browserPadding)) / std::max (1, t.px (S::listRowHeight)));
}

static juce::String countText (AppModel& model)
{
    const auto n = model.resultCount();
    juce::String c (n);
    for (int k = c.length() - 3; k > 0; k -= 3) c = c.substring (0, k) + "," + c.substring (k);
    return c + (model.currentList() == ListId::groups ? (n == 1 ? " sample" : " samples") : (n == 1 ? " result" : " results"));
}

float Browser::headingWidth() const
{
    const AppModel::ListScope here (model, which);
    const auto& t = theme();
    const auto chosen = selectionText();
    const float text = chosen.isNotEmpty() ? textWidth (t.fontPx (14, Weight::semibold), chosen) + 20 : textWidth (t.font (F::body, Weight::semibold), countText (model));
    return text + 12 + 109 + t.size (S::browserPadding) + 6;
}

Browser::Columns Browser::columnWidths (float w) const
{
    const float shift = manualList() ? 46.0f : 0.0f;
    if (! model.groupsBelow() || w >= (208 + shift) / 0.30f) return { w * 0.40f, w * 0.18f, w * 0.12f, w * 0.10f };
    const float room = std::max (80.0f, w - 34 - shift - 122);     // up to the rating
    Columns c { 0, std::min (112.0f, std::max (room * 0.32f, std::min (100.0f, room * 0.5f))), room > 330 ? 68.0f : 0.0f, room > 270 ? 60.0f : 0.0f };
    c.name = room - c.category - c.pitch - c.length;
    if (c.name >= 170) return c;
    // Too narrow for a name one can read: the rating gives its place to the name (the information still shows it), and a
    // marker such as "Virtual" stands in the place of the category, whose icon is before the name.
    const float all = std::max (80.0f, w - 34 - shift - 32);       // up to the heart
    c = { 0, std::min (112.0f, std::max (all * 0.32f, std::min (100.0f, all * 0.5f))), 0, 0, false };
    float left = all - c.category - 170;
    if (left >= 68) { c.pitch = 68; left -= 68; }
    if (left >= 60) c.length = 60;
    c.name = all - c.category - c.pitch - c.length;
    return c;
}

juce::Rectangle<float> Browser::viewButton (int i) const
{
    const auto& t = theme();
    if (narrow())
        return i == 0 ? juce::Rectangle<float> ((float) getWidth() - t.size (S::browserPadding) - 106, (t.size (S::browserToolbarHeight) - 26) / 2 + 3, 103, 22) : juce::Rectangle<float>();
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
    const AppModel::ListScope here (model, which);
    const int cols = columns();
    const bool tiles = model.currentView() == View::grid || model.currentView() == View::cards;
    const float gap = tiles ? theme().size (S::tileGap) : 0.0f;
    const auto rows = ((int) model.resultCount() + cols - 1) / cols;
    const double totalH = (double) rows * (itemHeight() + gap) + (model.currentView() == View::list ? 30 : 0);
    scrollBar.setRangeLimits (0, std::max (totalH, (double) content().getHeight()));
    if (wantedScroll && ! model.resultsPending()) scrollY = *std::exchange (wantedScroll, std::nullopt);
    scrollBar.setCurrentRange (scrollY, content().getHeight());
    scrollY = scrollBar.getCurrentRangeStart();
    repaint();
}

void Browser::scrollBarMoved (juce::ScrollBar*, double start) { scrollY = start; repaint(); }

void Browser::ensureSelectionVisible()
{
    const AppModel::ListScope here (model, which);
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

void Browser::paintOverChildren (juce::Graphics& g)
{
    const auto& t = theme();
    if (model.groupsBelow() && hasKeyboardFocus (false)) { g.setColour (t.colour (C::focus)); g.fillRect (0, 0, getWidth(), 2); }
    if (dropNote.isEmpty()) return;
    const auto edge = t.colour (dropRefused ? C::coral : C::sel);
    g.setColour (edge);
    g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (2), 8, 2);
    const auto f = t.font (F::body, Weight::semibold);
    const auto box = juce::Rectangle<float> (0, 0, std::min ((float) getWidth() - 24, textWidth (f, dropNote) + 36), 38).withCentre ({ (float) getWidth() / 2, (float) content().getY() + 26 });
    g.setColour (t.colour (C::raised)); g.fillRoundedRectangle (box, 8);
    g.setColour (edge); g.drawRoundedRectangle (box.reduced (0.5f), 8, 1);
    g.setColour (t.colour (C::ink)); g.setFont (f);
    g.drawText (dropNote, box.reduced (12, 0), juce::Justification::centred, true);
}

void Browser::paint (juce::Graphics& g)
{
    StallScope drawing ("draw the samples");
    const AppModel::ListScope here (model, which);
    const auto& t = theme();
    g.fillAll (t.colour (C::base));
    // Toolbar: result count, where from, view switcher.
    const float th = t.size (S::browserToolbarHeight), pad = t.size (S::browserPadding);
    juce::String count (model.resultCount());
    for (int k = count.length() - 3; k > 0; k -= 3) count = count.substring (0, k) + "," + count.substring (k);
    count << (model.resultCount() == 1 ? " result" : " results");
    if (model.resultsPending()) count = juce::String::fromUTF8 ("Counting\xE2\x80\xA6");   // an Any smart folder on its worker (SV-R26)
    const auto bf = t.font (F::body, Weight::semibold);
    float viewsLeft = viewButton (0).getX() - 8;
    if (const auto chosenText = selectionText(); chosenText.isNotEmpty())
    {
        // SV-BETA-022: how many samples a command on the selection reaches, always in sight (also those a search hides).
        const auto cf = t.fontPx (14, Weight::semibold);
        const float cw = textWidth (cf, chosenText) + 20;
        const juce::Rectangle<float> pill (viewsLeft - 12 - cw, th / 2 - 13, cw, 26);
        g.setColour (t.colour (C::raised)); g.fillRoundedRectangle (pill, 7);
        g.setColour (t.colour (C::sel)); g.drawRoundedRectangle (pill.reduced (0.5f), 7, 1);
        g.setFont (cf);
        g.drawText (chosenText, pill, juce::Justification::centred);
        viewsLeft = pill.getX() + 4;
    }
    orderBox = {};
    playBox = {};
    if (pathRoom > 0)
    {
        if (selectionText().isEmpty())                       // else the number chosen stands there
        {
            g.setColour (t.colour (C::ink));
            g.setFont (bf);
            g.drawText (model.resultsPending() ? count : countText (model), juce::Rectangle<float> ((float) pathRoom + 4, 0, viewsLeft - 4 - (float) pathRoom, th), juce::Justification::centredRight);
        }
    }
    else if (const auto& m = model.manualInfo(); m && model.organisationSidebar())
    {
        // Screen 01 (a folder): the breadcrumb, the folder in bold; screen 07 (a collection): its icon, name and
        // where it is. Then "Order: Manual" (or the sorted view), as drawn.
        const auto sep = juce::String::fromUTF8 (" \xE2\x80\xBA ");
        const auto of = t.fontPx (14, Weight::semibold);
        const juce::String order = model.manualViewOn() ? "Manual" : "Name";
        const float ow = textWidth (t.fontPx (14), "Order: ") + textWidth (of, order) + 10 + 22 + 10;
        // Screen 07: "▶ Play in order" beside the order (Stream B, D-51), in the saved order only.
        const bool playing = orderPlayer && orderPlayer->active();
        const auto playText = juce::String::fromUTF8 (playing ? "\xE2\x96\xA0 Stop" : "\xE2\x96\xB6 Play in order");
        const float pw = model.manualViewOn() && ! narrow() ? textWidth (t.fontPx (14, Weight::semibold), playText) + 24 : 0.0f;
        playBox = pw > 0 ? juce::Rectangle<float> (viewsLeft - 12 - pw, th / 2 - 15, pw, 30) : juce::Rectangle<float>();
        orderBox = { viewsLeft - 12 - (pw > 0 ? pw + 8 : 0.0f) - ow, th / 2 - 15, ow, 30 };
        if (! playBox.isEmpty())
        {
            g.setColour (t.colour (C::panel)); g.fillRoundedRectangle (playBox, 7);
            g.setColour (t.colour (playing ? C::sel : C::line)); g.drawRoundedRectangle (playBox.reduced (0.5f), 7, 1);
            g.setColour (t.colour (C::ink)); g.setFont (t.fontPx (14, Weight::semibold));
            g.drawText (playText, playBox, juce::Justification::centred);
        }
        float x = pad;
        if (model.groupsBelow() && which == ListId::groups)
        {
            // D-61: the path stands above the list (ListPath), so the toolbar says how many there are.
            const auto n = m->originals + m->virtualItems;
            g.setColour (t.colour (C::ink));
            g.setFont (bf);
            g.drawText (juce::String (n) + (n == 1 ? " sample" : " samples"), juce::Rectangle<float> (x, 0, std::max (0.0f, orderBox.getX() - x - 10), th), juce::Justification::centredLeft, true);
        }
        else if (m->collection)
        {
            // The collection's own icon in its colour (screen 07: the gold crate), the collection icon otherwise.
            const auto accent = m->colour ? juce::Colour::fromString ("ff" + juce::String (m->colour->substr (1))) : t.colour (C::amber);
            const juce::Rectangle<float> iconBox { x, th / 2 - 10, 20, 20 };
            if (m->icon && m->icon->kind == virt::IconRef::Kind::custom)
            {
                const auto image = juce::ImageCache::getFromFile (juce::File (juce::String::fromUTF8 ((model.iconFolder() / (m->icon->key + ".png")).string().c_str())));
                if (image.isValid()) g.drawImage (image, iconBox); else t.drawIcon (g, "ui.collection", iconBox, accent);
            }
            else t.drawIcon (g, m->icon ? m->icon->key : std::string ("ui.collection"), iconBox, accent);
            x += 28;
            const auto tf = t.fontPx (20, Weight::bold);
            g.setColour (t.colour (C::ink));
            g.setFont (tf);
            g.drawText (juce::String::fromUTF8 (m->name.c_str()), juce::Rectangle<float> (x, 0, 300, th), juce::Justification::centredLeft, true);
            x += textWidth (tf, juce::String::fromUTF8 (m->name.c_str())) + 12;
            juce::String where = "Collection";
            if (! m->path.empty()) { where += " in "; for (std::size_t i = 0; i < m->path.size(); ++i) where += (i ? sep : juce::String()) + juce::String::fromUTF8 (m->path[i].c_str()); }
            const auto n = m->originals + m->virtualItems;          // samples; references not found are rows of their own
            where += juce::String::fromUTF8 (" \xC2\xB7 ") + juce::String (n) + (n == 1 ? " sample" : " samples");
            g.setColour (t.colour (C::ink2));
            g.setFont (t.fontPx (15));
            g.drawText (where, juce::Rectangle<float> (x, 0, orderBox.getX() - x - 10, th), juce::Justification::centredLeft, true);
        }
        else
        {
            g.setFont (t.fontPx (15));
            for (auto& p : m->path)
            {
                const auto part = juce::String::fromUTF8 (p.c_str()) + sep;
                g.setColour (t.colour (C::ink2));
                g.drawText (part, juce::Rectangle<float> (x, 0, orderBox.getX() - x, th), juce::Justification::centredLeft, true);
                x += textWidth (t.fontPx (15), part);
            }
            g.setColour (t.colour (C::ink));
            g.setFont (t.fontPx (15, Weight::bold));
            g.drawText (juce::String::fromUTF8 (m->name.c_str()), juce::Rectangle<float> (x, 0, std::max (0.0f, orderBox.getX() - x - 10), th), juce::Justification::centredLeft, true);
        }
        g.setColour (t.colour (C::panel));
        g.fillRoundedRectangle (orderBox, 7);
        g.setColour (t.colour (C::line));
        g.drawRoundedRectangle (orderBox.reduced (0.5f), 7, 1);
        g.setColour (t.colour (C::ink));
        g.setFont (t.fontPx (14));
        g.drawText ("Order: ", orderBox.withTrimmedLeft (10), juce::Justification::centredLeft);
        g.setFont (of);
        g.drawText (order, orderBox.withTrimmedLeft (10 + textWidth (t.fontPx (14), "Order: ")), juce::Justification::centredLeft);
        juce::Path chev;
        const float cx = orderBox.getRight() - 16, ccy = orderBox.getCentreY();
        chev.startNewSubPath (cx - 4, ccy - 2); chev.lineTo (cx, ccy + 2); chev.lineTo (cx + 4, ccy - 2);
        g.setColour (t.colour (C::ink2));
        g.strokePath (chev, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    else
    {
        g.setColour (t.colour (C::ink));
        g.setFont (bf);
        g.drawText (count, juce::Rectangle<float> (pad, 0, 400, th), juce::Justification::centredLeft);
        g.setColour (t.colour (C::ink2));
        g.setFont (t.font (F::body));
        const auto from = model.source().kind == SourceKind::all ? juce::String (model.resultSummary()) : juce::String ("in ") + juce::String (model.source().label.empty() ? std::string ("this view") : model.source().label);
        g.drawText (from, juce::Rectangle<float> (pad + textWidth (bf, count) + 12, 0, viewsLeft - pad - textWidth (bf, count) - 20, th), juce::Justification::centredLeft, true);
    }
    {
        auto first = viewButton (0), last = viewButton (4);
        auto group = (narrow() ? first : first.getUnion (last)).expanded (3, 3);
        g.setColour (t.colour (C::panel));
        g.fillRoundedRectangle (group, 7);
        if (narrow())
        {
            g.setColour (t.colour (C::ink));
            g.setFont (t.font (F::secondary));
            g.drawText (viewNames[(int) model.currentView()], first.withTrimmedLeft (10), juce::Justification::centredLeft);
            juce::Path down;
            const float x = first.getRight() - 14, y = first.getCentreY();
            down.startNewSubPath (x - 4, y - 2); down.lineTo (x, y + 2); down.lineTo (x + 4, y - 2);
            g.setColour (t.colour (C::ink2));
            g.strokePath (down, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        else for (int i = 0; i < 5; ++i)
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
        g.drawFittedText (which == ListId::groups ? (model.source().nodeId > 0 ? "No samples in here. Drop samples here, or choose a folder in it." : "")
                          : model.source().kind == SourceKind::collection && model.source().nodeId <= 0 ? "Choose a collection above to see its samples."
                          : model.manualInfo() ? juce::String ("Nothing in here yet. Drag samples from the browser onto its name in ") + (model.groupsBelow() ? "Groups or in the Collections tab" : "the sidebar") + ", or right-click a sample and choose Add to."   // SV-BETA-001
                          : model.queryText().isEmpty() && model.source().kind == SourceKind::all ? "No samples yet. Add a library folder from the File menu."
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
        const auto cw = columnWidths (w);
        const bool narrowColumns = cw.name != w * 0.40f;
        const float y = (float) c.getY();
        const float shift = manualList() ? 46.0f : 0.0f;       // screen 07: the handle and # column come first
        if (shift > 0) g.drawText ("#", juce::Rectangle<float> ((float) c.getX() + 28, y, 20, 28), juce::Justification::centredRight);
        g.drawText ("Name", juce::Rectangle<float> ((float) c.getX() + 34 + shift, y, cw.name, 28), juce::Justification::centredLeft);
        g.drawText ("Category", juce::Rectangle<float> ((float) c.getX() + 34 + shift + cw.name, y, 120, 28), juce::Justification::centredLeft);
        if (cw.pitch > 0) g.drawText (cw.pitch < 80 && narrowColumns ? "Key" : "Key / BPM", juce::Rectangle<float> ((float) c.getX() + 34 + shift + cw.name + cw.category, y, 90, 28), juce::Justification::centredLeft);
        if (cw.length > 0) g.drawText ("Length", juce::Rectangle<float> ((float) c.getX() + 34 + shift + cw.name + cw.category + cw.pitch, y, 70, 28), juce::Justification::centredLeft);
        if (cw.rating) g.drawText ("Rating", juce::Rectangle<float> ((float) c.getRight() - 96, y, 90, 28), juce::Justification::centredLeft);
        g.setColour (t.colour (C::line));
        g.fillRect ((float) c.getX(), y + 29, w, 1.0f);
    }
    const int cols = columns();
    const bool tiles = model.currentView() == View::grid || model.currentView() == View::cards;
    const float gap = tiles ? t.size (S::tileGap) : 0.0f;
    const float header = model.currentView() == View::list ? 30.0f : 0.0f;
    const int firstRow = std::max (0, (int) ((scrollY - header) / (itemHeight() + gap)));
    const int lastRow = (int) ((scrollY + c.getHeight()) / (itemHeight() + gap)) + 1;
    {
        // D-61: the edited samples whose waveforms this list shows now; what scrolled away is not rendered any more
        std::vector<std::int64_t> edited;
        if (drawsWaveforms())
            for (int i = firstRow * cols; i < std::min (n, (lastRow + 1) * cols); ++i)
                if (itemBounds (i).intersects (c.toFloat()))
                    if (const auto* r = model.row (i); r != nullptr && r->status == "virtual") edited.push_back (-r->id);
        model.editedInView (edited);
    }
    for (int i = firstRow * cols; i < std::min (n, (lastRow + 1) * cols); ++i)
    {
        const bool chosen = model.isSelected (i);
        paintItem (g, i, itemBounds (i), chosen);
        if (i == model.selectedIndex() && ! chosen && model.activeList() == which)
        {
            // The row the inspector shows, when the person has not chosen it: an outline, so it never looks selected.
            g.setColour (t.colour (C::line));
            g.drawRoundedRectangle (itemBounds (i).reduced (tiles ? 0.5f : 1.0f), tiles ? t.size (S::tileRadius) : 6.0f, 1.0f);
        }
    }
    syncReorder();   // the dragged row and the line, found again in the list as it is now
    if (manualList())
    {
        // Screen 07: the insert line while a row is dragged by its handle, and the note under the rows.
        if (reorderFrom >= 0 && reorderTo >= 0)
        {
            const auto at = itemBounds (std::min (reorderTo, n - 1));
            const float ly = reorderTo >= n ? at.getBottom() : at.getY();
            g.setColour (t.colour (C::sel));
            g.fillRoundedRectangle (at.getX(), ly - 1.5f, at.getWidth(), 3.0f, 1.5f);
        }
        const auto& m = model.manualInfo();
        juce::String note = m->collection ? juce::String::fromUTF8 ("Order is yours: drag rows, or press \xE2\x8C\xA5\xE2\x8C\x98\xE2\x86\x91 / \xE2\x86\x93. Sorting by a column shows a sorted view without changing the saved order.")
                                          : juce::String (model.groupsBelow() ? "Drag rows to change the order. Drag from here or from any library into a folder in Groups to add a reference." : "Drag rows to change the order. Drag from here or from any library into a folder in the sidebar to add a reference.");
        const auto last = itemBounds (n - 1);
        g.setColour (t.colour (C::ink2));
        g.setFont (t.fontPx (14.5f));
        g.drawFittedText (note, juce::Rectangle<float> (last.getX(), last.getBottom() + 8, last.getWidth(), 42).toNearestInt(), juce::Justification::topLeft, 2, 1.0f);
    }
    // Screen 07 deviation 5 (Stream B): the dragged row's chip follows the pointer, over the rows and the
    // note (screen 04's chip: the row's icon in its category colour, and its name).
    reorderChip = {};
    if (manualList() && reorderFrom >= 0 && reorderTo >= 0)
        if (const auto* row = model.row (reorderFrom))
        {
            const auto top = row->categorySlug.substr (0, row->categorySlug.find ('.'));
            reorderChip = drawDragChip (g, reorderPointer, top.empty() ? std::string ("ui.drag-handle") : "category." + top,
                                        top.empty() ? t.colour (C::ink2) : t.categoryColour (row->categorySlug), juce::String (row->filename));
        }
}

bool Browser::previewReorder (int from, int to)
{
    const AppModel::ListScope here (model, which);
    if (! manualList() || from < 0 || from >= (int) model.resultCount()) return false;
    if (auto* mr = model.manualRow (from); mr && mr->kind == AppModel::ManualRow::Kind::pending) return false;
    reorderFrom = from;
    reorderRow = model.manualIdentity (from);
    setReorderTarget (to);
    const auto at = itemBounds (std::min (reorderTo, (int) model.resultCount() - 1));
    const float ly = reorderTo >= (int) model.resultCount() ? at.getBottom() : at.getY();
    // itemBounds is in the component's coordinates (scrolled), as the insert line is drawn and as a mouse drag reports.
    reorderPointer = { at.getX() + 150, ly + 6 };
    repaint();
    return true;
}

void Browser::endReorderPreview() { reorderFrom = reorderTo = -1; reorderRow.reset(); reorderBefore.reset(); reorderAtEnd = false; reorderChip = {}; repaint(); }

void Browser::setReorderTarget (int to)
{
    const AppModel::ListScope here (model, which);
    const int n = (int) model.resultCount();
    reorderTo = juce::jlimit (0, n, to);
    reorderAtEnd = reorderTo >= n;
    reorderBefore = reorderAtEnd ? std::nullopt : model.manualIdentity (reorderTo);
}

/** The drag's indices from its identities, in the list as it is now. False, with the drag ended, when the dragged row
    is no longer listed or the list is no longer a saved order; a line whose row is gone leaves no target (no move). */
bool Browser::syncReorder()
{
    const AppModel::ListScope here (model, which);
    if (reorderFrom < 0) return false;
    const int from = reorderRow && manualList() ? model.manualIndexOf (*reorderRow) : -1;
    if (from < 0) { reorderFrom = reorderTo = -1; reorderRow.reset(); reorderBefore.reset(); reorderAtEnd = false; return false; }
    reorderFrom = from;
    if (reorderTo >= 0 || reorderBefore || reorderAtEnd)
        reorderTo = reorderAtEnd ? (int) model.resultCount() : reorderBefore ? model.manualIndexOf (*reorderBefore) : -1;
    return true;
}

void Browser::dropReorder()
{
    const AppModel::ListScope here (model, which);
    if (syncReorder())
    {
        const int from = reorderFrom, to = reorderTo;
        endReorderPreview();
        if (to >= 0 && to != from && to != from + 1) model.moveManualItem (from, to > from ? to - 1 : to);
    }
    else endReorderPreview();
    repaint();
}

bool Browser::manualList() const { const AppModel::ListScope here (model, which); return model.manualOrder() && model.currentView() == View::list && ! model.prefs.anyExtraColumn(); }

void Browser::mouseUp (const juce::MouseEvent&)
{
    const AppModel::ListScope here (model, which);
    if (reorderFrom >= 0) dropReorder();
    // A click (no drag) on one of several chosen rows chooses that row alone and plays it, as any click does.
    if (const int i = std::exchange (pressedInSelection, -1); i >= 0 && ! dragStarted && model.isSelected (i)) { model.select (i, true); repaint(); }
}

void Browser::paintItem (juce::Graphics& g, int index, juce::Rectangle<float> r, bool selected)
{
    const AppModel::ListScope here (model, which);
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
    // A virtual sample (screen 07) shows its source's category, but is not a catalogue sample: never in Review.
    const bool virtualSample = row->status == "virtual";
    const bool review = ! virtualSample && ! row->categoryName.empty() && row->categoryConfidence < 0.5;
    // SV-R32, SV-R37: levels from memory only; generated off this thread when missing.
    // D-61: an edited sample's are of its rendered sound, and are asked for only where they are drawn and in view.
    AppModel::EditedWave edit;
    if (virtualSample && drawsWaveforms() && r.intersects (content().toFloat())) edit = model.editedWaveform (*row, 1);
    const auto levels = virtualSample ? edit.levels : model.waveform (*row, 1);
    const juce::String waveNote = juce::String::fromUTF8 (edit.note.c_str());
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
                              selected ? t.colour (C::sel) : t.colour (C::waveTile), t.colour (C::waveMid), -1.0f, {}, waveNote, t.colour (C::ink2));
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
            else if (virtualSample)   // the virtual marker, or doc 10's offline badge (integration-work/A-virtual; GUI deviation)
            {
                g.setColour (t.colour (row->libraryOnline ? C::sky : C::warnInk));
                g.setFont (t.font (F::secondary, Weight::bold));
                g.drawText (row->libraryOnline ? "Virtual" : "Source offline", info, juce::Justification::centredRight);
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
            if (model.currentView() == View::list && manualList() && ! model.prefs.anyExtraColumn())
            {
                // Screen 07: the drag handle and the position in the saved order.
                t.drawIcon (g, "ui.drag-handle", { in.getX() - 2, r.getCentreY() - 8, 16, 16 }, t.colour (C::ink3));
                g.setColour (t.colour (C::ink3));
                g.setFont (t.font (F::secondary));
                g.drawText (juce::String (index + 1), juce::Rectangle<float> (in.getX() + 18, r.getY(), 20, r.getHeight()), juce::Justification::centredRight);
                in.removeFromLeft (46);
            }
            const auto top = row->categorySlug.substr (0, row->categorySlug.find ('.'));
            const float ic = model.currentView() == View::compact ? 14.0f : 18.0f;
            if (row->status == "pending") t.drawIcon (g, "ui.pending", in.removeFromLeft (ic).withSizeKeepingCentre (ic, ic), t.colour (C::ink3));
            else if (! top.empty()) t.drawIcon (g, "category." + top, in.removeFromLeft (ic).withSizeKeepingCentre (ic, ic), catColour);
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
                                  selected ? t.colour (C::sel) : t.colour (C::waveTile), t.colour (C::waveMid), -1.0f, {}, waveNote, t.colour (C::ink2));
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
            // Screen 07: a reference from a restored backup that matched nothing yet is listed in its place,
            // dimmed, with where it was and the coral tag; a virtual sample referenced from more than one
            // place has the sky "Linked" tag (D-09).
            // In the sorted view of a saved order too (screen 07 deviation 8, Stream B).
            const bool savedOrderList = manualList() || (model.manualInfo().has_value() && ! model.manualViewOn() && model.currentView() == View::list && ! model.prefs.anyExtraColumn());
            const auto* kindOfRow = savedOrderList ? model.manualRow (index) : nullptr;
            const bool pendingRow = kindOfRow && kindOfRow->kind == AppModel::ManualRow::Kind::pending;
            g.setColour (missing || pendingRow ? t.colour (C::ink3) : t.colour (C::ink));
            g.setFont (compact ? t.font (F::secondary) : t.font (F::body));
            const auto cw = columnWidths (w);
            bool marked = false;
            juce::Rectangle<float> markArea;
            g.drawText (name, in.removeFromLeft (cw.name - 38), juce::Justification::centredLeft, true);
            if (compact)
            {
                g.setColour (t.colour (C::ink2));
                g.drawText (cat + "   " + pitchOrTempo + "   " + dur, in, juce::Justification::centredLeft, true);
                break;
            }
            if (pendingRow)
            {
                // Where it was, across the category, key and length columns, then the coral tag in the place of
                // the rating (a reference has none): the tag first, so it is never cut; "Not found" when narrow.
                const auto tf = t.fontPx (13.5f, Weight::bold);
                juce::String label ("Not found after restore");
                if (textWidth (tf, label) + 36 > in.getWidth() * 0.45f) label = "Not found";
                const float tw = textWidth (tf, label) + 36;
                const auto tagArea = in.removeFromRight (tw + 8);
                g.setColour (t.colour (C::ink3));
                g.setFont (t.font (F::secondary));
                g.drawText (juce::String::fromUTF8 (kindOfRow->where.c_str()), in.withTrimmedRight (8), juce::Justification::centredLeft, true);
                const auto box = juce::Rectangle<float> (tagArea.getX() + 4, r.getCentreY() - 12, tw, 24);
                g.setColour (t.colour (C::dangerBg)); g.fillRoundedRectangle (box, 6);
                g.setColour (t.colour (C::coral)); g.drawRoundedRectangle (box.reduced (0.5f), 6, 1);
                t.drawIcon (g, "ui.pending", { box.getX() + 8, box.getCentreY() - 7, 14, 14 }, t.colour (C::dangerInk));
                g.setColour (t.colour (C::dangerInk)); g.setFont (tf);
                g.drawText (label, box.withTrimmedLeft (27), juce::Justification::centredLeft, true);
                break;
            }
            else
            {
                marked = ! cw.rating && (((savedOrderList || model.queryText().trim().isNotEmpty()) && ! row->libraryOnline)
                                             || (kindOfRow && kindOfRow->kind == AppModel::ManualRow::Kind::virtualSample));
                auto catArea = in.removeFromLeft (cw.category);
                markArea = catArea;
                juce::String shownCat = cat;                    // a word that does not fit says so; it is never cut through a letter
                float pw = pillWidth (cat, pf, 8);
                if (const float most = std::max (20.0f, cw.category - 4); cw.name != w * 0.40f && pw > most)
                {
                    while (shownCat.length() > 1 && pillWidth (shownCat + juce::String::fromUTF8 ("\xE2\x80\xA6"), pf, 8) > most) shownCat = shownCat.dropLastCharacters (1);
                    shownCat = shownCat.trimEnd() + juce::String::fromUTF8 ("\xE2\x80\xA6");
                    pw = std::min (most, pillWidth (shownCat, pf, 8));
                }
                if (! marked)
                    drawPill (g, catArea.removeFromLeft (pw).withSizeKeepingCentre (pw, 20), shownCat, row->categoryName.empty() ? t.colour (C::raised) : catColour,
                          row->categoryName.empty() ? t.colour (C::ink2) : t.colour (C::categoryInk), pf);
                g.setColour (t.colour (C::ink2));
                g.setFont (t.font (F::secondary));
                if (cw.pitch > 0) g.drawText (pitchOrTempo, in.removeFromLeft (cw.pitch), juce::Justification::centredLeft, true);
                if (cw.length > 0) g.drawText (dur, in.removeFromLeft (cw.length), juce::Justification::centredLeft, true);
            }
            auto fav = in.removeFromRight (22);
            if (! pendingRow) drawHeart (g, fav.withSizeKeepingCentre (14, 13), row->favourite, row->favourite ? t.colour (C::coral) : t.colour (C::ink3));
            const auto starsArea = in.removeFromRight (cw.rating ? 90.0f : 0.0f);
            bool starsShown = ! pendingRow && cw.rating;
            if (marked) in = markArea;
            // A tag in the room left between the length and the rating; where that is too narrow, the rating's
            // place too (the screen draws no rating column; the inspector still shows it). Never drawn over
            // anything: a long text falls back to its short form, and then to the icon alone.
            // `icon` null: text only (the virtual marker, integration-work/A-virtual).
            auto tag = [&] (const juce::String& full, const juce::String& shortForm, const char* icon, C fill, C border, C ink, bool filled)
            {
                const auto tf = t.fontPx (13.5f, Weight::bold);
                const float pad = icon != nullptr ? 36.0f : 18.0f;
                auto fits = [&] (const juce::String& l, float room) { return (l.isEmpty() ? 30.0f : textWidth (tf, l) + pad) <= room; };
                juce::String label = full;
                auto area = in;
                if (! fits (full, in.getWidth() - 12))
                {
                    area = in.getUnion (starsArea);
                    starsShown = false;
                    if (! fits (label, area.getWidth() - 12)) label = shortForm;
                    if (! fits (label, area.getWidth() - 12)) label = {};
                }
                if (label.isEmpty() && icon == nullptr) return;
                const float tw = label.isEmpty() ? 30.0f : textWidth (tf, label) + pad;
                if (tw > area.getWidth() - 12) return;
                const auto box = juce::Rectangle<float> (area.getX() + 4, r.getCentreY() - 12, tw, 24);
                if (filled) { g.setColour (t.colour (fill)); g.fillRoundedRectangle (box, 6); }
                g.setColour (t.colour (border));
                g.drawRoundedRectangle (box.reduced (0.5f), 6, 1);
                if (icon != nullptr) t.drawIcon (g, icon, { box.getX() + 8, box.getCentreY() - 7, 14, 14 }, t.colour (ink));
                g.setColour (t.colour (ink));
                g.setFont (tf);
                if (label.isNotEmpty()) g.drawText (label, box.withTrimmedLeft (icon != nullptr ? 27 : 9), juce::Justification::centredLeft, true);
            };
            // SV-BETA-013: a search result on a drive that is away says so (it could look playable otherwise).
            if ((savedOrderList || model.queryText().trim().isNotEmpty()) && ! row->libraryOnline)
                tag (juce::String::fromUTF8 (row->libraryName.c_str()) + " offline", "Offline", "ui.missing", C::warnBg, C::warnBorder, C::warnInk, true);
            else if (kindOfRow && kindOfRow->kind == AppModel::ManualRow::Kind::virtualSample && kindOfRow->links > 1)
                tag (juce::String::fromUTF8 ("Linked \xC2\xB7 in ") + juce::String (kindOfRow->links) + " places", "Linked", "ui.link", C::panel, C::sky, C::sky, false);
            else if (kindOfRow && kindOfRow->kind == AppModel::ManualRow::Kind::virtualSample)
                tag ("Virtual", "Virtual", nullptr, C::panel, C::sky, C::sky, false);   // no mockup draws it: GUI deviation (A-virtual)
            if (starsShown)
                drawStars (g, starsArea.withSizeKeepingCentre (82, 14), row->rating, t.colour (C::gold), t.colour (C::gold));
            break;
        }
    }
}

juce::String Browser::getTooltip()
{
    const AppModel::ListScope here (model, which);
    const int i = indexAt (getMouseXYRelative());
    const auto* r = i >= 0 ? model.row (i) : nullptr;
    if (! r) return {};
    juce::String tip = juce::String::fromUTF8 (r->filename.c_str()) + "\n" + juce::String::fromUTF8 (r->libraryName.c_str())
                     + (r->folder.empty() ? juce::String() : juce::String::fromUTF8 (" \xE2\x80\xBA ") + juce::String::fromUTF8 (r->folder.c_str()).replace ("/", juce::String::fromUTF8 (" \xE2\x80\xBA ")));
    if (! r->contentType.empty() && r->contentType != "unknown") tip << "\nType: " << juce::String (r->contentType).replace ("_", " ");
    if (r->status == "virtual" && drawsWaveforms())
        if (const auto edit = model.editedWaveform (*r, 1); ! edit.levels && ! edit.note.empty()) tip << "\n" << juce::String::fromUTF8 (edit.note.c_str());
    return tip;
}

juce::String Browser::selectionText() const
{
    const AppModel::ListScope here (model, which);
    const auto n = (std::int64_t) model.selection().size();
    const auto hidden = model.selectionNotShown();
    if (n < 2 && hidden < 1) return {};
    auto s = juce::String (n) + " selected";
    if (hidden > 0) s << (hidden == n ? juce::String (", not in this list") : ", " + juce::String (hidden) + " not in this list");
    return s;
}

void Browser::mouseDown (const juce::MouseEvent& e)
{
    const AppModel::ListScope here (model, which);
    dragStarted = false;
    pressedInSelection = -1;
    reorderFrom = reorderTo = -1; reorderRow.reset(); reorderBefore.reset(); reorderAtEnd = false;
    if (! playBox.isEmpty() && playBox.contains (e.position))
    {
        // Screen 07's Play in order (Stream B, D-51).
        if (! orderPlayer) { orderPlayer = std::make_unique<OrderPlayer> (model); orderPlayer->onChange = [this] { repaint(); }; }
        if (orderPlayer->active()) orderPlayer->stop(); else orderPlayer->start();
        repaint();
        return;
    }
    if (! orderBox.isEmpty() && orderBox.contains (e.position))
    {
        juce::PopupMenu m;
        m.addItem (1, "Manual (the saved order)", true, model.manualViewOn());
        m.addItem (2, "Name (a sorted view; the saved order is kept)", true, ! model.manualViewOn());
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [this] (int r) { if (r > 0) { const AppModel::ListScope here (model, which); model.setManualView (r == 1); repaint(); } });
        return;
    }
    if (manualList())
    {
        // A press on the handle (the first 28 px) drags the row within the saved order.
        const int i = indexAt (e.getPosition());
        if (i >= 0 && e.position.x < content().getX() + 28)
        {
            // A pending reference keeps the place it had in the backup: its handle does not move it.
            if (auto* mr = model.manualRow (i); ! mr || mr->kind != AppModel::ManualRow::Kind::pending) { reorderFrom = i; reorderRow = model.manualIdentity (i); }
            model.select (i, false); repaint(); return;
        }
    }
    if (narrow() && viewButton (0).contains (e.position))
    {
        juce::PopupMenu m;
        for (int i = 0; i < 5; ++i) m.addItem (i + 1, viewNames[i], true, (int) model.currentView() == i);
        if (pathRoom > 0 && model.manualInfo())               // the order's own button has no room on this line
        {
            m.addSeparator();
            m.addItem (11, "Order: Manual (the saved order)", true, model.manualViewOn());
            m.addItem (12, "Order: Name (the saved order is kept)", true, ! model.manualViewOn());
        }
        juce::Component::SafePointer<Browser> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (viewButton (0).toNearestInt())), [safe] (int r)
        {
            if (safe == nullptr || r <= 0) return;
            const AppModel::ListScope here (safe->model, safe->which);
            if (r > 10) { safe->model.setManualView (r == 11); safe->repaint(); return; }
            safe->model.setView ((View) (r - 1));
            safe->scrollY = 0;
            safe->updateFromModel();
        });
        return;
    }
    for (int i = 0; i < 5; ++i)
        if (viewButton (i).contains (e.position)) { model.setView ((View) i); scrollY = 0; updateFromModel(); return; }
    const int i = indexAt (e.getPosition());
    if (i >= 0 && e.mods.isPopupMenu())
    {
        // A right-click on one of the chosen rows is about all of them; on any other row, about that row.
        if (! model.isSelected (i)) model.select (i, false);
        grabKeyboardFocus(); repaint(); showItemMenu (i); return;
    }
    if (i < 0) return;
    if (e.mods.isShiftDown()) model.selectRangeTo (i);
    else if (e.mods.isCommandDown()) model.toggleSelected (i);
    else if (model.selection().size() > 1 && model.isSelected (i)) pressedInSelection = i;
    else model.select (i, true);
    grabKeyboardFocus();
    repaint();
}

void Browser::mouseDoubleClick (const juce::MouseEvent& e)
{
    const AppModel::ListScope here (model, which);
    // SV-BETA-014 (D-57, owner): a double-click opens the sample editor on any sample, in every view: a catalogue sample,
    // or a virtual sample at its current version (doc 10). The first click selected and played it, as a click does.
    const int i = indexAt (e.getPosition());
    if (i < 0 || e.mods.isPopupMenu() || e.mods.isShiftDown() || e.mods.isCommandDown() || (e.getNumberOfClicks() % 2) != 0) return;
    if (pressedInSelection == i) { pressedInSelection = -1; model.select (i, false); }
    if (i != model.selectedIndex()) return;
    if ((model.selectedId() || model.selectedVirtualId()) && onOpenVirtual) onOpenVirtual();
}

void Browser::showItemMenu (int index)
{
    const AppModel::ListScope here (model, which);
    const auto* r = model.row (index);
    if (! r) return;
    if (model.selection().size() > 1 && model.isSelected (index))
    {
        selectionMenu().showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition());
        return;
    }
    if (r->id <= 0)
    {
        // A virtual sample or a reference not found after restore (screen 07): no catalogue-sample menu, only
        // Stream B's commands of the saved order (D-51).
        juce::PopupMenu b;
        addItemCommands (model, index, b, onOpenVirtual);
        if (b.getNumItems() > 0) b.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition());
        return;
    }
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
    m.addItem (2, "Analyse This Sample (tempo, key, root note)", ! model.scanRunning());   // workstream C hook (D-57 section 5)
    m.addSubMenu ("Content Type", type);
    if (model.organisationSidebar()) m.addSubMenu ("Add to", addToMenu (model, sampleRefs ({ id })));   // SV-BETA-001, 022 (D-57)
    if (model.manualOrder()) { m.addSeparator(); addItemCommands (model, index, m, {}); }   // Stream B (D-51): Move to, Copy to, Remove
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
        else if (c == 2) model.measureSamples ({ id });
        else if (c == 100) model.setUserContentType (id, std::nullopt);
        else if (c > 100 && c <= 107) model.setUserContentType (id, std::string (types[c - 101]));
        repaint();
    });
}

juce::PopupMenu Browser::selectionMenu()
{
    const AppModel::ListScope here (model, which);
    // Every command below holds the samples it was offered for: what the menu says is what it does, whatever the list
    // does while the menu is open.
    const auto ids = model.selectedSampleIds();
    const auto virtualCount = model.selectedVirtualIds().size();
    const auto n = (int) model.selection().size();
    const bool some = ! ids.empty();
    AppModel* md = &model;
    juce::PopupMenu m;
    m.addSectionHeader (selectionText().isNotEmpty() ? selectionText() : juce::String (n) + " selected");   // with how many the list hides
    if (some && ids.size() != model.selection().size())
        m.addSectionHeader ("Rating, category and tags: the " + juce::String ((int) ids.size()) + (ids.size() == 1 ? " original sample" : " original samples"));
    juce::PopupMenu rating;
    for (int k = 5; k >= 1; --k) rating.addItem (juce::String::repeatedString (juce::String::fromUTF8 ("\xE2\x98\x85"), k), [this, md, ids, k] { editSelected (ids.size(), "rating", [md, ids, k] { md->setRatings (ids, k); }); });
    rating.addItem ("No rating", [this, md, ids] { editSelected (ids.size(), "rating", [md, ids] { md->setRatings (ids, 0); }); });
    m.addSubMenu ("Rating", rating, some);
    juce::PopupMenu favourite;
    favourite.addItem ("Favourite", [this, md, ids] { editSelected (ids.size(), "favourite mark", [md, ids] { md->setFavourites (ids, true); }); });
    favourite.addItem ("Not a favourite", [this, md, ids] { editSelected (ids.size(), "favourite mark", [md, ids] { md->setFavourites (ids, false); }); });
    m.addSubMenu ("Favourite", favourite, some);
    // The taxonomy as it is: a category with subcategories is a submenu that starts with the category itself.
    juce::PopupMenu category;
    {
        const auto terms = model.categoryChoices();
        std::function<std::size_t (juce::PopupMenu&, std::size_t, int)> build = [&] (juce::PopupMenu& into, std::size_t at, int depth)
        {
            while (at < terms.size() && terms[at].depth >= depth)
            {
                const auto term = terms[at];
                const auto label = juce::String::fromUTF8 (term.name.c_str());
                const auto pick = [this, md, ids, taxon = term.taxonId] { editSelected (ids.size(), "category", [md, ids, taxon] { md->setPrimaryCategories (ids, taxon); }); };
                if (at + 1 < terms.size() && terms[at + 1].depth > term.depth)
                {
                    juce::PopupMenu sub;
                    sub.addItem (label, pick);
                    sub.addSeparator();
                    at = build (sub, at + 1, term.depth + 1);
                    into.addSubMenu (label, sub);
                }
                else { into.addItem (label, pick); ++at; }
            }
            return at;
        };
        build (category, 0, 0);
    }
    m.addSubMenu ("Category", category, some);
    m.addItem (juce::String::fromUTF8 ("Add Tag\xE2\x80\xA6"), some, false, [this, ids] { askForTag (ids); });
    juce::PopupMenu untag;
    for (const auto& tag : model.tagsOf (ids)) untag.addItem (juce::String::fromUTF8 (tag.c_str()), [this, md, ids, tag] { editSelected (ids.size(), "tags", [md, ids, tag] { md->removeTagFrom (ids, tag); }); });
    m.addSubMenu ("Remove Tag", untag, untag.getNumItems() > 0);
    if (model.organisationSidebar())
    {
        m.addSeparator();
        // Originals and virtual samples; what cannot go (a reference not found, a deleted sample) is not counted silently.
        const auto refs = selectedRefs (model);
        m.addSubMenu (refs.empty() || (int) refs.size() == n ? juce::String ("Add to") : "Add to (" + juce::String ((int) refs.size()) + " of " + juce::String (n) + ")", addToMenu (model, refs), ! refs.empty());
        if (model.manualOrder()) addSelectionCommands (model, m);     // Move to, Copy to, Remove
    }
    m.addSeparator();
    // Workstream C hook (D-57 section 5). It measures and stores suggestions: no value changes, so nothing is asked first; the
    // number in the menu is every selected sample, the ones a search hides too.
    m.addItem ("Analyse " + juce::String ((int) ids.size()) + (ids.size() == 1 ? " Selected Sample" : " Selected Samples") + " (tempo, key, root note)", some && ! model.scanRunning(), false,
               [md, ids] { md->measureSamples (ids); });
    const auto exported = (int) (ids.size() + virtualCount);
    m.addItem ("Export " + juce::String (exported) + (exported == 1 ? " Sample" : " Samples") + juce::String::fromUTF8 ("\xE2\x80\xA6"), exported > 0 && onExportSelection != nullptr, false,
               [this] { if (onExportSelection) onExportSelection(); });
    m.addItem ("Clear Selection", [md, l = which] { const AppModel::ListScope here (*md, l); md->clearSelection(); });
    return m;
}

juce::String Browser::hiddenEditWarning (std::size_t n) const
{
    const AppModel::ListScope here (model, which);
    const auto hidden = model.selectionNotShown();
    if (hidden == 0) return {};
    const auto all = juce::String ((juce::int64) n) + (n == 1 ? " sample" : " samples");
    if (hidden < 0) return "This changes " + all + ". Some of them may not be in the list you see now.";
    return "This changes " + all + ". " + juce::String (hidden) + (hidden == 1 ? " selected sample is" : " selected samples are") + " not in the list you see now.";
}

void Browser::editSelected (std::size_t n, const juce::String& what, std::function<void()> edit)
{
    const AppModel::ListScope here (model, which);
    const auto warning = hiddenEditWarning (n);
    if (warning.isEmpty()) { edit(); return; }
    juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, "Change the " + what + " of " + juce::String ((juce::int64) n) + (n == 1 ? " sample?" : " samples?"),
                                        warning + " Undo takes it back.", "Change " + juce::String ((juce::int64) n), "Cancel", this,
                                        juce::ModalCallbackFunction::create ([edit = std::move (edit)] (int r) { if (r == 1) edit(); }));
}

void Browser::askForTag (std::vector<std::int64_t> ids)
{
    const AppModel::ListScope here (model, which);
    auto* w = new juce::AlertWindow ("Add a tag", "The tag is added to " + juce::String ((int) ids.size()) + (ids.size() == 1 ? " sample" : " samples")
                                                  + ". Their other tags stay as they are." + (hiddenEditWarning (ids.size()).isEmpty() ? juce::String() : "\n\n" + hiddenEditWarning (ids.size())), juce::MessageBoxIconType::NoIcon, this);
    w->addTextEditor ("tag", {}, {});
    w->addButton ("Add", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::Component::SafePointer<Browser> safe (this);
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w, ids] (int r)
    {
        const auto tag = w->getTextEditorContents ("tag").trim().toStdString();
        if (r == 1 && safe != nullptr && ! tag.empty()) safe->model.addTagTo (ids, tag);
    }), true);
}

juce::StringArray Browser::filesToDrag (int index, juce::String* leftOut)
{
    const AppModel::ListScope here (model, which);
    std::vector<std::int64_t> ids;
    std::size_t asked = 0, slices = 0;
    if (model.isSelected (index) && model.selection().size() > 1) { ids = model.selectedSampleIds(); asked = model.selection().size(); slices = model.selectedVirtualIds().size(); }
    else if (const auto* r = model.row (index)) { asked = 1; if (r->id > 0) ids = { r->id }; else if (model.selectedVirtualId()) slices = 1; }
    juce::StringArray files;
    files.ensureStorageAllocated ((int) ids.size());
    // Answered from the library alone: no disk is asked on the message thread, so a slow or sleeping drive cannot hold the
    // drag. What the library knows to be offline or missing is left out and said. A file that went since the last scan is
    // offered; the program it is dropped on reports it.
    library::SamplePaths paths (model.database());
    auto st = model.database().prepare ("SELECT library_id, rel_path, status IN ('missing', 'offline', 'trashed') FROM sample_files WHERE id = ?1");
    for (const auto id : ids)
    {
        st.reset();
        st.bind (1, id);
        if (! st.step() || st.int32 (2) != 0) continue;
        // SV-R44: the file itself (a Finder alias's target, never a path through the alias).
        if (const auto where = paths.file (st.int64 (0), st.text (1)); where.available()) files.add (juce::String::fromUTF8 (pathToUtf8 (where.path).c_str()));
    }
    if (leftOut != nullptr)
    {
        *leftOut = {};
        const auto away = asked - (std::size_t) files.size() - slices;
        juce::StringArray why;
        if (away > 0) why.add (juce::String ((juce::int64) away) + (away == 1 ? " is" : " are") + " offline or missing");
        if (slices > 0) why.add (juce::String ((juce::int64) slices) + (slices == 1 ? " is a virtual sample" : " are virtual samples") + " with no file yet (export makes one)");
        if (! why.isEmpty())
            *leftOut = (files.isEmpty() ? juce::String ("Nothing to drag: ") : "Dragging " + juce::String (files.size()) + " of " + juce::String ((juce::int64) asked) + ": ") + why.joinIntoString ("; ");
    }
    return files;
}

void Browser::mouseDrag (const juce::MouseEvent& e)
{
    const AppModel::ListScope here (model, which);
    if (reorderFrom >= 0 && syncReorder())
    {
        const auto c = content();
        const float rowH = itemHeight();
        const float y = e.position.y - (float) c.getY() - 30 + (float) scrollY;
        setReorderTarget ((int) std::floor (y / rowH + 0.5f));
        reorderPointer = e.position;
        repaint();
        return;
    }
    // Drag original files into a DAW or Finder (read-only: the file itself is offered, never moved).
    if (dragStarted || e.getDistanceFromDragStart() < 6) return;
    const int i = indexAt (e.getMouseDownPosition());
    if (i < 0) return;
    juce::String leftOut;
    const auto files = filesToDrag (i, &leftOut);
    dragStarted = true;                 // asked once for each drag, also when there is nothing to offer
    if (leftOut.isNotEmpty() && ! model.groupsBelow()) model.sayInStatusLine (leftOut.toStdString());
    if (model.groupsBelow())
    {
        // D-61: a drag inside the window, which knows the folder and carries edited samples too. Taken out of the window it
        // becomes the drag of the files (MainComponent::shouldDropFilesWhenDraggedExternally), as before.
        if (const auto items = itemsToDrag (i))
            if (auto* container = juce::DragAndDropContainer::findParentDragContainerFor (this))
            {
                pressedInSelection = -1;
                draggedFiles = files;
                draggedLeftOut = leftOut;
                const auto& t = theme();
                const auto text = items->refs.size() == 1 ? items->firstName : juce::String ((int) items->refs.size()) + " samples";
                const auto f = t.font (F::body, Weight::semibold);
                juce::Image chip (juce::Image::ARGB, (int) std::min (320.0f, textWidth (f, text) + 28), 30, true);
                {
                    juce::Graphics g (chip);
                    const auto b = chip.getBounds().toFloat();
                    g.setColour (t.colour (C::raised)); g.fillRoundedRectangle (b, 7);
                    g.setColour (t.colour (C::sel)); g.drawRoundedRectangle (b.reduced (0.5f), 7, 1);
                    g.setColour (t.colour (C::ink)); g.setFont (f);
                    g.drawText (text, b.reduced (12, 0), juce::Justification::centredLeft, true);
                }
                const juce::Point<int> offset (-14, 16);
                container->startDragging (items->toVar(), this, juce::ScaledImage (chip), true, &offset, &e.source);
            }
        return;
    }
    if (! files.isEmpty())
    {
        pressedInSelection = -1;        // a drag of the chosen rows leaves them chosen
        juce::DragAndDropContainer::performExternalDragDropOfFiles (files, false, this);
    }
}

// ---- samples dropped on the Groups list (D-61) ----
std::vector<std::int64_t> Browser::droppedSamples (const juce::StringArray& files)
{
    std::vector<std::int64_t> ids;
    for (const auto& f : files) if (const auto id = model.sampleIdForPath (utf8ToPath (f.toStdString()))) ids.push_back (*id);
    return ids;
}

NodeRow Browser::shownNode()
{
    const AppModel::ListScope here (model, which);
    NodeRow row;
    row.id = model.source().nodeId;
    row.groups = true;
    row.height = (float) getHeight();
    return row;
}

void Browser::showDrop (const DropPlan& plan)
{
    dropRefused = plan.mode != DragView::Mode::into;
    dropNote = plan.title.isEmpty() ? juce::String ("Choose a folder in Groups first, or drop the samples on one.") : plan.title;
    if (! dropNote.endsWithChar ('.')) dropNote << ".";
    if (plan.hint.isNotEmpty()) dropNote << " " << plan.hint;
    repaint();
}

void Browser::doDrop (const DraggedItems& items, const DropPlan& plan)
{
    showDrop (plan);
    const auto said = std::exchange (dropNote, juce::String());
    if (dropRefused) { model.sayInStatusLine (said.toStdString()); return; }
    if (! plan.askFolder) { (void) dropItems (model, items, plan); return; }
    // A divider holds no samples itself: the samples go into a new folder in it (owner, D-61).
    auto* w = new juce::AlertWindow ("New folder", "A divider holds folders. Name a new folder for the " + juce::String ((int) items.refs.size()) + (items.refs.size() == 1 ? " sample." : " samples."), juce::MessageBoxIconType::NoIcon, this);
    w->addTextEditor ("name", {}, {});
    w->addButton ("Make It and Add", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::Component::SafePointer<Browser> safe (this);
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w, items, plan] (int r)
    {
        const auto name = w->getTextEditorContents ("name").trim().toStdString();
        if (r == 1 && safe != nullptr && ! name.empty()) (void) dropItems (safe->model, items, plan, name);
    }), true);
}

void Browser::fileDragMove (const juce::StringArray& files, int, int)
{
    if (dropNote.isEmpty()) showDrop (planSamplesOn (model, droppedSamples (files), shownNode(), true));   // once for each drag over the list, not at every move
}

void Browser::filesDropped (const juce::StringArray& files, int, int)
{
    DraggedItems items;
    const auto ids = droppedSamples (files);
    for (const auto id : ids) items.refs.push_back ({ virt::ItemRef::Kind::sample, id });
    doDrop (items, planSamplesOn (model, ids, shownNode(), true));
}

bool Browser::isInterestedInDragSource (const SourceDetails& d) { return which == ListId::groups && (isEditorTile (d.description) || DraggedItems::fromVar (d.description).has_value()); }

void Browser::itemDragMove (const SourceDetails& d)
{
    const bool copy = juce::ModifierKeys::getCurrentModifiers().isAltDown();
    if (dropNote.isNotEmpty() && copy == dropCopies) return;
    dropCopies = copy;
    if (isEditorTile (d.description)) showDrop (planTileOn (model, d.description, shownNode(), true));
    else if (const auto items = DraggedItems::fromVar (d.description)) showDrop (planItemsOn (model, *items, shownNode(), copy));
}

void Browser::itemDropped (const SourceDetails& d)
{
    const auto row = shownNode();
    if (isEditorTile (d.description))
    {
        const auto plan = planTileOn (model, d.description, row, true);
        showDrop (plan);
        const auto said = std::exchange (dropNote, juce::String());
        if (dropRefused || plan.askFolder) model.sayInStatusLine (dropRefused ? said.toStdString() : "Open a folder of this divider first, then drop the edited sample on it.");
        else if (onEditorTileDropped) onEditorTileDropped ((std::int64_t) (juce::int64) d.description.getProperty ("sonicVaultEditorTile", 0), row.id);
        return;
    }
    if (const auto items = DraggedItems::fromVar (d.description)) doDrop (*items, planItemsOn (model, *items, row, juce::ModifierKeys::getCurrentModifiers().isAltDown()));
}

std::optional<DraggedItems> Browser::itemsToDrag (int index)
{
    const AppModel::ListScope here (model, which);
    DraggedItems d;
    const auto pressed = model.identityAt (index);
    if (! pressed || pressed->kind == RowKind::pending) return std::nullopt;
    const bool many = model.selection().size() > 1 && model.selection().contains (*pressed);
    std::vector<RowIdentity> rows;
    if (many) rows = model.selection().items(); else rows.push_back (*pressed);
    const auto there = many ? model.selectedSampleIds() : std::vector<std::int64_t>();
    const std::set<std::int64_t> samples (there.begin(), there.end());
    const auto& manual = model.manualInfo();
    for (const auto& r : rows)
    {
        if (r.kind == RowKind::pending || (many && r.kind == RowKind::original && samples.count (r.id) == 0)) continue;
        d.refs.push_back ({ r.kind == RowKind::original ? virt::ItemRef::Kind::sample : virt::ItemRef::Kind::virtualSample, std::abs (r.id) });
        if (manual) if (const int at = model.manualIndexOf (r); at >= 0) d.itemIds.push_back (manual->itemIds[(std::size_t) at]);
    }
    if (d.refs.empty()) return std::nullopt;
    if (manual && d.itemIds.size() == d.refs.size()) d.fromNode = manual->node; else d.itemIds.clear();
    if (const auto* r = model.row (index)) d.firstName = juce::String::fromUTF8 (r->filename.c_str());
    return d;
}

void Browser::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w)
{
    const AppModel::ListScope here (model, which);
    scrollBar.setCurrentRangeStart (scrollY - w.deltaY * 220.0);
    scrollY = scrollBar.getCurrentRangeStart();
    repaint();
}

bool Browser::keyPressed (const juce::KeyPress& k)
{
    const AppModel::ListScope here (model, which);
    const int cols = columns();
    const int i = model.selectedIndex();
    // SV-BETA-022: Command-A chooses every result, Escape nothing, Shift with an arrow extends the range.
    if ((k.getKeyCode() == 'A' || k.getKeyCode() == 'a') && k.getModifiers().isCommandDown() && ! k.getModifiers().isShiftDown() && ! k.getModifiers().isAltDown())
    {
        model.selectAll();
        return true;
    }
    if (k == juce::KeyPress::escapeKey)
    {
        if (model.selection().empty()) return false;
        model.clearSelection();
        return true;
    }
    if (k.getModifiers().isShiftDown() && ! k.getModifiers().isCommandDown() && ! k.getModifiers().isAltDown())
    {
        const int code = k.getKeyCode();
        const int step = code == juce::KeyPress::downKey ? cols : code == juce::KeyPress::upKey ? -cols
                       : cols > 1 && code == juce::KeyPress::rightKey ? 1 : cols > 1 && code == juce::KeyPress::leftKey ? -1 : 0;
        if (step != 0)
        {
            if (i + step >= 0 && i + step < model.resultCount()) { model.selectRangeTo (i + step); ensureSelectionVisible(); }
            return true;
        }
    }
    int next = i;
    if (k == juce::KeyPress::downKey) next = i + cols;
    else if (k == juce::KeyPress::upKey) next = i - cols;
    else if (k == juce::KeyPress::rightKey && cols > 1) next = i + 1;
    else if (k == juce::KeyPress::leftKey && cols > 1) next = i - 1;
    else if ((k.getKeyCode() == juce::KeyPress::upKey || k.getKeyCode() == juce::KeyPress::downKey) && k.getModifiers().isAltDown() && k.getModifiers().isCommandDown() && manualList())
    {
        // Screen 07: ⌥⌘↑ / ↓ moves the selected row in the saved order.
        if (model.isSelected (i)) model.moveManualItem (i, k.getKeyCode() == juce::KeyPress::upKey ? i - 1 : i + 1);
        return true;
    }
    else if ((k.getKeyCode() == juce::KeyPress::deleteKey || k.getKeyCode() == juce::KeyPress::backspaceKey) && ! k.getModifiers().isAnyModifierKeyDown()
             && model.manualOrder())
    {
        // Stream B (D-51): Delete removes the selected row's reference from the folder or collection (one undo step).
        removeSelectedItems (model);       // every chosen row, and none the person has not chosen (SV-BETA-022)
        return true;
    }
    else if (k == juce::KeyPress::spaceKey) { model.togglePlay(); return true; }
    else if (k == juce::KeyPress::returnKey) { model.auditionSelected(); return true; }
    else return false;
    if (next >= 0 && next < model.resultCount()) { model.select (next, true); ensureSelectionVisible(); }
    return true;
}

// =============================================================================================== Rack
juce::String Rack::lineBelow (AppModel& model, const search::Row& row, bool wide)
{
    if (row.status == "virtual")      // D-61: it is not the original, and says whose sound it was made from
    {
        const auto from = juce::String::fromUTF8 (model.editedFrom (-row.id).c_str());
        return "Edited from " + (from.isEmpty() ? juce::String ("a sample that is no longer in the library") : from)
               + (wide ? juce::String::fromUTF8 (". The original is never changed. Edit it in the sample editor (\xE2\x8C\x98" "E).") : juce::String());
    }
    return ! wide ? juce::String ("Original (never modified)")
                  : juce::String::fromUTF8 ("Original (never modified). Edit it in the sample editor (\xE2\x8C\x98" "E).");   // owner decision 32 (D-58)
}

void Rack::visibilityChanged() { if (! isVisible()) model.editedInStrip (std::nullopt); }

void Rack::paint (juce::Graphics& g)
{
    StallScope drawing ("draw the rack");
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
        const bool edited = row != nullptr && row->status == "virtual";      // D-61: its own rendered sound
        const auto edit = edited ? model.editedWaveform (*row, 10) : AppModel::EditedWave();
        model.editedInStrip (edited ? std::optional<std::int64_t> (-row->id) : std::nullopt);
        const auto levels = edited ? edit.levels : row ? model.waveform (*row, 10) : nullptr;
        juce::String note = juce::String::fromUTF8 (edit.note.c_str());
        if (row && ! levels && ! edited)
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
        g.drawText (lineBelow (model, *row, wide),
                    foot, juce::Justification::centredLeft);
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
    g.drawFittedText (juce::String::fromUTF8 ("Processing modules (Region, Time, Filter, Pitch, sampler character) are in the sample editor: "
                                                    "Edit \xE2\x80\xBA Open in Sample Editor (\xE2\x8C\x98" "E).\n"
                                                    "Edits are saved as recipes; your original files are never changed."),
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
    StallScope drawing ("draw the audition strip");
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
        g.drawText (juce::String::fromUTF8 ("Play the keyboard in the sample editor (\xE2\x8C\x98" "E)"),
                    juce::Rectangle<float> (kb.getX(), kb.getY() - 24, kb.getWidth(), 20), juce::Justification::centred);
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
    else if (transportButton (1).contains (e.position)) model.stopPressed();
    else if (transportButton (2).contains (e.position)) model.setLoop (! model.looping());
    repaint();
}

} // namespace sv::gui

// The editor host's part of D-61: Save & Add (the section, the list of places, the result), the edited versions named above the
// waveform, and the editor inside the main window or in a window of its own. EditorHost.h.
#include "EditorHost.h"
#include "Theme.h"
#include "sv/core/Log.h"
#include "sv/core/Util.h"
#include "sv/db/Database.h"
#include "sv/recipe/RecipeIO.h"
#include <algorithm>

namespace sv::gui {

using Section = editor::gui::SaveAndAddSection;
using Picker = editor::gui::DestinationPicker;
using W = editor::gui::EditorWindowA;

namespace {
std::string inQuotes (const std::string& s) { return "\u201c" + s + "\u201d"; }

/** "Amen 2" -> "Amen": the number a name was given to be free. */
std::string withoutNumber (const std::string& name)
{
    const auto at = name.find_last_of (' ');
    if (at == std::string::npos || at == 0 || at + 1 == name.size() || name.size() - at > 5) return name;
    return std::all_of (name.begin() + (std::ptrdiff_t) at + 1, name.end(), [] (char c) { return c >= '0' && c <= '9'; }) ? name.substr (0, at) : name;
}
} // namespace

bool EditorHost::prefersWindow = false;
juce::Rectangle<int> EditorHost::windowPlace;

// ------------------------------------------------------------------------------------------ the place of a window of its own
juce::Rectangle<int> EditorHost::displayArea() const
{
    const auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
    if (d == nullptr) return { 0, 0, 1680, 1050 };
    const float k = juce::Desktop::getInstance().getGlobalScaleFactor() / getDesktopScaleFactor();   // the app's units to this window's (43 b)
    return (d->userBounds.toFloat() * k).toNearestInt();
}

juce::Rectangle<int> EditorHost::placeFor (juce::Rectangle<int> display, juce::Rectangle<int> lists)
{
    constexpr int title = 40, smallestW = W::dockedMinimumWidth, smallestH = W::dockedMinimumHeight;     // title: room for the system's
    const int h = juce::jlimit (smallestH, juce::jmax (smallestH, display.getHeight() - title), 1050 - W::titleBarHeight);
    const int widest = juce::jlimit (smallestW, juce::jmax (smallestW, display.getWidth()), 1680);
    const int y = display.getY() + juce::jmax (title, (display.getHeight() - h) / 2 + title / 2);
    if (lists.isEmpty() || ! lists.intersects (display)) return { display.getX() + (display.getWidth() - widest) / 2, y, widest, h };
    const int beside = display.getRight() - lists.getRight();
    const int w = beside >= smallestW ? juce::jmin (beside, widest) : smallestW;
    return { beside >= smallestW ? lists.getRight() : juce::jmax (display.getX(), display.getRight() - w), y, w, h };
}

juce::Rectangle<int> EditorHost::heldOn (juce::Rectangle<int> display, juce::Rectangle<int> wanted)
{
    constexpr int title = 32;                                                                         // as in scaleFor
    const auto free = display.withTrimmedTop (title);
    const int w = juce::jmax (W::dockedMinimumWidth, juce::jmin (wanted.getWidth(), free.getWidth()));
    const int h = juce::jmax (W::dockedMinimumHeight, juce::jmin (wanted.getHeight(), free.getHeight()));
    return { juce::jmax (free.getX(), juce::jmin (wanted.getX(), free.getRight() - w)), juce::jmax (free.getY(), juce::jmin (wanted.getY(), free.getBottom() - h)), w, h };
}

void EditorHost::placeWindow()
{
    const juce::ScopedValueSetter<bool> own (placing, true);
    const auto display = displayArea();
    juce::Rectangle<int> lists;
    if (dock.folderLists)
        lists = (dock.folderLists().toFloat() * (juce::Desktop::getInstance().getGlobalScaleFactor() / getDesktopScaleFactor())).toNearestInt();
    auto at = placeFor (display, lists);
    if (! windowPlace.isEmpty())
        at = heldOn (display, windowPlace);
    setBounds (at);
    placedAt = juce::Time::getMillisecondCounter();
}

void EditorHost::personMoved()
{
    // the system answers the app's own moves too, a moment later: those are not the person's
    if (placing || docked() || ! isVisible() || isFullScreen() || isMinimised() || juce::Time::getMillisecondCounter() - placedAt < 1000) return;
    windowPlace = getBounds();
    if (onPlacementChosen) onPlacementChosen();
}

void EditorHost::moved() { juce::DocumentWindow::moved(); personMoved(); }
void EditorHost::resized() { juce::DocumentWindow::resized(); personMoved(); }

// ------------------------------------------------------------------------------------------ inside the main window, or not
bool EditorHost::DockView::keyPressed (const juce::KeyPress& k)
{
    // Keys the editor has no use for must not reach the lists that lie hidden behind it. The app's own shortcuts still do, but for
    // Command-E, which would open what is selected back there.
    if (isSpace (k)) { host.spacePressed(); return true; }      // R06-01
    const auto mods = k.getModifiers();
    return ! mods.isCommandDown() || k.getKeyCode() == 'E' || k.getKeyCode() == 'e';
}

bool EditorHost::dockFits() const
{
    if (! dock.area || ! dock.show) return false;
    if (! docked() && dock.taken && dock.taken()) return false;
    const auto a = dock.area();
    return a.getWidth() >= W::dockedMinimumWidth && a.getHeight() >= W::dockedMinimumHeight;
}

void EditorHost::leaveDock()
{
    if (! docked()) return;
    dock.show (nullptr);
    dockView->removeChildComponent (&window);
    dockView.reset();
}

void EditorHost::setDocked (bool inside)
{
    if (inside == docked() || (inside && ! dockFits())) return;
    window.placePicker().dismiss();
    if (inside)
    {
        const juce::ScopedValueSetter<bool> own (placing, true);
        clearContentComponent();
        dockView = std::make_unique<DockView> (window, *this);
        setVisible (false);
        dock.show (dockView.get());
        dockView->setVisible (true);
    }
    else
    {
        const juce::ScopedValueSetter<bool> own (placing, true);
        leaveDock();
        setContentNonOwned (&window, false);
        placeWindow();                   // where the person last had one, else clear of the folder lists as they are now
        setVisible (true);
        fitDisplay();
        placedAt = juce::Time::getMillisecondCounter();
        toFront (true);
    }
    window.grabKeyboardFocus();
    midiTarget = this;
    showPlacement();
}

void EditorHost::dockAreaChanged()
{
    if (docked() && ! dockFits()) setDocked (false);
    else showPlacement();
}

void EditorHost::enter()
{
    model.stopEverySound();
    bringForward();
}

void EditorHost::bringForward()
{
    model.stopBrowserSound();            // D-62
    if (! docked()) { if (isMinimised()) setMinimised (false); toFront (true); return; }
    if (auto* top = dockView->getTopLevelComponent()) top->toFront (true);
    window.grabKeyboardFocus();
}

void EditorHost::showPlacement()
{
    if (! dock.area) { window.setPlacementButton ({}, {}); return; }
    if (docked()) window.setPlacementButton ("Separate window", "The editor in a window of its own");
    else if (dockFits()) window.setPlacementButton ("Main window", "The editor inside the main window, beside your folders");
    else window.setPlacementButton ({}, {});
}

// MIDI goes to the editor used last: for one inside the main window that is when the keyboard comes back to that window.
void EditorHost::globalFocusChanged (juce::Component* focused)
{
    if (docked() && focused != nullptr && focused->getTopLevelComponent() == dockView->getTopLevelComponent()) midiTarget = this;
    if (focused == nullptr) return;
    const bool inside = docked() && (focused == dockView.get() || dockView->isParentOf (focused));
    if (inside && ! focusInside) model.stopBrowserSound();       // D-62: back from another part of the app, such as the duplicate review
    focusInside = inside;
}

// ------------------------------------------------------------------------------------------ Save & Add
editor::gui::DrawIcon EditorHost::drawIcon (std::optional<virt::IconRef> icon, virt::NodeKind kind, const std::optional<std::string>& colour) const
{
    if (icon && icon->kind == virt::IconRef::Kind::custom)
        return [file = juce::File (juce::String::fromUTF8 (pathToUtf8 (model.iconFolder() / (icon->key + ".png")).c_str()))] (juce::Graphics& g, juce::Rectangle<float> r)
        {
            const auto image = juce::ImageCache::getFromFile (file);
            if (! image.isValid()) { editor::gui::drawFolderOutline (g, r, editor::gui::Theme::colours().ink2); return; }
            g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
            g.drawImage (image, r, juce::RectanglePlacement::centred);
        };
    const std::string key = icon ? icon->key : kind == virt::NodeKind::collection ? "ui.collection" : kind == virt::NodeKind::packProject ? "ui.pack-project"
                                             : kind == virt::NodeKind::songProject ? "ui.song-project" : kind == virt::NodeKind::group ? "ui.group" : "ui.folder";
    const auto tint = colour ? juce::Colour::fromString ("ff" + juce::String (colour->substr (1))) : editor::gui::Theme::colours().ink2;
    return [key, tint] (juce::Graphics& g, juce::Rectangle<float> r) { theme().drawIcon (g, key, r, tint); };
}

// D-62: the tree as Groups has it, from the same rows (AppModel::areaRows). Nothing is written here, and what is opened in the chooser is
// its own: Groups keeps what the person opened there.
std::vector<Picker::Row> EditorHost::placeRows (const std::string& search)
{
    std::vector<Picker::Row> out;
    using K = Picker::Row::Kind;
    const std::string arrow = " \u203a ";
    if (search.empty())
        if (auto recent = virt::recentDestinations (model.organisation()); recent && ! recent->empty())
        {
            out.push_back ({ K::heading, "Recently used", {}, 0, {} });
            for (const auto& d : *recent)
            {
                Picker::Row r { K::place, d.name, d.pathText, d.id.value, drawIcon (d.icon, d.kind) };
                r.path = d.pathText.empty() ? d.name : d.pathText + arrow + d.name;
                r.canAdd = virt::childAllowed (d.kind, virt::NodeKind::folder);
                out.push_back (std::move (r));
            }
        }

    bool any = false;
    const auto tree = [&] (virt::Area area)
    {
        const auto& rows = model.areaRows (area);
        const auto shown = virt::placeRows (rows, search);
        std::vector<std::string> way;                       // by depth: the path of the row, itself included
        std::size_t next = 0;
        for (const auto& p : shown)
        {
            for (; next <= p.index; ++next)
            {
                const auto& r = rows[next];
                way.resize (std::min (way.size(), (std::size_t) std::max (1, r.depth) - 1));
                const auto above = way.empty() ? r.pathText : way.back();
                way.push_back (above.empty() ? r.name : above + arrow + r.name);
            }
            const auto& r = rows[p.index];
            Picker::Row row { K::place, r.name, r.depth == 1 ? r.pathText : std::string(), r.id.value, drawIcon (r.icon, r.kind, r.colour) };
            row.depth = r.depth;
            row.divider = ! virt::holdsItems (r.kind);
            row.canAdd = virt::childAllowed (r.kind, virt::NodeKind::folder);
            row.open = ! r.collapsed;
            row.path = way.back();
            row.match = p.match;
            if (r.colour && row.divider) row.colour = juce::Colour::fromString ("ff" + juce::String (r.colour->substr (1)));
            out.push_back (std::move (row));
            any = true;
        }
        return ! shown.empty();
    };
    out.push_back ({ K::heading, "Groups", {}, 0, {} });
    if (! tree (virt::Area::groups))
    {
        if (search.empty()) out.push_back ({ K::message, "No dividers yet.", {}, 0, {} });
        else out.pop_back();
    }
    if (search.empty()) out.push_back ({ K::createDivider, "New divider with a folder\u2026", {}, 0, {} });
    std::int64_t number = 0;
    for (const auto& [area, title] : { std::pair { virt::Area::collections, "Collections" }, { virt::Area::packBuilder, "Pack projects" } })
    {
        Picker::Row section { K::section, title, {}, --number, {} };
        section.open = false;                               // the person opens them; the place chosen now is always in view
        out.push_back (std::move (section));
        if (tree (area)) continue;
        if (! search.empty()) { out.pop_back(); continue; }
        Picker::Row none { K::message, area == virt::Area::collections ? "No collections yet." : "No pack projects yet.", {}, 0, {} };
        none.depth = 1;
        out.push_back (std::move (none));
    }
    if (search.empty()) return out;

    // what is typed can be the name of a new folder, in any divider; those whose own name has the first typed word come first
    if (! any) out.push_back ({ K::message, "Nothing has that name.", {}, 0, {} });
    out.push_back ({ K::heading, "Create", {}, 0, {} });
    const auto firstWord = juce::String::fromUTF8 (search.c_str()).upToFirstOccurrenceOf (" ", false, false);
    std::vector<const virt::AreaRow*> dividers;
    for (const auto& r : model.areaRows (virt::Area::groups)) if (r.kind == virt::NodeKind::group && r.depth == 1) dividers.push_back (&r);
    std::stable_partition (dividers.begin(), dividers.end(), [&] (const auto* d) { return juce::String::fromUTF8 (d->name.c_str()).containsIgnoreCase (firstWord); });
    for (std::size_t i = 0; i < dividers.size() && i < 50; ++i)
    {
        Picker::Row r { K::create, "New folder " + inQuotes (search), "in " + dividers[i]->name, dividers[i]->id.value, {} };
        r.path = dividers[i]->name;
        out.push_back (std::move (r));
    }
    out.push_back ({ K::createDivider, "New divider with a folder\u2026", {}, 0, {} });
    return out;
}

void EditorHost::connectSaveAndAdd()
{
    auto& s = window.saveAndAdd();
    s.onName = [this] (const std::string&) { done.reset(); showSaveAndAdd(); };
    s.onClear = [this] { clearPlace(); };
    s.onSave = [this] { if (auto why = saveAndAddNow()) { done = Section::State::Done { *why, true }; showSaveAndAdd(); } };
    s.onUndo = [this] { undoSaveAndAdd(); };
    s.onShow = [this]
    {
        if (! addedThere() || ! onShowThere) return;
        const auto show = [f = onShowThere, node = added->node, item = added->item] { f (node, item); };
        if (! docked()) { show(); return; }
        // inside the main window the editor lies over the list that is to be shown: it closes, asking first as Close does
        juce::Component::SafePointer<EditorHost> safe (this);
        askToSave ([safe, show] (bool proceed)
        {
            if (! proceed || safe == nullptr) return;
            safe->leaveDock();
            if (safe->onClosed) safe->onClosed (safe.getComponent());
            show();
        });
    };
    auto& p = window.placePicker();
    p.rowsFor = [this] (const std::string& search) { return placeRows (search); };
    p.folderIcon = drawIcon (std::nullopt, virt::NodeKind::folder);
    p.dividerIcon = drawIcon (std::nullopt, virt::NodeKind::group);
    p.current = [this]
    {
        Picker::Choice c;
        if (to && to->node) c.node = to->node->value;
        else if (to && to->create) { c.parent = to->create->parent ? to->create->parent->value : 0; c.names = to->create->names; }
        return c;
    };
    p.refuse = [this] (std::int64_t parent, const std::vector<std::string>& names)
    {
        virt::Destination d;
        d.create = virt::NewFolder { parent != 0 ? std::optional (virt::NodeId { parent }) : std::nullopt, names };
        const auto ok = virt::checkDestination (model.organisation(), d);
        return ok ? std::string() : ok.error().message;
    };
    p.onPlace = [this] (std::int64_t node, const std::string&, const std::string&) { choosePlace (node); };
    p.onCreate = [this] (std::int64_t divider, std::vector<std::string> names)
    {
        chooseNewFolder (divider != 0 ? std::optional<std::int64_t> (divider) : std::nullopt, std::move (names));
        if (std::exchange (saveOnCreate, false))
            if (auto why = saveAndAddNow()) { done = Section::State::Done { *why, true }; showSaveAndAdd(); }
    };
    p.onClosed = [this, closed = p.onClosed] { saveOnCreate = false; if (closed) closed(); };
    window.onOpenVariation = [this] (std::int64_t id) { if (onOpenVariation) onOpenVariation (id, ! unsaved()); };
    window.onPlacement = [this]
    {
        prefersWindow = docked();
        setDocked (! docked());
        if (onPlacementChosen) onPlacementChosen();
    };
    readVariations();
    // the place used last is offered; nothing goes there without a press of the button
    if (auto recent = virt::recentDestinations (model.organisation()); recent)
        for (const auto& d : *recent) if (d.holdsItems) { setPlace ({ d.id, std::nullopt }); break; }
    s.setName (freeName (doc->virtualSample() ? doc->name() : doc->name() + "_edit"));
    organisationSeen = model.organisation().undoTopId().value_or (0);
    changesSeen = model.changes();
    showSaveAndAdd();
}

void EditorHost::readVariations()
{
    variations.clear();
    if (auto of = editor::RecipeStore (model.database()).virtualSamplesOf (doc->source().sampleId))
        for (const auto& v : *of) variations.push_back ({ v.id, v.name });
}

std::string EditorHost::freeName (const std::string& given) const
{
    auto lower = [] (const std::string& s) { return juce::String::fromUTF8 (s.c_str()).trim().toLowerCase(); };
    auto taken = [&] (const std::string& n) { return std::any_of (variations.begin(), variations.end(), [&] (const auto& v) { return lower (v.name) == lower (n); }); };
    if (! taken (given)) return given;
    // "Amen 2" becomes "Amen 3" when there is an "Amen"; the 3 of "Amen up 3" is part of the name: "Amen up 3 2"
    const auto shorter = withoutNumber (given);
    const auto base = taken (shorter) ? shorter : given;
    for (int i = 2;; ++i)
        if (const auto n = base + " " + std::to_string (i); ! taken (n)) return n;
}

void EditorHost::setPlace (virt::Destination d)
{
    to = std::move (d);
    toShown = {};
    auto& org = model.organisation();
    auto text = [&] (virt::NodeId id) -> std::pair<std::string, std::string>
    {
        auto l = org.label (id);
        return l ? std::make_pair (l->display(), l->pathText()) : std::make_pair (std::string ("(removed)"), std::string());
    };
    if (to->node)
    {
        std::tie (toShown.name, toShown.path) = text (*to->node);
        const auto info = org.node (*to->node);
        toShown.icon = drawIcon (info ? info->icon : std::nullopt, info ? info->kind : virt::NodeKind::folder, info ? info->colour : std::nullopt);
    }
    else if (to->create)
    {
        toShown.isNew = true;
        toShown.name = to->create->names.back();
        if (to->create->parent)
        {
            const auto [name, path] = text (*to->create->parent);
            toShown.path = path.empty() ? name : path + " \u203a " + name;
        }
        for (std::size_t i = 0; i + 1 < to->create->names.size(); ++i) toShown.path += (toShown.path.empty() ? "" : " \u203a ") + to->create->names[i];
    }
}

void EditorHost::choosePlace (std::int64_t node)
{
    done.reset();
    setPlace ({ virt::NodeId { node }, std::nullopt });
    showSaveAndAdd();
}

void EditorHost::chooseNewFolder (std::optional<std::int64_t> divider, std::vector<std::string> names)
{
    done.reset();
    virt::NewFolder f;
    if (divider) f.parent = virt::NodeId { *divider };
    f.names = std::move (names);
    setPlace ({ std::nullopt, std::move (f) });
    showSaveAndAdd();
}

void EditorHost::clearPlace()
{
    done.reset();
    to.reset();
    showSaveAndAdd();
}

editor::SaveAndAddRequest EditorHost::addRequest()
{
    editor::SaveAndAddRequest rq { doc->controller().recipe(), doc->source().sampleId, window.saveAndAdd().name(), to.value_or (virt::Destination {}), {} };
    if (! doc->controller().session().sliceMarkers().empty())
    {
        rq.markers = markersToStore (false);
        const auto& region = rq.recipe.region;
        rq.markers.erase (std::remove_if (rq.markers.begin(), rq.markers.end(), [&] (const auto& m) { return m.startFrame < region.startFrame || m.startFrame >= region.endFrame; }), rq.markers.end());
    }
    return rq;
}

std::vector<std::int64_t> EditorHost::markerFrames() const
{
    std::vector<std::int64_t> f;
    for (const auto& m : doc->controller().session().sliceMarkers()) f.push_back (m.frame);
    return f;
}

void EditorHost::showSaveAndAdd()
{
    ++addShows;
    Section::State s;
    s.done = done;
    const std::string independent = "Makes a new, independent edited sample. The original and other versions stay as they are.";
    if (to)
    {
        s.place = toShown;
        const auto plan = editor::planSaveAndAdd (model.organisation(), addRequest());
        if (! plan) s.unavailable = plan.error().message;
        else if (plan->alreadyThere) s.unavailable = "Nothing is edited yet, and the original is in " + inQuotes (toShown.name) + " already.";
        else if (plan->addsOriginal) s.note = "Nothing is edited yet. This adds the original itself.";
        else if (plan->numberAdded) s.note = inQuotes (toShown.name) + " has that name already. This one is saved as " + inQuotes (plan->name) + ".";
        else if (toShown.isNew && plan->existingNames == to->create->names.size()) s.note = "There is a folder with that name already. This makes a second one.";
        else s.note = independent;
    }
    else if (editor::changesNothing (doc->controller().recipe()) && markerFrames().empty()) s.unavailable = "Nothing is edited yet, so there is nothing to save.";
    else if (juce::String::fromUTF8 (window.saveAndAdd().name().c_str()).trim().isEmpty()) s.unavailable = "Type a name first.";
    else s.note = independent;
    if (s.done && s.done->undo) s.done->undo = addedIsLastStep();
    if (s.done && s.done->show) s.done->show = onShowThere != nullptr;
    window.saveAndAdd().setState (std::move (s));
}

bool EditorHost::addedIsLastStep() const
{
    // number and label are given again after an undo: what the step made must be there too (D-63)
    return added && added->step && model.organisation().undoTopId() == added->step && model.undoLabel() == added->stepLabel && addedThere();
}

bool EditorHost::addedThere() const
{
    if (! added) return false;
    if (added->itemId == 0) return true;                 // the original was in the folder before: nothing was made
    try
    {
        auto s = model.database().prepare ("SELECT 1 FROM collection_items i LEFT JOIN virtual_samples v ON v.id = i.virtual_id WHERE i.id = ?1"
                                           " AND ((?2 <> 0 AND i.virtual_id = ?2 AND v.uuid = ?3 AND v.trashed_at IS NULL) OR (?2 = 0 AND i.sample_id = ?4))");
        s.bind (1, added->itemId).bind (2, added->virtualId).bind (3, added->uuid).bind (4, doc->source().sampleId);
        return s.step();
    }
    catch (const std::exception&) { return false; }
}

void EditorHost::showSaveAndAddSoon()
{
    done.reset();
    const int wanted = ++addShows;
    juce::Timer::callAfterDelay (150, [safe = juce::Component::SafePointer<EditorHost> (this), wanted] { if (safe != nullptr && safe->addShows == wanted) safe->showSaveAndAdd(); });
}

std::optional<std::string> EditorHost::saveAndAddNow()
{
    if (auto why = model.writesBlocked()) return *why;
    const auto name = juce::String::fromUTF8 (window.saveAndAdd().name().c_str()).trim().toStdString();
    if (! to)
    {
        if (editor::changesNothing (doc->controller().recipe()) && markerFrames().empty()) return std::string ("Nothing is edited yet, so there is nothing to save.");
        if (auto why = saveAsNow (name, true)) return why;
        done = Section::State::Done { "Saved " + inQuotes (name) + " without a folder. Open the original to find it again." };
        readVariations();
        window.saveAndAdd().setName (freeName (name));
        showIdentity();
        showSaveAndAdd();
        return std::nullopt;
    }
    auto rq = addRequest();
    const auto plan = editor::planSaveAndAdd (model.organisation(), rq);
    if (! plan) return plan.error().message;
    if (! plan->addsOriginal) rq.name = plan->name;      // with the number that was shown
    std::optional<editor::SavedAndAdded> out;
    std::string why;
    const virt::WriteGuard guard = [this] { return model.writesBlocked(); };
    const bool ok = model.organise ("Could not save and add", [&]() -> Result<void>
    {
        auto r = editor::saveAndAdd (model.organisation(), guard, rq);
        if (! r) { why = r.error().message; return r.error(); }
        out = *r;
        return {};
    });
    if (! ok || ! out) return why.empty() ? model.writesBlocked().value_or ("It was refused.") : why;
    setPlace ({ out->node, std::nullopt });              // a folder just made is the place now
    Added a;
    a.node = out->node.value;
    a.virtualId = out->variation ? out->variation->id : 0;
    a.item = out->variation ? virt::ItemRef { virt::ItemRef::Kind::virtualSample, out->variation->id } : virt::ItemRef { virt::ItemRef::Kind::sample, rq.sourceSampleId };
    a.step = model.organisation().undoTopId();
    a.stepLabel = model.undoLabel();
    a.itemId = out->itemId;
    a.recipeHash = doc->controller().session().recipeHash();
    a.markers = markerFrames();
    if (out->variation) { a.uuid = out->variation->uuid; kept.emplace_back (out->variation->id, out->variation->uuid); }
    added = a;
    addedShown = true;
    const auto where = (toShown.path.empty() ? "" : toShown.path + " \u203a ") + toShown.name;
    done = Section::State::Done { (plan->addsOriginal ? "Added the original to " : "Saved " + inQuotes (rq.name) + " in ") + where + ".", false, true, out->itemId != 0 };
    readVariations();
    if (! plan->addsOriginal) window.saveAndAdd().setName (freeName (name));
    organisationSeen = a.step.value_or (0);
    changesSeen = model.changes();
    showIdentity();
    showSaveAndAdd();
    return std::nullopt;
}

void EditorHost::undoSaveAndAdd()
{
    if (! addedIsLastStep()) { showSaveAndAdd(); return; }
    const auto step = added->step;
    model.undo();
    if (model.organisation().undoTopId() == step) return;       // refused; the main window's status says why
    watchOrganisation();
    done = Section::State::Done { "Undone. The folder is as it was; the edit is still here." };
    showSaveAndAdd();
}

void EditorHost::watchOrganisation()
{
    const auto now = model.organisation().undoTopId().value_or (0);
    // For the display only: whether something is saved is asked where it is needed (unsaved(), D-63).
    const bool there = addedThere();
    if (now == organisationSeen && changesSeen == model.changes() && there == addedShown && unsaved() == unsavedShown) return;
    organisationSeen = now;
    changesSeen = model.changes();
    doc->readAgain();                                                         // renamed in the main window, or another version
    takeSavedState();
    readVariations();
    if (to)
    {
        const auto needed = to->node ? to->node : to->create->parent;
        if (needed && ! model.organisation().node (*needed)) to.reset();      // gone
        else setPlace (*to);                                                  // renamed or moved
    }
    if (docked()) refreshSliceLinks();
    if (there != std::exchange (addedShown, there)) done.reset();        // undone or redone: what the section said is no longer so
    showIdentity();
    showSaveAndAdd();
}

} // namespace sv::gui

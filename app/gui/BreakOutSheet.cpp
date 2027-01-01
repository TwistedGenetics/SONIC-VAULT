#include "BreakOutSheet.h"
#include "sv/core/Util.h"

namespace sv::gui {

using namespace breakui;
using editor::gui::drawText;
using editor::gui::measureText;
using Q = breaks::BreakOutQuestion;

std::filesystem::path BreakOutSheet::lastFolder;

BreakOutSheet::BreakOutSheet (ExportHost& h, Q::Facts facts, breaks::BreakOutRequest q, std::vector<std::filesystem::path> roots)
    : host (h), state (std::move (facts), Q::lookOnDisk (std::move (roots))), request (std::move (q))
{
    setOpaque (true);
    setWantsKeyboardFocus (true);
    setFocusContainerType (FocusContainerType::keyboardFocusContainer);
    setTitle ("Break Out");
    for (juce::Component* c : { static_cast<juce::Component*> (&choose), static_cast<juce::Component*> (&name), static_cast<juce::Component*> (&cancel), static_cast<juce::Component*> (&primary) })
    {
        addAndMakeVisible (c);
        c->addKeyListener (&keys);
    }
    choose.setText ("Choose\u2026", "Choose the place for the new folder");
    choose.onPress = [this] { did (Q::Action::choose); };
    cancel.onPress = [this] { did (Q::Action::cancel); };
    primary.onPress = [this] { pressPrimary(); };
    name.setText (u (state.name()), false);
    name.onTextChange = [this] { state.setName (name.getText().toStdString()); update(); };
    askFolder = [this] (std::function<void (std::filesystem::path)> then)
    {
        chooser = std::make_unique<juce::FileChooser> ("Choose the place for the new folder", lastFolder.empty() ? juce::File::getSpecialLocation (juce::File::userMusicDirectory) : juce::File (u (pathToUtf8 (lastFolder))), "");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [then] (const juce::FileChooser& fc)
        {
            const auto f = fc.getResult();
            then (f == juce::File() ? std::filesystem::path() : utf8ToPath (f.getFullPathName().toStdString()));
        });
    };
    reveal = [] (const std::filesystem::path& p) { juce::File (u (pathToUtf8 (p))).revealToUser(); };
    if (! lastFolder.empty()) state.setFolder (lastFolder);
    update();
}

BreakOutSheet::~BreakOutSheet()
{
    stopTimer();
    if (token) token->cancel();                                 // whole or not there: what was begun is taken away by the job itself
}

void BreakOutSheet::setFolder (const std::filesystem::path& p)
{
    state.setFolder (p);
    if (state.state() != Q::State::insideLibrary && state.state() != Q::State::folderMissing) lastFolder = p;      // a refused place is not offered again
    if (page == Page::failed) page = Page::asking;
    update();
}

void BreakOutSheet::chooseFolder()
{
    name.grabKeyboardFocus();                                   // the system gives the keyboard back to what had it before its window, and may do so after the answer below
    askFolder ([safe = juce::Component::SafePointer<BreakOutSheet> (this)] (std::filesystem::path p)
    {
        if (safe == nullptr) return;
        if (! p.empty()) safe->setFolder (p);                   // empty: Cancel
        safe->name.grabKeyboardFocus();
        for (const int ms : { 100, 400 })                       // or to the editor's window behind this screen, whose keys play
            juce::Timer::callAfterDelay (ms, [safe] { if (safe != nullptr && ! safe->hasKeyboardFocus (true) && safe->getTopLevelComponent()->hasKeyboardFocus (true)) safe->focusFirst(); });
    });
}

void BreakOutSheet::focusFirst()
{
    if (page != Page::asking && page != Page::failed) { if (page == Page::writing) cancel.grabKeyboardFocus(); else primary.grabKeyboardFocus(); }
    else if (state.folder().empty()) choose.grabKeyboardFocus();
    else name.grabKeyboardFocus();
}

std::vector<std::pair<std::string, juce::Component*>> BreakOutSheet::controls()
{
    std::vector<std::pair<std::string, juce::Component*>> all;
    if (choose.isVisible()) all.push_back ({ "Choose", &choose });
    if (name.isEnabled()) all.push_back ({ "Name of the new folder", &name });
    if (cancel.isVisible()) all.push_back ({ cancel.text(), &cancel });
    if (primary.isVisible()) all.push_back ({ primary.text(), &primary });
    return all;
}

void BreakOutSheet::update()
{
    const bool asking = page == Page::asking || page == Page::failed;
    choose.setVisible (asking);
    name.setReadOnly (! asking);
    name.setEnabled (asking);
    cancel.setVisible (true);
    cancel.setText (page == Page::writing ? "Stop" : page == Page::written ? "Show Folder" : "Cancel");
    primary.setVisible (page != Page::writing);
    primary.setText (page == Page::written ? "Done" : state.primaryText());
    primary.setAvailable (page == Page::written || state.primaryEnabled());
    primary.setTooltip (primary.isAvailable() ? juce::String() : u (state.messageLead().empty() ? state.message() : state.messageLead()));
    resized();
    repaint();
}

void BreakOutSheet::did (Q::Action a)
{
    switch (a)
    {
        case Q::Action::choose: chooseFolder(); return;
        case Q::Action::cancel:
            if (page == Page::writing) { if (token) token->cancel(); return; }        // the job says when it has stopped
            if (page == Page::written) { reveal (folder); return; }
            if (onDone) onDone();
            return;
        case Q::Action::write: write(); return;
        case Q::Action::done:
        {
            name.setText (u (state.name()), false);
            page = Page::asking;
            update();
            return;
        }
        case Q::Action::none: update(); return;
    }
}

void BreakOutSheet::pressPrimary()
{
    if (page == Page::writing) return;
    if (page == Page::written) { if (onDone) onDone(); return; }
    did (state.key (Q::Part::primary, Q::Key::press));
}

void BreakOutSheet::write()
{
    auto service = host.service();
    if (! service) { outcome = { false, false, "Nothing was written.", host.openError() }; page = Page::failed; update(); return; }
    auto q = request;
    q.folderName = state.name();
    q.destination = state.folder();
    token = std::make_shared<contracts::CancelToken>();
    progress = std::make_shared<exp::ExportProgress>();
    progress->total = q.slices.size();
    host.track (token);
    page = Page::writing;
    update();
    cancel.grabKeyboardFocus();
    startTimerHz (10);
    juce::Component::SafePointer<BreakOutSheet> safe (this);
    host.appModel().startWorker ([service, q, safe, stop = token, count = progress, alive = host.appModel().aliveFlag()]
    {
        auto r = std::make_shared<Result<exp::ExportOutcome>> (Error { exp::errc::cancelled, "Stopped." });
        if (auto p = breaks::prepareBreakOut (*service, q); ! p) *r = p.error();
        else if (! p->prepared.canExport()) *r = Error { p->prepared.preflight.status.code == exp::errc::destinationExists ? exp::errc::destinationExists : exp::errc::invalidPlan, p->prepared.blockers.front() };
        else *r = breaks::runBreakOut (*service, *p, *stop, *count);
        juce::MessageManager::callAsync ([r, safe, alive] { if (alive->load() && safe != nullptr) safe->finished (r); });
    });
}

void BreakOutSheet::finished (std::shared_ptr<Result<exp::ExportOutcome>> r)
{
    stopTimer();
    token.reset();
    outcome = breaks::resultOf (*r);
    page = outcome.ok ? Page::written : Page::failed;
    if (outcome.ok) folder = (*r)->report.target; else state.lookAgain();
    update();
    primary.grabKeyboardFocus();
    if (auto* h = getAccessibilityHandler()) h->postAnnouncement (u (outcome.lead + " " + outcome.text), juce::AccessibilityHandler::AnnouncementPriority::high);
}

void BreakOutSheet::timerCallback() { repaint(); }

// ---- keyboard
bool BreakOutSheet::takeKey (const juce::KeyPress& k, juce::Component& c)
{
    if (k.isKeyCode (juce::KeyPress::escapeKey))
    {
        if (page == Page::written) { if (onDone) onDone(); } else did (Q::Action::cancel);
        return true;
    }
    if (k.isKeyCode (juce::KeyPress::tabKey))
    {
        const auto all = controls();
        for (std::size_t i = 0; i < all.size(); ++i)
            if (all[i].second == &c) { all[(i + (k.getModifiers().isShiftDown() ? all.size() - 1 : 1)) % all.size()].second->grabKeyboardFocus(); return true; }
        focusFirst();
        return true;
    }
    if (&c == &name && k.isKeyCode (juce::KeyPress::returnKey)) { pressPrimary(); return true; }
    return false;
}

bool BreakOutSheet::keyPressed (const juce::KeyPress& k)
{
    if (k.isKeyCode (juce::KeyPress::escapeKey) || k.isKeyCode (juce::KeyPress::tabKey)) return takeKey (k, *this);
    return true;                                                // nothing goes to the views below: Space would play, Undo would change what is asked about
}

// ---- drawing
std::pair<std::vector<Words>, std::optional<Tones>> BreakOutSheet::note() const
{
    const auto& C = EdTheme::colours();
    if (page == Page::writing)
    {
        static const char* stages[] = { "Preparing", "Preparing", "Writing", "Reading back", "Finishing", "Finishing" };
        const int s = progress ? progress->stage.load() : 0;
        std::string t = stages[juce::jlimit (0, 5, s)];
        if (s == exp::ExportProgress::writing) t += " slice " + std::to_string (std::min (progress->done.load() + 1, progress->total.load())) + " of " + std::to_string (progress->total.load());
        return { { { t + "\u2026", EdWeight::semibold, C.ink } }, std::nullopt };
    }
    if (page == Page::written) return { { { outcome.lead + " ", EdWeight::bold, safe().ink }, { outcome.text, EdWeight::regular, safe().ink } }, safe() };
    if (page == Page::failed)
    {
        const auto t = outcome.cancelled ? warn() : danger();
        return { { { outcome.lead + " ", EdWeight::bold, t.ink }, { outcome.text, EdWeight::regular, t.ink } }, t };
    }
    if (state.isError())
    {
        const auto t = danger();
        return { { { state.messageLead() + " ", EdWeight::bold, t.ink }, { state.message(), EdWeight::regular, t.ink } }, t };
    }
    return { { { state.message(), EdWeight::regular, C.ink2 } }, std::nullopt };
}

void BreakOutSheet::resized()
{
    if (getWidth() <= 0) return;
    m = Metrics::of (getWidth());
    sheet = getLocalBounds().reduced (26, getHeight() < 640 ? 6 : 16);
    const int headH = 28 + (int) std::lround ((m.head + 5) * 1.3f);
    foot = sheet.withTop (sheet.getBottom() - m.ctl - 22);
    const auto two = sheet.withTop (sheet.getY() + headH).withBottom (foot.getY());
    const int half = (int) std::lround ((float) two.getWidth() / 2.12f);
    left = two.withWidth (half).reduced (22, 16);
    right = two.withLeft (two.getX() + half).reduced (22, 16);
    const int title = (int) std::lround (m.head * 1.2f);
    choose.setTextSize (m.body);
    cancel.setTextSize (m.body);
    primary.setTextSize (m.body);
    int y = left.getY() + title + 12;
    choose.setBounds (left.getRight() - choose.wanted(), y, choose.wanted(), m.ctl);
    place = { left.getX(), y, (choose.isVisible() ? choose.getX() - 10 : left.getRight()) - left.getX(), m.ctl };
    nameLabelY = y + m.ctl + 12;
    name.setBounds (left.getX(), nameLabelY + title + 12, left.getWidth(), m.ctl);
    name.setTextSize (m.head);
    const int fy = foot.getY() + (foot.getHeight() - m.ctl) / 2;
    const int pw = primary.wanted(), cw = cancel.wanted();
    primary.setBounds (foot.getRight() - 14 - pw, fy, pw, m.ctl);
    cancel.setBounds ((primary.isVisible() ? primary.getX() - 12 : foot.getRight() - 14) - cw, fy, cw, m.ctl);
}

void BreakOutSheet::paint (juce::Graphics& g)
{
    const auto& C = EdTheme::colours();
    g.fillAll (theme().colour (sv::gui::C::base).overlaidWith (theme().colour (sv::gui::C::scrim)));
    const auto all = sheet.toFloat();
    g.setColour (C.panel);
    g.fillRoundedRectangle (all, 12);
    g.setColour (C.line);
    g.drawRoundedRectangle (all.reduced (0.5f), 12, 1);
    const int bodyTop = left.getY() - 16;
    g.fillRect (sheet.getX(), bodyTop - 1, sheet.getWidth(), 1);
    g.fillRect (sheet.getX(), foot.getY(), sheet.getWidth(), 1);
    g.fillRect (right.getX() - 22, bodyTop, 1, foot.getY() - bodyTop);
    const auto headBox = juce::Rectangle<int>::leftTopRightBottom (sheet.getX() + 22, sheet.getY(), sheet.getRight() - 22, bodyTop).toFloat();
    const float big = m.head + 5, titleW = measureText ("Break Out", big, EdWeight::bold);
    drawText (g, "Break Out", headBox, big, EdWeight::bold, C.ink);
    drawText (g, state.heading(), headBox.withTrimmedLeft (titleW + 14), m.body, EdWeight::regular, C.ink2);
    const float title = std::round (m.head * 1.2f);
    const auto h2 = [&] (const juce::Rectangle<int>& col, float y, const std::string& s) { drawText (g, s, { (float) col.getX(), y, (float) col.getWidth(), title }, m.head, EdWeight::bold, C.ink); };

    // ---- where, name, sound, tempo
    h2 (left, (float) left.getY(), "Where");
    g.setColour (C.well);
    g.fillRoundedRectangle (place.toFloat(), 8);
    g.setColour (C.line);
    g.drawRoundedRectangle (place.toFloat().reduced (0.5f), 8, 1);
    drawText (g, state.folderText(), place.toFloat().reduced (13, 0), m.body, EdWeight::semibold, state.folder().empty() ? C.ink2 : C.ink);
    h2 (left, (float) nameLabelY, "Name of the new folder");
    float y = (float) name.getBottom() + 12;
    const float x = (float) left.getX(), w = (float) left.getWidth();
    {
        const auto [words, tones] = note();
        if (tones)
        {
            const float high = wrapWords (nullptr, words, 0, 0, w - 30, m.body) + 22;
            g.setColour (tones->bg);
            g.fillRoundedRectangle (x, y, w, high, 8);
            g.setColour (tones->border);
            g.drawRoundedRectangle (x + 0.5f, y + 0.5f, w - 1, high - 1, 8, 1);
            wrapWords (&g, words, x + 15, y + 11, w - 30, m.body);
            y += high + 12;
        }
        else y += wrapWords (&g, words, x, y, w, m.body) + 12;
    }
    h2 (left, y, "Sound");
    y += title + 12;
    y += wrapWords (&g, { { state.soundText(), EdWeight::regular, C.ink } }, x, y, w, m.body) + 12;
    h2 (left, y, "Tempo");
    y += title + 12;
    y += wrapWords (&g, { { state.tempoText(), EdWeight::regular, C.ink } }, x, y, w, m.body) + 4;
    wrapWords (&g, { { state.timing(), EdWeight::regular, C.ink2 } }, x, y, w, m.body);      // Review 13, ruling 6: said where grid slices are used

    // ---- what is written
    h2 (right, (float) right.getY(), "What is written");
    const auto files = state.lines();
    const float rowH = m.line();
    juce::Rectangle<float> tree ((float) right.getX(), (float) right.getY() + title + 12, (float) right.getWidth(), 26 + rowH * (float) files.size() + 9 * (float) (files.size() - 1));
    g.setColour (C.well);
    g.fillRoundedRectangle (tree, 8);
    g.setColour (C.line);
    g.drawRoundedRectangle (tree.reduced (0.5f), 8, 1);
    float ry = tree.getY() + 13;
    for (std::size_t i = 0; i < files.size(); ++i)
    {
        const juce::Rectangle<float> row (tree.getX() + 17, ry, tree.getWidth() - 34, rowH);
        const float what = measureText (files[i].what, m.body, EdWeight::regular) + 2;
        drawText (g, files[i].what, row.withLeft (row.getRight() - what), m.body, EdWeight::regular, C.ink2, juce::Justification::centredRight);
        const auto space = row.withTrimmedLeft (i == 0 ? 0.f : 22.f).withTrimmedRight (what + 14);
        const bool fits = files[i].shorter.empty() || measureText (files[i].name, m.body, EdWeight::regular) <= space.getWidth();
        drawText (g, fits ? files[i].name : files[i].shorter, space, m.body, i == 0 ? EdWeight::bold : EdWeight::regular, C.ink);
        ry += rowH + 9;
    }
    ry = tree.getBottom() + 12;
    const float rx = tree.getX(), rw = tree.getWidth();
    ry += wrapWords (&g, { { "In Ableton", EdWeight::bold, C.ink } }, rx, ry, rw, m.body) + 7;
    for (const auto& s : state.abletonSteps()) ry += wrapWords (&g, { { s, EdWeight::regular, C.ink } }, rx, ry, rw, m.body) + 7;
    ry += wrapWords (&g, { { "The SFZ file is for samplers that read SFZ.", EdWeight::regular, C.ink2 } }, rx, ry, rw, m.body) + 12;
    const auto t = warn();
    const std::vector<Words> notTried { { "Not tried yet", EdWeight::bold, t.ink }, { " in Ableton or in an SFZ sampler.", EdWeight::regular, t.ink } };
    const float high = wrapWords (nullptr, notTried, 0, 0, rw - 30, m.body) + 22;
    g.setColour (t.bg);
    g.fillRoundedRectangle (rx, ry, rw, high, 8);
    g.setColour (t.border);
    g.drawRoundedRectangle (rx + 0.5f, ry + 0.5f, rw - 1, high - 1, 8, 1);
    wrapWords (&g, notTried, rx + 15, ry + 11, rw - 30, m.body);

    drawText (g, "Your source file is not changed.", { (float) foot.getX() + 14, (float) foot.getY(), (float) (cancel.getX() - foot.getX() - 28), (float) foot.getHeight() }, m.body, EdWeight::regular, C.ink2);
}

} // namespace sv::gui

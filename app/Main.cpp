// SONIC-VAULT application shell (JUCE 8). Also provides a headless screenshot mode used for the
// GUI baselines (ADR-0008): SonicVault --screenshot OUTDIR --db FILE --peaks FILE [--select NAME].
#include "gui/AppModel.h"
#include "gui/LookAndFeel.h"
#include "gui/MainComponent.h"
#include "gui/Theme.h"
#include "sv/core/Log.h"
#include "sv/core/Util.h"
#include "sv/db/Database.h"
#include "sv/platform/Platform.h"
#include <juce_audio_utils/juce_audio_utils.h>

namespace fs = std::filesystem;
using namespace sv::gui;

namespace {

juce::String argValue (const juce::StringArray& args, const juce::String& name, const juce::String& fallback = {})
{
    const int i = args.indexOf (name);
    return i >= 0 && i + 1 < args.size() ? args[i + 1] : fallback;
}

/** Renders the main window offscreen at the mockup's reference size, in each browser view. */
int runScreenshots (const juce::StringArray& args)
{
    const fs::path out = argValue (args, "--screenshot").toStdString();
    fs::create_directories (out);
    AppModel::Options o;
    o.database = argValue (args, "--db").toStdString();
    o.peaks = argValue (args, "--peaks").toStdString();
    o.audio = false;
    o.watchFolders = false;
    AppModel model (o);
    MainComponent main (model);
    main.setSize (1600, 1000);
    const float scale = argValue (args, "--scale", "1").getFloatValue();
    const auto select = argValue (args, "--select").toStdString();
    auto shot = [&] (const std::string& name)
    {
        main.refreshAll();
        auto image = main.createComponentSnapshot (main.getLocalBounds(), true, scale);
        juce::File file (juce::String ((out / (name + ".png")).string()));
        file.deleteFile();
        juce::FileOutputStream stream (file);
        juce::PNGImageFormat png;
        if (! stream.openedOk() || ! png.writeImageToStream (image, stream)) { std::fprintf (stderr, "cannot write %s\n", name.c_str()); return false; }
        std::printf ("wrote %s\n", file.getFullPathName().toRawUTF8());
        return true;
    };
    bool ok = true;
    const char* views[] = { "list", "compact", "waveforms", "grid", "cards" };
    if (! select.empty()) model.selectBySubstring (select);
    for (int v : { 3, 0, 2, 4, 1 })
    {
        model.setView ((View) v);
        if (! select.empty()) model.selectBySubstring (select);
        ok = shot (std::string ("main-") + views[v]) && ok;
    }
    model.setView (View::grid);
    main.inspector().setTab (1);
    ok = shot ("main-grid-analysis") && ok;
    main.inspector().setTab (0);
    const auto query = argValue (args, "--query");
    if (query.isNotEmpty())
    {
        main.topBar().searchField().setText (query, false);   // listeners are asynchronous; apply directly
        model.setQueryText (query);
        main.topBar().resized();
        if (! select.empty()) model.selectBySubstring (select);
        ok = shot ("main-grid-search") && ok;
    }
    return ok ? 0 : 1;
}

class PreferencesPanel final : public juce::Component
{
public:
    explicit PreferencesPanel (AppModel& m) : model (m)
    {
        if (auto* devices = model.audioDevices())
        {
            selector = std::make_unique<juce::AudioDeviceSelectorComponent> (*devices, 0, 0, 2, 2, true, false, true, false);
            addAndMakeVisible (*selector);
        }
        naming.setButtonText ("Show middle C (MIDI 60) as C4 instead of C3");
        naming.setToggleState (model.c4IsMiddleC(), juce::dontSendNotification);
        naming.onClick = [this] { model.setC4IsMiddleC (naming.getToggleState()); };
        addAndMakeVisible (naming);
        setSize (560, selector ? 420 : 60);
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (8);
        naming.setBounds (r.removeFromBottom (32));
        if (selector) selector->setBounds (r);
    }
private:
    AppModel& model;
    std::unique_ptr<juce::AudioDeviceSelectorComponent> selector;
    juce::ToggleButton naming;
};

class MainWindow final : public juce::DocumentWindow, public juce::MenuBarModel
{
public:
    MainWindow (const juce::String& name, AppModel& m)
        : DocumentWindow (name, theme().colour (C::base), DocumentWindow::allButtons), model (m)
    {
        setUsingNativeTitleBar (true);
        content = std::make_unique<MainComponent> (model);
        setContentNonOwned (content.get(), false);
        setResizable (true, true);
        setResizeLimits (1200, 760, 10000, 10000);
        centreWithSize (1600, 1000);
#if JUCE_MAC
        juce::MenuBarModel::setMacMainMenu (this);
#else
        setMenuBar (this);
#endif
        setVisible (true);
        content->browser().grabKeyboardFocus();
    }
    ~MainWindow() override
    {
#if JUCE_MAC
        juce::MenuBarModel::setMacMainMenu (nullptr);
#else
        setMenuBar (nullptr);
#endif
    }
    void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }

    juce::StringArray getMenuBarNames() override { return { "File", "View", "Library" }; }
    juce::PopupMenu getMenuForIndex (int index, const juce::String&) override
    {
        juce::PopupMenu m;
        if (index == 0)
        {
            m.addItem (1, juce::String::fromUTF8 ("Add Library Folder\xE2\x80\xA6"));
            m.addItem (6, juce::String::fromUTF8 ("Back Up Database\xE2\x80\xA6"));
            m.addSeparator();
            m.addItem (7, juce::String::fromUTF8 ("Audio, MIDI and Preferences\xE2\x80\xA6"));
        }
        else if (index == 1)
        {
            const char* names[] = { "List", "Compact list", "Waveforms", "Grid", "Cards" };
            for (int i = 0; i < 5; ++i) m.addItem (20 + i, names[i], true, (int) model.currentView() == i);
        }
        else
        {
            m.addItem (2, "Rescan New and Changed Files");
            m.addItem (3, "Full Rescan (re-analyse everything)");
            m.addItem (4, model.analysisPaused() ? "Resume Analysis" : "Pause Analysis");
            m.addItem (5, juce::String::fromUTF8 ("Library Health Report\xE2\x80\xA6"));
        }
        return m;
    }
    void menuItemSelected (int id, int) override
    {
        if (id >= 20 && id < 25) { model.setView ((View) (id - 20)); return; }
        switch (id)
        {
            case 1:
                chooser = std::make_unique<juce::FileChooser> ("Choose a sample library folder (it will only be read)", juce::File(), "");
                chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [this] (const juce::FileChooser& fc)
                {
                    const auto f = fc.getResult();
                    if (f == juce::File()) return;
                    try { model.addLibrary (f.getFullPathName().toStdString()); content->refreshAll(); }
                    catch (const std::exception& e)
                    { juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Could not add the folder", e.what()); }
                });
                break;
            case 2: model.rescan (false); break;
            case 3: model.rescan (true); break;
            case 4: model.pauseAnalysis (! model.analysisPaused()); break;
            case 5: juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Library health", juce::String (model.healthText())); break;
            case 6:
                chooser = std::make_unique<juce::FileChooser> ("Save a database backup", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("sonic-vault-backup.sqlite"), "*.sqlite");
                chooser->launchAsync (juce::FileBrowserComponent::saveMode, [this] (const juce::FileChooser& fc)
                {
                    const auto f = fc.getResult();
                    if (f == juce::File()) return;
                    try { model.database().backupTo (f.getFullPathName().toStdString()); }
                    catch (const std::exception& e) { juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Backup failed", e.what()); }
                });
                break;
            case 7: showPreferences(); break;
            default: break;
        }
    }

private:
    void showPreferences()
    {
        juce::DialogWindow::LaunchOptions o;
        o.content.setOwned (new PreferencesPanel (model));
        o.dialogTitle = "Audio, MIDI and Preferences";
        o.dialogBackgroundColour = theme().colour (C::panel);
        o.useNativeTitleBar = true;
        o.resizable = false;
        o.launchAsync();
    }

    AppModel& model;
    std::unique_ptr<MainComponent> content;
    std::unique_ptr<juce::FileChooser> chooser;
};

} // namespace

class SonicVaultApplication final : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return SV_PRODUCT_NAME; }
    const juce::String getApplicationVersion() override { return SV_VERSION; }
    bool moreThanOneInstanceAllowed() override { return false; }

    void initialise (const juce::String& commandLine) override
    {
        auto args = juce::StringArray::fromTokens (commandLine, true);
        for (auto& a : args) a = a.unquoted();
        Theme::loadDefault();
        lookAndFeel = std::make_unique<ModularLookAndFeel>();
        juce::LookAndFeel::setDefaultLookAndFeel (lookAndFeel.get());
        if (args.contains ("--screenshot"))
        {
            int rc = 1;
            try { rc = runScreenshots (args); }
            catch (const std::exception& e) { std::fprintf (stderr, "screenshot failed: %s\n", e.what()); }
            setApplicationReturnValue (rc);
            quit();
            return;
        }
        try
        {
            const fs::path data = sv::platform::appDataFolder();
            fs::create_directories (data);
            sv::log::setFile (data / "sonic-vault.log");
            AppModel::Options o;
            o.database = data / "library.sqlite";
            o.peaks = sv::platform::cacheFolder() / "peaks.sqlite";
            model = std::make_unique<AppModel> (o);
            window = std::make_unique<MainWindow> (getApplicationName(), *model);
        }
        catch (const std::exception& e)
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "SONIC-VAULT could not open its library database",
                                                    juce::String (e.what()) + "\n\nNothing has been changed. The database is in your Application Support folder.",
                                                    "Quit", nullptr, juce::ModalCallbackFunction::create ([] (int) { juce::JUCEApplication::quit(); }));
        }
    }
    void shutdown() override
    {
        window.reset();
        model.reset();
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
        lookAndFeel.reset();
        Theme::releaseResources();   // drawables and typefaces must not outlive JUCE (static destruction)
    }
    void systemRequestedQuit() override { quit(); }

private:
    std::unique_ptr<ModularLookAndFeel> lookAndFeel;
    std::unique_ptr<AppModel> model;
    std::unique_ptr<MainWindow> window;
};

START_JUCE_APPLICATION (SonicVaultApplication)

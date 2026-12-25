#pragma once
// D-61, stream S: Save & Add in the real main window, used as a person uses it (D-59 section 5.7, the mandatory scenario; steps 7 to 13
// of the approved mock-up). The mouse and the keys go in through the windows' peers. The app is closed and started again in between.
//   SonicVault --save-add-selftest OUTDIR
#include "AppModel.h"
#include "EditorHost.h"
#include "ExportSheets.h"
#include "MainComponent.h"
#include <filesystem>
#include <functional>
#include <memory>

namespace sv::gui {

class SaveAndAddSelfTest
{
public:
    /** The app's main window on a model, as the application makes it (MainWindow is Main.cpp's). */
    struct Window
    {
        std::unique_ptr<juce::DocumentWindow> window;
        MainComponent* main = nullptr;
        std::function<std::vector<EditorHost*>()> editors;
        std::function<ExportSheet* (exp::ExportScope)> showExport;
        std::function<void (std::int64_t sampleId, std::int64_t virtualId)> openEdited;     // as a double-click on an edited sample; only the saved-state test sets it
    };
    using MakeWindow = std::function<Window (AppModel&, const juce::File& settings)>;
    SaveAndAddSelfTest (std::filesystem::path out, MakeWindow make, std::function<void (int exitCode)> done);
    ~SaveAndAddSelfTest();
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace sv::gui

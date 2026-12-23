#pragma once
// D-61, stream L: the two sample lists in the real model and main window, used as a person uses them: the mouse and dragged
// files go in through the window's peer, so JUCE decides what is under the pointer and who has the keyboard.
//   SonicVault --lists-selftest OUTDIR
// It makes its own small libraries of generated files under OUTDIR. A worker thread runs the steps one after another; every
// step runs on the message thread, and between steps the application's own loop runs.
#include <filesystem>
#include <functional>
#include <memory>

namespace sv::gui {

class ListsSelfTest
{
public:
    ListsSelfTest (std::filesystem::path out, std::function<void (int exitCode)> done);
    ~ListsSelfTest();
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace sv::gui

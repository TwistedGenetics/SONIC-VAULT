#pragma once
// D-61, stream L: the two sample lists in the real model and main window, used as a person uses them: the mouse and dragged
// files go in through the window's peer, so JUCE decides what is under the pointer and who has the keyboard.
//   SonicVault --lists-selftest OUTDIR [--rows 100000]
// With --rows: instead of the checks, how long the message thread is held by each thing a person does, with that many catalogue
// rows and 5,000 folders of Groups (made up; no audio files).
// It makes its own small libraries of generated files under OUTDIR. A worker thread runs the steps one after another; every
// step runs on the message thread, and between steps the application's own loop runs.
#include <filesystem>
#include <functional>
#include <memory>

namespace sv::gui {

class ListsSelfTest
{
public:
    ListsSelfTest (std::filesystem::path out, int rows, std::function<void (int exitCode)> done);
    ~ListsSelfTest();
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace sv::gui

#pragma once
// D-61, stream G: the Groups tree in the real main window, used as a person uses it: mouse, keys, dragged samples and files go in
// through the window's peer. SonicVault --groups-selftest OUTDIR. It makes its own small library of generated files, and a second
// one with 5,000 folders for the times. Built like ListsSelfTest: a worker thread waits, every step runs on the message thread.
#include <filesystem>
#include <functional>
#include <memory>

namespace sv::gui {

class GroupsSelfTest
{
public:
    GroupsSelfTest (std::filesystem::path out, std::function<void (int exitCode)> done);
    ~GroupsSelfTest();
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace sv::gui

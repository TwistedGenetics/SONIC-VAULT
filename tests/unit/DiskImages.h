#pragma once
// Disk images for the macOS volume tests (SV-R38, SV-R42, SV-R44), made and attached with hdiutil.
//
// KI-72: "hdiutil detach -force" failed once with exit 16 (resource busy) in an SV-R44 test (Stream C's
// PR #5 run 46805947452). Before each detach, who has files open on the image is listed (lsof) and
// printed. This test process must hold nothing there: a file left open by a reader, the scanner, the
// waveform service or a bookmark resolution would be a product defect, and fails the test. A failed
// detach is tried again (at most five attempts, one second apart) only while every holder seen is a
// system process; otherwise it is not retried.
//
// Compiled on every non-Windows system (only macOS has hdiutil; the tests that attach images are macOS
// only), so the parsing and the retry rule are also tested on Linux.
#if ! defined(_WIN32)
#include <catch2/catch_test_macros.hpp>
#include "TestSupport.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <stdio.h>          // popen, pclose
#include <string>
#include <sys/wait.h>       // WIFEXITED, WEXITSTATUS
#include <thread>
#include <unistd.h>         // getpid
#include <vector>

namespace svtest {

struct VolumeHolder { long pid = 0; std::string command, fd, name; };

/** Parses `lsof -F pcfn` output: a "p" line starts a process, "c" names it, each "f" starts a file, "n" names it. */
inline std::vector<VolumeHolder> parseLsofFields (const std::string& out)
{
    std::vector<VolumeHolder> holders;
    long pid = 0;
    std::string command;
    std::size_t at = 0;
    while (at < out.size())
    {
        auto end = out.find ('\n', at);
        if (end == std::string::npos) end = out.size();
        const std::string line = out.substr (at, end - at);
        at = end + 1;
        if (line.empty()) continue;
        const std::string value = line.substr (1);
        switch (line[0])
        {
            case 'p': pid = std::strtol (value.c_str(), nullptr, 10); command.clear(); break;
            case 'c': command = value; break;
            case 'f': holders.push_back ({ pid, command, value, {} }); break;
            case 'n': if (! holders.empty()) holders.back().name = value; break;
            default: break;
        }
    }
    return holders;
}

/** System processes that may hold a freshly attached volume for a moment: Spotlight (mds, its stores,
    importers and sync), fseventsd, document revisions, and the disk image driver. */
inline bool systemVolumeProcess (const std::string& command)
{
    static const std::set<std::string> system { "mds", "mds_stores", "mdworker", "mdworker_shared", "mdsync", "corespotlightd", "Spotlight",
                                                "fseventsd", "revisiond", "diskimagesiod", "diskimages-helper", "diskarbitrationd" };
    return system.count (command) > 0;
}

enum class DetachVerdict { retry, ourProcess, otherProcess, nothingVisible };
/** Whether a failed detach may be tried again: only when something is seen holding the volume and every
    holder is a system process; never when this process holds anything there. */
inline DetachVerdict detachVerdict (const std::vector<VolumeHolder>& holders, long ourPid)
{
    if (holders.empty()) return DetachVerdict::nothingVisible;
    for (const auto& h : holders) if (h.pid == ourPid) return DetachVerdict::ourProcess;
    for (const auto& h : holders) if (! systemVolumeProcess (h.command)) return DetachVerdict::otherProcess;
    return DetachVerdict::retry;
}

inline const char* verdictText (DetachVerdict v)
{
    switch (v)
    {
        case DetachVerdict::retry: return "only system processes hold it: tried again";
        case DetachVerdict::ourProcess: return "THIS TEST PROCESS holds files there (a product defect): not tried again";
        case DetachVerdict::otherProcess: return "a process that is not a system process holds it: not tried again";
        case DetachVerdict::nothingVisible: return "no process is seen holding it: not tried again";
    }
    return "";
}

inline std::string holderText (const VolumeHolder& h) { return h.command + " (pid " + std::to_string (h.pid) + ", fd " + h.fd + "): " + h.name; }

struct DetachOutcome { bool detached = false; std::vector<VolumeHolder> ours; };

/** Detaches the image mounted at `mount`, printing who holds it before each attempt (lsof, as root
    through `sudo -n` where that works, since without root only this user's processes are seen) and
    hdiutil's result. At most five attempts, one second apart, and only while every holder seen is a
    system process. `ours` lists what this process held there. Makes no assertion. */
inline DetachOutcome detachImage (const fs::path& mount)
{
    static const bool root = std::system ("sudo -n true >/dev/null 2>&1") == 0;
    const long self = (long) getpid();
    auto holders = [&]
    {
        std::string out;
        const std::string cmd = std::string (root ? "sudo -n " : "") + "lsof -n -P +c 0 -F pcfn +f -- \"" + mount.string() + "\" 2>/dev/null";
        if (FILE* f = popen (cmd.c_str(), "r"))
        {
            char buf[4096];
            std::size_t n;
            while ((n = std::fread (buf, 1, sizeof buf, f)) > 0) out.append (buf, n);
            pclose (f);
        }
        return parseLsofFields (out);
    };
    auto show = [&] (const std::string& when, const std::vector<VolumeHolder>& hs)
    {
        std::printf ("[KI-72] %s %s (lsof as %s): %zu open file(s)\n", when.c_str(), mount.filename().string().c_str(), root ? "root" : "this user", hs.size());
        for (const auto& h : hs) std::printf ("[KI-72]   %s%s\n", holderText (h).c_str(), h.pid == self ? "  <- this test process" : "");
    };
    DetachOutcome r;
    for (int attempt = 1; attempt <= 5; ++attempt)
    {
        const auto before = holders();
        show ("before detach attempt " + std::to_string (attempt) + " of", before);
        for (const auto& h : before) if (h.pid == self) r.ours.push_back (h);
        const int status = std::system (("hdiutil detach -quiet -force \"" + mount.string() + "\"").c_str());
        const int code = WIFEXITED (status) ? WEXITSTATUS (status) : -1;
        std::printf ("[KI-72]   hdiutil detach: %s\n", status == 0 ? "detached" : ("exit " + std::to_string (code) + (code == 16 ? " (resource busy)" : "")).c_str());
        if (status == 0) { r.detached = true; return r; }
        const auto after = holders();
        show ("after the failed attempt,", after);
        for (const auto& h : after) if (h.pid == self) r.ours.push_back (h);
        const auto verdict = detachVerdict (after, self);
        std::printf ("[KI-72]   %s\n", verdictText (verdict));
        if (verdict != DetachVerdict::retry || ! r.ours.empty()) return r;
        std::this_thread::sleep_for (std::chrono::seconds (1));
    }
    std::printf ("[KI-72]   still attached after 5 attempts\n");
    return r;
}

/** A disk image of `fsType` named `name`, made in `dir` (the test fails if hdiutil cannot make or attach
    it, so a green run means the volume was really tested). */
class DiskImage
{
public:
    DiskImage (const fs::path& dir, const char* fsType, const char* name) : image (dir / (std::string (name) + ".dmg"))
    {
        REQUIRE (std::system (("hdiutil create -quiet -size 20m -fs " + std::string (fsType) + " -volname " + name + " -type UDIF \"" + image.string() + "\"").c_str()) == 0);
    }
    DiskImage (const DiskImage&) = delete;
    DiskImage& operator= (const DiskImage&) = delete;

    void attach (const fs::path& at)
    {
        mount = at;
        fs::create_directories (mount);
        REQUIRE (std::system (("hdiutil attach -quiet -nobrowse -mountpoint \"" + mount.string() + "\" \"" + image.string() + "\"").c_str()) == 0);
        attached = true;
    }

    /** Ejects the image as a step of a test (the drive going away): this process must hold nothing
        there, and it must detach. */
    void detach()
    {
        const auto r = detachImage (mount);
        attached = ! r.detached;
        INFO ("files this test process held on the image:\n" << ours (r));
        CHECK (r.ours.empty());
        REQUIRE (r.detached);
    }

    /** Cleanup at the end of a test. This process must hold nothing there (a product defect otherwise,
        whenever it is seen). A detach that still fails after the attempts allowed is reported (printed,
        and a warning in the test's output) but does not fail a test whose checks passed: what the test
        is about was checked, and the holders are printed for KI-72. */
    void release()
    {
        if (! attached) return;
        const auto r = detachImage (mount);
        attached = false;
        released = true;
        INFO ("files this test process held on the image:\n" << ours (r));
        CHECK (r.ours.empty());
        if (! r.detached)
        {
            std::printf ("[KI-72] cleanup: %s is still attached (reported; not a failure of this test)\n", mount.string().c_str());
            WARN ("KI-72: the image at " << mount.string() << " could not be detached at the end of the test (holders printed above)");
        }
    }

    /** A test that stopped early (a failed REQUIRE) is cleaned up here: printed only, no assertion. */
    ~DiskImage()
    {
        if (attached && ! released)
            if (! detachImage (mount).detached) std::printf ("[KI-72] cleanup after a stopped test: %s is still attached\n", mount.string().c_str());
    }

    fs::path image, mount;
private:
    static std::string ours (const DetachOutcome& r)
    {
        std::string t;
        for (const auto& h : r.ours) t += "  " + holderText (h) + "\n";
        return t.empty() ? std::string ("  none\n") : t;
    }
    bool attached = false, released = false;
};

} // namespace svtest
#endif

// SV-BETA-005 (D-57): MIDI inputs change while the app runs. The ports are a seam (MidiInputBackend): no device, no
// CoreMIDI. What is tested is what the app does with a tick, an unplugged keyboard and a returning one, and that the
// MIDI threads and the interface share the note state safely (run under ThreadSanitizer).
#include <catch2/catch_test_macros.hpp>
#include "MidiInputs.h"
#include <atomic>
#include <map>
#include <mutex>
#include <thread>

using namespace sv::gui;

namespace {
/** The system's ports, and which are open: as an AudioDeviceManager, whose list Preferences ticks directly. */
struct FakePorts final : MidiInputBackend
{
    std::vector<MidiPort> system;
    std::map<std::string, bool> openNow;
    std::set<std::string> refuses;             // cannot be opened
    std::mutex callbackLock;                   // JUCE delivers under a lock; closing waits for it
    int opened = 0, closed = 0;
    std::vector<MidiPort> available() override { return system; }
    bool isOpen (const std::string& id) override { return openNow[id]; }
    void setOpen (const std::string& id, bool on) override
    {
        const std::lock_guard<std::mutex> l (callbackLock);
        if (on && refuses.count (id)) return;
        if (openNow[id] != on) ++(on ? opened : closed);
        openNow[id] = on;
    }
    void unplug (const std::string& id)        // the connection object stays open until somebody closes it
    { system.erase (std::remove_if (system.begin(), system.end(), [&] (auto& p) { return p.id == id; }), system.end()); }
    /** A message from a port, delivered only while it is open. */
    void send (MidiNoteState& n, const MidiPort& p, int note, int velocity)
    {
        const std::lock_guard<std::mutex> l (callbackLock);
        if (! openNow[p.id]) return;
        if (velocity > 0) n.noteOn (p.key, note, velocity); else n.noteOff (p.key, note);
    }
};
const MidiPort iac { "iac", "IAC Driver Bus 1", 11 }, launchkey { "lk", "Launchkey Mini MK3 MIDI Port", 22 }, third { "t", "Third", 33 };
struct Rig { FakePorts ports; MidiNoteState notes; MidiInputs midi { ports, notes }; };
} // namespace

TEST_CASE ("SV-BETA-005: switching from the IAC bus to the Launchkey takes effect at once and is shown", "[midi]")
{
    Rig r;
    r.ports.system = { iac };
    r.midi.openAll();
    CHECK (r.midi.display() == "IAC Driver Bus 1");
    // the owner's case: the Launchkey appears while the app runs; before, it needed a restart
    r.ports.system = { iac, launchkey };
    r.midi.devicesChanged();
    r.ports.send (r.notes, launchkey, 60, 100);
    CHECK (r.notes.velocity (60) == 100);
    CHECK (r.midi.display() == "Launchkey Mini MK3 MIDI Port +1");
    r.ports.send (r.notes, launchkey, 60, 0);
    // unticking the IAC bus in Preferences (the manager closes it, then tells the app)
    r.ports.setOpen ("iac", false);
    r.midi.choicesChanged();
    CHECK (r.midi.display() == "Launchkey Mini MK3 MIDI Port");
    r.ports.send (r.notes, iac, 61, 90);
    CHECK (r.notes.velocity (61) == 0);
    // unticking the last one: none is in use, and it says so
    r.ports.setOpen ("lk", false);
    r.midi.choicesChanged();
    CHECK (r.midi.display().empty());
    // ticking one again: heard and shown before a note is played
    r.ports.setOpen ("iac", true);
    r.midi.choicesChanged();
    CHECK (r.midi.display() == "IAC Driver Bus 1");
    r.ports.send (r.notes, iac, 61, 90);
    CHECK (r.notes.velocity (61) == 90);
}

TEST_CASE ("SV-BETA-005: with two inputs on, the one switched on last is shown, then the one played", "[midi]")
{
    Rig r;
    r.ports.system = { iac, launchkey, third };
    r.midi.openAll();
    r.ports.setOpen ("lk", false);
    r.midi.choicesChanged();
    r.ports.setOpen ("lk", true);
    r.midi.choicesChanged();
    CHECK (r.midi.display() == "Launchkey Mini MK3 MIDI Port +2");
    r.ports.send (r.notes, third, 40, 10);
    CHECK (r.midi.display() == "Third +2");
}

TEST_CASE ("SV-BETA-005: unplugging lets go of that keyboard's held notes only; plugging in again works without a restart", "[midi]")
{
    Rig r;
    r.ports.system = { iac, launchkey };
    r.midi.openAll();
    r.ports.send (r.notes, launchkey, 60, 100);
    r.ports.send (r.notes, launchkey, 64, 30);
    r.ports.send (r.notes, iac, 67, 80);
    CHECK (r.notes.velocity (60) == 100);          // polyphony and velocity as before
    CHECK (r.notes.velocity (64) == 30);
    CHECK (r.notes.velocity (67) == 80);
    r.ports.unplug ("lk");
    r.midi.devicesChanged();
    CHECK (r.notes.velocity (60) == 0);
    CHECK (r.notes.velocity (64) == 0);
    CHECK (r.notes.velocity (67) == 80);
    CHECK_FALSE (r.ports.openNow["lk"]);            // the stale connection is closed, so the return opens a new one
    CHECK (r.midi.display() == "IAC Driver Bus 1");
    r.ports.system = { iac, launchkey };
    r.midi.devicesChanged();
    r.ports.send (r.notes, launchkey, 60, 77);
    CHECK (r.notes.velocity (60) == 77);
}

TEST_CASE ("SV-BETA-005: an input switched off stays off through unplugging and other devices' changes; a refused one is tried again", "[midi]")
{
    Rig r;
    r.ports.system = { iac, launchkey };
    r.ports.refuses = { "lk" };
    r.midi.openAll();
    CHECK (r.midi.open().size() == 1);
    r.ports.refuses.clear();
    r.midi.devicesChanged();
    CHECK (r.midi.open().size() == 2);              // failing to open is not switching off
    r.ports.send (r.notes, iac, 50, 100);
    r.ports.setOpen ("iac", false);
    r.midi.devicesChanged();                        // the device list changes before the tick's own message arrives
    CHECK_FALSE (r.ports.openNow["iac"]);
    CHECK (r.notes.velocity (50) == 0);             // held when it was switched off: let go
    r.ports.unplug ("iac");
    r.midi.devicesChanged();
    r.ports.system = { iac, launchkey };
    r.midi.devicesChanged();
    CHECK_FALSE (r.ports.openNow["iac"]);
    CHECK (r.midi.display() == "Launchkey Mini MK3 MIDI Port");
}

TEST_CASE ("SV-BETA-005: notes arriving on two MIDI threads while inputs are switched, unplugged and read", "[midi]")
{
    Rig r;
    r.ports.system = { iac, launchkey };
    r.midi.openAll();
    std::atomic<bool> stop { false };
    std::atomic<int> sent { 0 };
    auto player = [&] (MidiPort p, int base)
    {
        for (int i = 0; ! stop; ++i) { r.ports.send (r.notes, p, base + i % 12, 1 + i % 127); r.ports.send (r.notes, p, base + i % 12, 0); ++sent; }
    };
    std::thread a (player, iac, 36), b (player, launchkey, 72);
    std::size_t shown = 0;
    for (int i = 0; i < 300 || sent < 2000; ++i)
    {
        r.ports.setOpen ("iac", i % 2 == 0);
        r.midi.choicesChanged();
        if (i % 3 == 0) r.ports.setOpen ("lk", false);
        r.midi.devicesChanged();
        for (int n = 0; n < 128; ++n) { const int v = r.notes.velocity (n); if (v < 0 || v > 127) FAIL ("velocity " << v); }
        (void) r.notes.activity();
        r.notes.fade (0.85f);
        shown += r.midi.display().size();
        std::this_thread::yield();
    }
    stop = true;
    a.join(); b.join();
    CHECK (shown > 0);
    r.ports.setOpen ("iac", false);
    r.ports.setOpen ("lk", false);
    r.midi.choicesChanged();
    for (int n = 0; n < 128; ++n) CHECK (r.notes.velocity (n) == 0);
}

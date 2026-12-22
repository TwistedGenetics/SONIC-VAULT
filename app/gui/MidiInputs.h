#pragma once
// SV-BETA-005 (D-57): the app's MIDI inputs, live. JUCE-free, so it is tested without a window or a device
// (tests/unit/test_midi_inputs.cpp); the JUCE side is MidiInputsJuce.h.
//
// One owner: the ports that are open are the ones the backend (the AudioDeviceManager that the Preferences list
// edits) has open. Before this, the app opened every input itself, once, at launch, and the ticks in Preferences
// changed another list that nothing listened to.
//
// Threads: MidiNoteState is written by the MIDI threads (one per device, possibly several at once) and read by the
// interface; it is atomics only: no lock, no allocation. MidiInputs is used on the message thread only. Neither is
// touched by the audio thread (rule 3): notes reach the engine through the editor's poll, as before.
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace sv::gui {

/** What is held and played, from every open input. `source` identifies the port a message came from. */
class MidiNoteState
{
public:
    void noteOn (std::uint64_t source, int note, int velocity) noexcept
    {
        if (note < 0 || note > 127) return;
        owner[(std::size_t) note].store (source);
        held[(std::size_t) note].store (velocity);
        level[(std::size_t) (next.fetch_add (1) & 7)].store ((float) velocity / 127.0f);
        last.store (source);
    }
    void noteOff (std::uint64_t source, int note) noexcept
    {
        if (note < 0 || note > 127) return;
        held[(std::size_t) note].store (0);
        last.store (source);
    }
    /** Lets go of every note last struck on this port. Call after the port is closed (its thread sends no more), so
        a key held while its keyboard is switched off or unplugged does not sound for ever. */
    void releaseFrom (std::uint64_t source) noexcept
    {
        for (std::size_t n = 0; n < 128; ++n) if (owner[n].load() == source) held[n].store (0);
    }
    /** 1..127 while held, else 0. */
    int velocity (int note) const noexcept { return note >= 0 && note < 128 ? held[(std::size_t) note].load() : 0; }
    std::uint64_t lastSource() const noexcept { return last.load(); }
    /** The activity lights fade (message thread); a note struck at the same moment wins. */
    void fade (float by) noexcept { for (auto& l : level) { auto v = l.load(); l.compare_exchange_strong (v, v * by); } }
    std::array<float, 8> activity() const noexcept
    {
        std::array<float, 8> a {};
        for (std::size_t i = 0; i < 8; ++i) a[i] = level[i].load();
        return a;
    }
private:
    std::array<std::atomic<int>, 128> held {};
    std::array<std::atomic<std::uint64_t>, 128> owner {};
    std::array<std::atomic<float>, 8> level {};
    std::atomic<unsigned> next { 0 };
    std::atomic<std::uint64_t> last { 0 };
};

struct MidiPort
{
    std::string id, name;
    std::uint64_t key = 0;     // what MidiNoteState calls this port's messages
};

/** The ports of the system and which of them are open. The seam for tests. */
class MidiInputBackend
{
public:
    virtual ~MidiInputBackend() = default;
    virtual std::vector<MidiPort> available() = 0;
    virtual bool isOpen (const std::string& id) = 0;
    /** Opening may fail (isOpen stays false). When closing returns, no message from the port arrives any more. */
    virtual void setOpen (const std::string& id, bool open) = 0;
};

class MidiInputs
{
public:
    MidiInputs (MidiInputBackend& b, MidiNoteState& n) : backend (b), notes (n) {}

    /** At launch: every input is opened, as before. */
    void openAll() { devicesChanged(); }

    /** An input was plugged in or unplugged. A new or returning one is opened, unless it was switched off; one that
        has gone is closed (its stale connection too, so it works again when it returns) and its notes let go. */
    void devicesChanged()
    {
        const auto before = inUse;
        choicesChanged();                     // a tick changed just before this is not undone below
        const auto ports = backend.available();
        for (const auto& p : before)
            if (std::none_of (ports.begin(), ports.end(), [&p] (const MidiPort& q) { return q.id == p.id; }))
            {
                backend.setOpen (p.id, false);
                notes.releaseFrom (p.key);
            }
        for (const auto& p : ports)
            if (! switchedOff.count (p.id) && ! backend.isOpen (p.id)) backend.setOpen (p.id, true);
        refresh (ports);
    }

    /** The person ticked or unticked an input in Preferences (the backend already opened or closed it). */
    void choicesChanged()
    {
        const auto ports = backend.available();
        for (const auto& p : ports)
        {
            const bool open = backend.isOpen (p.id), was = uses (p.id);
            if (open) switchedOff.erase (p.id);
            else if (was) { switchedOff.insert (p.id); notes.releaseFrom (p.key); }   // it was open: switched off, not a failure to open
            if (open && ! was) newest = p.id;
        }
        refresh (ports);
    }

    /** The inputs that are open now, in the system's order. */
    const std::vector<MidiPort>& open() const { return inUse; }

    /** What is really in use: the input played last, else the one switched on last, else the first; with "+N" when
        others are open too. Empty when none is. */
    std::string display() const
    {
        if (inUse.empty()) return {};
        const MidiPort* shown = &inUse.front();
        for (const auto& p : inUse) if (p.id == newest) shown = &p;
        const auto src = notes.lastSource();
        if (src != 0) for (const auto& p : inUse) if (p.key == src) shown = &p;
        return shown->name + (inUse.size() > 1 ? " +" + std::to_string (inUse.size() - 1) : std::string());
    }

private:
    bool uses (const std::string& id) const
    { return std::any_of (inUse.begin(), inUse.end(), [&id] (const MidiPort& p) { return p.id == id; }); }
    void refresh (const std::vector<MidiPort>& ports)
    {
        inUse.clear();
        for (const auto& p : ports) if (backend.isOpen (p.id)) inUse.push_back (p);
    }
    MidiInputBackend& backend;
    MidiNoteState& notes;
    std::vector<MidiPort> inUse;
    std::set<std::string> switchedOff;    // by the person, for this session; kept while the device is unplugged
    std::string newest;
};

} // namespace sv::gui

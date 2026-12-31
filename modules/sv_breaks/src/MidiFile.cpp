#include "sv/breaks/MidiFile.h"
#include <algorithm>
#include <map>

namespace sv::breaks {

namespace {
constexpr std::int64_t mostTicks = 0x0FFFFFFF;                   // four bytes of seven bits

void bytes (std::string& s, std::uint32_t v, int count) { for (int i = count - 1; i >= 0; --i) s += (char) (unsigned char) (v >> (8 * i)); }

/** Seven bits a byte, highest first; every byte but the last has its top bit set. */
void length (std::string& s, std::uint32_t v)
{
    for (int shift = 21; shift > 0; shift -= 7)
        if (v >> shift) s += (char) (unsigned char) (0x80u | ((v >> shift) & 0x7Fu));
    s += (char) (unsigned char) (v & 0x7Fu);
}

struct Event { std::int64_t tick; bool on; int note, velocity; };
} // namespace

Result<std::string> writeMidi (const MidiClip& clip)
{
    auto refuse = [] (std::string why) { return Error { "midi_invalid", std::move (why) }; };
    if (clip.microsecondsPerBeat < 1 || clip.microsecondsPerBeat > 0xFFFFFF) return refuse ("The tempo does not fit a MIDI file.");
    if (clip.end < 0 || clip.end > mostTicks) return refuse ("The break is too long for a MIDI file.");
    if (clip.name.size() > 1000) return refuse ("The name is too long for a MIDI file.");
    std::vector<Event> events;
    std::map<int, std::vector<std::pair<std::int64_t, std::int64_t>>> keys;
    for (const auto& n : clip.notes)
    {
        if (n.note < 0 || n.note > 127 || n.velocity < 1 || n.velocity > 127) return refuse ("Note " + std::to_string (n.note) + " or its velocity is outside MIDI's range.");
        if (n.on < 0 || n.off <= n.on || n.off > mostTicks) return refuse ("Note " + std::to_string (n.note) + " has no valid length.");
        events.push_back ({ n.on, true, n.note, n.velocity });
        events.push_back ({ n.off, false, n.note, 0 });
        keys[n.note].push_back ({ n.on, n.off });
    }
    for (auto& [note, spans] : keys)
    {
        std::sort (spans.begin(), spans.end());
        for (std::size_t i = 1; i < spans.size(); ++i)
            if (spans[i].first < spans[i - 1].second) return refuse ("Note " + std::to_string (note) + " would sound twice at once.");
    }
    // at one tick: the ends of notes first, then beginnings; equal ones by key
    std::sort (events.begin(), events.end(), [] (const Event& a, const Event& b)
    {
        return a.tick != b.tick ? a.tick < b.tick : a.on != b.on ? ! a.on : a.note < b.note;
    });

    std::string track;
    length (track, 0); track += "\xFF\x03"; length (track, (std::uint32_t) clip.name.size()); track += clip.name;
    length (track, 0); track += "\xFF\x51\x03"; bytes (track, (std::uint32_t) clip.microsecondsPerBeat, 3);
    length (track, 0); track += "\xFF\x58\x04"; bytes (track, 0x04021808u, 4);      // 4/4, 24 clocks a click, 8 thirty-seconds a beat
    std::int64_t at = 0;
    for (const auto& e : events)
    {
        length (track, (std::uint32_t) (e.tick - at));
        at = e.tick;
        track += (char) (unsigned char) (e.on ? 0x90 : 0x80);
        track += (char) e.note;
        track += (char) (e.on ? e.velocity : 0x40);
    }
    length (track, (std::uint32_t) (std::max (clip.end, at) - at)); track += "\xFF\x2F"; track += '\0';

    std::string out = "MThd";
    bytes (out, 6, 4); bytes (out, 0, 2); bytes (out, 1, 2); bytes (out, ticksPerBeat, 2);
    out += "MTrk";
    bytes (out, (std::uint32_t) track.size(), 4);
    return out + track;
}

} // namespace sv::breaks

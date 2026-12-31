#pragma once
// A standard MIDI file for one break (BREAK-WORKFLOW-SPEC.md section 5): format 0, one track, 960 ticks per beat,
// one tempo, 4/4. Written from the public Standard MIDI File description; no other code was used. The bytes depend on the
// arguments only.
#include "sv/core/Result.h"

#include <cstdint>
#include <string>
#include <vector>

namespace sv::breaks {

inline constexpr int ticksPerBeat = 960;
inline constexpr const char* midiWriterVersion = "midi-groove/1";

struct MidiNote
{
    std::int64_t on = 0, off = 0;                               // ticks; off is after on
    int note = 60, velocity = 127;
};

struct MidiClip
{
    std::string name;                                           // the track's name, UTF-8
    std::int64_t microsecondsPerBeat = 500000;                  // 1 to 16,777,215
    std::vector<MidiNote> notes;
    std::int64_t end = 0;                                       // end of track; moved to the last note off if that is later
};

/** The file's bytes. Refused (midi_invalid): a note, velocity, tick or tempo the format cannot hold, a note without
    length, and one key that sounds twice at once. */
Result<std::string> writeMidi (const MidiClip&);

} // namespace sv::breaks

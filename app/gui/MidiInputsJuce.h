#pragma once
// SV-BETA-005: MidiInputs on JUCE. The AudioDeviceManager owns the open inputs (the Preferences list edits it) and
// delivers every open input's messages to one callback; a port opened later is heard without registering again.
#include "MidiInputs.h"
#include <juce_audio_utils/juce_audio_utils.h>
#include <functional>

namespace sv::gui {

class JuceMidiInputs final : public MidiInputBackend, private juce::MidiInputCallback, private juce::ChangeListener
{
public:
    /** onChange: after the open inputs may have changed (message thread). */
    JuceMidiInputs (juce::AudioDeviceManager& m, MidiNoteState& n, std::function<void()> changed)
        : manager (m), notes (n), ports (*this, n), onChange (std::move (changed))
    {
        manager.addMidiInputDeviceCallback ({}, this);          // every open input, now and later
        ports.openAll();
        manager.addChangeListener (this);
        connection = juce::MidiDeviceListConnection::make ([this] { ports.devicesChanged(); if (onChange) onChange(); });
    }
    ~JuceMidiInputs() override
    {
        connection.reset();
        manager.removeChangeListener (this);
        manager.removeMidiInputDeviceCallback ({}, this);       // waits for a message being delivered (JUCE's callback lock)
        for (const auto& p : std::vector<MidiPort> (ports.open())) setOpen (p.id, false);
    }
    MidiInputs& inputs() { return ports; }

    std::vector<MidiPort> available() override
    {
        std::vector<MidiPort> v;
        for (const auto& d : juce::MidiInput::getAvailableDevices()) v.push_back ({ d.identifier.toStdString(), d.name.toStdString(), keyOf (d.identifier) });
        return v;
    }
    bool isOpen (const std::string& id) override { return manager.isMidiInputDeviceEnabled (juce::String::fromUTF8 (id.c_str())); }
    void setOpen (const std::string& id, bool open) override { manager.setMidiInputDeviceEnabled (juce::String::fromUTF8 (id.c_str()), open); }

private:
    static std::uint64_t keyOf (const juce::String& id) { const auto h = (std::uint64_t) id.hashCode64(); return h != 0 ? h : 1; }
    void handleIncomingMidiMessage (juce::MidiInput* source, const juce::MidiMessage& m) override   // a MIDI thread
    {
        const auto key = source != nullptr ? keyOf (source->getIdentifier()) : 1;
        if (m.isNoteOn()) notes.noteOn (key, m.getNoteNumber(), m.getVelocity());
        else if (m.isNoteOff()) notes.noteOff (key, m.getNoteNumber());
    }
    void changeListenerCallback (juce::ChangeBroadcaster*) override { ports.choicesChanged(); if (onChange) onChange(); }

    juce::AudioDeviceManager& manager;
    MidiNoteState& notes;
    MidiInputs ports;
    std::function<void()> onChange;
    juce::MidiDeviceListConnection connection;
};

} // namespace sv::gui

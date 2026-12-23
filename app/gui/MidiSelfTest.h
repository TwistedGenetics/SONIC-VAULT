#pragma once
// SV-BETA-005 self-test: MIDI inputs changed while the app runs, in the real model, main window and sample editor.
//   SonicVault --midi-selftest --db FILE --peaks FILE [--virtual-port]
// Part 1 (everywhere): the ports are simulated (MidiInputBackend); a tick, an unplugged keyboard and its return are
// followed by the names both windows show and by the notes the editor plays.
// Part 2 (--virtual-port, macOS): a virtual CoreMIDI source made by this process appears, plays, disappears and
// returns, through JUCE's AudioDeviceManager as the app uses it. It is not a physical device being unplugged.
// Without the switch part 2 is reported as NOT RUN, never as passed.
#include "AppModel.h"
#include "EditorHost.h"
#include "MainComponent.h"
#include "MidiInputsJuce.h"
#include <map>

namespace sv::gui {

class MidiSelfTest final : private juce::Timer
{
    struct Ports final : MidiInputBackend
    {
        std::vector<MidiPort> system;
        std::map<std::string, bool> on;
        std::vector<MidiPort> available() override { return system; }
        bool isOpen (const std::string& id) override { return on[id]; }
        void setOpen (const std::string& id, bool open) override { on[id] = open; }
    };
public:
    MidiSelfTest (AppModel::Options o, bool virtualPort, std::function<void (int)> finish) : wantVirtual (virtualPort), done (std::move (finish))
    {
        ports.system = { iac };
        o.audio = false; o.simulatedAudio = true; o.watchFolders = false; o.autoUpdate = false;
        o.midiForTests = &ports;
        model = std::make_unique<AppModel> (o);
        main = std::make_unique<MainComponent> (*model);
        main->setSize (1600, 1000);
        if (! model->selectBySubstring ("Amen_Break") || ! model->selectedId()) { check (false, "a sample to open"); end(); return; }
        EditorHost::openAsync (*model, *model->selectedId(), [this] (std::unique_ptr<EditorHost> h, std::string error)
        {
            if (! h) { check (false, "the editor opens: " + error); end(); return; }
            host = std::move (h);
            startTimer (150);
        });
    }
    ~MidiSelfTest() override { stopTimer(); juceMidi.reset(); source.reset(); host.reset(); main.reset(); model.reset(); }
private:
    void check (bool ok, const std::string& what) { std::fprintf (stdout, "%s  %s\n", ok ? "ok  " : "FAIL", what.c_str()); if (! ok) ++failures; }
    std::string editorShows() const { return host->editorWindow().content().midiDevice; }
    bool shows (const std::string& name)
    { return model->midiDeviceName().toStdString() == name && editorShows() == (name.empty() ? std::string ("none") : name); }
    void end()
    {
        stopTimer();
        std::fprintf (stdout, "midi self-test: %d failure(s)\n", failures);
        juce::MessageManager::callAsync ([d = done, rc = failures > 0 ? 1 : 0] { d (rc); });
    }
    void timerCallback() override
    {
        // The editor's line follows the app's input at its next 10 ms poll. In a slow build both timers fall due together, so a step
        // is judged after the first editor poll that follows the app's own (seen under ThreadSanitizer, 22 December: 2 to 7 ms later).
        if (pollsBefore < 0) { model->poll(); pollsBefore = host->polls(); }
        if (host->polls() == pollsBefore) { startTimer (5); return; }
        pollsBefore = -1;
        startTimer (150);
        switch (step++)
        {
            case 0:
                check (shows ("IAC Driver Bus 1"), "at launch both windows show the IAC input (" + editorShows() + ")");
                ports.system = { iac, launchkey };
                model->midiPorts()->devicesChanged();
                ports.setOpen ("iac", false);
                model->midiPorts()->choicesChanged();
                break;
            case 1:
                check (shows ("Launchkey Mini MK3 MIDI Port"), "the keyboard plugged in, the IAC input unticked: both windows show the keyboard, no restart (" + editorShows() + ")");
                model->midiNotes().noteOn (launchkey.key, 64, 100);
                model->midiNotes().noteOn (launchkey.key, 67, 40);
                break;
            case 2:
                check (host->editorWindow().content().keysOn == std::vector<int> ({ 64, 67 }), "a chord from it reaches the editor's keys");
                check (model->noteVelocity (64) == 100 && model->noteVelocity (67) == 40, "each note keeps its own velocity (100 and 40)");
                ports.system = { iac };
                model->midiPorts()->devicesChanged();
                break;
            case 3:
                check (shows (""), "unplugged, with the other input switched off: both windows say there is no input (" + editorShows() + ")");
                check (host->editorWindow().content().keysOn.empty() && model->noteVelocity (64) == 0, "the notes held when it went are let go");
                ports.system = { iac, launchkey };
                model->midiPorts()->devicesChanged();
                break;
            case 4:
                check (shows ("Launchkey Mini MK3 MIDI Port"), "plugged in again: in use again; the input switched off stays off (" + editorShows() + ")");
                if (! wantVirtual) { std::fprintf (stdout, "NOT RUN  a real CoreMIDI port (give --virtual-port on macOS)\n"); end(); return; }
                manager = std::make_unique<juce::AudioDeviceManager>();
                juceMidi = std::make_unique<JuceMidiInputs> (*manager, notes, [this] { ++changes; });
                source = juce::MidiOutput::createNewDevice ("SV self-test keyboard");
                check (source != nullptr, "a virtual MIDI source was made");
                if (source == nullptr) { end(); return; }
                break;
            case 5:
                if (juceMidi->inputs().display().find ("SV self-test keyboard") == std::string::npos && ++waits < 60) { --step; return; }
                check (juceMidi->inputs().display().find ("SV self-test keyboard") != std::string::npos, "the new port is opened and shown: " + juceMidi->inputs().display());
                source->sendMessageNow (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 90));
                break;
            case 6:
                check (notes.velocity (60) == 90, "its note arrives with its velocity");
                source.reset();
                waits = 0;
                break;
            case 7:
                if (juceMidi->inputs().display().find ("SV self-test keyboard") != std::string::npos && ++waits < 60) { --step; return; }
                check (juceMidi->inputs().display().find ("SV self-test keyboard") == std::string::npos && notes.velocity (60) == 0, "the port gone: no longer shown, its held note let go");
                source = juce::MidiOutput::createNewDevice ("SV self-test keyboard");
                waits = 0;
                break;
            case 8:
                if (juceMidi->inputs().display().find ("SV self-test keyboard") == std::string::npos && ++waits < 60) { --step; return; }
                if (source != nullptr) source->sendMessageNow (juce::MidiMessage::noteOn (1, 62, (juce::uint8) 33));
                break;
            case 9:
                check (notes.velocity (62) == 33, "the port back: heard again without a restart");
                end();
                return;
            default: break;
        }
    }
    const MidiPort iac { "iac", "IAC Driver Bus 1", 11 }, launchkey { "lk", "Launchkey Mini MK3 MIDI Port", 22 };
    Ports ports;
    bool wantVirtual;
    std::function<void (int)> done;
    std::unique_ptr<AppModel> model;
    std::unique_ptr<MainComponent> main;
    std::unique_ptr<EditorHost> host;
    MidiNoteState notes;
    std::unique_ptr<juce::AudioDeviceManager> manager;
    std::unique_ptr<JuceMidiInputs> juceMidi;
    std::unique_ptr<juce::MidiOutput> source;
    int step = 0, pollsBefore = -1, failures = 0, waits = 0, changes = 0;
};

} // namespace sv::gui

# ADR-0001 — Application framework

Status: **Accepted** 2026-11-30 by the owner (D-01: "C++ with JUCE 8 … C++20 and CMake, subject to dependency compatibility"). The S-1 rendering measurement on an Apple Silicon Mac is still to be attached; if it fails, a superseding ADR is required.

## Context
Sonic Vault needs real-time audio and MIDI, a dense custom GUI (waveform lists, inspector, keyboard, editor), local ML inference, a large embedded database, macOS-first delivery on Apple Silicon and later Windows without a rewrite. Twisted Genetics already maintains several JUCE/C++ products (Paula's Revenge, Twisted Breaks, Helix, Choppage) with working CI, signing and notarisation.

## Decision
- Core in **C++20** as headless libraries (`sv_core`, `sv_dsp`, `sv_audio_io`, `sv_analysis`, `sv_ml`, `sv_db`, `sv_recipe`, `sv_render`, `sv_engine`, …).
- Application shell, GUI, audio device and MIDI handling with **JUCE 8** (pinned version; currently 8.0.x as used by Paula's Revenge).
- A small **Objective-C++ platform layer** (`sv_platform/mac`) for security-scoped bookmarks, FSEvents, Trash, volume identifiers, drag-out file promises, SoundAnalysis/Core ML access.
- **CMake** build, GitHub Actions CI on macOS arm64 (app + all tests) and Windows x64 (portable libraries + tests) from Phase 1.

## Consequences
- + Real-time audio, MIDI and custom drawing are mature; existing Twisted Genetics DSP can be reused directly.
- + Windows is a port of `sv_platform` and packaging, not a rewrite.
- − JUCE licence tier must be chosen for a closed-source product (Starter ≤ US$20k annual revenue/funding, Indie ≤ US$300k, Pro unlimited; or AGPLv3).
- − JUCE's CPU renderer may struggle with many animated waveforms on Retina. Mitigation: peak caches, per-row image caching, virtualised lists; Phase 0b spike measures frame times; Metal-backed waveform component as fallback.
- − macOS-native niceties need Objective-C++ glue.

## Alternatives
Swift/SwiftUI/AppKit UI with C++ core (rejected: Windows needs a UI rewrite; native look not wanted). Qt 6 (rejected: second large framework, no audio advantage, licensing no simpler). Rust + web UI (rejected: web styling, IPC everywhere, no reuse). Pure Swift (rejected: Mac only, weaker real-time control). See [06 — Technology comparison](../phase-0/06-technology-comparison.md).

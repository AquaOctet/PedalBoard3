#pragma once

#include <juce_audio_devices/juce_audio_devices.h>

#include <atomic>

namespace pedalboard3::engine
{

// Sits between the MIDI devices and the board's MIDI input (#167). It passes
// every message on, except Program Change while it is told to hold it back.
//
// With MIDI control on, Program Change switches the patch (PatchSwitcher). A
// synth on the board reads the same message as "load preset N", so a keyboard
// player changing patches would also change every synth's sound. While held
// back, Program Change belongs to patch switching and no plugin sees it.
//
// handleIncomingMidiMessage runs on the MIDI thread; setHoldBackProgramChanges
// may be called from any thread.
class BoardMidiInput final : public juce::MidiInputCallback
{
public:
    explicit BoardMidiInput(juce::MidiInputCallback& board) : board_(board) {}

    void setHoldBackProgramChanges(bool hold) noexcept { holdBack_.store(hold, std::memory_order_relaxed); }

    bool isHoldingBackProgramChanges() const noexcept { return holdBack_.load(std::memory_order_relaxed); }

    void handleIncomingMidiMessage(juce::MidiInput* source, const juce::MidiMessage& message) override
    {
        if (message.isProgramChange() && isHoldingBackProgramChanges())
            return;

        board_.handleIncomingMidiMessage(source, message);
    }

private:
    juce::MidiInputCallback& board_;
    std::atomic<bool> holdBack_{false};
};

} // namespace pedalboard3::engine

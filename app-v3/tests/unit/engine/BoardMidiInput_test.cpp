// Tests for engine::BoardMidiInput (#167): while MIDI control switches patches
// with Program Change, the board doesn't get Program Change; everything else
// always reaches it.

#include <catch2/catch_test_macros.hpp>

#include "engine/BoardMidiInput.h"

#include <vector>

using pedalboard3::engine::BoardMidiInput;

namespace
{

struct Recorder final : juce::MidiInputCallback
{
    std::vector<juce::MidiMessage> received;

    void handleIncomingMidiMessage(juce::MidiInput*, const juce::MidiMessage& message) override
    {
        received.push_back(message);
    }
};

void sendAll(BoardMidiInput& input)
{
    input.handleIncomingMidiMessage(nullptr, juce::MidiMessage::noteOn(1, 60, (juce::uint8) 100));
    input.handleIncomingMidiMessage(nullptr, juce::MidiMessage::programChange(1, 5));
    input.handleIncomingMidiMessage(nullptr, juce::MidiMessage::controllerEvent(1, 1, 64));
    input.handleIncomingMidiMessage(nullptr, juce::MidiMessage::programChange(16, 2));
}

} // namespace

TEST_CASE("BoardMidiInput: Program Change reaches the board when it isn't held back", "[engine][midi]")
{
    Recorder board;
    BoardMidiInput input{board};
    REQUIRE_FALSE(input.isHoldingBackProgramChanges());

    sendAll(input);

    REQUIRE(board.received.size() == 4);
    REQUIRE(board.received[1].isProgramChange());
    REQUIRE(board.received[1].getProgramChangeNumber() == 5);
}

TEST_CASE("BoardMidiInput: held back, Program Change on any channel stops here and the rest goes through",
          "[engine][midi]")
{
    Recorder board;
    BoardMidiInput input{board};
    input.setHoldBackProgramChanges(true);

    sendAll(input);

    REQUIRE(board.received.size() == 2);
    REQUIRE(board.received[0].isNoteOn());
    REQUIRE(board.received[1].isController());

    input.setHoldBackProgramChanges(false);
    input.handleIncomingMidiMessage(nullptr, juce::MidiMessage::programChange(1, 7));
    REQUIRE(board.received.size() == 3);
    REQUIRE(board.received[2].isProgramChange());
}

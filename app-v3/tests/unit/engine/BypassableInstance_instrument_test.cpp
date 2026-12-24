// Instruments in the chain (#166): a synth with no audio input, and MIDI
// reaching it through effects that have no use for MIDI.

#include <catch2/catch_test_macros.hpp>

#include "engine/BypassableInstance.h"
#include "support/OfflineRender.h"
#include "support/TestGainProcessor.h"

#include <atomic>
#include <memory>

using namespace pedalboard3;
using namespace pedalboard3::testing;

namespace
{

// Shared boilerplate for the test processors below.
class TestProcessor : public juce::AudioProcessor
{
public:
    using juce::AudioProcessor::AudioProcessor;

    void prepareToPlay(double, int) override {}
    void releaseResources() override {}
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override {}
    void setStateInformation(const void*, int) override {}
};

// A synth: no audio input, a stereo output. Between notes it writes nothing,
// as a plugin that sets its silence flags may; on a note-on it writes 0.5. It
// clears the MIDI buffer on its way out, as some plugins do.
class SilentSynth : public TestProcessor
{
public:
    SilentSynth() : TestProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)) {}

    const juce::String getName() const override { return "SilentSynth"; }
    bool isBusesLayoutSupported(const BusesLayout&) const override { return true; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }

    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override
    {
        for (const auto meta : midi)
            if (meta.getMessage().isNoteOn())
                for (int ch = 0; ch < getTotalNumOutputChannels(); ++ch)
                    buffer.getWritePointer(ch)[0] = 0.5f;
        midi.clear();
    }
};

// An effect with no use for MIDI: counts the MIDI events it is handed, and
// clears the buffer on its way out.
class MidiDeafEffect : public TestProcessor
{
public:
    MidiDeafEffect()
        : TestProcessor(BusesProperties()
                            .withInput("Input", juce::AudioChannelSet::stereo(), true)
                            .withOutput("Output", juce::AudioChannelSet::stereo(), true))
    {
    }

    const juce::String getName() const override { return "MidiDeafEffect"; }
    bool isBusesLayoutSupported(const BusesLayout&) const override { return true; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }

    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer& midi) override
    {
        eventsSeen += midi.getNumEvents();
        midi.clear();
    }

    std::atomic<int> eventsSeen{0};
};

template <typename Inner>
std::unique_ptr<engine::BypassableInstance> wrap(std::unique_ptr<Inner> inner)
{
    auto wrapper = std::make_unique<engine::BypassableInstance>(std::move(inner));
    wrapper->setPlayConfigDetails(2, 2, kDefaultSampleRate, kDefaultBlockSize);
    wrapper->prepareToPlay(kDefaultSampleRate, kDefaultBlockSize);
    return wrapper;
}

juce::MidiBuffer noteOn(int channel = 1)
{
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(channel, 60, 0.8f), 0);
    return midi;
}

} // namespace

TEST_CASE("BypassableInstance: a synth with no audio input doesn't pass the input through (#166)",
          "[engine][bypassable][instrument]")
{
    auto wrapper = wrap(std::make_unique<SilentSynth>());

    auto buf = makeTestBuffer(2, kDefaultBlockSize);
    fillDC(buf, 0.25f); // the guitar
    renderBlocks(*wrapper, buf);

    REQUIRE(peakAbs(buf) == 0.0f);
}

TEST_CASE("BypassableInstance: a synth plays the notes it is sent (#166)", "[engine][bypassable][instrument]")
{
    auto wrapper = wrap(std::make_unique<SilentSynth>());

    auto buf = makeTestBuffer(2, kDefaultBlockSize);
    fillDC(buf, 0.25f);
    renderBlocks(*wrapper, buf, noteOn());

    REQUIRE(buf.getSample(0, 0) == 0.5f);
    REQUIRE(buf.getSample(1, 0) == 0.5f);
    REQUIRE(buf.getSample(0, 1) == 0.0f);
}

TEST_CASE("BypassableInstance: every node takes and hands on MIDI as far as the graph is concerned (#166)",
          "[engine][bypassable][instrument]")
{
    auto inner = std::make_unique<MidiDeafEffect>();
    auto* raw = inner.get();
    auto wrapper = wrap(std::move(inner));

    REQUIRE(wrapper->acceptsMidi());
    REQUIRE(wrapper->producesMidi());
    // The cards' MIDI pins read the plugin's own answer (#123).
    REQUIRE_FALSE(wrapper->innerAcceptsMidi());
    REQUIRE_FALSE(wrapper->innerProducesMidi());

    // The plugin is given no MIDI, and the MIDI goes on past it untouched.
    auto buf = makeTestBuffer(2, kDefaultBlockSize);
    auto midi = noteOn();
    wrapper->processBlock(buf, midi);
    REQUIRE(raw->eventsSeen == 0);
    REQUIRE(midi.getNumEvents() == 1);
}

TEST_CASE("BypassableInstance: a plugin that reads MIDI but makes none still hands it on (#166)",
          "[engine][bypassable][instrument]")
{
    // SilentSynth clears the buffer after reading it; the next node down the
    // chain (a second synth layered on the first) must still get the note.
    auto wrapper = wrap(std::make_unique<SilentSynth>());

    auto buf = makeTestBuffer(2, kDefaultBlockSize);
    auto midi = noteOn();
    wrapper->processBlock(buf, midi);

    REQUIRE(buf.getSample(0, 0) == 0.5f);
    REQUIRE(midi.getNumEvents() == 1);
}

TEST_CASE("BypassableInstance: the MIDI channel filter limits what the plugin hears, not what passes on (#166)",
          "[engine][bypassable][instrument]")
{
    auto wrapper = wrap(std::make_unique<SilentSynth>());
    wrapper->setMidiChannel(2);

    auto buf = makeTestBuffer(2, kDefaultBlockSize);
    auto midi = noteOn(/*channel*/ 1);
    wrapper->processBlock(buf, midi);

    REQUIRE(buf.getSample(0, 0) == 0.0f); // channel 1 isn't this synth's
    REQUIRE(midi.getNumEvents() == 1);    // but the next node may want it
}

TEST_CASE("BypassableInstance: in a graph, a note reaches a synth placed after an effect with no MIDI (#166)",
          "[engine][bypassable][instrument]")
{
    // MIDI in -> effect -> synth -> out, wired the way the board's linear
    // chain wires it. Before #166 JUCE refused the effect's MIDI connections,
    // because the effect neither accepts nor produces MIDI, and the synth was
    // silent.
    using Graph = juce::AudioProcessorGraph;
    using IO = Graph::AudioGraphIOProcessor;

    Graph graph;
    graph.setPlayConfigDetails(2, 2, kDefaultSampleRate, kDefaultBlockSize);
    auto midiIn = graph.addNode(std::make_unique<IO>(IO::midiInputNode));
    auto audioOut = graph.addNode(std::make_unique<IO>(IO::audioOutputNode));
    auto effect = graph.addNode(std::make_unique<engine::BypassableInstance>(std::make_unique<MidiDeafEffect>()));
    auto synth = graph.addNode(std::make_unique<engine::BypassableInstance>(std::make_unique<SilentSynth>()));

    const int midiCh = Graph::midiChannelIndex;
    REQUIRE(graph.addConnection({{midiIn->nodeID, midiCh}, {effect->nodeID, midiCh}}));
    REQUIRE(graph.addConnection({{effect->nodeID, midiCh}, {synth->nodeID, midiCh}}));
    for (int ch = 0; ch < 2; ++ch)
    {
        REQUIRE(graph.addConnection({{effect->nodeID, ch}, {synth->nodeID, ch}}));
        REQUIRE(graph.addConnection({{synth->nodeID, ch}, {audioOut->nodeID, ch}}));
    }

    graph.prepareToPlay(kDefaultSampleRate, kDefaultBlockSize);
    auto buf = makeTestBuffer(2, kDefaultBlockSize);
    auto midi = noteOn();
    graph.processBlock(buf, midi);

    REQUIRE(buf.getSample(0, 0) == 0.5f);
    graph.releaseResources();
}

#pragma once

#include "SendCorrection.h"

#include <juce_audio_devices/juce_audio_devices.h>

#include <atomic>
#include <memory>
#include <vector>

namespace pedalboard3::engine
{

// Plays the board's output out of a second device, while the first keeps
// driving the board and your monitoring (#154).
//
// Why a tap and not just another callback: AudioDeviceManager hands the real
// output buffer to its FIRST callback only. Every later one is given a scratch
// buffer that is summed in afterwards, so a second callback cannot see what
// the player produced -- it would send silence, and look like a drift bug.
// So the tap wraps the player instead: register `tapFor(player)` with the
// manager in the player's place, and it forwards every call before copying
// the output the player has just written.
//
// The two devices run on different clocks. Everything about the ring between
// them, and what to do when it creeps, is in SendCorrection.h.
//
// Threading: `start`, `stop` and `stats` are message thread. The tap and the
// send callback are real time and allocate nothing.
class SendBus
{
public:
    // `host` is the manager driving the board. Its device types are reused
    // rather than scanned again: see availableTargets().
    explicit SendBus(juce::AudioDeviceManager& host);
    ~SendBus();

    // The callback to give AudioDeviceManager instead of `inner`. Lives as
    // long as this SendBus; `inner` must outlive it too. Calling it again
    // returns the same tap, so the object registered is the object removed.
    juce::AudioIODeviceCallback& tapFor(juce::AudioIODeviceCallback& inner);

    // Opens `deviceName` on `typeName` ("Windows Audio", "ASIO", ...) and
    // starts sending. The send device must run at `sampleRate`: two rates
    // would need resampling, which this does not do, so a mismatch is
    // refused rather than quietly pitched.
    //
    // Returns an empty string on success, or why it could not start.
    juce::String start(const juce::String& typeName, const juce::String& deviceName, double sampleRate);
    void stop();
    bool isRunning() const noexcept { return running_.load(std::memory_order_acquire); }

    // Silence the board's OWN output while the send runs, so another
    // application still receives it (#154 follow-up). This is what master
    // mute cannot do: master mute is applied inside the graph, so it reaches
    // the tap and mutes the send as well.
    //
    // Has no effect while the send is stopped, so it can never leave the
    // board silent for a reason that is not on screen.
    void setMonitorMuted(bool muted) noexcept { monitorMuted_.store(muted, std::memory_order_release); }
    bool isMonitorMuted() const noexcept { return monitorMuted_.load(std::memory_order_acquire); }
    juce::String getDeviceName() const;

    // What the ring has been doing, for the UI and for answering "it
    // glitched" with something better than a shrug.
    struct Stats
    {
        int fill{0};      // frames waiting
        int capacity{0};  // ring size in frames
        int underruns{0}; // the send had nothing to play
        int overruns{0};  // the board had nowhere to put a block
        int drops{0};     // frames dropped to catch up
        int inserts{0};   // frames repeated to wait
    };

    Stats stats() const noexcept;

    // An output device a send can be pointed at. The type matters as much as
    // the name: the board is usually on ASIO while the send goes to a WASAPI
    // cable, and the same box can appear under both.
    struct Target
    {
        juce::String typeName;
        juce::String deviceName;
    };

    // Every output on every device type, in the order JUCE reports them.
    //
    // Message thread: it rescans every driver EXCEPT the one the board is
    // currently playing through, so a cable plugged in since launch still
    // appears while the live driver is left alone. ASIO drivers are commonly
    // single-client, and rescanning the one in use can fail or interrupt it.
    std::vector<Target> availableTargets();

private:
    class Tap;
    class Output;

    juce::AudioDeviceManager& host_;

    void pushFromTap(const float* const* channels, int numChannels, int numSamples) noexcept;
    void pullForSend(float* const* channels, int numChannels, int numSamples) noexcept;
    void resyncToTarget() noexcept;

    std::unique_ptr<Tap> tap_;
    std::unique_ptr<Output> output_;
    std::unique_ptr<juce::AudioIODevice> device_;

    // The ring. Two channels: a send is a stereo mix, and the board's own
    // output is what is being sent rather than its individual channels.
    static constexpr int kChannels = 2;
    juce::AbstractFifo fifo_{1};
    juce::AudioBuffer<float> ring_;

    std::atomic<bool> running_{false};
    std::atomic<bool> monitorMuted_{false};
    std::atomic<int> underruns_{0};
    std::atomic<int> overruns_{0};
    std::atomic<int> drops_{0};
    std::atomic<int> inserts_{0};
    int tolerance_{0};
    juce::String deviceName_;
    mutable juce::CriticalSection nameLock_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SendBus)
};

} // namespace pedalboard3::engine

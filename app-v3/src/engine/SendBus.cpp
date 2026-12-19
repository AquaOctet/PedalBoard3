#include "SendBus.h"

namespace pedalboard3::engine
{

namespace
{
// Big enough that ordinary scheduling jitter never empties it, small enough
// that the send is not noticeably behind what you hear. At 48 kHz this is
// about 85 ms, half of it the target fill.
constexpr int kRingFrames = 8192;

// How far the fill may wander before a frame is dropped or repeated. Below
// this it is jitter rather than drift, and nudging it would only add work.
constexpr int kToleranceDivisor = 8; // an eighth of the ring
} // namespace

// The main device's callback: forwards to the player, then takes a copy.
class SendBus::Tap : public juce::AudioIODeviceCallback
{
public:
    Tap(SendBus& owner, juce::AudioIODeviceCallback& inner) : owner_(owner), inner_(inner) {}

    void audioDeviceIOCallbackWithContext(const float* const* input,
                                          int numInput,
                                          float* const* output,
                                          int numOutput,
                                          int numSamples,
                                          const juce::AudioIODeviceCallbackContext& context) override
    {
        inner_.audioDeviceIOCallbackWithContext(input, numInput, output, numOutput, numSamples, context);

        // After the player, so this is the board's output and not an empty
        // buffer. Doing nothing while the send is stopped keeps the cost of
        // the feature at one atomic load for everyone not using it.
        if (!owner_.isRunning())
            return;

        owner_.pushFromTap(output, numOutput, numSamples);

        // The monitor mute, AFTER the copy and only while the send is running:
        // the ring already has the audio, so silencing the output here stops
        // you hearing yourself without stopping what the send carries. Master
        // mute cannot do this -- it is inside the graph, so it reaches the tap
        // too and takes the send down with the monitoring.
        //
        // Gated on isRunning so switching the send off always gives the
        // monitoring back, rather than leaving a silent board and a checkbox
        // in another panel to explain it.
        if (owner_.isMonitorMuted())
            for (int ch = 0; ch < numOutput; ++ch)
                if (output[ch] != nullptr)
                    juce::FloatVectorOperations::clear(output[ch], numSamples);
    }

    void audioDeviceAboutToStart(juce::AudioIODevice* device) override { inner_.audioDeviceAboutToStart(device); }
    void audioDeviceStopped() override { inner_.audioDeviceStopped(); }
    void audioDeviceError(const juce::String& message) override { inner_.audioDeviceError(message); }

private:
    SendBus& owner_;
    juce::AudioIODeviceCallback& inner_;
};

// The send device's callback: plays whatever the ring holds.
class SendBus::Output : public juce::AudioIODeviceCallback
{
public:
    explicit Output(SendBus& owner) : owner_(owner) {}

    void audioDeviceIOCallbackWithContext(const float* const*,
                                          int,
                                          float* const* output,
                                          int numOutput,
                                          int numSamples,
                                          const juce::AudioIODeviceCallbackContext&) override
    {
        owner_.pullForSend(output, numOutput, numSamples);
    }

    void audioDeviceAboutToStart(juce::AudioIODevice*) override {}
    void audioDeviceStopped() override {}

private:
    SendBus& owner_;
};

SendBus::SendBus(juce::AudioDeviceManager& host) : host_(host)
{
    ring_.setSize(kChannels, kRingFrames);
    ring_.clear();
    fifo_.setTotalSize(kRingFrames);
    tolerance_ = kRingFrames / kToleranceDivisor;
    output_ = std::make_unique<Output>(*this);
}

SendBus::~SendBus()
{
    stop();
}

juce::AudioIODeviceCallback& SendBus::tapFor(juce::AudioIODeviceCallback& inner)
{
    // Idempotent on purpose. The same tap is registered with the device
    // manager at startup and removed from it at shutdown, so handing back a
    // freshly built one on the second call would remove an object that was
    // never registered and leave the real one dangling on a live device.
    if (tap_ == nullptr)
        tap_ = std::make_unique<Tap>(*this, inner);

    return *tap_;
}

juce::String SendBus::start(const juce::String& typeName, const juce::String& deviceName, double sampleRate)
{
    stop();

    // The host's types, not a second manager's. getAvailableDeviceTypes()
    // scans once and remembers, so by the time anything can call this the
    // scan has already happened and no driver is reopened to find a name.
    juce::AudioIODeviceType* chosen = nullptr;
    for (auto* type : host_.getAvailableDeviceTypes())
    {
        if (type->getTypeName() != typeName)
            continue;
        chosen = type;
        break;
    }

    if (chosen == nullptr)
        return "No audio device type called " + typeName + ".";

    if (!chosen->getDeviceNames(false).contains(deviceName))
        return deviceName + " is not available as an output on " + typeName + ".";

    device_.reset(chosen->createDevice(deviceName, {}));
    if (device_ == nullptr)
        return "Could not open " + deviceName + ".";

    // Two devices at different rates would need resampling, which this does
    // not do. Refusing is better than sending something transposed.
    if (!device_->getAvailableSampleRates().contains(sampleRate))
    {
        device_.reset();
        return deviceName + " cannot run at " + juce::String(sampleRate, 0) +
               " Hz, and the send does not resample. Set both devices to the same rate.";
    }

    const auto error = device_->open(0, (1 << kChannels) - 1, sampleRate, device_->getDefaultBufferSize());
    if (error.isNotEmpty())
    {
        device_.reset();
        return error;
    }

    resyncToTarget();
    underruns_ = 0;
    overruns_ = 0;
    drops_ = 0;
    inserts_ = 0;

    {
        const juce::ScopedLock sl(nameLock_);
        deviceName_ = deviceName;
    }

    // Set before the device starts, so the tap is already filling the ring
    // when the first send callback arrives.
    running_.store(true, std::memory_order_release);
    device_->start(output_.get());
    return {};
}

void SendBus::stop()
{
    // Cleared first: the tap stops pushing before the device goes away, so no
    // callback is in flight when it does.
    running_.store(false, std::memory_order_release);

    if (device_ != nullptr)
    {
        device_->stop();
        device_->close();
        device_.reset();
    }

    const juce::ScopedLock sl(nameLock_);
    deviceName_.clear();
}

juce::String SendBus::getDeviceName() const
{
    const juce::ScopedLock sl(nameLock_);
    return deviceName_;
}

void SendBus::pushFromTap(const float* const* channels, int numChannels, int numSamples) noexcept
{
    if (numChannels <= 0 || numSamples <= 0)
        return;

    int start1 = 0, size1 = 0, start2 = 0, size2 = 0;
    fifo_.prepareToWrite(numSamples, start1, size1, start2, size2);

    if (size1 + size2 < numSamples)
    {
        // Nowhere to put it. Dropping is the lesser evil: the alternative is
        // making the board's audio thread wait on a send.
        overruns_.fetch_add(1, std::memory_order_relaxed);
    }

    for (int ch = 0; ch < kChannels; ++ch)
    {
        // A mono board feeds both sides rather than sending one channel of
        // silence.
        const auto* src = channels[juce::jmin(ch, numChannels - 1)];
        if (src == nullptr)
            continue;
        if (size1 > 0)
            ring_.copyFrom(ch, start1, src, size1);
        if (size2 > 0)
            ring_.copyFrom(ch, start2, src + size1, size2);
    }

    fifo_.finishedWrite(size1 + size2);
}

void SendBus::pullForSend(float* const* channels, int numChannels, int numSamples) noexcept
{
    if (numSamples <= 0)
        return;

    const auto correction =
        sendCorrectionFor(fifo_.getNumReady(), kRingFrames, sendTargetFill(kRingFrames), tolerance_, numSamples);

    if (correction == SendCorrection::Resync)
    {
        if (fifo_.getNumReady() < numSamples)
            underruns_.fetch_add(1, std::memory_order_relaxed);

        resyncToTarget();

        for (int ch = 0; ch < numChannels; ++ch)
            if (channels[ch] != nullptr)
                juce::FloatVectorOperations::clear(channels[ch], numSamples);
        return;
    }

    // One frame either way is 21 microseconds at 48 kHz: inaudible on its
    // own, and it is what stops the ring walking into a real glitch.
    int wanted = numSamples;
    if (correction == SendCorrection::Drop)
    {
        ++wanted;
        drops_.fetch_add(1, std::memory_order_relaxed);
    }
    else if (correction == SendCorrection::Insert)
    {
        --wanted;
        inserts_.fetch_add(1, std::memory_order_relaxed);
    }

    int start1 = 0, size1 = 0, start2 = 0, size2 = 0;
    fifo_.prepareToRead(wanted, start1, size1, start2, size2);

    const int taken = juce::jmin(size1 + size2, numSamples);
    for (int ch = 0; ch < numChannels; ++ch)
    {
        auto* dst = channels[ch];
        if (dst == nullptr)
            continue;

        const int source = juce::jmin(ch, kChannels - 1);
        const int first = juce::jmin(size1, taken);
        if (first > 0)
            juce::FloatVectorOperations::copy(dst, ring_.getReadPointer(source, start1), first);
        if (taken > first)
            juce::FloatVectorOperations::copy(dst + first, ring_.getReadPointer(source, start2), taken - first);

        // An inserted frame repeats the last one rather than leaving a hole.
        for (int i = taken; i < numSamples; ++i)
            dst[i] = taken > 0 ? dst[taken - 1] : 0.0f;
    }

    fifo_.finishedRead(size1 + size2);
}

void SendBus::resyncToTarget() noexcept
{
    // Back to the middle, with silence rather than whatever was stale. The
    // discontinuity has already happened; this is about not repeating it in
    // another few seconds. The clear is a memset of the ring, which is more
    // work than a callback usually does -- acceptable because a resync is the
    // exception, and the alternative is sending whatever was left behind.
    fifo_.reset();
    ring_.clear();

    int start1 = 0, size1 = 0, start2 = 0, size2 = 0;
    fifo_.prepareToWrite(sendTargetFill(kRingFrames), start1, size1, start2, size2);
    fifo_.finishedWrite(size1 + size2);
}

std::vector<SendBus::Target> SendBus::availableTargets()
{
    std::vector<Target> targets;

    // Whatever the board is playing through right now is left untouched. A
    // second AudioDeviceManager here, which is what this used to build, would
    // scan every driver from scratch on every open of the Audio Devices
    // dialog -- including the ASIO one already open as the board's output.
    const auto* current = host_.getCurrentAudioDevice();
    const auto liveType = current != nullptr ? current->getTypeName() : juce::String();

    for (auto* type : host_.getAvailableDeviceTypes())
    {
        if (type->getTypeName() != liveType)
            type->scanForDevices();

        for (const auto& name : type->getDeviceNames(false))
            targets.push_back({type->getTypeName(), name});
    }

    return targets;
}

SendBus::Stats SendBus::stats() const noexcept
{
    Stats s;
    s.fill = fifo_.getNumReady();
    s.capacity = kRingFrames;
    s.underruns = underruns_.load(std::memory_order_relaxed);
    s.overruns = overruns_.load(std::memory_order_relaxed);
    s.drops = drops_.load(std::memory_order_relaxed);
    s.inserts = inserts_.load(std::memory_order_relaxed);
    return s;
}

} // namespace pedalboard3::engine

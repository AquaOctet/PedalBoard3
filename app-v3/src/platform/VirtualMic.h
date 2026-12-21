#pragma once

#include <juce_core/juce_core.h>

#include <vector>

namespace pedalboard3::platform
{

// "Pedalboard OUT" (#163): a virtual microphone other apps (Discord, Zoom,
// OBS, a browser call) can pick as an input, carrying the board's output.
//
// On Linux it is a PipeWire virtual source the installer creates
// (installer/linux/install.sh). While the board runs on the JACK driver, which
// on PipeWire is the same graph, the board's main pair is connected to it as
// well as to the speakers: same clock, no ring, no added latency. That is the
// difference from the send (SendBus), which has to bridge two device clocks.
//
// Windows and macOS have no such device of their own yet; see
// docs/design/2026-12-21-virtual-output-device.md for what building one would take.

// The JACK client name of the virtual source: its node.description, which is
// what PipeWire's JACK layer names the client after.
inline constexpr const char* kVirtualMicClient = "Pedalboard OUT";

// Our own JACK client name. The build sets JUCE_JACK_CLIENT_NAME; JUCE's own
// default stands in when it does not.
#ifdef JUCE_JACK_CLIENT_NAME
inline constexpr const char* kOwnJackClient = JUCE_JACK_CLIENT_NAME;
#else
inline constexpr const char* kOwnJackClient = "JUCEJack";
#endif

struct PortLink
{
    juce::String from;
    juce::String to;

    bool operator==(const PortLink& other) const { return from == other.from && to == other.to; }
};

// Which of our JACK ports go to which input of Pedalboard OUT. JUCE names a
// device's ports "out_<channel + 1>" for every channel the device has, active
// or not, so the board's main pair is the first two ACTIVE output channels.
// A single active output feeds both sides; none means nothing to link.
std::vector<PortLink> planVirtualMicLinks(const juce::String& ownClient, const juce::BigInteger& activeOutputs);

// Makes the links on the running JACK server, through a short-lived client of
// its own. Returns how many of them are in place afterwards, links that were
// already there included. 0, and nothing else happens, when there is no JACK
// library, no server, or no Pedalboard OUT. Message thread; never real time.
int linkVirtualMic(const std::vector<PortLink>& links);

} // namespace pedalboard3::platform

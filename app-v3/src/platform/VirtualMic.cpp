#include "VirtualMic.h"

namespace pedalboard3::platform
{

std::vector<PortLink> planVirtualMicLinks(const juce::String& ownClient, const juce::BigInteger& activeOutputs)
{
    std::vector<int> channels;
    for (int bit = activeOutputs.findNextSetBit(0); bit >= 0 && channels.size() < 2;
         bit = activeOutputs.findNextSetBit(bit + 1))
        channels.push_back(bit);

    if (channels.empty())
        return {};

    if (channels.size() == 1)
        channels.push_back(channels.front());

    const auto ours = [&](int channel) { return ownClient + ":out_" + juce::String(channel + 1); };
    const juce::String mic(kVirtualMicClient);

    return {{ours(channels[0]), mic + ":input_FL"}, {ours(channels[1]), mic + ":input_FR"}};
}

} // namespace pedalboard3::platform

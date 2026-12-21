#include "platform/VirtualMic.h"

#include <catch2/catch_test_macros.hpp>

using pedalboard3::platform::planVirtualMicLinks;
using pedalboard3::platform::PortLink;

namespace
{
juce::BigInteger channels(std::initializer_list<int> bits)
{
    juce::BigInteger set;
    for (const int bit : bits)
        set.setBit(bit);
    return set;
}
} // namespace

TEST_CASE("VirtualMic: the main pair goes to Pedalboard OUT's left and right (#163)", "[virtualmic]")
{
    const auto links = planVirtualMicLinks("Pedalboard 3", channels({0, 1}));

    REQUIRE(links == std::vector<PortLink>{{"Pedalboard 3:out_1", "Pedalboard OUT:input_FL"},
                                           {"Pedalboard 3:out_2", "Pedalboard OUT:input_FR"}});
}

TEST_CASE("VirtualMic: the main pair is the first two ACTIVE outputs, not ports 1 and 2", "[virtualmic]")
{
    // A six-output interface with the board on outputs 3 and 4: JUCE still
    // names the ports after the channel, so out_3 and out_4 are the pair.
    const auto links = planVirtualMicLinks("Pedalboard 3", channels({2, 3, 5}));

    REQUIRE(links == std::vector<PortLink>{{"Pedalboard 3:out_3", "Pedalboard OUT:input_FL"},
                                           {"Pedalboard 3:out_4", "Pedalboard OUT:input_FR"}});
}

TEST_CASE("VirtualMic: a single output feeds both sides", "[virtualmic]")
{
    const auto links = planVirtualMicLinks("Pedalboard 3", channels({0}));

    REQUIRE(links == std::vector<PortLink>{{"Pedalboard 3:out_1", "Pedalboard OUT:input_FL"},
                                           {"Pedalboard 3:out_1", "Pedalboard OUT:input_FR"}});
}

TEST_CASE("VirtualMic: no active output links nothing", "[virtualmic]")
{
    REQUIRE(planVirtualMicLinks("Pedalboard 3", {}).empty());
}

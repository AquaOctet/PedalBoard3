// Tests for engine::sendCorrectionFor (engine/SendCorrection.h): keeping a
// send in step with a device on a different clock (#154).
//
// The policy, not the plumbing. Two sound cards disagreeing about what 48 kHz
// means is the whole problem, and it is the part that cannot be tested by
// listening to it for ten minutes and hearing nothing.

#include <catch2/catch_test_macros.hpp>

#include "engine/SendCorrection.h"

using namespace pedalboard3::engine;

namespace
{
constexpr int kCapacity = 4096;
constexpr int kTarget = sendTargetFill(kCapacity); // 2048
constexpr int kTolerance = 256;
constexpr int kBlock = 512;

SendCorrection at(int fill)
{
    return sendCorrectionFor(fill, kCapacity, kTarget, kTolerance, kBlock);
}
} // namespace

TEST_CASE("sendCorrectionFor: sitting near the target needs nothing done", "[engine][send]")
{
    REQUIRE(at(kTarget) == SendCorrection::Pass);
    REQUIRE(at(kTarget + kTolerance) == SendCorrection::Pass);
    REQUIRE(at(kTarget - kTolerance) == SendCorrection::Pass);
}

TEST_CASE("sendCorrectionFor: a ring filling up drops a frame, one that is emptying repeats one", "[engine][send]")
{
    // Which way round matters and is easy to get backwards. A ring filling up
    // means the send is consuming more slowly than the board produces, so the
    // send takes one extra frame to catch up.
    REQUIRE(at(kTarget + kTolerance + 1) == SendCorrection::Drop);
    REQUIRE(at(kTarget - kTolerance - 1) == SendCorrection::Insert);
}

TEST_CASE("sendCorrectionFor: too little to play is a resync, not a nudge", "[engine][send]")
{
    // The one that matters. Below a block there is nothing to shave a frame
    // off -- the glitch is already happening, and pretending otherwise would
    // play whatever the ring happens to hold.
    REQUIRE(at(kBlock - 1) == SendCorrection::Resync);
    REQUIRE(at(0) == SendCorrection::Resync);
}

TEST_CASE("sendCorrectionFor: no room for the next push is also a resync", "[engine][send]")
{
    // The other end of the same failure. The board is about to write a block
    // that will not fit, so the choice is made here rather than by whichever
    // thread happens to notice first.
    REQUIRE(at(kCapacity - kBlock + 1) == SendCorrection::Resync);
    REQUIRE(at(kCapacity) == SendCorrection::Resync);
}

TEST_CASE("sendCorrectionFor: a resync beats a nudge when both apply", "[engine][send]")
{
    // A ring nearly full is both "drop a frame" and "cannot fit the next
    // push". Dropping one frame would not save it, so the answer has to be
    // the one that does.
    const auto nearlyFull = kCapacity - kBlock + 1;
    REQUIRE(nearlyFull > kTarget + kTolerance); // the Drop condition holds too
    REQUIRE(at(nearlyFull) == SendCorrection::Resync);
}

TEST_CASE("sendTargetFill: aims at half the ring, so drift has room either way", "[engine][send]")
{
    REQUIRE(sendTargetFill(4096) == 2048);
    REQUIRE(sendTargetFill(0) == 0);
}

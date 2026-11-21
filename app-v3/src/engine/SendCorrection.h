#pragma once

namespace pedalboard3::engine
{

// Keeping a send in step with the device it is sent to (#154).
//
// The board runs on one device's clock and the send plays out on another's.
// Two devices nominally at 48 kHz are never at the same 48 kHz, so the ring
// between them creeps towards empty or full and eventually glitches. How
// quickly depends on the pair -- minutes on a good day, and it never settles
// by itself.
//
// This is the decision the send's own callback makes each block, kept apart
// from the audio code so it can be reasoned about and tested without two
// sound cards and an afternoon.

enum class SendCorrection
{
    Pass,   // in step: play the block as it is
    Drop,   // running late: play one frame fewer and catch up
    Insert, // running early: play one frame twice and wait
    Resync  // too far gone to nudge: refill to the target and carry on
};

// `fill` is the frames waiting in the ring, `capacity` the ring's size,
// `target` the fill we try to hold, `tolerance` how far it may wander before
// being nudged, and `block` the frames this callback is about to take.
//
// Nudging one frame at a time is the point: a dropped or repeated frame at
// 48 kHz is 21 microseconds, which is inaudible on speech and barely audible
// on anything. A resync is not -- it is a real discontinuity -- so it is kept
// for the cases where the ring has already run out of answers.
constexpr SendCorrection sendCorrectionFor(int fill, int capacity, int target, int tolerance, int block) noexcept
{
    // Not enough to play, or no room for the next push: nudging cannot help
    // from here, because the damage is this block rather than the next one.
    if (fill < block || fill + block > capacity)
        return SendCorrection::Resync;

    if (fill > target + tolerance)
        return SendCorrection::Drop;

    if (fill < target - tolerance)
        return SendCorrection::Insert;

    return SendCorrection::Pass;
}

// The fill to aim for: half the ring, so there is equal room to drift in
// either direction before anything has to be done about it.
constexpr int sendTargetFill(int capacity) noexcept
{
    return capacity / 2;
}

} // namespace pedalboard3::engine

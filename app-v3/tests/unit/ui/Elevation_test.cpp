#include "ui/Elevation.h"

#include <catch2/catch_test_macros.hpp>

using namespace pedalboard3::ui;

namespace
{
// Perceived lightness is what "above" and "below" mean to the eye; the raw
// 32-bit value does not order the way the ramp is meant to.
float lightness(juce::Colour c)
{
    return c.getPerceivedBrightness();
}
} // namespace

TEST_CASE("Elevation: the ramp runs recessed, flush, raised", "[ui][elevation]")
{
    // The order IS the contract (VR-U3). The canvas used to be a step lighter
    // than the panels around it, which is why the subject of the app read as
    // the hole in the middle of it. If this ever inverts again, that is the
    // regression, and it is not one anybody notices from a code review.
    const auto recessed = lightness(elevation::surfaceFor(elevation::Level::Recessed));
    const auto flush = lightness(elevation::surfaceFor(elevation::Level::Flush));
    const auto raised = lightness(elevation::surfaceFor(elevation::Level::Raised));

    REQUIRE(recessed < flush);
    REQUIRE(flush < raised);
}

TEST_CASE("Elevation: the canvas is below the panels it sits between", "[ui][elevation]")
{
    // Named explicitly because this is the inversion VR-U3 exists to fix: the
    // canvas against the sidebars either side of it, and against the cards on
    // top of it.
    REQUIRE(lightness(tokens::bgCanvas) < lightness(tokens::bgSidebar));
    REQUIRE(lightness(tokens::bgCanvas) < lightness(tokens::bgCard));
}

TEST_CASE("Elevation: a card's header is lighter than its body", "[ui][elevation]")
{
    // The separation is by value, not by the hairline alone, so the header has
    // to actually differ -- a token that drifted back to bgCard would leave
    // the line doing all the work again and nothing would fail.
    REQUIRE(lightness(tokens::bgCardHeader) > lightness(tokens::bgCard));
}

TEST_CASE("Elevation: the edge colours are translucent", "[ui][elevation]")
{
    // They are drawn OVER a fill, so an opaque value would paint a bar across
    // the top of every card rather than catch light on its edge.
    REQUIRE(tokens::edgeHighlight.getAlpha() < 255);
    REQUIRE(tokens::edgeShade.getAlpha() < 255);
    REQUIRE(tokens::edgeHighlight.getAlpha() > 0);
    REQUIRE(tokens::edgeShade.getAlpha() > 0);
}

TEST_CASE("Elevation: degenerate bounds draw nothing rather than assert", "[ui][elevation]")
{
    // Both helpers run every repaint, including the frame where a card is
    // being created and has no size yet.
    juce::Image image(juce::Image::ARGB, 10, 10, true);
    juce::Graphics g(image);

    REQUIRE_NOTHROW(elevation::drawRaisedEdge(g, {}, 3.0f));
    REQUIRE_NOTHROW(elevation::drawRaisedEdge(g, {0.0f, 0.0f, 0.0f, 12.0f}, 3.0f));
    REQUIRE_NOTHROW(elevation::drawRecessedEdge(g, {}, 10));
    REQUIRE_NOTHROW(elevation::drawRecessedEdge(g, {0, 0, 40, 40}, 0));
}

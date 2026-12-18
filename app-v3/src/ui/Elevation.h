#pragma once

#include "ColourScheme.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace pedalboard3::ui::elevation
{

// The elevation ramp (VR-U3, deferred here from VR-U1 which had no consumer).
//
// Before this, every region of the window was the same flat rectangle: one
// radius, one 1 px border, one fill, from the search field to the plugin cards
// to the three panels. Nothing was drawn to be looked at, so nothing was.
//
// Two helpers draw every raised and recessed surface, so "how far off the page
// is this" is one decision made once rather than a colour chosen per
// component.

// How far a surface sits from the page. The order is the contract: Recessed is
// below the panels, Flush is level with them, Raised is above.
enum class Level
{
    Recessed, // the canvas: things sit ON it
    Flush,    // the panels: the frame around the work
    Raised    // the cards: hardware on the canvas
};

// The fill for a level. A free function rather than three tokens so the ramp
// can be asserted monotonic in a test instead of agreed by eye.
inline juce::Colour surfaceFor(Level level) noexcept
{
    switch (level)
    {
    case Level::Recessed:
        return tokens::bgCanvas;
    case Level::Raised:
        return tokens::bgCard;
    case Level::Flush:
    default:
        return tokens::bgSidebar;
    }
}

// A light along the top edge and a shade along the bottom, inside `shape`.
// The caller has already filled it; this is the edge that makes it read as
// standing off the surface behind it.
inline void drawRaisedEdge(juce::Graphics& g, const juce::Rectangle<float>& bounds, float radius)
{
    if (bounds.getWidth() <= 0.0f || bounds.getHeight() <= 0.0f)
        return;

    const juce::Graphics::ScopedSaveState state(g);
    juce::Path shape;
    shape.addRoundedRectangle(bounds, radius);
    g.reduceClipRegion(shape);

    // Inset by half a pixel so the stroke lands on the edge rather than
    // straddling it, which at 1 px reads as a blurred border.
    g.setColour(tokens::edgeHighlight);
    g.drawLine(bounds.getX() + radius, bounds.getY() + 0.5f, bounds.getRight() - radius, bounds.getY() + 0.5f, 1.0f);

    g.setColour(tokens::edgeShade);
    g.drawLine(
        bounds.getX() + radius, bounds.getBottom() - 0.5f, bounds.getRight() - radius, bounds.getBottom() - 0.5f, 1.0f);
}

// The inverse, drawn just inside the edges of a recessed area: a shade at the
// top and along the sides, so the region reads as cut into the window rather
// than painted on it. `depth` is how far the shade reaches.
inline void drawRecessedEdge(juce::Graphics& g, const juce::Rectangle<int>& bounds, int depth)
{
    if (bounds.isEmpty() || depth <= 0)
        return;

    const auto shade = tokens::edgeShade;
    const auto clear = shade.withAlpha(0.0f);
    const auto x = static_cast<float>(bounds.getX());
    const auto y = static_cast<float>(bounds.getY());
    const auto d = static_cast<float>(depth);

    // Top, darkest: light comes from above, so that is the lip that shadows.
    g.setGradientFill(juce::ColourGradient(shade, x, y, clear, x, y + d, false));
    g.fillRect(bounds.withHeight(depth));

    // The sides, at half the reach -- enough to close the recess without
    // drawing a frame around the canvas, which is the thing VR-U3 is removing.
    const int side = juce::jmax(1, depth / 2);
    const auto sideFrom = shade.withMultipliedAlpha(0.6f);

    g.setGradientFill(juce::ColourGradient(sideFrom, x, y, clear, x + static_cast<float>(side), y, false));
    g.fillRect(bounds.withWidth(side));

    const auto right = static_cast<float>(bounds.getRight());
    g.setGradientFill(juce::ColourGradient(sideFrom, right, y, clear, right - static_cast<float>(side), y, false));
    g.fillRect(bounds.withTrimmedLeft(bounds.getWidth() - side));
}

} // namespace pedalboard3::ui::elevation

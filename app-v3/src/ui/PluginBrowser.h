#pragma once

#include "AppContext.h"
#include "BrowserModel.h"
#include "ColourScheme.h"
#include "SegmentedControl.h"

#include "../session/Patch.h" // PatchConnection, for the splice target (#142)

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace pedalboard3::ui
{

// Add the browser entry `id` ("plugin:<identifier>" or "internal:<typeId>")
// through the edit history, so it can be undone, and put it at the front of
// the recents. `position` is where its card goes (model coordinates, see
// ui/CanvasLayout.h), for a drop on the canvas; without one it lands at the
// end of the chain. Returns false (nothing added) when the id is unknown or
// the chain can't take an add right now (Session busy, or the live graph
// isn't the active slot's).
// `state`: a built-in's starting state (a File Player dropped with its file).
// `insertInto`: a cable the new node is spliced into rather than appended to
// the end of the chain -- a drop that landed on one (#142).
bool addBrowserEntry(AppContext& ctx,
                     const juce::String& id,
                     std::optional<juce::Point<float>> position,
                     const juce::MemoryBlock& state = {},
                     std::optional<session::PatchConnection> insertInto = std::nullopt);

// The browser entry id a drag carries, or empty when the drag isn't from the
// browser.
juce::String browserDragId(const juce::var& dragDescription);

// Whether a built-in can be added now: the Metronome and the Looper only while
// their feature is available (optional-features U4); every other built-in
// always.
bool builtInAvailable(AppContext& ctx, const juce::String& internalType);

// Everything the browser and the Add Plugin menu offer: the built-ins available
// now, the scanned effects and instruments, and the plugins the user blocked,
// marked as such (#166).
std::vector<browser::Entry> browserEntries(AppContext& ctx);

// Block or unblock the plugin behind browser entry `id` ("plugin:<identifier>")
// and save the choice (#166). A blocked plugin leaves the browser's lists and
// the Add Plugin menu, and a board that uses it loads a placeholder instead,
// from the next time the board is opened. Returns false for an id that isn't a
// scanned plugin.
bool setBrowserEntryBlocked(AppContext& ctx, const juce::String& id, bool blocked);

// The plugin browser (UI refresh U5): a 256 px right-hand panel with a
// search box, category chips and the Built-in / Recently used / Effects /
// Instruments / Blocked groups. A double-click adds at the end of the chain;
// dragging a row onto the canvas adds it where it lands (SignalCanvas is the
// drop target); right-click blocks or unblocks a plugin (#166). The three-bar
// toggle at the top-right collapses the panel to its strip.
//
// Threading: message thread only. Listens to the known plugin list (a scan
// adds plugins) and to Session (an add refreshes the recents).
class PluginBrowser : public juce::Component,
                      private juce::ListBoxModel,
                      private juce::ChangeListener,
                      private juce::ScrollBar::Listener
{
public:
    explicit PluginBrowser(AppContext& ctx);
    ~PluginBrowser() override;

    void paint(juce::Graphics&) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress&) override;

    // Scrolls the list, for the UI snapshot tool: the pinned section heading
    // (#143) is indistinguishable from the real one until something has
    // scrolled under it.
    void scrollListTo(int pixels);

    // Installed by MainWindow's root component.
    std::function<void()> onCollapse; // the three-bar toggle
    std::function<void()> onDismiss;  // an add or Escape: close a slid-open panel

private:
    struct Row
    {
        bool header{false};
        juce::String title; // header rows
        browser::Entry entry;
        // The format this row's section shares, or empty when it is mixed: the
        // header prints it once, or every row prints its own (VR-U4).
        juce::String sharedFormat;
    };

    // The section heading pinned to the top of the list while its rows scroll
    // under it (#143). In a short window three headings were on screen at once
    // and scrolling moved you heading to heading; now exactly one is always
    // there, saying which list you are in.
    class StickyHeader;

    int getNumRows() override;
    void paintListBoxItem(int rowNumber, juce::Graphics&, int width, int height, bool rowIsSelected) override;
    // Shared by the real header rows and the pinned one, so they cannot drift.
    void paintHeaderRow(const Row& row, juce::Graphics&, int width, int height) const;
    void scrollBarMoved(juce::ScrollBar*, double) override;
    void updateSticky(); // which heading is pinned, and how far it has been pushed
    void listBoxItemDoubleClicked(int row, const juce::MouseEvent&) override;
    void listBoxItemClicked(int row, const juce::MouseEvent&) override; // right-click: Block / Unblock
    void setBlocked(const juce::String& id, bool blocked);
    juce::var getDragSourceDescription(const juce::SparseSet<int>& rowsToDescribe) override;
    void changeListenerCallback(juce::ChangeBroadcaster*) override;

    void rebuildEntries(); // the known plugins changed
    void rebuildFilters();
    void refilter(); // the search, the chip or the recents changed

    AppContext& ctx_;
    std::vector<browser::Entry> entries_;
    std::vector<Row> rows_;
    juce::String chip_{browser::kAllChip};

    juce::ShapeButton toggle_{"Plugin browser", tokens::fgMuted, tokens::fgPrimary, tokens::accentPrimary};
    juce::TextEditor search_;
    SegmentedControl filter_;
    juce::ListBox list_;
    std::unique_ptr<StickyHeader> sticky_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginBrowser)
};

// The browser collapsed to a 48 px strip on the right: its three-bar toggle
// opens the panel (docked on a wide window, slid over the canvas on a narrow
// one).
class BrowserRail : public juce::Component
{
public:
    BrowserRail();

    void paint(juce::Graphics&) override;
    void resized() override;

    std::function<void()> onOpenPanel;

private:
    juce::ShapeButton toggle_{"Plugin browser", tokens::fgMuted, tokens::fgPrimary, tokens::accentPrimary};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(BrowserRail)
};

} // namespace pedalboard3::ui

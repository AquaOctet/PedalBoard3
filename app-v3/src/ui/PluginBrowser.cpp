#include "PluginBrowser.h"
#include "engine/processors/LooperProcessor.h"
#include "engine/processors/MetronomeProcessor.h"
#include "Metrics.h"
#include "session/FeatureGate.h"

#include "engine/PluginHost.h"
#include "Fonts.h"
#include "Icons.h"
#include "session/BankDocument.h"
#include "session/EditHistory.h"
#include "session/Preferences.h"
#include "session/Session.h"

namespace pedalboard3::ui
{

namespace
{
constexpr int kPad = metrics::kSpaceXl;
constexpr int kHeaderHeight = metrics::kPanelHeader;
constexpr int kSearchHeight = metrics::kSearchHeight;
constexpr int kFooterHeight = metrics::kFooterBrowser;
constexpr int kRowHeight = metrics::kRowList;

const juce::String kPluginPrefix{"plugin:"};
const juce::String kInternalPrefix{"internal:"};
const juce::String kDragPrefix{"pb3browser:"};
} // namespace

namespace
{
// A new Metronome or Looper starts from its Settings section (optional-features
// U2, KD7); other types start from their defaults.
juce::MemoryBlock settingsStateFor(AppContext& ctx, const juce::String& internalType)
{
    if (internalType == "MetronomeProcessor")
        return engine::processors::MetronomeProcessor::stateWithLevel(ctx.preferences.getNewMetronomeLevel());
    if (internalType == "LooperProcessor")
        if (const auto folder = ctx.preferences.getLooperFolder(); folder != juce::File())
            return engine::processors::LooperProcessor::stateForFolder(folder);
    return {};
}
} // namespace

bool builtInAvailable(AppContext& ctx, const juce::String& internalType)
{
    const auto feature = session::featureForNodeType(internalType);
    return !feature.has_value() || ctx.features.isAvailable(*feature);
}

std::vector<browser::Entry> browserEntries(AppContext& ctx)
{
    std::vector<browser::Entry> entries;
    for (const auto& type : ctx.pluginHost.getInternalNodeTypes())
        if (builtInAvailable(ctx, type.typeId))
            entries.push_back(
                {kInternalPrefix + type.typeId, type.displayName, {}, "Built-in", browser::kBuiltInChip, true});
    // Effects and instruments alike (#166), then the ones the user blocked.
    const auto add = [&entries](const juce::PluginDescription& desc, bool blocked)
    {
        entries.push_back({kPluginPrefix + desc.createIdentifierString(),
                           desc.name,
                           desc.manufacturerName,
                           desc.pluginFormatName,
                           browser::chipForCategory(desc.category),
                           false,
                           desc.isInstrument,
                           blocked});
    };
    for (const auto& desc : ctx.pluginHost.getAddablePlugins())
        add(desc, false);
    for (const auto& desc : ctx.pluginHost.getBlockedPlugins())
        add(desc, true);
    return entries;
}

bool addBrowserEntry(AppContext& ctx,
                     const juce::String& id,
                     std::optional<juce::Point<float>> position,
                     const juce::MemoryBlock& state,
                     std::optional<session::PatchConnection> insertInto)
{
    // The same rule as the top bar's Add Plugin: only while Session is idle
    // and the chain is the live graph.
    if (ctx.session.getState() != session::Session::State::Idle || !ctx.bankDocument.isLiveCaptureEnabled())
        return false;

    if (id.startsWith(kInternalPrefix))
    {
        const auto type = id.fromFirstOccurrenceOf(kInternalPrefix, false, false);
        if (!builtInAvailable(ctx, type))
            return false; // switched off since the list or the drag began
        ctx.editHistory.addInternalNode(
            type, position, state.getSize() > 0 ? state : settingsStateFor(ctx, type), insertInto);
    }
    else if (id.startsWith(kPluginPrefix))
    {
        const auto identifier = id.fromFirstOccurrenceOf(kPluginPrefix, false, false);
        const auto addable = ctx.pluginHost.getAddablePlugins();
        const auto* desc =
            std::find_if(addable.begin(),
                         addable.end(),
                         [&identifier](const auto& d) { return d.createIdentifierString() == identifier; });
        if (desc == addable.end())
            return false; // not scanned, or blocked
        ctx.editHistory.addPlugin(*desc, position, insertInto);
    }
    else
    {
        return false;
    }

    ctx.preferences.setRecentPlugins(browser::pushRecent(ctx.preferences.getRecentPlugins(), id));
    return true;
}

bool setBrowserEntryBlocked(AppContext& ctx, const juce::String& id, bool blocked)
{
    if (!id.startsWith(kPluginPrefix))
        return false;

    const auto identifier = id.fromFirstOccurrenceOf(kPluginPrefix, false, false);
    for (const auto& desc : ctx.pluginHost.getKnownPlugins())
    {
        if (desc.createIdentifierString() != identifier)
            continue;
        ctx.pluginHost.setBlockedByUser(desc, blocked);
        ctx.preferences.setBlockedPlugins(ctx.pluginHost.getUserBlocked());
        ctx.preferences.flush();
        return true;
    }
    return false;
}

juce::String browserDragId(const juce::var& dragDescription)
{
    const auto text = dragDescription.toString();
    return text.startsWith(kDragPrefix) ? text.fromFirstOccurrenceOf(kDragPrefix, false, false) : juce::String();
}

// ---- PluginBrowser ----------------------------------------------------------------

// The heading pinned over the top of the list. It draws through the browser's
// own paintHeaderRow, so the pinned heading and the one scrolling underneath it
// are the same thing drawn twice rather than two things kept in step by hand.
//
// Opaque on purpose: the ListBox behind it is transparent, so without a fill
// the rows would scroll visibly through the text.
class PluginBrowser::StickyHeader : public juce::Component
{
public:
    explicit StickyHeader(const PluginBrowser& owner) : owner_(owner) { setInterceptsMouseClicks(false, false); }

    void setRow(const Row& row)
    {
        row_ = row;
        repaint();
    }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(tokens::bgSidebar);
        owner_.paintHeaderRow(row_, g, getWidth(), getHeight());
    }

private:
    const PluginBrowser& owner_;
    Row row_;
};

PluginBrowser::PluginBrowser(AppContext& ctx) : ctx_(ctx)
{
    setOpaque(true);
    setWantsKeyboardFocus(true);

    toggle_.setShape(panelSideIcon(PanelSide::Right), false, true, false);
    toggle_.setTooltip("Collapse the plugin browser to its strip (Plugins > Plugin Browser does the same)");
    toggle_.onClick = [this]
    {
        if (onCollapse)
            onCollapse();
    };
    addAndMakeVisible(toggle_);

    search_.setTextToShowWhenEmpty("Search plugins", tokens::fgMuted);
    search_.onTextChange = [this] { refilter(); };
    search_.onEscapeKey = [this] { search_.clear(); };
    addAndMakeVisible(search_);

    filter_.onChange = [this](juce::String chosen)
    {
        chip_ = std::move(chosen);
        refilter();
    };
    addAndMakeVisible(filter_);

    list_.setModel(this);
    list_.setRowHeight(kRowHeight);
    list_.setColour(juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
    list_.setColour(juce::ListBox::outlineColourId, juce::Colours::transparentBlack);
    addAndMakeVisible(list_);

    // After the list, so it sits over the rows rather than under them.
    sticky_ = std::make_unique<StickyHeader>(*this);
    addAndMakeVisible(*sticky_);
    list_.getViewport()->getVerticalScrollBar().addListener(this);

    ctx_.pluginHost.getKnownPluginList().addChangeListener(this);
    ctx_.session.addChangeListener(this);
    ctx_.features.addChangeListener(this);
    rebuildEntries();
}

PluginBrowser::~PluginBrowser()
{
    list_.getViewport()->getVerticalScrollBar().removeListener(this);
    ctx_.features.removeChangeListener(this);
    ctx_.session.removeChangeListener(this);
    ctx_.pluginHost.getKnownPluginList().removeChangeListener(this);
    list_.setModel(nullptr);
}

void PluginBrowser::changeListenerCallback(juce::ChangeBroadcaster* source)
{
    if (source == &ctx_.pluginHost.getKnownPluginList() || source == &ctx_.features)
        rebuildEntries(); // new plugins, or a built-in switched on or off
    else
        refilter(); // a Session change: an add may have updated the recents
}

void PluginBrowser::rebuildEntries()
{
    entries_ = browserEntries(ctx_);

    search_.setTextToShowWhenEmpty("Search " + juce::String(entries_.size()) + " plugins", tokens::fgMuted);
    rebuildFilters();
    refilter();
}

void PluginBrowser::rebuildFilters()
{
    const auto chips = browser::chipsFor(entries_);
    chip_ = browser::keepOrResetChip(chips, chip_);
    filter_.setOptions(chips, chip_);
    resized();
}

void PluginBrowser::refilter()
{
    rows_.clear();
    for (auto& group : browser::groupsFor(entries_, ctx_.preferences.getRecentPlugins(), search_.getText(), chip_))
    {
        const auto shared = browser::sharedFormat(group);
        rows_.push_back({true, group.title, {}, shared});
        for (auto& entry : group.entries)
            rows_.push_back({false, {}, std::move(entry), shared});
    }
    list_.updateContent();
    list_.repaint();
    updateSticky(); // the sections changed under it
}

void PluginBrowser::paint(juce::Graphics& g)
{
    g.fillAll(tokens::bgSidebar);
    g.setColour(tokens::borderDefault);
    g.drawVerticalLine(0, 0.0f, static_cast<float>(getHeight()));
    g.drawHorizontalLine(getHeight() - kFooterHeight, 1.0f, static_cast<float>(getWidth()));

    // No PLUGINS caption. A panel of plugins with a "Search 12 plugins" box in
    // it does not need a label saying what it is, any more than the bank or
    // the mappings panel did (VR-U4).
    g.setColour(tokens::fgMuted);
    g.setFont(juce::Font(juce::FontOptions(12.0f)));
    g.drawFittedText("Drag onto the canvas, or double-click to add at the end of the chain.",
                     getLocalBounds().removeFromBottom(kFooterHeight).reduced(kPad, 6),
                     juce::Justification::centredLeft,
                     2);
}

void PluginBrowser::resized()
{
    auto area = getLocalBounds();
    auto header = area.removeFromTop(kHeaderHeight).reduced(kPad, 6);
    // The outer top corner, on the same vertical line as the top bar's
    // icon buttons (#120): the master mute sits directly above this one
    // and the two were nine pixels apart.
    toggle_.setBounds(
        header.removeFromRight(metrics::kIconButtonSize).withSizeKeepingCentre(metrics::kIconSize, metrics::kIconSize));
    area.removeFromBottom(kFooterHeight);

    auto body = area.reduced(kPad, 0);
    search_.setBounds(body.removeFromTop(kSearchHeight));
    body.removeFromTop(8);
    const int filterHeight = filter_.heightForWidth(body.getWidth());
    filter_.setBounds(body.removeFromTop(filterHeight));
    body.removeFromTop(8);
    // Whole rows only. Sized to whatever height was left over, the list slices
    // its last row horizontally against the footer rule, which reads as a
    // rendering fault rather than as a list that continues below (#143).
    auto listArea = body.withTrimmedLeft(-6).withTrimmedRight(-6);
    if (kRowHeight > 0)
        listArea = listArea.withHeight(listArea.getHeight() / kRowHeight * kRowHeight);
    list_.setBounds(listArea);

    updateSticky();
}

void PluginBrowser::scrollListTo(int pixels)
{
    list_.getViewport()->setViewPosition(0, juce::jmax(0, pixels));
    updateSticky();
}

void PluginBrowser::scrollBarMoved(juce::ScrollBar*, double)
{
    updateSticky();
}

void PluginBrowser::updateSticky()
{
    if (sticky_ == nullptr)
        return;

    std::vector<bool> headers;
    headers.reserve(rows_.size());
    for (const auto& row : rows_)
        headers.push_back(row.header);

    const auto pinned = browser::stickyHeadingFor(headers, list_.getViewport()->getViewPositionY(), kRowHeight);
    if (pinned.row < 0)
    {
        sticky_->setVisible(false);
        return;
    }

    const auto bounds = list_.getBounds();
    sticky_->setRow(rows_[static_cast<size_t>(pinned.row)]);
    sticky_->setBounds(bounds.getX(), bounds.getY() + pinned.offset, bounds.getWidth(), kRowHeight);
    sticky_->setVisible(true);
    sticky_->toFront(false);
}

bool PluginBrowser::keyPressed(const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey && onDismiss)
    {
        onDismiss();
        return true;
    }
    return false;
}

int PluginBrowser::getNumRows()
{
    return static_cast<int>(rows_.size());
}

void PluginBrowser::paintListBoxItem(int rowNumber, juce::Graphics& g, int width, int height, bool rowIsSelected)
{
    if (rowNumber < 0 || rowNumber >= static_cast<int>(rows_.size()))
        return;
    const auto& row = rows_[static_cast<size_t>(rowNumber)];
    auto area = juce::Rectangle<int>(0, 0, width, height).reduced(6, 2);

    if (row.header)
    {
        paintHeaderRow(row, g, width, height);
        return;
    }

    if (rowIsSelected)
    {
        g.setColour(tokens::bgSecondary);
        g.fillRoundedRectangle(area.toFloat(), 6.0f);
    }

    if (row.sharedFormat.isEmpty())
    {
        // A mixed section, so the format is the only thing telling a built-in
        // from a plugin of the same name.
        g.setColour(tokens::fgMuted);
        g.setFont(fonts::ui(10.0f));
        g.drawText(row.entry.format, area.removeFromRight(52), juce::Justification::centredRight);
    }

    // A blocked plugin is listed so it can be found and unblocked, dimmed
    // because it can't be added (#166).
    g.setColour(row.entry.blocked ? tokens::fgMuted : tokens::fgPrimary);
    g.setFont(fonts::ui(14.0f));
    g.drawText(row.entry.name, area.withTrimmedLeft(metrics::kSpaceMd), juce::Justification::centredLeft, true);
}

void PluginBrowser::paintHeaderRow(const Row& row, juce::Graphics& g, int width, int height) const
{
    auto header = juce::Rectangle<int>(0, 0, width, height).reduced(6, 2).withTrimmedTop(8);

    // Sentence case at a normal weight, not bold capitals: three section
    // breaks in a list do not need to shout, they need to be findable
    // (VR-U4).
    g.setColour(tokens::fgMuted);

    // The format every row below shares, said once here instead of on each
    // of them -- unless the section is already named after it, because
    // "Built-in / BUILT-IN" is the same decoration this unit is removing.
    if (row.sharedFormat.isNotEmpty() && !row.sharedFormat.equalsIgnoreCase(row.title))
    {
        g.setFont(fonts::ui(10.0f));
        g.drawText(row.sharedFormat.toUpperCase(), header.removeFromRight(52), juce::Justification::centredRight);
    }

    g.setFont(fonts::ui(11.0f, fonts::Weight::Medium));
    g.drawText(row.title, header, juce::Justification::centredLeft);
}

void PluginBrowser::listBoxItemDoubleClicked(int row, const juce::MouseEvent&)
{
    if (row < 0 || row >= static_cast<int>(rows_.size()) || rows_[static_cast<size_t>(row)].header)
        return;
    if (rows_[static_cast<size_t>(row)].entry.blocked)
        return; // right-click unblocks it
    if (addBrowserEntry(ctx_, rows_[static_cast<size_t>(row)].entry.id, std::nullopt) && onDismiss)
        onDismiss();
}

void PluginBrowser::listBoxItemClicked(int row, const juce::MouseEvent& e)
{
    if (!e.mods.isPopupMenu() || row < 0 || row >= static_cast<int>(rows_.size()))
        return;
    const auto entry = rows_[static_cast<size_t>(row)].entry;
    if (rows_[static_cast<size_t>(row)].header || entry.builtIn)
        return; // nothing to block

    // Blocking doesn't touch a board that is already playing: the plugin keeps
    // running there until the board is next opened.
    const bool block = !entry.blocked;
    const auto label = (block ? "Block " : "Unblock ") + entry.name;
    juce::PopupMenu menu;
    menu.addItem(label, [this, id = entry.id, block] { setBlocked(id, block); });
    menu.showMenuAsync(juce::PopupMenu::Options{}.withMousePosition().withDeletionCheck(*this));
}

void PluginBrowser::setBlocked(const juce::String& id, bool blocked)
{
    if (setBrowserEntryBlocked(ctx_, id, blocked))
        rebuildEntries();
}

juce::var PluginBrowser::getDragSourceDescription(const juce::SparseSet<int>& rowsToDescribe)
{
    if (rowsToDescribe.isEmpty())
        return {};
    const int row = rowsToDescribe[0];
    if (row < 0 || row >= static_cast<int>(rows_.size()) || rows_[static_cast<size_t>(row)].header)
        return {};
    if (rows_[static_cast<size_t>(row)].entry.blocked)
        return {}; // can't be added, so can't be dragged
    return kDragPrefix + rows_[static_cast<size_t>(row)].entry.id;
}

// ---- BrowserRail ------------------------------------------------------------------

BrowserRail::BrowserRail()
{
    setOpaque(true);
    toggle_.setShape(panelSideIcon(PanelSide::Right), false, true, false);
    toggle_.setTooltip("Open the plugin browser (Plugins > Plugin Browser does the same)");
    toggle_.onClick = [this]
    {
        if (onOpenPanel)
            onOpenPanel();
    };
    addAndMakeVisible(toggle_);
}

void BrowserRail::paint(juce::Graphics& g)
{
    g.fillAll(tokens::bgSidebar);
    g.setColour(tokens::borderDefault);
    g.drawVerticalLine(0, 0.0f, static_cast<float>(getHeight()));
}

void BrowserRail::resized()
{
    toggle_.setBounds(getLocalBounds().reduced(6, 10).removeFromTop(36).withSizeKeepingCentre(18, 18));
}

} // namespace pedalboard3::ui

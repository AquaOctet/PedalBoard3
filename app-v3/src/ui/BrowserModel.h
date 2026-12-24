#pragma once

#include <juce_core/juce_core.h>

#include <algorithm>
#include <vector>

namespace pedalboard3::ui::browser
{

// The plugin browser's model (UI refresh U5), free of components so the
// headless tests can cover it: category chips, search, the Built-in /
// Recently used / Effects / Instruments / Blocked groups, and the recents list.

struct Entry
{
    juce::String id; // "plugin:<PluginDescription identifier>" or "internal:<typeId>"
    juce::String name;
    juce::String vendor;
    juce::String format;   // "VST3", "AU", ...; "Built-in" for internal nodes
    juce::String category; // the chip it files under
    bool builtIn{false};
    bool instrument{false}; // a VSTi (#166): listed under Instruments, not Effects
    bool blocked{false};    // the user blocked it (#166): listed only under Blocked, never added
};

struct Group
{
    juce::String title;
    std::vector<Entry> entries;
};

// Which section heading is pinned to the top of a scrolled list, and how far
// the next heading has pushed it up (#143).
struct StickyHeading
{
    int row{-1};   // the heading row to pin; -1 pins nothing
    int offset{0}; // 0 at rest, negative while the next heading pushes it off
};

// `headers[i]` is true when row i is a section heading; `viewY` is the
// viewport's scroll position in pixels. Nothing is pinned for an empty list or
// a scroll position above the first heading -- a search that matched nothing
// has no sections at all.
//
// The push matters: without it the pinned title would swap abruptly as each
// section arrived. Once the next heading is within one row of the top it
// carries the current one up with it, so the list reads as continuous.
inline StickyHeading stickyHeadingFor(const std::vector<bool>& headers, int viewY, int rowHeight)
{
    if (rowHeight <= 0 || headers.empty() || viewY < 0)
        return {};

    StickyHeading result;
    const int first = std::min(viewY / rowHeight, static_cast<int>(headers.size()) - 1);

    for (int i = first; i >= 0; --i)
    {
        if (headers[static_cast<size_t>(i)])
        {
            result.row = i;
            break;
        }
    }

    if (result.row < 0)
        return {};

    for (size_t i = static_cast<size_t>(result.row) + 1; i < headers.size(); ++i)
    {
        if (!headers[i])
            continue;
        if (const int top = static_cast<int>(i) * rowHeight - viewY; top < rowHeight)
            result.offset = top - rowHeight;
        break;
    }

    return result;
}

inline constexpr int kMaxRecents = 8;
inline const juce::String kAllChip{"All"};
inline const juce::String kBuiltInChip{"Built-in"};

// A chip from PluginDescription::category, which VST3 writes as
// "Fx|Reverb": the first part that isn't "Fx", or "Other".
inline juce::String chipForCategory(const juce::String& category)
{
    for (const auto& part : juce::StringArray::fromTokens(category, "|", ""))
    {
        const auto name = part.trim();
        if (name.isNotEmpty() && !name.equalsIgnoreCase("Fx"))
            return name;
    }
    return "Other";
}

// The chips to offer: All, Built-in, then the plugins' categories A to Z.
inline juce::StringArray chipsFor(const std::vector<Entry>& entries)
{
    juce::StringArray categories;
    for (const auto& e : entries)
        if (!e.builtIn)
            categories.addIfNotAlreadyThere(e.category);
    categories.sortNatural();

    juce::StringArray chips{kAllChip, kBuiltInChip};
    chips.addArray(categories);
    return chips;
}

// The filter to show after the offered set changes: the one in use if it is
// still there, otherwise All (VR-U4).
//
// A scan finishing is the common case, and it rebuilds the filter bar under
// someone who is in the middle of reading a filtered list. Keeping their
// choice is the whole of "no filter state is lost".
inline juce::String keepOrResetChip(const juce::StringArray& chips, const juce::String& current)
{
    return chips.contains(current) ? current : kAllChip;
}

// A search matches the name or the vendor, case-insensitively; a chip other
// than All keeps only its category.
inline bool matches(const Entry& e, const juce::String& query, const juce::String& chip)
{
    if (chip.isNotEmpty() && chip != kAllChip && e.category != chip)
        return false;
    const auto q = query.trim();
    return q.isEmpty() || e.name.containsIgnoreCase(q) || e.vendor.containsIgnoreCase(q);
}

// Built-in, Recently used (in `recents` order), Effects and Instruments (A to
// Z, #166), then Blocked (A to Z), each filtered by the search and the chip.
// Empty groups are left out; a recent entry also stays in its own group. A
// blocked plugin appears only under Blocked, so it can be found to unblock but
// not added.
inline std::vector<Group> groupsFor(const std::vector<Entry>& entries,
                                    const juce::StringArray& recents,
                                    const juce::String& query,
                                    const juce::String& chip)
{
    Group builtIn{"Built-in", {}};
    Group recent{"Recently used", {}};
    Group effects{"Effects", {}};
    Group instruments{"Instruments", {}};
    Group blocked{"Blocked", {}};

    for (const auto& e : entries)
    {
        if (!matches(e, query, chip))
            continue;
        if (e.blocked)
            blocked.entries.push_back(e);
        else if (e.builtIn)
            builtIn.entries.push_back(e);
        else
            (e.instrument ? instruments : effects).entries.push_back(e);
    }

    for (const auto& id : recents)
    {
        const auto it = std::find_if(entries.begin(), entries.end(), [&id](const Entry& e) { return e.id == id; });
        if (it != entries.end() && !it->blocked && matches(*it, query, chip))
            recent.entries.push_back(*it);
    }

    for (auto* group : {&effects, &instruments, &blocked})
        std::sort(group->entries.begin(),
                  group->entries.end(),
                  [](const Entry& a, const Entry& b) { return a.name.compareNatural(b.name) < 0; });

    std::vector<Group> groups;
    for (auto* group : {&builtIn, &recent, &effects, &instruments, &blocked})
        if (!group->entries.empty())
            groups.push_back(std::move(*group));
    return groups;
}

// The format every entry in a group shares, or empty when they differ (VR-U4).
//
// A caption that repeats on every row of a section is decoration: "VST3" eight
// times under ALL EFFECTS tells you nothing you could not read off one line.
// Where a section is mixed, though, the caption is the only thing separating a
// built-in from a plugin of the same name, so it stays on the rows.
inline juce::String sharedFormat(const Group& group)
{
    if (group.entries.empty())
        return {};

    const auto& first = group.entries.front().format;
    for (const auto& e : group.entries)
        if (e.format != first)
            return {};
    return first;
}

// The Add Plugin menu (UI chrome U3): the effects A to Z, then the built-ins
// in their own order.
struct AddPluginSections
{
    std::vector<Entry> effects;
    std::vector<Entry> instruments; // #166
    std::vector<Entry> builtIn;
};

// Blocked plugins are left out: the menu only adds, and a blocked plugin can't
// be added.
inline AddPluginSections addPluginSections(const std::vector<Entry>& entries)
{
    AddPluginSections sections;
    for (const auto& e : entries)
    {
        if (e.blocked)
            continue;
        if (e.builtIn)
            sections.builtIn.push_back(e);
        else
            (e.instrument ? sections.instruments : sections.effects).push_back(e);
    }
    for (auto* list : {&sections.effects, &sections.instruments})
        std::sort(list->begin(),
                  list->end(),
                  [](const Entry& a, const Entry& b) { return a.name.compareNatural(b.name) < 0; });
    return sections;
}

// The tag on the right of an Add Plugin item: the plugin's format ("VST3",
// "AU" for an AudioUnit), or "INT" for a built-in.
inline juce::String formatTag(const Entry& e)
{
    if (e.builtIn)
        return "INT";
    if (e.format == "AudioUnit")
        return "AU";
    return e.format;
}

// The recents after using `id`: it moves to the front, with no duplicates and
// at most kMaxRecents.
inline juce::StringArray pushRecent(juce::StringArray recents, const juce::String& id)
{
    recents.removeString(id);
    recents.insert(0, id);
    while (recents.size() > kMaxRecents)
        recents.remove(recents.size() - 1);
    return recents;
}

} // namespace pedalboard3::ui::browser

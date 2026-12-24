#pragma once

#include "DiskThread.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>
#include <optional>

namespace pedalboard3::engine
{

// A built-in (non-plugin) node type the host can instantiate, as a
// {serialization typeId, display name} pair. `typeId` is the stable token
// written to .pdl (<NODE type="...">) and matched at restore; `displayName` is
// the Add-menu label.
struct InternalNodeType
{
    juce::String typeId;
    juce::String displayName;
};

// Thin facade over juce::AudioPluginFormatManager + KnownPluginList.
//   - Registers the default plugin formats on construction: VST3, plus AU on
//     macOS and LV2 on macOS and Linux.
//   - Owns a KnownPluginList with reader/writer synchronisation so the
//     UI thread and worker thread can read + mutate it safely.
//   - Exposes single-instance creation and the built-in processors.
//
// It does NOT scan. Scanning is engine::PluginScanner's, which runs each
// plugin in its own process so a crashing plugin can't take the host down.
// A second, in-process scan API lived here until #97: no production code had
// ever called it, and its own tests had to skip themselves on any machine
// with plugins installed, because loading a real plugin in-process is exactly
// the thing that kills the process. Two scan paths, only one of them safe,
// was a trap for the next caller.
//
// Not RT-safe; message-thread only. The audio thread never touches this
// object directly — it calls into live plugin instances that PluginHost
// returned.
class PluginHost
{
public:
    PluginHost();
    ~PluginHost();

    // Replace the entire known list (and blacklist) from a previously-saved
    // XmlElement produced by createKnownListXml(). Used by App at startup
    // so a fresh launch doesn't have to rescan. Acquires the write lock for
    // the swap. Safe to call before any scan; safe to call repeatedly.
    void loadKnownList(const juce::XmlElement& xml);

    // Snapshot the known list (including the JUCE plugin blacklist) as
    // XML, suitable for storing via session::Preferences. Returns nullptr
    // if JUCE produces an empty list.
    std::unique_ptr<juce::XmlElement> createKnownListXml() const;

    // Snapshot copy of the known plugin list. Returned by value so callers
    // can iterate safely while a concurrent scan adds to the live list.
    juce::Array<juce::PluginDescription> getKnownPlugins() const;

    // The plugins a user can add: every scanned plugin, effects and instruments
    // alike (#166), less the ones they have blocked. Instruments were left out
    // until #166, when hosting them was out of scope and the ones that crash on
    // construction had no other defence; the crash guard, the out-of-process
    // scanner, the known-problem list and user blocking now cover that.
    juce::Array<juce::PluginDescription> getAddablePlugins() const;

    // Plugins the user blocked (#166): kept out of the browser and the Add
    // Plugin menu, and turned into a placeholder rather than loaded when a
    // board uses one. Keyed by PluginDescription::createIdentifierString, so
    // blocking one plugin in a bundle that holds several blocks only that one.
    // Not persisted here: App loads the set from Preferences, and whoever
    // changes it saves it back. Message-thread only.
    void setUserBlocked(const juce::StringArray& identifiers);
    juce::StringArray getUserBlocked() const;
    void setBlockedByUser(const juce::PluginDescription& desc, bool blocked);
    bool isBlockedByUser(const juce::PluginDescription& desc) const;

    // The scanned plugins the user has blocked, for the browser's Blocked list.
    juce::Array<juce::PluginDescription> getBlockedPlugins() const;

    // True if `desc` is safe to construct into a live chain. False for
    // descriptors whose file is blacklisted (known crash-on-construct, e.g.
    // Current.vst3, or a scan that crashed) and for plugins the user blocked.
    // Used by
    bool isDescriptorSafeForChain(const juce::PluginDescription& desc) const;

    // Find a board's plugin in the scanned list (M5 U3, plan KD3): by format and
    // ID (the unique id, or the older one), else by name and vendor. `fileHint`, a
    // path from an older board, only picks between equal matches; it's never
    // opened. Returns the scanned description (whose path createInstance uses), or
    // nullopt when the plugin isn't in the list. Message-thread only.
    std::optional<juce::PluginDescription> resolve(const juce::PluginDescription& saved,
                                                   const juce::String& fileHint = {}) const;

    // Create a single plugin instance. Returns nullptr and fills `errorOut`
    // on any failure (plugin missing, format unregistered, plugin ctor
    // threw, etc.). Caller takes ownership; the patch builder
    // (session::buildPreparedGraph) wraps it in a BypassableInstance.
    std::unique_ptr<juce::AudioPluginInstance> createInstance(const juce::PluginDescription& desc,
                                                              double sampleRate,
                                                              int blockSize,
                                                              juce::String& errorOut);

    // The built-in node types this host can instantiate (Level, VU, ...). Drives
    // the Add ▸ Internal menu and the restore-time "is this internal type
    // recognised?" filter that drops unknown types instead of aborting a load.
    juce::Array<InternalNodeType> getInternalNodeTypes() const;

    // Construct a built-in processor by its typeId (e.g. "LevelProcessor"). The
    // internal analogue of createInstance: returns nullptr + fills `errorOut`
    // for an unknown type (that nullptr IS the safety check — unknown types must
    // be filtered out before this is reached). Caller takes ownership and wraps
    // it in a BypassableInstance exactly like a plugin instance. The instance is
    // configured for `sampleRate`/`blockSize` but prepareToPlay is left to the
    // graph build / add-worker, matching createInstance.
    std::unique_ptr<juce::AudioProcessor> createInternalInstance(const juce::String& type,
                                                                 double sampleRate,
                                                                 int blockSize,
                                                                 juce::String& errorOut);

    // Escape hatch for code that needs the raw JUCE format manager (JUCE's
    // own PluginListComponent, in the Plugin List dialog).
    juce::AudioPluginFormatManager& getFormatManager() noexcept { return formats_; }

    // Mutable reference to the underlying KnownPluginList. Intended for
    // JUCE's built-in PluginListComponent, which mutates the list as the
    // user adds/removes plugins through the UI. Message-thread-only —
    // the ReadWriteLock used by getKnownPlugins / loadKnownList is NOT
    // held for UI edits.
    juce::KnownPluginList& getKnownPluginList() noexcept { return knownList_; }

    // Path to the "dead man's pedal" file JUCE uses to remember which
    // plugin binary is mid-scan if the scanner crashes. Lives under
    // UserDataDir/crashed_plugins.xml; parent directory is created
    // lazily on first access. Caller is responsible for passing this to
    // PluginDirectoryScanner / PluginListComponent.
    juce::File getCrashedPluginsFile() const;

    // The folder the crash list and the scan-in-flight marker live in: the
    // settings file's (M5 U7, plan KD8), which App sets. Until it's set,
    // "Pedalboard 3" in the user's application data folder.
    void setUserDataFolder(juce::File folder);

    // The crash list, read strictly (M5 U7, plan KD8): every line must name a
    // plugin (an absolute path, or a "Format:identifier" such as an Audio
    // Unit's), or none of it is used. `error` says why a list was refused;
    // empty when it was fine or absent.
    struct CrashList
    {
        juce::StringArray paths;
        juce::String error;
    };
    CrashList readCrashList() const;

    // Where the out-of-process scanner keeps its scan-in-flight marker (M5 U6,
    // plan KD8): beside the crash list.
    juce::File getScanInFlightFile() const;

    // Walk the default VST3 search paths, find every bundle whose
    // basename matches an entry in engine/KnownProblemPlugins.h, and
    // pre-add it to KnownPluginList's blacklist. Plugins on that list
    // are known to crash the host during scan / construction /
    // destruction (e.g. Minimal Audio Current's pure-virtual license
    // refresh, Kontakt's async analytics deinit) — once a crash fires
    // we can't recover, so the only protection is to never open them.
    //
    // Once per path (#166): `alreadyApplied` is the paths an earlier launch
    // blocked, and those are left alone even when they are no longer on the
    // blacklist, because the user took them off it in the Plugin List dialog
    // and that choice has to stick. Returns the paths blocked this time, for
    // the caller to add to `alreadyApplied` and persist.
    //
    // NOT replaced by the out-of-process PluginScanner (master plan
    // §4.2.A, shipped v3.0): this is the launch-time, pre-construction,
    // path-based floor for plugins that crash before any descriptor
    // exists (which neither scanner can observe). It stays. See
    // engine/KnownProblemPlugins.h for the full rationale.
    juce::StringArray applyKnownProblemBlacklist(const juce::StringArray& alreadyApplied = {});

    // The same, for a given list of plugin paths instead of the default search
    // folders: the part with the decisions in it, which tests can reach.
    juce::StringArray applyKnownProblemBlacklistTo(const juce::StringArray& candidatePaths,
                                                   const juce::StringArray& alreadyApplied);

private:
    DiskThread diskThread_; // first, so it outlives nothing that uses it: processors go with Session
    juce::AudioPluginFormatManager formats_;
    juce::KnownPluginList knownList_;
    mutable juce::ReadWriteLock listLock_;
    juce::File userDataFolder_; // see setUserDataFolder

    // createIdentifierString of each plugin the user blocked; see setUserBlocked.
    juce::StringArray userBlocked_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginHost)
};

} // namespace pedalboard3::engine

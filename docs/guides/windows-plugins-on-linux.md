# Windows plugins on Linux, with yabridge

Pedalboard 3 on Linux hosts VST3 plugins. Most guitar and studio plugins exist only for Windows, and [yabridge](https://github.com/robbert-vdh/yabridge) is what lets a Linux host use them. It runs each plugin in Wine and puts a small Linux VST3 in front of it, so Pedalboard 3 scans and loads it like any other plugin.

Pedalboard 3 needs no setting for this. Once yabridge has made its VST3s in `~/.vst3/yabridge`, a rescan picks them up.

## What you need

- **Wine.** yabridge recommends Wine Staging. On Fedora, `sudo dnf install wine` is enough to start. Other distributions are covered in yabridge's README.
- **yabridge and yabridgectl.** Unpack the latest release from yabridge's releases page into `~/.local/share/yabridge` and add that folder to your `PATH`. Some distributions package it too, for example the Copr repository on Fedora or the AUR on Arch.

## Steps

1. **Install the plugins with Wine.** Run each Windows installer with Wine, for example `wine ~/Downloads/plugin-setup.exe`, and accept the default folders. VST3s land in `C:\Program Files\Common Files\VST3` inside the Wine prefix, which is `~/.wine` unless you set `WINEPREFIX`.

2. **Tell yabridgectl where they are**, once:

   ```bash
   yabridgectl add "$HOME/.wine/drive_c/Program Files/Common Files/VST3"
   ```

   With a different prefix, use its path instead of `~/.wine`.

3. **Make the bridges:**

   ```bash
   yabridgectl sync
   ```

   This creates one Linux VST3 per Windows plugin in `~/.vst3/yabridge`. `yabridgectl status` lists what it found and anything it couldn't bridge.

4. **Scan in Pedalboard 3.** Open **Plugins**, then **Rescan Plugins**. Each plugin is loaded in a separate helper to read its details, so a scan of many bridged plugins takes a while, and every rescan loads them all again. Effects appear under **Effects**, synths under **Instruments**.

After you install, update or remove a plugin, run `yabridgectl sync` again and rescan.

## Only VST3

Pedalboard 3 doesn't host VST2 or CLAP yet. yabridge bridges those too, into `~/.vst/yabridge` and `~/.clap/yabridge`, but Pedalboard 3 won't see them. Install the VST3 version of each plugin. A Pedalboard 2 board that used VST2 plugins opens with them missing; swap in the VST3 versions.

## Using your own Wine build

yabridge starts each plugin with the Wine named by the `WINELOADER` environment variable, or with the `wine` on your `PATH` when that isn't set. To run plugins with a particular Wine, for example a patched build that fixes a plugin's editor (see [Building a patched Wine](#building-a-patched-wine)), set `WINELOADER` before starting Pedalboard 3. Its scanner inherits it, so scans use the same Wine.

A small launcher keeps that in one place. Save it as `~/.local/bin/pedalboard3` and make it executable:

```sh
#!/bin/sh
# Plugins run with this Wine.
export WINELOADER=/path/to/your/wine/bin/wine
exec "$HOME/Applications/Pedalboard3-<version>-linux-x64/Pedalboard 3" "$@"
```

`install.sh` points the app-menu entry at the app itself. To start from the menu with your launcher, change the `Exec=` line in `~/.local/share/applications/pedalboard3.desktop` to the launcher's path. Do it again after running `install.sh`.

Run the prefix only with the Wine version that created it. Wine updates a prefix to whatever version opens it, and moving it back and forth between versions can break plugins.

## Building a patched Wine

Stock Wine runs most plugins, but a few need fixes that aren't in a Wine release yet. Pedalboard 3 is tested on Linux with Wine plus Yagafgaf's [wine-yabridge-patches](https://github.com/Yagafgaf/wine-yabridge-patches), which fix:

- the Direct2D crash that kills Serum 2 when you move WT Pos ([Wine bug 60115](https://bugs.winehq.org/show_bug.cgi?id=60115));
- slow editor opening and text drawing (Direct2D, DirectWrite, WIC);
- editors that stay black (OpenGL), never repaint (DXGI frame pacing) or show a stale image;
- a drag-and-drop leak in u-he VST3s.

To build it:

1. **Match your Wine version.** `wine --version` shows the Wine that made your prefix. Build that same version, so the prefix isn't upgraded and downgraded as you switch.
2. **Get the source** from `https://dl.winehq.org/wine/source/<major>.x/wine-<version>.tar.xz`. Check it against the `.sign` file next to it.
3. **Apply the patches** from the wine-yabridge-patches repository, in order, with `patch -p1` in the source folder. Leave out its debug-statistics patch, which isn't a fix. The patches were written for Wine 11.20. On a newer Wine, `patch -p1 --fuzz=3` usually applies them, but read every hunk it reports as fuzzed.
4. **Install Wine's build dependencies.** On Fedora, `sudo dnf builddep wine` followed by `sudo dnf install mingw64-gcc mingw32-gcc`.
5. **Configure and build** in a separate folder:

   ```bash
   mkdir build && cd build
   ../wine-<version>/configure --prefix=/ --enable-archs=x86_64,i386 --disable-tests
   make -j"$(nproc)"
   make install DESTDIR="$HOME/.local/opt/wine-patched"
   ```

   `--enable-archs=x86_64,i386` is the new WoW64 mode: 32-bit Windows code runs without any 32-bit Linux libraries. The result is relocatable, because Wine finds its libraries relative to `bin/wine`.
6. **Point yabridge at it** with `WINELOADER="$HOME/.local/opt/wine-patched/bin/wine"`, set in the launcher above. Run plugin installers with the same Wine, for example `WINEPREFIX=~/.wine ~/.local/opt/wine-patched/bin/wine setup.exe`, never with the distribution's `wine`.

The build can take half an hour or more.

## NVIDIA and native plugins

On an NVIDIA card, some native Linux plugins crash when they open their editor, because they ask for a graphics display without saying which kind. Setting `EGL_PLATFORM=x11` before starting Pedalboard 3, for example in the launcher above, avoids it. Bridged Windows plugins aren't affected.

## When something goes wrong

- **A plugin is missing after a rescan.** Check `yabridgectl status`: it should list the plugin as synced. Then check that its `.vst3` is in `~/.vst3/yabridge`.
- **A plugin crashed the scan.** Pedalboard 3 puts it on the scan's blacklist and carries on, and the scan summary says so. A few plugins known to crash a scan are skipped from the start.
- **A plugin works but you don't want it in the list.** Right-click it in the plugin browser and choose **Block**. Blocked plugins move to their own section, where you can unblock them.
- **A plugin crashes while playing.** It turns into a placeholder and the rest of the board keeps playing. To see why, start Pedalboard 3 from a terminal with `YABRIDGE_DEBUG_LEVEL=1` and read yabridge's messages.
- **The editor is blank or slow.** Usually this is Wine, not Pedalboard 3. Try a newer Wine Staging, or check whether the plugin has a known issue in yabridge's README.

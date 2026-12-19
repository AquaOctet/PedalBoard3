# Pedalboard 3 icon set

Colours: indigo `#1C1A30`/`#2F2B4F`, off-white `#F4F1FA`, amber gradient `#FFD36A` → `#F28A1A`.

| Where | File |
|---|---|
| macOS Dock / Finder | `macos/AppIcon.icns` (or build it from `macos/AppIcon.iconset` with `iconutil -c icns AppIcon.iconset` on a Mac, which is the most complete) |
| macOS menu bar status item | `macos/menubar/TrayIconTemplate.png` + `@2x` / `@3x`. These are template images: black and transparent only, so macOS tints them for light and dark menu bars. Mark them as templates (`NSImage.isTemplate = true`). |
| Windows taskbar / exe / shortcuts | `windows/Pedalboard3.ico` (16–256 px, including 30/36/42 px for 125/150/175% scaling; use this file directly rather than letting JUCE generate one, or the hand-tuned sizes are lost) |
| Windows window title bar (small top-left icon) | `windows/tray-white.ico` on a dark or accent-coloured title bar, `windows/tray-black.ico` on a light one. Set it as the window's small icon only (WM_SETICON / ICON_SMALL) so the taskbar keeps the colour icon. |
| Windows notification area (tray) | `windows/tray.ico` (full colour). Single-colour alternatives: `windows/tray-white.ico` for a dark taskbar, `windows/tray-black.ico` for a light taskbar. Pick by reading the Windows theme (`SystemUsesLightTheme` in `HKCU\\Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize`). |
| Linux app icon | `linux/hicolor/**` → copy to `/usr/share/icons/hicolor/` (or `~/.local/share/icons/hicolor/`) and use `Icon=pedalboard3` in the `.desktop` file |
| Linux tray (KDE, GNOME with AppIndicator, XFCE, etc.) | `linux/tray/pedalboard3-tray-{16,22,24,32,48}.png` (full colour). Single-colour alternatives in `linux/tray/mono/`: `-white-` for dark panels, `-black-` for light panels, and `linux/hicolor/symbolic/apps/pedalboard3-symbolic.svg`, which GNOME/KDE recolour to match the panel automatically. |
| JUCE `ICON_BIG` / `ICON_SMALL` | `juce/icon-big.png`, `juce/icon-small.png` |
| Masters | `master/*.svg` (Mac tile with margin, full-bleed square, one-colour glyph) |

**JUCE note:** JUCE builds every platform's icon from `ICON_BIG`. Mac icons need the
transparent margin around the tile; Windows and Linux look better full-bleed. To get both,
choose the image per platform in CMake, e.g.
`if(APPLE) set(PB3_ICON master/pedalboard3-mac-1024.png) else() set(PB3_ICON juce/icon-big.png) endif()`.

Sizes up to 32 px (app, tray and menu bar) are hand-drawn pixel art and 40–64 px are simplified
drawings, not downscales of the big icon. `windows/_layers/` holds the PNG layers that make up the `.ico` files.

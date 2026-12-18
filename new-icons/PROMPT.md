I've added a new app icon set in `new-icons/`. `new-icons/README.md` says what each file is for. Please switch app-v3 over to it.

Context:
- app-v3/src/CMakeLists.txt currently passes a single `ICON_BIG "${CMAKE_SOURCE_DIR}/icon.png"` to juce_add_gui_app and leaves out ICON_SMALL, so JUCE downscales one 3000px image for every platform.
- The new set has hand-drawn pixel art for small sizes (16–32 px) and different artwork per platform: macOS needs the version with Apple's transparent margin, while Windows and Linux use the full-bleed square.
- The main window uses the native title bar (MainWindow.cpp: setUsingNativeTitleBar(true)).

What I want:

1. Move the icon files into a sensible place in the repo (e.g. app-v3/resources/icons/), keeping the macos/, windows/, linux/, juce/ and master/ structure. Don't commit new-icons/previews/ or this PROMPT.md.

2. App icon, per platform:
   - Windows: use the prebuilt windows/Pedalboard3.ico as the exe / taskbar icon. It has hand-tuned sizes, including 30/36/42 px for 125/150/175% scaling, and these get lost if JUCE generates its own .ico from a PNG. Wire it in however fits best (a .rc resource, or overriding the icon JUCE generates); tell me what you chose.
   - macOS: use the prebuilt macos/AppIcon.icns. If it's easier, rebuild it on the Mac with `iconutil -c icns macos/AppIcon.iconset`, which is more complete than the one in the folder. Otherwise use ICON_BIG = master/pedalboard3-mac-1024.png.
   - Linux: ICON_BIG = juce/icon-big.png and ICON_SMALL = juce/icon-small.png for the embedded window icon.
   - Keep ICON_BIG/ICON_SMALL set sensibly on every platform (Windows/Linux: juce/icon-big.png + juce/icon-small.png; macOS: master/pedalboard3-mac-1024.png) so nothing JUCE generates falls back to the old art.

3. Linux packaging: if we have (or should have) install rules or a .desktop file, install linux/hicolor/** into share/icons/hicolor and use Icon=pedalboard3. If there's no packaging yet, just tell me what's needed.

4. Remove or replace the old app-v3/icon.png and update the comment above juce_add_gui_app so it describes the new setup.

5. Title-bar icon (Windows only): the small icon in the top-left corner of the main window's title bar should be the single-colour version, while the taskbar and Alt+Tab keep the colour app icon.
   - Use windows/tray-white.ico when the title bar is dark or uses the accent colour, and windows/tray-black.ico when it's light. Decide from AppsUseLightTheme (HKCU\Software\Microsoft\Windows\CurrentVersion\Themes\Personalize) and ColorPrevalence (HKCU\Software\Microsoft\Windows\DWM), and update it if the theme changes while the app is open (WM_SETTINGCHANGE).
   - Don't use juce::DocumentWindow::setIcon / ComponentPeer::setIcon for this: on Windows it replaces ICON_BIG too, which changes the taskbar icon. Instead, once the window is on the desktop, send WM_SETICON with ICON_SMALL only to the peer's HWND (getPeer()->getNativeHandle()). Load the icon with LoadIconWithScaleDown at GetSystemMetricsForDpi(SM_CXSMICON, dpi) so it stays crisp at 125/150/200%, and re-apply it on DPI change (WM_DPICHANGED).
   - Embed the two .ico files as Windows resources (or via BinaryData), whichever fits the build best.
   - macOS shows no title-bar icon, and Linux window managers share the window icon with the taskbar, so leave those platforms on the colour icon.

6. Tray / menu-bar icons: app-v3 has no tray icon yet, so don't build that feature now. Keep the files (windows/tray*.ico, linux/tray/**, linux/hicolor/symbolic/**, macos/menubar/TrayIconTemplate*.png) with the rest, and make sure the README says where they go. The macOS ones are template images and need to be marked as templates (isTemplate) when they're used.

7. Build app-v3 and check on this machine that the new icon shows up for the exe / app bundle, the taskbar or Dock, and the title bar. On Windows, Explorer caches icons: if the old one still shows, unpin and re-pin the app or restart Explorer before deciding something's wrong.

Follow AGENTS.md and the normal shipping process (ship-mr); don't merge.

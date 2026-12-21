#!/bin/sh
# Pedalboard 3 for Linux: add it to your desktop's app menu, with its icon (#162).
#
# Run it from the unpacked folder, wherever you keep it:   ./install.sh
# It writes only under your home folder, so no sudo:
#   ~/.local/share/applications/pedalboard3.desktop   the menu entry, pointing at this folder
#   ~/.local/share/icons/hicolor/*/apps/pedalboard3.*  the icons
# Moved the folder? Run it again. To take it back out:   ./install.sh --uninstall
set -eu
here=$(cd "$(dirname "$0")" && pwd)
data="${XDG_DATA_HOME:-$HOME/.local/share}"
apps="$data/applications"
icons="$data/icons/hicolor"

refresh() {
    command -v update-desktop-database >/dev/null 2>&1 && update-desktop-database "$apps" >/dev/null 2>&1 || true
    command -v gtk-update-icon-cache >/dev/null 2>&1 && [ -f "$icons/index.theme" ] && gtk-update-icon-cache -q "$icons" || true
    command -v kbuildsycoca6 >/dev/null 2>&1 && kbuildsycoca6 >/dev/null 2>&1 || true
}

if [ "${1:-}" = "--uninstall" ]; then
    rm -f "$apps/pedalboard3.desktop"
    for f in "$here"/icons/hicolor/*/apps/pedalboard3*; do
        rel=${f#"$here/icons/hicolor/"}
        rm -f "$icons/$rel"
    done
    refresh
    echo "Removed Pedalboard 3 from the app menu. This folder and your boards and settings are untouched."
    exit 0
fi

[ -x "$here/Pedalboard 3" ] || { echo "Run this from the unpacked Pedalboard 3 folder." >&2; exit 1; }

for f in "$here"/icons/hicolor/*/apps/pedalboard3*; do
    rel=${f#"$here/icons/hicolor/"}
    mkdir -p "$icons/$(dirname "$rel")"
    cp "$f" "$icons/$rel"
done

mkdir -p "$apps"
# Exec needs this folder's absolute path. The name has a space in it, so it is
# quoted, with " ` $ and \ escaped inside the quotes, as the Desktop Entry spec
# asks; a backslash is then doubled again because the value is a string.
exe=$(printf '%s' "$here/Pedalboard 3" | sed -e 's/[\\"`$]/\\&/g' -e 's/\\/\\\\/g')
{
    grep -v '^Exec=' "$here/pedalboard3.desktop"
    printf 'Exec="%s"\n' "$exe"
} > "$apps/pedalboard3.desktop"
refresh
echo "Pedalboard 3 is in your app menu, starting $here/Pedalboard 3."

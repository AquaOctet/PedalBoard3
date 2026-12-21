#!/bin/sh
# Pedalboard 3 for Linux: add it to your desktop's app menu, with its icon (#162),
# and create "Pedalboard OUT", an input other apps can record the board from (#163).
#
# Run it from the unpacked folder, wherever you keep it:   ./install.sh
# It writes only under your home folder, so no sudo:
#   ~/.local/share/applications/pedalboard3.desktop   the menu entry, pointing at this folder
#   ~/.local/share/icons/hicolor/*/apps/pedalboard3.*  the icons
#   ~/.config/pipewire/pipewire.conf.d/90-pedalboard-out.conf
#                                                      "Pedalboard OUT", on PipeWire systems
# Moved the folder? Run it again. To take it back out:   ./install.sh --uninstall
set -eu
here=$(cd "$(dirname "$0")" && pwd)
data="${XDG_DATA_HOME:-$HOME/.local/share}"
apps="$data/applications"
icons="$data/icons/hicolor"
pwconf="${XDG_CONFIG_HOME:-$HOME/.config}/pipewire/pipewire.conf.d"
micconf=90-pedalboard-out.conf

refresh() {
    command -v update-desktop-database >/dev/null 2>&1 && update-desktop-database "$apps" >/dev/null 2>&1 || true
    command -v gtk-update-icon-cache >/dev/null 2>&1 && [ -f "$icons/index.theme" ] && gtk-update-icon-cache -q "$icons" || true
    command -v kbuildsycoca6 >/dev/null 2>&1 && kbuildsycoca6 >/dev/null 2>&1 || true
}

# "Pedalboard OUT" lives as long as PipeWire's own process. The config file
# brings it back on every start; these make or remove it now, so nobody has to
# log out or restart their audio for it.
mic_node_id() {
    pw-cli ls Node 2>/dev/null | awk '/^[[:space:]]*id [0-9]+/ { id = $2; sub(",", "", id) }
        /node.name = "pedalboard_out"/ { print id; exit }'
}

mic_create() {
    command -v pw-cli >/dev/null 2>&1 || return 0
    [ -n "$(mic_node_id)" ] && return 0
    pw-cli create-node adapter '{ factory.name=support.null-audio-sink node.name=pedalboard_out
        node.description="Pedalboard OUT" media.class=Audio/Source/Virtual audio.position=[FL FR]
        monitor.channel-volumes=true monitor.passthrough=true object.linger=true }' >/dev/null 2>&1 || true
}

mic_remove() {
    command -v pw-cli >/dev/null 2>&1 || return 0
    id=$(mic_node_id)
    [ -n "$id" ] && pw-cli destroy "$id" >/dev/null 2>&1 || true
}

if [ "${1:-}" = "--uninstall" ]; then
    rm -f "$apps/pedalboard3.desktop"
    rm -f "$pwconf/$micconf"
    mic_remove
    for f in "$here"/icons/hicolor/*/apps/pedalboard3*; do
        rel=${f#"$here/icons/hicolor/"}
        rm -f "$icons/$rel"
    done
    refresh
    echo "Removed Pedalboard 3 from the app menu, and the Pedalboard OUT input."
    echo "This folder and your boards and settings are untouched."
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

# Only where PipeWire is the sound server: on bare JACK or PulseAudio this
# file would do nothing, so it is not written.
mic=""
if command -v pipewire >/dev/null 2>&1; then
    mkdir -p "$pwconf"
    cp "$here/$micconf" "$pwconf/$micconf"
    mic_create
    mic=yes
fi

echo "Pedalboard 3 is in your app menu, starting $here/Pedalboard 3."
if [ -n "$mic" ]; then
    echo "Other apps can now pick \"Pedalboard OUT\" as their microphone. It carries the board"
    echo "while Pedalboard 3 uses the JACK driver (Settings > Audio Devices)."
fi

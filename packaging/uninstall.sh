#!/bin/sh
# Removes Frametanium Plus, its Steam entry and its Update All shortcut. Your app list and settings stay in ~/.config/frametanium-plus.
here=$(dirname "$(readlink -f "$0")")
case "$here" in *frametanium-plus-dev/app) dev="--dev" ;; *) dev="" ;; esac
"$here/run.sh" --remove-steam-entries $dev || true
"$here/run.sh" --remove-background || true
name=frametanium-plus; [ -n "$dev" ] && name=frametanium-plus-dev
[ "$(readlink "$HOME/.local/bin/$name")" = "$here/run.sh" ] && rm -f "$HOME/.local/bin/$name"
if [ "$(readlink "$HOME/.local/bin/$name-update-all")" = "$here/update-all.sh" ]; then
    rm -f "$HOME/.local/bin/$name-update-all" "$HOME/.local/share/applications/$name-update-all.desktop"
fi
rm -rf "$here"
echo "Frametanium Plus removed."

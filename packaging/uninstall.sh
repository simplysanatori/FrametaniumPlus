#!/bin/sh
# Removes Frametanium Plus and its Steam entries. Your app list and settings stay in ~/.config/frametanium-plus.
here=$(dirname "$(readlink -f "$0")")
case "$here" in *frametanium-plus-dev/app) dev="--dev" ;; *) dev="" ;; esac
"$here/run.sh" --remove-steam-entries $dev || true
"$here/run.sh" --remove-background || true
name=frametanium-plus; [ -n "$dev" ] && name=frametanium-plus-dev
[ "$(readlink "$HOME/.local/bin/$name")" = "$here/run.sh" ] && rm -f "$HOME/.local/bin/$name"
rm -rf "$here"
echo "Frametanium Plus removed."

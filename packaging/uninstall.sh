#!/bin/sh
# Removes Frametanium Plus and its Steam entries. Your app list and settings stay in ~/.config/frametanium-plus.
here=$(dirname "$(readlink -f "$0")")
case "$here" in *frametanium-plus-dev/app) dev="--dev" ;; *) dev="" ;; esac
"$here/run.sh" --remove-steam-entries $dev || true
rm -rf "$here"
echo "Frametanium Plus removed."

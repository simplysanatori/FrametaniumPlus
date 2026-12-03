#!/bin/sh
# Installs Frametanium Plus for this user and adds its two Steam library entries. Run it from the unpacked release.
#   sh install.sh          the normal copy
#   sh install.sh --dev    a separate Dev copy, with "(Dev)" entries and the DEV art
set -e
here=$(dirname "$(readlink -f "$0")")
dev=""; name=frametanium-plus
[ "$1" = "--dev" ] && { dev="--dev"; name=frametanium-plus-dev; }
dest="$HOME/.local/share/$name/app"
mkdir -p "$dest.new"
cp -r "$here/bin/." "$here/art" "$here/VERSION" "$dest.new/"
cp "$here/run.sh" "$here/update-all.sh" "$here/uninstall.sh" "$dest.new/"
chmod +x "$dest.new/frametanium-plus" "$dest.new/run.sh" "$dest.new/update-all.sh" "$dest.new/uninstall.sh"
# Swap in by rename so a running copy keeps going until it's closed.
rm -rf "$dest.old"; [ -d "$dest" ] && mv "$dest" "$dest.old"
mv "$dest.new" "$dest"; rm -rf "$dest.old"
# A command for the terminal: ~/.local/bin/frametanium-plus (or -dev), e.g. frametanium-plus --update-all --yes
mkdir -p "$HOME/.local/bin"
ln -sfn "$dest/run.sh" "$HOME/.local/bin/$name"
# Background updates (Settings, In the background) now run this copy.
"$dest/run.sh" --apply-background || true
if "$dest/run.sh" --steam-entries $dev; then
    echo "Frametanium Plus $(cat "$dest/VERSION") installed. Open it from the Steam library."
else
    echo "Installed in $dest, but the Steam library entries couldn't be made (is Steam running?)." >&2
    echo "Run: $dest/run.sh --steam-entries $dev" >&2
fi

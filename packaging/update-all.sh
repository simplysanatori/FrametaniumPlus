#!/bin/sh
# Update All (launcher shortcut, ~/.local/bin/frametanium-plus-update-all): a small window that installs every
# update and closes itself.
here=$(dirname "$(readlink -f "$0")")
exec "$here/run.sh" --update-all "$@"

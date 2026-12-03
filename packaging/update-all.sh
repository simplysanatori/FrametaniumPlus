#!/bin/sh
# The "Update All" library entry: a small window that installs every update and closes itself.
here=$(dirname "$(readlink -f "$0")")
exec "$here/run.sh" --update-all "$@"

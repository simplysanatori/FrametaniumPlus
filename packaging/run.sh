#!/bin/sh
# Starts Frametanium Plus with the system's own libraries (Steam's runtime paths would load the wrong Qt).
here=$(dirname "$(readlink -f "$0")")
unset LD_LIBRARY_PATH LD_PRELOAD
for v in $(env | sed -n 's/^\(STEAM_RUNTIME[A-Za-z_]*\)=.*/\1/p'); do unset "$v"; done
exec "$here/frametanium-plus" "$@"

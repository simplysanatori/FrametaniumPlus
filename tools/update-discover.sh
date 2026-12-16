#!/bin/bash
# Refreshes catalog/github.json, the GitHub finds Discover starts with. Run it before a release, then read the diff.
#   FTPLUS_GITHUB_TOKEN=<read-only token> tools/update-discover.sh <frametanium-plus binary>
set -euo pipefail
bin=$(realpath "${1:?usage: tools/update-discover.sh <frametanium-plus binary>}")
root=$(cd "$(dirname "$0")/.." && pwd)
[ -n "${FTPLUS_GITHUB_TOKEN:-}" ] || { echo "FTPLUS_GITHUB_TOKEN is not set" >&2; exit 1; }
home=$(mktemp -d)
trap 'rm -rf "$home"' EXIT
# A home of its own, and nothing from the list being replaced.
HOME="$home" FTPLUS_HOME="$home" FTPLUS_NO_SEED=1 FTPLUS_DISCOVER_MOST="${FTPLUS_DISCOVER_MOST:-1500}" "$bin" --discover
found=$(find "$home" -name discover.json | head -1)
[ -n "$found" ] || { echo "nothing was found" >&2; exit 1; }
python3 - "$found" "$root/catalog/github.json" <<'P'
import json, sys
d = json.load(open(sys.argv[1]))
repos = [r for r in d["repos"] if not r.get("gone")]
for r in repos:
    if not r.get("installable"): r.pop("description", None)   # kept only so a fresh install doesn't ask again
with open(sys.argv[2], "w") as f:
    f.write('{"version": 1, "searched": %s, "repos": [\n' % json.dumps(d.get("searched", "")))
    f.write(",\n".join(json.dumps(r, ensure_ascii=False) for r in repos) + "\n]}\n")
print(len(repos), "repos,", sum(1 for r in repos if r.get("installable")), "with a Frame download")
P

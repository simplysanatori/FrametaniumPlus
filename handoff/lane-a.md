# Lane A handoff (core + CLI)

Status: M1 done on the desktop (add → install as installer / library app / AppImage → update → roll back,
`--check`, `--update-all --yes`). Steam, SteamGridDB and the catalog come next in this file.

## What works

- `createCore()` returns the real `ftp::Core` (src/core/core.cpp). main.cpp already prefers it; `--fake` / `FTPLUS_FAKE` still give FakeCore.
- Config `~/.config/frametanium-plus/{apps,settings}.json`, secrets `github-token` / `steamgriddb-key` (mode 600; SGDB falls
  back to `~/.config/steamgriddb/api_key`), state `~/.local/share/frametanium-plus/state.json`. Atomic writes; every write
  re-reads the file under the flock on `.../lock` and changes one entry. `FTPLUS_HOME` replaces `$HOME` for everything.
- GitHub: releases (per_page=20) with an ETag cache in `~/.cache/frametanium-plus/http`, rate-limit headers → `rateLimit`
  signal, 403/429 at 0 stops `checkAll`. Token only to the API base (manual redirects drop it); downloads never send it.
  `FTPLUS_GITHUB_API` points at a fake API (tests); `FTPLUS_GITHUB_TOKEN` overrides the stored token.
- Picker (src/core/picker.cpp): PLAN §9 default pick with scores (tarball/AppImage > zip > bare; framedrop zips lower), ties
  → `PickAsset`. Regex override, prereleases, fallback to older releases, exclude-tags regex, a given tag.
- Versions: ordered compare (release > its pre-releases, numbers by value), git-describe = dev build (compared by its base,
  never in Update All).
- Install: download with % and sha256 vs the GitHub `digest` (mismatch stops; no digest → "not verified" in the log, the
  result message and `AppState.verified=false`). libarchive extract with SECURE_SYMLINKS/NODOTDOT plus our own checks
  (absolute, `..`, link targets, a post-pass resolving every symlink, no device files, no setuid).
  - Installer: `bash install.sh` (or bin/, steam-frame/, or the config's `installerPath`), cleaned env (LD_*, STEAM_RUNTIME*,
    ENABLE_GAMESCOPE_WSI, tokens removed; FRAMETANIUM_PLUS=1, FRAME_UPDATES_SRC), stdin /dev/null, own session, 15 min
    limit kills the group, output in `~/.local/share/frametanium-plus/logs/<id>.log`. `TrustInstaller` once per repo.
  - AppImage/bare program: `~/Applications/<id>/<id>.AppImage` (or the config's existing path), `.old` kept, never run.
  - Library app: `~/Applications/<id>/<version>/`, `current` symlink swapped atomically, generated `run.sh` (quoted,
    refuses `..`), `PickProgram` when several aarch64 ELFs; user files (not in the release manifest) carried over;
    previous version kept (setting), others pruned.
  - Running check (exe, cwd, cmdline incl. Wine paths, comm/exe/arg basenames) before the download → `CloseRunningApp`.
  - Rollback: AppImage swaps `.old`, library app switches `current`, installer reinstalls the previous tag.
- Adoption on every check: VERSION file (last word of line 1) or symlink, library `current`, AppImage sha256 vs digests
  (cached by mtime). `addApp` starts a check, which adopts.
- Import: frame-updates `apps.json` (array) and `installed.json` through `importJson`, our own export format too.
  Globs → anchored regexes, `exclude` → negative lookahead, `skip_tags` → exclude-tags regex, `self`/`custom` → track only
  with the note, `version.file|link` → `versionFile`, `installer` → `installerPath`, `addToSteam=false`.
- Core: installs/updateAll/rollback/remove/steam on one worker (one at a time), checks single-flight on another, queries
  on a pool of 4, config writes in order on their own thread (the GUI never waits for the flock). All signals queued to
  the Core's thread. `confirm()`/`cancel()` wake the waiting worker; a cancelled question answers "no".
- CLI (`src/cli/cli.cpp`): `--list`, `--check`, `--update-all --yes`, `--add`, `--install <url|owner/name|id>`, progress % on
  stderr. `--update-all` with no DISPLAY/WAYLAND_DISPLAY is headless too (asks on a tty, else needs `--yes`).

## Tests

`cmake -S . -B build -G Ninja && cmake --build build && ctest --test-dir build`: tst_version, tst_store, tst_github,
tst_install, tst_core, tst_smoke, all offline (fake GitHub on 127.0.0.1, archives built in the test). ctest sets
`FTPLUS_HOME` to a build dir, `STEAM_CEF_PORT=1` and a dead `FTPLUS_GITHUB_API` so nothing reaches the real home,
Steam or GitHub. Fixtures: `tools/record-fixtures.sh` (one `gh api` call per repo, run once; all repos public).

## Decisions to check

- Imported frame-updates installer apps are pre-trusted (frame-updates already ran them unattended). Easy to flip in
  `Engine::importFrameUpdates`.
- `--yes` never answers `TrustInstaller`; headless installs of an untrusted repo fail with a message.
- `resolveUrl` has no field for "latest release / picked asset"; it sets `options.kind=AppImage` when the pick is an
  AppImage and `trackOnly` + `TrackOnly` when nothing fits the Frame. The UI can call `releases()` after adding.
- Remove with `runUninstaller` deletes library/AppImage files Plus placed (not an AppImage at a kept path); installer
  apps are only untracked.

## api.h changes

None.

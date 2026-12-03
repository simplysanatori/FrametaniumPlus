# Lane A handoff (core + CLI)

Status: steps 1-6 done on the desktop. M1 (add → install as installer / library app / AppImage → update → roll back,
`--check`, `--update-all --yes`) was committed first (446a1e7); Steam (bd5e756) and Discover/art (16c0719) after.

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

- Steam (src/core/steam/): `cef.cpp` is cef.cpp from Moonlight XR's tools/native on Qt types (blocking sockets, worker
  thread). `CefSteam`: each script is `/*op*/` plus one JSON argument object (no string pasting). Finds an entry by
  `GetShortcutDataForPath` (if Steam has it) then by name, `AddShortcut` when none, then after 500 ms sets
  name/exe/start dir/`SetShortcutIsVR` and reads the name back (second try with a longer wait). Art via
  `SetCustomArtworkForApp` (png/jpeg by magic bytes), icons copied to `~/.local/share/frametanium-plus/icons/<id>.png`
  and set with `SetShortcutIcon`, `RemoveShortcut`. Library apps point at `~/Applications/<id>/run.sh`, AppImages at
  their file. Installer apps get no second entry; `addToSteam(id)` on one of them only finds its entry by name.
  Steam failing never undoes an install (the result message says "not added to Steam: ...").
- SteamGridDB (src/core/art/sgdb.cpp): autocomplete search (game id cached per app), grids/heroes/logos/icons with
  `nsfw=false&humor=false`, PNG/JPEG only (filtered again on our side), key only to the API. With a key and
  "Fetch art automatically" on, a new Steam entry gets the top result per kind once.
- Catalog (src/core/catalog/, catalog/apps.json built in as a Qt resource): 16 apps from the frame-updates list (BetterVR
  left out: it is one person's own build; FramePlayerX without the local installer override). Our installer apps are
  `trustedInstaller` (no review sheet). The awesome-steam-frame README is cached with its ETag, parsed by `##/###`
  sections (contents, accessories and guides skipped; store links use their `[Source]` GitHub link), merged under our
  entries (our empty descriptions take the README's text; `aliases` covers AzaharFrame → AzaharVR). `checked` /
  `installable` for README entries come from `resolveUrl` results (cached in `~/.cache/frametanium-plus/catalog-checks.json`).
- Dev tool: `tools/fake-steam-cef.py [port]` (default 8091) for running the app with `STEAM_CEF_PORT` against a fake Steam.

## Tests

`cmake -S . -B build -G Ninja && cmake --build build && ctest --test-dir build`: 8 suites (tst_version, tst_store,
tst_github, tst_install, tst_core, tst_steam, tst_catalog, tst_smoke), about 2 s, all offline: fake GitHub/SGDB/README on
127.0.0.1 (tests/fakehttp.h), fake Steam CEF on its own thread (tests/fakecef.h), archives built in the test. ctest sets
`FTPLUS_HOME` to a build dir, `STEAM_CEF_PORT=1` and dead `FTPLUS_GITHUB_API` / `FTPLUS_SGDB_API` / `FTPLUS_AWESOME_URL`,
so nothing reaches the real home, Steam, GitHub or SteamGridDB; `TempHome` in tests/testutil.h sets the same dead
values, so running a test binary directly is safe too.

arm64: the whole tree (app + tests) built in `localhost/ftplus-arm64` (Debian trixie, Qt 6.8) and all 8 suites passed
there under qemu. Build only, nothing installed anywhere. Fixtures: `tools/record-fixtures.sh` (one `gh api` call per repo, run once; all repos public).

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

## For the merge

- `CMakeLists.txt` changed: tests link libarchive, get `tests/` includes, `FTPLUS_FIXTURES` and the safe test env;
  `qt_add_resources` puts catalog/apps.json into `ftcore`.
- Once merged, `main.cpp` gets the real Core from `createCore()`. Desktop GUI runs then use the real home and port 8080:
  use `--fake`, or `FTPLUS_HOME=/tmp/x STEAM_CEF_PORT=8091` with `tools/fake-steam-cef.py`.
- `src/cli/cli.cpp`: `isCliMode` also treats `--update-all` with no DISPLAY/WAYLAND_DISPLAY as headless.

## Left for later

- `packaging/` (install.sh, the two Steam entries for Plus itself, launcher that strips LD_*/STEAM_RUNTIME*), CI workflow,
  self-update ("Restart to finish").
- GitHub topic search, FrameDrop manifest icons (`icon.png`/`logo.png` before SteamGridDB), a `.sha256` release file
  as a digest source when GitHub has no digest, uninstall scripts known to the catalog.
- Catalog descriptions for our own apps are empty in catalog/apps.json (the README fills most); worth writing.

## Known risks

- Nothing has run against the real GitHub (TLS, redirects to the asset host) or a real Steam yet; only fakes.
- Steam read-back checks the name only. A name-only match (an entry someone made by hand with the same name) gets its
  exe and start folder set to ours. The stored appid is tried first, so this only happens on the first add.
- `check(id)` returns the running `checkAll` job; an app added during a `checkAll` is not in its list and is adopted on
  the next check.
- Adding by URL does not look at the built-in catalog, so `versionFile` / `processes` from the catalog only come with
  Discover adds.
- tests/fixtures/awesome/README.md is kosantosbik/awesome-steam-frame's README (GPL-3.0, the same as Plus).

- Not tried on a real Steam yet: `GetShortcutDataForPath`'s return shape is guessed (number or `{appid}`), so finding
  an entry may fall back to the name; exe paths are passed raw like cef.cpp does (a path with spaces may need quotes).
- Installer apps' Steam entry is found by the configured name; if the installer names it differently, the app page
  should hide the Steam controls (lane B) until the name matches.
- A cross-process install holds the flock for the whole job; a CLI `--check` waits for it when it writes state.
- `GITHUB_TOKEN` in the environment is ignored on purpose (`FTPLUS_GITHUB_TOKEN` or the token file).
- tests/fixtures/frame-updates/apps.json is the owner's real list (public repos, ~ paths only).

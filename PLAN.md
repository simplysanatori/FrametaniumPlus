# Frametanium Plus: plan

Obtainium for the Steam Frame. A small flat-window app (C++ / Qt Quick, Material look, Obtainium's layout)
that adds apps from a GitHub link, installs them in one click, keeps them up to date, and puts them in the
Steam library with art. Nothing fancy on top.

Status: plan v1, 2026-12-03. Nothing built yet.

## 0. Two repos

| Repo | What for |
|---|---|
| `simplysanatori/frametanium` | GitHub fork of Cogential/frametanium. Only for upstream PRs (first one: issue #2, `force_appid`). |
| `simplysanatori/FrametaniumPlus` | This app. New code, GPL-3.0-or-later (the same license as Obtainium, so its source logic can be ported where it helps). |

Frametanium has **no license**, so no Frametanium code is copied into Plus. Plus is written from scratch.
Ideas and lessons (the 27 audit findings in `~/src-untrusted/ft-research/reports/01-code-audit.md`) are fine to use.
Fixes we find while building Plus go upstream as small PRs, and only with the owner's OK.
Plus stays private until 0.1 works on the Frame, then goes public.

## 1. What we keep from Obtainium (the parts that matter on the Frame)

Bottom navigation, four tabs, same as Obtainium: **Apps · Add App · Import/Export · Settings**, plus a
**Discover** tab (the catalog; Obtainium keeps this on a website, we put it in the app).

**Apps**
- List: icon, name, author, installed version → latest version, "Update" chip, category colour chips, pinned on top.
- Filter (name, author, category, updates only, not installed), sort (name, author, added, latest release date).
- Check for updates (button; also Select on the pad), Update All (also Start), last-checked time.
- Multi-select: update, remove, set categories, mark as updated, pin.

**App page**
- Name, author, source, installed and latest version with dates, release notes (Markdown).
- Install / Update / Reinstall; pick any version; roll back to the previous one.
- Steam: add/remove the library entry, launch, pick art.
- Additional options (below), mark as updated, track only, categories, remove (runs the app's uninstaller if it has one).
- Open the repo: show a QR code (scan with a phone; the Frame has no handy browser for this).

**Add App**
- One URL field: paste, type, or `owner/name`. Source picked from the URL. Search box (GitHub search).
- Additional options, Obtainium names where they exist: Include prereleases · Fallback to older releases ·
  Filter release titles by regex · Filter release notes by regex · Filter downloads by regex · Exclude tags by
  regex · Version detection (standard / release date / none) · Use latest asset upload date as release date ·
  Track only.
- Frame options: **Install as** (Auto / Library app / Its installer / AppImage / Track only) · Program to run
  (found automatically, can choose) · Add to Steam (on) · Processes to watch (never update while running).
- Add → app page with Install; or "Add and install" in one go.

**Import/Export**
- Export / import our JSON (Obtainium-like fields + Frame fields).
- Import an Obtainium export (GitHub/GitLab/Codeberg apps; Android-only ones listed as not usable).
- Import a URL list. Import Frametanium's `catalog.json` + `installed.json` and our `frame-updates` `apps.json`.

**Settings**
- Theme (System/Dark/Light, accent colour, Material You-style), text size.
- Check for updates when the app opens (on). Background checks: off / 6 h / 12 h / 24 h (a user systemd timer, off by default).
- Include prereleases by default (off). Add new apps to Steam (on). Fetch art automatically (on when a SteamGridDB key exists).
- GitHub token (fine-grained, read-only; stored mode 600, never shown again). SteamGridDB key (reuses
  `~/.config/steamgriddb/api_key` when it exists).
- Keep the previous version for rollback (on). Logs. About.

Sources: v0.1 GitHub only. v0.2 GitLab and Codeberg/Forgejo. Direct-link/HTML later if anyone asks.

## 2. Frame-specific parts

**One-click install, three ways (picked from the download unless the user chooses):**
1. **Its installer**: the archive has `install.sh` at the top (or `bin/install.sh`, `steam-frame/install.sh`).
   Unpack to staging, run it with bash, `FRAMETANIUM_PLUS=1` and `FRAME_UPDATES_SRC=<root>` in the
   environment (compat with what our own apps and FramePlayerX already read), log kept, 15 min limit. The
   installer makes its own Steam entry and art; Plus doesn't add a second one. First time per repo: a review
   sheet shows the script path and its first lines; "Trust and install". Our own apps' installers are pre-trusted
   through the catalog.
2. **Library app**: archive → `~/Applications/<id>/<version>/`, `~/Applications/<id>/current` symlink switched
   atomically, previous version kept. If the release has no `run.sh`, Plus writes one that starts the arm64
   program it found (asks if there are several). The Steam entry points at `~/Applications/<id>/run.sh` (a
   stable launcher), so updates never touch the Steam entry.
3. **AppImage / single program**: `~/Applications/<id>/<file>`, the old one kept as `.old`. Nothing runs it during install.

**Safety (the Frametanium audit lessons)**
- No network service, no web page, no open port.
- sha256: check the GitHub asset `digest` (or a `.sha256` file in the release) and stop if it doesn't match.
- Archives unpacked with libarchive's secure flags (no `..`, no absolute paths, no symlink escapes). AppImages are never run to unpack them.
- `state.json` is written right after the swap; Steam and art steps can fail without breaking the record.
- Never updates or kills a running app ("Close X first"); the check looks at `/proc/*/exe` under the install dir plus the listed process names.
- Atomic file writes (temp + fsync + rename).
- Self-update goes through the same path as every other app, with the digest check, and is never silent.

**Steam library entries**
- Primary: Steam's CEF `SharedJSContext` on 127.0.0.1:8080 (port of the C++ `cef.cpp` from Moonlight XR's
  `tools/native`, our own code): `AddShortcut`, then `SetShortcutName/Exe/StartDir` after ~500 ms,
  `SetCustomArtworkForApp` (wide grid, portrait, hero, logo), `SetShortcutIcon`, `RemoveShortcut`.
  `GetShortcutDataForPath` first, so it never makes a duplicate. Appid stored in state.
- Checked on the Frame (2026-12-03), `SteamClient.Apps` has: AddShortcut, RemoveShortcut, SetShortcutName/Exe/
  StartDir/Icon/LaunchOptions/IsVR/SortAs, GetShortcutDataForPath, SetCustomArtworkForApp,
  ClearCustomArtworkForApp, SpecifyCompatTool, SetAppLaunchOptions, InstallFlatpakAppAndCreateShortcut.
- Compat tool: none by default for native arm64 apps; per-app setting (e.g. `SteamLinuxRuntime_4-arm64`)
  through `SpecifyCompatTool`. "VR app" per-app toggle through `SetShortcutIsVR`.
- No devkit-utils fallback in 0.1 (the Frame has no `~/devkit-utils`). If CEF isn't reachable: a plain message.

**Art**
- Installer apps (all of ours) set their own art; Plus leaves it alone unless the user picks new art.
- Library apps / AppImages: `icon.png`/`logo.png` from a FrameDrop manifest zip if present → SteamGridDB → none.
  There's no common art folder in releases. Plus never makes art of its own.
- Art picker on the app page: tabs Portrait / Wide / Hero / Logo / Icon, a grid of SteamGridDB results
  (search by name, nsfw and humor off), pick one, applied live through CEF (no Steam restart).
- "Fetch art automatically" uses the top result per kind and can be changed later in the picker.

**Steam entries for Plus itself** (like the FrameTop start/stop scripts)
- **Frametanium Plus**: the app.
- **Frametanium Plus: Update All**: the same binary with `--update-all`: a small window lists the updates,
  installs them with a % bar, and closes itself when done (it says so and waits for B if something failed).
- CLI for scripts and SSH: `--check`, `--update-all [--yes]`, `--add <url>`, `--install <url|id>`, `--list`, `--json`.

**Input on the Frame** (gamescope flat window)
- Laser pointer clicks are mouse clicks: work as-is.
- Controllers: SDL3 gamepad → Qt key events. D-pad/left stick move focus, A select, B back, X item menu,
  Y add/search, LB/RB switch tabs, Start Update All, Select check for updates. Big, clear focus highlight.
- Text: the gamescope control bar keyboard; a Paste button; `owner/name` autocomplete from GitHub search.
  Lane B tests which keyboard route works on the Frame (Steam keyboard via `steam://open/keyboard` too).

**Discover (catalog)**
1. `catalog/apps.json` in this repo: full app configs (repo, asset regex, install kind, processes, categories,
   trusted installer yes/no). Community adds apps by PR. Our apps go in first.
2. awesome-steam-frame (kosantosbik): README links parsed, the section becomes the category. Each GitHub link is
   checked lazily for an arm64 Linux download: "Installable" or "Link only" (QR code).
3. GitHub topic `steam-frame` search, on demand (rate limits).
- Cached; ETag requests; with no token, the API budget goes to update checks first.
- "New" marker for entries not seen before. Hide an entry. One tap Add, or Add and install.

**Adopting what's already installed**
- Version from a VERSION file, a symlink, or a sha256 match against release digests (what `frame-updates` does today).
- The Frame's current 17 apps come from `~/.config/frame-updates/apps.json`; once Plus works, the
  "Frame Updates" Steam entry is retired (owner OK first).

## 2b. Spike first (M0, before lane B starts)

A hello-world Qt Quick Material window with one text field and SDL3 pad logging, built in the trixie arm64
container, installed on the Frame as a Steam shortcut. Answers:
1. does a Steam-started shortcut load the host's `/usr/lib` Qt (runtime container, Steam's `LD_LIBRARY_PATH`)?
2. does it render under gamescope at a sensible size?
3. do pad events reach SDL3 through Steam Input (which template)?
4. which keyboard route works (control bar keyboard, `steam://open/keyboard`, paste)?
Needs a free headset moment from the owner (it shows a window in the headset). If system Qt can't be used,
fall back to bundling Qt in the tarball (decide then).

## 3. How it's built

- C++20, Qt 6 (Core, Network, Gui, Qml, Quick, QuickControls2 Material), SDL3 (gamepad only), libarchive.
  CMake. One binary `frametanium-plus`.
- Uses the Frame's system Qt (6.10.2), SDL3 and libarchive: nothing bundled. Built against Qt ≤ 6.10 and
  glibc ≤ 2.43 so it runs on SteamOS (desktop Qt is 6.12, too new for the Frame).
- Frame build: on the desktop in an arm64 container (Debian trixie arm64: Qt 6.8, glibc 2.41), never on the Frame.
  CI: the same container on GitHub's `ubuntu-24.04-arm` runner. Release asset:
  `frametanium-plus-<ver>-linux-arm64.tar.gz` with a top-level `install.sh` (our usual release layout).
- Desktop dev: native x86 build against system Qt 6.12, run as a normal window; tests use a fake GitHub
  (recorded API fixtures served locally) and a fake Steam CEF.
- No Python in the app. Dev-only helper scripts may be Python.

Layout:
```
src/core/     no GUI deps (QtCore + QtNetwork): config, state, sources/, picker, download, verify,
              extract, install/, steam/ (cef, devkit), art/ (sgdb), catalog/, procs, importers/
src/app/      main.cpp, CLI, view models (QAbstractListModel), gamepad (SDL3 → key events)
qml/          Main.qml, AppsPage, AppPage, AddPage, DiscoverPage, ImportExportPage, SettingsPage,
              ArtPicker, UpdateAllWindow, components/
catalog/      apps.json
packaging/    install.sh, uninstall.sh, frametanium-plus-check.{service,timer}
tests/        QtTest unit + fixture tests
tools/        build-arm64.sh, container/, fake-steam-cef, fixtures recorder
```

## 4. Contract between the two lanes

`src/core/api.h` is the seam. I commit the CMake skeleton, `api.h` and `src/fake/FakeCore` to `main` before
either lane branches. Changes to `api.h` after that: lane A proposes, I merge into both. Ownership:
lane A = `src/core/`, `src/cli/` (exposes `int runCli(QStringList)`), `packaging/`, `tools/`, `catalog/`, `tests/`;
lane B = `src/app/` (main.cpp, view models, gamepad), `qml/`, `src/fake/`. Shape:

```cpp
struct AppConfig;   // id, name, author, source url, options (Obtainium-like + Frame), categories, pinned
struct AppState;    // installed version/date, asset name+digest, install kind+path, steam appid, previous version
struct Release;     // tag, title, date, notes, prerelease, assets[{name,url,size,digest}]
class Core : public QObject {
  // apps
  QList<AppConfig> apps() const; AppState state(QString id) const;
  QFuture<AppConfig> resolveUrl(QString url, Options);       // Add App preview
  void addApp(AppConfig); void updateApp(AppConfig); void removeApp(QString id, bool uninstall);
  // releases + install
  QFuture<void> checkAll(); QFuture<QList<Release>> releases(QString id);
  JobId install(QString id, std::optional<QString> tag = {}); JobId updateAll(); void rollback(QString id);
  // steam + art
  QFuture<int> addToSteam(QString id); void removeFromSteam(QString id);
  QFuture<QList<ArtCandidate>> searchArt(QString id, ArtKind); QFuture<void> applyArt(QString id, ArtCandidate);
  // catalog, import/export, settings
  QFuture<QList<CatalogEntry>> catalog(bool refresh); QByteArray exportJson(); ImportReport importJson(QByteArray);
  Settings settings() const; void setSettings(Settings);
signals:
  void appsChanged(); void stateChanged(QString id);
  void jobProgress(JobId, QString id, QString step, int percent);   // percent always set (shown next to bars)
  void jobFinished(JobId, QString id, bool ok, QString message);
  void needsConfirm(JobId, ConfirmKind, QVariantMap details);      // installer review, pick program, pick asset
  void rateLimit(int remaining, QDateTime reset);
};
```

## 5. Lanes (two Opus agents, separate worktrees, I merge)

M1 first: each lane makes the add → install → update path work before the breadth features.

**Lane A: core + CLI + packaging** (`lane/core`, worktree `~/FrametaniumPlus-wt/core`)
1. Config/state with atomic writes, QtTest set-up (skeleton already on main).
2. GitHub source: releases, ETag cache, rate limit, token; release/asset picking with Obtainium's options; tests from recorded fixtures (our repos + Savage Wind, BSManager, FramePlayerX, FrameYap, framecorder).
3. Download with % + sha256; libarchive secure extract; AppImage/single program; Library app with `current` + rollback; installer runner with review hook; running-process check.
4. CLI `--check`, `--update-all`, `--add`, `--install`, `--list` (M1 done here, desktop).
5. Steam: CEF client (ported from `~/mlxr-src-wt/flatvr/tools/native/cef.cpp`), fake CEF for tests.
6. SteamGridDB client; catalog (apps.json, awesome-steam-frame parser, topic search); importers.
7. `packaging/install.sh` (copies binary, makes the two Steam entries, optional timer); arm64 container build script; CI workflow.

**Lane B: UI** (`lane/ui`, worktree `~/FrametaniumPlus-wt/ui`)
1. Material app shell, bottom nav, theme; Apps list, App page (install/update/rollback/progress %), Add App
   (URL + options), installer review and program/asset choice sheets: against `FakeCore` (M1 UI).
2. Gamepad (SDL3 → focus navigation) and text input; focus highlight; text size. Desktop-testable with a pad
   or keyboard; the Frame part comes from the spike.
3. UpdateAll window (`--update-all` without a terminal).
4. Swap FakeCore for the real Core once lane A's step 3 lands.
5. Filters/sort/multi-select, Discover, Art picker, Import/Export, Settings, QR code.

Rules for both: no Python in the app; commits as simplysanatori with no trailers; nothing pushed without my OK;
desktop builds and tests only; Frame installs later and only as a Dev copy (Dev copies need yellow DEV banner
art, removed after release); never make art; menus are label + choices with short tooltips, no description
lines; progress bars always show %; README and docs read like my own first-person notes and stay really simple
("this is just Obtainium for the Steam Frame"); no UI text about downloads seeing your IP address.

## 6. Milestones

- **M1 (desktop):** add a GitHub URL → see it in the list → install as installer / library app / AppImage →
  update and roll back → `--check` and `--update-all`. Fake Steam gets the entry.
- **M2 (desktop):** Steam entry + art picker, Discover, import/export (incl. frame-updates and Frametanium), settings, gamepad.
- **M3 (Frame):** arm64 build on the desktop, installed on the Frame as a Dev copy, adopt the 17 apps, a real
  install + update + Steam entry. Owner headset check (pad, laser, keyboard, readability).
- **M4:** 0.1.0 release, repo public, Frame Updates retired, the catalog seeded with our apps.

## 7. Upstream (Cogential/frametanium)

- Fork exists (`simplysanatori/frametanium`, made for the closed PR #1). Next PR (with the owner's OK): the
  `force_appid` fix (issue #2) in `install.sh` and `manager.py`, stderr kept. Our Frame has no devkit-utils, so
  it can't be tested here: the PR says so and leans on the issue reporter's check.
- Candidates after that: sha256 digest check, state written right after the swap, AppImage unpack without running it.
- Ask in the PR whether Cogential would add a license (it has none).

## 8. Open questions for the owner (only these)

1. Art for Frametanium Plus's own Steam entries (and the DEV banner copy): I won't make any myself. Does the
   owner have art, or should it stay plain?
2. OK to open the `force_appid` PR upstream?

## 9. Changes after the Fable review (2026-12-03) — these win over anything above

Must-haves:
- **Dev builds:** a git-describe version (e.g. `1.4.2-115-gaad5eb6e5`) is a dev build: shown with a "Dev build" chip, never ticked by Update All.
- **Appids are `quint32`** everywhere (Frame appids are above 2^31).
- **One lock:** `flock` on `~/.local/share/frametanium-plus/lock` for every state write and install. GUI, Update All entry, timer and SSH CLI all respect it; one install at a time; checks are single-flight.
- **Steam environment:** Plus's own launcher strips `LD_LIBRARY_PATH`, `LD_PRELOAD`, `STEAM_RUNTIME*` (like frame-updates does before zenity) and the env passed to installers is cleaned the same way. Plus's own entry never gets a compat tool.
- **Installer apps:** Steam entry found by exe/name (`GetShortcutDataForPath` probed in M0, else `appStore.allApps` like cef.cpp); if not found, Steam/art controls are hidden. Rollback = reinstall the previous release. Remove = untrack, unless the app has an uninstall script known to the catalog/config.
- **Self-update:** the one exception to "never while running": new binary swapped in by rename, "Restart to finish".
- **Adoption (from frame-updates):** per-app `installer` override path (FramePlayerX); AppImages keep their existing path; VERSION file/symlink re-read on every check; import `~/.local/share/frame-updates/installed.json` too; `self`/`custom` kinds → Track only with their note; update = newer by an ordered version compare (not "tag differs").
- **CEF:** blocking client on a worker thread (no QtWebSockets dependency assumed); fields set after AddShortcut with a short delay and read back; art png/jpeg only (filter SteamGridDB to those); icons kept in `~/.local/share/frametanium-plus/icons/`.
- **Process check** matches exe path, cmdline and cwd (Wine `.exe` apps), and runs before downloading.
- **Safety:** asset downloads without the auth header (the token only goes to api.github.com); generated `run.sh` quotes names and refuses `..`; no digest → allowed with a "not verified" note in the log and on the app page; installers run with stdin closed; trust is per repo and the review sheet says later updates run without asking again.
- **Input:** M0 picks one Steam Input template; Plus ignores the pad while its window isn't focused. Discover and search are the main add routes on the Frame (paste rarely has anything).
- **Default asset pick:** arm64/aarch64 + Linux, skip x86_64/amd64, .apk, Windows (.exe/.msi/win), macOS (.dmg/darwin/mac), checksums/signatures, source archives. Ties → ask.
- **Error marker** per app in the list (last check/install failed, with the message on the app page).

Cut from 0.1 (later if asked): regex filters on titles/notes, version-detection modes, upload-date-as-release-date,
multi-select, accent/Material You theming (dark/light + text size stay), Obtainium import, Frametanium import,
URL-list import, GitHub topic search, background timer, launch button, `--json`, compat-tool setting
(VR toggle stays). Library kind stays in 0.1 (generic GitHub apps from awesome-steam-frame need it) but comes
after installer + AppImage; user files placed in the install dir are carried over to the new version.

Contract: `Core` is an abstract interface (`ICore`); everything that changes state, asks or can be cancelled
is a job (JobId + signals); read-only queries return `QFuture<Result<T>>`. All signals arrive on the GUI
thread. The `--update-all` window is lane B; headless (`--yes` or no display) is lane A.

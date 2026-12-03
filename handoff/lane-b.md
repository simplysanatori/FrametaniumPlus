# Lane B (UI): handoff

**Merge note:** the owner wants light as the default theme. `Settings::theme` in `src/core/types.h` still says
`"dark"`; I didn't touch lane A's file. Please change it to `"light"` (FakeCore already starts light).

Branch `lane/ui`. Everything runs against FakeCore (`--fake`, or no real core yet). Build:
`cmake -S . -B build -G Ninja && cmake --build build`.

## What works

- **View models** (`src/app`): `AppsModel` (filter, sort, updates only, pinned first, per-row progress via
  `dataChanged`, keeps the selection by app id across resets), `AppDetail`, `JobTracker` (all job calls, per-app
  %, check/update-all %, the needsConfirm queue, snackbar messages), `SettingsModel`, `AddAppModel` (debounced
  search, stale replies dropped), `DiscoverModel`, `ArtModel`, `ImportExport`, `UiState`. QML only sees strings,
  maps and lists. Job ids and appids reach QML as strings.
- **One "has update" rule** (`Common.cpp`): `updateAvailable && !devBuild && !trackOnly && installed`. The chip,
  the count, Update All and the update-all window all use it. Dev builds can still be installed from the App page.
- **Shell**: Material, bottom nav (Apps · Discover · Add App · Import/Export · Settings, update badge on Apps),
  Obtainium colours (#6438B5 light / #CFBCFF dark, lavender #F6F1FD background), light by default in FakeCore.
- **Apps**: letter avatar (or `~/.local/share/frametanium-plus/icons/<id>.png` if present), name, author,
  installed → latest, chips (Update, Dev build, Error, Track only, categories), pinned on top, filter, sort
  (Name / Author / Updates first / Latest release, remembered), Updates only, Check for updates, Update All (n),
  last-checked line, progress with % on the row and at the top. X / Menu key / right-click: row menu.
- **App page**: versions with dates, Markdown release notes, Install / Update to x / Reinstall / Install x (dev
  build), Cancel, Roll back to x, Mark as updated, Check, "Install another version" list, Steam section (hidden
  for installer apps with no appid and for track-only), Pick art, options, Pinned, categories sheet, QR code
  (decoded with zbarimg, versions 2–12 checked), Remove sheet.
- **Add App**: one field for a link, owner/name or search words; GitHub search suggestions while typing (also for
  `owner/na…`), preview on a full link, an exact owner/name match, a picked suggestion or Enter; 0.1 options; Add, Add and
  install, Open (when already added); Paste button.
- **Sheets**: Run its installer? (repo, script path, first lines, "Later updates … without asking again",
  Trust and install), Pick a download, Pick the program to run, Close X first. Any close without an answer
  (B, Esc, click outside) answers "no", so jobs never hang.
- **Gamepad** (`Gamepad.cpp`, SDL3): D-pad/left stick = arrows with repeat, A = Space (Return in text fields),
  B = back/close top popup, X = Menu key, Y = Add App field, LB/RB = tabs, Start = Update All, Select = Check.
  Ignored while the window isn't active; held state cleared on focus loss. Desktop keys: arrows/Enter/Esc/Tab,
  Ctrl+F (search), Ctrl+PgUp/PgDn or Ctrl+(Shift+)Tab (tabs), Ctrl+U (Update All), F5/Ctrl+R (check).
  Unused arrows walk the focus chain; the focused control scrolls into view. Big focus ring, only while the
  keyboard/pad is in use (pointer clicks hide it).
- **`--update-all` window**: checks, lists the updates with a % bar each, installs, closes 2.5 s after it's
  done or when nothing needs updating; on a failure it shows the messages and waits for B/Esc (Close is focused).
  With no display it falls through to `runCli` (lane A).
- **Discover**: sections, Installable / Link only, New (not seen on an earlier load), Hidden + Show hidden,
  A/X menu (Open / Add and install / Add or Track / QR code / Hide), pointer buttons on the row.
- **Art picker**: Portrait / Wide / Hero / Logo / Icon tabs (focus selects), grid, apply, check mark on the
  applied one (this session only).
- **Import/Export**: path fields (no file dialog: it would be a second window under gamescope), Import from
  frame-updates (`~/.config/frame-updates/apps.json` + `~/.local/share/frame-updates/installed.json`).
- **Settings**: theme, text size (Small/Normal/Large/Extra large), check on start, prereleases default, keep the
  previous version, add to Steam default, fetch art automatically, write-only GitHub token and SteamGridDB key.

Dev only: `FTPLUS_SCRIPT="wait:500;pad:down;key:Return;focus;grab:/tmp/a.png;quit"` drives the window through
the gamepad's own entry point (used for all checks here, offscreen). `FTPLUS_FAKE_FAST=1` skips fake delays,
`FTPLUS_FAKE_FAIL=1` makes the fake bs-manager update fail. UI-only state (sort, Discover seen/hidden) is in
`~/.config/frametanium-plus/ui.ini`.

Not verified here (offscreen + the script, which sends key events straight to the window): the QML `Shortcut`
keys (Ctrl+F, Ctrl+PgUp/PgDn, Ctrl+U, F5), a real pad through SDL, and ignoring the pad while the window is
inactive. Only built against Qt 6.12; `popupType: Popup.Item` needs 6.8, so the trixie container build is the
first check on the older Qt.

Note for screenshots: offscreen uses the software renderer, which drops Material's layer effects. FButton,
Sheet and FMenu draw their own backgrounds so they look the same everywhere.

## Left to do

- Swap in the real Core (`createCore`) once lane A lands, and re-run the flows; FakeCore stays for `--fake`.
- Frame checks (M3): pad template, laser, which keyboard route works (Steam keyboard link not added yet).
- Not done: rate-limit line (the `rateLimit` signal isn't shown), Logs/About page beyond the version line,
  self-update "Restart to finish", category filter chips. Multi-select, launch and accent theming are cut (§9).
- Typing in an App page option field can be overwritten if the app's state changes mid-edit (rare).

## api.h requests (worked around for now)

1. `resolveUrl` preview: the latest version and the asset that would be picked (AppConfig has neither, so the
   preview shows name/author/link only).
2. `AppState`: icon path (I read `~/.local/share/frametanium-plus/icons/<id>.png` directly).
3. An "has uninstaller" flag. Now: installer apps are only untracked; library apps/AppImages get a
   "Delete its files" switch that passes `runUninstaller = true`.
4. `needsConfirm`: put `appId` in details (I take it from the job's last progress). `choices` must be a string
   list. My answers: "yes" / "no" / the choice; cancel = "no". For CloseRunningApp, "yes" means "I closed it,
   check again" (Plus never closes apps itself).
5. `Settings::theme` default should be `"light"` (owner, 2026-12-03); FakeCore already does this.
6. The art currently applied per kind, so the picker can mark it after a restart.
7. A way to tell "skipped" (answered no inside Update All) from "failed" in `appFinished`; both count as failed.
8. Job signals must never fire before the call that starts the job returns (queue them). JobTracker records the
   job id from the return value; an early `jobFinished` would leave "Waiting" rows and hang the update-all window.
9. `updateAll`/`checkAll`: please emit `jobProgress` with the appId and `appFinished` per app (the window and the
   rows rely on it).

Build changes in my CMake section: `Theme.qml` singleton, `src/app` include dir (QML type registration),
`PROJECT_VERSION_STRING`, and `ftfake` links Qt6::Gui (fake art thumbnails). No new Qt modules (no QtSvg, no
QtQuick.Dialogs); icons are painted in C++.

## Questions for the owner

- Discover shows the catalog's one-line description under each name. Keep it?
- Link-only Discover entries say "Track" (adds them as track only). OK?

## Strings shown to the user

Tabs and titles: Apps · Discover · Add App · Import/Export · Settings · Update All · Pick art

Apps: Last checked %1 · Checking for updates · Check for updates · Update All · Update All (%1) · Sort · Name ·
Author · Updates first · Latest release · Filter · Updates only · Updating · Not installed · Update · Dev build ·
Error · Track only · No apps yet. Add one from Discover or Add App. · Nothing matches the filter. ·
Open · Install · Reinstall · Pin to top · Unpin · Mark as updated · Remove
Tooltips: Select on the pad · Start on the pad · More · Back · Paste

App page: Installed · Latest · Last checked · Installed as · Unknown · Install %1 · Update to %1 · Cancel ·
Roll back to %1 · What's new · What's new in %1 · Loading releases · No release notes. · Install another version ·
Prerelease · Not verified · Pinned · Steam library · In your Steam library · Not in your Steam library ·
Add to Steam · Remove from Steam · Options · Install as · Auto · Its installer · Library app · AppImage ·
Include prereleases · Fallback to older releases · VR app · Filter downloads by regex · Exclude tags by regex ·
Program to run · Processes to watch · Categories · None · Edit · Edit categories · New category · Add · Save ·
Repo · Scan with your phone to open it.
Placeholders: arm64 Linux · Found automatically · name, name
Tooltips: When the latest has no download for the Frame · Never updates while one of these runs

Remove sheet: Remove %1? · It stops being tracked here. The app stays installed. · Delete its files

Sheets: Run its installer? · %1 comes with its own install script. · Later updates of this app run its installer
without asking again. · Trust and install · Pick a download · Pick the program to run · Close %1 first ·
It's running. Close it, then press Continue. · Continue

Add App: GitHub link, owner/name or search · Searching GitHub · Looking it up · Already added · Add and install

Discover: Refresh · Show hidden (%1) · Loading the list · New · Installable · Link only · Added · Hidden · Track ·
QR code · Hide · Unhide · Close · Other (section with no name)

Art: Portrait · Wide · Hero · Logo · Icon · Searching SteamGridDB · Nothing found

Import/Export: Export · Import · File path · Import from frame-updates (tooltip: The Frame Updates app list) ·
Saved %1 · Couldn't write %1: %2 · Couldn't open %1 · Enter a file path · Added %1, updated %2, skipped %3 ·
No frame-updates lists found

Settings: Look · Theme · Dark · Light · System · Text size · Small · Normal · Large · Extra large · Updates ·
Check for updates on start · Include prereleases by default · Keep the previous version (tooltip: Needed for Roll
back) · Add new apps to Steam · Fetch art automatically (tooltip: From SteamGridDB) · Keys · GitHub token
(tooltip: Fine-grained, read-only) · SteamGridDB key · Saved · Not set · Save · Clear · About ·
Frametanium Plus %1 · test data · Controller: %1 · No controller

Update All window: Frametanium Plus: Update All · Checking for updates · Updating 1 app · Updating %1 apps ·
Waiting · Everything is up to date. Closing. · Done. Closing. · 1 update failed. Press B or Esc to close. ·
%1 updates failed. Press B or Esc to close. · Close

Snackbar: %1 %2 installed · %1 rolled back to %2 · Updated 1 app · Updated %1 apps · Updated %1, %2 failed ·
No updates · <app>: <core error message>

Times: just now · %1 min ago · 1 hour ago · %1 hours ago · yesterday · %1 days ago · never

Fake data only (FakeCore, never shown with the real core): its error texts ("No arm64 Linux download in v0.3.0",
"The download doesn't match its sha256", "Repo not found", "Not a GitHub link", "Skipped", "Cancelled") and step
names (Downloading, Checking the download, Installing, Adding to Steam, …).

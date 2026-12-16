# Frametanium Plus: technical notes

The technical detail kept out of the README: how it works, how to build and test it, and why it's built this way. The full design and its review are in [PLAN.md](PLAN.md) (section 9 wins over the rest).

## Layout

| Path | What |
| --- | --- |
| `src/core` | Everything that isn't UI: GitHub, picking a download, installing, Steam, the store. A static library, `ftcore`. |
| `src/core/api.h` | `ICore`, the contract between the core and the UI. |
| `src/cli` | The headless commands (`--check`, `--update-all`, `--background`, ...). |
| `src/app` | The Qt Quick app: view models, SDL3 gamepad, `main.cpp`. |
| `src/fake` | `FakeCore`: test data for UI work (`--fake`). |
| `qml` | The screens. Material style, Obtainium's layout and colours. |
| `catalog/apps.json` | The built-in catalog shown in Discover. `hidden` keeps repos out. |
| `catalog/github.json` | The GitHub finds Discover starts with. `tools/update-discover.sh` rebuilds it; run it before a release. |
| `packaging` | `install.sh`, `uninstall.sh`, `run.sh`, `update-all.sh`. |
| `tools` | Release script, build container, fake Steam CEF, fixture recorder. |
| `tests` | Qt Test suites, run with `ctest`. |

## The contract

- Everything that changes state, asks the user, or can be cancelled is a job: it returns a `JobId` and reports through `jobProgress`, `appFinished`, `jobFinished` and `needsConfirm`.
- Read-only queries return `QFuture<Result<T>>`.
- All signals arrive on the GUI thread.
- Each job's cancel flag reaches every HTTP request on its thread (`http::ThreadCancel`). The app calls `ICore::shutdown()` on `aboutToQuit`, while Qt is still whole; worker threads stop getting timer events once the application object is being torn down.

## Sources

- `src/core/sources/source.cpp`: GitLab (`/api/v4/projects/<path>/releases`) and Forgejo/Gitea (`/api/v1/repos/<o>/<r>/releases`). Public repos only; the GitHub token is never sent to them.
- gitlab.com is GitLab; codeberg.org and git.eden-emu.dev are Forgejo. Another host is probed once when the app is added (`/api/v1/version`, then the GitLab project API) and the kind is kept in the app's `source` field.
- Trust, duplicates and Discover use `RepoRef::key()`: the slug on GitHub, `host/path` elsewhere. Catalog trust is GitHub only.
- No feed or ETag cache for these: one API call per app per check.

## GitHub

- Checks read `releases.atom` first. It isn't rate-limited. The API is called only for new tags, so a full check of about 20 apps uses a handful of the 60 unauthenticated calls an hour.
- A token comes from Settings (a mode-600 file in the config folder) or `FTPLUS_GITHUB_TOKEN`; the environment wins.
- Releases are cached with ETags.

## Installing

- **Installer:** `bash install.sh` with stdin closed, a cleaned environment, `FRAMETANIUM_PLUS=1`, `FRAME_UPDATES_SRC`, and the app's `installerArgs` (FrameYap needs `--yes`). Trust is per repo; catalog and Frame Updates imports are pre-trusted.
- **AppImage:** swapped in by rename, the old file kept as `.old`.
- **Library app:** `~/Applications/<id>/<version>` with a `current` symlink.
- **Android (Lepton):** `~/Applications/<id>/<id>.apk`, swapped like an AppImage, with `lepton-show-flatscreen` and `lepton-launch.sh` (turns off Lepton's Android home screen through adb) next to it. **Windows (Proton):** a zip is placed like a library app without `run.sh` (Steam's exe is `current/<program>.exe`), a bare `.exe` like an AppImage. Uninstall offers `steamapps/compatdata/<appid>` (Proton prefix, Lepton's app data) as data.
- Archives are unpacked with libarchive, refusing absolute paths, `..` and links out of the tree.
- The installed version comes from, in order: the app's `versionFile` (a file, a symlink's target name, or a git checkout's highest tag on HEAD), the `current` symlink, the AppImage's sha256 against release digests, or what the last install recorded.
- Git-describe versions (`1.4.2-115-gaad5eb6e5`) are dev builds. Update All never touches them.
- A running app blocks its own update. Matching is by install path, process name, or a program path or Wine `.exe` near the front of the command line, never a plain argument or shell code.

## Steam

Steam's CEF debugger on `127.0.0.1:8080` (SharedJSContext):

- `SteamClient.Apps.AddShortcut`, `SetShortcutName/Exe/StartDir/IsVR`, `SetCustomArtworkForApp` (0 portrait, 1 hero, 2 logo, 3 wide), `SetShortcutIcon`, `RemoveShortcut`.
- Android and Windows apps: `SpecifyCompatTool(appid, tool)` and `SetShortcutLaunchOptions(appid, options)`, once on a new entry (recorded as `compatTool` in the state's extra). APKs get `lepton` and `<appDir>/lepton-launch.sh %command%`; Windows gets the newest `Proton N` by display name from `GetAvailableCompatTools(appid)` (`strToolName`, `strDisplayName`; `SteamClient.Settings.GetGlobalCompatTools()` when that is empty), else Proton Experimental. `pickProton` in `cefsteam.cpp` is the one place to fix the choice.
- Existing entries are found by exe through `RegisterForAppDetails` (`strShortcutExe`, quoted). An exe ending in `/` matches by folder, for entries an app's own installer made. `GetShortcutDataForPath` only describes a path; it doesn't find entries.
- Steam keeps the HTTP socket open: read to Content-Length or the last chunk.

## Background updates

- `src/core/background.cpp` writes `frametanium-plus-background.service` and `.timer` to `~/.config/systemd/user` and runs `systemctl --user enable --now` on the timer. Off removes both.
- Timer: `OnStartupSec=3min`, `OnUnitActiveSec=6h`, `RandomizedDelaySec=10min`.
- The service runs `run.sh --background`. It exits 75 while a Steam game runs (a `SteamLaunch` process that isn't Frametanium Plus) or before the network answers; `RestartForceExitStatus=75` with `RestartSec=15min` tries again.
- One timer for whichever copy set it last. Uninstalling a copy removes the timer only if it runs that copy.
- `FTPLUS_SYSTEMCTL` replaces `systemctl` in tests.

## Packaging

- The app lives in `~/.local/share/frametanium-plus/app` (Dev copy: `frametanium-plus-dev`).
- `run.sh` clears `LD_LIBRARY_PATH`, `LD_PRELOAD` and `STEAM_RUNTIME*`. Steam's runtime paths would load the wrong Qt.
- `install.sh` swaps the app folder in by rename, links `~/.local/bin/frametanium-plus`, writes the Update All launcher shortcut (`~/.local/share/applications/frametanium-plus-update-all.desktop`, running `~/.local/bin/frametanium-plus-update-all`), re-applies the background timer, and runs `--steam-entries` for the one library entry and its art (`art/*.png`, `*-dev.png` for the Dev copy). `--steam-entries` also removes the old second "Update All" Steam entry from early dev builds.

## Building

Desktop (tests, UI work):

```sh
cmake -S . -B build -G Ninja
cmake --build build
(cd build && ctest)
./build/frametanium-plus --fake
```

Frame release (arm64, in the Debian trixie container from `tools/container/Containerfile`, Qt 6.8; the binary runs on the Frame's Qt 6.10):

```sh
tools/make-release.sh 0.1.0
```

It writes `out/frametanium-plus-<version>-linux-arm64.tar.gz`.

Test new QML on the Frame, not only on the desktop. The Frame's Qt 6.10 looped forever on a `RowLayout` child whose width read the layout's width; Qt 6.12 didn't. Run it there with a hard timeout and `QT_FORCE_STDERR_LOGGING=1`.

## Importing from other managers

- On first start with an empty list, Plus offers to bring over apps from Frame Updates, Frametanium, and an Obtainium export (`obtainium-export*.json` in `~/Downloads` or `~/Documents`). It asks once; the answer is `import/asked` in `ui.ini`.
- Frametanium: its built-in catalog (`~/.local/share/frametanium/service/catalog.json`), the user's `~/.config/frametanium/catalog.json` and `installed.json`, merged the way its `catalog()` does. The installed ones (their folder is there) and the ones the user added come over, with the installed tag, so nothing shows as an update.
- Obtainium: GitHub, GitLab and Codeberg/Forgejo apps; prereleases and "fall back to older releases" carry over. APK filters, track only and its (Android) installed versions don't.
- Repos the catalog knows come in the catalog's way. Repos already in the list are skipped.
- FrameDrop keeps no app list Plus can read, so it isn't a source.

## Text entry

Pad A on a text field runs `xdg-open steam://open/keyboard` when `SteamGameId` or `SteamClientLaunch` is set (started by Steam); otherwise it sends Return. Without Steam running, the URL would start Steam, hence the check. Physical keyboards go through Qt as usual.

## Dev tools

- `FTPLUS_SCRIPT="wait:500;pad:down;key:Return;mouse:x,y;grab:/tmp/a.png;quit"` drives the window for screenshots (offscreen with `QT_QPA_PLATFORM=offscreen`). Also `pad:hold-down` / `pad:release-down`, `axis:ry,20000`, `wheel:x,y,-120`, `blur` (the window loses focus) and `prop:<objectName>,<property>`; the full list is in `src/app/main.cpp`.
- `FTPLUS_INPUT_LOG=1` writes a once-a-second summary of pad axes, keys (ours or from elsewhere), wheel and window focus to `~/.local/share/frametanium-plus/logs/frametanium-plus.log`. The pad's name is logged on connect either way.
- `FTPLUS_HOME` moves every path (tests use it).
- `--fake` keeps its UI prefs in `ui-fake.ini`. `FTPLUS_FAKE_EMPTY=1` starts it with an empty list and two managers to import from.
- `FTPLUS_GITHUB_API`, `FTPLUS_GITHUB_WEB`, `FTPLUS_SGDB_API`, `FTPLUS_AWESOME_URL`, `STEAM_CEF_PORT` point at fakes. `FTPLUS_HOST_BASE` (`host=url,…,*=url`) maps GitLab/Forgejo hosts to fakes.
- `tools/fake-steam-cef.py` is a dev-only fake of Steam's CEF endpoint.

## How this was made

I started this project and used AI (Claude) to speed up development. I write, review and fix code by hand all the way through, keep the AI's work checked and reined in, and aim to keep the port as lightweight as possible. I test it on my own Steam Frame.

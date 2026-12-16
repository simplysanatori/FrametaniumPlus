# Frametanium Plus user guide

The full reference. The [README](../README.md) has the short version.

## Pages

- **Apps**: your apps. **Check for updates**, **Update All**, sort, filter, **Updates only**.
- **Discover**: apps from [awesome-steam-frame](https://github.com/kosantosbik/awesome-steam-frame) the built-in catalog, and under **More on GitHub** other projects whose releases have a Frame download, most stars first. Search, or pick a category. The list refreshes twice a day; **Refresh** does it now.
- **Add App**: paste a link or a GitHub `owner/name`. It shows the latest release before you add it. Links can be GitHub, GitLab (gitlab.com or another GitLab site) or Forgejo/Gitea (Codeberg, git.eden-emu.dev and others). GitLab and Forgejo apps must be public.
- **Import/Export**: save your app list to a file, load one, or **Import from frame-updates**.
- **Settings**: see below.

The sun/moon button at the top right switches between dark and light.

## Labels

Hover a label to see what it means for that app.

| Label | Meaning |
| --- | --- |
| Update | A newer release is out. Click it to install. |
| Error | The last check or install failed. Hover for the error. |
| Dev build | A development build. **Update All** skips it. |
| Track only | Shows new releases; Frametanium Plus doesn't install it. |
| Not verified | No checksum to check the installed download against. |
| Prerelease | Marked as a pre-release on GitHub. |
| Installable / No Frame download | In **Discover**: whether its releases have one. You can still pick a file on its page. |
| ★ | Stars on GitHub |

## Settings

| Setting | What it does |
| --- | --- |
| Theme | Dark (default), Light or System |
| Text size | Small, Normal, Large, Extra large |
| Check for updates on start | Checks when you open the app |
| In the background | Off, Check, or Check and install. See below. |
| Include prereleases by default | For apps you add from now on |
| Keep the previous version | Needed for **Roll back** |
| Add new apps to Steam | New apps get a Steam library entry |
| Fetch art automatically | Art from SteamGridDB for new entries |
| GitHub token | Optional. Only for many checks an hour. Fine-grained, read-only, no permissions. |
| SteamGridDB key | For art. From steamgriddb.com, Preferences, API. |

## Background updates

**Settings** → **In the background**:

- **Check**: looks for updates. They show next time you open the app.
- **Check and install**: also installs them.

It runs 3 minutes after the Frame starts, then every 6 hours. While a game runs, or before Wi-Fi is up, it tries again in 15 minutes. Running apps are skipped. A new installer is never trusted without you.

It is a systemd user timer, `frametanium-plus-background.timer`. To see the last run:

```sh
journalctl --user -u frametanium-plus-background.service -n 30
```

## App options

Open an app, then **Options**.

| Option | What it does |
| --- | --- |
| Install as | Auto, Its installer, Library app, AppImage, Android app (Lepton), Windows (Proton), Track only |
| Include prereleases | Also update to pre-releases |
| Fallback to older releases | When the latest has no download for the Frame |
| Add to Steam | Give it an entry in the Steam library |
| VR app | Steam starts it in the headset, not in a window |
| Pinned | Keep it at the top of Apps |
| Filter downloads by regex | Which download to use when a release has several |
| Exclude tags by regex | Skip releases whose tag matches |
| Program to run | What the Steam entry starts |
| Processes to watch | Never updates while one of these runs |

The app page also has **Roll back**, **Mark as updated**, **Install another version**, **Pick art**, **Add to Steam** / **Remove from Steam**, and **Remove**.

## Install types

- **Its installer**: the release has an `install.sh` or `install-<name>.sh`. It runs the first time only after you press **Trust and install**. Later updates run it without asking.
- **AppImage**: the new AppImage replaces the old one. The old one is kept as `.old`.
- **Library app**: unpacked to `~/Applications/<id>/<version>`, with a `current` link to the one in use.
- **Android app (Lepton)**: an APK, also one inside a zip, kept as `~/Applications/<id>/<id>.apk` (old one as `.old`). Its Steam entry runs it through Lepton (Steam → Library → Tools); the first start takes about 30 seconds.
- **Windows (Proton)**: a zip unpacks like a library app and Steam starts its `.exe`; a single `.exe` is kept like an AppImage. Its Steam entry gets the newest Proton. Setup `.exe` and `.msi` installers aren't run.
- **Track only**: shows new releases and doesn't install anything.

**Auto** picks one from what the release contains.

## Update All without the app

- **Frametanium Plus: Update All** in the app launcher opens a small window, installs every update and closes.
- The same as a script: `~/.local/bin/frametanium-plus-update-all`.

## Text entry

- On the pad, A on a text field opens Steam's keyboard when Frametanium Plus was started from Steam. Its Enter key accepts.
- A connected keyboard works anywhere.

## Commands

The installer adds `~/.local/bin/frametanium-plus`. `~/.local/bin` isn't on the Frame's PATH, so type the full path.

```sh
~/.local/bin/frametanium-plus --list
~/.local/bin/frametanium-plus --check
~/.local/bin/frametanium-plus --update-all --yes
~/.local/bin/frametanium-plus --add <link or owner/name>
~/.local/bin/frametanium-plus --install <link, owner/name or id>
~/.local/bin/frametanium-plus --import <file.json>
~/.local/bin/frametanium-plus --discover
~/.local/bin/frametanium-plus --background
```

- `--update-all --yes` installs every update without asking. It never trusts a new installer.
- `--import` takes an export from this app, or Frame Updates' `apps.json` / `installed.json`.
- `--discover` looks for Frame apps on GitHub and lists what Discover can install.
- `--background` does what **In the background** is set to.
- To use a GitHub token for one run only: `FTPLUS_GITHUB_TOKEN=<token> ~/.local/bin/frametanium-plus --check`.

## Files

| Path | Holds |
| --- | --- |
| `~/.local/share/frametanium-plus/app` | The app |
| `~/.config/frametanium-plus` | Your app list and settings |
| `~/.local/share/frametanium-plus` | Install state, caches, logs |
| `~/.local/share/frametanium-plus/logs` | One log per app |

## Dev copy

`sh install.sh --dev` installs a separate copy in `~/.local/share/frametanium-plus-dev/app`. Its Steam entry and shortcut end in "(Dev)" and have DEV art. Both copies share your app list.

## Troubleshooting

- **No Steam entry after install:** start Steam, then run `~/.local/share/frametanium-plus/app/run.sh --steam-entries`.
- **An app shows Error:** hover it or open the app. The app's log is in `~/.local/share/frametanium-plus/logs/<id>.log`.
- **"Close it first":** the app is running. Close it, then press **Continue**.
- **"Run its installer?":** the app ships its own `install.sh`. Press **Trust and install** if you trust the repo.
- **No download for the Frame:** turn on **Fallback to older releases**, or set **Filter downloads by regex**.
- **Wrong version shown for an app installed another way:** reinstall it once through Frametanium Plus.
- **GitHub rate limit:** add a read-only token in **Settings** → **GitHub token**.
- **Frametanium Plus isn't in Apps:** add `simplysanatori/FrametaniumPlus` in **Add App**. It isn't put back after you remove it.
- **Background updates don't run:** check `systemctl --user status frametanium-plus-background.timer`.
- **Uninstall:** `sh ~/.local/share/frametanium-plus/app/uninstall.sh`. It removes the Steam entry, the commands, the Update All shortcut and the background timer. Your app list stays.

# Changelog

## 0.1.1

### New

- Pick any download when there's no Frame build; it's remembered for updates.
- Android apps (Lepton) and Windows apps (Proton).
- Uninstall removes the files and the Steam entry, and optionally the app's data.
- Import from Frametanium or Obtainium on first start.
- Self-updating apps can be updated here; nothing is track only by default.

### Improved

- Smooth thumbstick scrolling.
- Picks the right file when a release has both an installer and a tarball.

### Fixed

- Wrong SteamGridDB art.
- Frame Mic Tuner and Full Keyboard downloads.

### Install

Download `frametanium-plus-0.1.1-linux-arm64.tar.gz` below, then:

```sh
cd ~/Downloads
tar xzf frametanium-plus-0.1.1-linux-arm64.tar.gz
sh frametanium-plus-0.1.1-linux-arm64/install.sh
```

## 0.1.0

First release.

- Proper Obtainium, but for the Steam Frame.
- Add apps from a GitHub, GitLab or Forgejo link (Codeberg, git.eden-emu.dev), or from **Discover** (awesome-steam-frame and a built-in catalog).
- Installs the download meant for the Frame: its installer, an ARM64 AppImage, or an archive.
- Adds each app to Steam as a non-Steam game, with art from SteamGridDB.
- **Update All** from the app, the Start button, a launcher shortcut, or the terminal.
- **In the background**: check, or check and install, after every reboot and every 6 hours. Off by default.
- Roll an installed app back to its previous version, or install another version.

### Install

Download `frametanium-plus-0.1.0-linux-arm64.tar.gz` below, then:

```sh
cd ~/Downloads
tar xzf frametanium-plus-0.1.0-linux-arm64.tar.gz
sh frametanium-plus-0.1.0-linux-arm64/install.sh
```

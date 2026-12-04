# Frametanium Plus

An app store for the Steam Frame: add a GitHub link, and it installs the app and keeps it updated.

Made in the image of [Obtainium](https://github.com/ImranR98/Obtainium): same layout and colours, rebuilt for the Frame.

![Frametanium Plus](docs/screenshot.png)

## Features

- Obtainium's layout and look, dark or light
- Installs from GitHub releases and keeps apps updated
- One click adds a Steam library entry, with SteamGridDB art
- **Discover**: apps from awesome-steam-frame and a built-in catalog
- Chips for updates, errors, dev builds and track-only apps; hover for details
- **Update All** from a Steam entry, or in the background
- Roll back to the previous version

## How it works

- It runs on the Frame as a flat window. Nothing runs on a PC.
- It reads each app's GitHub releases and picks the Frame download.
- It runs the app's own installer, swaps an AppImage, or unpacks the archive.
- It adds entries to your Steam library through Steam itself.

## Requirements

- A Steam Frame
- Steam running while you install

## Install

1. On the Frame, download `frametanium-plus-0.1.0-linux-arm64.tar.gz` from [Releases](https://github.com/simplysanatori/FrametaniumPlus/releases).
2. Unpack it and run the installer:

   ```sh
   cd ~/Downloads
   tar xzf frametanium-plus-0.1.0-linux-arm64.tar.gz
   sh frametanium-plus-0.1.0-linux-arm64/install.sh
   ```

3. Your Steam library now has **Frametanium Plus** and **Frametanium Plus: Update All**.

## First run

1. Open **Frametanium Plus**.
2. Add apps from **Discover**, or paste a GitHub link in **Add App**.
3. Used Frame Updates before? **Import/Export** → **Import from frame-updates**.
4. Optional: **Settings** → **In the background** → **Check and install**.

## Controls

| Control | Does |
| --- | --- |
| A | Select |
| B | Back |
| X | Menu |
| Y | Add an app by link |
| LB / RB | Previous / next tab |
| Select | Check for updates |
| Start | Update All |

## Update

Update your apps without opening the window:

- Start **Frametanium Plus: Update All** from the Steam library, or
- run `~/.local/bin/frametanium-plus --update-all --yes` in a terminal.

Apps that are running are skipped.

To update Frametanium Plus itself, download the new release and run its `install.sh` again.

## Uninstall

```sh
sh ~/.local/share/frametanium-plus/app/uninstall.sh
```

Your app list stays in `~/.config/frametanium-plus`.

## Troubleshooting

- **No Steam entries after install:** start Steam, then run `~/.local/share/frametanium-plus/app/run.sh --steam-entries`.
- **An app shows Error:** hover the chip, or open the app. Logs are in `~/.local/share/frametanium-plus/logs`.
- **"Close it first":** the app is running. Close it, then press **Continue**.
- **GitHub rate limit:** add a read-only token in **Settings** → **GitHub token**.

More in the [user guide](docs/USER_GUIDE.md#troubleshooting).

## More

- [User guide](docs/USER_GUIDE.md): every setting, install types, commands
- [AGENTS.md](AGENTS.md): for developers and AI agents, including building
- [Changelog](CHANGELOG.md)

## Support

- [Ko-fi](https://ko-fi.com/sana748653)

## Credits

- [Obtainium](https://github.com/ImranR98/Obtainium) by ImranR98: the layout, look and gem icon (GPL-3.0)
- [Frametanium](https://github.com/Cogential/frametanium) by Cogential: the idea of an app manager for the Frame
- [awesome-steam-frame](https://github.com/kosantosbik/awesome-steam-frame): the Discover list
- [SteamGridDB](https://www.steamgriddb.com): library art

## Licence

GPL-3.0-or-later. Not affiliated with Valve or with Obtainium's author.

## How this was made

I started this project and used AI (Claude) to speed up development. I write, review and fix code by hand all the way through, keep the AI's work checked and reined in, and aim to keep the port as lightweight as possible. I test it on my own Steam Frame. It began as a cleaner Frametanium: Obtainium's app, made for the Frame.

# Frametanium Plus

Obtainium for the Steam Frame. Add an app's GitHub, GitLab or Forgejo link (Codeberg, git.eden-emu.dev), and it installs the app and keeps it updated.

Built on [Obtainium](https://github.com/ImranR98/Obtainium): same layout and colours, rebuilt for the Frame.

![Frametanium Plus](docs/screenshot.png)

## Features

- Looks and works like Obtainium
- Keeps your apps updated
- Option to add apps to your Steam library, with SteamGridDB art
- Find new apps in **Discover**: awesome-steam-frame, a built-in catalog and GitHub projects with a Frame download
- Chips for updates and errors; hover anything for details
- **Update All** from a launcher shortcut, or in the background
- Roll installed apps back to a previous version

## How it works

- It runs on the Frame as a flat window.
- It picks each release's Frame download: the app's own installer, an ARM64 AppImage, or an archive.

## Requirements

- A Steam Frame
- Internet

## Install

1. On the Frame, download `frametanium-plus-0.2.0-linux-arm64.tar.gz` from [Releases](https://github.com/simplysanatori/FrametaniumPlus/releases).
2. Unpack it and run the installer:

   ```sh
   cd ~/Downloads
   tar xzf frametanium-plus-0.2.0-linux-arm64.tar.gz
   sh frametanium-plus-0.2.0-linux-arm64/install.sh
   ```

3. Your Steam library now has **Frametanium Plus**.

## First run

1. Open **Frametanium Plus**.
2. Add apps from **Discover**, or paste a link in **Add App**.
3. Optional: **Settings** → **In the background** → **Check and install**.

## Controls

| Control | Does |
| --- | --- |
| A | Select; on a text field, opens Steam's keyboard |
| B | Back |
| X | Menu |
| Y | Add an app by link; in Discover, search |
| LB / RB | Previous / next tab |
| Select | Check for updates |
| Start | Update All |

A connected keyboard works too.

## Update

Update your apps without opening the app:

- Start **Frametanium Plus: Update All** from the app launcher, or
- run `~/.local/bin/frametanium-plus --update-all --yes` in a terminal.

Apps that are running are skipped.

Frametanium Plus is in its own list, so it updates like the others. Close and reopen it after. From 0.1.1 or older, download the new release and run its `install.sh` once.

## Uninstall

```sh
sh ~/.local/share/frametanium-plus/app/uninstall.sh
```

Your app list stays in `~/.config/frametanium-plus`.

## Troubleshooting

- **No Steam entry after install:** start Steam, then run `~/.local/share/frametanium-plus/app/run.sh --steam-entries`.
- **An app shows Error:** hover it, or open the app. Logs are in `~/.local/share/frametanium-plus/logs`.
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

- [Obtainium](https://github.com/ImranR98/Obtainium) by ImranR98: the base; the aim is one to one (GPL-3.0)
- [Frametanium](https://github.com/Cogential/frametanium) by Cogential: the idea of doing Obtainium for the Frame
- [awesome-steam-frame](https://github.com/kosantosbik/awesome-steam-frame): the Discover list
- [SteamGridDB](https://www.steamgriddb.com): library art

## Licence

GPL-3.0-or-later. Not affiliated with Valve or with Obtainium's author.

## How this was made

I started this project and used AI (Claude) to speed up development. I write, review and fix code by hand all the way through, keep the AI's work checked and reined in, and aim to keep the port as lightweight as possible. I test it on my own Steam Frame.

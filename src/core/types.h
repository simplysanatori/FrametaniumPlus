// Plain data passed between the core and the UI. Keep these copyable and Q_GADGET so QML can read them.
#pragma once
#include <QDateTime>
#include <QList>
#include <QMetaType>
#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <optional>

namespace ftp {

using JobId = quint64;
using SteamAppId = quint32;   // Frame appids are above 2^31

// Android: an APK run by Lepton; Windows: an .exe (or a folder with one) run by Proton. Both need a Steam entry.
enum class InstallKind { Auto, Installer, LibraryApp, AppImage, TrackOnly, Android, Windows };
enum class ArtKind { Portrait, Wide, Hero, Logo, Icon };
enum class ConfirmKind { TrustInstaller, PickAsset, PickProgram, CloseRunningApp };

// What the user set up for an app (stored in ~/.config/frametanium-plus/apps.json).
struct AppOptions {
    bool includePrereleases = false;
    bool fallbackToOlderReleases = true;
    QString assetRegex;            // empty = default arm64 Linux pick
    QString excludeTagsRegex;
    bool trackOnly = false;
    InstallKind kind = InstallKind::Auto;
    QString program;               // Library app (or Windows): program to run (relative to the install dir)
    QString installerPath;         // Installer override (e.g. FramePlayerX keeps its own installer)
    QStringList installerArgs;     // extra arguments for its installer (e.g. FrameYap needs --yes)
    QStringList uninstallerArgs;   // the same for its uninstall.sh (the keyboard's asks y/N without --yes)
    QString installerFile;         // its installer inside the download when it isn't install.sh (framecorder-setup)
    QStringList dataPaths;         // its own data folders under ~, which Uninstall can also delete when asked
    QString appImagePath;          // AppImage: keep an existing path
    QString versionFile;           // adoption: VERSION file or symlink to re-read on every check
    QStringList processes;         // never update while one of these runs
    bool addToSteam = true;
    bool vrApp = false;            // SetShortcutIsVR
    QString note;                  // shown on the app page (e.g. "updates itself")
};

struct AppConfig {
    QString id;                    // stable, lowercase
    QString name;
    QString author;
    QString url;                   // https://github.com/owner/repo (or GitLab, Forgejo)
    QString source;                // gitlab | forgejo; empty = GitHub (or what the link's host says)
    QStringList categories;
    bool pinned = false;
    AppOptions options;
};

struct Asset { QString name; QString url; qint64 size = 0; QString sha256; /* empty = no digest */ };

struct Release {
    QString tag;
    QString title;
    QDateTime date;
    QString notes;                 // Markdown
    bool prerelease = false;
    QList<Asset> assets;
};

// What is on the device and what the last check found (~/.local/share/frametanium-plus/state.json).
struct AppState {
    QString installedVersion;      // empty = not installed
    QDateTime installedAt;
    bool devBuild = false;         // git-describe version: never ticked by Update All
    QString latestVersion;         // from the last check
    QDateTime latestDate;
    bool updateAvailable = false;  // ordered version compare, not "tag differs"
    QString assetName;
    QString assetSha256;
    bool verified = false;         // digest matched on the last install
    InstallKind kind = InstallKind::Auto;   // what was actually used
    QString installPath;
    QString previousVersion;       // for rollback (empty = none)
    std::optional<SteamAppId> steamAppId;
    QDateTime lastCheck;
    QString lastError;             // empty = fine; shown as an error marker
};

// resolveUrl's answer: the config to add plus what the Add App preview shows.
struct ResolvedApp {
    AppConfig config;              // ready to add (track only when nothing fits the Frame)
    QString latestVersion;         // newest release that counts (normalized, like AppState::latestVersion)
    QString assetName;             // the download that would be picked; empty = none, or several to choose from
    bool installable = false;      // has an arm64 Linux download
};

struct ArtCandidate { ArtKind kind = ArtKind::Portrait; QString id; QString thumbUrl; QString url; QString mime; QString author; };

struct CatalogEntry {
    AppConfig config;              // ready to add
    QString description;
    QString section;               // awesome-steam-frame section or our category
    QString origin;                // "catalog" | "awesome-steam-frame" | "github"
    int stars = 0;                 // github only
    bool installable = false;      // has an arm64 Linux download (checked lazily)
    bool checked = false;
    bool added = false;
};

struct Settings {
    bool checkOnStart = true;
    bool prereleasesByDefault = false;
    bool addToSteamByDefault = true;
    bool fetchArtAutomatically = true;
    bool keepPreviousVersion = true;
    QString background = "off";    // off | check | install: a timer that starts with the Frame, every 6 hours
    QString theme = "dark";        // dark (default) | light | system; toggled top right
    double textScale = 1.0;
    bool hasGithubToken = false;   // the token itself never goes to the UI
    bool hasSteamGridDbKey = false;
};

// What Uninstall would do, shown before it runs. Nothing outside these paths is touched.
struct UninstallPlan {
    QString blocked;               // why it can't be uninstalled here (empty = it can)
    QString script;                // its own uninstall.sh, run with stdin closed
    QStringList files;             // its install folder or program file (and the kept .old)
    QStringList dataPaths;         // its own data folders: deleted only when asked
    bool steamEntry = false;       // the Steam entry goes too
    bool possible() const { return blocked.isEmpty(); }
};

struct ImportReport { int added = 0; int updated = 0; int skipped = 0; QStringList messages; };

// Another app manager found here, with how many of its apps aren't in our list yet.
struct OtherManager {
    QString key;    // frame-updates | frametanium | obtainium
    QString name;   // Frame Updates, Frametanium, Obtainium
    int apps = 0;
    QString file;   // Obtainium: the export file
};

// Result of a read-only query: value or an error message.
template <typename T> struct Result {
    std::optional<T> value;
    QString error;
    bool ok() const { return value.has_value(); }
};

} // namespace ftp

Q_DECLARE_METATYPE(ftp::AppConfig)
Q_DECLARE_METATYPE(ftp::ResolvedApp)
Q_DECLARE_METATYPE(ftp::AppState)
Q_DECLARE_METATYPE(ftp::Release)
Q_DECLARE_METATYPE(ftp::CatalogEntry)
Q_DECLARE_METATYPE(ftp::ArtCandidate)
Q_DECLARE_METATYPE(ftp::ConfirmKind)

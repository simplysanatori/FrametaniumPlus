// The three ways to install: its installer, an AppImage/single program, a library app.
#pragma once
#include <QProcessEnvironment>
#include <QStringList>
#include <functional>

namespace ftp::install {

// ---- its installer ----
// The environment with Steam's runtime variables removed, plus FRAMETANIUM_PLUS=1 and FRAME_UPDATES_SRC.
// homeOverride (FTPLUS_HOME in tests) replaces HOME.
QProcessEnvironment cleanEnv(const QString& srcRoot, const QString& homeOverride = {});
// runtimeDir, or the user's usual one (/run/user/<uid>) when only that has the user bus.
QString userBusDir(const QString& runtimeDir, const QString& usual = {});
// install.sh at the top or in bin, steam-frame, frame, contrib or scripts, the only install-<something>.sh at the top,
// or setup.sh.
QString findInstallScript(const QString& root);
QString firstLines(const QString& path, int n = 20);

struct RunResult {
    bool ok = false;
    int exitCode = -1;
    bool timedOut = false;
    bool cancelled = false;
    QString error;
};
// bash <script>, cwd = srcRoot, stdin closed, own session (the whole group is killed on timeout/cancel),
// output appended to logFile.
RunResult runInstaller(const QString& script, const QString& srcRoot, const QString& logFile, int timeoutMs,
                       const std::function<bool()>& cancelled, const QString& homeOverride = {},
                       const QStringList& args = {});

// ---- AppImage / single program ----
// downloaded -> dest (mode 755), the old one kept as dest.old. Nothing is run.
bool swapProgram(const QString& downloaded, const QString& dest, QString* error);
bool rollbackProgram(const QString& dest, QString* error);   // swaps dest and dest.old

// ---- library app: ~/Applications/<id>/<version>, current -> <version>, run.sh ----
QString safeVersionDir(const QString& version);   // empty when unusable
// Programs that could be started: aarch64 ELF files and top-level *.sh (not install/uninstall), relative paths.
QStringList findPrograms(const QString& root);
// The one of them that starts the app (a launcher script, or the program named like the app); empty when unsure.
QString mainProgram(const QStringList& found, const QStringList& names);
bool isElfAarch64(const QString& path);
// The stable launcher at <appDir>/run.sh. program is relative to the version folder; empty = its own run.sh.
QByteArray launcherScript(const QString& program);
bool validProgram(const QString& program);        // relative, no "..", no control characters
bool switchCurrent(const QString& appDir, const QString& versionDir, QString* error);   // atomic symlink swap
// Moves staging into appDir/versionDir, carries user files over from the current version, writes the manifest.
bool placeVersion(const QString& staging, const QString& appDir, const QString& versionDir, QString* error);
// Keeps current and `keep` (previous) and removes the other version folders.
void pruneVersions(const QString& appDir, const QStringList& keep);
QString currentVersionDir(const QString& appDir);  // what current points at, empty if none

// ---- Windows (Proton) ----
// The .exe files at the top of an unpacked Windows build, without setups, uninstallers and crash handlers.
QStringList findWindowsPrograms(const QString& root);

// ---- Android (Lepton) ----
bool leptonInstalled(const QString& home);         // Steam → Library → Tools → Lepton
// Steam's launch wrapper ("<it> %command%"): turns Lepton's Android home screen off once adb answers, so later
// launches go straight to the app. The same for every app.
QByteArray leptonLauncherScript();

} // namespace ftp::install

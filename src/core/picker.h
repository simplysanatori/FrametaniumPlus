// Which release and which download: PLAN §9 default pick (arm64 Linux), or the app's regex.
#pragma once
#include "types.h"

namespace ftp::picker {

// Default pick: <0 = not for the Frame; higher is better.
int assetScore(const QString& name);

struct Pick {
    std::optional<Release> release;
    QList<Asset> candidates;     // best first; more than one with equal score = ask
    bool ambiguous = false;      // the top candidates tie
    QString error;               // why nothing was picked
    const Asset* asset() const { return candidates.isEmpty() || ambiguous ? nullptr : &candidates.first(); }
};

// Releases are in GitHub's order (newest first). wantTag picks one release (prerelease filter off).
// needAsset=false (track only) takes the first eligible release even without a download.
// like: the file installed now; a release that has the same one (another version of it) keeps to it.
Pick pick(const QList<Release>& releases, const AppOptions& o, const QString& wantTag = {}, bool needAsset = true,
          const QString& like = {});
QList<Asset> candidates(const QList<Asset>& assets, const QString& assetRegex, const QString& tag = {}, const QString& like = {});
// The name itself says it's for the Frame: arm64, aarch64 or "steam-frame" / "-frame-". An archive without any of
// those can still be picked, but may turn out to be a PC mod.
bool namesFrame(const QString& name);

// What a file is for, in the pick sheet: the Frame (arm64 or no arch), x86-64 Linux (FEX), Windows (Proton), an
// Android APK (Lepton), or nothing Plus can install (checksums, other OSes, Flatpaks). Only Frame files are ever
// picked automatically.
enum class Fit { None, Frame, X86, Windows, Android };
Fit fit(const QString& name);
// Why this file can't be installed at all (a Windows setup .exe or .msi); empty when it can.
QString refusal(const QString& name);
// The download filter that keeps picking this file: the exact name, with the release's version generalised.
QString filterFor(const QString& name, const QString& tag);

// What to do with a download when the app says Auto: AppImage for .AppImage / bare files, else unpack.
bool isArchive(const QString& name);
bool isAppImage(const QString& name);
bool isApk(const QString& name);
bool isExe(const QString& name);

} // namespace ftp::picker

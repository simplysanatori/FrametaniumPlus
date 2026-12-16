#include "picker.h"
#include "version.h"
#include <QRegularExpression>
#include <algorithm>

namespace ftp::picker {

namespace {
bool has(const QString& s, const char* re) {
    return QRegularExpression(QString::fromLatin1(re), QRegularExpression::CaseInsensitiveOption).match(s).hasMatch();
}
const char* kNotProgram = "\\.(sha256|sha512|sha1|md5|sig|asc|minisig|pem|cer|txt|md|ya?ml|json|py|whl|desktop|sh|mp4|png|jpe?g|flatpakref)$";
const char* kNotProgramName = "sha256sums|checksums|sources?([^a-z]|$)|(^|[^a-z])src([^a-z]|$)|\\.symbols|debug|(^|[^a-z])build-?deps([^a-z]|$)";
const char* kOtherOs = "(^|[^a-z0-9])(win(32|64|dows|-?arm64)?|mac(os)?|osx|darwin|android|ios)([^a-z0-9]|$)";
// No arch in the name, but a word that says it's for something else (or isn't an app at all).
const char* kOtherDevice = "(^|[^a-z])(quest|pico|pcvr|pc|oculus|web|debian|ubuntu|fedora|steamvr)([^a-z]|$)";
const char* kNotApp = "(^|[^a-z])(guide|models?|assets?|extension|docs|clips|skies|textures?)([^a-z]|$)";
// Releases that only carry data for the app (a speech model, an asset pack).
const char* kDataTag = "^(models?|assets?|creation-assets|deps)([^a-z]|$)";
const char* kSteamFrame = "steam[-_. ]?frame([^a-z]|$)";
const char* kFrame = "(^|[^a-z])frame([^a-z]|$)";
const char* kOtherOsExt = "\\.(deb|rpm|apk|aab|ipa|exe|msi|dmg|pkg|flatpak)$";
const char* kWindows = "(^|[^a-z0-9])win(32|64|dows|-?arm64)?([^a-z0-9]|$)";
const char* kX86 = "x86[_-]64|amd64|x64|i[36]86";
const char* kArm32 = "armhf|armv7";
const char* kArm64 = "arm64|aarch64";
// An app's own installer packed as an AppImage: run as the app, it would only start the installer again.
const char* kInstallerApp = "(^|[^a-z])(installer|setup)([^a-z]|$)";

bool notProgram(const QString& n) { return has(n, kNotProgram) || has(n, kNotProgramName); }
bool tagged(const QString& n) {
    return has(n, kArm64) || has(n, kX86) || has(n, kArm32) || has(n, kOtherOs) || has(n, kOtherOsExt);
}

// A build of the same file for another OS or arch has the same stem: no version, tags or extension.
QString stem(QString n) {
    static const QRegularExpression ext("\\.(tar\\.gz|tgz|tar\\.xz|txz|tar\\.zst|tzst|tar\\.bz2|tbz2|tar|zip|7z|appimage|exe|msi|dmg|pkg|deb|rpm|apk)$");
    static const QRegularExpression tags("linux|win(32|64|dows)?|mac(os)?|osx|darwin|android|ios|universal|x86[_-]64|amd64|x64|i[36]86|armhf|armv7|arm64|aarch64");
    static const QRegularExpression ver("v?\\d+(\\.\\d+)*");
    static const QRegularExpression rest("[^a-z]");
    n = n.toLower();
    n.remove(ext);
    n.remove(tags);
    n.remove(ver);
    n.remove(rest);
    return n;
}

// No arch in the name (frame-mic-tuner-0.4.1.tar.gz): taken only when nothing else in the release is a build
// of the same file for some OS or arch.
bool neutralArchive(const QString& n, const QList<Asset>& all) {
    if (!isArchive(n) || notProgram(n) || tagged(n) || has(n, kNotApp)) return false;
    if (has(n, kOtherDevice) && !has(n, kSteamFrame) && !has(n, kFrame)) return false;
    const QString s = stem(n);
    for (const auto& a : all)
        if (a.name != n && !notProgram(a.name) && tagged(a.name) && stem(a.name) == s) return false;
    return true;
}

// What makes two files the same build in two wrappings (app-1.2.tar.gz and app-1.2.zip, or app-1.2-arm64.tar.gz and
// app-arm64.tar.gz): the name without its extension, version and "latest". Other numbers stay: clips-1 isn't clips-2.
QString buildKey(QString n, const QString& tag) {
    static const QRegularExpression ext("\\.(tar\\.gz|tgz|tar\\.xz|txz|tar\\.zst|tzst|tar\\.bz2|tbz2|tar|zip|7z|appimage)$");
    static const QRegularExpression ver("v?\\d+(\\.\\d+)+"), latest("(^|[^a-z])latest([^a-z]|$)"), rest("[^a-z0-9]"), digit("\\d");
    n = n.toLower();
    n.remove(ext);
    const QString v = version::normalize(tag).toLower();
    if (v.contains(digit)) n.replace(QRegularExpression("v?" + QRegularExpression::escape(v)), "-");
    n.remove(ver);
    n.replace(latest, "-");
    n.remove(rest);
    return n;
}

// Between the same build in two wrappings: an AppImage is one file that just starts, a tarball keeps its
// programs' permissions, a zip may not.
int wrapRank(const QString& n) { return isAppImage(n) ? 3 : isArchive(n) ? (has(n, "\\.(zip|7z)$") ? 1 : 2) : 0; }

void dropCopies(QList<Asset>& list, const QString& tag) {
    for (int i = 0; i < list.size(); ++i)
        for (int j = int(list.size()) - 1; j > i; --j) {
            if (buildKey(list[i].name, tag) != buildKey(list[j].name, tag)) continue;
            const int a = wrapRank(list[i].name), b = wrapRank(list[j].name);
            if (a == 0 || b == 0) continue;
            if (b > a || (b == a && list[j].name.size() < list[i].name.size())) list[i] = list[j];
            list.removeAt(j);
        }
}
}

bool namesFrame(const QString& n) { return has(n, kArm64) || has(n, kSteamFrame) || has(n, kFrame); }

bool isArchive(const QString& n) {
    return has(n, "\\.(tar\\.gz|tgz|tar\\.xz|txz|tar\\.zst|tzst|tar\\.bz2|tbz2|tar|zip|7z)$");
}
bool isAppImage(const QString& n) { return has(n, "\\.appimage$"); }
bool isApk(const QString& n) { return has(n, "\\.apk$"); }
bool isExe(const QString& n) { return has(n, "\\.exe$"); }

int assetScore(const QString& n) {
    // Not programs, or not for this machine.
    if (notProgram(n) || has(n, kOtherOsExt) || has(n, kOtherOs)) return -1;
    if (has(n, kX86) || has(n, kArm32)) return -1;
    const bool steamFrame = has(n, kSteamFrame);
    // "…-steamframe.AppImage" names the machine as well as arm64 does.
    if (!has(n, kArm64) && !(steamFrame && isAppImage(n))) return -1;
    if (isAppImage(n) && has(n, kInstallerApp)) return -1;
    // A Quest is arm64 too.
    if (!steamFrame && !has(n, kFrame) && !has(n, "linux") && has(n, "(^|[^a-z])(quest|pico|oculus)([^a-z]|$)")) return -1;
    int s = 0;
    if (has(n, "\\.(tar\\.gz|tgz|tar\\.xz|txz|tar\\.zst|tzst|tar\\.bz2|tbz2|tar)$")) s = 30;
    else if (isAppImage(n)) s = 30;
    else if (has(n, "\\.(zip|7z)$")) s = 20;
    else if (!has(n, "\\.([a-z][a-z0-9]{0,14}|\\d+)$") || has(n, "\\.(arm64|aarch64)$")) s = 10;   // a bare program
    else return -1;
    if (has(n, "linux")) s += 5;
    if (steamFrame) s += 3;
    else if (has(n, kFrame)) s += 2;
    if (has(n, "(^|[^a-z])(beta|nightly|canary)([^a-z]|$)")) s -= 1;   // next to a stable build of the same release
    if (has(n, "framedrop")) s -= 15;   // FrameDrop's own package: the plain tarball is better
    return s;
}

QList<Asset> candidates(const QList<Asset>& assets, const QString& assetRegex, const QString& tag, const QString& like) {
    QList<QPair<int, Asset>> scored;
    if (!assetRegex.isEmpty()) {
        const QRegularExpression re(assetRegex, QRegularExpression::CaseInsensitiveOption);
        for (const auto& a : assets) if (re.isValid() && re.match(a.name).hasMatch()) scored << qMakePair(0, a);
    } else {
        for (const auto& a : assets) if (int s = assetScore(a.name); s >= 0) scored << qMakePair(s, a);
        if (scored.isEmpty())
            for (const auto& a : assets)
                if (neutralArchive(a.name, assets)) scored << qMakePair(has(a.name, kSteamFrame) ? 3 : has(a.name, kFrame) ? 2 : 0, a);
        // What is installed now, in this release's version: updates never change over to another build.
        if (!like.isEmpty()) {
            QList<QPair<int, Asset>> same;
            for (const auto& p : scored) if (buildKey(p.second.name, tag) == buildKey(like, {})) same << p;
            // Both wrappings are there: the one already used.
            const auto wrap = std::find_if(same.begin(), same.end(), [&](const auto& p) { return wrapRank(p.second.name) == wrapRank(like); });
            if (wrap != same.end()) return {wrap->second};
            if (!same.isEmpty()) scored = same;
        }
    }
    std::stable_sort(scored.begin(), scored.end(), [](const auto& x, const auto& y) { return x.first > y.first; });
    QList<Asset> out;
    // With the default pick only the top score counts; lower ones are dropped. A regex keeps all matches.
    for (const auto& p : scored)
        if (!assetRegex.isEmpty() || p.first == scored.first().first) out << p.second;
    if (assetRegex.isEmpty()) dropCopies(out, tag);
    return out;
}

Pick pick(const QList<Release>& releases, const AppOptions& o, const QString& wantTag, bool needAsset, const QString& like) {
    Pick p;
    QRegularExpression exclude;
    if (!o.excludeTagsRegex.isEmpty()) {
        exclude = QRegularExpression(o.excludeTagsRegex);
        if (!exclude.isValid()) { p.error = QStringLiteral("the exclude-tags filter is not a valid pattern"); return p; }
    }
    if (!o.assetRegex.isEmpty() && !QRegularExpression(o.assetRegex).isValid()) {
        p.error = QStringLiteral("the download filter is not a valid pattern");
        return p;
    }
    bool sawEligible = false, passedOver = false;
    for (const auto& r : releases) {
        if (!wantTag.isEmpty()) {
            if (r.tag != wantTag) continue;
        } else {
            if (r.prerelease && !o.includePrereleases) continue;
            if (!o.excludeTagsRegex.isEmpty() && exclude.match(r.tag).hasMatch()) continue;
        }
        sawEligible = true;
        const bool dataOnly = wantTag.isEmpty() && o.assetRegex.isEmpty() && needAsset && has(r.tag, kDataTag);
        const QList<Asset> c = dataOnly ? QList<Asset>{} : candidates(r.assets, o.assetRegex, r.tag, like);
        // A newer release has builds, only none for the Frame: an older archive that doesn't say what it's for isn't one.
        const bool guess = passedOver && o.assetRegex.isEmpty() && wantTag.isEmpty() && needAsset && !c.isEmpty() && !namesFrame(c.first().name);
        if (guess) continue;
        if (c.isEmpty() && needAsset) {
            passedOver = passedOver || (!r.assets.isEmpty() && !dataOnly);
            if (!wantTag.isEmpty() || !o.fallbackToOlderReleases) {
                p.error = QStringLiteral("release %1 has no download for the Frame").arg(r.tag);
                return p;
            }
            continue;
        }
        p.release = r;
        p.candidates = c;
        p.ambiguous = o.assetRegex.isEmpty() ? c.size() > 1 : false;
        return p;
    }
    if (!wantTag.isEmpty()) p.error = QStringLiteral("there is no release %1").arg(wantTag);
    else if (!sawEligible) p.error = releases.isEmpty() ? QStringLiteral("no releases yet") : QStringLiteral("no release matches the filters");
    else p.error = QStringLiteral("no release has a download for the Frame");
    return p;
}

Fit fit(const QString& n) {
    if (notProgram(n)) return Fit::None;
    if (isApk(n)) return Fit::Android;
    if (has(n, "\\.(exe|msi)$")) return Fit::Windows;   // installers are listed, then refused
    if (has(n, kWindows)) return has(n, "\\.(zip|7z)$") ? Fit::Windows : Fit::None;
    if (!isArchive(n) && !isAppImage(n) && has(n, "\\.[a-z0-9]{1,5}$") && !has(n, "\\.(x86_64|aarch64|arm64|bin|run)$"))
        return Fit::None;
    if (has(n, kOtherOs) || has(n, kOtherOsExt) || has(n, kArm32)) return Fit::None;
    if (has(n, kX86) && !has(n, kArm64)) return Fit::X86;
    return Fit::Frame;
}

QString refusal(const QString& n) {
    if (has(n, "\\.msi$") || (isExe(n) && has(n, kInstallerApp)))
        return QStringLiteral("this is a Windows installer, which Frametanium Plus doesn't run; pick a portable build");
    return {};
}

QString filterFor(const QString& name, const QString& tag) {
    static const QRegularExpression digit("\\d");
    const QString v = version::normalize(tag);
    const QString ev = QRegularExpression::escape(v);
    QString re = QRegularExpression::escape(name);
    // The version part matches the next versions too, so updates find the same kind of file.
    const int at = v.contains(digit) ? re.indexOf(ev) : -1;
    if (at >= 0) re.replace(at, ev.size(), "\\d[0-9A-Za-z.+~-]*?");
    return "^" + re + "$";
}

} // namespace ftp::picker

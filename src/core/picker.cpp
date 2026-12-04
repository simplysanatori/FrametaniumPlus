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
const char* kNotProgramName = "sha256sums|checksums|(^|[^a-z])(source|src)([^a-z]|$)|\\.symbols|debug";
const char* kOtherOs = "(^|[^a-z0-9])(win(32|64|dows)?|mac(os)?|osx|darwin|android|ios)([^a-z0-9]|$)";
const char* kOtherOsExt = "\\.(deb|rpm|apk|aab|ipa|exe|msi|dmg|pkg|flatpak)$";
const char* kWindows = "(^|[^a-z0-9])win(32|64|dows)?([^a-z0-9]|$)";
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
    if (!isArchive(n) || notProgram(n) || tagged(n)) return false;
    const QString s = stem(n);
    for (const auto& a : all)
        if (a.name != n && !notProgram(a.name) && tagged(a.name) && stem(a.name) == s) return false;
    return true;
}
}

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
    if (!has(n, kArm64)) return -1;
    if (isAppImage(n) && has(n, kInstallerApp)) return -1;
    int s = 0;
    if (has(n, "\\.(tar\\.gz|tgz|tar\\.xz|txz|tar\\.zst|tzst|tar\\.bz2|tbz2|tar)$")) s = 30;
    else if (isAppImage(n)) s = 30;
    else if (has(n, "\\.(zip|7z)$")) s = 20;
    else if (!has(n, "\\.[a-z0-9]{1,5}$")) s = 10;   // a bare program
    else return -1;
    if (has(n, "linux")) s += 5;
    if (has(n, "framedrop")) s -= 15;   // FrameDrop's own package: the plain tarball is better
    return s;
}

QList<Asset> candidates(const QList<Asset>& assets, const QString& assetRegex) {
    QList<QPair<int, Asset>> scored;
    if (!assetRegex.isEmpty()) {
        const QRegularExpression re(assetRegex, QRegularExpression::CaseInsensitiveOption);
        for (const auto& a : assets) if (re.isValid() && re.match(a.name).hasMatch()) scored << qMakePair(0, a);
    } else {
        for (const auto& a : assets) if (int s = assetScore(a.name); s >= 0) scored << qMakePair(s, a);
        if (scored.isEmpty())
            for (const auto& a : assets) if (neutralArchive(a.name, assets)) scored << qMakePair(0, a);
    }
    std::stable_sort(scored.begin(), scored.end(), [](const auto& x, const auto& y) { return x.first > y.first; });
    QList<Asset> out;
    // With the default pick only the top score counts; lower ones are dropped. A regex keeps all matches.
    for (const auto& p : scored)
        if (!assetRegex.isEmpty() || p.first == scored.first().first) out << p.second;
    return out;
}

Pick pick(const QList<Release>& releases, const AppOptions& o, const QString& wantTag, bool needAsset) {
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
    bool sawEligible = false;
    for (const auto& r : releases) {
        if (!wantTag.isEmpty()) {
            if (r.tag != wantTag) continue;
        } else {
            if (r.prerelease && !o.includePrereleases) continue;
            if (!o.excludeTagsRegex.isEmpty() && exclude.match(r.tag).hasMatch()) continue;
        }
        sawEligible = true;
        const QList<Asset> c = candidates(r.assets, o.assetRegex);
        if (c.isEmpty() && needAsset) {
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

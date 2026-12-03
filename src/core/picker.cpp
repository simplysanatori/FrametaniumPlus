#include "picker.h"
#include <QRegularExpression>
#include <algorithm>

namespace ftp::picker {

namespace {
bool has(const QString& s, const char* re) {
    return QRegularExpression(QString::fromLatin1(re), QRegularExpression::CaseInsensitiveOption).match(s).hasMatch();
}
}

bool isArchive(const QString& n) {
    return has(n, "\\.(tar\\.gz|tgz|tar\\.xz|txz|tar\\.zst|tzst|tar\\.bz2|tbz2|tar|zip|7z)$");
}
bool isAppImage(const QString& n) { return has(n, "\\.appimage$"); }

int assetScore(const QString& n) {
    // Not programs, or not for this machine.
    if (has(n, "\\.(sha256|sha512|sha1|md5|sig|asc|minisig|pem|txt|ya?ml|json|py|desktop|sh|deb|rpm|apk|aab|ipa|exe|msi|dmg|pkg|flatpakref)$")) return -1;
    if (has(n, "sha256sums|checksums|(^|[^a-z])source([^a-z]|$)|\\.symbols|debug")) return -1;
    if (has(n, "(^|[^a-z0-9])(win(32|64|dows)?|mac(os)?|osx|darwin|android|ios)([^a-z0-9]|$)")) return -1;
    if (has(n, "x86[_-]64|amd64|x64|i[36]86|armhf|armv7")) return -1;
    if (!has(n, "arm64|aarch64")) return -1;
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

} // namespace ftp::picker

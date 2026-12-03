// Version strings: normalise, ordered compare, git-describe dev builds (ported from frame-updates).
#pragma once
#include <QString>

namespace ftp::version {

QString normalize(const QString& v);     // trims, drops a leading v/V
bool isDevBuild(const QString& v);       // 1.4.2-115-gaad5eb6e5
QString devBase(const QString& v);       // 1.4.2-115-gaad5eb6e5 -> 1.4.2; others unchanged (normalised)
// <0, 0, >0. Numbers compare as numbers; a release beats its pre-releases (1.0.0 > 1.0.0-beta.1);
// build metadata (+...) is ignored. A dev build compares by its base.
int compare(const QString& a, const QString& b);
inline bool newer(const QString& a, const QString& b) { return compare(a, b) > 0; }

} // namespace ftp::version

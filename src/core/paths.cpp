#include "paths.h"
#include <QDir>
#include <QtGlobal>

namespace ftp {

QString Paths::expand(const QString& p) const {
    if (p == "~") return home;
    if (p.startsWith("~/")) return home + p.mid(1);
    return p;
}

QString Paths::contract(const QString& p) const {
    if (p.startsWith(home + "/")) return "~" + p.mid(home.size());
    return p;
}

Paths Paths::underHome(const QString& h) {
    Paths p;
    p.home = QDir::cleanPath(h);
    p.configDir = p.home + "/.config/frametanium-plus";
    p.dataDir = p.home + "/.local/share/frametanium-plus";
    p.cacheDir = p.home + "/.cache/frametanium-plus";
    p.applications = p.home + "/Applications";
    return p;
}

Paths Paths::fromEnvironment() {
    const QString fake = qEnvironmentVariable("FTPLUS_HOME");
    if (!fake.isEmpty()) return underHome(fake);
    Paths p = underHome(QDir::homePath());
    auto xdg = [](const char* var) { return QDir::cleanPath(qEnvironmentVariable(var)); };
    if (!qEnvironmentVariable("XDG_CONFIG_HOME").isEmpty()) p.configDir = xdg("XDG_CONFIG_HOME") + "/frametanium-plus";
    if (!qEnvironmentVariable("XDG_DATA_HOME").isEmpty()) p.dataDir = xdg("XDG_DATA_HOME") + "/frametanium-plus";
    if (!qEnvironmentVariable("XDG_CACHE_HOME").isEmpty()) p.cacheDir = xdg("XDG_CACHE_HOME") + "/frametanium-plus";
    return p;
}

} // namespace ftp

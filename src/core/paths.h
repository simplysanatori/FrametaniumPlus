// Where Plus keeps its files. FTPLUS_HOME replaces $HOME for everything (tests use a temp dir);
// XDG_CONFIG_HOME / XDG_DATA_HOME / XDG_CACHE_HOME are honoured when FTPLUS_HOME is not set.
#pragma once
#include <QString>

namespace ftp {

struct Paths {
    QString home;          // ~ for expanding user paths
    QString configDir;     // ~/.config/frametanium-plus
    QString dataDir;       // ~/.local/share/frametanium-plus
    QString cacheDir;      // ~/.cache/frametanium-plus
    QString applications;  // ~/Applications

    QString appsFile() const { return configDir + "/apps.json"; }
    QString settingsFile() const { return configDir + "/settings.json"; }
    QString githubTokenFile() const { return configDir + "/github-token"; }
    QString sgdbKeyFile() const { return configDir + "/steamgriddb-key"; }
    QString stateFile() const { return dataDir + "/state.json"; }
    QString lockFile() const { return dataDir + "/lock"; }
    QString iconsDir() const { return dataDir + "/icons"; }
    QString logsDir() const { return dataDir + "/logs"; }
    QString httpCacheDir() const { return cacheDir + "/http"; }
    QString workDir() const { return cacheDir + "/work"; }

    // "~/x" -> home + "/x"; other paths unchanged.
    QString expand(const QString& p) const;
    // home-relative paths go back to "~/..." (for config we write).
    QString contract(const QString& p) const;

    static Paths fromEnvironment();
    static Paths underHome(const QString& home);
};

} // namespace ftp

// Steam library entries. The real one talks to Steam's CEF port (cef.h); blocking, worker threads only.
#pragma once
#include "../types.h"
#include <QByteArray>
#include <optional>

namespace ftp {

struct CompatTool { QString name; QString display; };   // strToolName (proton_experimental), strDisplayName
// The newest numbered Proton by its display name, else Proton Experimental, else any other Proton; empty if none.
QString pickProton(const QList<CompatTool>& tools);

class SteamLibrary {
public:
    virtual ~SteamLibrary() = default;
    // Finds an entry by the known appid, then exe, then name; adds one when none. Name, exe and start folder
    // are set after a short delay and the name is read back. vr: SetShortcutIsVR.
    virtual bool ensureShortcut(const QString& name, const QString& exe, const QString& startDir, bool vr,
                                SteamAppId& appid, QString* error, std::optional<SteamAppId> known = {}) = 0;
    virtual std::optional<SteamAppId> findShortcut(const QString& exe, const QString& name, QString* error,
                                                   std::optional<SteamAppId> known = {}) = 0;
    virtual bool removeShortcut(SteamAppId appid, QString* error) = 0;
    // png or jpeg only. Icon goes through setIcon with a file.
    virtual bool setArtwork(SteamAppId appid, ArtKind kind, const QByteArray& data, const QString& mime, QString* error) = 0;
    virtual bool setIcon(SteamAppId appid, const QString& iconPath, QString* error) = 0;
    // The compatibility tools Steam offers for this entry (for an .exe: its Proton versions).
    virtual std::optional<QList<CompatTool>> compatTools(SteamAppId appid, QString* error) = 0;
    // Runs the entry through `tool` (lepton, proton_...; empty = none) with these launch options.
    virtual bool setCompatTool(SteamAppId appid, const QString& tool, const QString& launchOptions, QString* error) = 0;
};

} // namespace ftp

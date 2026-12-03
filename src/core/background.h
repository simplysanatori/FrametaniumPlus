// Background updates: a systemd user timer that runs `run.sh --background` after the Frame starts and every
// 6 hours. One timer for whichever copy (normal or Dev) set it last.
#pragma once
#include <QString>

namespace ftp::background {

QString unitDir();                                // $XDG_CONFIG_HOME/systemd/user
QString serviceText(const QString& appDir);       // runs appDir/run.sh --background
QString timerText();
// mode off removes the units; check/install writes them for appDir and turns the timer on. Empty = done,
// else what went wrong. appDir must be an installed copy (it has run.sh).
QString apply(const QString& mode, const QString& appDir);
// Removes the units only if they run this copy (uninstalling the Dev copy leaves the normal one's timer).
QString removeIfOurs(const QString& appDir);
// The service exits with this to be tried again in 15 minutes (no network yet, or a game is running).
constexpr int kTryLater = 75;

} // namespace ftp::background

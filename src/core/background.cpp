#include "background.h"
#include "fileutil.h"
#include "install/kinds.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>

namespace ftp::background {

namespace {
const QString kName = QStringLiteral("frametanium-plus-background");

QString systemctl(const QStringList& args) {
    QProcess p;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    if (const QString dir = install::userBusDir(env.value("XDG_RUNTIME_DIR")); !dir.isEmpty()) env.insert("XDG_RUNTIME_DIR", dir);
    p.setProcessEnvironment(env);
    p.start(qEnvironmentVariable("FTPLUS_SYSTEMCTL", QStringLiteral("systemctl")), QStringList{"--user"} + args);
    if (!p.waitForFinished(20000)) return QStringLiteral("systemctl didn't answer");
    if (p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0)
        return QString::fromLocal8Bit(p.readAllStandardError()).trimmed().section('\n', 0, 0);
    return {};
}
} // namespace

QString unitDir() {
    // FTPLUS_HOME (tests, a second copy) wins, like everywhere else.
    const QString home = qEnvironmentVariable("FTPLUS_HOME");
    QString base = home.isEmpty() ? qEnvironmentVariable("XDG_CONFIG_HOME") : home + "/.config";
    if (base.isEmpty()) base = QDir::homePath() + "/.config";
    return base + "/systemd/user";
}

QString serviceText(const QString& appDir) {
    return QStringLiteral(
               "[Unit]\n"
               "Description=Frametanium Plus: check for updates in the background\n"
               "\n"
               "[Service]\n"
               "Type=oneshot\n"
               "ExecStart=\"%1/run.sh\" --background\n"
               "# No network yet, or a game is running: try again in 15 minutes.\n"
               "RestartForceExitStatus=%2\n"
               "RestartSec=15min\n"
               "TimeoutStartSec=2h\n"
               "Nice=19\n"
               "IOSchedulingClass=idle\n")
        .arg(appDir)
        .arg(kTryLater);
}

QString timerText() {
    return QStringLiteral(
        "[Unit]\n"
        "Description=Frametanium Plus: after the Frame starts, then every 6 hours\n"
        "\n"
        "[Timer]\n"
        "OnStartupSec=3min\n"
        "OnUnitActiveSec=6h\n"
        "RandomizedDelaySec=10min\n"
        "\n"
        "[Install]\n"
        "WantedBy=timers.target\n");
}

QString apply(const QString& mode, const QString& appDir) {
    const QString dir = unitDir();
    const QString service = dir + "/" + kName + ".service", timer = dir + "/" + kName + ".timer";
    if (mode != "check" && mode != "install") {
        if (!QFile::exists(timer) && !QFile::exists(service)) return {};
        systemctl({"disable", "--now", kName + ".timer"});   // fine if it was never on
        QFile::remove(timer);
        QFile::remove(service);
        return systemctl({"daemon-reload"});
    }
    if (!QFileInfo(appDir + "/run.sh").isExecutable()) return QStringLiteral("only an installed copy can run in the background");
    if (!QDir().mkpath(dir)) return QStringLiteral("can't create ") + dir;
    if (!atomicWrite(service, serviceText(appDir).toUtf8()) || !atomicWrite(timer, timerText().toUtf8()))
        return QStringLiteral("can't write the timer in ") + dir;
    if (QString e = systemctl({"daemon-reload"}); !e.isEmpty()) return e;
    return systemctl({"enable", "--now", kName + ".timer"});
}

QString removeIfOurs(const QString& appDir) {
    QFile f(unitDir() + "/" + kName + ".service");
    if (!f.open(QIODevice::ReadOnly)) return {};
    if (!QString::fromUtf8(f.readAll()).contains("\"" + appDir + "/run.sh\"")) return {};
    f.close();
    return apply(QStringLiteral("off"), appDir);
}

} // namespace ftp::background

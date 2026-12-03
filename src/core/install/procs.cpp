#include "procs.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <unistd.h>

namespace ftp::procs {

namespace {
QString readLink(const QString& p) {
    QString t = QFileInfo(p).symLinkTarget();
    if (t.endsWith(" (deleted)")) t.chop(10);
    return t;
}
// Wine paths (Z:\home\x or \\?\unix\...) -> /home/x
QString unixish(QString a) {
    if (a.size() > 2 && a[1] == ':' && (a[0] == 'Z' || a[0] == 'z')) a = a.mid(2);
    a.replace('\\', '/');
    return a;
}
bool under(const QString& p, const QString& root) {
    return !p.isEmpty() && !root.isEmpty() && (p == root || p.startsWith(root + "/"));
}
QString base(const QString& a) { return a.section('/', -1); }
// An argument that names a program run by an interpreter or Wine (python3 /x/app.py, wine Z:\\x\\trl.exe):
// near the front, a path or an .exe, never shell code or a plain word (timeout 900 plus --install galaxyframe).
bool programArg(const QString& a, int i) {
    static const QRegularExpression shell("[;|&$<>()`]"), space("\\s");
    const bool exe = a.endsWith(".exe", Qt::CaseInsensitive);
    return i < 4 && (exe || a.contains('/')) && !a.contains(shell) && (exe || !a.contains(space));
}
}

std::optional<Running> find(const QStringList& pathsIn, const QStringList& names) {
    QStringList paths;
    for (const QString& p : pathsIn) {
        if (p.isEmpty()) continue;
        QString c = QDir::cleanPath(p);
        paths << c;
        const QString real = QFileInfo(c).canonicalFilePath();
        if (!real.isEmpty() && real != c) paths << real;
    }
    QSet<QString> want, want15;
    for (const QString& n : names) if (!n.isEmpty()) { want << n; want15 << n.left(15); }
    const QString self = QString::number(::getpid());

    for (const QString& pid : QDir("/proc").entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        bool num = false;
        pid.toInt(&num);
        if (!num || pid == self) continue;
        const QString d = "/proc/" + pid;
        const QString exe = readLink(d + "/exe");
        const QString cwd = readLink(d + "/cwd");
        QFile cf(d + "/cmdline");
        QStringList args;
        if (cf.open(QIODevice::ReadOnly))
            for (const QByteArray& a : cf.readAll().split('\0')) if (!a.isEmpty()) args << unixish(QString::fromLocal8Bit(a));
        QString comm;
        QFile commf(d + "/comm");
        if (commf.open(QIODevice::ReadOnly)) comm = QString::fromLocal8Bit(commf.readAll()).trimmed();
        if (exe.isEmpty() && args.isEmpty()) continue;   // kernel thread or not ours

        const QString shown = !comm.isEmpty() ? comm : base(exe);
        for (const QString& root : paths) {
            if (under(exe, root) || under(cwd, root)) return Running{pid.toInt(), shown};
            for (const QString& a : args) if (under(a, root)) return Running{pid.toInt(), shown};
        }
        if (!want.isEmpty()) {
            if (want15.contains(comm) || want.contains(base(exe))) return Running{pid.toInt(), shown};
            for (int i = 0; i < args.size(); ++i)
                if (programArg(args[i], i) && want.contains(base(args[i]))) return Running{pid.toInt(), base(args[i])};
        }
    }
    return std::nullopt;
}

std::optional<QString> steamGameRunning() {
    const QString self = QString::number(::getpid());
    for (const QString& pid : QDir("/proc").entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (pid == self) continue;
        QFile cf("/proc/" + pid + "/cmdline");
        if (!cf.open(QIODevice::ReadOnly)) continue;
        const QList<QByteArray> args = cf.readAll().split('\0');
        if (!args.contains("SteamLaunch")) continue;
        bool ours = false;
        QString appId;
        for (const QByteArray& a : args) {
            if (a.contains("frametanium-plus")) ours = true;
            if (a.startsWith("AppId=")) appId = QString::fromLatin1(a);
        }
        if (!ours) return appId.isEmpty() ? QStringLiteral("a game") : appId;
    }
    return std::nullopt;
}

} // namespace ftp::procs

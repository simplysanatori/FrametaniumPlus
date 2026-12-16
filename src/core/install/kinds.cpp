#include "kinds.h"
#include "../fileutil.h"
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QElapsedTimer>
#include <QProcess>
#include <QRegularExpression>
#include <QThread>
#include <csignal>
#include <unistd.h>

namespace ftp::install {

// ---- installer ----

QString userBusDir(const QString& runtimeDir, const QString& usual) {
    // Desktop Mode gives its programs a runtime folder of their own without the user's bus, where systemctl --user
    // can't work. The usual folder has it.
    const QString dir = usual.isEmpty() ? QStringLiteral("/run/user/%1").arg(::getuid()) : usual;
    if (!runtimeDir.isEmpty() && QFileInfo::exists(runtimeDir + "/bus")) return runtimeDir;
    return QFileInfo::exists(dir + "/bus") ? dir : runtimeDir;
}

QProcessEnvironment cleanEnv(const QString& srcRoot, const QString& homeOverride) {
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    for (const QString& k : env.keys()) {
        if (k == "LD_LIBRARY_PATH" || k == "LD_PRELOAD" || k == "ENABLE_GAMESCOPE_WSI" || k.startsWith("STEAM_RUNTIME") ||
            k.startsWith("FTPLUS_") || k == "GITHUB_TOKEN" || k == "GH_TOKEN")
            env.remove(k);
    }
    env.insert("XDG_RUNTIME_DIR", userBusDir(env.value("XDG_RUNTIME_DIR")));
    if (env.value("XDG_RUNTIME_DIR").isEmpty()) env.remove("XDG_RUNTIME_DIR");
    env.insert("FRAMETANIUM_PLUS", "1");
    env.insert("FRAME_UPDATES_SRC", srcRoot);
    if (!homeOverride.isEmpty()) env.insert("HOME", homeOverride);
    return env;
}

QString findInstallScript(const QString& root) {
    auto at = [&](const QString& dir, const QString& name) -> QString {
        for (const QFileInfo& fi : QDir(root + dir).entryInfoList(QDir::Files))
            if (!fi.isSymLink() && fi.fileName().compare(name, Qt::CaseInsensitive) == 0) return fi.absoluteFilePath();
        return {};
    };
    for (const char* dir : {"", "/bin", "/steam-frame", "/frame", "/contrib", "/scripts"})
        if (const QString f = at(QString::fromLatin1(dir), "install.sh"); !f.isEmpty()) return f;
    // install-banjovr.sh, install-on-frame.sh: the only one of its kind at the top.
    QStringList named;
    static const QRegularExpression re("^install[-_].+\\.sh$", QRegularExpression::CaseInsensitiveOption);
    for (const QFileInfo& fi : QDir(root).entryInfoList(QDir::Files))
        if (!fi.isSymLink() && re.match(fi.fileName()).hasMatch()) named << fi.absoluteFilePath();
    if (named.size() == 1) return named.first();
    return named.isEmpty() ? at({}, "setup.sh") : QString();
}

QString firstLines(const QString& path, int n) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    if (f.peek(4) == "\x7f" "ELF") return QStringLiteral("(a compiled program, not a script)");
    QStringList out;
    while (out.size() < n && !f.atEnd()) out << QString::fromUtf8(f.readLine(4096)).trimmed();
    return out.join('\n');
}

RunResult runInstaller(const QString& script, const QString& srcRoot, const QString& logFile, int timeoutMs,
                       const std::function<bool()>& cancelled, const QString& homeOverride, const QStringList& args) {
    RunResult res;
    QDir().mkpath(QFileInfo(logFile).absolutePath());
    QProcess p;
    // A script goes through bash; a compiled installer (framecorder-setup) runs itself.
    QFile sf(script);
    const bool program = sf.open(QIODevice::ReadOnly) && sf.peek(4) == "\x7f" "ELF";
    sf.close();
    if (program) {
        QFile::setPermissions(script, QFile::permissions(script) | QFileDevice::ExeOwner);
        p.setProgram(script);
        p.setArguments(args);
    } else {
        p.setProgram("/bin/bash");
        p.setArguments(QStringList{script} + args);
    }
    p.setWorkingDirectory(srcRoot);
    p.setProcessEnvironment(cleanEnv(srcRoot, homeOverride));
    p.setStandardInputFile(QProcess::nullDevice());
    p.setStandardOutputFile(logFile, QIODevice::Append);
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.setChildProcessModifier([] { ::setsid(); });
    p.start();
    if (!p.waitForStarted(10000)) {
        res.error = QStringLiteral("could not start its installer");
        return res;
    }
    const qint64 pid = p.processId();
    QElapsedTimer t;
    t.start();
    auto killGroup = [&] {
        ::kill(-pid_t(pid), SIGTERM);
        if (!p.waitForFinished(3000)) {
            ::kill(-pid_t(pid), SIGKILL);
            p.waitForFinished(3000);
        }
    };
    while (!p.waitForFinished(200)) {
        if (cancelled && cancelled()) { res.cancelled = true; killGroup(); res.error = "cancelled"; return res; }
        if (t.elapsed() > timeoutMs) { res.timedOut = true; killGroup(); res.error = "its installer took too long and was stopped"; return res; }
    }
    res.exitCode = p.exitCode();
    res.ok = p.exitStatus() == QProcess::NormalExit && res.exitCode == 0;
    if (!res.ok) res.error = QStringLiteral("its installer failed (exit %1)").arg(res.exitCode);
    return res;
}

// ---- AppImage / program ----

bool swapProgram(const QString& downloaded, const QString& dest, QString* error) {
    auto fail = [&](const QString& m) { if (error) *error = m; return false; };
    QDir().mkpath(QFileInfo(dest).absolutePath());
    const QString tmp = dest + ".new";
    QFile::remove(tmp);
    if (!QFile::copy(downloaded, tmp)) return fail("cannot write " + tmp);
    QFile::setPermissions(tmp, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner | QFileDevice::ReadGroup |
                                   QFileDevice::ExeGroup | QFileDevice::ReadOther | QFileDevice::ExeOther);
    {
        QFile f(tmp);
        if (f.open(QIODevice::ReadWrite)) { ::fsync(f.handle()); f.close(); }
    }
    const QByteArray d = QFile::encodeName(dest), o = QFile::encodeName(dest + ".old"), n = QFile::encodeName(tmp);
    if (QFileInfo::exists(dest) && ::rename(d.constData(), o.constData()) != 0) return fail("cannot keep the old " + dest);
    if (::rename(n.constData(), d.constData()) != 0) {
        ::rename(o.constData(), d.constData());
        return fail("cannot replace " + dest);
    }
    return true;
}

bool rollbackProgram(const QString& dest, QString* error) {
    if (!QFileInfo::exists(dest + ".old")) { if (error) *error = "there is no previous version"; return false; }
    const QByteArray d = QFile::encodeName(dest), o = QFile::encodeName(dest + ".old"), t = QFile::encodeName(dest + ".swap");
    if (::rename(d.constData(), t.constData()) != 0 || ::rename(o.constData(), d.constData()) != 0 ||
        ::rename(t.constData(), o.constData()) != 0) {
        if (error) *error = "cannot swap " + dest;
        return false;
    }
    return true;
}

// ---- library app ----

QString safeVersionDir(const QString& version) {
    QString v = version.trimmed();
    v.replace(QRegularExpression("[^A-Za-z0-9._+-]"), "_");
    if (v.isEmpty() || v == "." || v == ".." || v == "current" || v.startsWith('.')) return {};
    return v;
}

// The ELF machine of a program (EXEC or DYN), 0 when it isn't one.
static int elfMachine(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return 0;
    const QByteArray h = f.read(20);
    if (h.size() < 20 || !h.startsWith("\x7f" "ELF")) return 0;
    const bool le = h[5] == 1;
    const int machine = le ? (uchar(h[18]) | uchar(h[19]) << 8) : (uchar(h[19]) | uchar(h[18]) << 8);
    const int type = le ? (uchar(h[16]) | uchar(h[17]) << 8) : (uchar(h[17]) | uchar(h[16]) << 8);
    return type == 2 || type == 3 ? machine : 0;
}

bool isElfAarch64(const QString& path) { return elfMachine(path) == 183; }   // EM_AARCH64

QStringList findPrograms(const QString& root) {
    static const QRegularExpression notLauncher("^(un)?install([-_.]|$)|^(get|setup|update|build|copy)[-_.]");
    QStringList plain, out, x86;   // x86-64 ones (they run through FEX) only when nothing native is there
    QDirIterator it(root, QDir::Files | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QFileInfo fi(it.next());
        if (fi.isSymLink()) continue;
        if (!fi.isExecutable()) {
            // A zip made on Windows has no permissions: its arm64 programs still count when nothing else does.
            static const QRegularExpression program("^[^.]+$|\\.(arm64|aarch64|bin|elf)$", QRegularExpression::CaseInsensitiveOption);
            if (program.match(fi.fileName()).hasMatch() && isElfAarch64(fi.absoluteFilePath())) plain << QDir(root).relativeFilePath(fi.absoluteFilePath());
            continue;
        }
        const QString rel = QDir(root).relativeFilePath(fi.absoluteFilePath());
        const QString n = fi.fileName().toLower();
        if (n.endsWith(".so") || n.contains(".so.")) continue;
        const int machine = elfMachine(fi.absoluteFilePath());
        if (machine == 183) out << rel;
        else if (machine == 62) x86 << rel;   // EM_X86_64
        else if (!rel.contains('/') && n.endsWith(".sh") && !notLauncher.match(n).hasMatch()) out << rel;
    }
    if (out.isEmpty()) out = plain;
    if (out.isEmpty()) out = x86;
    out.sort();
    return out;
}

QString mainProgram(const QStringList& found, const QStringList& names) {
    if (found.size() == 1) return found.first();
    // Its own launcher at the top, then the program named like the app.
    for (const char* n : {"run.sh", "launch.sh", "start.sh"})
        if (found.contains(QLatin1String(n))) return QString::fromLatin1(n);
    QStringList scripts;   // LAUNCH-STEAM-FRAME.sh: the only script next to the programs
    for (const QString& f : found) if (!f.contains('/') && f.endsWith(".sh", Qt::CaseInsensitive)) scripts << f;
    if (scripts.size() == 1) return scripts.first();
    auto plain = [](QString s) { return s.toLower().remove(QRegularExpression("[^a-z0-9]")); };
    for (const QString& want : names) {
        if (plain(want).size() < 3) continue;
        QStringList hits;
        for (const QString& f : found)
            if (plain(f.section('/', -1).remove(QRegularExpression("\\.(sh|appimage)$", QRegularExpression::CaseInsensitiveOption))) == plain(want)) hits << f;
        // The same name at the top and deeper down (App, bin/app): the top one starts it.
        std::stable_sort(hits.begin(), hits.end(), [](const QString& a, const QString& b) { return a.count('/') < b.count('/'); });
        if (hits.size() == 1 || (hits.size() > 1 && hits[0].count('/') < hits[1].count('/'))) return hits.first();
    }
    return {};
}

bool validProgram(const QString& p) {
    if (p.isEmpty() || p.startsWith('/')) return false;
    for (QChar c : p) if (c.unicode() < 0x20 || c.unicode() == 0x7f) return false;
    for (const QString& part : p.split('/')) if (part == ".." || part.isEmpty()) return false;
    return true;
}

static QString shQuote(const QString& s) {
    QString q = s;
    q.replace('\'', "'\\''");
    return "'" + q + "'";
}

QByteArray launcherScript(const QString& program) {
    const QString prog = program.isEmpty() ? QStringLiteral("run.sh") : program;
    const QString dir = prog.contains('/') ? prog.section('/', 0, -2) : QStringLiteral(".");
    const QString file = prog.section('/', -1);
    QString s;
    s += "#!/bin/sh\n";
    s += "# Made by Frametanium Plus: starts the current version.\n";
    s += "D=\"$(dirname \"$(readlink -f \"$0\")\")/current\"\n";
    s += "cd \"$D\"/" + shQuote(dir) + " || exit 1\n";
    s += "exec ./" + shQuote(file) + " \"$@\"\n";
    return s.toUtf8();
}

QString currentVersionDir(const QString& appDir) {
    const QFileInfo fi(appDir + "/current");
    if (!fi.isSymLink()) return {};
    return QFileInfo(fi.symLinkTarget()).fileName();
}

bool switchCurrent(const QString& appDir, const QString& versionDir, QString* error) {
    const QByteArray tmp = QFile::encodeName(appDir + "/.current.new"), cur = QFile::encodeName(appDir + "/current");
    ::unlink(tmp.constData());
    if (::symlink(QFile::encodeName(versionDir).constData(), tmp.constData()) != 0 || ::rename(tmp.constData(), cur.constData()) != 0) {
        ::unlink(tmp.constData());
        if (error) *error = "cannot switch to " + versionDir;
        return false;
    }
    return true;
}

static QStringList manifestOf(const QString& dir) {
    QByteArray b;
    if (!readFile(dir + "/.ftplus-manifest", b)) return {};
    return QString::fromUtf8(b).split('\n', Qt::SkipEmptyParts);
}

static QStringList listFiles(const QString& dir) {
    QStringList out;
    QDirIterator it(dir, QDir::Files | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext()) out << QDir(dir).relativeFilePath(it.next());
    out.sort();
    return out;
}

static bool copyTree(const QString& from, const QString& to) {
    QDir().mkpath(to);
    QDirIterator it(from, QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QFileInfo fi(it.next());
        const QString dst = to + "/" + QDir(from).relativeFilePath(fi.absoluteFilePath());
        if (fi.isSymLink()) {
            if (::symlink(QFile::encodeName(QFile::symLinkTarget(fi.absoluteFilePath())).constData(), QFile::encodeName(dst).constData()) != 0) {
                // keep the raw link text
                const QByteArray raw = QFile::encodeName(fi.absoluteFilePath());
                char buf[4096];
                ssize_t n = ::readlink(raw.constData(), buf, sizeof buf - 1);
                if (n < 0) return false;
                buf[n] = 0;
                if (::symlink(buf, QFile::encodeName(dst).constData()) != 0) return false;
            }
        } else if (fi.isDir()) {
            if (!QDir().mkpath(dst)) return false;
        } else {
            QDir().mkpath(QFileInfo(dst).absolutePath());
            if (!QFile::copy(fi.absoluteFilePath(), dst)) return false;
        }
    }
    return true;
}

bool placeVersion(const QString& staging, const QString& appDir, const QString& versionDir, QString* error) {
    auto fail = [&](const QString& m) { if (error) *error = m; return false; };
    QDir().mkpath(appDir);
    const QString target = appDir + "/" + versionDir;
    if (QFileInfo::exists(target) && !QDir(target).removeRecursively()) return fail("cannot replace " + target);
    const QStringList releaseFiles = listFiles(staging);
    if (::rename(QFile::encodeName(staging).constData(), QFile::encodeName(target).constData()) != 0) {
        if (!copyTree(staging, target)) { QDir(target).removeRecursively(); return fail("cannot place the new version"); }
    }
    // User files in the current version (not in its release manifest) come along.
    const QString cur = currentVersionDir(appDir);
    if (!cur.isEmpty() && cur != versionDir) {
        const QString curDir = appDir + "/" + cur;
        const QStringList oldRelease = manifestOf(curDir);
        if (!oldRelease.isEmpty()) {
            const QSet<QString> known(oldRelease.begin(), oldRelease.end());
            for (const QString& rel : listFiles(curDir)) {
                if (rel == ".ftplus-manifest" || known.contains(rel)) continue;
                const QString dst = target + "/" + rel;
                if (QFileInfo::exists(dst)) continue;
                QDir().mkpath(QFileInfo(dst).absolutePath());
                QFile::copy(curDir + "/" + rel, dst);
            }
        }
    }
    atomicWrite(target + "/.ftplus-manifest", releaseFiles.join('\n').toUtf8() + "\n");
    return true;
}

void pruneVersions(const QString& appDir, const QStringList& keep) {
    const QString cur = currentVersionDir(appDir);
    for (const QFileInfo& fi : QDir(appDir).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden)) {
        if (fi.isSymLink() || fi.fileName() == cur || keep.contains(fi.fileName())) continue;
        QDir(fi.absoluteFilePath()).removeRecursively();
    }
}

// ---- Windows ----

QStringList findWindowsPrograms(const QString& root) {
    static const QRegularExpression notIt("(^|[^a-z])(setup|install(er)?|unins\\d*|uninstall(er)?)([^a-z]|$)|crash|redist",
                                          QRegularExpression::CaseInsensitiveOption);
    QStringList out;
    for (const QFileInfo& fi : QDir(root).entryInfoList({"*.exe", "*.EXE", "*.Exe"}, QDir::Files))
        if (!fi.isSymLink() && !notIt.match(fi.fileName()).hasMatch()) out << fi.fileName();
    out.removeDuplicates();
    out.sort();
    return out;
}

// ---- Android ----

bool leptonInstalled(const QString& home) {
    return QFileInfo(home + "/.local/share/Steam/steamapps/common/Lepton/lepton").isExecutable();
}

QByteArray leptonLauncherScript() {
    return "#!/bin/sh\n"
           "# Made by Frametanium Plus: Steam starts the app through Lepton with this in front.\n"
           "# Lepton shows Android's home screen before the app; this turns it off inside the app's container.\n"
           "ADB=/usr/lib/android-sdk/platform-tools/adb\n"
           "[ -x \"$ADB\" ] || ADB=$(command -v adb)\n"
           "if [ -n \"$ADB\" ]; then\n"
           "    (\n"
           "        unset LD_PRELOAD\n"
           "        for _ in $(seq 1 240); do\n"
           "            sleep 0.5\n"
           "            timeout 5 \"$ADB\" connect localhost:5555\n"
           "            timeout 5 \"$ADB\" -s localhost:5555 shell pm list packages com.android.launcher3 | grep -q launcher3 || continue\n"
           "            timeout 10 \"$ADB\" -s localhost:5555 shell pm disable-user --user 0 com.android.launcher3 | grep -qi disabled && exit 0\n"
           "        done\n"
           "    ) </dev/null >/dev/null 2>&1 &\n"
           "fi\n"
           "exec \"$@\"\n";
}

} // namespace ftp::install

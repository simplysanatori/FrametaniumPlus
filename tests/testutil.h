// Shared test helpers: a temp FTPLUS_HOME, fixtures, small tarballs.
#pragma once
#include "core/fileutil.h"
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QTemporaryDir>

#ifndef FTPLUS_FIXTURES
#define FTPLUS_FIXTURES "tests/fixtures"
#endif

inline QByteArray fixture(const QString& rel) {
    QFile f(QStringLiteral(FTPLUS_FIXTURES) + "/" + rel);
    if (!f.open(QIODevice::ReadOnly)) qFatal("missing fixture %s", qPrintable(rel));
    return f.readAll();
}

inline void writeText(const QString& path, const QByteArray& text, bool exec = false) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    f.open(QIODevice::WriteOnly | QIODevice::Truncate);
    f.write(text);
    f.close();
    if (exec) f.setPermissions(f.permissions() | QFileDevice::ExeOwner | QFileDevice::ExeUser);
}

// A fake aarch64 ELF header: enough for the program finder.
inline QByteArray fakeAarch64Elf() {
    QByteArray h(64, '\0');
    h[0] = 0x7f; h[1] = 'E'; h[2] = 'L'; h[3] = 'F'; h[4] = 2; h[5] = 1; h[6] = 1;
    h[16] = 2; h[18] = char(183);
    return h;
}

// tar -czf out -C dir . (system tar: test input only)
inline bool makeTarGz(const QString& dir, const QString& out, const QStringList& members = {"."}) {
    QProcess p;
    p.start("tar", QStringList{"-czf", out, "-C", dir} + members);
    return p.waitForFinished(20000) && p.exitCode() == 0;
}

// Points FTPLUS_HOME at a fresh temp dir for one test.
struct TempHome {
    QTemporaryDir dir;
    TempHome() {
        qputenv("FTPLUS_HOME", dir.path().toUtf8());
        qunsetenv("FTPLUS_GITHUB_TOKEN");
    }
    ~TempHome() { qunsetenv("FTPLUS_HOME"); }
    QString path() const { return dir.path(); }
};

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
        // Dead endpoints unless a test points them at its fakes: never the real Steam, GitHub or SteamGridDB.
        qputenv("STEAM_CEF_PORT", "1");
        qputenv("FTPLUS_GITHUB_API", "http://127.0.0.1:1");
        qputenv("FTPLUS_GITHUB_WEB", "http://127.0.0.1:1");
        qputenv("FTPLUS_SGDB_API", "http://127.0.0.1:1");
        qputenv("FTPLUS_AWESOME_URL", "http://127.0.0.1:1/README.md");
        qputenv("FTPLUS_HOST_BASE", "*=http://127.0.0.1:1");   // GitLab and Forgejo hosts
    }
    ~TempHome() { qputenv("FTPLUS_HOME", "/nonexistent/ftplus-test-home"); }
    QString path() const { return dir.path(); }
};

#include <archive.h>
#include <archive_entry.h>
#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

// One archive member for makeArchive: a file (data), a dir (dir=true) or a symlink (link set).
struct Member {
    QString name;
    QByteArray data;
    bool exec = false;
    bool dir = false;
    QString link;
    QString hardlink;
};

// Writes a .tar.gz or .zip (by extension) with exactly these members.
inline bool makeArchive(const QString& out, const QList<Member>& members) {
    struct archive* a = archive_write_new();
    if (out.endsWith(".zip")) archive_write_set_format_zip(a);
    else { archive_write_add_filter_gzip(a); archive_write_set_format_pax_restricted(a); }
    if (archive_write_open_filename(a, QFile::encodeName(out).constData()) != ARCHIVE_OK) return false;
    for (const Member& m : members) {
        struct archive_entry* e = archive_entry_new();
        archive_entry_set_pathname(e, m.name.toUtf8().constData());
        if (m.dir) { archive_entry_set_filetype(e, AE_IFDIR); archive_entry_set_perm(e, 0755); }
        else if (!m.link.isEmpty()) { archive_entry_set_filetype(e, AE_IFLNK); archive_entry_set_perm(e, 0777); archive_entry_set_symlink(e, m.link.toUtf8().constData()); }
        else if (!m.hardlink.isEmpty()) { archive_entry_set_filetype(e, AE_IFREG); archive_entry_set_perm(e, 0644); archive_entry_set_hardlink(e, m.hardlink.toUtf8().constData()); }
        else { archive_entry_set_filetype(e, AE_IFREG); archive_entry_set_perm(e, m.exec ? 0755 : 0644); archive_entry_set_size(e, m.data.size()); }
        archive_write_header(a, e);
        if (m.link.isEmpty() && m.hardlink.isEmpty() && !m.dir) archive_write_data(a, m.data.constData(), size_t(m.data.size()));
        archive_entry_free(e);
    }
    archive_write_close(a);
    archive_write_free(a);
    return true;
}

inline QByteArray readBytes(const QString& path) {
    QFile f(path);
    f.open(QIODevice::ReadOnly);
    return f.readAll();
}

inline QString sha256Hex(const QByteArray& b) { return QString::fromLatin1(QCryptographicHash::hash(b, QCryptographicHash::Sha256).toHex()); }

// A GitHub release JSON object with assets served by the fake server under /dl/.
struct FakeAsset { QString name; QByteArray data; bool digest = true; QString badDigest; };
inline QJsonObject releaseJson(const QString& base, const QString& tag, const QList<FakeAsset>& assets, bool pre = false) {
    QJsonArray as;
    for (const auto& a : assets) {
        QJsonObject o{{"name", a.name}, {"size", double(a.data.size())},
                      {"browser_download_url", base + "/dl/" + tag + "/" + a.name}};
        if (!a.badDigest.isEmpty()) o["digest"] = "sha256:" + a.badDigest;
        else if (a.digest) o["digest"] = "sha256:" + sha256Hex(a.data);
        else o["digest"] = QJsonValue::Null;
        as.append(o);
    }
    return QJsonObject{{"tag_name", tag}, {"name", tag}, {"draft", false}, {"prerelease", pre},
                       {"published_at", "2026-12-01T10:00:00Z"}, {"body", "notes for " + tag}, {"assets", as}};
}

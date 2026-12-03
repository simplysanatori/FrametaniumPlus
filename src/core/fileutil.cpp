#include "fileutil.h"
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QMutex>
#include <QThread>
#include <cerrno>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

namespace ftp {

bool atomicWrite(const QString& path, const QByteArray& data, int mode, QString* error) {
    auto fail = [&](const QString& why) { if (error) *error = why + ": " + path; return false; };
    QFileInfo fi(path);
    const QString dir = fi.absolutePath();
    if (!QDir().mkpath(dir)) return fail("cannot make the folder");
    QByteArray tmpl = QFile::encodeName(dir + "/." + fi.fileName() + ".XXXXXX");
    int fd = ::mkstemp(tmpl.data());
    if (fd < 0) return fail("cannot write");
    const QString tmp = QFile::decodeName(tmpl);
    qint64 done = 0;
    while (done < data.size()) {
        ssize_t n = ::write(fd, data.constData() + done, size_t(data.size() - done));
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) { ::close(fd); ::unlink(tmpl.constData()); return fail("cannot write"); }
        done += n;
    }
    ::fchmod(fd, mode_t(mode));
    if (::fsync(fd) != 0 || ::close(fd) != 0) { ::unlink(tmpl.constData()); return fail("cannot write"); }
    if (::rename(tmpl.constData(), QFile::encodeName(path).constData()) != 0) {
        ::unlink(tmpl.constData());
        return fail("cannot replace");
    }
    int dfd = ::open(QFile::encodeName(dir).constData(), O_RDONLY | O_DIRECTORY);
    if (dfd >= 0) { ::fsync(dfd); ::close(dfd); }
    Q_UNUSED(tmp);
    return true;
}

bool readFile(const QString& path, QByteArray& out) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return false;
    out = f.readAll();
    return true;
}

QString sha256File(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    QCryptographicHash h(QCryptographicHash::Sha256);
    if (!h.addData(&f)) return {};
    return QString::fromLatin1(h.result().toHex());
}

namespace {
struct LockEntry { int fd = -1; int count = 0; };
QMutex g_lockTable;                 // guards g_locks
QMutex g_flockGate;                 // one thread at a time waits for the flock
QMutex g_rmw;                       // short read-modify-write sections
QHash<QString, LockEntry> g_locks;
}

bool StoreLock::acquire(const QString& lockPath, const std::function<bool()>& keepWaiting, const std::function<void()>& onWait) {
    QMutexLocker gate(&g_flockGate);
    {
        QMutexLocker t(&g_lockTable);
        auto& e = g_locks[lockPath];
        if (e.count > 0) { e.count++; return true; }
    }
    QDir().mkpath(QFileInfo(lockPath).absolutePath());
    int fd = ::open(QFile::encodeName(lockPath).constData(), O_RDWR | O_CREAT | O_CLOEXEC, 0600);
    if (fd < 0) return false;
    bool waited = false;
    while (::flock(fd, LOCK_EX | LOCK_NB) != 0) {
        if (errno != EWOULDBLOCK && errno != EINTR) { ::close(fd); return false; }
        if (!waited) { waited = true; if (onWait) onWait(); }
        if (keepWaiting && !keepWaiting()) { ::close(fd); return false; }
        QThread::msleep(100);
    }
    QMutexLocker t(&g_lockTable);
    auto& e = g_locks[lockPath];
    e.fd = fd;
    e.count = 1;
    return true;
}

void StoreLock::release(const QString& lockPath) {
    QMutexLocker t(&g_lockTable);
    auto it = g_locks.find(lockPath);
    if (it == g_locks.end() || it->count == 0) return;
    if (--it->count == 0) {
        ::flock(it->fd, LOCK_UN);
        ::close(it->fd);
        g_locks.erase(it);
    }
}

StoreLock::Section::Section(const QString& lockPath) : m_path(lockPath) {
    m_ok = acquire(m_path);
    g_rmw.lock();
}
StoreLock::Section::~Section() {
    g_rmw.unlock();
    if (m_ok) release(m_path);
}

StoreLock::Hold::Hold(const QString& lockPath, const std::function<bool()>& keepWaiting, const std::function<void()>& onWait)
    : m_path(lockPath) {
    m_ok = acquire(m_path, keepWaiting, onWait);
}
StoreLock::Hold::~Hold() {
    if (m_ok) release(m_path);
}

} // namespace ftp

// Small file helpers: atomic writes, the store lock, sha256.
#pragma once
#include <QByteArray>
#include <QString>
#include <functional>

namespace ftp {

// temp file in the same folder + fsync + rename + fsync of the folder. Makes parent folders.
bool atomicWrite(const QString& path, const QByteArray& data, int mode = 0644, QString* error = nullptr);
bool readFile(const QString& path, QByteArray& out);
QString sha256File(const QString& path);   // lowercase hex, empty on error

// One flock on <data>/lock for the whole process, counted. Another process holding it blocks us;
// threads in this process share it (Core runs one install at a time itself).
// Short read-modify-write sections also take the in-process mutex (StoreLock::Section).
class StoreLock {
public:
    // Blocks until the flock is ours. keepWaiting is polled every 100 ms while another process holds it;
    // returning false gives up (acquire returns false). onWait is called once when we have to wait.
    static bool acquire(const QString& lockPath, const std::function<bool()>& keepWaiting = {},
                        const std::function<void()>& onWait = {});
    static void release(const QString& lockPath);

    // RAII: flock (counted) + the in-process mutex, for a read-modify-write of state/config.
    class Section {
    public:
        explicit Section(const QString& lockPath);
        ~Section();
        Section(const Section&) = delete;
        Section& operator=(const Section&) = delete;
    private:
        QString m_path;
        bool m_ok = false;
    };

    // RAII: flock (counted) held for a whole job.
    class Hold {
    public:
        Hold(const QString& lockPath, const std::function<bool()>& keepWaiting = {}, const std::function<void()>& onWait = {});
        ~Hold();
        bool ok() const { return m_ok; }
        Hold(const Hold&) = delete;
        Hold& operator=(const Hold&) = delete;
    private:
        QString m_path;
        bool m_ok = false;
    };
};

} // namespace ftp

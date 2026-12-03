// Blocking HTTP for worker threads (QNetworkAccessManager + a local event loop, one manager per thread).
#pragma once
#include <QByteArray>
#include <QHash>
#include <QList>
#include <QPair>
#include <QString>
#include <QUrl>
#include <functional>

class QCryptographicHash;

namespace ftp {

struct HttpResponse {
    int status = 0;                           // 0 = no answer
    QByteArray body;
    QHash<QByteArray, QByteArray> headers;    // lowercase names
    QString error;                            // set when status is 0 or the transfer broke
    bool cancelled = false;
    bool ok() const { return status >= 200 && status < 300 && error.isEmpty(); }
};

using Headers = QList<QPair<QByteArray, QByteArray>>;

namespace http {
QByteArray userAgent();
// The job running on this thread: while set, every get() on this thread is aborted soon after it says stop
// (Cancel, or the app closing). Core sets it around each job; ThreadCancel resets it on the way out.
void setThreadCancel(std::function<bool()> cancelled);
// The app is closing: every request in flight, on any thread, stops (main, on aboutToQuit). Not undone.
void abortAll();
struct ThreadCancel {
    explicit ThreadCancel(std::function<bool()> c) { setThreadCancel(std::move(c)); }
    ~ThreadCancel() { setThreadCancel({}); }
};
// GET. Redirects are followed by hand; `auth` (the Authorization value) is only sent while the URL
// starts with authPrefix (so a redirect to another host never gets it).
HttpResponse get(const QUrl& url, const Headers& headers, const QByteArray& auth = {}, const QString& authPrefix = {},
                 int timeoutMs = 30000);
// Streams to `dest`. Never sends an Authorization header. progress(received, total) with total -1 when unknown.
HttpResponse download(const QUrl& url, const QString& dest, const std::function<void(qint64, qint64)>& progress,
                      const std::function<bool()>& cancelled, QCryptographicHash* hash);
} // namespace http

} // namespace ftp

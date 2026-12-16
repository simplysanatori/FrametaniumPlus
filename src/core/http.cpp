#include "http.h"
#include <QCoreApplication>
#include <atomic>
#include <QCryptographicHash>
#include <QEventLoop>
#include <QFile>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QThreadStorage>
#include <QTimer>

namespace ftp::http {

namespace {
QNetworkAccessManager& nam() {
    static QThreadStorage<QNetworkAccessManager*> per;
    if (!per.hasLocalData()) per.setLocalData(new QNetworkAccessManager);
    return *per.localData();
}

void fillHeaders(QNetworkReply* r, HttpResponse& out) {
    out.status = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    for (const auto& p : r->rawHeaderPairs()) out.headers.insert(p.first.toLower(), p.second);
}

QString plainError(QNetworkReply* r) {
    switch (r->error()) {
    case QNetworkReply::HostNotFoundError:
    case QNetworkReply::TemporaryNetworkFailureError:
    case QNetworkReply::NetworkSessionFailedError:
    case QNetworkReply::UnknownNetworkError: return QStringLiteral("no internet connection");
    case QNetworkReply::ConnectionRefusedError: return QStringLiteral("the server refused the connection");
    case QNetworkReply::TimeoutError:
    case QNetworkReply::OperationCanceledError: return QStringLiteral("the server took too long to answer");
    case QNetworkReply::SslHandshakeFailedError: return QStringLiteral("secure connection failed");
    default: return r->errorString();
    }
}

bool isRedirect(int s) { return s == 301 || s == 302 || s == 303 || s == 307 || s == 308; }
} // namespace

QByteArray userAgent() { return QByteArrayLiteral("frametanium-plus"); }

namespace {
thread_local std::function<bool()> tlCancel;
std::atomic<bool> gAbort{false};
bool stopNow() { return gAbort.load() || (tlCancel && tlCancel()); }
}
void setThreadCancel(std::function<bool()> cancelled) { tlCancel = std::move(cancelled); }
void abortAll() { gAbort = true; }

HttpResponse get(const QUrl& start, const Headers& headers, const QByteArray& auth, const QString& authPrefix, int timeoutMs) {
    QUrl url = start;
    for (int hop = 0; hop < 6; ++hop) {
        QNetworkRequest req(url);
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
        req.setHeader(QNetworkRequest::UserAgentHeader, userAgent());
        req.setTransferTimeout(timeoutMs);
        for (const auto& h : headers) req.setRawHeader(h.first, h.second);
        if (!auth.isEmpty() && !authPrefix.isEmpty() && url.toString().startsWith(authPrefix))
            req.setRawHeader("Authorization", auth);
        QNetworkReply* r = nam().get(req);
        QEventLoop loop;
        QObject::connect(r, &QNetworkReply::finished, &loop, &QEventLoop::quit);
        QTimer poll;
        bool stopped = false;
        QObject::connect(&poll, &QTimer::timeout, &loop, [&] { if (stopNow()) { stopped = true; r->abort(); } });
        poll.start(100);
        if (!stopNow()) loop.exec();
        else { stopped = true; r->abort(); }
        poll.stop();
        HttpResponse out;
        fillHeaders(r, out);
        if (stopped) { delete r; out.cancelled = true; out.error = QStringLiteral("cancelled"); return out; }
        out.body = r->readAll();
        // A body cut short still carries its 200: never take it for the whole answer.
        if (out.status == 0 || (out.status >= 200 && out.status < 300 && r->error() != QNetworkReply::NoError)) out.error = plainError(r);
        const QUrl next = r->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl();
        delete r;
        if (isRedirect(out.status) && next.isValid()) {
            const QUrl resolved = url.resolved(next);
            if (url.scheme() == "https" && resolved.scheme() != "https") { out.error = "unsafe redirect"; return out; }
            url = resolved;
            continue;
        }
        return out;
    }
    HttpResponse out;
    out.error = QStringLiteral("too many redirects");
    return out;
}

HttpResponse download(const QUrl& url, const QString& dest, const std::function<void(qint64, qint64)>& progress,
                      const std::function<bool()>& cancelled, QCryptographicHash* hash) {
    HttpResponse out;
    QFile f(dest);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) { out.error = "cannot write " + dest; return out; }
    QNetworkRequest req(url);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setHeader(QNetworkRequest::UserAgentHeader, userAgent());
    req.setRawHeader("Accept", "application/octet-stream");
    req.setTransferTimeout(60000);
    QNetworkReply* r = nam().get(req);
    QEventLoop loop;
    bool writeFailed = false;
    QObject::connect(r, &QNetworkReply::readyRead, &loop, [&] {
        const int st = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray chunk = r->readAll();
        if (st != 0 && (st < 200 || st >= 300)) return;
        if (f.write(chunk) != chunk.size()) { writeFailed = true; r->abort(); return; }
        if (hash) hash->addData(chunk);
    });
    QObject::connect(r, &QNetworkReply::downloadProgress, &loop, [&](qint64 got, qint64 total) {
        if (progress) progress(got, total);
    });
    QObject::connect(r, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    QTimer poll;
    poll.setInterval(100);
    QObject::connect(&poll, &QTimer::timeout, &loop, [&] {
        if ((cancelled && cancelled()) || stopNow()) { out.cancelled = true; r->abort(); }
    });
    poll.start();
    loop.exec();
    poll.stop();
    fillHeaders(r, out);
    if (out.cancelled) out.error = QStringLiteral("cancelled");
    else if (writeFailed) out.error = QStringLiteral("cannot write the download (disk full?)");
    else if (r->error() != QNetworkReply::NoError) out.error = plainError(r);
    else if (out.status < 200 || out.status >= 300) out.error = QStringLiteral("download failed (HTTP %1)").arg(out.status);
    delete r;
    f.close();
    return out;
}

} // namespace ftp::http

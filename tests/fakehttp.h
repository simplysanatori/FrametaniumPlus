// A tiny HTTP/1.1 server for the tests (same thread: the code under test waits in a local event loop).
#pragma once
#include <QHash>
#include <QList>
#include <QTcpServer>
#include <QTcpSocket>

struct FakeRoute {
    int status = 200;
    QByteArray body;
    QByteArray etag;                         // answers 304 to a matching If-None-Match
    QList<QPair<QByteArray, QByteArray>> headers;
    bool silent = false;                     // never answers (a stalled server)
};

struct SeenRequest {
    QByteArray path;
    QHash<QByteArray, QByteArray> headers;   // lowercase names
};

class FakeHttp : public QTcpServer {
public:
    FakeHttp() {
        listen(QHostAddress::LocalHost, 0);
        connect(this, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket* s = nextPendingConnection()) {
                auto buf = std::make_shared<QByteArray>();
                connect(s, &QTcpSocket::readyRead, s, [this, s, buf] {
                    *buf += s->readAll();
                    const int end = buf->indexOf("\r\n\r\n");
                    if (end < 0) return;
                    answer(s, buf->left(end));
                });
                connect(s, &QTcpSocket::disconnected, s, &QObject::deleteLater);
            }
        });
    }
    QString base() const { return QStringLiteral("http://127.0.0.1:%1").arg(serverPort()); }
    void route(const QByteArray& path, FakeRoute r) { routes[path] = std::move(r); }
    void route(const QByteArray& path, const QByteArray& body, const QByteArray& etag = {}) {
        FakeRoute r;
        r.body = body;
        r.etag = etag;
        routes[path] = r;
    }
    QHash<QByteArray, FakeRoute> routes;
    QList<SeenRequest> seen;
    QList<QPair<QByteArray, QByteArray>> extraHeaders;   // added to every answer (rate limit)

private:
    void answer(QTcpSocket* s, const QByteArray& head) {
        const QList<QByteArray> lines = head.split('\n');
        SeenRequest req;
        const QList<QByteArray> first = lines.value(0).trimmed().split(' ');
        req.path = first.value(1);
        for (int i = 1; i < lines.size(); ++i) {
            const int c = lines[i].indexOf(':');
            if (c > 0) req.headers.insert(lines[i].left(c).trimmed().toLower(), lines[i].mid(c + 1).trimmed());
        }
        seen << req;
        QByteArray out;
        auto it = routes.find(req.path);
        int status = 404;
        QByteArray body = "{\"message\":\"Not Found\"}";
        QList<QPair<QByteArray, QByteArray>> hs = extraHeaders;
        if (it != routes.end() && it->silent) return;
        if (it != routes.end()) {
            status = it->status;
            body = it->body;
            hs += it->headers;
            if (!it->etag.isEmpty()) {
                hs << qMakePair(QByteArrayLiteral("ETag"), it->etag);
                if (req.headers.value("if-none-match") == it->etag) { status = 304; body.clear(); }
            }
        }
        const char* reason = status == 200 ? "OK" : status == 304 ? "Not Modified" : status == 302 ? "Found" : "Error";
        out += "HTTP/1.1 " + QByteArray::number(status) + " " + reason + "\r\n";
        for (const auto& h : hs) out += h.first + ": " + h.second + "\r\n";
        out += "Content-Length: " + QByteArray::number(body.size()) + "\r\nConnection: close\r\n\r\n" + body;
        s->write(out);
        s->disconnectFromHost();
    }
};

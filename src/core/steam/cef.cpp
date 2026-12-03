// Ported from Moonlight XR's tools/native/cef.cpp (GPLv3, same owner).
#include "cef.h"
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <arpa/inet.h>
#include <cerrno>
#include <cstring>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

namespace ftp::cef {

namespace {

class Socket {
public:
    ~Socket() { if (fd_ >= 0) ::close(fd_); }
    void connect(const QByteArray& host, int port, int timeoutS) {
        fd_ = ::socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
        if (fd_ < 0) throw CefUnreachable("no socket");
        timeval tv{timeoutS, 0};
        setsockopt(fd_, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
        setsockopt(fd_, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_port = htons(uint16_t(port));
        inet_pton(AF_INET, host == "localhost" ? "127.0.0.1" : host.constData(), &a.sin_addr);
        if (::connect(fd_, reinterpret_cast<sockaddr*>(&a), sizeof a) != 0) throw CefUnreachable(std::strerror(errno));
    }
    void sendAll(const QByteArray& d) {
        qsizetype done = 0;
        while (done < d.size()) {
            ssize_t n = ::send(fd_, d.constData() + done, size_t(d.size() - done), MSG_NOSIGNAL);
            if (n <= 0) throw CefUnreachable("connection closed");
            done += n;
        }
    }
    // At least one byte; empty at the end of the stream; throws on a timeout.
    QByteArray recvSome() {
        char buf[65536];
        ssize_t n = ::recv(fd_, buf, sizeof buf, 0);
        if (n < 0) throw CefUnreachable(errno == EAGAIN ? "timed out" : std::strerror(errno));
        return QByteArray(buf, n);
    }
private:
    int fd_ = -1;
};

QByteArray dechunk(const QByteArray& body) {
    QByteArray out;
    qsizetype at = 0;
    while (at < body.size()) {
        const qsizetype eol = body.indexOf("\r\n", at);
        if (eol < 0) break;
        bool ok = false;
        const qsizetype size = body.mid(at, eol - at).trimmed().toLongLong(&ok, 16);
        if (!ok || size == 0 || eol + 2 + size > body.size()) break;
        out += body.mid(eol + 2, size);
        at = eol + 2 + size + 2;
    }
    return out;
}

QByteArray httpGet(int port, const QByteArray& path) {
    Socket s;
    s.connect("127.0.0.1", port, 5);
    s.sendAll("GET " + path + " HTTP/1.1\r\nHost: 127.0.0.1:" + QByteArray::number(port) + "\r\nConnection: close\r\n\r\n");
    // Steam's debug server ignores "Connection: close" and keeps the socket open, so stop as soon as the
    // reply is complete (Content-Length, or the last chunk) instead of waiting for a close.
    QByteArray all;
    auto complete = [&all]() {
        const qsizetype split = all.indexOf("\r\n\r\n");
        if (split < 0) return false;
        const QByteArray head = all.left(split).toLower();
        const qsizetype cl = head.indexOf("content-length:");
        if (cl >= 0) {
            const qsizetype eol = head.indexOf("\r\n", cl);
            const qint64 n = head.mid(cl + 15, (eol < 0 ? head.size() : eol) - cl - 15).trimmed().toLongLong();
            return all.size() - (split + 4) >= n;
        }
        if (head.contains("transfer-encoding: chunked")) return all.endsWith("\r\n0\r\n\r\n");
        return false;
    };
    while (!complete()) {
        const QByteArray c = s.recvSome();
        if (c.isEmpty()) break;
        all += c;
        if (all.size() > (16 << 20)) break;
    }
    const qsizetype split = all.indexOf("\r\n\r\n");
    if (split < 0 || !all.startsWith("HTTP/")) throw CefUnreachable("no HTTP answer");
    if (!all.left(all.indexOf("\r\n")).contains(" 200")) throw CefUnreachable("HTTP error");
    const QByteArray head = all.left(split).toLower();
    QByteArray body = all.mid(split + 4);
    if (head.contains("transfer-encoding: chunked")) body = dechunk(body);
    return body;
}

void randomBytes(unsigned char* p, size_t n) {
    QFile f("/dev/urandom");
    if (!f.open(QIODevice::ReadOnly) || f.read(reinterpret_cast<char*>(p), qint64(n)) != qint64(n)) throw CefError("no random numbers");
}

} // namespace

int port() {
    const QByteArray e = qgetenv("STEAM_CEF_PORT");
    return e.isEmpty() ? kDefaultPort : e.toInt();
}

QByteArray wsTextFrame(const QByteArray& text, const unsigned char mask[4]) {
    QByteArray out;
    out += char(0x81);
    const quint64 n = quint64(text.size());
    if (n < 126) out += char(0x80 | n);
    else if (n < 65536) { out += char(0x80 | 126); out += char(n >> 8); out += char(n); }
    else { out += char(0x80 | 127); for (int i = 7; i >= 0; i--) out += char(n >> (8 * i)); }
    out.append(reinterpret_cast<const char*>(mask), 4);
    for (quint64 i = 0; i < n; i++) out += char(uchar(text[qsizetype(i)]) ^ mask[i % 4]);
    return out;
}

size_t wsParseFrame(const QByteArray& buf, int& opcode, bool& fin, QByteArray& payload) {
    if (buf.size() < 2) return 0;
    const uchar b0 = uchar(buf[0]), b1 = uchar(buf[1]);
    quint64 n = b1 & 0x7F;
    qsizetype at = 2;
    if (n == 126) {
        if (buf.size() < 4) return 0;
        n = quint64(uchar(buf[2])) << 8 | uchar(buf[3]);
        at = 4;
    } else if (n == 127) {
        if (buf.size() < 10) return 0;
        n = 0;
        for (int i = 0; i < 8; i++) n = n << 8 | uchar(buf[2 + i]);
        at = 10;
    }
    unsigned char mask[4] = {0, 0, 0, 0};
    const bool masked = (b1 & 0x80) != 0;
    if (masked) {
        if (buf.size() < at + 4) return 0;
        std::memcpy(mask, buf.constData() + at, 4);
        at += 4;
    }
    if (n > (64u << 20)) throw CefError("websocket message too large");
    if (quint64(buf.size()) < quint64(at) + n) return 0;
    payload = buf.mid(at, qsizetype(n));
    if (masked) for (qsizetype i = 0; i < payload.size(); i++) payload[i] = char(uchar(payload[i]) ^ mask[i % 4]);
    opcode = b0 & 0x0F;
    fin = (b0 & 0x80) != 0;
    return size_t(at + qsizetype(n));
}

QJsonValue evaluate(const QString& expr, int prt) {
    QByteArray body;
    const std::string where = "Steam's CEF port " + std::to_string(prt);
    try {
        body = httpGet(prt, "/json");
    } catch (const CefUnreachable& e) {
        throw CefUnreachable("cannot reach " + where + ": " + e.what());
    }
    const QJsonDocument targets = QJsonDocument::fromJson(body);
    if (!targets.isArray()) throw CefUnreachable("cannot reach " + where + ": bad JSON from the port");
    QString wsUrl;
    for (const auto& t : targets.array())
        if (t.toObject()["title"].toString() == "SharedJSContext") { wsUrl = t.toObject()["webSocketDebuggerUrl"].toString(); break; }
    if (wsUrl.isEmpty()) throw CefError("SharedJSContext not found: is Steam running with CEF remote debugging on?");
    // ws://host:port/path, and only a debugger on this machine
    if (!wsUrl.startsWith("ws://")) throw CefError("bad debugger URL");
    const QString rest = wsUrl.mid(5);
    const qsizetype slash = rest.indexOf('/');
    if (slash < 0) throw CefError("bad debugger URL");
    const QString hostport = rest.left(slash), path = rest.mid(slash + 1);
    const qsizetype colon = hostport.indexOf(':');
    if (colon < 0) throw CefError("bad debugger URL");
    const QByteArray host = hostport.left(colon).toLatin1();
    const int wsPort = hostport.mid(colon + 1).toInt();
    if (host != "127.0.0.1" && host != "localhost") throw CefError("the debugger is not on this machine");

    Socket s;
    try {
        s.connect(host, wsPort, 20);
        unsigned char keyRaw[16], mask[4];
        randomBytes(keyRaw, 16);
        randomBytes(mask, 4);
        s.sendAll("GET /" + path.toUtf8() + " HTTP/1.1\r\nHost: " + hostport.toLatin1() +
                  "\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: " +
                  QByteArray(reinterpret_cast<char*>(keyRaw), 16).toBase64() + "\r\nSec-WebSocket-Version: 13\r\n\r\n");
        QByteArray buf;
        while (!buf.contains("\r\n\r\n")) {
            const QByteArray c = s.recvSome();
            if (c.isEmpty()) throw CefUnreachable("handshake closed");
            buf += c;
            if (buf.size() > 65536) throw CefError("bad handshake");
        }
        const QByteArray status = buf.left(buf.indexOf("\r\n"));
        if (!status.contains(" 101 ")) throw CefError("handshake rejected: " + status.toStdString());
        buf.remove(0, buf.indexOf("\r\n\r\n") + 4);   // what follows is the start of the first frame

        const QJsonObject req{{"id", 1}, {"method", "Runtime.evaluate"},
                              {"params", QJsonObject{{"expression", expr}, {"awaitPromise", true}, {"returnByValue", true}}}};
        s.sendAll(wsTextFrame(QJsonDocument(req).toJson(QJsonDocument::Compact), mask));

        QByteArray message;
        while (true) {
            int op = 0;
            bool fin = false;
            QByteArray payload;
            size_t used;
            while ((used = wsParseFrame(buf, op, fin, payload)) == 0) {
                const QByteArray c = s.recvSome();
                if (c.isEmpty()) throw CefUnreachable("socket closed");
                buf += c;
            }
            buf.remove(0, qsizetype(used));
            if (op == 8) throw CefUnreachable("closed by peer");
            if (op == 9) { s.sendAll(QByteArray("\x8A\x80", 2) + QByteArray(reinterpret_cast<char*>(mask), 4)); continue; }
            if (op != 0 && op != 1 && op != 2) continue;
            message += payload;
            if (!fin) continue;
            const QJsonObject m = QJsonDocument::fromJson(message).object();
            message.clear();
            if (m["id"].toInt() != 1) continue;
            const QJsonObject res = m["result"].toObject();
            if (res.contains("exceptionDetails"))
                throw CefError("JS exception: " + QJsonDocument(res["exceptionDetails"].toObject()).toJson(QJsonDocument::Compact).left(800).toStdString());
            const QJsonObject r = res["result"].toObject();
            return r.contains("value") ? r["value"] : QJsonValue(QJsonValue::Null);
        }
    } catch (const CefUnreachable& e) {
        throw CefUnreachable("cannot talk to " + where + ": " + e.what());
    }
}

} // namespace ftp::cef

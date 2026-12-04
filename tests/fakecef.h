// A fake Steam CEF port on its own thread (the client blocks on plain sockets): /json, the websocket
// upgrade and Runtime.evaluate of our /*op*/ scripts against an in-memory shortcut list.
#pragma once
#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QMutex>
#include <QTcpServer>
#include <QTcpSocket>
#include <QThread>
#include <atomic>

class FakeCef : public QThread {
public:
    struct Shortcut { QString name, exe, dir; bool vr = false; QString icon; QString compatTool, launchOptions; };
    QMutex m;
    QMap<quint32, Shortcut> shortcuts;
    QStringList ops;                         // op names in order
    QList<QJsonObject> opArgs;
    QMap<quint32, QMap<int, QString>> art;   // appid -> kind -> mime
    // GetAvailableCompatTools: the names Steam uses on a PC (older tools are proton_513, proton_63).
    QJsonArray tools{QJsonObject{{"name", "proton_experimental"}, {"display", "Proton Experimental"}},
                     QJsonObject{{"name", "proton_513"}, {"display", "Proton 5.13-6"}},
                     QJsonObject{{"name", "proton_10"}, {"display", "Proton 10.0-3"}},
                     QJsonObject{{"name", "proton_9"}, {"display", "Proton 9.0-4"}}};
    int dropSets = 0;                        // ignore this many "set" calls (Steam not ready yet)
    quint32 nextId = 3000000001u;
    std::atomic<int> port{0};

    FakeCef() { start(); while (!port) QThread::msleep(5); }
    ~FakeCef() override { quit(); wait(); }

    void run() override {
        QTcpServer srv;
        srv.listen(QHostAddress::LocalHost, 0);
        QObject::connect(&srv, &QTcpServer::newConnection, &srv, [&] {
            while (QTcpSocket* s = srv.nextPendingConnection()) {
                auto buf = std::make_shared<QByteArray>();
                auto ws = std::make_shared<bool>(false);
                QObject::connect(s, &QTcpSocket::readyRead, s, [this, s, buf, ws] { onData(s, *buf, *ws); });
                QObject::connect(s, &QTcpSocket::disconnected, s, &QObject::deleteLater);
            }
        });
        port = srv.serverPort();
        exec();
    }

private:
    void onData(QTcpSocket* s, QByteArray& buf, bool& ws) {
        buf += s->readAll();
        if (!ws) {
            const int end = buf.indexOf("\r\n\r\n");
            if (end < 0) return;
            const QByteArray head = buf.left(end);
            buf.remove(0, end + 4);
            if (head.startsWith("GET /json")) {
                const QByteArray body = QStringLiteral("[{\"title\":\"Steam\",\"webSocketDebuggerUrl\":\"ws://127.0.0.1:%1/devtools/page/A\"},"
                                                       "{\"title\":\"SharedJSContext\",\"webSocketDebuggerUrl\":\"ws://127.0.0.1:%1/devtools/page/B\"}]")
                                            .arg(port.load()).toUtf8();
                // Like Steam: keep the socket open after the reply (it ignores "Connection: close").
                s->write("HTTP/1.1 200 OK\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body);
                return;
            }
            QByteArray key;
            for (const QByteArray& l : head.split('\n'))
                if (l.toLower().startsWith("sec-websocket-key:")) key = l.mid(18).trimmed();
            const QByteArray accept = QCryptographicHash::hash(key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11", QCryptographicHash::Sha1).toBase64();
            s->write("HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: " + accept + "\r\n\r\n");
            ws = true;
        }
        // One masked client frame (16-bit or 64-bit length too).
        if (buf.size() < 2) return;
        quint64 n = uchar(buf[1]) & 0x7f;
        int at = 2;
        if (n == 126) { if (buf.size() < 4) return; n = quint64(uchar(buf[2])) << 8 | uchar(buf[3]); at = 4; }
        else if (n == 127) { if (buf.size() < 10) return; n = 0; for (int i = 0; i < 8; i++) n = n << 8 | uchar(buf[2 + i]); at = 10; }
        if (quint64(buf.size()) < at + 4 + n) return;
        const QByteArray mask = buf.mid(at, 4);
        QByteArray payload = buf.mid(at + 4, int(n));
        for (int i = 0; i < payload.size(); i++) payload[i] = char(uchar(payload[i]) ^ uchar(mask[i % 4]));
        buf.remove(0, at + 4 + int(n));
        const QJsonObject req = QJsonDocument::fromJson(payload).object();
        const QJsonValue value = evaluate(req["params"].toObject()["expression"].toString());
        QJsonObject result{{"type", value.isDouble() ? "number" : "object"}};
        if (!value.isNull() && !value.isUndefined()) result["value"] = value;
        const QByteArray reply = QJsonDocument(QJsonObject{{"id", req["id"]}, {"result", QJsonObject{{"result", result}}}}).toJson(QJsonDocument::Compact);
        QByteArray frame;
        frame += char(0x81);
        if (reply.size() < 126) frame += char(reply.size());
        else { frame += char(126); frame += char(reply.size() >> 8); frame += char(reply.size()); }
        s->write(frame + reply);
    }

    QJsonValue evaluate(const QString& expr) {
        QMutexLocker l(&m);
        const int op0 = expr.indexOf("/*"), op1 = expr.indexOf("*/");
        const QString op = expr.mid(op0 + 2, op1 - op0 - 2);
        const int a0 = expr.indexOf("const a=") + 8;
        int a1 = expr.indexOf(";return (async", a0);
        if (a1 < 0) a1 = expr.indexOf(";return (()", a0);
        const QJsonObject a = QJsonDocument::fromJson(expr.mid(a0, a1 - a0).toUtf8()).object();
        ops << op;
        opArgs << a;
        const quint32 id = quint32(a["id"].toDouble());
        if (op == "find") {
            const quint32 known = quint32(a["known"].toDouble());
            if (known && shortcuts.contains(known)) return double(known);
            for (auto it = shortcuts.begin(); it != shortcuts.end(); ++it)
            {
                const QString exe = a["exe"].toString(), name = a["name"].toString();
                const bool under = exe.endsWith('/');
                if ((!exe.isEmpty() && (under ? it->exe.startsWith(exe) : it->exe == exe)) || (!name.isEmpty() && it->name == name))
                    return double(it.key());
            }
            return 0;
        }
        if (op == "add") {
            const quint32 nid = nextId++;
            shortcuts[nid] = {a["name"].toString(), a["exe"].toString(), a["dir"].toString()};
            shortcuts[nid].name = "steam-default-name";   // Steam keeps its own name until set
            return double(nid);
        }
        if (op == "set") {
            if (dropSets > 0) { dropSets--; return 1; }
            auto& sc = shortcuts[id];
            sc.name = a["name"].toString();
            sc.exe = a["exe"].toString();
            sc.dir = a["dir"].toString();
            sc.vr = a["vr"].toBool();
            return 1;
        }
        if (op == "read") return shortcuts.contains(id) ? QJsonValue(QJsonObject{{"name", shortcuts[id].name}}) : QJsonValue();
        if (op == "remove") { shortcuts.remove(id); return 1; }
        if (op == "art") { art[id][a["kind"].toInt()] = a["mime"].toString(); return 1; }
        if (op == "icon") { shortcuts[id].icon = a["path"].toString(); return 1; }
        if (op == "tools") return tools;
        if (op == "compat") {
            shortcuts[id].compatTool = a["tool"].toString();
            shortcuts[id].launchOptions = a["opts"].toString();
            return 1;
        }
        return QJsonValue();
    }
};

// Steam's CEF debugging port: HTTP /json, then a websocket to SharedJSContext, Runtime.evaluate.
// Ported from Moonlight XR's tools/native/cef.cpp (plain blocking sockets: worker threads only).
// STEAM_CEF_PORT names another port than 8080 (the tests do).
#pragma once
#include <QByteArray>
#include <QJsonValue>
#include <QString>
#include <stdexcept>

namespace ftp::cef {

constexpr int kDefaultPort = 8080;

// Steam answered, but not with what was asked for.
struct CefError : std::runtime_error { using std::runtime_error::runtime_error; };
// Nothing answers on the port (or the connection broke).
struct CefUnreachable : CefError { using CefError::CefError; };

int port();   // STEAM_CEF_PORT or 8080

// One masked client text frame (RFC 6455), and the reader for server frames: returns the bytes used,
// or 0 when the buffer does not hold a whole frame yet.
QByteArray wsTextFrame(const QByteArray& text, const unsigned char mask[4]);
size_t wsParseFrame(const QByteArray& buf, int& opcode, bool& fin, QByteArray& payload);

// Evaluates `expr` (a promise is awaited) in SharedJSContext; the result's value (null when none).
QJsonValue evaluate(const QString& expr, int port);
inline QJsonValue evaluate(const QString& expr) { return evaluate(expr, port()); }

} // namespace ftp::cef

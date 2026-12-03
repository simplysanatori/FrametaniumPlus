// A small QR code encoder (byte mode, error correction level M, versions 1-15) and a QML item that draws it.
// Written after the public QR spec (ISO/IEC 18004) the way Nayuki's reference does it.
#pragma once
#include <QQuickPaintedItem>
#include <QtQml/qqmlregistration.h>
#include <vector>

namespace ftp {

// Returns size*size modules, row-major, true = dark. Empty when the text is too long.
std::vector<bool> encodeQr(const QByteArray& data, int* size);

class QrItem : public QQuickPaintedItem {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString text READ text WRITE setText NOTIFY textChanged)
public:
    explicit QrItem(QQuickItem* parent = nullptr);
    QString text() const { return m_text; }
    void setText(const QString& t);
    void paint(QPainter* p) override;
signals:
    void textChanged();
private:
    QString m_text;
    std::vector<bool> m_modules;
    int m_size = 0;
};

} // namespace ftp

// Simple line icons drawn with QPainter (no SVG plugin or icon font needed on the Frame).
#pragma once
#include <QColor>
#include <QQuickPaintedItem>
#include <QtQml/qqmlregistration.h>

namespace ftp {

class IconItem : public QQuickPaintedItem {
    Q_OBJECT
    QML_NAMED_ELEMENT(Icon)
    Q_PROPERTY(QString name READ name WRITE setName NOTIFY changed)
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY changed)
public:
    explicit IconItem(QQuickItem* parent = nullptr);
    QString name() const { return m_name; }
    void setName(const QString& n) { if (n != m_name) { m_name = n; emit changed(); update(); } }
    QColor color() const { return m_color; }
    void setColor(const QColor& c) { if (c != m_color) { m_color = c; emit changed(); update(); } }
    void paint(QPainter* p) override;
signals:
    void changed();
private:
    QString m_name;
    QColor m_color = Qt::white;
};

} // namespace ftp

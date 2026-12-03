#include <cmath>
#include "IconItem.h"
#include <QPainter>
#include <QPainterPath>
#include <QtMath>

namespace ftp {

IconItem::IconItem(QQuickItem* parent) : QQuickPaintedItem(parent) {
    setAntialiasing(true);
    setImplicitSize(24, 24);
}

void IconItem::paint(QPainter* p) {
    const qreal side = std::min(width(), height());
    p->setRenderHint(QPainter::Antialiasing);
    p->translate((width() - side) / 2, (height() - side) / 2);
    p->scale(side / 24.0, side / 24.0);
    QPen pen(m_color, 2.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    p->setPen(pen);
    p->setBrush(Qt::NoBrush);
    const QString& n = m_name;

    auto arrowHead = [&](QPointF tip, qreal angleDeg) {
        const qreal a = qDegreesToRadians(angleDeg);
        const QPointF l = tip - QPointF(5 * std::cos(a - 0.6), 5 * std::sin(a - 0.6));
        const QPointF r = tip - QPointF(5 * std::cos(a + 0.6), 5 * std::sin(a + 0.6));
        p->drawPolyline(QPolygonF{l, tip, r});
    };

    if (n == "apps") {
        for (int i = 0; i < 4; ++i) p->drawRoundedRect(QRectF(4 + (i % 2) * 9, 4 + (i / 2) * 9, 7, 7), 1.5, 1.5);
    } else if (n == "discover") {
        p->drawEllipse(QPointF(12, 12), 9, 9);
        QPainterPath d;
        d.moveTo(15.5, 8.5); d.lineTo(13.5, 13.5); d.lineTo(8.5, 15.5); d.lineTo(10.5, 10.5); d.closeSubpath();
        p->setBrush(m_color); p->drawPath(d);
    } else if (n == "add") {
        p->drawLine(QPointF(12, 5), QPointF(12, 19));
        p->drawLine(QPointF(5, 12), QPointF(19, 12));
    } else if (n == "addbox") {
        p->drawRoundedRect(QRectF(4, 4, 16, 16), 3, 3);
        p->drawLine(QPointF(12, 8), QPointF(12, 16));
        p->drawLine(QPointF(8, 12), QPointF(16, 12));
    } else if (n == "importexport") {
        p->drawLine(QPointF(8, 4), QPointF(8, 18)); arrowHead(QPointF(8, 4), -90);
        p->drawLine(QPointF(16, 6), QPointF(16, 20)); arrowHead(QPointF(16, 20), 90);
    } else if (n == "settings") {
        // Sliders ("tune").
        p->drawLine(QPointF(4, 7), QPointF(20, 7));
        p->drawLine(QPointF(4, 12), QPointF(20, 12));
        p->drawLine(QPointF(4, 17), QPointF(20, 17));
        p->setBrush(m_color);
        p->drawEllipse(QPointF(15, 7), 2.2, 2.2);
        p->drawEllipse(QPointF(8, 12), 2.2, 2.2);
        p->drawEllipse(QPointF(13, 17), 2.2, 2.2);
    } else if (n == "back") {
        p->drawLine(QPointF(19, 12), QPointF(5, 12));
        p->drawPolyline(QPolygonF{QPointF(11, 6), QPointF(5, 12), QPointF(11, 18)});
    } else if (n == "refresh") {
        p->drawArc(QRectF(5, 5, 14, 14), 30 * 16, 300 * 16);
        arrowHead(QPointF(18.1, 8.5), -60);
    } else if (n == "update") {
        p->drawLine(QPointF(12, 4), QPointF(12, 15));
        p->drawPolyline(QPolygonF{QPointF(7, 10), QPointF(12, 15), QPointF(17, 10)});
        p->drawLine(QPointF(5, 20), QPointF(19, 20));
    } else if (n == "more") {
        p->setBrush(m_color); p->setPen(Qt::NoPen);
        for (int i = 0; i < 3; ++i) p->drawEllipse(QPointF(12, 6 + i * 6), 1.8, 1.8);
    } else if (n == "sun") {
        p->drawEllipse(QPointF(12, 12), 4, 4);
        for (int i = 0; i < 8; ++i) {
            const double a = i * M_PI / 4;
            p->drawLine(QPointF(12 + 7 * std::cos(a), 12 + 7 * std::sin(a)), QPointF(12 + 9.5 * std::cos(a), 12 + 9.5 * std::sin(a)));
        }
    } else if (n == "moon") {
        p->setBrush(m_color); p->setPen(Qt::NoPen);
        QPainterPath full; full.addEllipse(QPointF(12, 12), 8, 8);
        QPainterPath bite; bite.addEllipse(QPointF(16, 8.5), 7, 7);
        p->drawPath(full.subtracted(bite));
    } else if (n == "pin") {
        p->setBrush(m_color);
        QPainterPath d;
        d.moveTo(9, 4); d.lineTo(15, 4); d.lineTo(14, 10); d.lineTo(17, 13); d.lineTo(7, 13); d.lineTo(10, 10); d.closeSubpath();
        p->drawPath(d);
        p->drawLine(QPointF(12, 13), QPointF(12, 20));
    } else if (n == "search") {
        p->drawEllipse(QPointF(10.5, 10.5), 6, 6);
        p->drawLine(QPointF(15, 15), QPointF(20, 20));
    } else if (n == "sort") {
        p->drawLine(QPointF(4, 7), QPointF(20, 7));
        p->drawLine(QPointF(4, 12), QPointF(15, 12));
        p->drawLine(QPointF(4, 17), QPointF(10, 17));
    } else if (n == "close") {
        p->drawLine(QPointF(6, 6), QPointF(18, 18));
        p->drawLine(QPointF(18, 6), QPointF(6, 18));
    } else if (n == "check") {
        p->drawPolyline(QPolygonF{QPointF(5, 12.5), QPointF(10, 17.5), QPointF(19, 7)});
    } else if (n == "error") {
        p->drawEllipse(QPointF(12, 12), 9, 9);
        p->drawLine(QPointF(12, 7), QPointF(12, 13));
        p->setBrush(m_color); p->setPen(Qt::NoPen);
        p->drawEllipse(QPointF(12, 16.5), 1.3, 1.3);
    } else if (n == "qr") {
        p->drawRect(QRectF(4, 4, 6, 6)); p->drawRect(QRectF(14, 4, 6, 6)); p->drawRect(QRectF(4, 14, 6, 6));
        p->setBrush(m_color); p->drawRect(QRectF(15, 15, 2, 2)); p->drawRect(QRectF(18, 18, 2, 2));
    } else if (n == "paste") {
        p->drawRoundedRect(QRectF(5, 5, 14, 16), 2, 2);
        p->drawRoundedRect(QRectF(9, 3, 6, 4), 1, 1);
    } else if (n == "image") {
        p->drawRoundedRect(QRectF(4, 5, 16, 14), 2, 2);
        p->drawPolyline(QPolygonF{QPointF(4, 17), QPointF(10, 11), QPointF(14, 15), QPointF(16, 13), QPointF(20, 17)});
    } else if (n == "steam") {
        p->drawRoundedRect(QRectF(3, 6, 18, 12), 2, 2);
        p->drawLine(QPointF(7, 12), QPointF(11, 12));
        p->drawLine(QPointF(9, 10), QPointF(9, 14));
        p->setBrush(m_color);
        p->drawEllipse(QPointF(15.5, 11), 1, 1);
        p->drawEllipse(QPointF(17.5, 13.5), 1, 1);
    } else if (n == "hide") {
        p->drawArc(QRectF(3, 7, 18, 12), 20 * 16, 140 * 16);
        p->drawArc(QRectF(3, 5, 18, 12), 200 * 16, 140 * 16);
        p->drawLine(QPointF(5, 19), QPointF(19, 5));
    } else if (n == "undo") {
        p->drawArc(QRectF(6, 7, 14, 12), 90 * 16, -200 * 16);
        p->drawLine(QPointF(13, 7), QPointF(6, 7));
        arrowHead(QPointF(6, 7), 180);
    } else if (n == "delete") {
        p->drawLine(QPointF(5, 7), QPointF(19, 7));
        p->drawPolyline(QPolygonF{QPointF(7, 7), QPointF(8, 20), QPointF(16, 20), QPointF(17, 7)});
        p->drawLine(QPointF(10, 4), QPointF(14, 4));
    } else if (n == "download") {
        p->drawLine(QPointF(12, 4), QPointF(12, 16));
        p->drawPolyline(QPolygonF{QPointF(7, 11), QPointF(12, 16), QPointF(17, 11)});
        p->drawPolyline(QPolygonF{QPointF(5, 16), QPointF(5, 20), QPointF(19, 20), QPointF(19, 16)});
    } else if (n == "upload") {
        p->drawLine(QPointF(12, 16), QPointF(12, 4));
        p->drawPolyline(QPolygonF{QPointF(7, 9), QPointF(12, 4), QPointF(17, 9)});
        p->drawPolyline(QPolygonF{QPointF(5, 16), QPointF(5, 20), QPointF(19, 20), QPointF(19, 16)});
    } else if (n == "chevron") {
        p->drawPolyline(QPolygonF{QPointF(9, 6), QPointF(15, 12), QPointF(9, 18)});
    } else if (n == "dropdown") {
        p->drawPolyline(QPolygonF{QPointF(7, 10), QPointF(12, 15), QPointF(17, 10)});
    }
}

} // namespace ftp

#include "icons.h"
#include "theme.h"

#include <QApplication>
#include <QPainter>
#include <QPainterPath>
#include <QtMath>

namespace {

// 统一按 24x24 的逻辑坐标绘制，最后缩放到目标尺寸
const double kUnit = 24.0;

void drawGlyph(QPainter &p, Icons::Glyph g, const QColor &c)
{
    QPen pen(c);
    pen.setWidthF(1.9);
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);

    switch (g) {
    case Icons::Glyph::Dashboard: {
        p.drawRoundedRect(QRectF(3, 3, 8, 8), 2, 2);
        p.drawRoundedRect(QRectF(13, 3, 8, 8), 2, 2);
        p.drawRoundedRect(QRectF(3, 13, 8, 8), 2, 2);
        p.drawRoundedRect(QRectF(13, 13, 8, 8), 2, 2);
        break;
    }
    case Icons::Glyph::Face: {
        p.drawEllipse(QRectF(4, 4, 16, 16));
        p.setBrush(c);
        p.drawEllipse(QPointF(9.2, 10.2), 1.15, 1.15);
        p.drawEllipse(QPointF(14.8, 10.2), 1.15, 1.15);
        p.setBrush(Qt::NoBrush);
        QPainterPath smile;
        smile.moveTo(8.6, 14.6);
        smile.quadTo(12, 17.6, 15.4, 14.6);
        p.drawPath(smile);
        break;
    }
    case Icons::Glyph::Card: {
        p.drawRoundedRect(QRectF(2.5, 5.5, 19, 13), 2.5, 2.5);
        p.drawLine(QPointF(2.5, 10), QPointF(21.5, 10));
        p.drawLine(QPointF(6, 15), QPointF(11, 15));
        break;
    }
    case Icons::Glyph::Users: {
        p.drawEllipse(QPointF(9, 8.5), 3.4, 3.4);
        QPainterPath body;
        body.moveTo(3.2, 20);
        body.quadTo(3.2, 14.2, 9, 14.2);
        body.quadTo(14.8, 14.2, 14.8, 20);
        p.drawPath(body);
        p.drawArc(QRectF(14.2, 5.6, 6.4, 6.4), -70 * 16, 150 * 16);
        p.drawArc(QRectF(13.6, 13.6, 7.6, 7.6), -80 * 16, 110 * 16);
        break;
    }
    case Icons::Glyph::Records: {
        p.drawRoundedRect(QRectF(4, 3, 16, 18), 2.5, 2.5);
        p.drawLine(QPointF(8, 8), QPointF(16, 8));
        p.drawLine(QPointF(8, 12), QPointF(16, 12));
        p.drawLine(QPointF(8, 16), QPointF(13, 16));
        break;
    }
    case Icons::Glyph::Chart: {
        p.drawLine(QPointF(3.5, 20.5), QPointF(21, 20.5));
        p.drawLine(QPointF(6.5, 20.5), QPointF(6.5, 13));
        p.drawLine(QPointF(12, 20.5), QPointF(12, 7.5));
        p.drawLine(QPointF(17.5, 20.5), QPointF(17.5, 10.5));
        break;
    }
    case Icons::Glyph::Settings: {
        p.drawEllipse(QPointF(12, 12), 3.1, 3.1);
        for (int i = 0; i < 8; ++i) {
            const double a = i * M_PI / 4.0;
            const QPointF p1(12 + std::cos(a) * 6.6, 12 + std::sin(a) * 6.6);
            const QPointF p2(12 + std::cos(a) * 9.4, 12 + std::sin(a) * 9.4);
            p.drawLine(p1, p2);
        }
        break;
    }
    case Icons::Glyph::Logout: {
        p.drawLine(QPointF(14, 3.5), QPointF(5, 3.5));
        p.drawLine(QPointF(5, 3.5), QPointF(5, 20.5));
        p.drawLine(QPointF(5, 20.5), QPointF(14, 20.5));
        p.drawLine(QPointF(10, 12), QPointF(21, 12));
        p.drawLine(QPointF(17.2, 8.2), QPointF(21, 12));
        p.drawLine(QPointF(17.2, 15.8), QPointF(21, 12));
        break;
    }
    case Icons::Glyph::Power: {
        p.drawArc(QRectF(4.5, 4.5, 15, 15), 60 * 16, 300 * 16);
        p.drawLine(QPointF(12, 2.6), QPointF(12, 11.5));
        break;
    }
    case Icons::Glyph::Clock: {
        p.drawEllipse(QPointF(12, 12), 8.6, 8.6);
        p.drawLine(QPointF(12, 6.8), QPointF(12, 12.4));
        p.drawLine(QPointF(12, 12.4), QPointF(15.8, 14.6));
        break;
    }
    case Icons::Glyph::Check: {
        pen.setWidthF(2.4);
        p.setPen(pen);
        p.drawLine(QPointF(4.5, 12.6), QPointF(9.6, 17.6));
        p.drawLine(QPointF(9.6, 17.6), QPointF(19.5, 6.6));
        break;
    }
    case Icons::Glyph::Close: {
        pen.setWidthF(2.4);
        p.setPen(pen);
        p.drawLine(QPointF(6, 6), QPointF(18, 18));
        p.drawLine(QPointF(18, 6), QPointF(6, 18));
        break;
    }
    case Icons::Glyph::Warning: {
        QPainterPath tri;
        tri.moveTo(12, 3.2);
        tri.lineTo(21.6, 20);
        tri.lineTo(2.4, 20);
        tri.closeSubpath();
        p.drawPath(tri);
        p.drawLine(QPointF(12, 9), QPointF(12, 14));
        p.setBrush(c);
        p.drawEllipse(QPointF(12, 17), 1.05, 1.05);
        break;
    }
    case Icons::Glyph::Plus: {
        pen.setWidthF(2.3);
        p.setPen(pen);
        p.drawLine(QPointF(12, 5), QPointF(12, 19));
        p.drawLine(QPointF(5, 12), QPointF(19, 12));
        break;
    }
    case Icons::Glyph::Search: {
        p.drawEllipse(QPointF(10.5, 10.5), 6.4, 6.4);
        p.drawLine(QPointF(15.4, 15.4), QPointF(20.6, 20.6));
        break;
    }
    case Icons::Glyph::Money: {
        QPainterPath bag;
        bag.moveTo(7.2, 8.6);
        bag.lineTo(16.8, 8.6);
        bag.quadTo(20.4, 8.6, 19.6, 12.4);
        bag.lineTo(18.4, 17.8);
        bag.quadTo(18, 20, 15.8, 20);
        bag.lineTo(8.2, 20);
        bag.quadTo(6, 20, 5.6, 17.8);
        bag.lineTo(4.4, 12.4);
        bag.quadTo(3.6, 8.6, 7.2, 8.6);
        p.drawPath(bag);
        QPainterPath top;
        top.moveTo(9.4, 8.4);
        top.quadTo(9.4, 4.2, 12, 4.2);
        top.quadTo(14.6, 4.2, 14.6, 8.4);
        p.drawPath(top);
        p.drawLine(QPointF(12, 11.4), QPointF(12, 17));
        break;
    }
    case Icons::Glyph::Camera: {
        p.drawRoundedRect(QRectF(2.6, 6.6, 18.8, 13), 2.6, 2.6);
        p.drawEllipse(QPointF(12, 13.1), 3.6, 3.6);
        p.drawLine(QPointF(9, 6.4), QPointF(10.2, 4.2));
        p.drawLine(QPointF(10.2, 4.2), QPointF(13.8, 4.2));
        p.drawLine(QPointF(13.8, 4.2), QPointF(15, 6.4));
        break;
    }
    case Icons::Glyph::Refresh: {
        p.drawArc(QRectF(4, 4, 16, 16), 40 * 16, 290 * 16);
        QPainterPath ar;
        ar.moveTo(17.2, 1.8);
        ar.lineTo(17.2, 6.4);
        ar.lineTo(12.6, 6.4);
        p.drawPath(ar);
        break;
    }
    case Icons::Glyph::Delete: {
        p.drawLine(QPointF(4, 6.6), QPointF(20, 6.6));
        p.drawLine(QPointF(9.2, 6.4), QPointF(9.2, 3.8));
        p.drawLine(QPointF(9.2, 3.8), QPointF(14.8, 3.8));
        p.drawLine(QPointF(14.8, 3.8), QPointF(14.8, 6.4));
        QPainterPath bin;
        bin.moveTo(6.2, 6.8);
        bin.lineTo(7.4, 19.4);
        bin.quadTo(7.5, 20.6, 8.8, 20.6);
        bin.lineTo(15.2, 20.6);
        bin.quadTo(16.5, 20.6, 16.6, 19.4);
        bin.lineTo(17.8, 6.8);
        p.drawPath(bin);
        p.drawLine(QPointF(10.4, 10.4), QPointF(10.6, 17));
        p.drawLine(QPointF(13.6, 10.4), QPointF(13.4, 17));
        break;
    }
    case Icons::Glyph::Edit: {
        QPainterPath pencil;
        pencil.moveTo(4, 20);
        pencil.lineTo(5, 15.6);
        pencil.lineTo(16.2, 4.4);
        pencil.quadTo(17.4, 3.2, 18.6, 4.4);
        pencil.lineTo(19.6, 5.4);
        pencil.quadTo(20.8, 6.6, 19.6, 7.8);
        pencil.lineTo(8.4, 19);
        pencil.closeSubpath();
        p.drawPath(pencil);
        p.drawLine(QPointF(14.6, 6), QPointF(18, 9.4));
        break;
    }
    case Icons::Glyph::Export: {
        p.drawLine(QPointF(12, 3.4), QPointF(12, 14.6));
        p.drawLine(QPointF(8.2, 10.8), QPointF(12, 14.6));
        p.drawLine(QPointF(15.8, 10.8), QPointF(12, 14.6));
        QPainterPath tray;
        tray.moveTo(4.4, 14.4);
        tray.lineTo(4.4, 19.4);
        tray.quadTo(4.4, 20.6, 5.6, 20.6);
        tray.lineTo(18.4, 20.6);
        tray.quadTo(19.6, 20.6, 19.6, 19.4);
        tray.lineTo(19.6, 14.4);
        p.drawPath(tray);
        break;
    }
    case Icons::Glyph::ArrowRight: {
        p.drawLine(QPointF(5, 12), QPointF(19, 12));
        p.drawLine(QPointF(13, 6), QPointF(19, 12));
        p.drawLine(QPointF(13, 18), QPointF(19, 12));
        break;
    }
    case Icons::Glyph::ArrowLeft: {
        p.drawLine(QPointF(19, 12), QPointF(5, 12));
        p.drawLine(QPointF(11, 6), QPointF(5, 12));
        p.drawLine(QPointF(11, 18), QPointF(5, 12));
        break;
    }
    case Icons::Glyph::Fingerprint: {
        for (int i = 0; i < 3; ++i) {
            const double r = 5.2 + i * 3.0;
            p.drawArc(QRectF(12 - r, 12 - r, r * 2, r * 2), 20 * 16, 140 * 16);
            p.drawArc(QRectF(12 - r, 12 - r, r * 2, r * 2), 200 * 16, 140 * 16);
        }
        break;
    }
    case Icons::Glyph::Chip: {
        p.drawRoundedRect(QRectF(6, 6, 12, 12), 2, 2);
        p.drawRect(QRectF(9.6, 9.6, 4.8, 4.8));
        for (int i = 0; i < 3; ++i) {
            const double o = 9 + i * 3;
            p.drawLine(QPointF(o, 6), QPointF(o, 2.6));
            p.drawLine(QPointF(o, 18), QPointF(o, 21.4));
            p.drawLine(QPointF(6, o), QPointF(2.6, o));
            p.drawLine(QPointF(18, o), QPointF(21.4, o));
        }
        break;
    }
    case Icons::Glyph::Bell: {
        QPainterPath bell;
        bell.moveTo(5.6, 17);
        bell.quadTo(7, 15.4, 7, 11.4);
        bell.quadTo(7, 5.6, 12, 5.6);
        bell.quadTo(17, 5.6, 17, 11.4);
        bell.quadTo(17, 15.4, 18.4, 17);
        bell.closeSubpath();
        p.drawPath(bell);
        p.drawLine(QPointF(10, 19.4), QPointF(14, 19.4));
        p.drawLine(QPointF(12, 5.6), QPointF(12, 3.2));
        break;
    }
    case Icons::Glyph::Shield: {
        QPainterPath sh;
        sh.moveTo(12, 2.8);
        sh.lineTo(20, 6.2);
        sh.lineTo(20, 12);
        sh.quadTo(20, 18.6, 12, 21.4);
        sh.quadTo(4, 18.6, 4, 12);
        sh.lineTo(4, 6.2);
        sh.closeSubpath();
        p.drawPath(sh);
        p.drawLine(QPointF(8.4, 11.8), QPointF(11.2, 14.6));
        p.drawLine(QPointF(11.2, 14.6), QPointF(15.6, 9.2));
        break;
    }
    case Icons::Glyph::Building: {
        p.drawRect(QRectF(4, 4, 10, 17));
        p.drawRect(QRectF(14, 9, 6, 12));
        p.drawLine(QPointF(4, 21), QPointF(20, 21));
        p.drawLine(QPointF(7, 8), QPointF(9, 8));
        p.drawLine(QPointF(7, 12), QPointF(9, 12));
        p.drawLine(QPointF(7, 16), QPointF(9, 16));
        break;
    }
    }
}

} // namespace

namespace Icons {

QPixmap pixmap(Glyph g, int size, const QColor &color)
{
    const int s = qMax(8, size);
    // 高 DPI：1.0 精度即可，Qt 会按 devicePixelRatio 放大，这里直接给清晰位图
    QPixmap pm(s, s);
    pm.fill(Qt::transparent);

    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    const double scale = s / kUnit;
    p.scale(scale, scale);
    drawGlyph(p, g, color);
    p.end();
    return pm;
}

QIcon icon(Glyph g, const QColor &color)
{
    QIcon ic;
    for (int s : {16, 20, 24, 32, 48}) {
        ic.addPixmap(pixmap(g, s, color));
    }
    return ic;
}

QIcon appIcon()
{
    QIcon ic;
    for (int s : {16, 24, 32, 48, 64, 128, 256}) {
        QPixmap pm(s, s);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing, true);

        const double r = s * 0.22;
        QLinearGradient grad(0, 0, s, s);
        grad.setColorAt(0.0, QColor("#3B82F6"));
        grad.setColorAt(1.0, QColor("#0EA5E9"));
        p.setBrush(grad);
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(QRectF(0, 0, s, s), r, r);

        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 255, 255, 240));
        // 简笔人脸
        p.drawEllipse(QPointF(s * 0.5, s * 0.44), s * 0.17, s * 0.19);
        QPainterPath body;
        body.moveTo(s * 0.2, s * 0.85);
        body.quadTo(s * 0.5, s * 0.55, s * 0.8, s * 0.85);
        body.closeSubpath();
        p.drawPath(body);
        p.end();
        ic.addPixmap(pm);
    }
    return ic;
}

} // namespace Icons

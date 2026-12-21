// Draw the small line icons used by the editor and app list at high DPI.
#pragma once
#include <QIcon>
#include <QPainter>
#include <QPainterPath>

enum class Glyph { Photo, Pencil, Up, Down, Save, Cancel, Clock, Previous, Next, Search };

// Paint on a 24-unit grid to keep icon weights consistent.
inline QIcon glyph(Glyph symbol, QColor color = QColor("#eeeeee")) {
    QPixmap pixels(72, 72);
    pixels.fill(Qt::transparent);
    QPainter p(&pixels);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(3,3);
    p.setPen(QPen(color, 1.55, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    switch (symbol) {
    case Glyph::Search:
        p.drawEllipse(QPoint(10,10), 6,6);
        p.drawLine(15,15,21,21);
        break;
    case Glyph::Photo:
        p.drawRoundedRect(QRect(3,3,18,18), 3,3);
        p.drawEllipse(QPoint(8,8), 2,2);
        p.drawPolyline(QPolygon({{4,18},{9,13},{12,16},{17,10},{21,14}}));
        break;
    case Glyph::Pencil:
        p.drawPolygon(QPolygon({{3,21},{4,16},{17,3},{21,7},{8,20}}));
        p.drawLine(14,6,18,10);
        p.drawLine(4,16,8,20);
        break;
    case Glyph::Up:
    case Glyph::Down:
        if (symbol == Glyph::Down) { p.translate(24,24); p.rotate(180); }
        p.drawPolyline(QPolygon({{3,16},{12,7},{21,16}}));
        break;
    case Glyph::Save:
        p.drawPolygon(QPolygon({{3,3},{16,3},{21,8},{21,21},{3,21}}));
        p.drawRect(7,3,8,6);
        p.drawRect(7,13,10,8);
        break;
    case Glyph::Cancel:
        p.drawLine(4,4,20,20);
        p.drawLine(20,4,4,20);
        break;
    case Glyph::Clock:
        p.drawEllipse(QPoint(12,12),9,9);
        p.drawLine(12,6,12,12);
        p.drawLine(12,12,16,14);
        break;
    case Glyph::Next:
    case Glyph::Previous:
        if (symbol == Glyph::Next) { p.translate(24,24); p.rotate(180); }
        p.drawPolyline(QPolygon({{16,4},{8,12},{16,20}}));
        break;
    }
    p.end();
    return QIcon(pixels);
}

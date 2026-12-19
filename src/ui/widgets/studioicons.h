#pragma once
#include <QIcon>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPolygonF>
#include <cmath>
namespace Studio
{
inline QIcon studioIcon(const QString &name, QColor color = QColor("#f1f0f6"))
{
    auto draw = [&](QColor ink)
    {
        QPixmap pixmap(48, 48);
        pixmap.fill(Qt::transparent);
        pixmap.setDevicePixelRatio(2);
        QPainter p(&pixmap);
        p.setRenderHint(QPainter::Antialiasing);
        p.scale(24.0 / 24, 24.0 / 24);
        QPen pen(ink, 1.65, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);
        auto line = [&](qreal a, qreal b, qreal c, qreal d) { p.drawLine(QPointF(a, b), QPointF(c, d)); };
        auto rect = [&](qreal x, qreal y, qreal w, qreal h)
        { p.drawRoundedRect(QRectF(x, y, w, h), 1.5, 1.5); };
        auto poly = [&](std::initializer_list<QPointF> pts)
        {
            QPolygonF polygon;
            for (auto point : pts)
                polygon << point;
            p.drawPolyline(polygon);
        };
        if (name == "brand")
        {
            p.setBrush(ink);
            p.setPen(Qt::NoPen);
            p.drawRoundedRect(QRectF(3, 7, 18, 14), 2, 2);
            p.save();
            p.translate(3, 7);
            p.rotate(-13);
            p.drawRoundedRect(QRectF(0, -5, 18, 5), 1, 1);
            p.setPen(QPen(QColor("#20212a"), 1.5));
            for (int x = 4; x < 17; x += 6)
                line(x, -5, x + 3, 0);
            p.restore();
            p.setBrush(QColor("#24212e"));
            p.setPen(Qt::NoPen);
            p.drawPolygon(QPolygonF{QPointF(10, 10), QPointF(16, 14), QPointF(10, 18)});
        }
        else if (name == "folder")
        {
            poly({{3, 7}, {3, 5}, {9, 5}, {11, 7}, {21, 7}, {21, 20}, {3, 20}, {3, 7}});
            line(3, 9, 21, 9);
        }
        else if (name == "scenes")
        {
            rect(3, 3, 18, 18);
            line(7, 3, 7, 21);
            line(17, 3, 17, 21);
            for (int y = 7; y < 21; y += 5)
            {
                line(3, y, 7, y);
                line(17, y, 21, y);
            }
        }
        else if (name == "user")
        {
            p.drawEllipse(QRectF(8, 3, 8, 8));
            QPainterPath a;
            a.moveTo(3, 21);
            a.cubicTo(3, 14, 6, 13, 12, 13);
            a.cubicTo(18, 13, 21, 14, 21, 21);
            a.closeSubpath();
            p.drawPath(a);
        }
        else if (name == "image" || name == "imageai")
        {
            rect(3, 4, 18, 16);
            p.drawEllipse(QRectF(6, 7, 3, 3));
            poly({{4, 18}, {10, 12}, {14, 16}, {17, 11}, {21, 15}});
            if (name == "imageai")
            {
                line(19, 1, 19, 7);
                line(16, 4, 22, 4);
            }
        }
        else if (name == "script")
        {
            poly({{5, 3}, {15, 3}, {20, 8}, {20, 21}, {5, 21}, {5, 3}});
            poly({{15, 3}, {15, 8}, {20, 8}});
            line(8, 11, 17, 11);
            line(8, 15, 17, 15);
            line(8, 18, 14, 18);
        }
        else if (name == "video" || name == "play")
        {
            if (name == "video")
                rect(3, 5, 18, 14);
            p.setBrush(ink);
            p.drawPolygon(QPolygonF{{9, 8}, {16, 12}, {9, 16}});
        }
        else if (name == "audio")
        {
            const int heights[]{4, 10, 17, 8, 13, 5};
            for (int i = 0; i < 6; i++)
                line(3 + i * 3.5, 12 - heights[i] / 2.0, 3 + i * 3.5, 12 + heights[i] / 2.0);
        }
        else if (name == "mouth")
        {
            QPainterPath a;
            a.moveTo(2, 12);
            a.cubicTo(6, 7, 9, 6, 12, 9);
            a.cubicTo(15, 6, 18, 7, 22, 12);
            a.cubicTo(18, 17, 16, 19, 12, 19);
            a.cubicTo(7, 19, 5, 16, 2, 12);
            p.drawPath(a);
            line(3, 12, 21, 12);
        }
        else if (name == "queue")
        {
            for (int y = 5; y <= 19; y += 7)
            {
                p.drawEllipse(QRectF(3, y - 1, 2, 2));
                line(8, y, 21, y);
            }
        }
        else if (name == "export" || name == "download")
        {
            poly({{4, 12}, {4, 20}, {20, 20}, {20, 12}});
            if (name == "export")
            {
                line(12, 16, 12, 3);
                poly({{7, 8}, {12, 3}, {17, 8}});
            }
            else
            {
                line(12, 3, 12, 16);
                poly({{7, 11}, {12, 16}, {17, 11}});
            }
        }
        else if (name == "settings")
        {
            p.drawEllipse(QRectF(8.5, 8.5, 7, 7));
            QPolygonF pts;
            for (int i = 0; i < 32; i++)
            {
                double a = i * 3.14159265 / 16;
                double r = (i % 4 == 0 || i % 4 == 3) ? 9 : 11;
                pts << QPointF(12 + r * std::cos(a), 12 + r * std::sin(a));
            }
            p.drawPolygon(pts);
        }
        else if (name == "models")
        {
            poly({{2, 7}, {12, 2}, {22, 7}, {12, 12}, {2, 7}});
            poly({{2, 12}, {12, 17}, {22, 12}});
            poly({{2, 17}, {12, 22}, {22, 17}});
        }
        else if (name == "plus")
        {
            line(12, 4, 12, 20);
            line(4, 12, 20, 12);
        }
        else if (name == "trash")
        {
            rect(6, 7, 12, 14);
            line(4, 7, 20, 7);
            line(9, 4, 15, 4);
            line(9, 10, 9, 18);
            line(15, 10, 15, 18);
        }
        else if (name == "copy")
        {
            rect(8, 7, 12, 14);
            poly({{5, 17}, {4, 17}, {4, 3}, {15, 3}, {15, 5}});
        }
        else if (name == "split")
        {
            p.drawEllipse(QRectF(3, 15, 6, 6));
            p.drawEllipse(QRectF(15, 15, 6, 6));
            line(7, 16, 19, 3);
            line(17, 16, 5, 3);
        }
        else if (name == "mic")
        {
            rect(9, 3, 6, 13);
            p.drawArc(QRectF(6, 6, 12, 13), 180 * 16, 180 * 16);
            line(12, 19, 12, 22);
            line(8, 22, 16, 22);
        }
        else if (name == "stop")
        {
            p.setBrush(ink);
            rect(6, 6, 12, 12);
        }
        else if (name == "eye")
        {
            QPainterPath a;
            a.moveTo(2, 12);
            a.quadTo(12, -1, 22, 12);
            a.quadTo(12, 25, 2, 12);
            p.drawPath(a);
            p.drawEllipse(QRectF(9, 9, 6, 6));
        }
        else if (name == "lock")
        {
            rect(6, 10, 12, 11);
            p.drawArc(QRectF(8, 3, 8, 12), 0, 180 * 16);
        }
        else if (name == "search")
        {
            p.drawEllipse(QRectF(3, 3, 12, 12));
            line(14, 14, 21, 21);
        }
        else if (name == "grid")
        {
            for (int x : {3, 13})
                for (int y : {3, 13})
                    rect(x, y, 8, 8);
        }
        else if (name == "check")
        {
            poly({{3, 12}, {9, 18}, {21, 5}});
        }
        else if (name == "cpu" || name == "gpu")
        {
            rect(5, 5, 14, 14);
            rect(8, 8, 8, 8);
            for (int a = 7; a <= 17; a += 5)
            {
                line(a, 2, a, 5);
                line(a, 19, a, 22);
                line(2, a, 5, a);
                line(19, a, 22, a);
            }
        }
        else if (name == "storage")
        {
            rect(3, 5, 18, 15);
            line(3, 14, 21, 14);
            p.drawEllipse(QRectF(6, 16, 2, 2));
        }
        else if (name == "refresh")
        {
            p.drawArc(QRectF(4, 4, 16, 16), 35 * 16, 285 * 16);
            poly({{14, 3}, {21, 3}, {21, 10}});
        }
        else
        {
            rect(3, 4, 18, 16);
            line(7, 8, 17, 8);
            line(7, 12, 17, 12);
            line(7, 16, 14, 16);
        }
        return pixmap;
    };
    QIcon icon;
    icon.addPixmap(draw(color), QIcon::Normal);
    icon.addPixmap(draw(QColor("#16131e")), QIcon::Selected);
    icon.addPixmap(draw(QColor("#77747f")), QIcon::Disabled);
    return icon;
}
inline QIcon actionIcon(const QString &text, bool primary = false)
{
    const auto n = text.toLower();
    QString k;
    if (n.contains("new") || n.contains("add") || n.contains("create"))
        k = "plus";
    else if (n.contains("delete") || n.contains("remove") || n.contains("unregister"))
        k = "trash";
    else if (n.contains("duplicate"))
        k = "copy";
    else if (n.contains("import") || n.contains("open") || n.contains("browse") || n.contains("relink"))
        k = "folder";
    else if (n.contains("export"))
        k = "export";
    else if (n.contains("download") || n.contains("install"))
        k = "download";
    else if (n.contains("record"))
        k = "mic";
    else if (n.contains("stop") || n.contains("cancel"))
        k = "stop";
    else if (n.contains("play") || n.contains("generate"))
        k = "play";
    else if (n.contains("split"))
        k = "split";
    else if (n.contains("retry") || n.contains("refresh"))
        k = "refresh";
    else if (n.contains("validate") || n.contains("assign") || n.contains("save"))
        k = "check";
    if (k.isEmpty())
        return {};
    return studioIcon(k, primary ? QColor("#191522") : QColor("#f1f0f6"));
}
} // namespace Studio

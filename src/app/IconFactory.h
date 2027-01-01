// ============================================================================
// 文件位置: src/app/IconFactory.h (新增文件)
// 作用:     纯 Qt 5.15 QPainterPath 16x16 单色矢量图标工厂
// 优势:     零 QtSvg / 零 OpenGL 依赖，96 DPI CentOS 7 VNC 下像素对齐锐利，
//           自动随当前 9 套主题的文字前景色变色。
// ============================================================================

#pragma once
#include <QColor>
#include <QIcon>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>

namespace svedit {

enum class UiIcon {
    Trace,
    UvmFields,
    Search,
    CommandPalette,
    FsmGraph,
    Settings,
    NewProject,
    NavBack,
    NavForward,
    History,
    DriverJump,
    SplitView,
    Maximize,
};

inline QIcon makeVectorIcon(UiIcon kind, const QColor &strokeColor, int size = 16) {
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);

    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    QPen pen(strokeColor, 1.35, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);

    // 统一按 16x16 坐标系绘制，自动缩放至目标像素尺寸
    const qreal s = size / 16.0;
    p.scale(s, s);

    switch (kind) {
    case UiIcon::Trace: {
        // 上下游驱动/负载分叉树图标
        p.drawEllipse(QPointF(4.0, 4.0), 1.8, 1.8);
        p.drawEllipse(QPointF(12.0, 4.0), 1.8, 1.8);
        p.drawEllipse(QPointF(8.0, 12.0), 1.8, 1.8);
        p.drawLine(QPointF(4.0, 5.8), QPointF(8.0, 10.2));
        p.drawLine(QPointF(12.0, 5.8), QPointF(8.0, 10.2));
        break;
    }
    case UiIcon::UvmFields: {
        // UVM 表格字段注册图标
        p.drawRoundedRect(QRectF(2.2, 2.5, 11.6, 11.0), 1.6, 1.6);
        p.drawLine(QPointF(2.2, 6.2), QPointF(13.8, 6.2));
        p.drawLine(QPointF(6.8, 6.2), QPointF(6.8, 13.5));
        p.drawLine(QPointF(2.2, 9.8), QPointF(13.8, 9.8));
        break;
    }
    case UiIcon::Search: {
        p.drawEllipse(QPointF(7.0, 7.0), 4.2, 4.2);
        p.drawLine(QPointF(10.2, 10.2), QPointF(13.6, 13.6));
        break;
    }
    case UiIcon::CommandPalette: {
        // >_ 命令面板图标
        p.drawRoundedRect(QRectF(2.0, 2.5, 12.0, 11.0), 2.0, 2.0);
        p.drawLine(QPointF(4.8, 6.2), QPointF(7.2, 8.2));
        p.drawLine(QPointF(7.2, 8.2), QPointF(4.8, 10.2));
        p.drawLine(QPointF(8.6, 10.2), QPointF(11.4, 10.2));
        break;
    }
    case UiIcon::FsmGraph: {
        p.drawRoundedRect(QRectF(2.0, 2.5, 4.8, 4.0), 1.2, 1.2);
        p.drawRoundedRect(QRectF(9.2, 9.5, 4.8, 4.0), 1.2, 1.2);
        QPainterPath arc;
        arc.moveTo(6.8, 4.5);
        arc.quadTo(12.2, 4.5, 11.6, 9.5);
        p.drawPath(arc);
        break;
    }
    case UiIcon::Settings: {
        p.drawEllipse(QPointF(8.0, 8.0), 2.4, 2.4);
        p.drawEllipse(QPointF(8.0, 8.0), 5.2, 5.2);
        break;
    }
    case UiIcon::NewProject: {
        QPainterPath folder;
        folder.moveTo(2.2, 4.2);
        folder.lineTo(6.2, 4.2);
        folder.lineTo(7.6, 5.8);
        folder.lineTo(13.8, 5.8);
        folder.lineTo(13.8, 12.8);
        folder.lineTo(2.2, 12.8);
        folder.closeSubpath();
        p.drawPath(folder);
        break;
    }
    case UiIcon::NavBack: {
        p.drawLine(QPointF(12.5, 8.0), QPointF(3.8, 8.0));
        p.drawLine(QPointF(7.2, 4.4), QPointF(3.6, 8.0));
        p.drawLine(QPointF(7.2, 11.6), QPointF(3.6, 8.0));
        break;
    }
    case UiIcon::NavForward: {
        p.drawLine(QPointF(3.5, 8.0), QPointF(12.2, 8.0));
        p.drawLine(QPointF(8.8, 4.4), QPointF(12.4, 8.0));
        p.drawLine(QPointF(8.8, 11.6), QPointF(12.4, 8.0));
        break;
    }
    case UiIcon::History: {
        p.drawArc(QRectF(2.6, 2.6, 10.8, 10.8), 30 * 16, 300 * 16);
        p.drawLine(QPointF(8.0, 5.0), QPointF(8.0, 8.2));
        p.drawLine(QPointF(8.0, 8.2), QPointF(10.6, 9.6));
        break;
    }
    case UiIcon::DriverJump: {
        // 闪电式直达驱动箭头
        QPainterPath bolt;
        bolt.moveTo(9.2, 2.0);
        bolt.lineTo(4.2, 8.6);
        bolt.lineTo(8.0, 8.6);
        bolt.lineTo(6.8, 14.0);
        bolt.lineTo(11.8, 7.4);
        bolt.lineTo(8.0, 7.4);
        bolt.closeSubpath();
        p.drawPath(bolt);
        break;
    }
    case UiIcon::SplitView: {
        p.drawRoundedRect(QRectF(2.2, 2.6, 11.6, 10.8), 1.5, 1.5);
        p.drawLine(QPointF(8.0, 2.6), QPointF(8.0, 13.4));
        break;
    }
    case UiIcon::Maximize: {
        p.drawLine(QPointF(4.0, 10.2), QPointF(8.0, 5.8));
        p.drawLine(QPointF(8.0, 5.8), QPointF(12.0, 10.2));
        break;
    }
    }

    p.end();
    return QIcon(pm);
}

} // namespace svedit

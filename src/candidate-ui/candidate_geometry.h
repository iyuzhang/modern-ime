#pragma once

#include <QRect>

#include <algorithm>
#include <optional>

namespace modernime {
inline constexpr int WINDOW_MARGIN = 16;

inline QRect nativeScreenGeometry(const QRect &geometry, qreal scale) {
    return {geometry.topLeft(), QSize(qRound(geometry.width() * scale), qRound(geometry.height() * scale))};
}

inline QPoint logicalCursorPosition(const QPoint &native, const QPoint &origin, qreal scale) {
    const auto offset = native - origin;
    return origin + QPoint(qRound(offset.x() / scale), qRound(offset.y() / scale));
}

inline QRect candidateWorkArea(const QRect &available) {
    const int horizontalMargin = std::min(WINDOW_MARGIN, available.width() / 8);
    const int verticalMargin = std::min(WINDOW_MARGIN, available.height() / 8);
    return available.adjusted(horizontalMargin, verticalMargin, -horizontalMargin, -verticalMargin);
}

inline QPoint candidateWindowPosition(const QRect &area, const QSize &size, const std::optional<QPoint> &cursor,
                                      int cursorHeight, int topInset) {
    const int rightmost = area.x() + std::max(0, area.width() - size.width());
    const int bottommost = area.y() + std::max(0, area.height() - size.height());
    if (!cursor) return {area.x() + (rightmost - area.x()) / 2, bottommost};

    const int below = cursor->y() + std::max(cursorHeight, 24) + WINDOW_MARGIN - topInset;
    const int above = cursor->y() - WINDOW_MARGIN - size.height();
    const bool preferAbove = below > bottommost && (above >= area.top() || area.top() - above < below - bottommost);
    return {std::clamp(cursor->x(), area.left(), rightmost),
            std::clamp(preferAbove ? above : below, area.top(), bottommost)};
}
}

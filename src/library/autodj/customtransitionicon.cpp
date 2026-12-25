#include "library/autodj/customtransitionicon.h"

#include <QPainter>
#include <QPolygonF>
#include <QStyleOptionViewItem>
#include <QWidget>

namespace {

// The shapes of btn_autodj_custom_transitions.svg
constexpr QSizeF kSymbolSize(28, 12);
const QPolygonF kFromTrack({{0, 0}, {12, 0}, {18, 5}, {0, 5}});
const QPolygonF kToTrack({{28, 12}, {10, 12}, {16, 7}, {28, 7}});

} // namespace

void setCustomTransitionIcon(QStyleOptionViewItem* pOption,
        bool visible,
        const QColor& color) {
    const QSize size =
            kSymbolSize.scaled(QSizeF(kSymbolSize.width(), pOption->fontMetrics.capHeight()),
                               Qt::KeepAspectRatio)
                    .toSize();
    pOption->features |= QStyleOptionViewItem::HasDecoration;
    pOption->decorationSize = size;
    pOption->icon = QIcon();
    if (!visible) {
        return;
    }

    const qreal devicePixelRatio = pOption->widget ? pOption->widget->devicePixelRatioF() : 1.0;
    QPixmap pixmap(size * devicePixelRatio);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.scale(pixmap.width() / kSymbolSize.width(), pixmap.height() / kSymbolSize.height());
    painter.setPen(Qt::NoPen);
    if (pOption->state.testFlag(QStyle::State_Selected)) {
        painter.setBrush(pOption->palette.highlightedText());
    } else {
        painter.setBrush(color.isValid() ? QBrush(color) : pOption->palette.text());
    }
    painter.drawPolygon(kFromTrack);
    painter.drawPolygon(kToTrack);
    painter.end();
    pixmap.setDevicePixelRatio(devicePixelRatio);

    pOption->icon.addPixmap(pixmap);
    // Otherwise the style would tint it.
    pOption->icon.addPixmap(pixmap, QIcon::Selected);
}

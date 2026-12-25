#pragma once

#include <QColor>

class QStyleOptionViewItem;

/// Shows the symbol of custom transitions, like the skins do on the button
/// that enables them, next to the text of an item. If it is not visible, the
/// space for it is kept. It has the color of the text if the item is selected
/// or no valid color is given.
void setCustomTransitionIcon(QStyleOptionViewItem* pOption,
        bool visible,
        const QColor& color = QColor());

#pragma once

class QStyleOptionViewItem;

/// Shows the symbol of custom transitions, like the skins do on the button
/// that enables them, next to the text of an item and in its color. If it is
/// not visible, the space for it is kept.
void setCustomTransitionIcon(QStyleOptionViewItem* pOption, bool visible);

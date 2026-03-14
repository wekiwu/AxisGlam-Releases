// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "tool_button_helpers.h"
#include <QToolButton>

QToolButton* makeToolButton(QWidget* parent, const QIcon &icon, const QSize &iconSize, const QString &tip) {
    auto *b = new QToolButton(parent);
    b->setAutoRaise(true);
    b->setToolButtonStyle(Qt::ToolButtonIconOnly);
    b->setIconSize(iconSize);
    b->setIcon(icon);
    b->setToolTip(tip);
    return b;
}

QToolButton* makeTextToolButton(QWidget* parent, const QString &text, const QString &tip) {
    auto *b = new QToolButton(parent);
    b->setText(text);
    b->setToolTip(tip);
    b->setAutoRaise(true);
    b->setMinimumSize(28, 24);
    return b;
}

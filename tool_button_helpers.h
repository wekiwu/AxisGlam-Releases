// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QToolButton>
#include <QIcon>
#include <QSize>
#include <QWidget>
#include <QString>

// Small helper producing pre-styled QToolButton instances.
QToolButton* makeToolButton(QWidget* parent, const QIcon &icon, const QSize &iconSize, const QString &tip);
QToolButton* makeTextToolButton(QWidget* parent, const QString &text, const QString &tip);

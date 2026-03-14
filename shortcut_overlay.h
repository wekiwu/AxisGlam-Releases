// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QtWidgets/QWidget>
#include <QtWidgets/QDialog>
#include <QtWidgets/QLabel>
#include <QtWidgets/QScrollArea>
#include <QtWidgets/QVBoxLayout>

/**
 * @brief Keyboard shortcuts overlay dialog.
 * 
 * Shows a comprehensive list of keyboard shortcuts organized by category.
 * Activated by pressing '?' key.
 */
class ShortcutOverlay : public QDialog {
	Q_OBJECT
public:
	explicit ShortcutOverlay(QWidget *parent = nullptr);

private:
	void setupUi();
	void addSection(QWidget *parent, QVBoxLayout *layout, const QString &title);
	void addShortcut(QWidget *parent, QVBoxLayout *layout, const QString &keys, const QString &description);
};

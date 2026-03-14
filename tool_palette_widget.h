// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QtWidgets/QWidget>
#include <QtWidgets/QToolButton>
#include <QtWidgets/QButtonGroup>
#include <QtWidgets/QVBoxLayout>
#include <QtWidgets/QLabel>
#include <QtCore/QMap>

class SvgView;

/**
 * @brief Visual tool palette widget for left sidebar.
 * 
 * Displays all drawing tools with icons and tooltips. Currently selected
 * tool is highlighted. Clicking a tool activates it in the SvgView.
 */
class ToolPaletteWidget : public QWidget {
	Q_OBJECT
public:
	explicit ToolPaletteWidget(QWidget *parent = nullptr);
	
	/// Set the currently active tool (updates button selection)
	void setActiveTool(int toolIndex);
	
	/// Get the currently selected tool index
	int activeTool() const;
	
	/// Get the import image button for connecting signals
	QToolButton* importImageButton() const { return importImageButton_; }

signals:
	/// Emitted when user clicks a tool button
	void toolSelected(int toolIndex);

private:
	void setupUi();
	QToolButton* createToolButton(const QString &iconName, const QString &text, const QString &shortcut, const QString &tooltip);

	QButtonGroup *toolButtonGroup_ = nullptr;
	QVBoxLayout *layout_ = nullptr;
	QMap<int, QToolButton*> toolButtons_;
	QToolButton *importImageButton_ = nullptr;
};

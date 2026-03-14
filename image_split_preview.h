// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QDialog>
#include <QVector>

#include "raster_toolchain.h"

class QListWidget;
class QLabel;
class QPushButton;

class ImageSplitPreviewDialog : public QDialog {
	Q_OBJECT
public:
	ImageSplitPreviewDialog(const QVector<laserapp::SplitComponent> &components, QWidget *parent=nullptr);
	QVector<int> selectedIndices() const;

private slots:
	void onCurrentChanged(int row);

private:
	QListWidget *m_list = nullptr;
	QLabel *m_preview = nullptr;
	QVector<laserapp::SplitComponent> m_components;
};

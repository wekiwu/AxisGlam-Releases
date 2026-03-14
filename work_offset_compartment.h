// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// work_offset_compartment.h — Canvas compartment for G54-G59 work offsets.

#include "canvas_compartment.h"
#include "work_offset_manager.h"
#include <QTableWidget>
#include <QPushButton>
#include <QLabel>
#include <QComboBox>

namespace laserapp {

class LaserController;

class WorkOffsetCompartment : public CanvasCompartment {
	Q_OBJECT

public:
	explicit WorkOffsetCompartment(QWidget *parent = nullptr);

	void setController(LaserController *ctrl) { controller_ = ctrl; }
	void refreshTable();

signals:
	void workOffsetSelected(int index);
	void sendGcodeRequested(const QString &gcode);

protected:
	void createContent() override;

private slots:
	void onActiveChanged(int comboIndex);
	void onSetFromCurrent(int offsetIndex);
	void onClearOffset(int offsetIndex);
	void onSendToMachine(int offsetIndex);
	void onGoToOffset(int offsetIndex);
	void onSendAll();
	void onCellEdited(int row, int column);

private:
	void setupActiveSelector();
	void setupOffsetTable();

	LaserController *controller_ = nullptr;
	QLabel *headerLabel_ = nullptr;
	QComboBox *activeCombo_ = nullptr;
	QTableWidget *offsetTable_ = nullptr;
	QPushButton *sendAllBtn_ = nullptr;
};

} // namespace laserapp

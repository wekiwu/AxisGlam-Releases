// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// cam_compartment.h — CAM operations CanvasCompartment.
//
// UI for managing CNC milling operations: stock setup, operation list,
// per-operation parameters, and G-code generation.

#include "canvas_compartment.h"
#include "cam_project.h"

#include <QTableWidget>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QPushButton>
#include <QLabel>
#include <QTextEdit>

namespace laserapp {

class CamCompartment : public CanvasCompartment {
	Q_OBJECT

public:
	explicit CamCompartment(QWidget *parent = nullptr);
	~CamCompartment() override;

	/// Set the contour (QPainterPath) for operations.
	void setContour(const QPainterPath &contour);

	/// Access the current CAM job.
	const CamJob &job() const { return job_; }

signals:
	void gcodeGenerated(const QString &gcode);
	void operationSelected(int index);

protected:
	void createContent() override;

private:
	void setupStockFields();
	void setupOperationTable();
	void setupOperationEditor();
	void setupButtons();

	void refreshOperationTable();
	void updateStockFromUI();
	void updateContourInfo();
	void showOperationEditor(int opIndex);

	QString lastGeneratedGcode_;

	// Slots
	void onAddOperation();
	void onRemoveOperation();
	void onDuplicateOperation();
	void onMoveUp();
	void onMoveDown();
	void onGenerate();
	void onSaveGcode();
	void updateEstimatedTime();
	void onTableSelectionChanged();

	CamJob job_;
	QPainterPath currentContour_;
	int selectedOp_ = -1;

	// Stock fields
	QDoubleSpinBox *stockWidthSpin_ = nullptr;
	QDoubleSpinBox *stockHeightSpin_ = nullptr;
	QDoubleSpinBox *stockThickSpin_ = nullptr;

	// Operation table
	QTableWidget *opTable_ = nullptr;
	QLabel *headerLabel_ = nullptr;

	// Buttons
	QPushButton *addBtn_ = nullptr;
	QPushButton *removeBtn_ = nullptr;
	QPushButton *dupOpBtn_ = nullptr;
	QPushButton *upBtn_ = nullptr;
	QPushButton *downBtn_ = nullptr;
	QPushButton *generateBtn_ = nullptr;

	// Result
	QTextEdit *resultText_ = nullptr;
	QComboBox *postProcessorCombo_ = nullptr;
	QLabel *estimatedTimeLabel_ = nullptr;
	QLabel *contourInfoLabel_ = nullptr;
	QPushButton *saveGcodeBtn_ = nullptr;
	QPushButton *copyGcodeBtn_ = nullptr;
};

} // namespace laserapp

// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#ifndef LAYER_TOOLBAR_COMPARTMENT_H
#define LAYER_TOOLBAR_COMPARTMENT_H

#include "canvas_compartment.h"
#include "svg_structured.h"
#include <QLineEdit>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QCheckBox>
#include <QPushButton>
#include <QWidget>

/**
 * @brief Floating overlay compartment for layer property editing.
 * 
 * Mirrors the functionality of the top toolbar but as a draggable overlay on the canvas.
 * Syncs with the main layer properties toolbar for consistency.
 */
class LayerToolbarCompartment : public CanvasCompartment {
	Q_OBJECT
public:
	explicit LayerToolbarCompartment(QWidget *parent = nullptr);
	void refreshThemeStyling();
	
	// Accessors for main window to wire up connections
	QLineEdit* nameEdit() const { return nameEdit_; }
	QComboBox* typeCombo() const { return typeCombo_; }
	QComboBox* modeCombo() const { return modeCombo_; }
	QDoubleSpinBox* speedSpin() const { return speedSpin_; }
	QDoubleSpinBox* powerSpin() const { return powerSpin_; }
	QSpinBox* passesSpin() const { return passesSpin_; }

signals:
	void advancedClicked();
	void closeRequested();

protected:
	void createContent() override;

private:
	QLineEdit *nameEdit_ = nullptr;
	QComboBox *typeCombo_ = nullptr;
	QComboBox *modeCombo_ = nullptr;
	QDoubleSpinBox *speedSpin_ = nullptr;
	QDoubleSpinBox *powerSpin_ = nullptr;
	QSpinBox *passesSpin_ = nullptr;
	
	QPushButton *advancedBtn_ = nullptr;
	QPushButton *closeBtn_ = nullptr;
};

#endif // LAYER_TOOLBAR_COMPARTMENT_H

// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#ifndef ADVANCED_LAYER_PROPERTIES_COMPARTMENT_H
#define ADVANCED_LAYER_PROPERTIES_COMPARTMENT_H

#include "canvas_compartment.h"
#include <QCheckBox>
#include <QComboBox>

class AdvancedLayerPropertiesCompartment : public CanvasCompartment {
	Q_OBJECT
public:
	explicit AdvancedLayerPropertiesCompartment(QWidget *parent = nullptr);
	void refreshThemeStyling();
	
	// Accessors for main window to wire up connections
	QCheckBox* wobbleCheck() const { return wobbleCheck_; }
	QComboBox* wobblePatternCombo() const { return wobblePatternCombo_; }
	QComboBox* fillStrategyCombo() const { return fillStrategyCombo_; }
	QComboBox* penboxCombo() const { return penboxCombo_; }
	QCheckBox* visibleCheck() const { return visibleCheck_; }
	QCheckBox* lockedCheck() const { return lockedCheck_; }

protected:
	void createContent() override;

private:
	QCheckBox *wobbleCheck_ = nullptr;
	QComboBox *wobblePatternCombo_ = nullptr;
	QComboBox *fillStrategyCombo_ = nullptr;
	QComboBox *penboxCombo_ = nullptr;
	QCheckBox *visibleCheck_ = nullptr;
	QCheckBox *lockedCheck_ = nullptr;
};

#endif // ADVANCED_LAYER_PROPERTIES_COMPARTMENT_H

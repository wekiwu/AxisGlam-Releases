// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QWidget>
#include <QColor>
#include "profiles_manager.h"

class QLineEdit;
class QComboBox;
class QDoubleSpinBox;
class QCheckBox;
class QGroupBox;
class QScrollArea;

/**
 * @brief Reusable grouped machine profile editor form.
 *
 * Embeddable in any parent (CanvasCompartment, QTabWidget tab,
 * QDialog, etc.). Contains NO save/cancel buttons -- the host
 * is responsible for triggering saves via collectProfile().
 */
class MachineProfileEditor : public QWidget {
	Q_OBJECT

public:
	explicit MachineProfileEditor(QWidget *parent = nullptr);
	~MachineProfileEditor() override = default;

	/// Populate all form fields from an existing profile.
	void loadProfile(const ProfilesManager::MachineProfile &profile);

	/// Read current form values back into a MachineProfile struct.
	ProfilesManager::MachineProfile collectProfile() const;

	/// Set the accent colour used for group-box borders and label tinting.
	void setAccentColor(const QColor &color);

	/// Returns current value of the name field.
	QString profileName() const;

signals:
	/// Emitted whenever any field value changes.
	void profileModified();

private:
	void buildUi();
	void buildWorkspaceGroup();
	void buildConnectionGroup();
	void buildLaserGroup();
	void buildMotionSafetyGroup();
	void updateEndpointPlaceholder();
	QString groupBoxStyleSheet() const;
	QString fieldStyleSheet() const;
	QString labelStyleSheet() const;
	QString checkboxStyleSheet() const;
	QWidget *makeEditorRow(const QString &labelText, QWidget *field);

	QColor accentColor_{79, 170, 255};

	// Workspace group
	QGroupBox      *workspaceGroup_   = nullptr;
	QLineEdit      *nameEdit_         = nullptr;
	QComboBox      *machineTypeCombo_ = nullptr;
	QDoubleSpinBox *widthSpin_        = nullptr;
	QDoubleSpinBox *heightSpin_       = nullptr;

	// Connection group
	QGroupBox      *connectionGroup_  = nullptr;
	QComboBox      *connTypeCombo_    = nullptr;
	QLineEdit      *endpointEdit_     = nullptr;
	QComboBox      *baudCombo_        = nullptr;

	// Laser group
	QGroupBox      *laserGroup_       = nullptr;
	QDoubleSpinBox *laserPowerSpin_   = nullptr;
	QDoubleSpinBox *beamWidthSpin_    = nullptr;
	QDoubleSpinBox *feedRateSpin_     = nullptr;

	// Motion / Safety group
	QGroupBox *motionGroup_     = nullptr;
	QComboBox *originCombo_     = nullptr;
	QCheckBox *invertYCheck_    = nullptr;
	QCheckBox *autoHomeCheck_   = nullptr;
	QCheckBox *autoUnlockCheck_ = nullptr;
};

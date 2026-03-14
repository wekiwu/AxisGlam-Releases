// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QDialog>
#include <QVariantMap>
#include <QVector>
#include <memory>

class GearAnimationWidget;

/**
 * GearAnimatorDialog: Interactive gear meshing preview window
 * 
 * Allows users to:
 * - Configure two gears and see them mesh in real-time
 * - Control animation speed and direction
 * - Visualize pressure angles, involutes, and contact points
 * - Compare different gear configurations
 */
class GearAnimatorDialog : public QDialog {
	Q_OBJECT
public:
	enum class GeneratorTarget {
		GearPair,
		GearTrain,
		InternalGearPinion,
		RackPinion,
		Planetary,
		Mechanism,
		HelicalPair,
		BevelPair,
		WormGear,
	};

	enum class SetupMode {
		TwoExternalGears,
		InternalAndPinion,
		RackAndPinion,
		Planetary,
		GearTrainSolver,
		PulleyBelt,
		Ratchet,
		MechanismBuilder,
		HelicalPair,
		BevelPair,
		WormGear,
	};

	explicit GearAnimatorDialog(QWidget *parent = nullptr);
	~GearAnimatorDialog();

	// Pre-configure with known gear pair
	void setupGearPair(int teeth1, int teeth2, double moduleMm = 2.0, double pressureAngleDeg = 20.0);
	void setupInternalGear(int ringTeeth, int pinionTeeth, double moduleMm = 2.0, double pressureAngleDeg = 20.0);
	void setupRackPinion(int pinionTeeth, int rackModule, double moduleMm = 2.0, double pressureAngleDeg = 20.0);

signals:
	void requestApplyToCanvas(GearAnimatorDialog::GeneratorTarget target,
									const QVariantMap &payload);
	void requestOpenGearTrainSolver();

private slots:
	void onGear1TeethChanged(int value);
	void onGear2TeethChanged(int value);
	void onModuleChanged(double value);
	void onPressureAngleChanged(double value);
	void onSetupModeChanged(int index);
	void onUseConfigurationClicked();
	void onPlayClicked();
	void onPauseClicked();
	void onSpeedChanged(double rpm);
	void onShowOption(int state);
	void updateGearInfo();
	void updateAnalysis();

private:
	void setupUI();
	void connectSignals();
	void applyCurrentConfig();
	void updateModeLabels();
	void recomputeGearTrainSolutions();
	void syncGearTrainPreviewFromSelection();
	void rebuildGearTrainBranchesTable();
	void addGearTrainBranch();
	void removeSelectedGearTrainBranch();
	void recomputeGearTrainBranchDrivenTeeth(int rowIndex);
	int currentGearTrainTeeth(int gearIndex) const;
	void setupSampleMechanism(int sampleIndex);
	void rebuildMechanismTables();
	void addMechanismNode(int typeIndex);
	void removeSelectedMechanismNode();
	void addMechanismEdge(int typeIndex);
	void removeSelectedMechanismEdge();

	std::unique_ptr<GearAnimationWidget> animWidget_;
	SetupMode setupMode_ = SetupMode::TwoExternalGears;
	SetupMode lastSetupMode_ = SetupMode::TwoExternalGears;

	// UI pointers for signal/slot connections
	class QLabel *setupModeLabel_;
	class QComboBox *setupModeCombo_;
	class QLabel *gear1Label_;
	class QSpinBox *gear1TeethSpin_;
	class QLabel *gear2Label_;
	class QSpinBox *gear2TeethSpin_;
	class QLabel *planetCountLabel_;
	class QSpinBox *planetCountSpin_;
	class QLabel *planetLockLabel_;
	class QComboBox *planetLockCombo_;
	class QGroupBox *gearTrainGroup_;
	class QGroupBox *mechanismGroup_;
	class QCheckBox *mechanismAutoLayoutCheck_;
	class QPushButton *mechanismSampleChainButton_;
	class QPushButton *mechanismSampleBranchButton_;
	class QPushButton *mechanismSampleInternalButton_;
	class QPushButton *mechanismSampleBeltButton_;
	class QPushButton *mechanismSampleRatchetButton_;
	class QTableWidget *mechanismNodesTable_;
	class QPushButton *mechanismAddGearNodeButton_;
	class QPushButton *mechanismAddInternalNodeButton_;
	class QPushButton *mechanismAddRackNodeButton_;
	class QPushButton *mechanismAddPulleyNodeButton_;
	class QPushButton *mechanismAddRatchetNodeButton_;
	class QPushButton *mechanismRemoveNodeButton_;
	class QTableWidget *mechanismEdgesTable_;
	class QPushButton *mechanismAddExternalEdgeButton_;
	class QPushButton *mechanismAddInternalEdgeButton_;
	class QPushButton *mechanismAddRigidEdgeButton_;
	class QPushButton *mechanismAddBeltEdgeButton_;
	class QPushButton *mechanismAddOneWayEdgeButton_;
	class QPushButton *mechanismRemoveEdgeButton_;
	class QDoubleSpinBox *gearTrainTargetRatioSpin_;
	class QSpinBox *gearTrainMinTeethSpin_;
	class QSpinBox *gearTrainMaxTeethSpin_;
	class QComboBox *gearTrainStagesCombo_;
	class QCheckBox *gearTrainLayerOffsetCheck_;
	class QCheckBox *gearTrainLayerOffsetAutoCheck_;
	class QDoubleSpinBox *gearTrainLayerOffsetSpin_;
	class QTableWidget *gearTrainSolutionsTable_;
	class QLabel *gearTrainStatusLabel_;
	class QTableWidget *gearTrainBranchesTable_;
	class QPushButton *gearTrainAddBranchButton_;
	class QPushButton *gearTrainRemoveBranchButton_;
	class QDoubleSpinBox *moduleSpin_;
	class QDoubleSpinBox *pressureAngleSpin_;
	class QDoubleSpinBox *backlashSpin_;
	class QDoubleSpinBox *clearanceSpin_;
	class QDoubleSpinBox *kerfSpin_;
	class QDoubleSpinBox *speedSpin_;
	class QLabel *infoLabel_;
	class QCheckBox *pitchCirclesCheck_;
	class QCheckBox *baseCirclesCheck_;
	class QCheckBox *involutesCheck_;
	class QCheckBox *contactPointsCheck_;
	class QCheckBox *centerMarkersCheck_;
	class QCheckBox *groupOutputCheck_;
	class QTabWidget *optionsTabs_;

	// Gear A options
	class QDoubleSpinBox *gearABoreSpin_;
	class QComboBox *gearABoreShapeCombo_;
	class QDoubleSpinBox *gearADFlatSpin_;
	class QCheckBox *gearAKeyEnableCheck_;
	class QDoubleSpinBox *gearAKeyWidthSpin_;
	class QDoubleSpinBox *gearAKeyDepthSpin_;
	class QDoubleSpinBox *gearAKeyAngleSpin_;
	class QCheckBox *gearAHubEnableCheck_;
	class QDoubleSpinBox *gearAHubDiameterSpin_;
	class QCheckBox *gearAHolesEnableCheck_;
	class QSpinBox *gearAHolesCountSpin_;
	class QDoubleSpinBox *gearAHolesBcdSpin_;
	class QDoubleSpinBox *gearAHolesDiaSpin_;
	class QCheckBox *gearASpokesEnableCheck_;
	class QSpinBox *gearASpokesCountSpin_;
	class QDoubleSpinBox *gearASpokesWidthSpin_;
	class QCheckBox *gearASolidSpokesEnableCheck_;
	class QSpinBox *gearASolidSpokesCountSpin_;
	class QDoubleSpinBox *gearASolidSpokesWidthSpin_;

	// Gear B options
	class QDoubleSpinBox *gearBBoreSpin_;
	class QComboBox *gearBBoreShapeCombo_;
	class QDoubleSpinBox *gearBDFlatSpin_;
	class QCheckBox *gearBKeyEnableCheck_;
	class QDoubleSpinBox *gearBKeyWidthSpin_;
	class QDoubleSpinBox *gearBKeyDepthSpin_;
	class QDoubleSpinBox *gearBKeyAngleSpin_;
	class QCheckBox *gearBHubEnableCheck_;
	class QDoubleSpinBox *gearBHubDiameterSpin_;
	class QCheckBox *gearBHolesEnableCheck_;
	class QSpinBox *gearBHolesCountSpin_;
	class QDoubleSpinBox *gearBHolesBcdSpin_;
	class QDoubleSpinBox *gearBHolesDiaSpin_;
	class QCheckBox *gearBSpokesEnableCheck_;
	class QSpinBox *gearBSpokesCountSpin_;
	class QDoubleSpinBox *gearBSpokesWidthSpin_;
	class QCheckBox *gearBSolidSpokesEnableCheck_;
	class QSpinBox *gearBSolidSpokesCountSpin_;
	class QDoubleSpinBox *gearBSolidSpokesWidthSpin_;

	// Gear C options (sun)
	class QDoubleSpinBox *gearCBoreSpin_;
	class QComboBox *gearCBoreShapeCombo_;
	class QDoubleSpinBox *gearCDFlatSpin_;
	class QCheckBox *gearCKeyEnableCheck_;
	class QDoubleSpinBox *gearCKeyWidthSpin_;
	class QDoubleSpinBox *gearCKeyDepthSpin_;
	class QDoubleSpinBox *gearCKeyAngleSpin_;
	class QCheckBox *gearCHubEnableCheck_;
	class QDoubleSpinBox *gearCHubDiameterSpin_;
	class QCheckBox *gearCHolesEnableCheck_;
	class QSpinBox *gearCHolesCountSpin_;
	class QDoubleSpinBox *gearCHolesBcdSpin_;
	class QDoubleSpinBox *gearCHolesDiaSpin_;
	class QCheckBox *gearCSpokesEnableCheck_;
	class QSpinBox *gearCSpokesCountSpin_;
	class QDoubleSpinBox *gearCSpokesWidthSpin_;
	class QCheckBox *gearCSolidSpokesEnableCheck_;
	class QSpinBox *gearCSolidSpokesCountSpin_;
	class QDoubleSpinBox *gearCSolidSpokesWidthSpin_;

	// Rack options
	class QCheckBox *rackHolesEnableCheck_;
	class QSpinBox *rackHolesCountSpin_;
	class QDoubleSpinBox *rackHolesDiaSpin_;
	class QDoubleSpinBox *rackHolesEdgeSpin_;
	class QDoubleSpinBox *rackHeightSpin_;
	class QPushButton *useConfigButton_;

	// Material and analysis options
	class QComboBox *materialACombo_;
	class QComboBox *materialBCombo_;
	class QLabel *analysisLabel_;

	struct GearTrainSolutionRow {
		int z1 = 0;
		int z2 = 0;
		int z3 = 0;
		int z4 = 0;
		double ratio = 1.0;
		double error = 0.0;
	};
	QVector<GearTrainSolutionRow> gearTrainSolutions_;
	int gearTrainSelectedIndex_ = -1;

	struct GearTrainBranchRow {
		int sourceGear = 4; // 1..4 (G1..G4)
		double reduction = 2.0; // target reduction (out/in)
		double angleDeg = 0.0; // placement angle around source center
		int drivenTeeth = 0; // computed
	};
	QVector<GearTrainBranchRow> gearTrainBranches_;
	int mechanismSampleIndex_ = 0;
	struct MechanismNodeRow {
		int typeIndex = 0; // 0 gear, 1 internal, 2 rack, 3 pulley, 4 ratchet
		int teeth = 20;
		double x = 0.0;
		double y = 0.0;
		bool lock = false;
	};
	struct MechanismEdgeRow {
		int typeIndex = 0; // 0 mesh, 1 internal, 2 rigid, 3 rack, 4 belt, 5 one-way
		int from = 0;
		int to = 0;
		double angleDeg = 0.0;
	};
	QVector<MechanismNodeRow> mechanismNodes_;
	QVector<MechanismEdgeRow> mechanismEdges_;
};

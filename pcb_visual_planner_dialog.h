// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QDialog>
#include <QHash>
#include <QImage>
#include <QPointF>
#include <QSet>

#include "pcb_design_types.h"

class QGraphicsScene;
class QGraphicsView;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QComboBox;
class QTableWidget;

namespace laserapp {

class PcbVisualPlannerDialog : public QDialog {
	Q_OBJECT

public:
	explicit PcbVisualPlannerDialog(QWidget *parent, const QString &initialPrompt);

private:
	void rebuildFromPrompt();
	void rebuildScene();
	void rebuildComponentTable();
	void rebuildNetRows();
	void rebuildPinMapRows();
	void rebuildNetClassRows();
	void rebuildTraceRows();
	void onComponentMoved(const QString &reference, const QPointF &scenePos);
	void addManualComponent(const QString &type, const QString &value, const QString &footprint);
	void importIcSerialCodes();
	void reverseEngineerFromImage();
	void autoExtractTraceNetsFromImage(const QImage &src);
	void syncSpecFromTable();
	void syncNetRowsFromTable();
	void syncPinMapRowsToSpec();
	void syncNetClassRowsFromTable();
	void syncTraceRowsFromTable();
	QString effectiveNetClass(const QString &netName) const;
	CircuitTestReport evaluateLiveCircuitChecks() const;
	void refreshErcBadgeStrip();
	void applyConstraintProfile(const QString &profileName);
	void previewRuleImpact();
	void autoFixTraceNetMismatches();
	void jumpToFirstConflict();
	void exportPinMapCsv();
	void importPinMapCsv();
	void mergeNetsDialog();
	void copyNetlistToClipboard();
	void copyReportToClipboard();
	void exportRapidPrototypeOutputs();
	QString buildReportText();

private:
	QPlainTextEdit *promptEdit_ = nullptr;
	QGraphicsView *boardView_ = nullptr;
	QGraphicsScene *boardScene_ = nullptr;
	QTableWidget *componentsTable_ = nullptr;
	QTableWidget *netsTable_ = nullptr;
	QTableWidget *pinMapTable_ = nullptr;
	QTableWidget *netClassTable_ = nullptr;
	QTableWidget *tracesTable_ = nullptr;
	QLineEdit *boardWidthEdit_ = nullptr;
	QLineEdit *boardHeightEdit_ = nullptr;
	QLineEdit *layersEdit_ = nullptr;
	QLabel *ercSummaryLabel_ = nullptr;
	QPushButton *ercShowAllBtn_ = nullptr;
	QPushButton *ercShowErrorsBtn_ = nullptr;
	QPushButton *ercShowWarningsBtn_ = nullptr;
	QComboBox *constraintProfileCombo_ = nullptr;
	QPushButton *previewImpactBtn_ = nullptr;
	QImage sourceBoardImage_;
	QString sourceBoardImagePath_;
	QStringList extractedIcLabels_;

	PcbDesignSpec spec_;
	CircuitTestReport report_;
	RapidPrototypePlan prototypePlan_;
	FullWorkingCircuit circuit_;

	QHash<QString, QPointF> componentPositions_;
	QHash<QString, class QGraphicsRectItem *> componentItems_;

	struct PcbTraceSegment {
		QString netName;
		QPointF from;
		QPointF to;
	};

	struct NetClassConstraint {
		QString name;
		double minTraceWidthMm = 0.2;
		double minClearanceMm = 0.2;
	};
	QVector<NetClassConstraint> netClassConstraints_;
	QHash<QString, QString> netClassOverrides_;
	QSet<QString> lockedNetClasses_;
	QHash<QString, PcbIssueSeverity> severityOverrides_;

	enum class ErcFilterMode {
		All,
		Errors,
		Warnings
	};
	ErcFilterMode ercFilterMode_ = ErcFilterMode::All;

	QVector<PcbTraceSegment> traceSegments_;
};

} // namespace laserapp

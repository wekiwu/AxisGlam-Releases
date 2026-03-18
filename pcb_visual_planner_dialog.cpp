// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "pcb_visual_planner_dialog.h"

#include "pcb_prompt_planner.h"
#include "ai/ai_model_runner.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFile>
#include <QFileInfo>
#include <QFormLayout>
#include <QGraphicsLineItem>
#include <QGraphicsPixmapItem>
#include <QGraphicsRectItem>
#include <QGraphicsScene>
#include <QGraphicsSimpleTextItem>
#include <QGraphicsView>
#include <QGridLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QSet>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTextStream>
#include <QFutureWatcher>
#include <QProgressDialog>
#include <QQueue>
#include <QtConcurrent>
#include <QTimer>
#include <QVBoxLayout>

#include <limits>

namespace laserapp {

namespace {

static constexpr double kBoardSceneScale = 3.0;  // scene units per board mm
static constexpr double kComponentW      = 84.0; // component box width (scene units)
static constexpr double kComponentH      = 36.0; // component box height (scene units)
static constexpr double kMaxBlobAspect   = 7.5;  // blobs elongated beyond this are wires, skip
static constexpr double kTraceMinAspect  = 2.3;  // blobs below this aspect are not traces

class PcbComponentItem : public QGraphicsRectItem {
public:
	PcbComponentItem(const QString &reference,
				 const QRectF &rect,
				 const std::function<void(const QString &, const QPointF &)> &moveCallback)
		: QGraphicsRectItem(rect), reference_(reference), moveCallback_(moveCallback)
	{
		setFlag(QGraphicsItem::ItemIsMovable, true);
		setFlag(QGraphicsItem::ItemIsSelectable, true);
		setFlag(QGraphicsItem::ItemSendsGeometryChanges, true);
		setBrush(QColor(24, 120, 185, 48));
		setPen(QPen(QColor(24, 120, 185), 1.4));
		auto *label = new QGraphicsSimpleTextItem(reference_, this);
		label->setBrush(Qt::black);
		label->setPos(6.0, 4.0);
	}

protected:
	QVariant itemChange(GraphicsItemChange change, const QVariant &value) override
	{
		const QVariant ret = QGraphicsRectItem::itemChange(change, value);
		if (change == QGraphicsItem::ItemPositionHasChanged && moveCallback_) {
			moveCallback_(reference_, pos());
		}
		return ret;
	}

private:
	QString reference_;
	std::function<void(const QString &, const QPointF &)> moveCallback_;
};

QString componentRefFromNode(const QString &node)
{
	const int dot = node.indexOf(QLatin1Char('.'));
	if (dot <= 0)
		return node.trimmed();
	return node.left(dot).trimmed();
}

QString componentPinFromNode(const QString &node)
{
	const int dot = node.indexOf(QLatin1Char('.'));
	if (dot <= 0 || dot + 1 >= node.size())
		return QStringLiteral("1");
	return node.mid(dot + 1).trimmed();
}

QString inferNetClass(const QString &netName)
{
	const QString n = netName.trimmed().toUpper();
	if (n.contains(QStringLiteral("GND")) ||
		n.contains(QStringLiteral("VCC")) ||
		n.contains(QStringLiteral("VDD")) ||
		n.contains(QStringLiteral("VBAT")) ||
		n.contains(QStringLiteral("3V3")) ||
		n.contains(QStringLiteral("5V")) ||
		n.contains(QStringLiteral("12V"))) {
		return QStringLiteral("POWER");
	}
	if (n.contains(QStringLiteral("CLK")) ||
		n.contains(QStringLiteral("CLOCK")) ||
		n.contains(QStringLiteral("XTAL")) ||
		n.contains(QStringLiteral("OSC"))) {
		return QStringLiteral("CLOCK");
	}
	return QStringLiteral("SIGNAL");
}

QString sanitizeFileStem(const QString &name)
{
	QString out = name.trimmed();
	if (out.isEmpty())
		out = QStringLiteral("pcb_prototype");
	out.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9_-]+")), QStringLiteral("_"));
	return out;
}

QString footprintFamily(const QString &footprint)
{
	const QString fp = footprint.trimmed().toUpper();
	if (fp.startsWith(QStringLiteral("DIP")))
		return QStringLiteral("DIP");
	if (fp.startsWith(QStringLiteral("SOIC")))
		return QStringLiteral("SOIC");
	if (fp.startsWith(QStringLiteral("QFP")) || fp.startsWith(QStringLiteral("LQFP")))
		return QStringLiteral("QFP");
	if (fp.startsWith(QStringLiteral("QFN")))
		return QStringLiteral("QFN");
	return QString();
}

int pinCountFromFootprint(const QString &footprint, int fallback = 16)
{
	const QString fp = footprint.trimmed().toUpper();
	const QRegularExpression rx(QStringLiteral("(\\d+)"));
	const auto m = rx.match(fp);
	if (m.hasMatch()) {
		bool ok = false;
		const int n = m.captured(1).toInt(&ok);
		if (ok && n > 0)
			return n;
	}
	return fallback;
}

QString resolvePinAliasForComponent(const PcbComponent &component, const QString &rawPin)
{
	const QString token = rawPin.trimmed();
	if (token.isEmpty())
		return QStringLiteral("1");

	bool numeric = false;
	const int numericPin = token.toInt(&numeric);
	if (numeric && numericPin > 0)
		return token;

	const QString family = footprintFamily(component.footprint);
	if (family.isEmpty())
		return token;

	const QString upper = token.toUpper();
	const int maxPin = pinCountFromFootprint(component.footprint, 16);
	const QHash<QString, int> aliasPins = {
		{QStringLiteral("VDD"), 1},
		{QStringLiteral("VCC"), 1},
		{QStringLiteral("AVDD"), 1},
		{QStringLiteral("DVDD"), 1},
		{QStringLiteral("VBAT"), 1},
		{QStringLiteral("VIN"), 1},
		{QStringLiteral("IN"), 1},
		{QStringLiteral("OUT"), std::min(2, maxPin)},
		{QStringLiteral("VOUT"), std::min(2, maxPin)},
		{QStringLiteral("EN"), std::min(3, maxPin)},
		{QStringLiteral("ENABLE"), std::min(3, maxPin)},
		{QStringLiteral("RST"), std::min(4, maxPin)},
		{QStringLiteral("RESET"), std::min(4, maxPin)},
		{QStringLiteral("NRST"), std::min(4, maxPin)},
		{QStringLiteral("SCL"), std::min(5, maxPin)},
		{QStringLiteral("SDA"), std::min(6, maxPin)},
		{QStringLiteral("TX"), std::min(7, maxPin)},
		{QStringLiteral("RX"), std::min(8, maxPin)},
		{QStringLiteral("D+"), std::min(9, maxPin)},
		{QStringLiteral("DP"), std::min(9, maxPin)},
		{QStringLiteral("USB_D+"), std::min(9, maxPin)},
		{QStringLiteral("D-"), std::min(10, maxPin)},
		{QStringLiteral("DM"), std::min(10, maxPin)},
		{QStringLiteral("USB_D-"), std::min(10, maxPin)},
		{QStringLiteral("GND"), maxPin},
		{QStringLiteral("VSS"), maxPin},
		{QStringLiteral("AGND"), maxPin},
		{QStringLiteral("DGND"), maxPin}
	};

	const auto it = aliasPins.constFind(upper);
	if (it != aliasPins.cend())
		return QString::number(std::clamp(*it, 1, maxPin));

	return token;
}

void styleResolvedPinItem(QTableWidgetItem *item, const QString &rawPin, const QString &resolvedPin)
{
	if (!item)
		return;
	const QString raw = rawPin.trimmed();
	const QString resolved = resolvedPin.trimmed();
	if (!raw.isEmpty() && !resolved.isEmpty() && raw.compare(resolved, Qt::CaseInsensitive) != 0) {
		item->setBackground(QColor(255, 244, 196));
		item->setToolTip(QStringLiteral("Alias normalized: %1 -> %2").arg(raw, resolved));
	} else {
		item->setBackground(QBrush());
		item->setToolTip(QString());
	}
}

QPointF packagePinPoint(const QRectF &r, const QString &family, int pinIndex, int pinCount)
{
	const int n = std::max(2, pinCount);
	if (family == QStringLiteral("DIP") || family == QStringLiteral("SOIC")) {
		const int perSide = std::max(1, n / 2);
		if (pinIndex < perSide) {
			const double t = (double(pinIndex) + 0.5) / double(perSide);
			return QPointF(r.left(), r.top() + t * r.height());
		}
		const int j = pinIndex - perSide;
		const int rightCount = std::max(1, n - perSide);
		const double t = (double(j) + 0.5) / double(rightCount);
		return QPointF(r.right(), r.bottom() - t * r.height());
	}

	const int perSide = std::max(1, n / 4);
	if (pinIndex < perSide) {
		const double t = (double(pinIndex) + 0.5) / double(perSide);
		return QPointF(r.left() + t * r.width(), r.top());
	}
	if (pinIndex < 2 * perSide) {
		const double t = (double(pinIndex - perSide) + 0.5) / double(perSide);
		return QPointF(r.right(), r.top() + t * r.height());
	}
	if (pinIndex < 3 * perSide) {
		const double t = (double(pinIndex - 2 * perSide) + 0.5) / double(perSide);
		return QPointF(r.right() - t * r.width(), r.bottom());
	}
	const int leftCount = std::max(1, n - 3 * perSide);
	const double t = (double(pinIndex - 3 * perSide) + 0.5) / double(leftCount);
	return QPointF(r.left(), r.bottom() - t * r.height());
}

QString buildKiCadNetlist(const PcbDesignSpec &spec)
{
	QHash<QString, PcbComponent> componentByRef;
	for (const auto &c : spec.components)
		componentByRef.insert(c.reference.trimmed(), c);

	QString out;
	QTextStream s(&out);
	s << "(export (version D)\n";
	s << "  (design (source \"AxisGlam PCB Visual Planner\") (date \"2026-03-09\"))\n";
	s << "  (components\n";
	for (const auto &c : spec.components) {
		s << "    (comp (ref \"" << c.reference << "\")\n";
		s << "      (value \"" << c.value << "\")\n";
		s << "      (footprint \"" << c.footprint << "\"))\n";
	}
	s << "  )\n";
	s << "  (nets\n";
	for (int i = 0; i < spec.nets.size(); ++i) {
		const auto &n = spec.nets[i];
		s << "    (net (code " << (i + 1) << ") (name \"" << n.name << "\")";
		for (const auto &node : n.nodes) {
			const QString ref = componentRefFromNode(node);
			QString pin = componentPinFromNode(node);
			const auto it = componentByRef.constFind(ref);
			if (it != componentByRef.cend())
				pin = resolvePinAliasForComponent(*it, pin);
			s << " (node (ref \"" << ref << "\") (pin \"" << pin << "\"))";
		}
		s << ")\n";
	}
	s << "  )\n";
	s << ")\n";
	return out;
}

QString buildNetCsv(const PcbDesignSpec &spec)
{
	QString out;
	QTextStream s(&out);
	s << "Net,Node\n";
	for (const auto &n : spec.nets) {
		for (const auto &node : n.nodes)
			s << n.name << ',' << node << "\n";
	}
	return out;
}

QString buildBomCsv(const PcbDesignSpec &spec)
{
	QMap<QString, QStringList> groupedRefs;
	QMap<QString, QStringList> groupedFields;
	for (const auto &c : spec.components) {
		const QString key = c.type + QLatin1Char('|') + c.value + QLatin1Char('|') + c.footprint;
		groupedRefs[key].append(c.reference);
		groupedFields[key] = {c.type, c.value, c.footprint};
	}

	QString out;
	QTextStream s(&out);
	s << "Qty,Type,Value,Footprint,Refs\n";
	for (auto it = groupedRefs.cbegin(); it != groupedRefs.cend(); ++it) {
		const QString key = it.key();
		const QStringList refs = it.value();
		const QStringList fields = groupedFields.value(key);
		s << refs.size() << ',' << fields.value(0) << ',' << fields.value(1) << ',' << fields.value(2)
		  << ',' << refs.join(QStringLiteral(" ")) << "\n";
	}
	return out;
}

QString buildPlacementCsv(const PcbDesignSpec &spec, const QHash<QString, QPointF> &componentPositions)
{
	QString out;
	QTextStream s(&out);
	s << "Ref,Footprint,X_mm,Y_mm,Rotation_deg,Side\n";
	for (const auto &c : spec.components) {
		const QPointF p = componentPositions.value(c.reference, QPointF());
		s << c.reference << ',' << c.footprint << ',' << QString::number(p.x() / kBoardSceneScale, 'f', 3)
		  << ',' << QString::number(p.y() / kBoardSceneScale, 'f', 3) << ",0,Top\n";
	}
	return out;
}

QString buildDrillCsv(const PcbDesignSpec &spec, const QHash<QString, QPointF> &componentPositions)
{
	QString out;
	QTextStream s(&out);
	s << "Ref,Pin,X_mm,Y_mm,Drill_mm,Plated\n";
	for (const auto &c : spec.components) {
		const QString family = footprintFamily(c.footprint);
		if (family != QStringLiteral("DIP"))
			continue;
		const int n = pinCountFromFootprint(c.footprint, 8);
		const QPointF origin = componentPositions.value(c.reference, QPointF()) / kBoardSceneScale;
		const QRectF bodyMm(origin.x(), origin.y(), 12.0, 6.5);
		for (int i = 0; i < n; ++i) {
			const QPointF pp = packagePinPoint(bodyMm, family, i, n);
			s << c.reference << ',' << (i + 1) << ',' << QString::number(pp.x(), 'f', 3) << ','
			  << QString::number(pp.y(), 'f', 3) << ",0.800,Yes\n";
		}
	}
	return out;
}

} // namespace

PcbVisualPlannerDialog::PcbVisualPlannerDialog(QWidget *parent, const QString &initialPrompt)
	: QDialog(parent)
{
	setWindowTitle(QStringLiteral("Visual Circuit + PCB Planner"));
	resize(1320, 840);

	auto *root = new QVBoxLayout(this);

	auto *topSplit = new QHBoxLayout();
	root->addLayout(topSplit, 1);

	auto *leftBox = new QGroupBox(QStringLiteral("Prompt + Board"), this);
	auto *leftLayout = new QVBoxLayout(leftBox);
	topSplit->addWidget(leftBox, 3);

	promptEdit_ = new QPlainTextEdit(leftBox);
	promptEdit_->setPlainText(initialPrompt);
	promptEdit_->setMinimumHeight(120);
	leftLayout->addWidget(promptEdit_);

	auto *promptButtons = new QHBoxLayout();
	auto *regenBtn = new QPushButton(QStringLiteral("Regenerate Visual Plan"), leftBox);
	auto *importIcBtn = new QPushButton(QStringLiteral("Import IC Serial Codes"), leftBox);
	auto *reverseBtn = new QPushButton(QStringLiteral("Reverse Engineer From Image"), leftBox);
	promptButtons->addWidget(regenBtn);
	promptButtons->addWidget(importIcBtn);
	promptButtons->addWidget(reverseBtn);
	promptButtons->addStretch(1);
	leftLayout->addLayout(promptButtons);

	auto *boardMeta = new QGroupBox(QStringLiteral("Board Metadata"), leftBox);
	auto *metaLayout = new QFormLayout(boardMeta);
	boardWidthEdit_ = new QLineEdit(boardMeta);
	boardHeightEdit_ = new QLineEdit(boardMeta);
	layersEdit_ = new QLineEdit(boardMeta);
	constraintProfileCombo_ = new QComboBox(boardMeta);
	constraintProfileCombo_->addItems({
		QStringLiteral("Custom"),
		QStringLiteral("Proto-Fast"),
		QStringLiteral("Signal-Integrity"),
		QStringLiteral("High-Current")
	});
	previewImpactBtn_ = new QPushButton(QStringLiteral("Preview Rule Impact"), boardMeta);
	metaLayout->addRow(QStringLiteral("Width (mm)"), boardWidthEdit_);
	metaLayout->addRow(QStringLiteral("Height (mm)"), boardHeightEdit_);
	metaLayout->addRow(QStringLiteral("Layers"), layersEdit_);
	metaLayout->addRow(QStringLiteral("Constraint Profile"), constraintProfileCombo_);
	metaLayout->addRow(QString(), previewImpactBtn_);
	leftLayout->addWidget(boardMeta);

	boardScene_ = new QGraphicsScene(this);
	boardView_ = new QGraphicsView(boardScene_, leftBox);
	boardView_->setRenderHint(QPainter::Antialiasing, true);
	boardView_->setDragMode(QGraphicsView::RubberBandDrag);
	leftLayout->addWidget(boardView_, 1);

	auto *rightBox = new QGroupBox(QStringLiteral("Visual PCB Planner"), this);
	auto *rightLayout = new QVBoxLayout(rightBox);
	topSplit->addWidget(rightBox, 2);

	auto *ercStrip = new QHBoxLayout();
	ercSummaryLabel_ = new QLabel(QStringLiteral("ERC: pending"), rightBox);
	ercShowAllBtn_ = new QPushButton(QStringLiteral("All"), rightBox);
	ercShowErrorsBtn_ = new QPushButton(QStringLiteral("Errors"), rightBox);
	ercShowWarningsBtn_ = new QPushButton(QStringLiteral("Warnings"), rightBox);
	ercStrip->addWidget(ercSummaryLabel_, 1);
	ercStrip->addWidget(ercShowAllBtn_);
	ercStrip->addWidget(ercShowErrorsBtn_);
	ercStrip->addWidget(ercShowWarningsBtn_);
	rightLayout->addLayout(ercStrip);

	componentsTable_ = new QTableWidget(rightBox);
	componentsTable_->setColumnCount(6);
	componentsTable_->setHorizontalHeaderLabels(
		{QStringLiteral("Ref"), QStringLiteral("Type"), QStringLiteral("Value"), QStringLiteral("Footprint"), QStringLiteral("X"), QStringLiteral("Y")});
	componentsTable_->horizontalHeader()->setStretchLastSection(true);
	componentsTable_->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
	rightLayout->addWidget(new QLabel(QStringLiteral("Components (edit values directly):"), rightBox));
	rightLayout->addWidget(componentsTable_, 2);

	netsTable_ = new QTableWidget(rightBox);
	netsTable_->setColumnCount(4);
	netsTable_->setHorizontalHeaderLabels({QStringLiteral("Net"), QStringLiteral("Class"), QStringLiteral("Lock"), QStringLiteral("Nodes")});
	netsTable_->horizontalHeader()->setStretchLastSection(true);
	netsTable_->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
	rightLayout->addWidget(new QLabel(QStringLiteral("Circuit nets:"), rightBox));
	rightLayout->addWidget(netsTable_, 1);

	pinMapTable_ = new QTableWidget(rightBox);
	pinMapTable_->setColumnCount(4);
	pinMapTable_->setHorizontalHeaderLabels(
		{QStringLiteral("Net"), QStringLiteral("Ref"), QStringLiteral("Pin"), QStringLiteral("Resolved Pin")});
	pinMapTable_->horizontalHeader()->setStretchLastSection(true);
	pinMapTable_->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
	rightLayout->addWidget(new QLabel(QStringLiteral("Per-node pin mapping editor:"), rightBox));
	rightLayout->addWidget(pinMapTable_, 1);

	netClassTable_ = new QTableWidget(rightBox);
	netClassTable_->setColumnCount(3);
	netClassTable_->setHorizontalHeaderLabels(
		{QStringLiteral("Class"), QStringLiteral("Min Trace (mm)"), QStringLiteral("Min Clearance (mm)")});
	netClassTable_->horizontalHeader()->setStretchLastSection(true);
	netClassTable_->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
	rightLayout->addWidget(new QLabel(QStringLiteral("Net class constraints:"), rightBox));
	rightLayout->addWidget(netClassTable_, 1);

	tracesTable_ = new QTableWidget(rightBox);
	tracesTable_->setColumnCount(5);
	tracesTable_->setHorizontalHeaderLabels(
		{QStringLiteral("Net"), QStringLiteral("X1"), QStringLiteral("Y1"), QStringLiteral("X2"), QStringLiteral("Y2")});
	tracesTable_->horizontalHeader()->setStretchLastSection(true);
	tracesTable_->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
	rightLayout->addWidget(new QLabel(QStringLiteral("Auto-traced editable net lines:"), rightBox));
	rightLayout->addWidget(tracesTable_, 1);

	auto *addButtons = new QHBoxLayout();
	auto *addResBtn = new QPushButton(QStringLiteral("Add Resistor"), rightBox);
	auto *addCapBtn = new QPushButton(QStringLiteral("Add Capacitor"), rightBox);
	auto *addIcBtn = new QPushButton(QStringLiteral("Add IC"), rightBox);
	auto *fixPinsBtn = new QPushButton(QStringLiteral("Fix Pins (Normalize)"), rightBox);
	auto *jumpConflictBtn = new QPushButton(QStringLiteral("Jump To Conflict"), rightBox);
	auto *autoFixTraceBtn = new QPushButton(QStringLiteral("Auto-fix Trace Nets"), rightBox);
	auto *mergeNetsBtn = new QPushButton(QStringLiteral("Merge Nets"), rightBox);
	auto *importPinCsvBtn = new QPushButton(QStringLiteral("Import Pin CSV"), rightBox);
	auto *exportPinCsvBtn = new QPushButton(QStringLiteral("Export Pin CSV"), rightBox);
	addButtons->addWidget(addResBtn);
	addButtons->addWidget(addCapBtn);
	addButtons->addWidget(addIcBtn);
	addButtons->addWidget(fixPinsBtn);
	addButtons->addWidget(jumpConflictBtn);
	addButtons->addWidget(autoFixTraceBtn);
	addButtons->addWidget(mergeNetsBtn);
	addButtons->addWidget(importPinCsvBtn);
	addButtons->addWidget(exportPinCsvBtn);
	rightLayout->addLayout(addButtons);

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
	auto *copyReportBtn = buttons->addButton(QStringLiteral("Copy Visual Plan Report"), QDialogButtonBox::ActionRole);
	auto *copyNetlistBtn = buttons->addButton(QStringLiteral("Copy Netlist JSON"), QDialogButtonBox::ActionRole);
	auto *exportRapidBtn = buttons->addButton(QStringLiteral("Export Rapid Outputs"), QDialogButtonBox::ActionRole);
	auto *sendToLayoutBtn = buttons->addButton(QStringLiteral("Open in PCB Layout \u2192"), QDialogButtonBox::ActionRole);
	sendToLayoutBtn->setToolTip(QStringLiteral("Send the current board spec and component positions to the PCB Layout canvas for routing"));
	root->addWidget(buttons);

	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	connect(sendToLayoutBtn, &QPushButton::clicked, this, [this]() {
		syncSpecFromTable();
		emit plannerBoardExported(spec_, componentPositions_);
		QMessageBox::information(this, QStringLiteral("PCB Layout"),
			QStringLiteral("Design sent to the PCB Layout canvas.\n\n"
			               "Close this dialog or switch to the PCB dock to continue routing."));
	});
	connect(regenBtn, &QPushButton::clicked, this, [this]() { rebuildFromPrompt(); });
	connect(importIcBtn, &QPushButton::clicked, this, [this]() { importIcSerialCodes(); });
	connect(reverseBtn, &QPushButton::clicked, this, [this]() { reverseEngineerFromImage(); });
	connect(constraintProfileCombo_, &QComboBox::currentTextChanged, this, [this](const QString &name) {
		if (name == QStringLiteral("Custom"))
			return;
		applyConstraintProfile(name);
		rebuildNetClassRows();
		refreshErcBadgeStrip();
	});
	connect(previewImpactBtn_, &QPushButton::clicked, this, [this]() { previewRuleImpact(); });
	connect(addResBtn, &QPushButton::clicked, this, [this]() { addManualComponent(QStringLiteral("Resistor"), QStringLiteral("10k"), QStringLiteral("0603")); });
	connect(addCapBtn, &QPushButton::clicked, this, [this]() { addManualComponent(QStringLiteral("Capacitor"), QStringLiteral("100nF"), QStringLiteral("0603")); });
	connect(addIcBtn, &QPushButton::clicked, this, [this]() { addManualComponent(QStringLiteral("IC"), QStringLiteral("MCU"), QStringLiteral("QFN-48")); });
 	connect(jumpConflictBtn, &QPushButton::clicked, this, [this]() { jumpToFirstConflict(); });
	connect(autoFixTraceBtn, &QPushButton::clicked, this, [this]() { autoFixTraceNetMismatches(); });
	connect(mergeNetsBtn, &QPushButton::clicked, this, [this]() { mergeNetsDialog(); });
	connect(importPinCsvBtn, &QPushButton::clicked, this, [this]() { importPinMapCsv(); });
	connect(exportPinCsvBtn, &QPushButton::clicked, this, [this]() { exportPinMapCsv(); });
	connect(ercShowAllBtn_, &QPushButton::clicked, this, [this]() {
		ercFilterMode_ = ErcFilterMode::All;
		refreshErcBadgeStrip();
	});
	connect(ercShowErrorsBtn_, &QPushButton::clicked, this, [this]() {
		ercFilterMode_ = ErcFilterMode::Errors;
		refreshErcBadgeStrip();
	});
	connect(ercShowWarningsBtn_, &QPushButton::clicked, this, [this]() {
		ercFilterMode_ = ErcFilterMode::Warnings;
		refreshErcBadgeStrip();
	});
	connect(fixPinsBtn, &QPushButton::clicked, this, [this]() {
		if (!pinMapTable_)
			return;
		QHash<QString, PcbComponent> componentByRef;
		for (const auto &c : spec_.components)
			componentByRef.insert(c.reference.trimmed(), c);

		int normalized = 0;
		for (int i = 0; i < pinMapTable_->rowCount(); ++i) {
			auto *refItem = pinMapTable_->item(i, 1);
			auto *pinItem = pinMapTable_->item(i, 2);
			auto *resolvedItem = pinMapTable_->item(i, 3);
			if (!refItem || !pinItem)
				continue;
			const QString ref = refItem->text().trimmed();
			const QString rawPin = pinItem->text().trimmed();
			if (ref.isEmpty() || rawPin.isEmpty())
				continue;
			QString resolvedPin = rawPin;
			const auto it = componentByRef.constFind(ref);
			if (it != componentByRef.cend())
				resolvedPin = resolvePinAliasForComponent(*it, rawPin);
			if (resolvedPin != rawPin) {
				pinItem->setText(resolvedPin);
				++normalized;
			}
			if (!resolvedItem) {
				resolvedItem = new QTableWidgetItem(resolvedPin);
				resolvedItem->setFlags(resolvedItem->flags() & ~Qt::ItemIsEditable);
				pinMapTable_->setItem(i, 3, resolvedItem);
			} else {
				resolvedItem->setText(resolvedPin);
			}
			styleResolvedPinItem(resolvedItem, rawPin, resolvedPin);
		}

		syncPinMapRowsToSpec();
		rebuildNetRows();
		rebuildPinMapRows();
		rebuildScene();
		refreshErcBadgeStrip();
		QMessageBox::information(this,
			QStringLiteral("Fix Pins (Normalize)"),
			QStringLiteral("Normalized %1 pin token(s) into resolved numeric pins.").arg(normalized));
	});
	connect(copyReportBtn, &QPushButton::clicked, this, [this]() { copyReportToClipboard(); });
	connect(copyNetlistBtn, &QPushButton::clicked, this, [this]() { copyNetlistToClipboard(); });
	connect(exportRapidBtn, &QPushButton::clicked, this, [this]() { exportRapidPrototypeOutputs(); });

	netClassConstraints_ = {
		{QStringLiteral("POWER"), 0.50, 0.25},
		{QStringLiteral("SIGNAL"), 0.20, 0.20},
		{QStringLiteral("CLOCK"), 0.25, 0.20}
	};

	rebuildFromPrompt();
}

void PcbVisualPlannerDialog::rebuildFromPrompt()
{
	const QString prompt = promptEdit_->toPlainText().trimmed();
	if (prompt.isEmpty()) {
		QMessageBox::information(this, QStringLiteral("Visual PCB Planner"),
			QStringLiteral("Enter a circuit prompt first."));
		return;
	}

	if (planWatcher_ && planWatcher_->isRunning())
		return;

	auto *progressDlg = new QProgressDialog(
		tr("Generating circuit plan\u2026"), QString(), 0, 0, this);
	progressDlg->setWindowModality(Qt::WindowModal);
	progressDlg->setMinimumDuration(0);
	progressDlg->show();

	auto *watcher = new QFutureWatcher<PcbPlanningResult>(this);
	planWatcher_ = watcher;

	connect(watcher, &QFutureWatcher<PcbPlanningResult>::finished, this,
		[this, watcher, progressDlg]() {
			progressDlg->hide();
			progressDlg->deleteLater();
			planWatcher_ = nullptr;

			const PcbPlanningResult result = watcher->result();
			watcher->deleteLater();

			spec_ = result.spec;
			report_ = result.testReport;
			prototypePlan_ = result.prototypePlan;
			circuit_ = result.circuit;

			boardWidthEdit_->setText(QString::number(spec_.boardWidthMm, 'f', 1));
			boardHeightEdit_->setText(QString::number(spec_.boardHeightMm, 'f', 1));
			layersEdit_->setText(QString::number(spec_.layerCount));

			componentPositions_.clear();
			traceSegments_.clear();
			for (int i = 0; i < spec_.components.size(); ++i) {
				const int col = i % 4;
				const int row = i / 4;
				componentPositions_.insert(spec_.components[i].reference,
					QPointF(50.0 + col * 130.0, 50.0 + row * 90.0));
			}

			rebuildScene();
			rebuildComponentTable();
			rebuildNetRows();
			rebuildPinMapRows();
			rebuildNetClassRows();
			rebuildTraceRows();
			refreshErcBadgeStrip();
		});

	watcher->setFuture(QtConcurrent::run([prompt]() {
		PcbPromptPlanner planner;
		return planner.planFromPrompt(prompt);
	}));
}

void PcbVisualPlannerDialog::rebuildScene()
{
	syncTraceRowsFromTable();
	syncPinMapRowsToSpec();

	bool okW = false;
	bool okH = false;
	const double boardW = boardWidthEdit_->text().toDouble(&okW);
	const double boardH = boardHeightEdit_->text().toDouble(&okH);
	if (okW && boardW > 10.0)
		spec_.boardWidthMm = boardW;
	if (okH && boardH > 10.0)
		spec_.boardHeightMm = boardH;

	boardScene_->clear();
	componentItems_.clear();

	const double scale = kBoardSceneScale;
	const QRectF boardRect(0, 0, spec_.boardWidthMm * scale, spec_.boardHeightMm * scale);
	boardScene_->setSceneRect(boardRect.adjusted(-30, -30, 60, 60));
	if (!sourceBoardImage_.isNull()) {
		const QPixmap bg = QPixmap::fromImage(sourceBoardImage_)
			.scaled(boardRect.size().toSize(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
		auto *bgItem = boardScene_->addPixmap(bg);
		bgItem->setPos(boardRect.topLeft());
		bgItem->setOpacity(0.40);
		bgItem->setZValue(-100.0);
	}
	boardScene_->addRect(boardRect, QPen(QColor(31, 63, 96), 2.0), QBrush(QColor(210, 228, 238, 70)));

	for (const auto &component : spec_.components) {
		const QPointF pos = componentPositions_.value(component.reference, QPointF(40.0, 40.0));
		auto moveCb = [this](const QString &ref, const QPointF &newPos) {
			onComponentMoved(ref, newPos);
		};
		const QRectF bodyRect(0, 0, kComponentW, kComponentH);
		auto *item = new PcbComponentItem(component.reference, bodyRect, moveCb);
		item->setPos(pos);
		item->setToolTip(QStringLiteral("%1\n%2\n%3")
			.arg(component.reference, component.type, component.value));
		boardScene_->addItem(item);
		componentItems_.insert(component.reference, item);

		const QString family = footprintFamily(component.footprint);
		if (!family.isEmpty()) {
			const int pinCount = pinCountFromFootprint(component.footprint, 16);
			for (int pin = 0; pin < pinCount; ++pin) {
				const QPointF pinPt = pos + packagePinPoint(bodyRect, family, pin, pinCount);
				boardScene_->addEllipse(QRectF(pinPt.x() - 2.0, pinPt.y() - 2.0, 4.0, 4.0),
					QPen(QColor(44, 44, 44), 0.8), QBrush(QColor(250, 248, 235)));
				if (pinCount <= 32 || pin % 2 == 0) {
					auto *label = boardScene_->addSimpleText(QString::number(pin + 1));
					label->setBrush(QColor(36, 54, 92));
					label->setPos(pinPt + QPointF(2.0, -8.0));
				}
			}
		}
	}

	for (const auto &trace : traceSegments_) {
		auto *wire = boardScene_->addLine(QLineF(trace.from, trace.to), QPen(QColor(12, 128, 103), 2.2, Qt::DashLine));
		wire->setFlag(QGraphicsItem::ItemIsSelectable, true);
		wire->setToolTip(QStringLiteral("Trace: %1").arg(trace.netName));
	}

	for (const auto &net : spec_.nets) {
		if (net.nodes.size() < 2)
			continue;
		for (int i = 0; i + 1 < net.nodes.size(); ++i) {
			const QString fromRef = componentRefFromNode(net.nodes[i]);
			const QString toRef = componentRefFromNode(net.nodes[i + 1]);
			auto *fromItem = componentItems_.value(fromRef, nullptr);
			auto *toItem = componentItems_.value(toRef, nullptr);
			if (!fromItem || !toItem)
				continue;
			const QPointF a = fromItem->sceneBoundingRect().center();
			const QPointF b = toItem->sceneBoundingRect().center();
			auto *wire = boardScene_->addLine(QLineF(a, b), QPen(QColor(191, 89, 45), 1.8));
			wire->setToolTip(QStringLiteral("Net: %1").arg(net.name));
		}
	}

	boardView_->fitInView(boardRect.adjusted(-10, -10, 10, 10), Qt::KeepAspectRatio);
	refreshErcBadgeStrip();
}

void PcbVisualPlannerDialog::rebuildComponentTable()
{
	componentsTable_->setRowCount(spec_.components.size());
	for (int i = 0; i < spec_.components.size(); ++i) {
		const auto &c = spec_.components[i];
		const QPointF p = componentPositions_.value(c.reference, QPointF());
		componentsTable_->setItem(i, 0, new QTableWidgetItem(c.reference));
		componentsTable_->setItem(i, 1, new QTableWidgetItem(c.type));
		componentsTable_->setItem(i, 2, new QTableWidgetItem(c.value));
		componentsTable_->setItem(i, 3, new QTableWidgetItem(c.footprint));
		componentsTable_->setItem(i, 4, new QTableWidgetItem(QString::number(p.x(), 'f', 1)));
		componentsTable_->setItem(i, 5, new QTableWidgetItem(QString::number(p.y(), 'f', 1)));
	}
}

void PcbVisualPlannerDialog::rebuildNetRows()
{
	netsTable_->setRowCount(spec_.nets.size());
	for (int i = 0; i < spec_.nets.size(); ++i) {
		const QString netName = spec_.nets[i].name.trimmed();
		netsTable_->setItem(i, 0, new QTableWidgetItem(netName));
		netsTable_->setItem(i, 1, new QTableWidgetItem(effectiveNetClass(netName)));
		auto *lockItem = new QTableWidgetItem();
		lockItem->setFlags((lockItem->flags() | Qt::ItemIsUserCheckable) & ~Qt::ItemIsEditable);
		lockItem->setCheckState(lockedNetClasses_.contains(netName) ? Qt::Checked : Qt::Unchecked);
		netsTable_->setItem(i, 2, lockItem);
		netsTable_->setItem(i, 3, new QTableWidgetItem(spec_.nets[i].nodes.join(QStringLiteral(", "))));
	}
}

void PcbVisualPlannerDialog::rebuildPinMapRows()
{
	if (!pinMapTable_)
		return;

	QHash<QString, PcbComponent> componentByRef;
	for (const auto &c : spec_.components)
		componentByRef.insert(c.reference.trimmed(), c);

	int row = 0;
	for (const auto &n : spec_.nets)
		row += n.nodes.size();

	pinMapTable_->setRowCount(row);
	int i = 0;
	for (const auto &n : spec_.nets) {
		for (const auto &node : n.nodes) {
			const QString ref = componentRefFromNode(node);
			const QString pin = componentPinFromNode(node);
			QString resolvedPin = pin;
			const auto it = componentByRef.constFind(ref);
			if (it != componentByRef.cend())
				resolvedPin = resolvePinAliasForComponent(*it, pin);
			pinMapTable_->setItem(i, 0, new QTableWidgetItem(n.name));
			pinMapTable_->setItem(i, 1, new QTableWidgetItem(ref));
			pinMapTable_->setItem(i, 2, new QTableWidgetItem(pin));
			auto *resolvedItem = new QTableWidgetItem(resolvedPin);
			resolvedItem->setFlags(resolvedItem->flags() & ~Qt::ItemIsEditable);
			styleResolvedPinItem(resolvedItem, pin, resolvedPin);
			pinMapTable_->setItem(i, 3, resolvedItem);
			++i;
		}
	}
}

void PcbVisualPlannerDialog::rebuildNetClassRows()
{
	if (!netClassTable_)
		return;

	netClassTable_->setRowCount(netClassConstraints_.size());
	for (int i = 0; i < netClassConstraints_.size(); ++i) {
		const auto &c = netClassConstraints_[i];
		netClassTable_->setItem(i, 0, new QTableWidgetItem(c.name));
		netClassTable_->setItem(i, 1, new QTableWidgetItem(QString::number(c.minTraceWidthMm, 'f', 3)));
		netClassTable_->setItem(i, 2, new QTableWidgetItem(QString::number(c.minClearanceMm, 'f', 3)));
	}
}

void PcbVisualPlannerDialog::rebuildTraceRows()
{
	if (!tracesTable_)
		return;
	tracesTable_->setRowCount(traceSegments_.size());
	for (int i = 0; i < traceSegments_.size(); ++i) {
		const auto &t = traceSegments_[i];
		tracesTable_->setItem(i, 0, new QTableWidgetItem(t.netName));
		tracesTable_->setItem(i, 1, new QTableWidgetItem(QString::number(t.from.x(), 'f', 1)));
		tracesTable_->setItem(i, 2, new QTableWidgetItem(QString::number(t.from.y(), 'f', 1)));
		tracesTable_->setItem(i, 3, new QTableWidgetItem(QString::number(t.to.x(), 'f', 1)));
		tracesTable_->setItem(i, 4, new QTableWidgetItem(QString::number(t.to.y(), 'f', 1)));
	}
}

void PcbVisualPlannerDialog::syncTraceRowsFromTable()
{
	if (!tracesTable_ || tracesTable_->rowCount() == 0 || tracesTable_->rowCount() != traceSegments_.size())
		return;

	for (int i = 0; i < traceSegments_.size(); ++i) {
		auto *netItem = tracesTable_->item(i, 0);
		auto *x1Item = tracesTable_->item(i, 1);
		auto *y1Item = tracesTable_->item(i, 2);
		auto *x2Item = tracesTable_->item(i, 3);
		auto *y2Item = tracesTable_->item(i, 4);
		if (netItem)
			traceSegments_[i].netName = netItem->text().trimmed();

		bool okX1 = false;
		bool okY1 = false;
		bool okX2 = false;
		bool okY2 = false;
		const double x1 = x1Item ? x1Item->text().toDouble(&okX1) : traceSegments_[i].from.x();
		const double y1 = y1Item ? y1Item->text().toDouble(&okY1) : traceSegments_[i].from.y();
		const double x2 = x2Item ? x2Item->text().toDouble(&okX2) : traceSegments_[i].to.x();
		const double y2 = y2Item ? y2Item->text().toDouble(&okY2) : traceSegments_[i].to.y();
		if (okX1 && okY1)
			traceSegments_[i].from = QPointF(x1, y1);
		if (okX2 && okY2)
			traceSegments_[i].to = QPointF(x2, y2);
	}
}

void PcbVisualPlannerDialog::onComponentMoved(const QString &reference, const QPointF &scenePos)
{
	componentPositions_[reference] = scenePos;
	for (int i = 0; i < spec_.components.size(); ++i) {
		if (spec_.components[i].reference == reference) {
			if (auto *xItem = componentsTable_->item(i, 4))
				xItem->setText(QString::number(scenePos.x(), 'f', 1));
			if (auto *yItem = componentsTable_->item(i, 5))
				yItem->setText(QString::number(scenePos.y(), 'f', 1));
			break;
		}
	}
	// Defer scene rebuild: QGraphicsScene::clear() inside itemChange() is UB
	// because it deletes the item currently dispatching the change event.
	QTimer::singleShot(0, this, [this]() { rebuildScene(); });
}

void PcbVisualPlannerDialog::addManualComponent(const QString &type, const QString &value, const QString &footprint)
{
	int maxRef = 0;
	for (const auto &component : spec_.components) {
		if (!component.reference.startsWith(QLatin1Char('U')))
			continue;
		bool ok = false;
		const int v = component.reference.mid(1).toInt(&ok);
		if (ok)
			maxRef = std::max(maxRef, v);
	}

	PcbComponent component;
	component.reference = QStringLiteral("U%1").arg(maxRef + 1);
	component.type = type;
	component.value = value;
	component.footprint = footprint;
	spec_.components.push_back(component);
	componentPositions_[component.reference] = QPointF(80.0 + spec_.components.size() * 16.0, 80.0 + spec_.components.size() * 10.0);

	rebuildScene();
	rebuildComponentTable();
	rebuildPinMapRows();
}

void PcbVisualPlannerDialog::importIcSerialCodes()
{
	bool ok = false;
	const QString text = QInputDialog::getMultiLineText(
		this,
		QStringLiteral("Import IC Serial Codes"),
		QStringLiteral("Enter one IC per line in format REF:SERIAL:FOOTPRINT\nExample: U8:STM32F405RGT6:LQFP-64"),
		QString(),
		&ok);
	if (!ok || text.trimmed().isEmpty())
		return;

	const QStringList lines = text.split(QRegularExpression(QStringLiteral("[\\r\\n]+")), Qt::SkipEmptyParts);
	int imported = 0;
	for (const QString &lineRaw : lines) {
		const QString line = lineRaw.trimmed();
		if (line.isEmpty())
			continue;
		const QStringList parts = line.split(QLatin1Char(':'));
		if (parts.size() < 2)
			continue;

		PcbComponent c;
		c.reference = parts[0].trimmed();
		if (c.reference.isEmpty())
			continue;
		c.type = QStringLiteral("IC");
		c.value = parts[1].trimmed();
		c.footprint = parts.size() >= 3 ? parts[2].trimmed() : QStringLiteral("QFN-48");
		spec_.components.push_back(c);
		componentPositions_[c.reference] = QPointF(120.0 + imported * 28.0, 120.0 + imported * 16.0);
		++imported;
	}

	if (imported == 0) {
		QMessageBox::warning(this, QStringLiteral("Import IC Serial Codes"),
			QStringLiteral("No valid IC lines were found."));
		return;
	}

	rebuildScene();
	rebuildComponentTable();
	rebuildPinMapRows();
}

void PcbVisualPlannerDialog::reverseEngineerFromImage()
{
	if (imageWatcher_ && imageWatcher_->isRunning())
		return;

	const QString path = QFileDialog::getOpenFileName(
		this,
		QStringLiteral("Select Circuit/PCB Image"),
		QString(),
		QStringLiteral("Images (*.png *.jpg *.jpeg *.bmp *.webp)"));
	if (path.isEmpty())
		return;

	QImage src(path);
	if (src.isNull()) {
		QMessageBox::warning(this, QStringLiteral("Reverse Engineer From Image"),
			QStringLiteral("Failed to load image."));
		return;
	}

	sourceBoardImagePath_ = path;
	sourceBoardImage_ = src;

	if (spec_.projectName.trimmed().isEmpty())
		spec_.projectName = QFileInfo(path).completeBaseName();

	// Downscale very large images so BFS and AI OCR remain fast on the worker thread
	const QImage work = (src.width() > 2048 || src.height() > 2048)
		? src.scaled(2048, 2048, Qt::KeepAspectRatio, Qt::SmoothTransformation)
		: src;

	auto *progressDlg = new QProgressDialog(
		tr("Analysing board image\u2026"), QString(), 0, 0, this);
	progressDlg->setWindowModality(Qt::WindowModal);
	progressDlg->setMinimumDuration(0);
	progressDlg->show();

	auto *watcher = new QFutureWatcher<ImageAnalysisResult>(this);
	imageWatcher_ = watcher;

	// Capture spec and positions by value — analyseBoard is a pure static function
	const PcbDesignSpec specCopy = spec_;
	const QHash<QString, QPointF> posCopy = componentPositions_;

	connect(watcher, &QFutureWatcher<ImageAnalysisResult>::finished, this,
		[this, watcher, progressDlg]() {
			progressDlg->hide();
			progressDlg->deleteLater();
			imageWatcher_ = nullptr;

			const ImageAnalysisResult result = watcher->result();
			watcher->deleteLater();

			spec_.components = result.allComponents;
			spec_.nets = result.allNets;
			componentPositions_ = result.allPositions;
			traceSegments_ = result.traceSegments;
			extractedIcLabels_ = result.icLabels;

			rebuildScene();
			rebuildComponentTable();
			rebuildNetRows();
			rebuildPinMapRows();
			rebuildTraceRows();

			QString msg = QStringLiteral("Imported board image and suggested %1 component(s).")
				.arg(result.addedCount);
			if (!result.icLabels.isEmpty()) {
				msg += QStringLiteral(" Detected IC labels: %1")
					.arg(result.icLabels.join(QStringLiteral(", ")));
			} else if (!result.ocrError.isEmpty()) {
				msg += QStringLiteral(" OCR note: %1").arg(result.ocrError);
			}
			QMessageBox::information(this, QStringLiteral("Reverse Engineer From Image"), msg);
		});

	watcher->setFuture(QtConcurrent::run([work, specCopy, posCopy]() {
		return analyseBoard(work, specCopy, posCopy);
	}));
}



PcbVisualPlannerDialog::ImageAnalysisResult
PcbVisualPlannerDialog::analyseBoard(QImage src, PcbDesignSpec spec,
                                      QHash<QString, QPointF> positions)
{
	ImageAnalysisResult result;

	const QImage gray = src.convertToFormat(QImage::Format_Grayscale8);
	const int w = gray.width();
	const int h = gray.height();
	if (w < 16 || h < 16) {
		result.allComponents = spec.components;
		result.allNets = spec.nets;
		result.allPositions = positions;
		return result;
	}

	// ---- Pass 1: BFS component detection ----
	{
		const int minArea = std::max(160, (w * h) / 22000);
		const int maxArea = std::max(minArea + 1, (w * h) / 18);
		QImage visited(w, h, QImage::Format_Grayscale8);
		visited.fill(0);
		auto isDark = [&gray](int x, int y) {
			return gray.constScanLine(y)[x] < 90;
		};
		for (int y = 0; y < h; ++y) {
			for (int x = 0; x < w; ++x) {
				if (visited.scanLine(y)[x] || !isDark(x, y))
					continue;
				QQueue<QPoint> queue;
				queue.enqueue(QPoint(x, y));
				visited.scanLine(y)[x] = 255;
				int minX = x, maxX = x, minY = y, maxY = y, area = 0;
				while (!queue.isEmpty()) {
					if (area > maxArea * 10) break;
					const QPoint p = queue.dequeue();
					++area;
					minX = std::min(minX, p.x()); maxX = std::max(maxX, p.x());
					minY = std::min(minY, p.y()); maxY = std::max(maxY, p.y());
					for (int oy = -1; oy <= 1; ++oy) {
						for (int ox = -1; ox <= 1; ++ox) {
							if (ox == 0 && oy == 0) continue;
							const int nx = p.x() + ox, ny = p.y() + oy;
							if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue;
							if (visited.scanLine(ny)[nx] || !isDark(nx, ny)) continue;
							visited.scanLine(ny)[nx] = 255;
							queue.enqueue(QPoint(nx, ny));
						}
					}
				}
				if (area < minArea || area > maxArea) continue;
				const int bw = std::max(1, maxX - minX + 1);
				const int bh = std::max(1, maxY - minY + 1);
				const double aspect = double(std::max(bw, bh)) / double(std::max(1, std::min(bw, bh)));
				if (aspect > kMaxBlobAspect) continue;
				PcbComponent c;
				if (aspect > 2.2) {
					c.type = QStringLiteral("Resistor");
					c.value = QStringLiteral("[detected]");
					c.footprint = QStringLiteral("0603");
				} else {
					c.type = QStringLiteral("IC");
					c.value = QStringLiteral("[detected]");
					c.footprint = QStringLiteral("QFN");
				}
				int index = 1;
				while (true) {
					const QString ref = QStringLiteral("U%1").arg(index);
					bool exists = false;
					for (const auto &ex : spec.components)
						if (ex.reference == ref) { exists = true; break; }
					if (!exists) { c.reference = ref; break; }
					++index;
				}
				spec.components.push_back(c);
				const double sx = (double(minX + maxX) * 0.5 / double(w)) * spec.boardWidthMm * kBoardSceneScale;
				const double sy = (double(minY + maxY) * 0.5 / double(h)) * spec.boardHeightMm * kBoardSceneScale;
				positions.insert(c.reference, QPointF(sx, sy));
				++result.addedCount;
			}
		}
	}

	// ---- Pass 2: AI OCR (runs entirely on worker thread) ----
	{
		ai::OcrParams params;
		params.detectBoxesOnly = false;
		params.confidenceThreshold = 0.35;
		const QVector<ai::OcrResult> ocr =
			ai::AiModelRunner::instance().detectText(src, params, &result.ocrError);
		const QRegularExpression serialRx(QStringLiteral("[A-Z]{2,}[A-Z0-9-]{2,}"));
		for (const auto &r : ocr) {
			const QString t = r.text.trimmed().toUpper();
			if (t.isEmpty() || t == QStringLiteral("[TEXT REGION]")) continue;
			if (serialRx.match(t).hasMatch() && !result.icLabels.contains(t))
				result.icLabels.push_back(t);
		}
	}

	// ---- Pass 3: BFS trace extraction ----
	if (!spec.components.isEmpty()) {
		const int minArea = std::max(20, (w * h) / 90000);
		const int maxArea = std::max(300, (w * h) / 16);
		QImage visited(w, h, QImage::Format_Grayscale8);
		visited.fill(0);
		auto isTraceDark = [&gray](int x, int y) {
			return gray.constScanLine(y)[x] < 105;
		};
		QVector<PcbTraceSegment> extracted;
		for (int y = 0; y < h; ++y) {
			for (int x = 0; x < w; ++x) {
				if (visited.scanLine(y)[x] || !isTraceDark(x, y)) continue;
				QQueue<QPoint> queue;
				queue.enqueue(QPoint(x, y));
				visited.scanLine(y)[x] = 255;
				int minX = x, maxX = x, minY = y, maxY = y, area = 0;
				while (!queue.isEmpty()) {
					if (area > maxArea * 10) break;
					const QPoint p = queue.dequeue();
					++area;
					minX = std::min(minX, p.x()); maxX = std::max(maxX, p.x());
					minY = std::min(minY, p.y()); maxY = std::max(maxY, p.y());
					for (int oy = -1; oy <= 1; ++oy) {
						for (int ox = -1; ox <= 1; ++ox) {
							if (ox == 0 && oy == 0) continue;
							const int nx = p.x() + ox, ny = p.y() + oy;
							if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue;
							if (visited.scanLine(ny)[nx] || !isTraceDark(nx, ny)) continue;
							visited.scanLine(ny)[nx] = 255;
							queue.enqueue(QPoint(nx, ny));
						}
					}
				}
				if (area < minArea || area > maxArea) continue;
				const int bw = std::max(1, maxX - minX + 1);
				const int bh = std::max(1, maxY - minY + 1);
				const double aspect = double(std::max(bw, bh)) / double(std::max(1, std::min(bw, bh)));
				if (aspect < kTraceMinAspect) continue;
				const double mmToScene = kBoardSceneScale;
				const double sx0 = (double(minX) / double(w)) * spec.boardWidthMm * mmToScene;
				const double sx1 = (double(maxX) / double(w)) * spec.boardWidthMm * mmToScene;
				const double sy0 = (double(minY) / double(h)) * spec.boardHeightMm * mmToScene;
				const double sy1 = (double(maxY) / double(h)) * spec.boardHeightMm * mmToScene;
				PcbTraceSegment trace;
				trace.netName = QStringLiteral("AUTO_NET_%1").arg(extracted.size() + 1);
				if (bw >= bh) {
					const double cy = 0.5 * (sy0 + sy1);
					trace.from = QPointF(sx0, cy);
					trace.to = QPointF(sx1, cy);
				} else {
					const double cx = 0.5 * (sx0 + sx1);
					trace.from = QPointF(cx, sy0);
					trace.to = QPointF(cx, sy1);
				}
				extracted.push_back(trace);
			}
		}
		// Nearest-component net assignment
		auto nearestRef = [&spec, &positions](const QPointF &p) {
			QString bestRef;
			double bestDist = std::numeric_limits<double>::max();
			for (const auto &component : spec.components) {
				const QPointF c = positions.value(component.reference, QPointF()) + QPointF(42.0, 18.0);
				const double d = QLineF(p, c).length();
				if (d < bestDist) { bestDist = d; bestRef = component.reference; }
			}
			return qMakePair(bestRef, bestDist);
		};
		// Strip existing AUTO_ nets from the working copy
		{
			QVector<PcbNet> filtered;
			filtered.reserve(spec.nets.size());
			for (const auto &n : spec.nets)
				if (!n.name.startsWith(QStringLiteral("AUTO_")))
					filtered.push_back(n);
			spec.nets = filtered;
		}
		QMap<QString, QSet<QString>> synthesizedNodes;
		for (auto &t : extracted) {
			const auto a = nearestRef(t.from);
			const auto b = nearestRef(t.to);
			if (a.first.isEmpty() || b.first.isEmpty() || a.first == b.first) continue;
			if (a.second > 220.0 || b.second > 220.0) continue;
			const QString left  = a.first < b.first ? a.first : b.first;
			const QString right = a.first < b.first ? b.first : a.first;
			t.netName = QStringLiteral("AUTO_%1_%2").arg(left, right);
			synthesizedNodes[t.netName].insert(a.first + QStringLiteral(".1"));
			synthesizedNodes[t.netName].insert(b.first + QStringLiteral(".1"));
		}
		for (auto it = synthesizedNodes.cbegin(); it != synthesizedNodes.cend(); ++it) {
			PcbNet net;
			net.name = it.key();
			for (auto ni = it.value().cbegin(); ni != it.value().cend(); ++ni)
				net.nodes.push_back(*ni);
			spec.nets.push_back(net);
		}
		result.traceSegments = extracted;
	}

	result.allComponents = spec.components;
	result.allNets = spec.nets;
	result.allPositions = positions;
	return result;
}

void PcbVisualPlannerDialog::autoExtractTraceNetsFromImage(const QImage &src)
{
	traceSegments_.clear();
	if (src.isNull() || spec_.components.isEmpty())
		return;

	const QImage gray = src.convertToFormat(QImage::Format_Grayscale8);
	const int w = gray.width();
	const int h = gray.height();
	if (w < 16 || h < 16)
		return;

	const int minArea = std::max(20, (w * h) / 90000);
	const int maxArea = std::max(300, (w * h) / 16);
	QImage visited(w, h, QImage::Format_Grayscale8);
	visited.fill(0);

	auto isTraceDark = [&gray](int x, int y) {
		return gray.constScanLine(y)[x] < 105;
	};

	QVector<PcbTraceSegment> extracted;
	for (int y = 0; y < h; ++y) {
		if (y % 64 == 0 && y > 0)
			QApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
		for (int x = 0; x < w; ++x) {
			if (visited.scanLine(y)[x] || !isTraceDark(x, y))
				continue;

			QQueue<QPoint> queue;
			queue.enqueue(QPoint(x, y));
			visited.scanLine(y)[x] = 255;
			int minX = x, maxX = x, minY = y, maxY = y, area = 0;

			while (!queue.isEmpty()) {
				if (area > maxArea * 10)
					break; // runaway blob — bail out
				const QPoint p = queue.dequeue();
				++area;
				minX = std::min(minX, p.x());
				maxX = std::max(maxX, p.x());
				minY = std::min(minY, p.y());
				maxY = std::max(maxY, p.y());
				for (int oy = -1; oy <= 1; ++oy) {
					for (int ox = -1; ox <= 1; ++ox) {
						if (ox == 0 && oy == 0)
							continue;
						const int nx = p.x() + ox;
						const int ny = p.y() + oy;
						if (nx < 0 || ny < 0 || nx >= w || ny >= h)
							continue;
						if (visited.scanLine(ny)[nx] || !isTraceDark(nx, ny))
							continue;
						visited.scanLine(ny)[nx] = 255;
						queue.enqueue(QPoint(nx, ny));
					}
				}
			}

			if (area < minArea || area > maxArea)
				continue;

			const int bw = std::max(1, maxX - minX + 1);
			const int bh = std::max(1, maxY - minY + 1);
			const double aspect = double(std::max(bw, bh)) / double(std::max(1, std::min(bw, bh)));
			if (aspect < kTraceMinAspect)
				continue;

			const double mmToScene = kBoardSceneScale;
			const double sx0 = (double(minX) / double(w)) * spec_.boardWidthMm * mmToScene;
			const double sx1 = (double(maxX) / double(w)) * spec_.boardWidthMm * mmToScene;
			const double sy0 = (double(minY) / double(h)) * spec_.boardHeightMm * mmToScene;
			const double sy1 = (double(maxY) / double(h)) * spec_.boardHeightMm * mmToScene;

			PcbTraceSegment trace;
			trace.netName = QStringLiteral("AUTO_NET_%1").arg(extracted.size() + 1);
			if (bw >= bh) {
				const double cy = 0.5 * (sy0 + sy1);
				trace.from = QPointF(sx0, cy);
				trace.to = QPointF(sx1, cy);
			} else {
				const double cx = 0.5 * (sx0 + sx1);
				trace.from = QPointF(cx, sy0);
				trace.to = QPointF(cx, sy1);
			}
			extracted.push_back(trace);
		}
	}

	auto nearestRef = [this](const QPointF &p) {
		QString bestRef;
		double bestDist = std::numeric_limits<double>::max();
		for (const auto &component : spec_.components) {
			const QPointF c = componentPositions_.value(component.reference, QPointF()) + QPointF(42.0, 18.0);
			const double d = QLineF(p, c).length();
			if (d < bestDist) {
				bestDist = d;
				bestRef = component.reference;
			}
		}
		return qMakePair(bestRef, bestDist);
	};

	QSet<QString> autoNetNames;
	for (int i = 0; i < spec_.nets.size(); ++i) {
		if (spec_.nets[i].name.startsWith(QStringLiteral("AUTO_")))
			autoNetNames.insert(spec_.nets[i].name);
	}
	if (!autoNetNames.isEmpty()) {
		QVector<PcbNet> filtered;
		filtered.reserve(spec_.nets.size());
		for (const auto &n : spec_.nets) {
			if (!autoNetNames.contains(n.name))
				filtered.push_back(n);
		}
		spec_.nets = filtered;
	}

	QMap<QString, QSet<QString>> synthesizedNodes;
	for (int i = 0; i < extracted.size(); ++i) {
		auto &t = extracted[i];
		const auto a = nearestRef(t.from);
		const auto b = nearestRef(t.to);
		if (a.first.isEmpty() || b.first.isEmpty() || a.first == b.first)
			continue;
		if (a.second > 220.0 || b.second > 220.0)
			continue;
		const QString left = a.first < b.first ? a.first : b.first;
		const QString right = a.first < b.first ? b.first : a.first;
		t.netName = QStringLiteral("AUTO_%1_%2").arg(left, right);
		synthesizedNodes[t.netName].insert(a.first + QStringLiteral(".1"));
		synthesizedNodes[t.netName].insert(b.first + QStringLiteral(".1"));
	}

	for (auto it = synthesizedNodes.cbegin(); it != synthesizedNodes.cend(); ++it) {
		PcbNet net;
		net.name = it.key();
		for (auto nodeIt = it.value().cbegin(); nodeIt != it.value().cend(); ++nodeIt)
			net.nodes.push_back(*nodeIt);
		spec_.nets.push_back(net);
	}

	traceSegments_ = extracted;
}

void PcbVisualPlannerDialog::syncSpecFromTable()
{
	for (int i = 0; i < spec_.components.size() && i < componentsTable_->rowCount(); ++i) {
		auto *refItem = componentsTable_->item(i, 0);
		auto *typeItem = componentsTable_->item(i, 1);
		auto *valueItem = componentsTable_->item(i, 2);
		auto *fpItem = componentsTable_->item(i, 3);
		if (refItem)
			spec_.components[i].reference = refItem->text().trimmed();
		if (typeItem)
			spec_.components[i].type = typeItem->text().trimmed();
		if (valueItem)
			spec_.components[i].value = valueItem->text().trimmed();
		if (fpItem)
			spec_.components[i].footprint = fpItem->text().trimmed();
	}
	syncNetRowsFromTable();
	syncPinMapRowsToSpec();
	syncNetClassRowsFromTable();
}

void PcbVisualPlannerDialog::syncNetRowsFromTable()
{
	if (!netsTable_ || netsTable_->rowCount() <= 0)
		return;

	QVector<PcbNet> nets;
	nets.reserve(netsTable_->rowCount());
	QHash<QString, QString> overrides;
	QSet<QString> locked;
	for (int i = 0; i < netsTable_->rowCount(); ++i) {
		auto *netItem = netsTable_->item(i, 0);
		auto *classItem = netsTable_->item(i, 1);
		auto *lockItem = netsTable_->item(i, 2);
		auto *nodesItem = netsTable_->item(i, 3);
		const QString netName = netItem ? netItem->text().trimmed() : QString();
		if (netName.isEmpty())
			continue;

		PcbNet net;
		net.name = netName;
		const QString nodesText = nodesItem ? nodesItem->text() : QString();
		for (const auto &part : nodesText.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
			const QString node = part.trimmed();
			if (!node.isEmpty())
				net.nodes.push_back(node);
		}
		nets.push_back(net);

		const QString className = classItem ? classItem->text().trimmed().toUpper() : QString();
		if (!className.isEmpty())
			overrides.insert(netName.trimmed(), className);
		if (lockItem && lockItem->checkState() == Qt::Checked)
			locked.insert(netName.trimmed());
	}

	if (!nets.isEmpty())
		spec_.nets = nets;
	netClassOverrides_ = overrides;
	lockedNetClasses_ = locked;
}

QString PcbVisualPlannerDialog::effectiveNetClass(const QString &netName) const
{
	const QString key = netName.trimmed();
	const auto it = netClassOverrides_.constFind(key);
	if (it != netClassOverrides_.cend() && !it->trimmed().isEmpty())
		return it->trimmed().toUpper();
	return inferNetClass(key);
}

void PcbVisualPlannerDialog::syncPinMapRowsToSpec()
{
	if (!pinMapTable_ || pinMapTable_->rowCount() <= 0)
		return;

	QHash<QString, PcbComponent> componentByRef;
	for (const auto &c : spec_.components)
		componentByRef.insert(c.reference.trimmed(), c);

	QMap<QString, QStringList> groupedNodes;
	for (int i = 0; i < pinMapTable_->rowCount(); ++i) {
		auto *netItem = pinMapTable_->item(i, 0);
		auto *refItem = pinMapTable_->item(i, 1);
		auto *pinItem = pinMapTable_->item(i, 2);
		auto *resolvedItem = pinMapTable_->item(i, 3);
		const QString net = netItem ? netItem->text().trimmed() : QString();
		const QString ref = refItem ? refItem->text().trimmed() : QString();
		QString pin = pinItem ? pinItem->text().trimmed() : QString();
		if (net.isEmpty() || ref.isEmpty() || pin.isEmpty())
			continue;
		const auto it = componentByRef.constFind(ref);
		if (it != componentByRef.cend())
			pin = resolvePinAliasForComponent(*it, pin);
		if (resolvedItem)
			resolvedItem->setText(pin);
		else {
			auto *newResolved = new QTableWidgetItem(pin);
			newResolved->setFlags(newResolved->flags() & ~Qt::ItemIsEditable);
			pinMapTable_->setItem(i, 3, newResolved);
			resolvedItem = newResolved;
		}
		styleResolvedPinItem(resolvedItem, pinItem ? pinItem->text().trimmed() : QString(), pin);
		groupedNodes[net].append(ref + QStringLiteral(".") + pin);
	}

	QVector<PcbNet> rebuilt;
	rebuilt.reserve(groupedNodes.size());
	for (auto it = groupedNodes.cbegin(); it != groupedNodes.cend(); ++it) {
		PcbNet n;
		n.name = it.key();
		n.nodes = it.value();
		rebuilt.push_back(n);
	}
	if (!rebuilt.isEmpty())
		spec_.nets = rebuilt;
}

void PcbVisualPlannerDialog::syncNetClassRowsFromTable()
{
	if (!netClassTable_ || netClassTable_->rowCount() <= 0)
		return;

	QVector<NetClassConstraint> updated;
	updated.reserve(netClassTable_->rowCount());
	for (int i = 0; i < netClassTable_->rowCount(); ++i) {
		auto *nameItem = netClassTable_->item(i, 0);
		auto *traceItem = netClassTable_->item(i, 1);
		auto *clearItem = netClassTable_->item(i, 2);
		const QString name = nameItem ? nameItem->text().trimmed().toUpper() : QString();
		if (name.isEmpty())
			continue;
		bool okTrace = false;
		bool okClear = false;
		const double minTrace = traceItem ? traceItem->text().toDouble(&okTrace) : 0.2;
		const double minClear = clearItem ? clearItem->text().toDouble(&okClear) : 0.2;
		NetClassConstraint c;
		c.name = name;
		c.minTraceWidthMm = okTrace ? std::max(0.05, minTrace) : 0.2;
		c.minClearanceMm = okClear ? std::max(0.05, minClear) : 0.2;
		updated.push_back(c);
	}
	if (!updated.isEmpty())
		netClassConstraints_ = updated;
}

void PcbVisualPlannerDialog::applyConstraintProfile(const QString &profileName)
{
	const QString key = profileName.trimmed().toUpper();
	QVector<NetClassConstraint> profile;
	if (key == QStringLiteral("PROTO-FAST")) {
		profile = {
			{QStringLiteral("SIGNAL"), 0.20, 0.20},
			{QStringLiteral("POWER"), 0.30, 0.25},
			{QStringLiteral("GND"), 0.25, 0.22}
		};
	} else if (key == QStringLiteral("SIGNAL-INTEGRITY")) {
		profile = {
			{QStringLiteral("SIGNAL"), 0.18, 0.18},
			{QStringLiteral("DIFF"), 0.17, 0.17},
			{QStringLiteral("POWER"), 0.35, 0.30},
			{QStringLiteral("GND"), 0.25, 0.20}
		};
	} else if (key == QStringLiteral("HIGH-CURRENT")) {
		profile = {
			{QStringLiteral("SIGNAL"), 0.25, 0.25},
			{QStringLiteral("POWER"), 0.60, 0.35},
			{QStringLiteral("GND"), 0.40, 0.30}
		};
	}

	if (profile.isEmpty())
		return;

	netClassConstraints_ = profile;
	QSet<QString> classNames;
	for (const auto &c : netClassConstraints_)
		classNames.insert(c.name.trimmed().toUpper());

	for (const auto &net : spec_.nets) {
		const QString netName = net.name.trimmed();
		if (netName.isEmpty() || lockedNetClasses_.contains(netName))
			continue;
		QString inferred = inferNetClass(netName).trimmed().toUpper();
		if (!classNames.contains(inferred))
			inferred = QStringLiteral("SIGNAL");
		netClassOverrides_.insert(netName, inferred);
	}

	rebuildNetRows();
	rebuildNetClassRows();
}

void PcbVisualPlannerDialog::previewRuleImpact()
{
	syncSpecFromTable();
	const QString profileName = constraintProfileCombo_ ? constraintProfileCombo_->currentText() : QString();
	if (profileName.trimmed().isEmpty() || profileName == QStringLiteral("Custom")) {
		QMessageBox::information(this, QStringLiteral("Rule Impact"),
			QStringLiteral("Select a non-custom constraint profile to preview impact."));
		return;
	}

	const CircuitTestReport baseline = evaluateLiveCircuitChecks();
	const auto savedConstraints = netClassConstraints_;
	const auto savedOverrides = netClassOverrides_;
	applyConstraintProfile(profileName);
	const CircuitTestReport projected = evaluateLiveCircuitChecks();

	netClassConstraints_ = savedConstraints;
	netClassOverrides_ = savedOverrides;
	rebuildNetRows();
	rebuildNetClassRows();
	refreshErcBadgeStrip();

	QString msg = QStringLiteral("Profile: %1\n\n")
		.arg(profileName);
	msg += QStringLiteral("Errors: %1 -> %2 (%3)\n")
		.arg(baseline.errorCount)
		.arg(projected.errorCount)
		.arg(projected.errorCount - baseline.errorCount);
	msg += QStringLiteral("Warnings: %1 -> %2 (%3)")
		.arg(baseline.warningCount)
		.arg(projected.warningCount)
		.arg(projected.warningCount - baseline.warningCount);

	QMessageBox::information(this, QStringLiteral("Rule Impact Preview"), msg);
}

void PcbVisualPlannerDialog::autoFixTraceNetMismatches()
{
	syncSpecFromTable();
	if (traceSegments_.isEmpty()) {
		QMessageBox::information(this, QStringLiteral("Auto-fix Trace Nets"),
			QStringLiteral("No trace segments are available to fix."));
		return;
	}

	auto nearestRef = [this](const QPointF &p) {
		QString bestRef;
		double bestDist = std::numeric_limits<double>::max();
		for (const auto &c : spec_.components) {
			const QPointF center = componentPositions_.value(c.reference, QPointF()) + QPointF(42.0, 18.0);
			const double d = QLineF(p, center).length();
			if (d < bestDist) {
				bestDist = d;
				bestRef = c.reference.trimmed();
			}
		}
		return qMakePair(bestRef, bestDist);
	};

	QHash<QString, QSet<QString>> netToRefs;
	QHash<QString, QSet<QString>> refToNets;
	for (const auto &net : spec_.nets) {
		const QString netName = net.name.trimmed();
		for (const auto &node : net.nodes) {
			const QString ref = componentRefFromNode(node);
			if (ref.isEmpty())
				continue;
			netToRefs[netName].insert(ref);
			refToNets[ref].insert(netName);
		}
	}

	QSet<QString> validNets;
	for (const auto &net : spec_.nets)
		validNets.insert(net.name.trimmed());

	int fixed = 0;
	for (auto &trace : traceSegments_) {
		const QString current = trace.netName.trimmed();
		if (!current.isEmpty() && validNets.contains(current))
			continue;

		const auto a = nearestRef(trace.from);
		const auto b = nearestRef(trace.to);
		if (a.first.isEmpty() || b.first.isEmpty() || a.first == b.first)
			continue;
		if (a.second > 220.0 || b.second > 220.0)
			continue;

		QString selected;
		const QSet<QString> overlap = refToNets.value(a.first) & refToNets.value(b.first);
		if (!overlap.isEmpty()) {
			selected = *overlap.cbegin();
		} else if (refToNets.value(a.first).size() == 1) {
			selected = *refToNets.value(a.first).cbegin();
		} else if (refToNets.value(b.first).size() == 1) {
			selected = *refToNets.value(b.first).cbegin();
		}

		if (selected.isEmpty())
			continue;
		trace.netName = selected;
		++fixed;
	}

	if (fixed > 0) {
		rebuildTraceRows();
		rebuildScene();
		refreshErcBadgeStrip();
	}

	QMessageBox::information(this, QStringLiteral("Auto-fix Trace Nets"),
		QStringLiteral("Updated %1 trace segment(s).").arg(fixed));
}

void PcbVisualPlannerDialog::jumpToFirstConflict()
{
	syncSpecFromTable();
	const CircuitTestReport live = evaluateLiveCircuitChecks();

	int issueIndex = -1;
	for (int i = 0; i < live.issues.size(); ++i) {
		if (live.issues[i].severity == PcbIssueSeverity::Error) {
			issueIndex = i;
			break;
		}
	}
	if (issueIndex < 0) {
		for (int i = 0; i < live.issues.size(); ++i) {
			if (live.issues[i].severity == PcbIssueSeverity::Warning) {
				issueIndex = i;
				break;
			}
		}
	}
	if (issueIndex < 0) {
		QMessageBox::information(this, QStringLiteral("Jump To Conflict"),
			QStringLiteral("No error or warning conflicts found."));
		return;
	}

	const auto issue = live.issues[issueIndex];
	if (issue.code.contains(QStringLiteral("PIN"), Qt::CaseInsensitive)) {
		for (int row = 0; row < pinMapTable_->rowCount(); ++row) {
			auto *pinItem = pinMapTable_->item(row, 2);
			if (!pinItem)
				continue;
			if (issue.message.contains(pinItem->text(), Qt::CaseInsensitive)) {
				pinMapTable_->setCurrentCell(row, 2);
				pinMapTable_->scrollToItem(pinItem);
				break;
			}
		}
	} else if (issue.code.contains(QStringLiteral("TRACE"), Qt::CaseInsensitive) ||
			issue.code.contains(QStringLiteral("ROUTE"), Qt::CaseInsensitive) ||
			issue.code.contains(QStringLiteral("CONN"), Qt::CaseInsensitive)) {
		if (tracesTable_ && tracesTable_->rowCount() > 0)
			tracesTable_->setCurrentCell(0, 0);
	} else {
		if (netsTable_ && netsTable_->rowCount() > 0)
			netsTable_->setCurrentCell(0, 0);
	}

	QMessageBox::information(this, QStringLiteral("Jump To Conflict"),
		QStringLiteral("Focused issue: %1\n%2").arg(issue.code, issue.message));
}

void PcbVisualPlannerDialog::exportPinMapCsv()
{
	syncSpecFromTable();
	const QString defaultName = sanitizeFileStem(spec_.projectName) + QStringLiteral("_pin_map.csv");
	const QString outputPath = QFileDialog::getSaveFileName(
		this,
		QStringLiteral("Export Pin Map CSV"),
		QDir::home().filePath(defaultName),
		QStringLiteral("CSV (*.csv)"));
	if (outputPath.isEmpty())
		return;

	QFile file(outputPath);
	if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
		QMessageBox::warning(this, QStringLiteral("Export Pin Map CSV"),
			QStringLiteral("Could not write file: %1").arg(outputPath));
		return;
	}

	auto csvCell = [](const QString &s) {
		QString out = s;
		out.replace(QStringLiteral("\""), QStringLiteral("\"\""));
		return QStringLiteral("\"") + out + QStringLiteral("\"");
	};

	QTextStream ts(&file);
	ts << "net,reference,pin,resolved_pin\n";
	for (int row = 0; row < pinMapTable_->rowCount(); ++row) {
		const QString net = pinMapTable_->item(row, 0) ? pinMapTable_->item(row, 0)->text().trimmed() : QString();
		const QString ref = pinMapTable_->item(row, 1) ? pinMapTable_->item(row, 1)->text().trimmed() : QString();
		const QString pin = pinMapTable_->item(row, 2) ? pinMapTable_->item(row, 2)->text().trimmed() : QString();
		const QString resolved = pinMapTable_->item(row, 3) ? pinMapTable_->item(row, 3)->text().trimmed() : QString();
		ts << csvCell(net) << ',' << csvCell(ref) << ',' << csvCell(pin) << ',' << csvCell(resolved) << '\n';
	}

	QMessageBox::information(this, QStringLiteral("Export Pin Map CSV"),
		QStringLiteral("Pin map exported to %1").arg(outputPath));
}

void PcbVisualPlannerDialog::importPinMapCsv()
{
	const QString inputPath = QFileDialog::getOpenFileName(
		this,
		QStringLiteral("Import Pin Map CSV"),
		QDir::homePath(),
		QStringLiteral("CSV (*.csv)"));
	if (inputPath.isEmpty())
		return;

	QFile file(inputPath);
	if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
		QMessageBox::warning(this, QStringLiteral("Import Pin Map CSV"),
			QStringLiteral("Could not read file: %1").arg(inputPath));
		return;
	}

	auto parseCsvLine = [](const QString &line) {
		QStringList cells;
		QString cur;
		bool inQuotes = false;
		for (int i = 0; i < line.size(); ++i) {
			const QChar ch = line.at(i);
			if (ch == QLatin1Char('"')) {
				if (inQuotes && i + 1 < line.size() && line.at(i + 1) == QLatin1Char('"')) {
					cur += QLatin1Char('"');
					++i;
				} else {
					inQuotes = !inQuotes;
				}
			} else if (ch == QLatin1Char(',') && !inQuotes) {
				cells.push_back(cur.trimmed());
				cur.clear();
			} else {
				cur += ch;
			}
		}
		cells.push_back(cur.trimmed());
		return cells;
	};

	QTextStream ts(&file);
	QHash<QString, QString> pinUpdates;
	int importedRows = 0;
	while (!ts.atEnd()) {
		const QString line = ts.readLine().trimmed();
		if (line.isEmpty())
			continue;
		const QStringList cells = parseCsvLine(line);
		if (cells.size() < 3)
			continue;
		if (cells[0].compare(QStringLiteral("net"), Qt::CaseInsensitive) == 0 &&
			cells[1].compare(QStringLiteral("reference"), Qt::CaseInsensitive) == 0)
			continue;
		const QString net = cells[0].trimmed();
		const QString ref = cells[1].trimmed();
		const QString pin = cells[2].trimmed();
		if (net.isEmpty() || ref.isEmpty() || pin.isEmpty())
			continue;
		pinUpdates.insert(net + QStringLiteral("|") + ref, pin);
		++importedRows;
	}

	if (pinUpdates.isEmpty()) {
		QMessageBox::information(this, QStringLiteral("Import Pin Map CSV"),
			QStringLiteral("No valid pin mapping rows were found."));
		return;
	}

	for (int row = 0; row < pinMapTable_->rowCount(); ++row) {
		const QString net = pinMapTable_->item(row, 0) ? pinMapTable_->item(row, 0)->text().trimmed() : QString();
		const QString ref = pinMapTable_->item(row, 1) ? pinMapTable_->item(row, 1)->text().trimmed() : QString();
		auto *pinItem = pinMapTable_->item(row, 2);
		if (!pinItem)
			continue;
		const QString key = net + QStringLiteral("|") + ref;
		const auto it = pinUpdates.constFind(key);
		if (it == pinUpdates.cend())
			continue;
		pinItem->setText(it.value());
	}

	syncPinMapRowsToSpec();
	rebuildPinMapRows();
	rebuildNetRows();
	rebuildScene();
	refreshErcBadgeStrip();

	QMessageBox::information(this, QStringLiteral("Import Pin Map CSV"),
		QStringLiteral("Imported %1 row(s) from CSV.").arg(importedRows));
}

void PcbVisualPlannerDialog::mergeNetsDialog()
{
	syncSpecFromTable();
	if (spec_.nets.size() < 2) {
		QMessageBox::information(this, QStringLiteral("Merge Nets"),
			QStringLiteral("At least two nets are required to merge."));
		return;
	}

	QStringList names;
	for (const auto &n : spec_.nets)
		names.push_back(n.name.trimmed());
	names.removeAll(QString());
	names.removeDuplicates();
	std::sort(names.begin(), names.end());

	bool ok = false;
	const QString fromNet = QInputDialog::getItem(this, QStringLiteral("Merge Nets"),
		QStringLiteral("Source net:"), names, 0, false, &ok);
	if (!ok || fromNet.isEmpty())
		return;
	const QString toNet = QInputDialog::getItem(this, QStringLiteral("Merge Nets"),
		QStringLiteral("Target net:"), names, 0, false, &ok);
	if (!ok || toNet.isEmpty() || fromNet == toNet)
		return;

	int fromIndex = -1;
	int toIndex = -1;
	for (int i = 0; i < spec_.nets.size(); ++i) {
		if (spec_.nets[i].name.trimmed() == fromNet)
			fromIndex = i;
		if (spec_.nets[i].name.trimmed() == toNet)
			toIndex = i;
	}
	if (fromIndex < 0 || toIndex < 0 || fromIndex == toIndex)
		return;

	QSet<QString> mergedNodes;
	for (const auto &node : spec_.nets[toIndex].nodes)
		mergedNodes.insert(node.trimmed());
	for (const auto &node : spec_.nets[fromIndex].nodes)
		mergedNodes.insert(node.trimmed());
	spec_.nets[toIndex].nodes = mergedNodes.values();
	std::sort(spec_.nets[toIndex].nodes.begin(), spec_.nets[toIndex].nodes.end());

	for (auto &trace : traceSegments_) {
		if (trace.netName.trimmed() == fromNet)
			trace.netName = toNet;
	}

	if (netClassOverrides_.contains(fromNet) && !lockedNetClasses_.contains(toNet))
		netClassOverrides_.insert(toNet, netClassOverrides_.value(fromNet));
	netClassOverrides_.remove(fromNet);
	lockedNetClasses_.remove(fromNet);

	spec_.nets.removeAt(fromIndex);

	rebuildNetRows();
	rebuildPinMapRows();
	rebuildTraceRows();
	rebuildScene();
	refreshErcBadgeStrip();

	QMessageBox::information(this, QStringLiteral("Merge Nets"),
		QStringLiteral("Merged '%1' into '%2'.").arg(fromNet, toNet));
}

void PcbVisualPlannerDialog::copyNetlistToClipboard()
{
	syncSpecFromTable();
	const QString netlistJson = formatFullCircuitNetlistJson(spec_, circuit_);
	if (auto *cb = QApplication::clipboard()) {
		cb->setText(netlistJson);
		QMessageBox::information(this, QStringLiteral("Visual PCB Planner"),
			QStringLiteral("Netlist JSON copied."));
	}
}

void PcbVisualPlannerDialog::refreshErcBadgeStrip()
{
	if (!ercSummaryLabel_ || !ercShowAllBtn_ || !ercShowErrorsBtn_ || !ercShowWarningsBtn_)
		return;

	const CircuitTestReport liveReport = evaluateLiveCircuitChecks();
	int infos = 0;
	for (const auto &issue : liveReport.issues) {
		if (issue.severity == PcbIssueSeverity::Info)
			++infos;
	}

	ercSummaryLabel_->setText(QStringLiteral("ERC: %1 errors | %2 warnings | %3 infos")
		.arg(liveReport.errorCount)
		.arg(liveReport.warningCount)
		.arg(infos));

	ercShowAllBtn_->setText(QStringLiteral("All (%1)").arg(liveReport.issues.size()));
	ercShowErrorsBtn_->setText(QStringLiteral("Errors (%1)").arg(liveReport.errorCount));
	ercShowWarningsBtn_->setText(QStringLiteral("Warnings (%1)").arg(liveReport.warningCount));

	auto setActiveStyle = [](QPushButton *btn, bool active) {
		if (!btn)
			return;
		btn->setStyleSheet(active ? QStringLiteral("font-weight: 700;") : QString());
	};
	setActiveStyle(ercShowAllBtn_, ercFilterMode_ == ErcFilterMode::All);
	setActiveStyle(ercShowErrorsBtn_, ercFilterMode_ == ErcFilterMode::Errors);
	setActiveStyle(ercShowWarningsBtn_, ercFilterMode_ == ErcFilterMode::Warnings);

	QStringList preview;
	for (const auto &issue : liveReport.issues) {
		const bool include =
			(ercFilterMode_ == ErcFilterMode::All) ||
			(ercFilterMode_ == ErcFilterMode::Errors && issue.severity == PcbIssueSeverity::Error) ||
			(ercFilterMode_ == ErcFilterMode::Warnings && issue.severity == PcbIssueSeverity::Warning);
		if (!include)
			continue;
		preview.push_back(QStringLiteral("%1: %2").arg(issue.code, issue.message));
		if (preview.size() >= 5)
			break;
	}
	ercSummaryLabel_->setToolTip(preview.isEmpty() ? QStringLiteral("No issues in current filter.") : preview.join(QStringLiteral("\n")));
}

void PcbVisualPlannerDialog::copyReportToClipboard()
{
	syncSpecFromTable();
	syncTraceRowsFromTable();
	const QString report = buildReportText();
	if (auto *cb = QApplication::clipboard()) {
		cb->setText(report);
		QMessageBox::information(this, QStringLiteral("Visual PCB Planner"),
			QStringLiteral("Visual planning report copied."));
	}
}

void PcbVisualPlannerDialog::exportRapidPrototypeOutputs()
{
	syncSpecFromTable();
	syncTraceRowsFromTable();
	const CircuitTestReport liveReport = evaluateLiveCircuitChecks();
	if (liveReport.errorCount > 0 || liveReport.warningCount > 0) {
		QStringList issueLines;
		for (const auto &issue : liveReport.issues) {
			if (issue.severity == PcbIssueSeverity::Info)
				continue;
			issueLines.push_back(QStringLiteral("%1: %2").arg(issue.code, issue.message));
			if (issueLines.size() >= 12)
				break;
		}

		QMessageBox preflight(this);
		preflight.setIcon(QMessageBox::Warning);
		preflight.setWindowTitle(QStringLiteral("Export Preflight Checklist"));
		preflight.setText(QStringLiteral("Preflight found %1 error(s) and %2 warning(s).")
			.arg(liveReport.errorCount)
			.arg(liveReport.warningCount));
		preflight.setInformativeText(
			QStringLiteral("Checklist:\n"
				"1. Pin mappings are resolved and reviewed\n"
				"2. Net class constraints are acceptable\n"
				"3. Trace nets match declared net names\n"
				"4. You accept exporting with current issues"));
		preflight.setDetailedText(issueLines.join(QStringLiteral("\n")));
		auto *continueBtn = preflight.addButton(QStringLiteral("Continue Export"), QMessageBox::AcceptRole);
		preflight.addButton(QMessageBox::Cancel);
		auto *ack = new QCheckBox(QStringLiteral("I reviewed the preflight checklist and issues."), &preflight);
		preflight.setCheckBox(ack);
		preflight.exec();
		if (preflight.clickedButton() != continueBtn || !ack->isChecked())
			return;
	}

	const QString exportDir = QFileDialog::getExistingDirectory(
		this,
		QStringLiteral("Select Export Folder"),
		QString());
	if (exportDir.isEmpty())
		return;

	const QString stem = sanitizeFileStem(spec_.projectName);
	const QString kicadPath = QDir(exportDir).filePath(stem + QStringLiteral("_kicad.net"));
	const QString netCsvPath = QDir(exportDir).filePath(stem + QStringLiteral("_netlist.csv"));
	const QString bomPath = QDir(exportDir).filePath(stem + QStringLiteral("_bom.csv"));
	const QString drillPath = QDir(exportDir).filePath(stem + QStringLiteral("_drill.csv"));
	const QString placementPath = QDir(exportDir).filePath(stem + QStringLiteral("_placement.csv"));

	auto writeTextFile = [](const QString &path, const QString &text, QString *error) {
		QFile f(path);
		if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
			if (error)
				*error = QStringLiteral("Failed to write %1").arg(path);
			return false;
		}
		if (f.write(text.toUtf8()) < 0) {
			if (error)
				*error = QStringLiteral("Write failed: %1").arg(path);
			return false;
		}
		return true;
	};

	QString error;
	if (!writeTextFile(kicadPath, buildKiCadNetlist(spec_), &error) ||
		!writeTextFile(netCsvPath, buildNetCsv(spec_), &error) ||
		!writeTextFile(bomPath, buildBomCsv(spec_), &error) ||
		!writeTextFile(drillPath, buildDrillCsv(spec_, componentPositions_), &error) ||
		!writeTextFile(placementPath, buildPlacementCsv(spec_, componentPositions_), &error)) {
		QMessageBox::warning(this, QStringLiteral("Export Rapid Outputs"),
			error.isEmpty() ? QStringLiteral("Failed to export one or more files.") : error);
		return;
	}

	QMessageBox::information(this, QStringLiteral("Export Rapid Outputs"),
		QStringLiteral("Exported:\n- %1\n- %2\n- %3\n- %4\n- %5")
			.arg(kicadPath, netCsvPath, bomPath, drillPath, placementPath));
}

QString PcbVisualPlannerDialog::buildReportText()
{
	const CircuitTestReport liveReport = evaluateLiveCircuitChecks();
	QString report = formatCircuitTestReportMarkdown(spec_, liveReport, prototypePlan_, circuit_);
	if (!sourceBoardImagePath_.isEmpty()) {
		report += QStringLiteral("\n## Reverse Engineering Source\n");
		report += QStringLiteral("- Image: %1\n").arg(sourceBoardImagePath_);
		report += QStringLiteral("- Extracted IC labels: %1\n")
			.arg(extractedIcLabels_.isEmpty() ? QStringLiteral("none") : extractedIcLabels_.join(QStringLiteral(", ")));
	}

	report += QStringLiteral("\n## Trace Connectivity Snapshot\n");
	report += QStringLiteral("- Trace segments: %1\n").arg(traceSegments_.size());
	QSet<QString> tracedNets;
	for (const auto &t : traceSegments_) {
		if (!t.netName.trimmed().isEmpty())
			tracedNets.insert(t.netName.trimmed());
	}
	report += QStringLiteral("- Traced net names: %1\n")
		.arg(tracedNets.isEmpty() ? QStringLiteral("none") : tracedNets.values().join(QStringLiteral(", ")));

	report += QStringLiteral("\n## Net Class Constraints\n");
	for (const auto &c : netClassConstraints_) {
		report += QStringLiteral("- %1: min trace %2 mm, min clearance %3 mm\n")
			.arg(c.name)
			.arg(c.minTraceWidthMm, 0, 'f', 3)
			.arg(c.minClearanceMm, 0, 'f', 3);
	}

	report += QStringLiteral("\n## ERC Quick Fixes\n");
	QSet<QString> seenFixes;
	QStringList fixLines;
	for (const auto &issue : liveReport.issues) {
		if (issue.severity == PcbIssueSeverity::Info || issue.recommendation.trimmed().isEmpty())
			continue;
		const QString key = issue.code.trimmed() + QStringLiteral("|") + issue.recommendation.trimmed();
		if (seenFixes.contains(key))
			continue;
		seenFixes.insert(key);
		fixLines.push_back(QStringLiteral("- %1: %2").arg(issue.code, issue.recommendation.trimmed()));
	}
	if (fixLines.isEmpty()) {
		report += QStringLiteral("- No quick fixes suggested.\n");
	} else {
		report += fixLines.join(QStringLiteral("\n")) + QStringLiteral("\n");
	}

	report += QStringLiteral("\n## Visual Placement Snapshot\n");
	for (const auto &component : spec_.components) {
		const QPointF p = componentPositions_.value(component.reference, QPointF());
		report += QStringLiteral("- %1 (%2, %3) at X=%4, Y=%5\n")
			.arg(component.reference, component.value, component.footprint)
			.arg(p.x(), 0, 'f', 1)
			.arg(p.y(), 0, 'f', 1);
	}
	return report;
}

CircuitTestReport PcbVisualPlannerDialog::evaluateLiveCircuitChecks() const
{
	CircuitTestReport merged = report_;

	auto addIssue = [&](PcbIssueSeverity severity,
						const QString &code,
						const QString &message,
						const QString &recommendation) {
		PcbIssueSeverity effectiveSeverity = severity;
		const auto itOverride = severityOverrides_.constFind(code.trimmed());
		if (itOverride != severityOverrides_.cend())
			effectiveSeverity = itOverride.value();
		merged.issues.push_back({effectiveSeverity, code, message, recommendation});
		if (effectiveSeverity == PcbIssueSeverity::Error)
			++merged.errorCount;
		else if (effectiveSeverity == PcbIssueSeverity::Warning)
			++merged.warningCount;
	};

	QSet<QString> componentRefs;
	QSet<QString> duplicateRefs;
	for (const auto &c : spec_.components) {
		const QString ref = c.reference.trimmed();
		if (ref.isEmpty())
			continue;
		if (componentRefs.contains(ref))
			duplicateRefs.insert(ref);
		componentRefs.insert(ref);
	}
	for (const auto &ref : duplicateRefs) {
		addIssue(PcbIssueSeverity::Error,
			QStringLiteral("LIVE_REF_DUP_001"),
			QStringLiteral("Duplicate component reference '%1' detected.").arg(ref),
			QStringLiteral("Ensure each component has a unique reference designator."));
	}

	auto nodeRef = [](const QString &node) {
		const int dot = node.indexOf(QLatin1Char('.'));
		return (dot > 0 ? node.left(dot) : node).trimmed();
	};

	QHash<QString, QSet<QString>> netToRefs;
	QHash<QString, QString> pinOwnerNet;
	QHash<QString, PcbComponent> componentByRef;
	for (const auto &c : spec_.components) {
		componentByRef.insert(c.reference.trimmed(), c);
	}
	for (const auto &net : spec_.nets) {
		const QString netNameTrimmed = net.name.trimmed();
		QSet<QString> refs;
		for (const auto &node : net.nodes) {
			const QString ref = nodeRef(node);
			const QString pin = componentPinFromNode(node);
			if (ref.isEmpty())
				continue;
			if (!componentRefs.contains(ref)) {
				addIssue(PcbIssueSeverity::Error,
					QStringLiteral("LIVE_NET_REF_001"),
					QStringLiteral("Net '%1' references missing component '%2'.").arg(net.name, ref),
					QStringLiteral("Fix net node names or add the missing component."));
				continue;
			}
			refs.insert(ref);
			const auto itComponent = componentByRef.constFind(ref);
			if (itComponent != componentByRef.cend()) {
				const QString resolvedPin = resolvePinAliasForComponent(*itComponent, pin);
				const QString refPin = ref + QStringLiteral(".") + resolvedPin;
				const auto ownerIt = pinOwnerNet.constFind(refPin);
				if (ownerIt != pinOwnerNet.cend() && ownerIt.value() != netNameTrimmed) {
					addIssue(PcbIssueSeverity::Error,
						QStringLiteral("LIVE_PIN_DUPNET_001"),
						QStringLiteral("Pin '%1' is assigned to both net '%2' and '%3'.")
							.arg(refPin, ownerIt.value(), netNameTrimmed),
						QStringLiteral("Ensure each physical pin belongs to exactly one net."));
				} else {
					pinOwnerNet.insert(refPin, netNameTrimmed);
				}

				const QString family = footprintFamily(itComponent->footprint);
				const bool requiresNumericPin = !family.isEmpty();
				if (requiresNumericPin) {
					bool okPin = false;
					const int pinIndex = resolvedPin.toInt(&okPin);
					if (!okPin || pinIndex <= 0) {
						addIssue(PcbIssueSeverity::Error,
							QStringLiteral("LIVE_PIN_FMT_001"),
							QStringLiteral("Node '%1' must map to numeric pin index for %2 package.")
								.arg(node, family),
							QStringLiteral("Set pin to integer format (1..N) in the pin mapping editor."));
					} else {
						const int maxPin = pinCountFromFootprint(itComponent->footprint, 16);
						if (pinIndex > maxPin) {
							addIssue(PcbIssueSeverity::Error,
								QStringLiteral("LIVE_PIN_OOR_001"),
								QStringLiteral("Node '%1' pin %2 exceeds footprint pin count %3.")
									.arg(node)
									.arg(pinIndex)
									.arg(maxPin),
								QStringLiteral("Use a valid pin index for the selected package footprint."));
						}
					}
				}
			}
		}
		netToRefs.insert(netNameTrimmed, refs);
	}

	QHash<QString, NetClassConstraint> classRules;
	for (const auto &c : netClassConstraints_) {
		classRules.insert(c.name.trimmed().toUpper(), c);
	}
	for (const auto &net : spec_.nets) {
		const QString netName = net.name.trimmed();
		const QString cls = effectiveNetClass(netName);
		const auto itRule = classRules.constFind(cls);
		if (itRule == classRules.cend())
			continue;
		if (spec_.rules.traceWidthMm + 1e-6 < itRule->minTraceWidthMm) {
			addIssue(PcbIssueSeverity::Error,
				QStringLiteral("LIVE_CLASS_TRACE_001"),
				QStringLiteral("Net '%1' (%2) requires trace width >= %3 mm, current rule is %4 mm.")
					.arg(netName)
					.arg(cls)
					.arg(itRule->minTraceWidthMm, 0, 'f', 3)
					.arg(spec_.rules.traceWidthMm, 0, 'f', 3),
				QStringLiteral("Increase board trace width rule or relax class constraint."));
		}
		if (spec_.rules.clearanceMm + 1e-6 < itRule->minClearanceMm) {
			addIssue(PcbIssueSeverity::Error,
				QStringLiteral("LIVE_CLASS_CLEAR_001"),
				QStringLiteral("Net '%1' (%2) requires clearance >= %3 mm, current rule is %4 mm.")
					.arg(netName)
					.arg(cls)
					.arg(itRule->minClearanceMm, 0, 'f', 3)
					.arg(spec_.rules.clearanceMm, 0, 'f', 3),
				QStringLiteral("Increase board clearance rule or relax class constraint."));
		}
	}

	auto nearestRef = [this](const QPointF &p) {
		QString bestRef;
		double bestDist = std::numeric_limits<double>::max();
		for (const auto &c : spec_.components) {
			const QPointF center = componentPositions_.value(c.reference, QPointF()) + QPointF(42.0, 18.0);
			const double d = QLineF(p, center).length();
			if (d < bestDist) {
				bestDist = d;
				bestRef = c.reference;
			}
		}
		return qMakePair(bestRef, bestDist);
	};

	QHash<QString, QHash<QString, QSet<QString>>> graphByNet;
	QSet<QString> validNetNames;
	for (const auto &n : spec_.nets)
		validNetNames.insert(n.name.trimmed());
	for (const auto &t : traceSegments_) {
		const QString net = t.netName.trimmed();
		if (net.isEmpty())
			continue;
		if (!validNetNames.contains(net)) {
			addIssue(PcbIssueSeverity::Warning,
				QStringLiteral("LIVE_TRACE_NET_001"),
				QStringLiteral("Trace segment references unknown net '%1'.").arg(net),
				QStringLiteral("Rename trace net to an existing net or add the missing net."));
			continue;
		}
		const auto a = nearestRef(t.from);
		const auto b = nearestRef(t.to);
		if (a.first.isEmpty() || b.first.isEmpty() || a.first == b.first)
			continue;
		if (a.second > 220.0 || b.second > 220.0)
			continue;
		graphByNet[net][a.first].insert(b.first);
		graphByNet[net][b.first].insert(a.first);
	}

	for (const auto &net : spec_.nets) {
		const QString netName = net.name.trimmed();
		const QSet<QString> required = netToRefs.value(netName);
		if (required.size() < 2)
			continue;

		const auto graph = graphByNet.value(netName);
		if (graph.isEmpty()) {
			addIssue(PcbIssueSeverity::Warning,
				QStringLiteral("LIVE_ROUTE_001"),
				QStringLiteral("Net '%1' has no traced routing segments.").arg(netName),
				QStringLiteral("Create trace segments for this net or import from a routed board image."));
			continue;
		}

		const QString start = *required.cbegin();
		QSet<QString> visited;
		QQueue<QString> q;
		visited.insert(start);
		q.enqueue(start);
		while (!q.isEmpty()) {
			const QString cur = q.dequeue();
			const auto neighbors = graph.value(cur);
			for (const auto &n : neighbors) {
				if (visited.contains(n))
					continue;
				visited.insert(n);
				q.enqueue(n);
			}
		}

		QSet<QString> missing = required;
		for (const auto &v : visited)
			missing.remove(v);
		if (!missing.isEmpty()) {
			addIssue(PcbIssueSeverity::Error,
				QStringLiteral("LIVE_CONN_001"),
				QStringLiteral("Net '%1' is disconnected across components: %2")
					.arg(netName, missing.values().join(QStringLiteral(", "))),
				QStringLiteral("Add/adjust trace segments so all nodes in the net are connected."));
		}
	}

	QSet<QString> refsOnAnyNet;
	for (auto it = netToRefs.cbegin(); it != netToRefs.cend(); ++it) {
		for (const auto &ref : it.value())
			refsOnAnyNet.insert(ref);
	}
	for (const auto &ref : componentRefs) {
		if (!refsOnAnyNet.contains(ref)) {
			addIssue(PcbIssueSeverity::Warning,
				QStringLiteral("LIVE_FLOAT_001"),
				QStringLiteral("Component '%1' is not connected to any net.").arg(ref),
				QStringLiteral("Attach at least one pin of this component to a valid net."));
		}
	}

	if (merged.issues.isEmpty()) {
		addIssue(PcbIssueSeverity::Info,
			QStringLiteral("LIVE_ERC_PASS"),
			QStringLiteral("Live connectivity and net-reference checks passed."),
			QStringLiteral("Proceed with routing refinement and fabrication export."));
	}

	return merged;
}

} // namespace laserapp

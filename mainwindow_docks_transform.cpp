// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "mainwindow.h"

#include <QFile>
#include <QTextStream>
#include <QDockWidget>
#include <QWidget>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QGridLayout>
#include <QLabel>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QLineEdit>
#include <QFontComboBox>
#include <QToolButton>
#include <QPushButton>
#include <QSlider>
#include <QGroupBox>
#include <QScrollArea>
#include <QFrame>
#include <QGraphicsDropShadowEffect>
#include <QSizePolicy>
#include <QSettings>
#include <QPropertyAnimation>
#include <QEasingCurve>
#include <QAbstractAnimation>
#include <QMenu>
#include <QAction>
#include <QPoint>
#include <QString>
#include <QStringLiteral>
#include <QTransform>
#include <QAbstractSpinBox>
#include <QStyle>
#include <QStyleFactory>
#include <QProxyStyle>
#include <QPainter>
#include <QPen>
#include <QColor>
#include <QSignalBlocker>
#include <functional>

#include <cmath>
#include <algorithm>

namespace {

// Custom style for the selection-overlay spinboxes.
// Applied via setStyle() — per-widget style takes priority over any ancestor
// setStyleSheet(), so QStyleSheetStyle never intercepts our spinbox rendering.
// Fusion as the base style provides font-metrics-based geometry (no UxTheme),
// and we override drawComplexControl to paint the exact dark/blue-border look.
class OverlaySpinBoxStyle final : public QProxyStyle
{
public:
    explicit OverlaySpinBoxStyle(QObject *parent = nullptr)
        : QProxyStyle(QStyleFactory::create(QStringLiteral("Fusion")))
    {
        if (parent) setParent(parent);
    }

    // The edit-field widget rect inside the spinbox: full interior with a small clearance.
    QRect subControlRect(ComplexControl cc, const QStyleOptionComplex *opt,
                         SubControl sc, const QWidget *w) const override
    {
        if (cc == CC_SpinBox) {
            if (sc == SC_SpinBoxEditField)
                return opt->rect.adjusted(4, 2, -4, -2);
            if (sc == SC_SpinBoxUp || sc == SC_SpinBoxDown)
                return QRect(); // NoButtons — no space needed
        }
        return QProxyStyle::subControlRect(cc, opt, sc, w);
    }

    // The text draw rect INSIDE the QLineEdit child.
    // This is what actually determines whether text gets clipped.
    // The global app stylesheet has "QLineEdit { padding: 8px 12px }" which
    // QStyleSheetStyle applies via SE_LineEditContents, clipping 11px text in
    // a 28px widget. By installing this style on the QLineEdit child too, we
    // intercept that call and return a correct inset instead.
    QRect subElementRect(SubElement se, const QStyleOption *opt,
                         const QWidget *w) const override
    {
        if (se == SE_LineEditContents)
            return opt->rect.adjusted(3, 1, -3, -1); // 2px vertical breathing room only
        return QProxyStyle::subElementRect(se, opt, w);
    }

    // Paint the spinbox frame ourselves: dark navy fill + blue accent border.
    // The QLineEdit child inside handles text rendering independently.
    void drawComplexControl(ComplexControl cc, const QStyleOptionComplex *opt,
                            QPainter *p, const QWidget *w) const override
    {
        if (cc != CC_SpinBox) {
            QProxyStyle::drawComplexControl(cc, opt, p, w);
            return;
        }
        const bool enabled = opt->state & QStyle::State_Enabled;
        const bool focused = opt->state & QStyle::State_HasFocus;
        const bool hovered = opt->state & QStyle::State_MouseOver;

        p->save();
        p->setRenderHint(QPainter::Antialiasing);

        const QRectF r = QRectF(opt->rect).adjusted(0.5, 0.5, -0.5, -0.5);

        // Background: dark navy, slightly lighter on focus
        QColor bg;
        if (!enabled)
            bg = QColor(14, 18, 28);
        else if (focused)
            bg = QColor(22, 40, 68);  // rgba(64,180,255,0.08) over dark → ~22,40,68
        else
            bg = QColor(18, 24, 38);
        p->setPen(Qt::NoPen);
        p->setBrush(bg);
        p->drawRoundedRect(r, 4.0, 4.0);

        // Border: blue accent, intensity tracks focus > hover > default > disabled
        int alpha;
        if (!enabled)      alpha = 20;
        else if (focused)  alpha = 153;  // rgba(64,180,255,0.6)
        else if (hovered)  alpha = 90;   // rgba(64,180,255,0.35)
        else               alpha = 46;   // rgba(64,180,255,0.18)
        p->setPen(QPen(QColor(64, 180, 255, alpha), 1.0));
        p->setBrush(Qt::NoBrush);
        p->drawRoundedRect(r, 4.0, 4.0);

        p->restore();
    }

    // Suppress the QLineEdit's own background panel so our CC_SpinBox background
    // is the sole painted layer (no double-paint or white flash).
    void drawPrimitive(PrimitiveElement pe, const QStyleOption *opt,
                       QPainter *p, const QWidget *w) const override
    {
        if ((pe == PE_PanelLineEdit || pe == PE_FrameLineEdit) &&
            w && w->objectName() == QLatin1String("qt_spinbox_lineedit")) {
            return; // transparent — parent spinbox background shows through
        }
        QProxyStyle::drawPrimitive(pe, opt, p, w);
    }
};

template <typename Func>
QMetaObject::Connection connectCheckStateChangedCompat(QCheckBox *check, const QObject *context, Func slot) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
	return QObject::connect(check, &QCheckBox::checkStateChanged, context, slot);
#else
	return QObject::connect(check, &QCheckBox::stateChanged, context,
		[slot](int state) { slot(static_cast<Qt::CheckState>(state)); });
#endif
}
}

void MainWindow::createTransformDock() {

	transformDock_ = new QDockWidget("Properties", this);

	auto *container = new QWidget(transformDock_);

	transformDock_->setWidget(container);

	auto *layout = new QVBoxLayout(container);

	layout->setContentsMargins(6, 6, 6, 6);

	layout->setSpacing(6);

	applyModernPanelStyle(container);

	installAdvanceOnEnter(container);



	objectPropsHeaderRow_ = new QWidget(container);

	auto *headerLayout = new QHBoxLayout(objectPropsHeaderRow_);

	headerLayout->setContentsMargins(0, 0, 0, 0);

	headerLayout->setSpacing(6);

	outputEnabledCheck_ = new QCheckBox("Output", container);

	outputEnabledCheck_->setTristate(true);

	outputEnabledCheck_->setVisible(false);

	headerLayout->addWidget(outputEnabledCheck_, 0, Qt::AlignRight);

	layout->addWidget(objectPropsHeaderRow_);

	connectCheckStateChangedCompat(outputEnabledCheck_, this, [this](Qt::CheckState state) {

		if (state == Qt::PartiallyChecked) {

			return;

		}

		if (!preview_) return;

		const QVector<int> sel = preview_->selectedShapeIndices();

		if (sel.isEmpty()) return;

		setOutputEnabledForSelection(sel, state == Qt::Checked);

	});



	layerPropsHeaderRow_ = new QWidget(container);

	auto *layerHeaderLayout = new QHBoxLayout(layerPropsHeaderRow_);

	layerHeaderLayout->setContentsMargins(0, 0, 0, 0);

	layerHeaderLayout->setSpacing(6);

	auto *layerHeaderLabel = new QLabel("Layer Properties", container);

	layerHeaderLabel->setStyleSheet("font-weight: 600;");

	layerHeaderLayout->addWidget(layerHeaderLabel, 1);

	layerPropsAdvancedToggle_ = new QToolButton(container);

	layerPropsAdvancedToggle_->setAutoRaise(true);

	layerPropsAdvancedToggle_->setCheckable(true);

	layerPropsAdvancedToggle_->setIcon(neonIcon(QStyle::SP_FileDialogDetailedView));

	layerPropsAdvancedToggle_->setToolTip("Advanced layer properties");

	layerPropsActiveBadge_ = new QLabel("ACTIVE", container);

	layerPropsActiveBadge_->setStyleSheet("color: rgba(64,180,255,0.9); font-weight: 600;");

	layerHeaderLayout->addWidget(layerPropsAdvancedToggle_, 0, Qt::AlignRight);

	layerHeaderLayout->addWidget(layerPropsActiveBadge_, 0, Qt::AlignRight);

	layout->addWidget(layerPropsHeaderRow_);



	layerPropsBasicPanel_ = new QWidget(container);

	auto *layerBasicLayout = new QFormLayout(layerPropsBasicPanel_);

	layerBasicLayout->setContentsMargins(0, 0, 0, 0);

	layerBasicLayout->setSpacing(6);



	layerPropsInfoLabel_ = new QLabel(layerPropsBasicPanel_);

	layerPropsInfoLabel_->setStyleSheet("color: rgba(255,255,255,175); font-size: 11px;");

	layerBasicLayout->addRow("Layer", layerPropsInfoLabel_);



	auto *layerFlagsRow = new QWidget(layerPropsBasicPanel_);

	auto *layerFlagsLayout = new QHBoxLayout(layerFlagsRow);

	layerFlagsLayout->setContentsMargins(0, 0, 0, 0);

	layerFlagsLayout->setSpacing(8);

	layerPropsVisibleCheck_ = new QCheckBox("Visible", layerFlagsRow);

	layerPropsLockedCheck_ = new QCheckBox("Locked", layerFlagsRow);

	layerFlagsLayout->addWidget(layerPropsVisibleCheck_);

	layerFlagsLayout->addWidget(layerPropsLockedCheck_);

	layerFlagsLayout->addStretch(1);

	layerBasicLayout->addRow("Flags", layerFlagsRow);



	layerBasicNameEdit_ = new QLineEdit(layerPropsBasicPanel_);

	layerBasicNameEdit_->setPlaceholderText("Layer name");

	layerBasicLayout->addRow("Name", layerBasicNameEdit_);



	layerBasicTypeCombo_ = new QComboBox(layerPropsBasicPanel_);

	layerBasicTypeCombo_->addItem(opTypeToDisplayName(laserapp::LayerOperationType::Cut));

	layerBasicTypeCombo_->addItem(opTypeToDisplayName(laserapp::LayerOperationType::Engrave));

	layerBasicTypeCombo_->addItem(QStringLiteral("Score"));

	layerBasicTypeCombo_->addItem(opTypeToDisplayName(laserapp::LayerOperationType::Tool));

	layerBasicTypeCombo_->addItem(opTypeToDisplayName(laserapp::LayerOperationType::Label));

	layerBasicLayout->addRow("Type", layerBasicTypeCombo_);



	layerBasicModeCombo_ = new QComboBox(layerPropsBasicPanel_);

	layerBasicModeCombo_->addItem(engraveModeToDisplayName(laserapp::EngraveMode::Fill));

	layerBasicModeCombo_->addItem(engraveModeToDisplayName(laserapp::EngraveMode::Line));

	layerBasicLayout->addRow("Mode", layerBasicModeCombo_);



	layerBasicSpeedSpin_ = new QDoubleSpinBox(layerPropsBasicPanel_);

	layerBasicSpeedSpin_->setDecimals(2);

	layerBasicSpeedSpin_->setRange(0.01, 2000.0);

	layerBasicSpeedSpin_->setSingleStep(1.0);

	layerBasicSpeedSpin_->setKeyboardTracking(false);

	layerBasicSpeedSpin_->setSuffix(" mm/s");

	layerBasicLayout->addRow("Speed", layerBasicSpeedSpin_);



	layerBasicPowerSpin_ = new QDoubleSpinBox(layerPropsBasicPanel_);

	layerBasicPowerSpin_->setDecimals(1);

	layerBasicPowerSpin_->setRange(0.0, 100.0);

	layerBasicPowerSpin_->setSingleStep(1.0);

	layerBasicPowerSpin_->setKeyboardTracking(false);

	layerBasicPowerSpin_->setSuffix(" %");

	layerBasicLayout->addRow("Power", layerBasicPowerSpin_);



	layerBasicPassesSpin_ = new QSpinBox(layerPropsBasicPanel_);

	layerBasicPassesSpin_->setRange(1, 100);

	layerBasicPassesSpin_->setSingleStep(1);

	layerBasicPassesSpin_->setKeyboardTracking(false);

	layerBasicLayout->addRow("Passes", layerBasicPassesSpin_);



	layout->addWidget(layerPropsBasicPanel_);



	layerPropsAdvancedPanel_ = new QWidget(container);

	auto *layerAdvancedLayout = new QFormLayout(layerPropsAdvancedPanel_);

	layerAdvancedLayout->setContentsMargins(0, 0, 0, 0);

	layerAdvancedLayout->setSpacing(6);

	layerPropsAdvancedPanel_->setVisible(false);



	layerAdvancedIntervalSpin_ = new QDoubleSpinBox(layerPropsAdvancedPanel_);

	layerAdvancedIntervalSpin_->setDecimals(3);

	layerAdvancedIntervalSpin_->setRange(0.0, 50.0);

	layerAdvancedIntervalSpin_->setSingleStep(0.05);

	layerAdvancedIntervalSpin_->setToolTip("Fill interval (mm). 0 uses beam width.");

	layerAdvancedLayout->addRow("Fill interval", layerAdvancedIntervalSpin_);



	layerAdvancedLeadInSpin_ = new QDoubleSpinBox(layerPropsAdvancedPanel_);

	layerAdvancedLeadInSpin_->setDecimals(2);

	layerAdvancedLeadInSpin_->setRange(0.0, 100.0);

	layerAdvancedLeadInSpin_->setSingleStep(0.1);

	layerAdvancedLeadInSpin_->setToolTip("Lead-in length (mm) for line/cut paths.");

	layerAdvancedLayout->addRow("Lead-in", layerAdvancedLeadInSpin_);



	layerAdvancedLeadOutSpin_ = new QDoubleSpinBox(layerPropsAdvancedPanel_);

	layerAdvancedLeadOutSpin_->setDecimals(2);

	layerAdvancedLeadOutSpin_->setRange(0.0, 100.0);

	layerAdvancedLeadOutSpin_->setSingleStep(0.1);

	layerAdvancedLeadOutSpin_->setToolTip("Lead-out length (mm) for line/cut paths.");

	layerAdvancedLayout->addRow("Lead-out", layerAdvancedLeadOutSpin_);



	layerAdvancedDashOnSpin_ = new QDoubleSpinBox(layerPropsAdvancedPanel_);

	layerAdvancedDashOnSpin_->setDecimals(2);

	layerAdvancedDashOnSpin_->setRange(0.0, 100.0);

	layerAdvancedDashOnSpin_->setSingleStep(0.1);

	layerAdvancedDashOnSpin_->setToolTip("Perforation on-length (mm). 0 disables.");

	layerAdvancedLayout->addRow("Dash on", layerAdvancedDashOnSpin_);



	layerAdvancedDashOffSpin_ = new QDoubleSpinBox(layerPropsAdvancedPanel_);

	layerAdvancedDashOffSpin_->setDecimals(2);

	layerAdvancedDashOffSpin_->setRange(0.0, 100.0);

	layerAdvancedDashOffSpin_->setSingleStep(0.1);

	layerAdvancedDashOffSpin_->setToolTip("Perforation off-length (mm). 0 disables.");

	layerAdvancedLayout->addRow("Dash off", layerAdvancedDashOffSpin_);



	layerAdvancedPassOffsetSpin_ = new QDoubleSpinBox(layerPropsAdvancedPanel_);

	layerAdvancedPassOffsetSpin_->setDecimals(3);

	layerAdvancedPassOffsetSpin_->setRange(-5.0, 5.0);

	layerAdvancedPassOffsetSpin_->setSingleStep(0.05);

	layerAdvancedPassOffsetSpin_->setToolTip("Per-pass offset (mm) for multi-pass cutting.");

	layerAdvancedLayout->addRow("Pass offset", layerAdvancedPassOffsetSpin_);



	layerAdvancedZOffsetSpin_ = new QDoubleSpinBox(layerPropsAdvancedPanel_);

	layerAdvancedZOffsetSpin_->setDecimals(3);

	layerAdvancedZOffsetSpin_->setRange(-50.0, 50.0);

	layerAdvancedZOffsetSpin_->setSingleStep(0.1);

	layerAdvancedZOffsetSpin_->setToolTip("Per-layer Z offset (mm). 0 disables.");

	layerAdvancedLayout->addRow("Z offset", layerAdvancedZOffsetSpin_);



	layerAdvancedMinPowerSpin_ = new QSpinBox(layerPropsAdvancedPanel_);

	layerAdvancedMinPowerSpin_->setRange(-1, 1000);

	layerAdvancedMinPowerSpin_->setToolTip("Minimum power S (use -1 to disable clamp)");

	layerAdvancedLayout->addRow("Min power S", layerAdvancedMinPowerSpin_);



	layerAdvancedMaxPowerSpin_ = new QSpinBox(layerPropsAdvancedPanel_);

	layerAdvancedMaxPowerSpin_->setRange(-1, 1000);

	layerAdvancedMaxPowerSpin_->setToolTip("Maximum power S (use -1 to disable clamp)");

	layerAdvancedLayout->addRow("Max power S", layerAdvancedMaxPowerSpin_);



	layerAdvancedGradientCheck_ = new QCheckBox("Gradient fill (engrave)", layerPropsAdvancedPanel_);

	layerAdvancedGradientCheck_->setToolTip("Enable power gradient across fill scanlines.");

	layerAdvancedLayout->addRow("Gradient", layerAdvancedGradientCheck_);



	layerAdvancedGradientStartSpin_ = new QSpinBox(layerPropsAdvancedPanel_);

	layerAdvancedGradientStartSpin_->setRange(0, 1000);

	layerAdvancedLayout->addRow("Gradient start S", layerAdvancedGradientStartSpin_);



	layerAdvancedGradientEndSpin_ = new QSpinBox(layerPropsAdvancedPanel_);

	layerAdvancedGradientEndSpin_->setRange(0, 1000);

	layerAdvancedLayout->addRow("Gradient end S", layerAdvancedGradientEndSpin_);



	layerAdvancedCornerRampSpin_ = new QDoubleSpinBox(layerPropsAdvancedPanel_);

	layerAdvancedCornerRampSpin_->setDecimals(2);

	layerAdvancedCornerRampSpin_->setRange(0.0, 50.0);

	layerAdvancedCornerRampSpin_->setSingleStep(0.1);

	layerAdvancedCornerRampSpin_->setToolTip("Corner ramp length (mm). 0 disables.");

	layerAdvancedLayout->addRow("Corner ramp", layerAdvancedCornerRampSpin_);



	layerAdvancedCornerPowerSpin_ = new QSpinBox(layerPropsAdvancedPanel_);

	layerAdvancedCornerPowerSpin_->setRange(-1, 1000);

	layerAdvancedCornerPowerSpin_->setToolTip("Corner power S (-1 uses layer power). Only for laser mode.");

	layerAdvancedLayout->addRow("Corner power S", layerAdvancedCornerPowerSpin_);



	layerAdvancedCornerFeedSpin_ = new QDoubleSpinBox(layerPropsAdvancedPanel_);

	layerAdvancedCornerFeedSpin_->setDecimals(2);

	layerAdvancedCornerFeedSpin_->setRange(0.05, 1.0);

	layerAdvancedCornerFeedSpin_->setSingleStep(0.05);

	layerAdvancedCornerFeedSpin_->setToolTip("Corner feed scale (0.05-1.0). 1.0 disables.");

	layerAdvancedLayout->addRow("Corner feed scale", layerAdvancedCornerFeedSpin_);



	layout->addWidget(layerPropsAdvancedPanel_);

	connect(layerPropsAdvancedToggle_, &QToolButton::toggled, this, [this](bool on) {

		if (layerPropsAdvancedPanel_) {

			layerPropsAdvancedPanel_->setVisible(on && layerPropsVisible_);

		}

	});

	if (layerPropsVisibleCheck_) {

		connect(layerPropsVisibleCheck_, &QCheckBox::toggled, this, [this](bool on) {

			if (syncingLayerBasicUi_) return;

			if (!structuredDoc_.has_value() || structuredDoc_->layers.isEmpty()) return;

			const int idx = qBound(0, activeLayerIndex_, structuredDoc_->layers.size() - 1);

			setLayerVisibility(idx, on);

		});

	}

	if (layerPropsLockedCheck_) {

		connect(layerPropsLockedCheck_, &QCheckBox::toggled, this, [this](bool on) {

			if (syncingLayerBasicUi_) return;

			if (!structuredDoc_.has_value() || structuredDoc_->layers.isEmpty()) return;

			const int idx = qBound(0, activeLayerIndex_, structuredDoc_->layers.size() - 1);

			setLayerLocked(idx, on);

		});

	}



	// Hidden by default; shown only when layer swatch is clicked.

	if (layerPropsHeaderRow_) layerPropsHeaderRow_->setVisible(false);

	if (layerPropsBasicPanel_) layerPropsBasicPanel_->setVisible(false);

	if (layerPropsAdvancedPanel_) layerPropsAdvancedPanel_->setVisible(false);

	if (layerPropsActiveBadge_) layerPropsActiveBadge_->setVisible(false);

	setObjectPropertiesVisible(false);



	objectAdvancedPanel_ = new QWidget(container);

	auto *advancedLayout = new QVBoxLayout(objectAdvancedPanel_);

	advancedLayout->setContentsMargins(0, 0, 0, 0);

	advancedLayout->setSpacing(6);

	objectAdvancedPanel_->setVisible(false);



	flipModeCombo_ = new QComboBox(container);

	flipModeCombo_->setSizeAdjustPolicy(QComboBox::AdjustToContents);

	flipModeCombo_->addItem("Mode: Stable (bake)", int(FlipMode::BakeVectors));

	flipModeCombo_->addItem("Mode: Keep types", int(FlipMode::Transform));

	flipModeCombo_->setCurrentIndex(0);

	flipModeCombo_->setVisible(false);



	flipPivotCombo_ = new QComboBox(container);

	flipPivotCombo_->setSizeAdjustPolicy(QComboBox::AdjustToContents);

	flipPivotCombo_->addItem("Pivot: Center", int(PivotPoint::Center));

	flipPivotCombo_->addItem("Pivot: Top Left", int(PivotPoint::TopLeft));

	flipPivotCombo_->addItem("Pivot: Top", int(PivotPoint::Top));

	flipPivotCombo_->addItem("Pivot: Top Right", int(PivotPoint::TopRight));

	flipPivotCombo_->addItem("Pivot: Left", int(PivotPoint::Left));

	flipPivotCombo_->addItem("Pivot: Right", int(PivotPoint::Right));

	flipPivotCombo_->addItem("Pivot: Bottom Left", int(PivotPoint::BottomLeft));

	flipPivotCombo_->addItem("Pivot: Bottom", int(PivotPoint::Bottom));

	flipPivotCombo_->addItem("Pivot: Bottom Right", int(PivotPoint::BottomRight));

	flipPivotCombo_->setCurrentIndex(0);

	flipPivotCombo_->setVisible(false);



	objectSizePanel_ = new QWidget(container);

	auto *sizeLayout = new QVBoxLayout(objectSizePanel_);

	sizeLayout->setContentsMargins(0, 0, 0, 0);

	sizeLayout->setSpacing(6);

	auto *form = new QFormLayout();

	form->setContentsMargins(0, 0, 0, 0);

	form->setSpacing(6);



	selWidthSpin_ = new QDoubleSpinBox(container);

	selWidthSpin_->setDecimals(4);

	selWidthSpin_->setRange(0.0001, 100000.0);

	selWidthSpin_->setSuffix(QStringLiteral(" %1").arg(statusUnitSuffix()));

	selWidthSpin_->setKeyboardTracking(false);

	selWidthSpin_->setEnabled(false);

	selWidthSpin_->setFixedWidth(130);

	form->addRow("Width:", selWidthSpin_);



	selHeightSpin_ = new QDoubleSpinBox(container);

	selHeightSpin_->setDecimals(4);

	selHeightSpin_->setRange(0.0001, 100000.0);

	selHeightSpin_->setSuffix(QStringLiteral(" %1").arg(statusUnitSuffix()));

	selHeightSpin_->setKeyboardTracking(false);

	selHeightSpin_->setEnabled(false);

	selHeightSpin_->setFixedWidth(130);

	form->addRow("Height:", selHeightSpin_);



	lockAspectCheck_ = new QCheckBox("Lock aspect", container);
	lockAspectCheck_->setChecked(initialLockAspectEnabled_);
	lockAspectCheck_->setEnabled(false);



	sizeLayout->addLayout(form);

	sizeLayout->addWidget(lockAspectCheck_);



	objectAdvancedToggle_ = new QToolButton(container);

	objectAdvancedToggle_->setText(QStringLiteral("Advanced"));

	objectAdvancedToggle_->setCheckable(true);

	objectAdvancedToggle_->setToolTip(QStringLiteral("Show advanced tools and image controls"));

	layout->addWidget(objectAdvancedToggle_);

	layout->addWidget(objectAdvancedPanel_);

	connect(objectAdvancedToggle_, &QToolButton::toggled, this, [this](bool on) {

		if (objectAdvancedPanel_) {

			objectAdvancedPanel_->setVisible(on && (!layerPropsVisible_));

		}

	});



	const int kOverlayMaxHeight = 580;

	selectionOverlay_ = new QWidget(canvasContainer_);
	selectionOverlay_->setObjectName(QStringLiteral("SelectionOverlay"));
	selectionOverlay_->setAttribute(Qt::WA_StyledBackground, true);
	selectionOverlay_->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
	selectionOverlay_->setStyleSheet(
		"QWidget#SelectionOverlay {"
		"  background: qlineargradient(x1:0, y1:0, x2:0.3, y2:1,"
		"    stop:0 rgba(16,20,30,0.96), stop:1 rgba(10,14,22,0.93));"
		"  border: 1px solid rgba(64,180,255,0.22);"
		"  border-radius: 10px;"
		"}"
		"QLabel { background: transparent; border: none; }"
		"QCheckBox { background: transparent; border: none;"
		"  color: rgba(160,200,240,0.6); font-size: 9px; }"
		"QCheckBox::indicator { width: 12px; height: 12px; border-radius: 3px;"
		"  border: 1px solid rgba(64,180,255,0.3); background: rgba(255,255,255,0.03); }"
		"QCheckBox::indicator:checked { background: rgba(64,180,255,0.35);"
		"  border: 1px solid rgba(64,180,255,0.6); }"
	);
	{
		auto *shadow = new QGraphicsDropShadowEffect(selectionOverlay_);
		shadow->setBlurRadius(16);
		shadow->setColor(QColor(30, 120, 220, 80));
		shadow->setOffset(0, 4);
		selectionOverlay_->setGraphicsEffect(shadow);
	}

	// Root layout: vertical, 3 rows
	auto *selRoot = new QVBoxLayout(selectionOverlay_);
	selRoot->setContentsMargins(10, 8, 10, 8);
	selRoot->setSpacing(5);

	// ── Label style helpers ──────────────────────────────────────────────────
	const auto makeLbl = [&](const QString &text) -> QLabel * {
		auto *l = new QLabel(text, selectionOverlay_);
		l->setStyleSheet(QStringLiteral(
			"color: rgba(64,180,255,0.55); font-size: 9px; font-weight: 700;"));
		l->setFixedWidth(12);
		l->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
		return l;
	};

	// ── Row 1: X  Y ─────────────────────────────────────────────────────────
	auto *row1 = new QHBoxLayout();
	row1->setContentsMargins(0, 0, 0, 0);
	row1->setSpacing(4);

	row1->addWidget(makeLbl(QStringLiteral("X")));
	selXSpin_ = new QDoubleSpinBox(selectionOverlay_);
	selXSpin_->setRange(-100000.0, 100000.0);
	selXSpin_->setDecimals(4);
	selXSpin_->setSuffix(QStringLiteral(" %1").arg(statusUnitSuffix()));
	selXSpin_->setKeyboardTracking(false);
	selXSpin_->setButtonSymbols(QAbstractSpinBox::NoButtons);
	selXSpin_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	selXSpin_->setEnabled(false);
	row1->addWidget(selXSpin_);

	row1->addSpacing(6);
	row1->addWidget(makeLbl(QStringLiteral("Y")));
	selYSpin_ = new QDoubleSpinBox(selectionOverlay_);
	selYSpin_->setRange(-100000.0, 100000.0);
	selYSpin_->setDecimals(4);
	selYSpin_->setSuffix(QStringLiteral(" %1").arg(statusUnitSuffix()));
	selYSpin_->setKeyboardTracking(false);
	selYSpin_->setButtonSymbols(QAbstractSpinBox::NoButtons);
	selYSpin_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	selYSpin_->setEnabled(false);
	row1->addWidget(selYSpin_);

	selRoot->addLayout(row1);

	// ── Row 2: W  🔗  H ─────────────────────────────────────────────────────
	auto *row2 = new QHBoxLayout();
	row2->setContentsMargins(0, 0, 0, 0);
	row2->setSpacing(4);

	row2->addWidget(makeLbl(QStringLiteral("W")));
	selWidthSpin_->setParent(selectionOverlay_);
	selWidthSpin_->setDecimals(4);
	selWidthSpin_->setButtonSymbols(QAbstractSpinBox::NoButtons);
	selWidthSpin_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	row2->addWidget(selWidthSpin_);

	row2->addSpacing(6);
	row2->addWidget(makeLbl(QStringLiteral("H")));
	selHeightSpin_->setParent(selectionOverlay_);
	selHeightSpin_->setDecimals(4);
	selHeightSpin_->setButtonSymbols(QAbstractSpinBox::NoButtons);
	selHeightSpin_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	row2->addWidget(selHeightSpin_);

	selRoot->addLayout(row2);

	// ── Row 3: ∠  rotation  +  power toggle (right-aligned) ─────────────────
	auto *row3 = new QHBoxLayout();
	row3->setContentsMargins(0, 0, 0, 0);
	row3->setSpacing(4);

	row3->addWidget(makeLbl(QString::fromUtf8("\xe2\x88\xa0"))); // ∠

	selRotationSpin_ = new QDoubleSpinBox(selectionOverlay_);
	selRotationSpin_->setRange(-360.0, 360.0);
	selRotationSpin_->setDecimals(3);
	selRotationSpin_->setSingleStep(1.0);
	selRotationSpin_->setSuffix(QString::fromUtf8("\xc2\xb0")); // °
	selRotationSpin_->setValue(0.0);
	selRotationSpin_->setWrapping(true);
	selRotationSpin_->setKeyboardTracking(false);
	selRotationSpin_->setButtonSymbols(QAbstractSpinBox::NoButtons);
	selRotationSpin_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	selRotationSpin_->setEnabled(false);
	row3->addWidget(selRotationSpin_);

	row3->addStretch();

	// Lock-aspect toggle (row 3, right side, before output pill)
	lockAspectCheck_->setParent(selectionOverlay_);
	lockAspectCheck_->setText(QString::fromUtf8("\xf0\x9f\x94\x97")); // 🔗
	lockAspectCheck_->setToolTip("Lock aspect ratio (draw + resize)\nShift: temporary constraint");
	lockAspectCheck_->setStyleSheet(
		"QCheckBox { color: rgba(140,190,240,0.45); font-size: 13px; spacing: 0; }"
		"QCheckBox:hover { color: rgba(140,190,240,0.8); }"
		"QCheckBox::indicator { width: 0; height: 0; border: none; background: none; }"
		"QCheckBox[checked=\"true\"] { color: rgba(64,180,255,1.0); }"
	);
	lockAspectCheck_->setFixedWidth(20);
	row3->addWidget(lockAspectCheck_);

	// Output toggle pill (right side of row 3)
	compartmentOutputPill_ = new QLabel(QString::fromUtf8("\xe2\x8f\xbb"), selectionOverlay_); // ⏻
	compartmentOutputPill_->setAlignment(Qt::AlignCenter);
	compartmentOutputPill_->setFixedSize(18, 18);
	compartmentOutputPill_->setCursor(Qt::PointingHandCursor);
	compartmentOutputPill_->setToolTip("Toggle output for selection");
	compartmentOutputPill_->installEventFilter(this);
	compartmentOutputState_ = true;
	setCompartmentPillLit(compartmentOutputPill_, true);
	row3->addWidget(compartmentOutputPill_);

	selRoot->addLayout(row3);

	// ── Lock-aspect logic ────────────────────────────────────────────────────
	auto syncLockStyle = [this]() {
		lockAspectCheck_->setProperty("checked", lockAspectCheck_->isChecked());
		lockAspectCheck_->style()->unpolish(lockAspectCheck_);
		lockAspectCheck_->style()->polish(lockAspectCheck_);
	};
	connect(lockAspectCheck_, &QCheckBox::toggled, this, syncLockStyle);
	auto updateLockAspectTooltip = [this](bool enabled) {
		const QString status = enabled ? QStringLiteral("Status: On") : QStringLiteral("Status: Off");
		const QString tip = QStringLiteral("Lock aspect ratio (draw + resize)\nShift: temporary constraint\n%1").arg(status);
		if (lockAspectCheck_) lockAspectCheck_->setToolTip(tip);
		if (lockAspectRatioBtn_) lockAspectRatioBtn_->setToolTip(tip);
	};
	auto pulseLockAspect = [this]() {
		if (!lockAspectRatioBtn_) return;
		const QSize baseSize = lockAspectRatioBtn_->iconSize();
		auto *pulseUp = new QPropertyAnimation(lockAspectRatioBtn_, "iconSize", lockAspectRatioBtn_);
		pulseUp->setDuration(140);
		pulseUp->setStartValue(baseSize);
		pulseUp->setEndValue(QSize(baseSize.width() + 4, baseSize.height() + 4));
		pulseUp->setEasingCurve(QEasingCurve::OutCubic);
		auto *pulseDown = new QPropertyAnimation(lockAspectRatioBtn_, "iconSize", lockAspectRatioBtn_);
		pulseDown->setDuration(160);
		pulseDown->setStartValue(QSize(baseSize.width() + 4, baseSize.height() + 4));
		pulseDown->setEndValue(baseSize);
		pulseDown->setEasingCurve(QEasingCurve::InCubic);
		connect(pulseUp, &QPropertyAnimation::finished, pulseDown, [pulseDown]() {
			pulseDown->start(QAbstractAnimation::DeleteWhenStopped);
		});
		pulseUp->start(QAbstractAnimation::DeleteWhenStopped);
	};
	connect(lockAspectCheck_, &QCheckBox::toggled, this, [this, updateLockAspectTooltip, pulseLockAspect](bool enabled) {
		if (preview_) preview_->setDrawAspectLocked(enabled);
		QSettings s("AxisGlam", "AxisGlam");
		s.setValue("view/lockAspectEnabled", enabled);
		updateLockAspectTooltip(enabled);
		pulseLockAspect();
	});
	syncLockStyle();
	updateLockAspectTooltip(lockAspectCheck_->isChecked());

	if (lockAspectRatioBtn_) {
		connect(lockAspectRatioBtn_, &QToolButton::toggled, lockAspectCheck_, &QCheckBox::setChecked);
		connect(lockAspectCheck_, &QCheckBox::toggled, lockAspectRatioBtn_, &QToolButton::setChecked);
		lockAspectCheck_->setChecked(lockAspectRatioBtn_->isChecked());
	}
	if (preview_) preview_->setDrawAspectLocked(lockAspectCheck_->isChecked());

	// One shared OverlaySpinBoxStyle for all 5 overlay spinboxes.
	// setStyle() sets d->data.style directly — this takes priority over any
	// ancestor QStyleSheetStyle, so our custom drawComplexControl runs, not
	// QWindowsVistaStyle's UxTheme-based geometry that clips text.
	{
		QFont spinFont(QStringLiteral("Segoe UI"), -1);
		spinFont.setPixelSize(11);
		spinFont.setWeight(QFont::Medium);

		auto *spinStyle = new OverlaySpinBoxStyle(selectionOverlay_);

		// Palette: only text and selection colours needed.
		// Background/border are fully custom-painted by OverlaySpinBoxStyle.
		QPalette pal;
		pal.setColor(QPalette::Text,             QColor(200, 225, 255));
		pal.setColor(QPalette::WindowText,       QColor(200, 225, 255));
		pal.setColor(QPalette::Base,             QColor( 18,  24,  38)); // matches painted bg
		pal.setColor(QPalette::Highlight,        QColor( 32,  80, 140));
		pal.setColor(QPalette::HighlightedText,  QColor(235, 245, 255));
		pal.setColor(QPalette::Disabled, QPalette::Text,       QColor(100, 130, 165));
		pal.setColor(QPalette::Disabled, QPalette::WindowText, QColor(100, 130, 165));
		pal.setColor(QPalette::Disabled, QPalette::Base,       QColor( 14,  18,  28));

		for (QDoubleSpinBox *sp : {selXSpin_, selYSpin_, selWidthSpin_, selHeightSpin_, selRotationSpin_}) {
			sp->setStyle(spinStyle);
			sp->setFont(spinFont);
			sp->setPalette(pal);
			sp->setFixedHeight(28);
			// The internal QLineEdit child uses QApplication::style() by default,
			// which is QStyleSheetStyle with the global "QLineEdit { padding: 8px 12px }"
			// rule. That 8px vertical padding clips text in a 28px widget.
			// Explicitly set our custom style on it so SE_LineEditContents returns
			// the correct rect and no QStyleSheetStyle padding is applied.
			if (auto *le = sp->findChild<QLineEdit*>()) {
				le->setStyle(spinStyle);
				le->setPalette(pal);
			}
		}
	}

	installAdvanceOnEnter(selectionOverlay_);

	// Width fixed; positioned bottom-right above Process Job button via
	// setObjectPropertiesVisible() and resizeEvent().
	selectionOverlay_->setFixedWidth(260);
	selectionOverlay_->adjustSize();
	selectionOverlay_->setVisible(false);

	const int kOverlayWidth = 260;
	const auto rasterContainerStyle = QStringLiteral(
		"background: qlineargradient(x1:0, y1:0, x2:0, y2:1, "
		"stop:0 rgba(18,22,32,0.95), stop:0.5 rgba(12,16,24,0.93), "
		"stop:1 rgba(8,10,18,0.90)); "
		"border: 1px solid rgba(64,180,255,0.18); "
		"border-top: 1px solid rgba(100,200,255,0.25); border-radius: 12px;");
	const auto rasterSectionLabelStyle = QStringLiteral(
		"QLabel { color: rgba(64,180,255,0.85); font-size: 9px; font-weight: 700; "
		"letter-spacing: 1.5px; background: transparent; border: none; }");

	rasterOverridesOverlay_ = new QWidget(canvasContainer_);
	rasterOverridesOverlay_->setObjectName(QStringLiteral("RasterOverridesOverlay"));
	rasterOverridesOverlay_->setAttribute(Qt::WA_StyledBackground, true);
	rasterOverridesOverlay_->setStyleSheet("QWidget#RasterOverridesOverlay { background: transparent; }");
	rasterOverridesOverlay_->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Maximum);
	rasterOverridesOverlay_->setFixedWidth(kOverlayWidth);

	auto *rasterOverlayLayout = new QVBoxLayout(rasterOverridesOverlay_);
	rasterOverlayLayout->setContentsMargins(0, 0, 0, 0);
	rasterOverlayLayout->setSpacing(0);

	rasterOverridesBox_ = new QWidget(rasterOverridesOverlay_);
	rasterOverridesBox_->setAttribute(Qt::WA_StyledBackground, true);
	rasterOverridesBox_->setStyleSheet(rasterContainerStyle);
	rasterOverridesBox_->setVisible(false);
	rasterOverridesBox_->setFixedWidth(kOverlayWidth);
	{
		auto *shadow = new QGraphicsDropShadowEffect(rasterOverridesBox_);
		shadow->setBlurRadius(20);
		shadow->setColor(QColor(40, 150, 255, 120));
		shadow->setOffset(0, 6);
		rasterOverridesBox_->setGraphicsEffect(shadow);
	}

	auto *rasterBoxLayout = new QVBoxLayout(rasterOverridesBox_);
	rasterBoxLayout->setContentsMargins(8, 6, 8, 6);
	rasterBoxLayout->setSpacing(6);

	auto *rasterTitle = new QLabel("RASTER", rasterOverridesBox_);
	rasterTitle->setStyleSheet(rasterSectionLabelStyle);
	rasterBoxLayout->addWidget(rasterTitle);

	rasterOverridesPanel_ = new QWidget(rasterOverridesBox_);
	rasterOverridesPanel_->setVisible(true);
	rasterOverridesBox_->setVisible(false);

	auto *rasterLayout = new QVBoxLayout(rasterOverridesPanel_);

	rasterLayout->setContentsMargins(0, 0, 0, 0);

	rasterLayout->setSpacing(8);



	// === Basic Settings Form ===

	auto *rasterForm = new QFormLayout();

	rasterForm->setContentsMargins(0, 0, 0, 0);

	rasterForm->setSpacing(6);
	rasterForm->setLabelAlignment(Qt::AlignLeft);
	rasterForm->setFormAlignment(Qt::AlignLeft | Qt::AlignTop);



	// Crop controls

	imageCropCombo_ = new QComboBox(rasterOverridesPanel_);

	imageCropCombo_->addItem("No crop", 0);

	imageCropCombo_->addItem("Square (1:1)", 1);

	imageCropCombo_->addItem("4:3", 2);

	imageCropCombo_->addItem("3:2", 3);

	imageCropCombo_->addItem("16:9", 4);

	imageCropCombo_->addItem("Custom", 99);

	imageCropCombo_->setToolTip("Crop presets set the aspect. Use the Crop tool to adjust (handles + mouse wheel). ");

	applyCropButton_ = new QToolButton(rasterOverridesPanel_);

	applyCropButton_->setAutoRaise(true);

	applyCropButton_->setToolButtonStyle(Qt::ToolButtonTextOnly);

	applyCropButton_->setText("Apply");

	applyCropButton_->setToolTip("Bake the crop: shrink the image bounds and permanently crop pixels");

	applyCropButton_->setEnabled(false);

	auto *cropRow = new QWidget(rasterOverridesPanel_);

	auto *cropRowLayout = new QHBoxLayout(cropRow);

	cropRowLayout->setContentsMargins(0, 0, 0, 0);

	cropRowLayout->setSpacing(6);

	cropRowLayout->addWidget(imageCropCombo_, 1);

	cropRowLayout->addWidget(applyCropButton_, 0);

	rasterForm->addRow("Crop", cropRow);



	rasterModeCombo_ = new QComboBox(rasterOverridesPanel_);

	populateRasterModeCombo(rasterModeCombo_, true);

	rasterForm->addRow("Mode", rasterModeCombo_);



	// === Basic Image Adjustments with Sliders ===

	// Brightness row (slider + spinbox)

	auto *brightnessRow = new QWidget(rasterOverridesPanel_);

	auto *brightnessLayout = new QHBoxLayout(brightnessRow);

	brightnessLayout->setContentsMargins(0, 0, 0, 0);

	brightnessLayout->setSpacing(4);

	rasterBrightnessSlider_ = new QSlider(Qt::Horizontal, brightnessRow);

	rasterBrightnessSlider_->setRange(-100, 100);

	rasterBrightnessSlider_->setToolTip("Adjust overall brightness (-100 dark...0 normal...+100 bright)");

	rasterBrightnessSpin_ = new QSpinBox(brightnessRow);

	rasterBrightnessSpin_->setRange(-100, 100);

	rasterBrightnessSpin_->setFixedWidth(55);

	rasterBrightnessSpin_->setKeyboardTracking(false);

	brightnessLayout->addWidget(rasterBrightnessSlider_, 1);

	brightnessLayout->addWidget(rasterBrightnessSpin_, 0);

	rasterForm->addRow("Brightness", brightnessRow);



	// Contrast row (slider + spinbox)

	auto *contrastRow = new QWidget(rasterOverridesPanel_);

	auto *contrastLayout = new QHBoxLayout(contrastRow);

	contrastLayout->setContentsMargins(0, 0, 0, 0);

	contrastLayout->setSpacing(4);

	rasterContrastSlider_ = new QSlider(Qt::Horizontal, contrastRow);

	rasterContrastSlider_->setRange(-100, 100);

	rasterContrastSlider_->setToolTip("Adjust contrast (-100 flatten...0 normal...+100 increase)");

	rasterContrastSpin_ = new QSpinBox(contrastRow);

	rasterContrastSpin_->setRange(-100, 100);

	rasterContrastSpin_->setFixedWidth(55);

	rasterContrastSpin_->setKeyboardTracking(false);

	contrastLayout->addWidget(rasterContrastSlider_, 1);

	contrastLayout->addWidget(rasterContrastSpin_, 0);

	rasterForm->addRow("Contrast", contrastRow);



	// Sharpen row (slider + spinbox)

	auto *sharpenRow = new QWidget(rasterOverridesPanel_);

	auto *sharpenLayout = new QHBoxLayout(sharpenRow);

	sharpenLayout->setContentsMargins(0, 0, 0, 0);

	sharpenLayout->setSpacing(4);

	rasterSharpenSlider_ = new QSlider(Qt::Horizontal, sharpenRow);

	rasterSharpenSlider_->setRange(0, 100);

	rasterSharpenSlider_->setToolTip("Sharpen edges for crisper detail (0 = off, 100 = maximum)");

	rasterSharpenSpin_ = new QSpinBox(sharpenRow);

	rasterSharpenSpin_->setRange(0, 100);

	rasterSharpenSpin_->setFixedWidth(55);

	rasterSharpenSpin_->setKeyboardTracking(false);

	sharpenLayout->addWidget(rasterSharpenSlider_, 1);

	sharpenLayout->addWidget(rasterSharpenSpin_, 0);

	rasterForm->addRow("Sharpen", sharpenRow);



	rasterInvertCheck_ = new QCheckBox("Invert", rasterOverridesPanel_);

	rasterInvertCheck_->setToolTip("Invert colors: white becomes black and vice versa");

	rasterForm->addRow(QString(), rasterInvertCheck_);



	// Reset button

	rasterResetButton_ = new QPushButton("Reset All", rasterOverridesPanel_);

	rasterResetButton_->setToolTip("Reset all image adjustments to defaults");

	rasterResetButton_->setMaximumWidth(80);

	rasterForm->addRow(QString(), rasterResetButton_);



	rasterLayout->addLayout(rasterForm);



	// === Advanced Settings (Collapsible) ===

	rasterAdvancedGroup_ = new QGroupBox("Advanced Settings", rasterOverridesPanel_);

	rasterAdvancedGroup_->setCheckable(true);

	rasterAdvancedGroup_->setChecked(false);

	auto *advForm = new QFormLayout(rasterAdvancedGroup_);

	advForm->setContentsMargins(6, 6, 6, 6);

	advForm->setSpacing(4);



	rasterDpiPresetCombo_ = new QComboBox(rasterAdvancedGroup_);

	rasterDpiPresetCombo_->addItem("Preset: 127 DPI (0.20 mm/px)", 127);

	rasterDpiPresetCombo_->addItem("Preset: 254 DPI (0.10 mm/px)", 254);

	rasterDpiPresetCombo_->addItem("Preset: 508 DPI (0.05 mm/px)", 508);

	rasterDpiPresetCombo_->addItem("Preset: 1016 DPI (0.025 mm/px)", 1016);

	rasterDpiPresetCombo_->setToolTip("Quick presets for common scanning resolutions");

	advForm->addRow("DPI preset", rasterDpiPresetCombo_);



	rasterDpiSpin_ = new QSpinBox(rasterAdvancedGroup_);

	rasterDpiSpin_->setRange(50, 20000);

	rasterDpiSpin_->setSuffix(" DPI");

	rasterDpiSpin_->setKeyboardTracking(false);

	rasterDpiSpin_->setToolTip("Resolution: higher = finer detail but slower engraving");

	advForm->addRow("DPI", rasterDpiSpin_);



	rasterLevelsSpin_ = new QSpinBox(rasterAdvancedGroup_);

	rasterLevelsSpin_->setRange(2, 256);

	rasterLevelsSpin_->setKeyboardTracking(false);

	rasterLevelsSpin_->setToolTip("Number of brightness levels (2-256). Higher = smoother gradients");

	advForm->addRow("Power levels", rasterLevelsSpin_);



	rasterMinPowerSpin_ = new QSpinBox(rasterAdvancedGroup_);

	rasterMinPowerSpin_->setRange(0, 100000);

	rasterMinPowerSpin_->setKeyboardTracking(false);

	rasterMinPowerSpin_->setToolTip("Minimum laser power S value for non-white pixels");

	advForm->addRow("Min power (S)", rasterMinPowerSpin_);



	rasterThresholdEnabledCheck_ = new QCheckBox("Threshold (B/W)", rasterAdvancedGroup_);

	rasterThresholdEnabledCheck_->setToolTip("Convert image to pure black & white using threshold");

	advForm->addRow(QString(), rasterThresholdEnabledCheck_);



	auto *thrRow = new QWidget(rasterAdvancedGroup_);

	auto *thrLayout = new QHBoxLayout(thrRow);

	thrLayout->setContentsMargins(0, 0, 0, 0);

	thrLayout->setSpacing(6);

	rasterThresholdAutoCheck_ = new QCheckBox("Auto", thrRow);

	rasterThresholdAutoCheck_->setToolTip("Use Otsu automatic threshold detection");

	rasterThresholdSlider_ = new QSlider(Qt::Horizontal, thrRow);

	rasterThresholdSlider_->setRange(0, 255);

	rasterThresholdSlider_->setValue(128);

	rasterThresholdSlider_->setToolTip("Set threshold: pixels below = black, above = white (0-255)");

	rasterThresholdSpin_ = new QSpinBox(thrRow);

	rasterThresholdSpin_->setRange(0, 255);

	rasterThresholdSpin_->setValue(128);

	rasterThresholdSpin_->setFixedWidth(55);

	rasterThresholdSpin_->setKeyboardTracking(false);

	thrLayout->addWidget(rasterThresholdAutoCheck_);

	thrLayout->addWidget(rasterThresholdSlider_, 1);

	thrLayout->addWidget(rasterThresholdSpin_, 0);

	advForm->addRow("Value", thrRow);



	rasterToneEnabledCheck_ = new QCheckBox("Levels (black/white/gamma)", rasterAdvancedGroup_);

	rasterToneEnabledCheck_->setToolTip("Adjust tonal range and gamma curve for custom tone mapping");

	advForm->addRow(QString(), rasterToneEnabledCheck_);



	auto *toneBWRow = new QWidget(rasterAdvancedGroup_);

	auto *toneBWLayout = new QHBoxLayout(toneBWRow);

	toneBWLayout->setContentsMargins(0, 0, 0, 0);

	toneBWLayout->setSpacing(6);

	rasterToneBlackSpin_ = new QSpinBox(toneBWRow);

	rasterToneBlackSpin_->setRange(0, 255);

	rasterToneBlackSpin_->setKeyboardTracking(false);

	rasterToneBlackSpin_->setToolTip("Tone mapping: input level that becomes pure black");

	rasterToneWhiteSpin_ = new QSpinBox(toneBWRow);

	rasterToneWhiteSpin_->setRange(0, 255);

	rasterToneWhiteSpin_->setKeyboardTracking(false);

	rasterToneWhiteSpin_->setToolTip("Tone mapping: input level that becomes pure white");

	toneBWLayout->addWidget(new QLabel("Black", toneBWRow));

	toneBWLayout->addWidget(rasterToneBlackSpin_);

	toneBWLayout->addSpacing(6);

	toneBWLayout->addWidget(new QLabel("White", toneBWRow));

	toneBWLayout->addWidget(rasterToneWhiteSpin_);

	toneBWLayout->addStretch(1);

	advForm->addRow("Levels", toneBWRow);



	rasterToneGammaSpin_ = new QDoubleSpinBox(rasterAdvancedGroup_);

	rasterToneGammaSpin_->setDecimals(2);

	rasterToneGammaSpin_->setRange(0.10, 5.00);

	rasterToneGammaSpin_->setSingleStep(0.05);

	rasterToneGammaSpin_->setKeyboardTracking(false);

	rasterToneGammaSpin_->setToolTip("Gamma correction (0.1=dark, 1.0=linear, 5.0=bright)");

	advForm->addRow("Gamma", rasterToneGammaSpin_);



	rasterAutoLevelCheck_ = new QCheckBox("Auto-level", rasterAdvancedGroup_);

	rasterAutoLevelCheck_->setToolTip("Automatically stretch tonal range to full 0-255");

	advForm->addRow(QString(), rasterAutoLevelCheck_);



	rasterDespeckleSpin_ = new QSpinBox(rasterAdvancedGroup_);

	rasterDespeckleSpin_->setRange(0, 8);

	rasterDespeckleSpin_->setKeyboardTracking(false);

	rasterDespeckleSpin_->setToolTip("Remove small isolated spots (0=off, higher=more aggressive)");

	advForm->addRow("Despeckle", rasterDespeckleSpin_);



	rasterBidirCheck_ = new QCheckBox("Bidirectional scan", rasterAdvancedGroup_);

	rasterBidirCheck_->setToolTip("Alternate scan direction for faster engraving (may reduce quality)");

	advForm->addRow(QString(), rasterBidirCheck_);

	rasterScanStrategyCombo_ = new QComboBox(rasterAdvancedGroup_);
	rasterScanStrategyCombo_->addItem("Standard", 0);
	rasterScanStrategyCombo_->addItem("Skip Blanks", 1);
	rasterScanStrategyCombo_->addItem("Islands", 2);
	rasterScanStrategyCombo_->setCurrentIndex(1); // default SkipBlanks
	rasterScanStrategyCombo_->setToolTip("Controls how the laser traverses blank regions during raster engraving.\n"
		"Standard: continuous G1 S0 feed moves across blanks.\n"
		"Skip Blanks: G0 rapid over large blank gaps within scanlines.\n"
		"Islands: detect separate image regions and raster each independently.");
	advForm->addRow("Scan strategy:", rasterScanStrategyCombo_);

	rasterSkipBlankGapSpin_ = new QDoubleSpinBox(rasterAdvancedGroup_);
	rasterSkipBlankGapSpin_->setRange(0.1, 50.0);
	rasterSkipBlankGapSpin_->setSingleStep(0.5);
	rasterSkipBlankGapSpin_->setDecimals(1);
	rasterSkipBlankGapSpin_->setSuffix(" mm");
	rasterSkipBlankGapSpin_->setValue(5.0);
	rasterSkipBlankGapSpin_->setKeyboardTracking(false);
	rasterSkipBlankGapSpin_->setToolTip("Minimum blank gap (mm) before using a rapid move instead of a slow feed traverse.");
	advForm->addRow("Min gap:", rasterSkipBlankGapSpin_);

	rasterLayout->addWidget(rasterAdvancedGroup_);



	// === Image Tools panel (trace + split) ===

	auto *imageToolsGroup = new QGroupBox("Image Tools", rasterOverridesPanel_);

	auto *imageToolsLayout = new QVBoxLayout(imageToolsGroup);

	imageToolsLayout->setContentsMargins(8, 8, 8, 8);

	imageToolsLayout->setSpacing(6);



	// Trace Bitmap Button

	auto *traceRow = new QWidget(imageToolsGroup);

	auto *traceLayout = new QHBoxLayout(traceRow);

	traceLayout->setContentsMargins(0, 0, 0, 0);

	traceLayout->setSpacing(6);

	auto *traceBitmapButton = new QPushButton("Trace Bitmap", traceRow);

	traceBitmapButton->setToolTip("Vectorize the image using current crop + raster preprocess settings. Requires Raster Overrides to be enabled.");

	traceLayout->addWidget(traceBitmapButton);

	traceLayout->addStretch(1);

	imageToolsLayout->addWidget(traceRow);



	// Hue band + split controls (works independently of raster overrides)

	hueBandPanel_ = new QWidget(imageToolsGroup);

	auto *hueLayout = new QVBoxLayout(hueBandPanel_);

	hueLayout->setContentsMargins(0, 0, 0, 0);

	hueLayout->setSpacing(6);

	hueBandEnabledCheck_ = new QCheckBox("Hue band filter", hueBandPanel_);

	hueLayout->addWidget(hueBandEnabledCheck_);

	auto *hueForm = new QFormLayout();

	hueForm->setContentsMargins(0, 0, 0, 0);

	hueForm->setSpacing(6);

	auto mkHueRow = [&](const QString &label, QSlider *&slOut, QSpinBox *&spOut, int lo, int hi, const QString &suffix) {

		auto *row = new QWidget(hueBandPanel_);

		auto *rowLayout = new QHBoxLayout(row);

		rowLayout->setContentsMargins(0, 0, 0, 0);

		rowLayout->setSpacing(6);

		slOut = new QSlider(Qt::Horizontal, row);

		slOut->setRange(lo, hi);

		spOut = new QSpinBox(row);

		spOut->setRange(lo, hi);

		if (!suffix.isEmpty()) spOut->setSuffix(suffix);

		spOut->setKeyboardTracking(false);

		rowLayout->addWidget(slOut, 1);

		rowLayout->addWidget(spOut, 0);

		hueForm->addRow(label, row);

	};

	mkHueRow("Hue start", hueStartSlider_, hueStartSpin_, 0, 359, "°");

	mkHueRow("Hue end", hueEndSlider_, hueEndSpin_, 0, 359, "°");

	mkHueRow("Overlap", hueOverlapSlider_, hueOverlapSpin_, 0, 180, "°");

	mkHueRow("Neutral alpha", hueNeutralAlphaSlider_, hueNeutralAlphaSpin_, 0, 255, "");

	hueLayout->addLayout(hueForm);



	auto *splitRow = new QWidget(hueBandPanel_);

	auto *splitLayout = new QHBoxLayout(splitRow);

	splitLayout->setContentsMargins(0, 0, 0, 0);

	splitLayout->setSpacing(6);

	hueSplitLayersSpin_ = new QSpinBox(splitRow);

	hueSplitLayersSpin_->setRange(2, 64);

	hueSplitLayersSpin_->setValue(8);

	hueSplitLayersSpin_->setKeyboardTracking(false);

	hueSplitModeCombo_ = new QComboBox(splitRow);

	hueSplitModeCombo_->addItem("Clean bands", 0);

	hueSplitModeCombo_->addItem("Overlap bands", 1);

	hueSplitApplyButton_ = new QPushButton("Split into layers", splitRow);

	splitLayout->addWidget(new QLabel("Layers", splitRow));

	splitLayout->addWidget(hueSplitLayersSpin_);

	splitLayout->addWidget(hueSplitModeCombo_, 1);

	splitLayout->addWidget(hueSplitApplyButton_);

	hueLayout->addWidget(splitRow);

	imageToolsLayout->addWidget(hueBandPanel_);



	rasterLayout->addWidget(imageToolsGroup);

	rasterBoxLayout->addWidget(rasterOverridesPanel_);

	auto *rasterScroll = new QScrollArea(rasterOverridesOverlay_);
	rasterScroll->setWidgetResizable(true);
	rasterScroll->setFrameShape(QFrame::NoFrame);
	rasterScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	rasterScroll->setWidget(rasterOverridesBox_);
	rasterScroll->setFixedWidth(kOverlayWidth);
	rasterScroll->setMaximumHeight(kOverlayMaxHeight);
	rasterOverlayLayout->addWidget(rasterScroll);
	// Position as floating overlay - manually positioned in updateSelectionOverlayPosition()
	// Force the layout to calculate proper size
	rasterOverridesOverlay_->adjustSize();
	rasterOverridesOverlay_->setVisible(false);
	applyCompactValueInputs(rasterOverridesBox_);

	// =========================================================================
	// Text tool overlay — floating compartment for text input + settings
	// =========================================================================
	{
		const int kTextOverlayWidth = 280;
		textToolOverlay_ = new QWidget(canvasContainer_);
		textToolOverlay_->setObjectName(QStringLiteral("TextToolOverlay"));
		textToolOverlay_->setAttribute(Qt::WA_StyledBackground, true);
		textToolOverlay_->setFixedWidth(kTextOverlayWidth);
		textToolOverlay_->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
		textToolOverlay_->setStyleSheet(
			"QWidget#TextToolOverlay {"
			"  background: qlineargradient(x1:0, y1:0, x2:0.3, y2:1,"
			"    stop:0 rgba(18,22,32,0.96), stop:0.5 rgba(12,16,24,0.94),"
			"    stop:1 rgba(8,10,18,0.92));"
			"  border: 1px solid rgba(64,180,255,0.22);"
			"  border-top: 1px solid rgba(100,200,255,0.30);"
			"  border-radius: 12px;"
			"}"
			"QLabel { color: rgba(64,180,255,0.6); font-size: 9px; font-weight: 700; background: transparent; border: none; }"
			"QLineEdit, QDoubleSpinBox, QComboBox, QFontComboBox {"
			"  background: rgba(255,255,255,0.04); border: 1px solid rgba(64,180,255,0.12);"
			"  border-radius: 4px; color: rgba(220,230,240,0.9); padding: 2px 4px;"
			"  font-size: 11px; min-height: 20px;"
			"}"
			"QLineEdit:focus, QDoubleSpinBox:focus, QComboBox:focus, QFontComboBox:focus {"
			"  border: 1px solid rgba(64,180,255,0.45);"
			"}"
			"QCheckBox { color: rgba(180,200,220,0.8); font-size: 10px; spacing: 4px; background: transparent; border: none; }"
			"QCheckBox::indicator { width: 12px; height: 12px; }"
		);

		{
			auto *shadow = new QGraphicsDropShadowEffect(textToolOverlay_);
			shadow->setBlurRadius(24);
			shadow->setColor(QColor(40, 150, 255, 100));
			shadow->setOffset(0, 4);
			textToolOverlay_->setGraphicsEffect(shadow);
		}

		auto *root = new QVBoxLayout(textToolOverlay_);
		root->setContentsMargins(10, 8, 10, 8);
		root->setSpacing(5);

		// Title
		auto *titleLabel = new QLabel("TEXT", textToolOverlay_);
		titleLabel->setStyleSheet("color: rgba(64,180,255,0.85); font-size: 9px; font-weight: 700; letter-spacing: 1.5px;");
		root->addWidget(titleLabel);

		// Text input
		textToolEdit_ = new QLineEdit("Text", textToolOverlay_);
		textToolEdit_->setPlaceholderText("Enter text...");
		root->addWidget(textToolEdit_);

		// Font + size row
		auto *fontRow = new QHBoxLayout();
		fontRow->setContentsMargins(0, 0, 0, 0);
		fontRow->setSpacing(4);

		textToolFontBox_ = new QFontComboBox(textToolOverlay_);
		textToolFontBox_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
		fontRow->addWidget(textToolFontBox_);

		textToolSizeSpin_ = new QDoubleSpinBox(textToolOverlay_);
		textToolSizeSpin_->setRange(1.0, 1000.0);
		textToolSizeSpin_->setDecimals(1);
		textToolSizeSpin_->setValue(24.0);
		textToolSizeSpin_->setSuffix("pt");
		textToolSizeSpin_->setButtonSymbols(QAbstractSpinBox::NoButtons);
		textToolSizeSpin_->setFixedWidth(55);
		fontRow->addWidget(textToolSizeSpin_);
		root->addLayout(fontRow);

		// Bold, Italic, Align row
		auto *styleRow = new QHBoxLayout();
		styleRow->setContentsMargins(0, 0, 0, 0);
		styleRow->setSpacing(6);

		textToolBoldCheck_ = new QCheckBox("B", textToolOverlay_);
		textToolBoldCheck_->setStyleSheet(
			"QCheckBox { font-weight: 900; font-size: 11px; }"
			"QCheckBox::indicator { width: 0; height: 0; }"
		);
		textToolBoldCheck_->setCursor(Qt::PointingHandCursor);
		styleRow->addWidget(textToolBoldCheck_);

		textToolItalicCheck_ = new QCheckBox("I", textToolOverlay_);
		textToolItalicCheck_->setStyleSheet(
			"QCheckBox { font-style: italic; font-size: 11px; }"
			"QCheckBox::indicator { width: 0; height: 0; }"
		);
		textToolItalicCheck_->setCursor(Qt::PointingHandCursor);
		styleRow->addWidget(textToolItalicCheck_);

		styleRow->addStretch();

		textToolAlignCombo_ = new QComboBox(textToolOverlay_);
		textToolAlignCombo_->addItem("Left", int(laserapp::TextAlign::Left));
		textToolAlignCombo_->addItem("Center", int(laserapp::TextAlign::Center));
		textToolAlignCombo_->addItem("Right", int(laserapp::TextAlign::Right));
		textToolAlignCombo_->setFixedWidth(70);
		styleRow->addWidget(textToolAlignCombo_);
		root->addLayout(styleRow);

		// Spacing row
		auto *spacingRow = new QHBoxLayout();
		spacingRow->setContentsMargins(0, 0, 0, 0);
		spacingRow->setSpacing(4);

		auto *lsLabel = new QLabel("Spacing", textToolOverlay_);
		spacingRow->addWidget(lsLabel);
		textToolLetterSpacingSpin_ = new QDoubleSpinBox(textToolOverlay_);
		textToolLetterSpacingSpin_->setRange(-50.0, 200.0);
		textToolLetterSpacingSpin_->setDecimals(1);
		textToolLetterSpacingSpin_->setValue(0.0);
		textToolLetterSpacingSpin_->setButtonSymbols(QAbstractSpinBox::NoButtons);
		textToolLetterSpacingSpin_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
		spacingRow->addWidget(textToolLetterSpacingSpin_);

		auto *lhLabel = new QLabel("Line H", textToolOverlay_);
		spacingRow->addWidget(lhLabel);
		textToolLineHeightSpin_ = new QDoubleSpinBox(textToolOverlay_);
		textToolLineHeightSpin_->setRange(0.0, 2000.0);
		textToolLineHeightSpin_->setDecimals(1);
		textToolLineHeightSpin_->setValue(0.0);
		textToolLineHeightSpin_->setToolTip("0 = auto");
		textToolLineHeightSpin_->setButtonSymbols(QAbstractSpinBox::NoButtons);
		textToolLineHeightSpin_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
		spacingRow->addWidget(textToolLineHeightSpin_);
		root->addLayout(spacingRow);

		// Options row
		auto *optRow = new QHBoxLayout();
		optRow->setContentsMargins(0, 0, 0, 0);
		optRow->setSpacing(8);

		textToolVerticalCheck_ = new QCheckBox("Vertical", textToolOverlay_);
		optRow->addWidget(textToolVerticalCheck_);

		textToolWeldCheck_ = new QCheckBox("Weld", textToolOverlay_);
		optRow->addWidget(textToolWeldCheck_);

		optRow->addStretch();
		root->addLayout(optRow);

		textToolOverlay_->adjustSize();
		textToolOverlay_->setVisible(false);
	}

	// =========================================================================
	// Polygon tool overlay — floating compartment for polygon parameters
	// =========================================================================
	{
		const int kPolyOverlayWidth = 220;
		polygonToolOverlay_ = new QWidget(canvasContainer_);
		polygonToolOverlay_->setObjectName(QStringLiteral("PolygonToolOverlay"));
		polygonToolOverlay_->setAttribute(Qt::WA_StyledBackground, true);
		polygonToolOverlay_->setFixedWidth(kPolyOverlayWidth);
		polygonToolOverlay_->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
		polygonToolOverlay_->setStyleSheet(
			"QWidget#PolygonToolOverlay {"
			"  background: qlineargradient(x1:0, y1:0, x2:0.3, y2:1,"
			"    stop:0 rgba(18,22,32,0.96), stop:0.5 rgba(12,16,24,0.94),"
			"    stop:1 rgba(8,10,18,0.92));"
			"  border: 1px solid rgba(64,180,255,0.22);"
			"  border-top: 1px solid rgba(100,200,255,0.30);"
			"  border-radius: 12px;"
			"}"
			"QLabel { color: rgba(64,180,255,0.6); font-size: 9px; font-weight: 700; background: transparent; border: none; }"
			"QSpinBox, QDoubleSpinBox {"
			"  background: rgba(255,255,255,0.04); border: 1px solid rgba(64,180,255,0.12);"
			"  border-radius: 4px; color: rgba(220,230,240,0.9); padding: 2px 4px;"
			"  font-size: 11px; min-height: 20px;"
			"}"
			"QSpinBox:focus, QDoubleSpinBox:focus {"
			"  border: 1px solid rgba(64,180,255,0.45);"
			"}"
		);

		{
			auto *shadow = new QGraphicsDropShadowEffect(polygonToolOverlay_);
			shadow->setBlurRadius(24);
			shadow->setColor(QColor(40, 150, 255, 100));
			shadow->setOffset(0, 4);
			polygonToolOverlay_->setGraphicsEffect(shadow);
		}

		auto *polyRoot = new QVBoxLayout(polygonToolOverlay_);
		polyRoot->setContentsMargins(10, 8, 10, 8);
		polyRoot->setSpacing(5);

		auto *polyTitle = new QLabel("POLYGON", polygonToolOverlay_);
		polyTitle->setStyleSheet("color: rgba(64,180,255,0.85); font-size: 9px; font-weight: 700; letter-spacing: 1.5px;");
		polyRoot->addWidget(polyTitle);

		auto *polyForm = new QFormLayout();
		polyForm->setContentsMargins(0, 0, 0, 0);
		polyForm->setSpacing(4);
		polyForm->setLabelAlignment(Qt::AlignLeft);

		polygonSidesSpin_ = new QSpinBox(polygonToolOverlay_);
		polygonSidesSpin_->setRange(3, 200);
		polygonSidesSpin_->setValue(6);
		polygonSidesSpin_->setKeyboardTracking(false);
		polyForm->addRow(QStringLiteral("Sides"), polygonSidesSpin_);

		polygonRadiusSpin_ = new QDoubleSpinBox(polygonToolOverlay_);
		polygonRadiusSpin_->setDecimals(2);
		polygonRadiusSpin_->setRange(0.1, 20000.0);
		polygonRadiusSpin_->setSingleStep(1.0);
		polygonRadiusSpin_->setSuffix(QStringLiteral(" mm"));
		polygonRadiusSpin_->setValue(20.0);
		polygonRadiusSpin_->setKeyboardTracking(false);
		polyForm->addRow(QStringLiteral("Radius"), polygonRadiusSpin_);

		polygonRotationSpin_ = new QDoubleSpinBox(polygonToolOverlay_);
		polygonRotationSpin_->setDecimals(1);
		polygonRotationSpin_->setRange(-360.0, 360.0);
		polygonRotationSpin_->setSingleStep(5.0);
		polygonRotationSpin_->setSuffix(QString::fromUtf8("\xC2\xB0"));
		polygonRotationSpin_->setValue(0.0);
		polygonRotationSpin_->setKeyboardTracking(false);
		polyForm->addRow(QStringLiteral("Rotation"), polygonRotationSpin_);

		polyRoot->addLayout(polyForm);

		// Connect spins to live preview
		connect(polygonSidesSpin_, QOverload<int>::of(&QSpinBox::valueChanged),
			this, &MainWindow::updatePolygonLivePreview);
		connect(polygonRadiusSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
			this, &MainWindow::updatePolygonLivePreview);
		connect(polygonRotationSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
			this, &MainWindow::updatePolygonLivePreview);

		polygonToolOverlay_->adjustSize();
		polygonToolOverlay_->setVisible(false);
	}

	traceSelectedImageButton_ = new QPushButton("Image Tools…", container);

	traceSelectedImageButton_->setVisible(false);

	traceSelectedImageButton_->setToolTip("Trace or split the selected image");

	layout->addWidget(traceSelectedImageButton_);

	leftToolCompartmentStack_->addWidget(defaultCompartment_);



	auto *scroll = new QScrollArea(transformDock_);

	scroll->setWidgetResizable(true);

	scroll->setFrameShape(QFrame::NoFrame);

	scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

	scroll->setWidget(container);

	transformDock_->setWidget(scroll);

	// Hide before addDockWidget — same rationale as operationsDock_.
	transformDock_->hide();
	addDockWidget(Qt::RightDockWidgetArea, transformDock_);

	updateFlipPanelEnabled();

	updateTilePanelEnabled();

	if (togglePropertiesDockAction_) {

		QSignalBlocker b(togglePropertiesDockAction_);

		togglePropertiesDockAction_->setChecked(showPropertiesPanel_);

	}

	if (traceSelectedImageButton_) {

		connect(traceSelectedImageButton_, &QPushButton::clicked, this, [this] {

			QMenu menu;

			QAction *traceAct = menu.addAction("Trace Image…");

			QAction *alphaOutlineAct = menu.addAction("Alpha Outline");

			QAction *autoSplitAct = menu.addAction("Auto-split image (preview)…");

			QAction *hueSplitAct = menu.addAction("Split into hue layers");

			const bool hasImageSelection = (selectedImageShapeIndex() >= 0);

			traceAct->setEnabled(hasImageSelection);

			alphaOutlineAct->setEnabled(hasImageSelection);

			autoSplitAct->setEnabled(hasImageSelection);

			hueSplitAct->setEnabled(hasImageSelection);

			connect(traceAct, &QAction::triggered, this, [this] {

				traceSelectedImage();

			});

			connect(alphaOutlineAct, &QAction::triggered, this, [this] {

				traceSelectedImageAlphaOutline();

			});

			connect(autoSplitAct, &QAction::triggered, this, [this] {

				autoSplitSelectedImagePreview();

			});

			connect(hueSplitAct, &QAction::triggered, this, [this] {

				splitSelectedImageIntoHueLayers();

			});

			menu.exec(traceSelectedImageButton_->mapToGlobal(QPoint(0, traceSelectedImageButton_->height())));

		});

	}

	// Checkbox removed - raster overrides are auto-enabled when a mode is selected

	if (rasterModeCombo_) {

		connect(rasterModeCombo_, &QComboBox::activated, this, [this](int) {

			if (syncingRasterUi_) return;

			const int mode = rasterModeCombo_->currentData().toInt();

			if (mode < 0) {

				setRasterOverridesEnabledForSelectedImage(false);

				return;

			}

			setRasterOverridesEnabledForSelectedImage(true);

			setRasterOverrideFieldForSelectedImage("Raster Mode", [this, mode](laserapp::SvgShape &s) {

				s.rasterModeOverride = mode;

			});

			// Sync the raster bar mode combo
			if (rasterBarModeCombo_) {
				syncingRasterUi_ = true;
				const int idx = rasterBarModeCombo_->findData(mode);
				if (idx >= 0) rasterBarModeCombo_->setCurrentIndex(idx);
				syncingRasterUi_ = false;
			}

		});

	}

	// Sync brightness slider and spinbox

	if (rasterBrightnessSlider_ && rasterBrightnessSpin_) {

		connect(rasterBrightnessSlider_, &QSlider::valueChanged, this, [this](int val) {

			if (syncingRasterUi_) return;

			syncingRasterUi_ = true;

			rasterBrightnessSpin_->setValue(val);

			syncingRasterUi_ = false;

		});

		connect(rasterBrightnessSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int val) {

			if (syncingRasterUi_) return;

			syncingRasterUi_ = true;

			rasterBrightnessSlider_->setValue(val);

			syncingRasterUi_ = false;

		});

	}

	// Sync contrast slider and spinbox

	if (rasterContrastSlider_ && rasterContrastSpin_) {

		connect(rasterContrastSlider_, &QSlider::valueChanged, this, [this](int val) {

			if (syncingRasterUi_) return;

			syncingRasterUi_ = true;

			rasterContrastSpin_->setValue(val);

			syncingRasterUi_ = false;

		});

		connect(rasterContrastSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int val) {

			if (syncingRasterUi_) return;

			syncingRasterUi_ = true;

			rasterContrastSlider_->setValue(val);

			syncingRasterUi_ = false;

		});

	}

	// Sync sharpen slider and spinbox

	if (rasterSharpenSlider_ && rasterSharpenSpin_) {

		connect(rasterSharpenSlider_, &QSlider::valueChanged, this, [this](int val) {

			if (syncingRasterUi_) return;

			syncingRasterUi_ = true;

			rasterSharpenSpin_->setValue(val);

			syncingRasterUi_ = false;

		});

		connect(rasterSharpenSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int val) {

			if (syncingRasterUi_) return;

			syncingRasterUi_ = true;

			rasterSharpenSlider_->setValue(val);

			syncingRasterUi_ = false;

		});

	}

	if (imageCropCombo_) {

		connect(imageCropCombo_, &QComboBox::activated, this, [this](int) {

			if (syncingCropUi_) return;

			const int preset = imageCropCombo_->currentData().toInt();

			setImageCropPresetForSelectedImage(preset);

		});

	}

	if (applyCropButton_) {

		connect(applyCropButton_, &QToolButton::clicked, this, [this] {

			applyCropToSelectedImage();

		});

	}

	if (rasterDpiPresetCombo_ && rasterDpiSpin_) {

		connect(rasterDpiPresetCombo_, &QComboBox::activated, this, [this](int idx) {

			if (syncingRasterUi_) return;

			const int v = rasterDpiPresetCombo_->itemData(idx).toInt();

			if (v > 0) {

				syncingRasterUi_ = true;

				rasterDpiSpin_->setValue(v);

				syncingRasterUi_ = false;

				setRasterOverrideFieldForSelectedImage("Raster DPI", [this](laserapp::SvgShape &s) {

					s.rasterDpiOverride = rasterDpiSpin_->value();

				});

			}

		});

	}

	if (rasterDpiSpin_) {

		connect(rasterDpiSpin_, &QSpinBox::editingFinished, this, [this] {

			if (syncingRasterUi_) return;

			setRasterOverrideFieldForSelectedImage("Raster DPI", [this](laserapp::SvgShape &s) {

				s.rasterDpiOverride = rasterDpiSpin_->value();

			});

		});

	}

	if (rasterLevelsSpin_) {

		connect(rasterLevelsSpin_, &QSpinBox::editingFinished, this, [this] {

			if (syncingRasterUi_) return;

			setRasterOverrideFieldForSelectedImage("Raster Power Levels", [this](laserapp::SvgShape &s) {

				s.rasterPowerLevelsOverride = rasterLevelsSpin_->value();

			});

		});

	}

	if (rasterMinPowerSpin_) {

		connect(rasterMinPowerSpin_, &QSpinBox::editingFinished, this, [this] {

			if (syncingRasterUi_) return;

			setRasterOverrideFieldForSelectedImage("Raster Min Power", [this](laserapp::SvgShape &s) {

				s.rasterMinPowerSOverride = rasterMinPowerSpin_->value();

			});

		});

	}

	if (rasterInvertCheck_) {

		connectCheckStateChangedCompat(rasterInvertCheck_, this, [this](Qt::CheckState state) {

			if (syncingRasterUi_) return;

			if (state == Qt::PartiallyChecked) return;

			setRasterOverrideFieldForSelectedImage("Raster Invert", [this, state](laserapp::SvgShape &s) {

				s.rasterInvertOverride = (state == Qt::Checked);

			});

		});

	}

	if (rasterThresholdEnabledCheck_) {

		connectCheckStateChangedCompat(rasterThresholdEnabledCheck_, this, [this](Qt::CheckState state) {

			if (syncingRasterUi_) return;

			if (state == Qt::PartiallyChecked) return;

			setRasterOverrideFieldForSelectedImage("Raster Threshold Enabled", [state](laserapp::SvgShape &s) {

				s.rasterThresholdEnabled = (state == Qt::Checked);

			});

		});

	}

	if (rasterThresholdAutoCheck_) {

		connectCheckStateChangedCompat(rasterThresholdAutoCheck_, this, [this](Qt::CheckState state) {

			if (syncingRasterUi_) return;

			if (state == Qt::PartiallyChecked) return;

			setRasterOverrideFieldForSelectedImage("Raster Threshold Auto", [state](laserapp::SvgShape &s) {

				s.rasterThresholdAuto = (state == Qt::Checked);

			});

		});

	}

	// Sync threshold slider and spinbox

	if (rasterThresholdSlider_ && rasterThresholdSpin_) {

		connect(rasterThresholdSlider_, &QSlider::valueChanged, this, [this](int val) {

			if (syncingRasterUi_) return;

			syncingRasterUi_ = true;

			rasterThresholdSpin_->setValue(val);

			syncingRasterUi_ = false;

		});

		connect(rasterThresholdSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int val) {

			if (syncingRasterUi_) return;

			syncingRasterUi_ = true;

			rasterThresholdSlider_->setValue(val);

			syncingRasterUi_ = false;

		});

	}

	if (rasterThresholdSlider_) {

		connect(rasterThresholdSlider_, &QSlider::sliderReleased, this, [this] {

			if (syncingRasterUi_) return;

			setRasterOverrideFieldForSelectedImage("Raster Threshold", [this](laserapp::SvgShape &s) {

				s.rasterThresholdValue = std::clamp(rasterThresholdSlider_->value(), 0, 255);

			});

		});

	}

	if (rasterThresholdSpin_) {

		connect(rasterThresholdSpin_, &QSpinBox::editingFinished, this, [this] {

			if (syncingRasterUi_) return;

			setRasterOverrideFieldForSelectedImage("Raster Threshold", [this](laserapp::SvgShape &s) {

				s.rasterThresholdValue = std::clamp(rasterThresholdSpin_->value(), 0, 255);

			});

		});

	}

	if (rasterToneEnabledCheck_) {

		connectCheckStateChangedCompat(rasterToneEnabledCheck_, this, [this](Qt::CheckState state) {

			if (syncingRasterUi_) return;

			if (state == Qt::PartiallyChecked) return;

			setRasterOverrideFieldForSelectedImage("Raster Tone Enabled", [state](laserapp::SvgShape &s) {

				s.rasterToneEnabled = (state == Qt::Checked);

			});

		});

	}

	if (rasterToneBlackSpin_) {

		connect(rasterToneBlackSpin_, &QSpinBox::editingFinished, this, [this] {

			if (syncingRasterUi_) return;

			setRasterOverrideFieldForSelectedImage("Raster Tone Black", [this](laserapp::SvgShape &s) {

				s.rasterToneBlack = std::clamp(rasterToneBlackSpin_->value(), 0, 255);

				if (s.rasterToneWhite <= s.rasterToneBlack) {

					s.rasterToneWhite = std::clamp(s.rasterToneBlack + 1, 0, 255);

				}

			});

		});

	}

	if (rasterToneWhiteSpin_) {

		connect(rasterToneWhiteSpin_, &QSpinBox::editingFinished, this, [this] {

			if (syncingRasterUi_) return;

			setRasterOverrideFieldForSelectedImage("Raster Tone White", [this](laserapp::SvgShape &s) {

				s.rasterToneWhite = std::clamp(rasterToneWhiteSpin_->value(), 0, 255);

				if (s.rasterToneWhite <= s.rasterToneBlack) {

					s.rasterToneBlack = std::clamp(s.rasterToneWhite - 1, 0, 255);

				}

			});

		});

	}

	if (rasterToneGammaSpin_) {

		connect(rasterToneGammaSpin_, &QDoubleSpinBox::editingFinished, this, [this] {

			if (syncingRasterUi_) return;

			setRasterOverrideFieldForSelectedImage("Raster Tone Gamma", [this](laserapp::SvgShape &s) {

				const double g = std::clamp(rasterToneGammaSpin_->value(), 0.10, 5.00);

				s.rasterToneGamma100 = std::clamp(int(std::lround(g * 100.0)), 10, 500);

			});

		});

	}

	if (rasterAutoLevelCheck_) {

		connectCheckStateChangedCompat(rasterAutoLevelCheck_, this, [this](Qt::CheckState state) {

			if (syncingRasterUi_) return;

			if (state == Qt::PartiallyChecked) return;

			setRasterOverrideFieldForSelectedImage("Raster Auto-level", [this, state](laserapp::SvgShape &s) {

				s.rasterAutoLevelOverride = (state == Qt::Checked);

			});

		});

	}

	if (rasterContrastSpin_) {

		connect(rasterContrastSpin_, &QSpinBox::editingFinished, this, [this] {

			if (syncingRasterUi_) return;

			setRasterOverrideFieldForSelectedImage("Raster Contrast", [this](laserapp::SvgShape &s) {

				s.rasterContrastOverride = rasterContrastSpin_->value();

			});

		});

	}

	// Sync contrast slider <-> spinbox

	if (rasterContrastSlider_ && rasterContrastSpin_) {

		connect(rasterContrastSlider_, &QSlider::valueChanged, this, [this](int v) {

			if (syncingRasterUi_) return;

			rasterContrastSpin_->setValue(v);

		});

		connect(rasterContrastSlider_, &QSlider::sliderReleased, this, [this] {

			if (syncingRasterUi_) return;

			setRasterOverrideFieldForSelectedImage("Raster Contrast", [this](laserapp::SvgShape &s) {

				s.rasterContrastOverride = rasterContrastSlider_->value();

			});

		});

		connect(rasterContrastSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int v) {

			if (syncingRasterUi_) return;

			rasterContrastSlider_->setValue(v);

		});

	}

	if (rasterBrightnessSpin_) {

		connect(rasterBrightnessSpin_, &QSpinBox::editingFinished, this, [this] {

			if (syncingRasterUi_) return;

			setRasterOverrideFieldForSelectedImage("Raster Brightness", [this](laserapp::SvgShape &s) {

				s.rasterBrightnessOverride = rasterBrightnessSpin_->value();

			});

		});

	}

	// Sync brightness slider <-> spinbox

	if (rasterBrightnessSlider_ && rasterBrightnessSpin_) {

		connect(rasterBrightnessSlider_, &QSlider::valueChanged, this, [this](int v) {

			if (syncingRasterUi_) return;

			rasterBrightnessSpin_->setValue(v);

		});

		connect(rasterBrightnessSlider_, &QSlider::sliderReleased, this, [this] {

			if (syncingRasterUi_) return;

			setRasterOverrideFieldForSelectedImage("Raster Brightness", [this](laserapp::SvgShape &s) {

				s.rasterBrightnessOverride = rasterBrightnessSlider_->value();

			});

		});

		connect(rasterBrightnessSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int v) {

			if (syncingRasterUi_) return;

			rasterBrightnessSlider_->setValue(v);

		});

	}

	if (rasterSharpenSpin_) {

		connect(rasterSharpenSpin_, &QSpinBox::editingFinished, this, [this] {

			if (syncingRasterUi_) return;

			setRasterOverrideFieldForSelectedImage("Raster Sharpen", [this](laserapp::SvgShape &s) {

				s.rasterSharpenOverride = rasterSharpenSpin_->value();

			});

		});

	}

	// Sync sharpen slider <-> spinbox

	if (rasterSharpenSlider_ && rasterSharpenSpin_) {

		connect(rasterSharpenSlider_, &QSlider::valueChanged, this, [this](int v) {

			if (syncingRasterUi_) return;

			rasterSharpenSpin_->setValue(v);

		});

		connect(rasterSharpenSlider_, &QSlider::sliderReleased, this, [this] {

			if (syncingRasterUi_) return;

			setRasterOverrideFieldForSelectedImage("Raster Sharpen", [this](laserapp::SvgShape &s) {

				s.rasterSharpenOverride = rasterSharpenSlider_->value();

			});

		});

		connect(rasterSharpenSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int v) {

			if (syncingRasterUi_) return;

			rasterSharpenSlider_->setValue(v);

		});

	}

	if (rasterResetButton_) {

		connect(rasterResetButton_, &QPushButton::clicked, this, [this] {

			const int idx = selectedImageShapeIndex();

			if (idx < 0 || !structuredDoc_.has_value()) return;

			laserapp::SvgDocument before = *structuredDoc_;

			laserapp::SvgDocument after = *structuredDoc_;

			auto &s = after.shapes[idx];

			if (s.type != laserapp::SvgShapeType::Image) return;

			// Reset all raster settings to defaults

			s.rasterModeOverride = -1;

			s.rasterBrightnessOverride = 0;

			s.rasterContrastOverride = 0;

			s.rasterSharpenOverride = 0;

			s.rasterInvertOverride = false;

			s.rasterAutoLevelOverride = true;

			s.rasterDespeckleOverride = 0;

			s.rasterThresholdEnabled = false;

			s.rasterThresholdAuto = true;

			s.rasterThresholdValue = 128;

			s.rasterToneEnabled = false;

			s.rasterToneBlack = 0;

			s.rasterToneWhite = 255;

			s.rasterToneGamma100 = 100;

			s.rasterDpiOverride = 254;

			s.rasterPowerLevelsOverride = 256;

			s.rasterMinPowerSOverride = 0;

			s.rasterBidirectionalOverride = true;

			pendingReselectIndices_ = QVector<int>{idx};

			undoStack_.push(new ReplaceDocumentCommand(this, "Reset Image Settings", before, after));

			updateImageRasterOverrideUi(QVector<int>{idx});

			statusBar()->showMessage("Image settings reset to defaults", 2000);

		});

	}

	if (rasterAdvancedGroup_) {

		// Show/hide advanced options based on group box state

		connect(rasterAdvancedGroup_, &QGroupBox::toggled, this, [this](bool checked) {

			// When collapsed, the contents are hidden automatically by QGroupBox

			// We just need to update the UI layout

			if (rasterOverridesPanel_) {

				rasterOverridesPanel_->updateGeometry();

			}

		});

	}

	if (rasterDespeckleSpin_) {

		connect(rasterDespeckleSpin_, &QSpinBox::editingFinished, this, [this] {

			if (syncingRasterUi_) return;

			setRasterOverrideFieldForSelectedImage("Raster Despeckle", [this](laserapp::SvgShape &s) {

				s.rasterDespeckleOverride = rasterDespeckleSpin_->value();

			});

		});

	}

	if (rasterBidirCheck_) {

		connectCheckStateChangedCompat(rasterBidirCheck_, this, [this](Qt::CheckState state) {

			if (syncingRasterUi_) return;

			if (state == Qt::PartiallyChecked) return;

			setRasterOverrideFieldForSelectedImage("Raster Bidirectional", [this, state](laserapp::SvgShape &s) {

				s.rasterBidirectionalOverride = (state == Qt::Checked);

			});

		});

	}

	if (rasterScanStrategyCombo_) {
		connect(rasterScanStrategyCombo_, &QComboBox::activated, this, [this](int) {
			if (syncingRasterUi_) return;
			const int strategy = rasterScanStrategyCombo_->currentData().toInt();
			setRasterOverrideFieldForSelectedImage("Raster Scan Strategy", [strategy](laserapp::SvgShape &s) {
				s.rasterScanStrategyOverride = strategy;
			});
			// Show/hide gap spinner based on strategy
			if (rasterSkipBlankGapSpin_) {
				rasterSkipBlankGapSpin_->setVisible(strategy != 0);
			}
		});
	}

	if (rasterSkipBlankGapSpin_) {
		connect(rasterSkipBlankGapSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double val) {
			if (syncingRasterUi_) return;
			setRasterOverrideFieldForSelectedImage("Raster Skip Blank Gap", [val](laserapp::SvgShape &s) {
				s.rasterSkipBlankGapMmOverride = val;
			});
		});
	}

	QObject::connect(traceBitmapButton, &QPushButton::clicked, this, [this] {

		traceSelectedImageBitmapQuick();

	});



	if (hueBandEnabledCheck_) {

		connectCheckStateChangedCompat(hueBandEnabledCheck_, this, [this](Qt::CheckState state) {

			if (syncingHueUi_) return;

			if (state == Qt::PartiallyChecked) return;

			setHueBandEnabledForSelectedImage(state == Qt::Checked);

		});

	}

	auto linkHue = [&](QSlider *sl, QSpinBox *sp, const QString &label, std::function<void(laserapp::SvgShape &, int)> setter) {

		if (sl && sp) {

			connect(sl, &QSlider::valueChanged, this, [this, sp](int v) {

				if (syncingHueUi_) return;

				syncingHueUi_ = true;

				sp->setValue(v);

				syncingHueUi_ = false;

			});

			connect(sp, &QSpinBox::valueChanged, this, [this, sl](int v) {

				if (syncingHueUi_) return;

				syncingHueUi_ = true;

				sl->setValue(v);

				syncingHueUi_ = false;

			});

			connect(sp, &QSpinBox::editingFinished, this, [this, sp, label, setter] {

				if (syncingHueUi_) return;

				setHueBandFieldForSelectedImage(label, [sp, setter](laserapp::SvgShape &s) {

					setter(s, sp->value());

				});

			});

		}

	};

	linkHue(hueStartSlider_, hueStartSpin_, "Hue Start", [](laserapp::SvgShape &s, int v) { s.hueStartDeg = std::clamp(v, 0, 359); });

	linkHue(hueEndSlider_, hueEndSpin_, "Hue End", [](laserapp::SvgShape &s, int v) { s.hueEndDeg = std::clamp(v, 0, 359); });

	linkHue(hueOverlapSlider_, hueOverlapSpin_, "Hue Overlap", [](laserapp::SvgShape &s, int v) { s.hueOverlapDeg = std::clamp(v, 0, 180); });

	linkHue(hueNeutralAlphaSlider_, hueNeutralAlphaSpin_, "Hue Neutral Alpha", [](laserapp::SvgShape &s, int v) { s.hueNeutralAlpha = std::clamp(v, 0, 255); });



	if (hueSplitModeCombo_ && hueOverlapSlider_ && hueOverlapSpin_) {

		connect(hueSplitModeCombo_, &QComboBox::activated, this, [this](int) {

			if (!hueOverlapSlider_ || !hueOverlapSpin_) return;

			const bool overlap = (hueSplitModeCombo_->currentData().toInt() == 1);

			hueOverlapSlider_->setEnabled(overlap && (hueBandEnabledCheck_ ? hueBandEnabledCheck_->isChecked() : true));

			hueOverlapSpin_->setEnabled(overlap && (hueBandEnabledCheck_ ? hueBandEnabledCheck_->isChecked() : true));

		});

	}

	if (hueSplitApplyButton_) {

		connect(hueSplitApplyButton_, &QPushButton::clicked, this, [this] {

			splitSelectedImageIntoHueLayers();

		});

	}



	auto applySize = [this](bool editedWidth) {

		if (syncingTransformUi_) return;

		if (!structuredDoc_.has_value() || !preview_ || !preview_->isStructuredMode()) return;

		if (lastSelectionIndices_.isEmpty()) return;

		const double oldW = lastSelectionBounds_.width();

		const double oldH = lastSelectionBounds_.height();

		if (!(oldW > 1e-9 && oldH > 1e-9)) {

			statusBar()->showMessage("Selection has zero size; can't set dimensions.", 5000);

			return;

		}



		double newW = selWidthSpin_->value();

		double newH = selHeightSpin_->value();

		if (lockAspectCheck_ && lockAspectCheck_->isChecked()) {

			const double aspect = oldW / oldH;

			if (editedWidth) {

				newH = newW / aspect;

				syncingTransformUi_ = true;

				selHeightSpin_->setValue(newH);

				syncingTransformUi_ = false;

			} else {

				newW = newH * aspect;

				syncingTransformUi_ = true;

				selWidthSpin_->setValue(newW);

				syncingTransformUi_ = false;

			}

		}



		const double sx = newW / oldW;

		const double sy = newH / oldH;

		if (!(std::isfinite(sx) && std::isfinite(sy)) || (std::abs(sx - 1.0) < 1e-12 && std::abs(sy - 1.0) < 1e-12)) {

			return;

		}



		const QPointF c = lastSelectionBounds_.center();

		QTransform t;

		t.translate(c.x(), c.y());

		t.scale(sx, sy);

		t.translate(-c.x(), -c.y());

		commitSelectionTransform(lastSelectionIndices_, t, "Set Size");

	};



	connect(selWidthSpin_, &QDoubleSpinBox::editingFinished, this, [applySize] { applySize(true); });

	connect(selHeightSpin_, &QDoubleSpinBox::editingFinished, this, [applySize] { applySize(false); });

	// --- Position (X/Y) apply ---
	auto applyPosition = [this]() {
		if (syncingTransformUi_) return;
		if (!structuredDoc_.has_value() || !preview_ || !preview_->isStructuredMode()) return;
		if (lastSelectionIndices_.isEmpty()) return;
		if (!selXSpin_ || !selYSpin_) return;

		const double newX = selXSpin_->value();
		const double newY = selYSpin_->value();
		const double dx = newX - lastSelectionBounds_.x();
		const double dy = newY - lastSelectionBounds_.y();
		if (std::abs(dx) < 1e-6 && std::abs(dy) < 1e-6) return;

		QTransform t;
		t.translate(dx, dy);
		commitSelectionTransform(lastSelectionIndices_, t, "Set Position");
	};
	if (selXSpin_)
		connect(selXSpin_, &QDoubleSpinBox::editingFinished, this, applyPosition);
	if (selYSpin_)
		connect(selYSpin_, &QDoubleSpinBox::editingFinished, this, applyPosition);

	// --- Rotation angle apply ---
	auto applyRotation = [this]() {
		if (syncingTransformUi_) return;
		if (!structuredDoc_.has_value() || !preview_ || !preview_->isStructuredMode()) return;
		if (lastSelectionIndices_.isEmpty()) return;
		if (!selRotationSpin_) return;

		const double targetDeg = selRotationSpin_->value();

		// Use the tracked cumulative rotation angle (geometry is baked, transform is identity).
		double currentDeg = 0.0;
		if (lastSelectionIndices_.size() == 1) {
			const auto &doc = *structuredDoc_;
			const int idx = lastSelectionIndices_.first();
			if (idx >= 0 && idx < static_cast<int>(doc.shapes.size())) {
				currentDeg = doc.shapes[idx].rotationDeg;
			}
		}

		const double deltaDeg = targetDeg - currentDeg;
		if (std::abs(deltaDeg) < 1e-6) return;

		const QPointF c = lastSelectionBounds_.center();
		QTransform t;
		t.translate(c.x(), c.y());
		t.rotate(deltaDeg);
		t.translate(-c.x(), -c.y());

		commitSelectionTransform(lastSelectionIndices_, t, "Set Rotation");
	};

	connect(selRotationSpin_, &QDoubleSpinBox::editingFinished, this, applyRotation);

}
void MainWindow::updateImageRasterOverrideUi(const QVector<int> &indices) {

		const bool canEdit = structuredDoc_.has_value() && preview_ && preview_->isStructuredMode();

		bool show = false;

		int idx = -1;

		if (canEdit && indices.size() == 1 && structuredDoc_.has_value()) {

			idx = indices.first();

			if (idx >= 0 && idx < structuredDoc_->shapes.size()) {

				show = (structuredDoc_->shapes[idx].type == laserapp::SvgShapeType::Image);

			}

		}

		if (!show || idx < 0 || !structuredDoc_.has_value()) {
			if (rasterOverridesOverlay_) rasterOverridesOverlay_->setVisible(false);
			if (rasterOverridesBox_) rasterOverridesBox_->setVisible(false);

			if (rasterQuickModeCombo_) {

				rasterQuickModeCombo_->setCurrentIndex(rasterQuickModeCombo_->findData(-1));

				rasterQuickModeCombo_->setEnabled(false);

			}

			if (rasterQuickDpiSpin_) rasterQuickDpiSpin_->setEnabled(false);

			if (rasterQuickLevelsSpin_) rasterQuickLevelsSpin_->setEnabled(false);

			if (rasterQuickInvertCheck_) rasterQuickInvertCheck_->setEnabled(false);

			if (rasterQuickBidirCheck_) rasterQuickBidirCheck_->setEnabled(false);

			updateRasterSummaryStripFromUi();

			return;

		}

		const auto &s = structuredDoc_->shapes[idx];

		syncingRasterUi_ = true;

		// Checkbox removed - raster overrides are auto-enabled

		const bool en = s.rasterOverridesEnabled;

		if (rasterModeCombo_) {

			const int mi = en ? rasterModeCombo_->findData(s.rasterModeOverride)

				: rasterModeCombo_->findData(-1);

			rasterModeCombo_->setCurrentIndex(mi >= 0 ? mi : 0);

			rasterModeCombo_->setEnabled(true);

		}

		// Also sync the raster bar mode combo
		if (rasterBarModeCombo_) {
			const int bmi = en ? rasterBarModeCombo_->findData(s.rasterModeOverride)
				: rasterBarModeCombo_->findData(-1);
			rasterBarModeCombo_->setCurrentIndex(bmi >= 0 ? bmi : 0);
		}

		if (rasterDpiSpin_) {

			rasterDpiSpin_->setValue(std::max(1, s.rasterDpiOverride));

			rasterDpiSpin_->setEnabled(en);

		}

		if (rasterDpiPresetCombo_) {

			const int pi = rasterDpiPresetCombo_->findData(std::max(1, s.rasterDpiOverride));

			rasterDpiPresetCombo_->setCurrentIndex(pi);

			rasterDpiPresetCombo_->setEnabled(en);

		}

		if (rasterLevelsSpin_) {

			rasterLevelsSpin_->setValue(std::clamp(s.rasterPowerLevelsOverride, 2, 256));

			rasterLevelsSpin_->setEnabled(en);

		}

		if (rasterMinPowerSpin_) {

			rasterMinPowerSpin_->setValue(std::max(0, s.rasterMinPowerSOverride));

			rasterMinPowerSpin_->setEnabled(en);

		}

		if (rasterInvertCheck_) {

			rasterInvertCheck_->setChecked(s.rasterInvertOverride);

			rasterInvertCheck_->setEnabled(en);

		}

		if (rasterThresholdEnabledCheck_) {

			rasterThresholdEnabledCheck_->setChecked(s.rasterThresholdEnabled);

			rasterThresholdEnabledCheck_->setEnabled(en);

		}

		if (rasterThresholdAutoCheck_) {

			rasterThresholdAutoCheck_->setChecked(s.rasterThresholdAuto);

			rasterThresholdAutoCheck_->setEnabled(en && s.rasterThresholdEnabled);

		}

		if (rasterThresholdSlider_) {

			syncingRasterUi_ = true;

			rasterThresholdSlider_->setValue(std::clamp(s.rasterThresholdValue, 0, 255));

			rasterThresholdSlider_->setEnabled(en && s.rasterThresholdEnabled && !s.rasterThresholdAuto);

			syncingRasterUi_ = false;

		}

		if (rasterThresholdSpin_) {

			syncingRasterUi_ = true;

			rasterThresholdSpin_->setValue(std::clamp(s.rasterThresholdValue, 0, 255));

			rasterThresholdSpin_->setEnabled(en && s.rasterThresholdEnabled && !s.rasterThresholdAuto);

			syncingRasterUi_ = false;

		}

		if (rasterToneEnabledCheck_) {

			rasterToneEnabledCheck_->setChecked(s.rasterToneEnabled);

			rasterToneEnabledCheck_->setEnabled(en);

		}

		if (rasterToneBlackSpin_) {

			rasterToneBlackSpin_->setValue(std::clamp(s.rasterToneBlack, 0, 255));

			rasterToneBlackSpin_->setEnabled(en && s.rasterToneEnabled);

		}

		if (rasterToneWhiteSpin_) {

			rasterToneWhiteSpin_->setValue(std::clamp(s.rasterToneWhite, 0, 255));

			rasterToneWhiteSpin_->setEnabled(en && s.rasterToneEnabled);

		}

		if (rasterToneGammaSpin_) {

			rasterToneGammaSpin_->setValue(std::clamp(double(s.rasterToneGamma100) / 100.0, 0.10, 5.00));

			rasterToneGammaSpin_->setEnabled(en && s.rasterToneEnabled);

		}

		if (rasterAutoLevelCheck_) {

			rasterAutoLevelCheck_->setChecked(s.rasterAutoLevelOverride);

			rasterAutoLevelCheck_->setEnabled(en);

		}

		if (rasterContrastSpin_) {

			rasterContrastSpin_->setValue(std::clamp(s.rasterContrastOverride, -100, 100));

			rasterContrastSpin_->setEnabled(en);

		}

		if (rasterContrastSlider_) {

			rasterContrastSlider_->setValue(std::clamp(s.rasterContrastOverride, -100, 100));

			rasterContrastSlider_->setEnabled(en);

		}

		if (rasterBrightnessSpin_) {

			rasterBrightnessSpin_->setValue(std::clamp(s.rasterBrightnessOverride, -100, 100));

			rasterBrightnessSpin_->setEnabled(en);

		}

		if (rasterBrightnessSlider_) {

			rasterBrightnessSlider_->setValue(std::clamp(s.rasterBrightnessOverride, -100, 100));

			rasterBrightnessSlider_->setEnabled(en);

		}

		if (rasterSharpenSpin_) {

			rasterSharpenSpin_->setValue(std::clamp(s.rasterSharpenOverride, 0, 100));

			rasterSharpenSpin_->setEnabled(en);

		}

		if (rasterSharpenSlider_) {

			rasterSharpenSlider_->setValue(std::clamp(s.rasterSharpenOverride, 0, 100));

			rasterSharpenSlider_->setEnabled(en);

		}

		if (rasterDespeckleSpin_) {

			rasterDespeckleSpin_->setValue(std::clamp(s.rasterDespeckleOverride, 0, 8));

			rasterDespeckleSpin_->setEnabled(en);

		}

		if (rasterBidirCheck_) {

			rasterBidirCheck_->setChecked(s.rasterBidirectionalOverride);

			rasterBidirCheck_->setEnabled(en);

		}

		if (rasterScanStrategyCombo_) {
			const int si = rasterScanStrategyCombo_->findData(s.rasterScanStrategyOverride);
			rasterScanStrategyCombo_->setCurrentIndex(si >= 0 ? si : 1);
			rasterScanStrategyCombo_->setEnabled(en);
		}
		if (rasterSkipBlankGapSpin_) {
			rasterSkipBlankGapSpin_->setValue(s.rasterSkipBlankGapMmOverride);
			rasterSkipBlankGapSpin_->setEnabled(en);
			rasterSkipBlankGapSpin_->setVisible(s.rasterScanStrategyOverride != 0);
		}

		if (rasterQuickModeCombo_) {

			const int mi = en ? rasterQuickModeCombo_->findData(s.rasterModeOverride)

				: rasterQuickModeCombo_->findData(-1);

			rasterQuickModeCombo_->setCurrentIndex(mi >= 0 ? mi : 0);

			rasterQuickModeCombo_->setEnabled(true);

			updateRasterQuickModePanel(en ? s.rasterModeOverride : -1);

		}

		if (rasterQuickDpiSpin_) {

			rasterQuickDpiSpin_->setValue(std::max(1, s.rasterDpiOverride));

			rasterQuickDpiSpin_->setEnabled(en);

		}

		if (rasterQuickLevelsSpin_) {

			rasterQuickLevelsSpin_->setValue(std::clamp(s.rasterPowerLevelsOverride, 2, 256));

			rasterQuickLevelsSpin_->setEnabled(en);

		}

		if (rasterQuickInvertCheck_) {

			rasterQuickInvertCheck_->setChecked(s.rasterInvertOverride);

			rasterQuickInvertCheck_->setEnabled(en);

		}

		if (rasterQuickBidirCheck_) {

			rasterQuickBidirCheck_->setChecked(s.rasterBidirectionalOverride);

			rasterQuickBidirCheck_->setEnabled(en);

		}

		if (rasterQuickScanStrategyCombo_) {
			const int si = rasterQuickScanStrategyCombo_->findData(s.rasterScanStrategyOverride);
			rasterQuickScanStrategyCombo_->setCurrentIndex(si >= 0 ? si : 1);
			rasterQuickScanStrategyCombo_->setEnabled(en);
		}
		if (rasterQuickSkipBlankGapSpin_) {
			rasterQuickSkipBlankGapSpin_->setValue(s.rasterSkipBlankGapMmOverride);
			rasterQuickSkipBlankGapSpin_->setEnabled(en);
			rasterQuickSkipBlankGapSpin_->setVisible(s.rasterScanStrategyOverride != 0);
		}

		if (rasterQuickThresholdAutoCheck_) {

			rasterQuickThresholdAutoCheck_->setChecked(s.rasterThresholdAuto);

			rasterQuickThresholdAutoCheck_->setEnabled(en && s.rasterThresholdEnabled);

		}

		if (rasterQuickThresholdSlider_) {

			syncingRasterUi_ = true;

			rasterQuickThresholdSlider_->setValue(std::clamp(s.rasterThresholdValue, 0, 255));

			rasterQuickThresholdSlider_->setEnabled(en && s.rasterThresholdEnabled && !s.rasterThresholdAuto);

			syncingRasterUi_ = false;

		}

		if (rasterQuickThresholdSpin_) {

			syncingRasterUi_ = true;

			rasterQuickThresholdSpin_->setValue(std::clamp(s.rasterThresholdValue, 0, 255));

			rasterQuickThresholdSpin_->setEnabled(en && s.rasterThresholdEnabled && !s.rasterThresholdAuto);

			syncingRasterUi_ = false;

		}

		if (rasterQuickMinPowerSpin_) {

			rasterQuickMinPowerSpin_->setValue(std::max(0, s.rasterMinPowerSOverride));

			rasterQuickMinPowerSpin_->setEnabled(en);

		}

		if (rasterQuickHeightMapStepsSpin_) {

			rasterQuickHeightMapStepsSpin_->setValue(std::clamp(s.rasterHeightMapStepsOverride, 2, 64));

			rasterQuickHeightMapStepsSpin_->setEnabled(en);

		}

		// Crop UI (independent of raster overrides)

		syncingCropUi_ = true;

		if (imageCropCombo_) {

			int preset = 0;

			if (s.cropEnabled) {

				preset = (s.cropPreset != 0) ? s.cropPreset : 99;

			}

			const int ci = imageCropCombo_->findData(preset);

			imageCropCombo_->setCurrentIndex(ci >= 0 ? ci : 0);

			imageCropCombo_->setEnabled(true);

		}

		if (applyCropButton_) {

			const QRectF cr = s.cropRect01.normalized();

			const bool hasCrop = s.cropEnabled && (std::abs(cr.x()) > 1e-6 || std::abs(cr.y()) > 1e-6 || std::abs(cr.width() - 1.0) > 1e-6 || std::abs(cr.height() - 1.0) > 1e-6);

			applyCropButton_->setEnabled(hasCrop);

		}

		syncingCropUi_ = false;

		syncingRasterUi_ = false;

		// Update Raster status pill

		if (rasterToolsStatusLabel_) {

			const bool en = s.rasterOverridesEnabled && s.rasterModeOverride >= 0;

			if (en && rasterModeCombo_) {

				const int ci = rasterModeCombo_->findData(s.rasterModeOverride);

				const QString modeName = ci >= 0 ? rasterModeCombo_->itemText(ci).section('(', 0, 0).trimmed() : QStringLiteral("Active");

				rasterToolsStatusLabel_->setText(QStringLiteral("Raster: %1").arg(modeName));

				setChipActive(rasterToolsStatusLabel_, true);

			} else {

				rasterToolsStatusLabel_->setText(QStringLiteral("Raster: Off"));

				setChipActive(rasterToolsStatusLabel_, false);

			}

		}



		// Hue band UI

		syncingHueUi_ = true;

		if (hueBandEnabledCheck_) {

			hueBandEnabledCheck_->setChecked(s.hueBandEnabled);

		}

		const bool hen = s.hueBandEnabled;

		auto setHue = [&](QSlider *sl, QSpinBox *sp, int v, int lo, int hi) {

			if (sl) {

				QSignalBlocker b(sl);

				sl->setRange(lo, hi);

				sl->setValue(std::clamp(v, lo, hi));

				sl->setEnabled(hen);

			}

			if (sp) {

				QSignalBlocker b2(sp);

				sp->setRange(lo, hi);

				sp->setValue(std::clamp(v, lo, hi));

				sp->setEnabled(hen);

			}

		};

		setHue(hueStartSlider_, hueStartSpin_, s.hueStartDeg, 0, 359);

		setHue(hueEndSlider_, hueEndSpin_, s.hueEndDeg, 0, 359);

		setHue(hueOverlapSlider_, hueOverlapSpin_, s.hueOverlapDeg, 0, 180);

		setHue(hueNeutralAlphaSlider_, hueNeutralAlphaSpin_, s.hueNeutralAlpha, 0, 255);

		if (hueSplitLayersSpin_) {

			hueSplitLayersSpin_->setEnabled(true);

		}

		if (hueSplitModeCombo_) {

			hueSplitModeCombo_->setEnabled(true);

		}

		if (hueSplitApplyButton_) {

			hueSplitApplyButton_->setEnabled(true);

		}

		syncingHueUi_ = false;

		updateRasterSummaryStripFromUi();

	}

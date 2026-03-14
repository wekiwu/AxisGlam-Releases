// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

// UI creation and initialization functions for MainWindow
// Extracted from main.cpp to improve compilation performance

#include "mainwindow.h"
#include "svg_view.h"
#include "layer_toolbar_compartment.h"
#include "themed_overlay_widget.h"
#include "commands.h"

// Qt includes for UI creation
#include <QStatusBar>
#include <QLabel>
#include <QString>
#include <QFont>
#include <QFontMetrics>
#include <QWidget>
#include <QSizePolicy>
#include <QToolBar>
#include <QVBoxLayout>
#include <QGraphicsDropShadowEffect>
#include <QSettings>
#include <QScreen>
#include <QGuiApplication>
#include <QActionGroup>
#include <QTimer>
#include <QLineEdit>
#include <QFontComboBox>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QCheckBox>
#include <QComboBox>
#include <QPropertyAnimation>
#include <QParallelAnimationGroup>
#include <QAbstractAnimation>
#include <QGraphicsOpacityEffect>
#include <QEasingCurve>
#include <QVariant>
#include <QPointer>
#include <cmath>

namespace {

constexpr int kDefaultTransitionMs = 140;
constexpr int kEnhancedTransitionMs = 220;

bool enhancedTransitionsEnabled() {
	QSettings s("AxisGlam", "AxisGlam");
	return s.value("ui/enhancedTransitions", false).toBool();
}

void animatePanelVisibility(QWidget *widget,
							bool visible,
							const QPoint &targetPos,
							bool enhanced) {
	if (!widget) return;

	// Cancel any in-flight panel animation on this widget to avoid stale
	// finished callbacks hiding a panel that was re-opened.
	if (QObject *prevObj = widget->property("_panelAnimGroup").value<QObject *>()) {
		if (auto *prevAnim = qobject_cast<QAbstractAnimation *>(prevObj)) {
			if (prevAnim->state() != QAbstractAnimation::Stopped) {
				prevAnim->stop();
			}
		}
	}

	const int animToken = widget->property("_panelAnimToken").toInt() + 1;
	widget->setProperty("_panelAnimToken", animToken);

	if (!visible && !widget->isVisible()) {
		return;
	}

	if (!visible && !widget->graphicsEffect()) {
		widget->move(targetPos);
		widget->setVisible(false);
		return;
	}

	auto *effect = qobject_cast<QGraphicsOpacityEffect *>(widget->graphicsEffect());
	if (!effect) {
		effect = new QGraphicsOpacityEffect(widget);
		widget->setGraphicsEffect(effect);
	}

	if (visible && widget->isVisible() && widget->pos() == targetPos && effect->opacity() >= 0.99) {
		widget->raise();
		return;
	}

	if (visible) {
		widget->move(targetPos);
		widget->setVisible(true);
		widget->raise();
	}

	auto *group = new QParallelAnimationGroup(widget);
	auto *opacityAnim = new QPropertyAnimation(effect, "opacity", group);
	auto *posAnim = new QPropertyAnimation(widget, "pos", group);

	const int durationMs = enhanced ? kEnhancedTransitionMs : kDefaultTransitionMs;
	opacityAnim->setDuration(durationMs);
	posAnim->setDuration(durationMs);
	opacityAnim->setEasingCurve(QEasingCurve::InOutQuad);
	posAnim->setEasingCurve(enhanced ? QEasingCurve::OutBack : QEasingCurve::OutCubic);

	const QPoint defaultStartOffset(0, 14);
	const QPoint defaultEndOffset(0, 10);
	const QPoint enhancedStartOffset(20, -10);
	const QPoint enhancedEndOffset(18, 10);

	if (visible) {
		effect->setOpacity(0.0);
		opacityAnim->setStartValue(0.0);
		opacityAnim->setEndValue(1.0);
		const QPoint startPos = targetPos + (enhanced ? enhancedStartOffset : defaultStartOffset);
		if (enhanced) {
			posAnim->setKeyValueAt(0.0, startPos);
			posAnim->setKeyValueAt(0.55, targetPos + QPoint(-8, 6));
			posAnim->setEndValue(targetPos);
		} else {
			posAnim->setStartValue(startPos);
			posAnim->setEndValue(targetPos);
		}
	} else {
		effect->setOpacity(1.0);
		opacityAnim->setStartValue(1.0);
		opacityAnim->setEndValue(0.0);
		const QPoint endPos = targetPos + (enhanced ? enhancedEndOffset : defaultEndOffset);
		if (enhanced) {
			posAnim->setStartValue(targetPos);
			posAnim->setKeyValueAt(0.45, targetPos + QPoint(-10, -8));
			posAnim->setEndValue(endPos);
		} else {
			posAnim->setStartValue(targetPos);
			posAnim->setEndValue(endPos);
		}
	}

	widget->setProperty("_panelAnimGroup", QVariant::fromValue(static_cast<QObject *>(group)));

	QObject::connect(group, &QParallelAnimationGroup::finished, widget, [widget, effect, visible, targetPos, animToken]() {
		if (!widget || widget->property("_panelAnimToken").toInt() != animToken) {
			return;
		}
		if (!visible) {
			widget->setVisible(false);
			widget->move(targetPos);
			effect->setOpacity(1.0);
		}
		widget->setProperty("_panelAnimGroup", QVariant::fromValue(static_cast<QObject *>(nullptr)));
	});

	group->start(QAbstractAnimation::DeleteWhenStopped);
}

}

// ============================================================
// STATUS BAR CREATION
// ============================================================

void MainWindow::createStatusBar() {

	auto *sb = statusBar();
	const bool darkUi = palette().color(QPalette::Window).lightness() < 128;

	sb->setSizeGripEnabled(true);

	sb->setStyleSheet(darkUi
		? QStringLiteral("QStatusBar { background: rgba(28, 34, 44, 0.98); border-top: 1px solid rgba(150,170,196,0.28); }")
		: QStringLiteral("QStatusBar { background: rgba(224, 232, 242, 0.96); border-top: 1px solid rgba(36,120,185,0.18); }")
	);

#ifdef Q_OS_ANDROID
	const bool compactPills = true;
	const int chipFontSize = 9;
	const int chipPadH = 4;
	const int chipRadius = 8;
#else
	const bool compactPills = false;
	const int chipFontSize = 11;
	const int chipPadH = 8;
	const int chipRadius = 10;
#endif

	auto makeChip = [this, compactPills, chipFontSize, chipPadH, chipRadius](const QString &text, const QString &tooltip, int charSlots = 14) {

		auto *label = new QLabel(text, this);

		label->setToolTip(tooltip);

		label->setCursor(Qt::PointingHandCursor);

		label->setAlignment(Qt::AlignCenter);

		label->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);

		// Scale width from font metrics so it adapts to DPI / resolution

		QFont chipFont = label->font();
		chipFont.setPixelSize(chipFontSize);
		label->setFont(chipFont);

		const QFontMetrics fm(chipFont);

		const int charW = fm.averageCharWidth();

		const int preferredW = charSlots * charW + chipPadH * 2 + 4;

		label->setFixedWidth(preferredW);

		label->setFixedHeight(fm.height() + 6);

		const bool chipDark = label->palette().color(QPalette::Window).lightness() < 128;
		label->setStyleSheet(chipDark
			? QString("QLabel {"
			  " color: #e6edf3;"
			  " background-color: rgba(30, 100, 200, 180);"
			  " border: 1px solid rgba(80, 160, 255, 0.35);"
			  " border-radius: %1px; padding: 2px %2px; font-size: %3px;"
			  " }").arg(chipRadius).arg(chipPadH).arg(chipFontSize)
			: QString("QLabel {"
			  " color: #1a2b42;"
			  " background-color: rgba(30, 100, 200, 100);"
			  " border: 1px solid rgba(30, 100, 200, 0.30);"
			  " border-radius: %1px; padding: 2px %2px; font-size: %3px;"
			  " }").arg(chipRadius).arg(chipPadH).arg(chipFontSize));

		return label;

	};



#ifdef Q_OS_ANDROID
	// Android: only doc + zoom in status bar; other controls live in tool compartment
	docStatusLabel_ = makeChip("-- x --", "Workspace dimensions", 16);
	zoomStatusLabel_ = makeChip("100%", "Current zoom level", 8);
	cursorStatusLabel_ = new QLabel(this);  // hidden, for state tracking only
	cursorStatusLabel_->setVisible(false);
	selectionStatusLabel_ = new QLabel(this);
	selectionStatusLabel_->setVisible(false);
	modeStatusLabel_ = new QLabel(this);
	modeStatusLabel_->setVisible(false);
	// These labels are hidden on Android – UI driven by tool compartment icons
	snapStatusLabel_ = new QLabel(this);
	snapStatusLabel_->setVisible(false);
	gridStatusLabel_ = new QLabel(this);
	gridStatusLabel_->setVisible(false);
	canvasBackgroundStatusLabel_ = new QLabel(this);
	canvasBackgroundStatusLabel_->setVisible(false);
#else
	docStatusLabel_ = makeChip("-- x --", "Workspace dimensions", 20);
	docStatusLabel_->setMinimumWidth(120);
	zoomStatusLabel_ = makeChip("Zoom: -", "Current zoom level (click for presets)", 11);
	zoomStatusLabel_->setMinimumWidth(85);
	cursorStatusLabel_ = makeChip("Cursor: -", "Cursor position on canvas", 22);
	cursorStatusLabel_->setMinimumWidth(155);
	selectionStatusLabel_ = makeChip("Selection: -", "Selection count and bounds", 28);
	selectionStatusLabel_->setMinimumWidth(200);
	selectionStatusLabel_->setToolTip("Click to fit selection to view\nShows selected object count and bounds");
	modeStatusLabel_ = makeChip("Mode: Select", "Current active canvas tool", 12);
	modeStatusLabel_->setMinimumWidth(120);
	setChipActive(modeStatusLabel_, true, QColor(168, 85, 247));
	snapStatusLabel_ = makeChip("Snap: -", "Toggle snap to grid/objects", 9);
	snapStatusLabel_->setCursor(Qt::PointingHandCursor);
	snapStatusLabel_->setToolTip("Click to cycle snap modes:\nOff → Grid → Objects → Off");
	gridStatusLabel_ = makeChip("Grid: -", "Toggle grid visibility", 8);
	canvasBackgroundStatusLabel_ = makeChip("Light", "Toggle light/dark app theme (and canvas background)", 7);
	canvasBackgroundStatusLabel_->setMinimumWidth(70);
#endif

#ifdef Q_OS_ANDROID
	// Android: just doc + zoom, no scroll needed
	sb->addPermanentWidget(docStatusLabel_);
	sb->addPermanentWidget(zoomStatusLabel_);
#else
	sb->addWidget(canvasBackgroundStatusLabel_);

	sb->addWidget(new QWidget());  // Spacer



	sb->addPermanentWidget(docStatusLabel_);

	sb->addPermanentWidget(zoomStatusLabel_);
	sb->addPermanentWidget(modeStatusLabel_);
#endif

	// Cursor and selection info moved to selection overlay
	if (cursorStatusLabel_) {
		cursorStatusLabel_->setVisible(false);
		cursorStatusLabel_->setToolTip(QString());
		cursorStatusLabel_->setAttribute(Qt::WA_TransparentForMouseEvents, true);
	}
	if (selectionStatusLabel_) {
		selectionStatusLabel_->setVisible(false);
		selectionStatusLabel_->setToolTip(QString());
		selectionStatusLabel_->setAttribute(Qt::WA_TransparentForMouseEvents, true);
	}

#ifndef Q_OS_ANDROID
	sb->addPermanentWidget(snapStatusLabel_);

	sb->addPermanentWidget(gridStatusLabel_);
#endif


	// Machine status indicator

#ifdef Q_OS_ANDROID
	// Android: machine status pill visible in status bar
	machineStatusLabel_ = makeChip("No CNC", "Click to change active machine", 16);
	sb->addPermanentWidget(machineStatusLabel_);
	materialLibraryStatusLabel_ = new QLabel(this);
	materialLibraryStatusLabel_->setVisible(false);
	cameraStatusChip_ = new QLabel(this);
	cameraStatusChip_->setVisible(false);
#else
	// Machine status indicator
	machineStatusLabel_ = makeChip("Machine: --", "Click to change active machine", 16);
	machineStatusLabel_->setMinimumWidth(120);
	sb->addPermanentWidget(machineStatusLabel_);



	// Material library status pill

	materialLibraryStatusLabel_ = makeChip("Material: --", "Active material library", 16);

	setChipActive(materialLibraryStatusLabel_, false);

	sb->addPermanentWidget(materialLibraryStatusLabel_);



	// Raster tools status pill - REMOVED: now shown as tool compartment icon

	// rasterToolsStatusLabel_ = makeChip("Raster: Off", "Image rasterization status", 12);

	// setChipActive(rasterToolsStatusLabel_, false);

	// sb->addPermanentWidget(rasterToolsStatusLabel_);



	// Camera status pill

	cameraStatusChip_ = makeChip("Camera: --", "Camera overlay status", 12);

	setChipActive(cameraStatusChip_, false);

	sb->addPermanentWidget(cameraStatusChip_);
#endif



	if (machineStatusLabel_) machineStatusLabel_->installEventFilter(this);

	if (gridStatusLabel_) gridStatusLabel_->installEventFilter(this);

	if (snapStatusLabel_) snapStatusLabel_->installEventFilter(this);

	if (canvasBackgroundStatusLabel_) canvasBackgroundStatusLabel_->installEventFilter(this);

	if (docStatusLabel_) docStatusLabel_->installEventFilter(this);

	if (zoomStatusLabel_) zoomStatusLabel_->installEventFilter(this);

	if (cursorStatusLabel_) cursorStatusLabel_->installEventFilter(this);

	if (selectionStatusLabel_) selectionStatusLabel_->installEventFilter(this);

	if (materialLibraryStatusLabel_) materialLibraryStatusLabel_->installEventFilter(this);

	if (rasterToolsStatusLabel_) rasterToolsStatusLabel_->installEventFilter(this);

	if (cameraStatusChip_) cameraStatusChip_->installEventFilter(this);



	updateStatusStrip();

}

//============================================================
// LAYER PALETTE BAR CREATION
// ============================================================

void MainWindow::createLayerPaletteBar() {
	const bool darkUi = palette().color(QPalette::Window).lightness() < 128;

	if (layerPaletteBar_) {
		return;
	}

layerPaletteOverlay_ = new ThemedOverlayWidget(canvasContainer_);
	layerPaletteOverlay_->setObjectName(QStringLiteral("LayerPaletteOverlay"));
	layerPaletteOverlay_->setAttribute(Qt::WA_AcceptTouchEvents, true);
	layerPaletteOverlay_->setProperty("compartmentDragAll", true);
	layerPaletteOverlay_->setProperty("compartmentIgnoreDismiss", true);
	layerPaletteOverlay_->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Minimum);
	layerPaletteOverlay_->setThemes(
		{ QColor(18,22,32,242), QColor(12,16,24,237), QColor(8,10,18,230), 0.5,
		  QColor(64,180,255,46), QColor(100,200,255,64) },
		{ QColor(235,240,247,245), QColor(228,234,242,242), QColor(220,230,240,240), 0.5,
		  QColor(36,120,185,51), QColor(88,162,220,77) },
		12);
	layerPaletteOverlay_->setDarkTheme(darkUi);

	auto *overlayLayout = new QVBoxLayout(layerPaletteOverlay_);
	overlayLayout->setContentsMargins(2, 2, 2, 2);
	overlayLayout->setSpacing(0);

	layerPaletteBar_ = new QToolBar("Layers", layerPaletteOverlay_);
	layerPaletteBar_->setObjectName("LayersPaletteBar");
	layerPaletteBar_->setAttribute(Qt::WA_AcceptTouchEvents, true);
	layerPaletteBar_->setContextMenuPolicy(Qt::NoContextMenu);  // Disable any default context menus
	layerPaletteBar_->setMovable(false);
	layerPaletteBar_->setFloatable(false);
	layerPaletteBar_->setOrientation(Qt::Horizontal);
	layerPaletteBar_->setIconSize(QSize(18, 18));
	layerPaletteBar_->setToolButtonStyle(Qt::ToolButtonIconOnly);
	layerPaletteBar_->setStyleSheet(
		QStringLiteral("QToolBar { spacing: 2px; padding: 2px 2px; background: transparent; border: none; }"
		"QToolButton { padding: 2px; border-radius: 6px; min-width: 22px; min-height: 22px;"
		"  background: ") + (darkUi ? QStringLiteral("rgba(20, 28, 40, 0.65)") : QStringLiteral("rgba(220, 230, 240, 0.70)")) + QStringLiteral("; border: 1px solid transparent; }"
		"QToolButton:checked { background: rgba(64,180,255,0.18);"
		"  border: 1px solid rgba(64,180,255,0.5);"
		"  border-radius: 6px; }"
		"QToolButton:hover { background: rgba(64,180,255,0.08);"
		"  border: 1px solid rgba(64,180,255,0.25); }"
	));

	if (layerPaletteCompactMode_) {
		layerPaletteBar_->setIconSize(QSize(16, 16));
		layerPaletteBar_->setStyleSheet(
			QStringLiteral("QToolBar { spacing: 2px; padding: 2px 2px; background: transparent; border: none; }"
			"QToolButton { padding: 2px; border-radius: 5px; min-width: 18px; min-height: 18px;"
			"  background: ") + (darkUi ? QStringLiteral("rgba(20, 28, 40, 0.65)") : QStringLiteral("rgba(220, 230, 240, 0.70)")) + QStringLiteral("; border: 1px solid transparent; }"
			"QToolButton:checked { background: rgba(64,180,255,0.18);"
			"  border: 1px solid rgba(64,180,255,0.5);"
			"  border-radius: 5px; }"
			"QToolButton:hover { background: rgba(64,180,255,0.08);"
			"  border: 1px solid rgba(64,180,255,0.25); }"
		));
	}

	overlayLayout->addWidget(layerPaletteBar_);

	// Populate layer items first so sizing is correct
	layerPaletteGroup_ = new QActionGroup(this);
	layerPaletteGroup_->setExclusive(true);
	syncingLayerPaletteUi_ = false;
	rebuildLayerPaletteBarBase();
	syncLayerPaletteUiFromDoc();

	// Shadow for layers palette - theme-aware
	{
		const bool darkUi = palette().color(QPalette::Window).lightness() < 128;
		auto *shadow = new QGraphicsDropShadowEffect(layerPaletteOverlay_);
		shadow->setBlurRadius(20);
		shadow->setColor(darkUi ? QColor(20, 100, 200, 50) : QColor(80, 100, 120, 45));
		shadow->setOffset(-2, 3);
		layerPaletteOverlay_->setGraphicsEffect(shadow);
	}

	// Register with compartment manager for drag/position persistence
	if (compartmentManager_) {
#ifdef Q_OS_ANDROID
		QTimer::singleShot(1500, this, [this]() {
			if (!layerPaletteOverlay_ || !canvasContainer_) return;
			int parentW = canvasContainer_->width();
			int parentH = canvasContainer_->height();
			const QRect screenGeo = QGuiApplication::primaryScreen()
				? QGuiApplication::primaryScreen()->availableGeometry() : QRect(0, 0, 800, 600);
			if (parentW < 100) {
				parentW = screenGeo.width();
				parentH = screenGeo.height();
			}
			layerPaletteOverlay_->adjustSize();
			const int ph = layerPaletteOverlay_->height();
			int leftX = 12;
			if (leftToolCompartmentContainer_ && leftToolCompartmentContainer_->isVisible() &&
				leftToolCompartmentContainer_->parentWidget() == canvasContainer_) {
				leftX = qMax(leftX, leftToolCompartmentContainer_->geometry().right() + 10);
			}
			const int bottomY = std::max(10, parentH - ph - 72);
			layerPaletteOverlay_->move(leftX, bottomY);
			layerPaletteOverlay_->raise();
			layerPaletteOverlay_->show();
		});
#else
		compartmentManager_->registerCompartment("LayerPalette", layerPaletteOverlay_, 46);
		// One-time migration: clear old saved position so new bottom-left default applies.
		{
			QSettings s("AxisGlam", "AxisGlam");
			const QString migKey = QStringLiteral("ui/compartments/LayerPalette/migratedBottomLeft");
			if (!s.value(migKey, false).toBool()) {
				s.remove(QStringLiteral("ui/compartments/LayerPalette/x"));
				s.remove(QStringLiteral("ui/compartments/LayerPalette/y"));
				s.setValue(migKey, true);
			}
		}
		// Defer positioning so parent layout is complete
		QTimer::singleShot(500, this, [this]() {
			if (!canvasContainer_ || !layerPaletteOverlay_ || !compartmentManager_) return;
			int canvasW = canvasContainer_->width();
			int canvasH = canvasContainer_->height();
			if (canvasW < 100) {
				const auto screen = QGuiApplication::primaryScreen();
				canvasW = screen ? screen->availableGeometry().width() : 800;
				canvasH = screen ? screen->availableGeometry().height() : 600;
			}
			layerPaletteOverlay_->adjustSize();
			const int paletteH = std::max(layerPaletteOverlay_->sizeHint().height(), layerPaletteOverlay_->height());
			int leftX = 12;
			if (leftToolCompartmentContainer_ && leftToolCompartmentContainer_->isVisible() &&
				leftToolCompartmentContainer_->parentWidget() == canvasContainer_) {
				leftX = qMax(leftX, leftToolCompartmentContainer_->geometry().right() + 10);
			}
			const int bottomY = std::max(10, canvasH - paletteH - 12);
			compartmentManager_->setCompartmentDefaultPosition("LayerPalette", QPointF(leftX, bottomY));
			// Only reposition if user hasn't dragged it
			QSettings s("AxisGlam", "AxisGlam");
			if (!s.contains("ui/compartments/LayerPalette/x")) {
				layerPaletteOverlay_->move(leftX, bottomY);
			}
		});
#endif
	} else {
		// Fallback: defer positioning to bottom-left
		QTimer::singleShot(500, this, [this]() {
			if (!canvasContainer_ || !layerPaletteOverlay_) return;
			int canvasW = canvasContainer_->width();
			int canvasH = canvasContainer_->height();
			if (canvasW < 100) {
				const auto screen = QGuiApplication::primaryScreen();
				canvasW = screen ? screen->availableGeometry().width() : 800;
				canvasH = screen ? screen->availableGeometry().height() : 600;
			}
			layerPaletteOverlay_->adjustSize();
			const int paletteH = std::max(layerPaletteOverlay_->sizeHint().height(), layerPaletteOverlay_->height());
			int leftX = 12;
			if (leftToolCompartmentContainer_ && leftToolCompartmentContainer_->isVisible() &&
				leftToolCompartmentContainer_->parentWidget() == canvasContainer_) {
				leftX = qMax(leftX, leftToolCompartmentContainer_->geometry().right() + 10);
			}
			const int bottomY = std::max(10, canvasH - paletteH - 12);
			layerPaletteOverlay_->move(leftX, bottomY);
		});
	}

	layerPaletteOverlay_->show();
	layerPaletteOverlay_->raise();
#ifdef Q_OS_ANDROID
	// On Android: hide initially — the deferred timer will show() after positioning
	layerPaletteOverlay_->hide();
#endif

}

void MainWindow::updatePropertiesDockVisibility() {
	// Properties dock is now completely hidden - all controls moved to toolbar
	if (transformDock_) {
		transformDock_->setVisible(false);
	}
}

void MainWindow::setObjectPropertiesVisible(bool visible) {
	const bool enhancedTransitions = enhancedTransitionsEnabled();
	if (objectPropsHeaderRow_) objectPropsHeaderRow_->setVisible(visible);
	if (selectionOverlay_) {
		if (visible && canvasContainer_) {
			// Bottom-right corner, just above the Process Job button.
			// Process Job button: width ~160, height ~36, margin 28 from bottom of SvgView.
			// SvgView fills canvasContainer_ so we use canvasContainer_ dimensions.
			static constexpr int kOverlayWidth  = 260;
			static constexpr int kMarginRight   = 36;  // right edge clearance
			static constexpr int kMarginBottom  = 36 + 36 + 10; // button height + button margin + gap

			selectionOverlay_->setFixedWidth(kOverlayWidth);
			selectionOverlay_->adjustSize();
			const int overlayH = selectionOverlay_->sizeHint().height();

			const int x = canvasContainer_->width()  - kOverlayWidth - kMarginRight;
			const int y = canvasContainer_->height() - overlayH      - kMarginBottom;

			selectionOverlay_->move(std::max(8, x), std::max(8, y));
			selectionOverlay_->raise();

			// Reposition raster overrides overlay above selectionOverlay_ if visible
			if (rasterOverridesOverlay_ && rasterOverridesOverlay_->isVisible()) {
				rasterOverridesOverlay_->adjustSize();
				static constexpr int kGap = 6;
				const int rh = rasterOverridesOverlay_->height();
				const int ry = y - rh - kGap;
				rasterOverridesOverlay_->move(std::max(8, x), std::max(8, ry));
				rasterOverridesOverlay_->raise();
			}
		}
		animatePanelVisibility(selectionOverlay_, visible, selectionOverlay_->pos(), enhancedTransitions);
	}
	if (objectSizePanel_) objectSizePanel_->setVisible(visible);
	
	if (objectAdvancedToggle_) {
		objectAdvancedToggle_->setVisible(visible);
		if (!visible) objectAdvancedToggle_->setChecked(false);
	}
	
	if (objectAdvancedPanel_) {
		const bool adv = visible && objectAdvancedToggle_ && objectAdvancedToggle_->isChecked();
		objectAdvancedPanel_->setVisible(adv);
	}
}

void MainWindow::setLayerPropertiesVisible(bool visible) {
	qWarning() << "[LayerProps]" << (visible ? "SHOW" : "CLOSE") << "called";
	layerPropsVisible_ = visible;
	layerPropsCompartmentVisible_ = visible;
	const bool enhancedTransitions = enhancedTransitionsEnabled();

	if (layerPropsHeaderRow_) layerPropsHeaderRow_->setVisible(false);
	if (layerPropsBasicPanel_) layerPropsBasicPanel_->setVisible(false);
	
	if (layerPropsAdvancedToggle_) {
		layerPropsAdvancedToggle_->setVisible(false);
		layerPropsAdvancedToggle_->setChecked(false);
	}
	
	if (layerPropsAdvancedPanel_) {
		layerPropsAdvancedPanel_->setVisible(false);
	}

	// Show layer toolbar compartment instead of old toolbar (hidden)
	if (layerPropsToolbar_) {
		layerPropsToolbar_->setVisible(false);  // Hide old toolbar
	}
	
	if (layerToolbarCompartment_) {
		#ifdef Q_OS_ANDROID
		layerToolbarCompartment_->setCompartmentVisible(visible);
		if (!visible) {
			// Explicitly hide — Android sometimes needs belt-and-suspenders
			layerToolbarCompartment_->hide();
			layerToolbarCompartment_->lower();
		}
		qWarning() << "[LayerProps] setLayerPropertiesVisible(" << visible << ") widget->isVisible()=" << layerToolbarCompartment_->isVisible();
		#else
		if (visible) {
			if (compartmentManager_) {
				compartmentManager_->setCompartmentVisible("LayerToolbar", true);
			} else {
				layerToolbarCompartment_->setCompartmentVisible(true);
			}
		}
		#endif

		if (visible && canvasContainer_) {
			// Match the selection overlay margins: 36px from right, above the Process Job button.
			static constexpr int kMarginRight  = 36;
			static constexpr int kMarginBottom = 36 + 36 + 10;  // btn height + btn margin + gap
			// adjustSize() ensures we get the real layout height before the first show,
			// not the default 0 that a widget has before it has ever been displayed.
			layerToolbarCompartment_->adjustSize();
			const int w = qMax(40, layerToolbarCompartment_->width());
			const int h = qMax(40, layerToolbarCompartment_->height());
			// Stack above the layer palette if it's visible.
			const int paletteGap = (layerPaletteOverlay_ && layerPaletteOverlay_->isVisible())
				? layerPaletteOverlay_->height() + 8 : 0;
			int x = canvasContainer_->width() - w - kMarginRight;
			int y = canvasContainer_->height() - h - kMarginBottom - paletteGap;
			x = std::max(8, x);
			y = std::max(8, y);
			#ifndef Q_OS_ANDROID
			// Force position every time (ignore hasUserTransform so the panel
			// always appears somewhere visible, not at a stale saved position).
			if (compartmentManager_) {
				compartmentManager_->setCompartmentDefaultPosition("LayerToolbar", QPointF(x, y));
				compartmentManager_->setCompartmentVisible("LayerToolbar", true);
				compartmentManager_->setCompartmentPosition("LayerToolbar", QPointF(x, y), /*force=*/true);
			} else {
				layerToolbarCompartment_->move(x, y);
				layerToolbarCompartment_->setVisible(true);
			}
			layerToolbarCompartment_->raise();
			qWarning() << "[LayerProps] SHOW at" << x << y << "canvas=" << canvasContainer_->width() << "x" << canvasContainer_->height();
			#else
			layerToolbarCompartment_->move(x, y);
			layerToolbarCompartment_->raise();
			layerToolbarCompartment_->show();
			#endif
		} else if (!visible) {
			#ifndef Q_OS_ANDROID
			if (compartmentManager_) {
				compartmentManager_->setCompartmentVisible("LayerToolbar", false);
			} else {
				layerToolbarCompartment_->setVisible(false);
			}
			qWarning() << "[LayerProps] HIDE direct (no animation)";
			#endif
		}
	}

	setObjectPropertiesVisible(!visible);
	if (visible) {
		syncBasicLayerPanelFromDoc();
		syncLayerToolbarFromDoc();
	}
	updatePropertiesDockVisibility();
}



laserapp::LayerOperationType MainWindow::opTypeFromIndex(int index) const {

	switch (index) {
		case 1:
		case 2:
			return laserapp::LayerOperationType::Engrave;
		case 3:
			return laserapp::LayerOperationType::Tool;
		case 4:
			return laserapp::LayerOperationType::Label;
		default:
			return laserapp::LayerOperationType::Cut;
	}

}



laserapp::EngraveMode MainWindow::engraveModeFromIndex(int idx) const {

	return idx == 1 ? laserapp::EngraveMode::Line : laserapp::EngraveMode::Fill;

}



QString MainWindow::defaultSvgTemplate() {

	return QString::fromUtf8(

		"<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"400mm\" height=\"400mm\" viewBox=\"0 0 400 400\" data-laserapp-layers=\"Engrave|#ffffff|engrave;Cut|#ff0000|cut\">\n"

		"</svg>\n");

}



void MainWindow::applyCompactValueInputs(QWidget *root) {

	if (!root) return;

	auto updateSpinWidth = [](QAbstractSpinBox *spin) {

		if (!spin) return;

		spin->setMinimumWidth(spin->sizeHint().width());

		QSizePolicy policy = spin->sizePolicy();

		policy.setHorizontalPolicy(QSizePolicy::Maximum);

		spin->setSizePolicy(policy);

	};

	const auto spinBoxes = root->findChildren<QAbstractSpinBox *>();

	for (auto *spin : spinBoxes) {

		updateSpinWidth(spin);

		if (auto *intSpin = qobject_cast<QSpinBox *>(spin)) {

			QObject::connect(intSpin, QOverload<int>::of(&QSpinBox::valueChanged), spin, [intSpin, updateSpinWidth](int) {

				updateSpinWidth(intSpin);

			});

		} else if (auto *dblSpin = qobject_cast<QDoubleSpinBox *>(spin)) {

			QObject::connect(dblSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), spin, [dblSpin, updateSpinWidth](double) {

				updateSpinWidth(dblSpin);

			});

		}

	}

	const auto combos = root->findChildren<QComboBox *>();

	for (auto *combo : combos) {

		combo->setSizeAdjustPolicy(QComboBox::AdjustToContents);

		QSizePolicy policy = combo->sizePolicy();

		policy.setHorizontalPolicy(QSizePolicy::Maximum);

		combo->setSizePolicy(policy);

	}

	const auto edits = root->findChildren<QLineEdit *>();

	for (auto *edit : edits) {

		edit->setMinimumWidth(edit->sizeHint().width());

		QSizePolicy policy = edit->sizePolicy();

		policy.setHorizontalPolicy(QSizePolicy::Maximum);

		edit->setSizePolicy(policy);

		QObject::connect(edit, &QLineEdit::textChanged, edit, [edit](const QString &) {

			edit->setMinimumWidth(edit->sizeHint().width());

		});

	}

}



void MainWindow::splitToTranslateAndAffine(const QTransform &m, QPointF &outTranslate, QTransform &outAffine) {

	outTranslate = QPointF(m.dx(), m.dy());

	outAffine = m;

	outAffine.setMatrix(

		outAffine.m11(), outAffine.m12(), outAffine.m13(),

		outAffine.m21(), outAffine.m22(), outAffine.m23(),

		0.0, 0.0, outAffine.m33());

}



int MainWindow::selectedImageShapeIndex() const {

	if (!structuredDoc_.has_value() || !preview_ || !preview_->isStructuredMode()) {

		return -1;

	}

	const QVector<int> sel = preview_->selectedShapeIndices();

	if (sel.size() != 1) return -1;

	const int idx = sel.first();

	if (idx < 0 || idx >= structuredDoc_->shapes.size()) return -1;

	if (structuredDoc_->shapes[idx].type != laserapp::SvgShapeType::Image) return -1;

	return idx;

}



void MainWindow::addShape(laserapp::SvgShape shape) {
	if (!structuredDoc_.has_value()) return;
	auto &doc = *structuredDoc_;
	// Set shape's layer to the active layer
	shape.layerIndex = activeLayerIndex_;
	// Set stroke color to match the active layer's color
	if (activeLayerIndex_ >= 0 && activeLayerIndex_ < doc.layers.size()) {
		shape.style.stroke = doc.layers[activeLayerIndex_].color;
	}
	// Append shape to document
	doc.shapes.append(shape);
	// Regenerate SVG and update
	const QString svgText = laserapp::documentToSvg(doc);
	editor_->setPlainText(svgText);
	showStructuredDoc(doc);
	setDirty(true);
}

// ============================================================
// TEXT TOOL OVERLAY
// ============================================================

void MainWindow::showTextToolOverlay(const QPointF &scenePos) {
	if (!textToolOverlay_ || !canvasContainer_) return;

	textToolPlacementPos_ = scenePos;
	textToolActive_ = true;

	// Position at bottom-center of canvas
	textToolOverlay_->adjustSize();
	const int margin = 10;
	const int processButtonWidth = 160;
	const int overlayWidth = textToolOverlay_->width();
	const int overlayHeight = textToolOverlay_->height();
	const int x = (canvasContainer_->width() - overlayWidth - processButtonWidth) / 2;
	const int y = canvasContainer_->height() - overlayHeight - margin;
	textToolOverlay_->move(x, y);
	textToolOverlay_->setVisible(true);
	textToolOverlay_->raise();

	// Focus text input and select all
	if (textToolEdit_) {
		textToolEdit_->setFocus();
		textToolEdit_->selectAll();
	}

	updateTextLivePreview();
}

void MainWindow::hideTextToolOverlay() {
	textToolActive_ = false;
	if (textToolOverlay_) textToolOverlay_->setVisible(false);
	if (preview_) preview_->clearTextPreview();
}

void MainWindow::updateTextLivePreview() {
	if (!textToolActive_ || !preview_ || !textToolEdit_) return;

	const QString text = textToolEdit_->text();
	if (text.trimmed().isEmpty()) {
		preview_->clearTextPreview();
		return;
	}

	// Build a temporary shape to get the outline path
	laserapp::SvgShape shape;
	shape.type = laserapp::SvgShapeType::Text;
	shape.p1 = QPointF(0, 0); // origin — we'll translate in setTextPreviewPath
	shape.text = text;
	shape.fontSize = textToolSizeSpin_ ? textToolSizeSpin_->value() : 24.0;
	shape.fontFamily = textToolFontBox_ ? textToolFontBox_->currentFont().family() : QString();
	shape.fontBold = textToolBoldCheck_ ? textToolBoldCheck_->isChecked() : false;
	shape.fontItalic = textToolItalicCheck_ ? textToolItalicCheck_->isChecked() : false;
	shape.letterSpacing = textToolLetterSpacingSpin_ ? textToolLetterSpacingSpin_->value() : 0.0;
	shape.lineHeight = textToolLineHeightSpin_ ? textToolLineHeightSpin_->value() : 0.0;
	shape.textVertical = textToolVerticalCheck_ ? textToolVerticalCheck_->isChecked() : false;
	shape.textWeldEnabled = textToolWeldCheck_ ? textToolWeldCheck_->isChecked() : false;

	QPainterPath outlinePath = textShapeToOutlineLocalPath(shape);
	preview_->setTextPreviewPath(outlinePath, textToolPlacementPos_);
}

void MainWindow::commitTextFromOverlay() {
	if (!textToolActive_ || !textToolEdit_) return;

	const QString text = textToolEdit_->text();
	if (text.trimmed().isEmpty()) {
		hideTextToolOverlay();
		return;
	}

	// Save state to SvgView's last* fields for consistency
	if (preview_) {
		preview_->lastText_ = text;
		preview_->lastTextSize_ = textToolSizeSpin_ ? textToolSizeSpin_->value() : 24.0;
		preview_->lastTextFamily_ = textToolFontBox_ ? textToolFontBox_->currentFont().family() : QString();
		preview_->lastTextBold_ = textToolBoldCheck_ ? textToolBoldCheck_->isChecked() : false;
		preview_->lastTextItalic_ = textToolItalicCheck_ ? textToolItalicCheck_->isChecked() : false;
		preview_->lastTextAlign_ = laserapp::TextAlign(textToolAlignCombo_ ? textToolAlignCombo_->currentData().toInt() : 0);
		preview_->lastTextLetterSpacing_ = textToolLetterSpacingSpin_ ? textToolLetterSpacingSpin_->value() : 0.0;
		preview_->lastTextLineHeight_ = textToolLineHeightSpin_ ? textToolLineHeightSpin_->value() : 0.0;
		preview_->lastTextVertical_ = textToolVerticalCheck_ ? textToolVerticalCheck_->isChecked() : false;
		preview_->lastTextWeld_ = textToolWeldCheck_ ? textToolWeldCheck_->isChecked() : false;
	}

	laserapp::SvgShape shape;
	shape.type = laserapp::SvgShapeType::Text;
	shape.p1 = textToolPlacementPos_;
	shape.text = text;
	shape.fontSize = textToolSizeSpin_ ? textToolSizeSpin_->value() : 24.0;
	shape.fontFamily = textToolFontBox_ ? textToolFontBox_->currentFont().family() : QString();
	shape.fontBold = textToolBoldCheck_ ? textToolBoldCheck_->isChecked() : false;
	shape.fontItalic = textToolItalicCheck_ ? textToolItalicCheck_->isChecked() : false;
	shape.textAlign = laserapp::TextAlign(textToolAlignCombo_ ? textToolAlignCombo_->currentData().toInt() : 0);
	shape.letterSpacing = textToolLetterSpacingSpin_ ? textToolLetterSpacingSpin_->value() : 0.0;
	shape.lineHeight = textToolLineHeightSpin_ ? textToolLineHeightSpin_->value() : 0.0;
	shape.textVertical = textToolVerticalCheck_ ? textToolVerticalCheck_->isChecked() : false;
	shape.textWeldEnabled = textToolWeldCheck_ ? textToolWeldCheck_->isChecked() : false;
	shape.translate = QPointF(0, 0);
	shape.transform = QTransform();

	// Clear preview before adding shape
	if (preview_) preview_->clearTextPreview();
	textToolActive_ = false;

	addShape(shape);

	// Keep overlay visible for rapid placement — user clicks again to place more text
	// Reset text input for next placement
	textToolActive_ = false;
	if (textToolOverlay_) textToolOverlay_->setVisible(false);
}

// ============================================================
// POLYGON TOOL OVERLAY
// ============================================================

void MainWindow::showPolygonOverlay() {
	if (!polygonToolOverlay_ || !canvasContainer_) return;

	// Load last settings from QSettings
	QSettings s(QStringLiteral("AxisGlam"), QStringLiteral("AxisGlam"));
	const int sides = std::clamp(s.value(QStringLiteral("Generators/Polygon/sides"), 6).toInt(), 3, 200);
	const double radius = std::clamp(s.value(QStringLiteral("Generators/Polygon/radius"), 20.0).toDouble(), 0.1, 20000.0);
	const double rotation = std::clamp(s.value(QStringLiteral("Generators/Polygon/rotation"), 0.0).toDouble(), -360.0, 360.0);

	if (polygonSidesSpin_) polygonSidesSpin_->setValue(sides);
	if (polygonRadiusSpin_) polygonRadiusSpin_->setValue(radius);
	if (polygonRotationSpin_) polygonRotationSpin_->setValue(rotation);

	polygonToolActive_ = true;

	// Position at bottom-center of canvas
	polygonToolOverlay_->adjustSize();
	const int margin = 10;
	const int processButtonWidth = 160;
	const int overlayWidth = polygonToolOverlay_->width();
	const int overlayHeight = polygonToolOverlay_->height();
	const int x = (canvasContainer_->width() - overlayWidth - processButtonWidth) / 2;
	const int y = canvasContainer_->height() - overlayHeight - margin;
	polygonToolOverlay_->move(x, y);
	polygonToolOverlay_->setVisible(true);
	polygonToolOverlay_->raise();

	if (polygonSidesSpin_) {
		polygonSidesSpin_->setFocus();
		polygonSidesSpin_->selectAll();
	}

	updatePolygonLivePreview();
}

void MainWindow::hidePolygonOverlay() {
	polygonToolActive_ = false;
	if (polygonToolOverlay_) polygonToolOverlay_->setVisible(false);
	if (preview_) preview_->clearExternalPreview(this, QStringLiteral("polygon-preview"));
}

void MainWindow::updatePolygonLivePreview() {
	if (!polygonToolActive_ || !preview_) return;

	const int sides = polygonSidesSpin_ ? polygonSidesSpin_->value() : 6;
	const double radius = polygonRadiusSpin_ ? polygonRadiusSpin_->value() : 20.0;
	const double rotDeg = polygonRotationSpin_ ? polygonRotationSpin_->value() : 0.0;

	if (sides < 3 || radius <= 0.0) {
		preview_->clearExternalPreview(this, QStringLiteral("polygon-preview"));
		return;
	}

	const QPointF center = workAreaRect().center();
	const double rotRad = rotDeg * M_PI / 180.0;
	const double step = 2.0 * M_PI / double(sides);

	QPainterPath path;
	for (int i = 0; i <= sides; ++i) {
		const double angle = rotRad + double(i % sides) * step;
		const QPointF pt(center.x() + radius * std::cos(angle),
		                 center.y() + radius * std::sin(angle));
		if (i == 0)
			path.moveTo(pt);
		else
			path.lineTo(pt);
	}
	path.closeSubpath();

	preview_->setExternalPreview(this, QStringLiteral("polygon-preview"),
		QVector<QPainterPath>{path}, QVector<QColor>{QColor(64, 180, 255)}, false);
}

void MainWindow::commitPolygonFromOverlay() {
	if (!polygonToolActive_ || !structuredDoc_.has_value() || !preview_ || !preview_->isStructuredMode()) return;

	const int sides = polygonSidesSpin_ ? polygonSidesSpin_->value() : 6;
	const double radius = polygonRadiusSpin_ ? polygonRadiusSpin_->value() : 20.0;
	const double rotDeg = polygonRotationSpin_ ? polygonRotationSpin_->value() : 0.0;

	if (sides < 3 || radius <= 0.0) return;

	// Save settings
	QSettings s(QStringLiteral("AxisGlam"), QStringLiteral("AxisGlam"));
	s.setValue(QStringLiteral("Generators/Polygon/sides"), sides);
	s.setValue(QStringLiteral("Generators/Polygon/radius"), radius);
	s.setValue(QStringLiteral("Generators/Polygon/rotation"), rotDeg);

	// Compute vertices
	const QPointF center = workAreaRect().center();
	const double rotRad = rotDeg * M_PI / 180.0;
	const double step = 2.0 * M_PI / double(sides);

	QVector<QPointF> pts;
	pts.reserve(sides);
	for (int i = 0; i < sides; ++i) {
		const double angle = rotRad + double(i) * step;
		pts.push_back(QPointF(center.x() + radius * std::cos(angle),
		                      center.y() + radius * std::sin(angle)));
	}

	laserapp::SvgShape shape = makePolygonShape(pts);
	hidePolygonOverlay();
	addShape(shape);
}

void MainWindow::installAdvanceOnEnter(QWidget *root) {

	if (!root) return;

	root->installEventFilter(this);

	for (auto *w : root->findChildren<QWidget *>()) {

		if (w) w->installEventFilter(this);

	}

}

void MainWindow::applyModernPanelStyle(QWidget *root) {

	if (!root) return;

	root->setStyleSheet(QStringLiteral(

		"QLabel { color: rgba(255,255,255,210); }"

		"QLineEdit, QSpinBox, QDoubleSpinBox, QComboBox, QPlainTextEdit, QTextEdit {"

		" background: rgba(255,255,255,0.04); border: 1px solid rgba(255,255,255,0.16);"

		" border-radius: 6px; padding: 3px 6px; }"

		"QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus, QComboBox:focus, QPlainTextEdit:focus, QTextEdit:focus {"

		" border-color: rgba(64,180,255,0.7); }"

		"QComboBox::drop-down { border: none; }"

		"QCheckBox { spacing: 6px; }"

		"QGroupBox { border: 1px solid rgba(255,255,255,0.08); border-radius: 8px; margin-top: 8px; }"

		"QGroupBox::title { subcontrol-origin: margin; left: 8px; padding: 0 4px; color: rgba(255,255,255,200); }"

		"QTableWidget, QListWidget {"

		" background: rgba(255,255,255,0.02); border: 1px solid rgba(255,255,255,0.08);"

		" border-radius: 6px; }"

		"QHeaderView::section { background: rgba(255,255,255,0.06); border: none; padding: 4px 6px; }"

		"QToolButton { padding: 4px 8px; border-radius: 6px; }"

		"QToolButton:hover { background: rgba(255,255,255,0.12); }"

		"QToolButton:checked { background: rgba(64,180,255,0.22); border: 1px solid rgba(64,180,255,0.6); }"

	));

}

QIcon MainWindow::neonIcon(QStyle::StandardPixmap sp, const QSize &size) const {

	QPixmap base = style()->standardIcon(sp).pixmap(size);

	QImage img = base.toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);

	QImage tinted = img;

	{

		QPainter pt(&tinted);

		pt.setCompositionMode(QPainter::CompositionMode_SourceIn);

		pt.fillRect(tinted.rect(), QColor(64, 220, 255));

	}

	QImage glow(tinted.size(), QImage::Format_ARGB32_Premultiplied);

	glow.fill(Qt::transparent);

	{

		QPainter pg(&glow);

		pg.setOpacity(0.45);

		for (int dx = -1; dx <= 1; ++dx) {

			for (int dy = -1; dy <= 1; ++dy) {

				if (dx == 0 && dy == 0) continue;

				pg.drawImage(dx, dy, tinted);

			}

		}

	}

	QImage out(tinted.size(), QImage::Format_ARGB32_Premultiplied);

	out.fill(Qt::transparent);

	{

		QPainter p(&out);

		p.drawImage(0, 0, glow);

		p.drawImage(0, 0, tinted);

	}

	return QIcon(QPixmap::fromImage(out));

}

void MainWindow::updateArrangeActionsEnabled() {

	const bool canEdit = structuredDoc_.has_value() && preview_ && preview_->isStructuredMode();

	const bool hasSelection = canEdit && !preview_->selectedShapeIndices().isEmpty();

	if (bringForwardAction_) bringForwardAction_->setEnabled(hasSelection);

	if (sendBackwardAction_) sendBackwardAction_->setEnabled(hasSelection);

	if (bringToFrontAction_) bringToFrontAction_->setEnabled(hasSelection);

	if (sendToBackAction_) sendToBackAction_->setEnabled(hasSelection);

}

void MainWindow::updateSelectionToolbarVisibility() {

	if (!selectionToolbar_) {

		return;

	}

	// Selection toolbar fully hidden - all controls moved to compartments
	selectionToolbar_->setVisible(false);

}

void MainWindow::updateAlignDistributeActionsEnabled() {

	const bool canEdit = structuredDoc_.has_value() && preview_ && preview_->isStructuredMode();

	const int selCount = (canEdit && preview_) ? preview_->selectedShapeIndices().size() : 0;

	const bool canAlign = canEdit && (selCount >= 2);

	const bool canDistribute = canEdit && (selCount >= 3);



	if (alignLeftAction_) alignLeftAction_->setEnabled(canAlign);

	if (alignHCenterAction_) alignHCenterAction_->setEnabled(canAlign);

	if (alignRightAction_) alignRightAction_->setEnabled(canAlign);

	if (alignTopAction_) alignTopAction_->setEnabled(canAlign);

	if (alignVCenterAction_) alignVCenterAction_->setEnabled(canAlign);

	if (alignBottomAction_) alignBottomAction_->setEnabled(canAlign);

	if (distributeHCentersAction_) distributeHCentersAction_->setEnabled(canDistribute);

	if (distributeVCentersAction_) distributeVCentersAction_->setEnabled(canDistribute);

	if (distributeHGapsAction_) distributeHGapsAction_->setEnabled(canDistribute);

	if (distributeVGapsAction_) distributeVGapsAction_->setEnabled(canDistribute);

	if (distributeHGapsAllAction_) distributeHGapsAllAction_->setEnabled(canDistribute);

	if (distributeVGapsAllAction_) distributeVGapsAllAction_->setEnabled(canDistribute);

}

void MainWindow::updateLayerStackActionsEnabled() {

	const bool canEdit = structuredDoc_.has_value() && preview_ && preview_->isStructuredMode();

	const QVector<int> sel = (canEdit && preview_) ? preview_->selectedShapeIndices() : QVector<int>();

	const bool hasSelection = canEdit && !sel.isEmpty();

	const int nLayers = (structuredDoc_.has_value() ? structuredDoc_->layers.size() : 0);

	bool canUp = false;

	bool canDown = false;

	if (hasSelection && nLayers > 1) {

		for (int idx : sel) {

			if (idx < 0 || idx >= structuredDoc_->shapes.size()) continue;

			const int li = structuredDoc_->shapes[idx].layerIndex;

			canUp = canUp || (li > 0);

			canDown = canDown || (li < nLayers - 1);

		}

	}

	if (moveSelectionUpLayerAction_) moveSelectionUpLayerAction_->setEnabled(canUp);

	if (moveSelectionDownLayerAction_) moveSelectionDownLayerAction_->setEnabled(canDown);

	if (moveSelectionNewLayerAction_) moveSelectionNewLayerAction_->setEnabled(hasSelection && canEdit);

	if (maskSelectionAction_) maskSelectionAction_->setEnabled(hasSelection && canEdit);

	if (layerUpAction_) layerUpAction_->setEnabled(canUp);

	if (layerDownAction_) layerDownAction_->setEnabled(canDown);

	if (layerNewAction_) layerNewAction_->setEnabled(hasSelection && canEdit);

	if (layerMaskAction_) layerMaskAction_->setEnabled(hasSelection && canEdit);

}

void MainWindow::updateGroupActionsEnabled() {

	const bool canEdit = structuredDoc_.has_value() && preview_ && preview_->isStructuredMode();

	const QVector<int> sel = (canEdit && preview_) ? preview_->selectedShapeIndices() : QVector<int>();

	const bool canGroup = canEdit && sel.size() >= 2;

	bool canUngroup = false;

	if (canEdit) {

		QSet<int> groupIds;

		for (int idx : sel) {

			if (idx >= 0 && idx < structuredDoc_->shapes.size()) {

				const int gid = structuredDoc_->shapes[idx].groupId;

				if (gid > 0) groupIds.insert(gid);

			}

		}

		canUngroup = !groupIds.isEmpty();

	}

	if (groupAction_) groupAction_->setEnabled(canGroup);

	if (ungroupAction_) ungroupAction_->setEnabled(canUngroup);

}

void MainWindow::updateImageMaskActionsEnabled() {

	const bool canEdit = structuredDoc_.has_value() && preview_ && preview_->isStructuredMode();

	const QVector<int> sel = (canEdit && preview_) ? preview_->selectedShapeIndices() : QVector<int>();

	int imgIdx = -1;

	int imgCount = 0;

	int nonImgCount = 0;

	if (canEdit && structuredDoc_.has_value()) {

		for (int idx : sel) {

			if (idx < 0 || idx >= structuredDoc_->shapes.size()) continue;

			if (structuredDoc_->shapes[idx].type == laserapp::SvgShapeType::Image) {

				imgIdx = idx;

				imgCount += 1;

			} else {

				nonImgCount += 1;

			}

		}

	}

	const bool canMask = canEdit && (imgCount == 1) && (nonImgCount >= 1);

	const bool canClear = canEdit && (imgCount == 1) && structuredDoc_.has_value() && imgIdx >= 0
		&& structuredDoc_->shapes[imgIdx].hasClipPath && !structuredDoc_->shapes[imgIdx].clipPath.isEmpty();

	if (maskImageWithSelectionAction_) maskImageWithSelectionAction_->setEnabled(canMask);

	if (maskImageWithSelectionEvenOddAction_) maskImageWithSelectionEvenOddAction_->setEnabled(canMask);

	if (clearImageMaskAction_) clearImageMaskAction_->setEnabled(canClear);

	const bool canAi = canEdit && (imgCount == 1) && (nonImgCount == 0);

	if (aiRemoveBackgroundAction_) aiRemoveBackgroundAction_->setEnabled(canAi);

	if (aiUpscaleImage2xAction_) aiUpscaleImage2xAction_->setEnabled(canAi);

}

void MainWindow::updateFlipPanelEnabled() {

	const bool canEdit = structuredDoc_.has_value() && preview_ && preview_->isStructuredMode();

	const QVector<int> sel = (canEdit && preview_) ? preview_->selectedShapeIndices() : QVector<int>();

	QRectF b;

	const bool hasBounds = canEdit && !sel.isEmpty() && selectionBounds(sel, b);

	if (flipModeCombo_) flipModeCombo_->setEnabled(hasBounds);

	if (flipPivotCombo_) flipPivotCombo_->setEnabled(hasBounds);

	if (flipHorizontalAction_) flipHorizontalAction_->setEnabled(hasBounds);

	if (flipVerticalAction_) flipVerticalAction_->setEnabled(hasBounds);

}

void MainWindow::updateTilePanelEnabled() {

	const bool canEdit = structuredDoc_.has_value() && preview_ && preview_->isStructuredMode();

	const QVector<int> sel = (canEdit && preview_) ? preview_->selectedShapeIndices() : QVector<int>();

	if (arrayAction_) arrayAction_->setEnabled(canEdit && !sel.isEmpty());

	if (autoArrangeAction_) autoArrangeAction_->setEnabled(canEdit && !sel.isEmpty());

}

void MainWindow::updateOutputEnabledUi(const QVector<int> &indices) {

	const bool canEdit = structuredDoc_.has_value() && preview_ && preview_->isStructuredMode();

	if (!outputEnabledCheck_) {

		return;

	}

	outputEnabledCheck_->setVisible(canEdit && !indices.isEmpty());

	if (!canEdit || indices.isEmpty() || !structuredDoc_.has_value()) {

		return;

	}

	bool any = false;

	bool allOn = true;

	bool allOff = true;

	for (int idx : indices) {

		if (idx < 0 || idx >= structuredDoc_->shapes.size()) {

			continue;

		}

		any = true;

		const bool on = structuredDoc_->shapes[idx].outputEnabled;

		allOn = allOn && on;

		allOff = allOff && !on;

	}

	outputEnabledCheck_->setEnabled(any);

	if (!any) {

		return;

	}

	QSignalBlocker b(outputEnabledCheck_);

	if (allOn) {

		outputEnabledCheck_->setCheckState(Qt::Checked);

	} else if (allOff) {

		outputEnabledCheck_->setCheckState(Qt::Unchecked);

	} else {

		outputEnabledCheck_->setCheckState(Qt::PartiallyChecked);

	}

}

void MainWindow::setOutputEnabledForSelection(const QVector<int> &indices, bool enabled) {

	if (!structuredDoc_.has_value() || !preview_ || !preview_->isStructuredMode() || indices.isEmpty()) {

		return;

	}

	laserapp::SvgDocument before = *structuredDoc_;

	laserapp::SvgDocument after = *structuredDoc_;

	for (int idx : indices) {

		if (idx < 0 || idx >= after.shapes.size()) {

			continue;

		}

		after.shapes[idx].outputEnabled = enabled;

	}

	pendingReselectIndices_ = indices;

	undoStack_.push(new ReplaceDocumentCommand(this, enabled ? "Enable Output" : "Disable Output", before, after));

}

void MainWindow::hideToolStatusLabels(bool showNodes, bool showMeasure) {
	if (measureStatusLabel_) measureStatusLabel_->setVisible(showMeasure);
	if (editNodesStatusLabel_) editNodesStatusLabel_->setVisible(showNodes);
	if (filletRadiusLabel_) filletRadiusLabel_->setVisible(showNodes);
	if (filletRadiusSpin_) filletRadiusSpin_->setVisible(showNodes);
}

void MainWindow::setToolActionsEnabled(bool enabled) {

	if (toolRectAction_) toolRectAction_->setEnabled(enabled);

	if (toolCircleAction_) toolCircleAction_->setEnabled(enabled);

	if (toolLineAction_) toolLineAction_->setEnabled(enabled);

	if (toolPencilAction_) toolPencilAction_->setEnabled(enabled);

	if (toolBezierPenAction_) toolBezierPenAction_->setEnabled(enabled);

	if (toolMeasureAction_) {

		toolMeasureAction_->setEnabled(enabled);

	}

	if (toolEditNodesAction_) {

		toolEditNodesAction_->setEnabled(false);

	}

	if (toolTextAction_) {

		toolTextAction_->setEnabled(enabled);

	}

	// Generators are always enabled — they auto-create a document when triggered
	if (generateGearAction_) generateGearAction_->setEnabled(true);

	if (generateGearPairAction_) generateGearPairAction_->setEnabled(true);

	if (generateRackPinionAction_) generateRackPinionAction_->setEnabled(true);

	if (generateInternalGearPinionAction_) generateInternalGearPinionAction_->setEnabled(true);

	if (generateGearPairSolveAction_) generateGearPairSolveAction_->setEnabled(true);

	if (generatePlanetaryGearAction_) generatePlanetaryGearAction_->setEnabled(true);

	if (showGearAnimatorAction_) showGearAnimatorAction_->setEnabled(true);

	if (generateHelicalGearPairAction_) generateHelicalGearPairAction_->setEnabled(true);

	if (generateBevelGearsAction_) generateBevelGearsAction_->setEnabled(true);

	if (generateWormGearsAction_) generateWormGearsAction_->setEnabled(true);

	if (generateGearTrainSolverAction_) generateGearTrainSolverAction_->setEnabled(true);

	if (generateBearingAction_) generateBearingAction_->setEnabled(true);

	if (generateShaftAction_) generateShaftAction_->setEnabled(true);

	if (generateMountingPlateAction_) generateMountingPlateAction_->setEnabled(true);

	if (generateBoxAction_) generateBoxAction_->setEnabled(true);

	if (generateCardboardBoxAction_) generateCardboardBoxAction_->setEnabled(true);

	if (generateMapSignAction_) generateMapSignAction_->setEnabled(true);

	if (generateOrnamentAction_) generateOrnamentAction_->setEnabled(true);

	if (generateKerfTestAction_) generateKerfTestAction_->setEnabled(true);

	if (generate3dSlicesAction_) generate3dSlicesAction_->setEnabled(true);

	if (generateQrCodeAction_) generateQrCodeAction_->setEnabled(true);

	if (generateBarcodeAction_) generateBarcodeAction_->setEnabled(true);

	if (generateDataMatrixAction_) generateDataMatrixAction_->setEnabled(true);

	if (generateAztecAction_) generateAztecAction_->setEnabled(true);

	if (generateMicroQrAction_) generateMicroQrAction_->setEnabled(true);

	if (generatePuzzleAction_) generatePuzzleAction_->setEnabled(true);

	if (generateMaterialTestAction_) generateMaterialTestAction_->setEnabled(true);
	if (generateLivingHingeAction_) generateLivingHingeAction_->setEnabled(true);
	if (generateSpirographAction_) generateSpirographAction_->setEnabled(true);
	if (generateHoneycombAction_) generateHoneycombAction_->setEnabled(true);
	if (generateWaveLatticeAction_) generateWaveLatticeAction_->setEnabled(true);
	if (generateVoronoiAction_) generateVoronoiAction_->setEnabled(true);
	if (generateCelticKnotAction_) generateCelticKnotAction_->setEnabled(true);
	if (generateCoasterAction_) generateCoasterAction_->setEnabled(true);
	if (generateRulerScaleAction_) generateRulerScaleAction_->setEnabled(true);
	if (generateMazeAction_) generateMazeAction_->setEnabled(true);
	if (generateFractalAction_) generateFractalAction_->setEnabled(true);
	if (generateMandalaAction_) generateMandalaAction_->setEnabled(true);
	if (generateStencilTextAction_) generateStencilTextAction_->setEnabled(true);
	if (generateDovetailJointAction_) generateDovetailJointAction_->setEnabled(true);
	if (generateSlotTabJointAction_) generateSlotTabJointAction_->setEnabled(true);
	if (generatePhoneStandAction_) generatePhoneStandAction_->setEnabled(true);
	if (generateDividerTrayAction_) generateDividerTrayAction_->setEnabled(true);
	if (generateHingedLidBoxAction_) generateHingedLidBoxAction_->setEnabled(true);
	if (generateSlidingLidBoxAction_) generateSlidingLidBoxAction_->setEnabled(true);
	if (generateElectronicsEnclosureAction_) generateElectronicsEnclosureAction_->setEnabled(true);
	if (generateShelfAction_) generateShelfAction_->setEnabled(true);
	if (generateNameplateAction_) generateNameplateAction_->setEnabled(true);
	if (generatePictureFrameAction_) generatePictureFrameAction_->setEnabled(true);
	if (generateEaselAction_) generateEaselAction_->setEnabled(true);
	if (generateLaptopStandAction_) generateLaptopStandAction_->setEnabled(true);
	if (generateClockFaceAction_) generateClockFaceAction_->setEnabled(true);
	if (generateLampBoxAction_) generateLampBoxAction_->setEnabled(true);
	if (generatePegboardAction_) generatePegboardAction_->setEnabled(true);
	if (generateStorageBinAction_) generateStorageBinAction_->setEnabled(true);
	if (generateConsolePanelAction_) generateConsolePanelAction_->setEnabled(true);
	if (generateSpoolAction_) generateSpoolAction_->setEnabled(true);
	if (generateWallHookAction_) generateWallHookAction_->setEnabled(true);
	if (generateCamProfileAction_) generateCamProfileAction_->setEnabled(true);
	if (generateFlexureSpringAction_) generateFlexureSpringAction_->setEnabled(true);
	if (generateCrossLapJointAction_) generateCrossLapJointAction_->setEnabled(true);
	if (generateGridfinityAction_) generateGridfinityAction_->setEnabled(true);
	if (generateDiceTowerAction_) generateDiceTowerAction_->setEnabled(true);
	if (generatePulleyAction_) generatePulleyAction_->setEnabled(true);
	if (generateSquiggleCamAction_) generateSquiggleCamAction_->setEnabled(true);
	if (generateSoundwaveAction_) generateSoundwaveAction_->setEnabled(true);
	if (generateSnowflakeAction_) generateSnowflakeAction_->setEnabled(true);
	if (generateInterlockingBaubleAction_) generateInterlockingBaubleAction_->setEnabled(true);
	if (generateShadowBoxOrnamentAction_) generateShadowBoxOrnamentAction_->setEnabled(true);
	if (generateNameOrnamentAction_) generateNameOrnamentAction_->setEnabled(true);
	if (generateGeometricStarAction_) generateGeometricStarAction_->setEnabled(true);
	if (generateChristmasTree3dAction_) generateChristmasTree3dAction_->setEnabled(true);
	if (generateArticulatedFigureAction_) generateArticulatedFigureAction_->setEnabled(true);
	if (generateWreathAction_) generateWreathAction_->setEnabled(true);
	if (generateNestingOrnamentAction_) generateNestingOrnamentAction_->setEnabled(true);
	if (generateGeodesicOrnamentAction_) generateGeodesicOrnamentAction_->setEnabled(true);

	if (addPolygonAction_) addPolygonAction_->setEnabled(enabled);

	if (toolOffsetAction_) {

		toolOffsetAction_->setEnabled(false);

	}

	if (toolTraceAction_) {

		toolTraceAction_->setEnabled(false);

	}

	if (!enabled) {
		if (toolSelectAction_) {
			toolSelectAction_->setChecked(true);
		}

		if (preview_) {
			preview_->setTool(SvgView::Tool::Select);
		}

		if (measureStatusLabel_) measureStatusLabel_->setVisible(false);

		if (editNodesStatusLabel_) editNodesStatusLabel_->setVisible(false);

	}

}



// ============================================================
// UI Helper Widgets (Extracted/Implemented)
// ============================================================

QWidget *MainWindow::createSliderSpinBox(QDoubleSpinBox *spin, double min, double max, double initial) {
	auto *container = new QWidget();
	auto *layout = new QHBoxLayout(container);
	layout->setContentsMargins(0, 0, 0, 0);

	auto *slider = new QSlider(Qt::Horizontal, container);
	slider->setRange(int(min * 100), int(max * 100));
	slider->setValue(int(initial * 100));

	spin->setRange(min, max);
	spin->setValue(initial);
	spin->setDecimals(2);

	connect(slider, &QSlider::valueChanged, [spin](int v) {
		spin->setValue(v / 100.0);
	});
	connect(spin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), [slider](double v) {
		slider->setValue(int(v * 100));
	});

	layout->addWidget(slider, 1);
	layout->addWidget(spin);
	return container;
}

bool MainWindow::tryParseViewBoxRect(const QString &viewBox, QRectF &outRect) {
	// Parse SVG viewBox string "x y width height"
	const QStringList parts = viewBox.simplified().split(' ', Qt::SkipEmptyParts);
	if (parts.size() != 4) return false;
	bool ok1, ok2, ok3, ok4;
	double x = parts[0].toDouble(&ok1);
	double y = parts[1].toDouble(&ok2);
	double w = parts[2].toDouble(&ok3);
	double h = parts[3].toDouble(&ok4);
	if (!ok1 || !ok2 || !ok3 || !ok4) return false;
	outRect = QRectF(x, y, w, h);
	return true;
}

void MainWindow::syncImageToolbarFromDoc() {

	if (!imagePropsToolbarMode_ || !imagePropsToolbarBrightness_ || !imagePropsToolbarContrast_ ||

		!imagePropsToolbarSharpen_ || !imagePropsToolbarDpi_ || !imagePropsToolbarLevels_ ||

		!imagePropsToolbarInvert_ || !imagePropsToolbarBidir_) {

		return;

	}

	syncingRasterUi_ = true;

	const int idx = selectedImageShapeIndex();

	if (idx < 0 || !structuredDoc_.has_value() || idx >= structuredDoc_->shapes.size()) {

		imagePropsToolbarMode_->setCurrentIndex(0);

		imagePropsToolbarBrightness_->setValue(0);

		imagePropsToolbarContrast_->setValue(0);

		imagePropsToolbarSharpen_->setValue(0);

		imagePropsToolbarDpi_->setValue(254);

		imagePropsToolbarLevels_->setValue(256);

		imagePropsToolbarInvert_->setChecked(false);

		imagePropsToolbarBidir_->setChecked(false);

		syncingRasterUi_ = false;

		return;

	}

	const auto &shape = structuredDoc_->shapes[idx];

	if (shape.type != laserapp::SvgShapeType::Image) {

		syncingRasterUi_ = false;

		return;

	}

	

	// Set raster mode

	if (shape.rasterOverridesEnabled && shape.rasterModeOverride >= 0) {

		int modeIdx = 0;

		for (int i = 0; i < imagePropsToolbarMode_->count(); ++i) {

			if (imagePropsToolbarMode_->itemData(i).toInt() == shape.rasterModeOverride) {

				modeIdx = i;

				break;

			}

		}

		imagePropsToolbarMode_->setCurrentIndex(modeIdx);

	} else {

		imagePropsToolbarMode_->setCurrentIndex(0); // None

	}

	

	imagePropsToolbarBrightness_->setValue(shape.rasterBrightnessOverride);

	imagePropsToolbarContrast_->setValue(shape.rasterContrastOverride);

	imagePropsToolbarSharpen_->setValue(shape.rasterSharpenOverride);

	imagePropsToolbarDpi_->setValue(shape.rasterDpiOverride > 0 ? shape.rasterDpiOverride : 254);

	imagePropsToolbarLevels_->setValue(shape.rasterPowerLevelsOverride > 0 ? shape.rasterPowerLevelsOverride : 256);

	imagePropsToolbarInvert_->setChecked(shape.rasterInvertOverride);

	imagePropsToolbarBidir_->setChecked(shape.rasterBidirectionalOverride);

	

	syncingRasterUi_ = false;

}
void MainWindow::populateRasterModeCombo(QComboBox *combo, bool includeNone) {

		if (!combo) return;

		combo->clear();

		if (includeNone) {

			combo->addItem("None (use layer/default)", -1);

		}

		combo->addItem("Grayscale (variable power)", int(laserapp::RasterMode::GrayscalePower));

		combo->addItem("Grayscale (fixed power)", int(laserapp::RasterMode::GrayscaleFixedPower));

		combo->addItem("Jarvis (dither)", int(laserapp::RasterMode::JarvisDither));

		combo->addItem("Floyd-Steinberg (dither)", int(laserapp::RasterMode::FloydSteinbergDither));

		combo->addItem("Floyd-Steinberg (invert)", int(laserapp::RasterMode::InvertDither));

		combo->addItem("Atkinson (dither)", int(laserapp::RasterMode::AtkinsonDither));

		combo->addItem("Sierra (dither)", int(laserapp::RasterMode::SierraDither));

		combo->addItem("Stucki (dither)", int(laserapp::RasterMode::StuckiDither));

		combo->addItem("Burkes (dither)", int(laserapp::RasterMode::BurkesDither));

		combo->addItem("Bayer 4x4 (halftone)", int(laserapp::RasterMode::Bayer4x4Halftone));

		combo->addItem("Bayer 8x8 (halftone)", int(laserapp::RasterMode::Bayer8x8Halftone));

		combo->addItem("Dot screen (halftone)", int(laserapp::RasterMode::DotScreenHalftone));

		combo->addItem("Adaptive threshold", int(laserapp::RasterMode::AdaptiveThreshold));

		combo->addItem("Edge detect", int(laserapp::RasterMode::EdgeDetect));

		combo->addItem("Newsprint (halftone)", int(laserapp::RasterMode::NewsprintHalftone));

		combo->addItem("Cross-hatch", int(laserapp::RasterMode::CrossHatch));

		combo->addItem("Posterize", int(laserapp::RasterMode::Posterize));

		combo->addItem("Sketch / Pencil", int(laserapp::RasterMode::Sketch));

		combo->addItem("Line Art", int(laserapp::RasterMode::LineArt));

		combo->addItem("Cartoon", int(laserapp::RasterMode::Cartoon));

		combo->addItem("Bas-relief (height map)", int(laserapp::RasterMode::HeightMapRelief));

		combo->setToolTip(

			"Grayscale: Smooth tones using power variation or fixed power\n"

			"Dither: Error-diffusion for best photo quality\n"

			"Halftone: Dot or line patterns (Bayer, newsprint)\n"

			"Edge/Line art: Bold outlines for sketches"

		);

	}

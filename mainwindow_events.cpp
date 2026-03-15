// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "mainwindow.h"
#include "themed_overlay_widget.h"
#include "reorderable_operations_table.h"
#include "menu_compartment.h"
#include "canvas_3d_widget.h"
#include "shortcut_overlay.h"
#include "autosave_helpers.h"
#include "generator_overlay.h"
#include "auxiliary_manager.h"
#include "ai_tools_compartment.h"
#include "apply_futuristic_theme.h"
#include "right_rail_compartment.h"
#include "advanced_layer_properties_compartment.h"
#include "camera_dock_widget.h"

// Qt Gui for event handling
#include <QEvent>
#include <QCloseEvent>
#include <QResizeEvent>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QKeyEvent>
#include <QMouseEvent>

// Qt Core
#include <QSettings>
#include <QTimer>
#include <QUrl>
#include <QCoreApplication>
#include <QMimeData>
#include <QFileInfo>
#include <QDebug>
#include <QGraphicsDropShadowEffect>
#include <QJsonDocument>
#include <QJsonObject>

// Qt Widgets
#include <QMainWindow>
#include <QDockWidget>
#include <QApplication>
#include <QWidget>
#include <QAbstractItemView>
#include <QTextEdit>
#include <QCheckBox>
#include <QScreen>
#include <QWindow>
#include <QPlainTextEdit>
#include <QTextBrowser>
#include <QMenu>
#include <QCursor>
#include <QToolTip>
#include <QSignalBlocker>
#include <QToolBar>
#include <QTableWidget>
#include <QGuiApplication>
#include <QMenuBar>

// Project includes (forward declarations are in mainwindow.h)


// ============================================================================
// EVENT FILTER - Central event dispatcher for all widget interactions
// ============================================================================

bool MainWindow::eventFilter(QObject *obj, QEvent *event) {

	// Click-away dismiss for burger menu in 2D/overlay contexts.
	// If the click is outside the visible menu compartment, close it.
	if (event && event->type() == QEvent::MouseButtonPress && menuCompartment_ && menuCompartment_->isVisible()) {
		auto *me = static_cast<QMouseEvent *>(event);
		if (me->button() == Qt::LeftButton) {
			const QPoint globalPos = me->globalPos();
			bool hitMenu = false;
			if (QWidget *menuParent = menuCompartment_->parentWidget()) {
				const QPoint localPos = menuParent->mapFromGlobal(globalPos);
				hitMenu = menuCompartment_->geometry().contains(localPos);
			} else {
				hitMenu = menuCompartment_->rect().contains(menuCompartment_->mapFromGlobal(globalPos));
			}

			if (!hitMenu) {
				menuCompartment_->setVisible(false);
				if (menuHamburgerBtn_) {
					QSignalBlocker blocker(menuHamburgerBtn_);
					menuHamburgerBtn_->setChecked(false);
				}
				if (designCanvas3d_ && designCanvas3d_->toolCompartment()) {
					if (auto *mb = designCanvas3d_->toolCompartment()->menuButton()) {
						QSignalBlocker b2(mb);
						mb->setChecked(false);
					}
				}
			}
		}
	}

	if ((obj == design3dToolsCompartment_ || obj == design3dManufactureCompartment_ || obj == designCanvas3dContainer_) && event) {
		const QEvent::Type t = event->type();
		if (t == QEvent::Move || t == QEvent::Resize || t == QEvent::Show || t == QEvent::Hide) {
			sync3dHudReservedMargins();
		}
	}

	// Dismiss the burger menu when clicking on the 3D canvas background.
	// The compartment manager only watches canvasContainer_ (2D), so we
	// need to handle the 3D container click-to-dismiss here.
	if (obj == designCanvas3dContainer_ && event &&
		(event->type() == QEvent::MouseButtonPress)) {
		auto *me = static_cast<QMouseEvent *>(event);
		if (me->button() == Qt::LeftButton && menuCompartment_ && menuCompartment_->isVisible()) {
			// Check if the click landed on the menu itself — if so, don't dismiss.
			QWidget *child = designCanvas3dContainer_->childAt(me->pos());
			bool hitMenu = false;
			for (QWidget *w = child; w && w != designCanvas3dContainer_; w = w->parentWidget()) {
				if (w == menuCompartment_) { hitMenu = true; break; }
			}
			if (!hitMenu) {
				menuCompartment_->setVisible(false);
				if (menuHamburgerBtn_) {
					QSignalBlocker blocker(menuHamburgerBtn_);
					menuHamburgerBtn_->setChecked(false);
				}
				// Also uncheck 3D tool compartment burger button
				if (designCanvas3d_ && designCanvas3d_->toolCompartment()) {
					if (auto *mb = designCanvas3d_->toolCompartment()->menuButton()) {
						QSignalBlocker b2(mb);
						mb->setChecked(false);
					}
				}
			}
		}
	}

	// Resize the project-tabs overlay whenever the tab bar layout changes
	if (obj == projectTabsBar_ && event->type() == QEvent::LayoutRequest) {
		QTimer::singleShot(0, this, [this]() {
			if (!projectTabsOverlay_ || !projectTabsBar_) return;
			projectTabsOverlay_->adjustSize();
			const QSize overlaySize = projectTabsOverlay_->sizeHint();
#if defined(__ANDROID__) || defined(Q_OS_IOS)
			const int minOverlayWidth = 120;
			const int sideMargin = 8;
			const int mobileTabsNudgeX = 16;
#else
			const int minOverlayWidth = 430;
			const int sideMargin = 14;
			const int mobileTabsNudgeX = 0;
#endif
			int targetWidth = overlaySize.width();
			if (canvasContainer_) {
				int leftInset = 8;
				if (leftToolCompartmentContainer_ && leftToolCompartmentContainer_->isVisible()
					&& leftToolCompartmentContainer_->parentWidget() == canvasContainer_) {
					leftInset = leftToolCompartmentContainer_->x() + leftToolCompartmentContainer_->width() + 10 + mobileTabsNudgeX;
				} else if (vRuler_ && vRuler_->isVisible()) {
					leftInset = vRuler_->width() + 10 + mobileTabsNudgeX;
				}
				const int available = qMax(minOverlayWidth, canvasContainer_->width() - leftInset - sideMargin);
				targetWidth = (available >= minOverlayWidth)
					? qMax(minOverlayWidth, qMin(overlaySize.width(), available))
					: available;
			}
			projectTabsOverlay_->setFixedSize(targetWidth, overlaySize.height());

			// Keep tabs clear of the burger/tool rail by re-anchoring after every tab layout pass.
			int tx = 8;
			int ty = 8;
			QWidget *parent = projectTabsOverlay_->parentWidget();
			if (parent == canvasContainer_) {
				if (leftToolCompartmentContainer_ && leftToolCompartmentContainer_->isVisible()
					&& leftToolCompartmentContainer_->parentWidget() == canvasContainer_) {
					tx = leftToolCompartmentContainer_->x() + leftToolCompartmentContainer_->width() + 10 + mobileTabsNudgeX;
				} else if (vRuler_ && vRuler_->isVisible()) {
					tx = vRuler_->width() + 10 + mobileTabsNudgeX;
				}
				if (hRuler_ && hRuler_->isVisible()) {
					ty = hRuler_->height() + 4;
				}
			} else if (parent == designCanvas3dContainer_) {
				tx = 8;
				ty = 8;
			}

			if (compartmentManager_ && parent == canvasContainer_) {
				compartmentManager_->setCompartmentPosition(QStringLiteral("ProjectTabs"), QPointF(tx, ty), true);
			} else {
				projectTabsOverlay_->move(tx, ty);
			}
			projectTabsOverlay_->raise();
		});
	}

	// Handle output pill click in selection compartment
	if (obj == compartmentOutputPill_ && event->type() == QEvent::MouseButtonRelease) {
		auto *me = static_cast<QMouseEvent *>(event);
		if (me->button() == Qt::LeftButton) {
			compartmentOutputState_ = !compartmentOutputState_;
			setCompartmentPillLit(compartmentOutputPill_, compartmentOutputState_);
			compartmentOutputPill_->setText(compartmentOutputState_ ? "OUT" : "OFF");
			if (preview_) {
				const QVector<int> sel = preview_->selectedShapeIndices();
				if (!sel.isEmpty()) {
					setOutputEnabledForSelection(sel, compartmentOutputState_);
					// Also sync the toolbar checkbox
					if (selectionOutputCheck_) {
						QSignalBlocker b(selectionOutputCheck_);
						selectionOutputCheck_->setCheckState(compartmentOutputState_ ? Qt::Checked : Qt::Unchecked);
					}
				}
			}
			return true;
		}
	}

	// Enter/Return advances to next field in dock panels (like Tab).
	if (event && event->type() == QEvent::KeyPress) {

		auto *ke = static_cast<QKeyEvent *>(event);

		// Show keyboard shortcuts overlay with ? key
		if (ke && ke->key() == Qt::Key_Question && ke->modifiers() == Qt::NoModifier) {

			ShortcutOverlay overlay(this);
			overlay.exec();
			return true;
		}

		if (ke && (ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter) && ke->modifiers() == Qt::NoModifier) {

			auto *w = qobject_cast<QWidget *>(obj);

			if (w && w->isVisible()) {

				if (qobject_cast<QTextEdit *>(w) || qobject_cast<QPlainTextEdit *>(w) || qobject_cast<QTextBrowser *>(w)) {
					// Allow Enter in multi-line controls.
					return false;
				}

				if (qobject_cast<QAbstractItemView *>(w)) {
					// Don't hijack Enter in tables/lists.
					return false;
				}

				auto isInPanel = [this, w]() {

					QWidget *panels[] = {
						layersDock_, rasterSettingsDock_, cameraDock_, operationsDock_, materialsDock_,
						transformDock_, grblConnectionDock_, grblMovementDock_, grblQueueDock_,
						grblConsoleDock_, materialPreviewDock_, aiToolsDock_,
						main3dControlsDock_
					};

					for (QWidget *panel : panels) {
						if (panel && panel->isAncestorOf(w)) return true;
					}

					return false;
				};

				if (isInPanel()) {
					focusNextChild();
					return true;
				}
			}
		}
	}

	// Handle machine status label click (toggle machine library compartment)
	if (obj == machineStatusLabel_ && event && event->type() == QEvent::MouseButtonPress) {

		auto *me = static_cast<QMouseEvent *>(event);

		if (me->button() == Qt::LeftButton && machineLibraryCompartment_) {
			// Toggle machine library compartment visibility
			const bool isVisible = machineLibraryCompartment_->isVisible();
			machineLibraryCompartment_->setVisible(!isVisible);
			if (!isVisible) {
				machineLibraryCompartment_->raise();
			}
			return true;
		}
	}

	// Handle snap status label click
	if (obj == snapStatusLabel_ && event && event->type() == QEvent::MouseButtonPress) {

		auto *me = static_cast<QMouseEvent *>(event);

		if (me->button() == Qt::LeftButton) {

			const bool snapGrid = snapAction_ ? snapAction_->isChecked() : snapEnabled_;
			const bool snapObj = snapToObjectsAction_ ? snapToObjectsAction_->isChecked() : snapToObjectsEnabled_;

			if (!snapGrid && !snapObj) {
				if (snapAction_) snapAction_->setChecked(true);
			} else if (snapGrid && !snapObj) {
				if (snapAction_) snapAction_->setChecked(false);
				if (snapToObjectsAction_) snapToObjectsAction_->setChecked(true);
			} else {
				if (snapToObjectsAction_) snapToObjectsAction_->setChecked(false);
				if (snapAction_) snapAction_->setChecked(false);
			}

			return true;
		}

		if (me->button() == Qt::RightButton) {

			QMenu menu(this);

			if (snapAction_) menu.addAction(snapAction_);
			if (snapToObjectsAction_) menu.addAction(snapToObjectsAction_);
			if (snapDistanceAction_) menu.addAction(snapDistanceAction_);
			if (snapDiagnosticsAction_) menu.addAction(snapDiagnosticsAction_);

			menu.exec(QCursor::pos());
			return true;
		}
	}

	// Handle grid status label click
	if (obj == gridStatusLabel_ && event && event->type() == QEvent::MouseButtonPress) {

		auto *me = static_cast<QMouseEvent *>(event);

		if (me->button() == Qt::LeftButton && preview_) {
			preview_->setGridEnabled(!preview_->isGridEnabled());
			updateSnapGridStatus();
			return true;
		}
	}

	// Handle canvas background status label click
	if (obj == canvasBackgroundStatusLabel_ && event && event->type() == QEvent::MouseButtonPress) {

		auto *me = static_cast<QMouseEvent *>(event);

		if (me->button() == Qt::LeftButton && preview_) {

			const bool newState = !preview_->isCanvasBackgroundLight();
			preview_->setCanvasBackgroundLight(newState);

			// Keep global app theme synchronized with this bottom-left pill so users
			// see an immediate, full visual mode change.
			const bool darkOn = !newState;
			if (appThemeToggleBtn_) {
				appThemeToggleBtn_->setChecked(darkOn);
			} else {
				auto *app = qobject_cast<QApplication *>(QCoreApplication::instance());
				if (app) {
					applyAxisGlamTheme(*app, darkOn ? AxisGlamTheme::Dark : AxisGlamTheme::Light);
				}

				// Update overlay compartment backgrounds (ThemedOverlayWidget)
				if (leftToolCompartmentContainer_) {
					leftToolCompartmentContainer_->setGraphicsEffect(nullptr);
					leftToolCompartmentContainer_->setDarkTheme(darkOn);
				}
				if (projectTabsOverlay_) {
					projectTabsOverlay_->setGraphicsEffect(nullptr);
					projectTabsOverlay_->setDarkTheme(darkOn);
				}
				if (layerPaletteOverlay_) {
					layerPaletteOverlay_->setGraphicsEffect(nullptr);
					layerPaletteOverlay_->setDarkTheme(darkOn);
				}
				if (rightRailCompartment_) {
					rightRailCompartment_->setGraphicsEffect(nullptr);
					rightRailCompartment_->refreshThemeStyling(darkOn);
				}

				// Update projectTabsBar_ stylesheet
				if (projectTabsBar_) {
					projectTabsBar_->setStyleSheet(darkOn
						? QStringLiteral(
							"QTabBar { background: transparent; border: none; }"
							"QTabBar::tab {"
							" background: rgba(22, 30, 44, 0.82);"
							" color: #8aa3c7;"
							" border: 1px solid rgba(80, 160, 255, 0.12);"
							" border-bottom: 2px solid transparent;"
							" border-radius: 7px;"
							" padding: 5px 12px;"
							" font-size: 11px;"
							" font-weight: 500;"
							"}"
							"QTabBar::tab:selected {"
							" background: qlineargradient(x1:0,y1:0,x2:0,y2:1, stop:0 rgba(56, 88, 132, 0.95), stop:1 rgba(38, 64, 100, 0.95));"
							" color: #eef6ff;"
							" border: 1px solid rgba(80, 160, 255, 0.45);"
							" border-bottom: 2px solid rgba(120, 200, 255, 0.9);"
							"}")
						: QStringLiteral(
							"QTabBar { background: transparent; border: none; }"
							"QTabBar::tab {"
							" background: rgba(220, 230, 240, 0.95);"
							" color: #4e6787;"
							" border: 1px solid rgba(36, 120, 185, 0.14);"
							" border-bottom: 2px solid transparent;"
							" border-radius: 7px;"
							" padding: 5px 12px;"
							" font-size: 11px;"
							" font-weight: 500;"
							"}"
							"QTabBar::tab:selected {"
							" background: qlineargradient(x1:0,y1:0,x2:0,y2:1, stop:0 rgba(72,132,204,0.95), stop:1 rgba(52,104,176,0.95));"
							" color: #ffffff;"
							" border: 1px solid rgba(36, 120, 185, 0.50);"
							" border-bottom: 2px solid rgba(114, 178, 232, 0.92);"
							"}"));
				}

				// Swap button backgrounds in left tool compartment
				if (leftToolCompartmentContainer_) {
					const QString darkBg = QStringLiteral("rgba(20, 28, 40, 0.65)");
					const QString lightBg = QStringLiteral("rgba(220, 230, 240, 0.70)");
					const auto btns = leftToolCompartmentContainer_->findChildren<QToolButton*>();
					for (auto *btn : btns) {
						QString qss = btn->styleSheet();
						if (darkOn)
							qss.replace(lightBg, darkBg);
						else
							qss.replace(darkBg, lightBg);
						btn->setStyleSheet(qss);
					}
				}

				// Swap layer palette bar background
				if (layerPaletteBar_) {
					QString qss = layerPaletteBar_->styleSheet();
					const QString darkBg = QStringLiteral("rgba(20, 28, 40, 0.65)");
					const QString lightBg = QStringLiteral("rgba(220, 230, 240, 0.70)");
					if (darkOn)
						qss.replace(lightBg, darkBg);
					else
						qss.replace(darkBg, lightBg);
					layerPaletteBar_->setStyleSheet(qss);
				}

				if (auto *sb = statusBar()) {
					sb->setStyleSheet(darkOn
						? QStringLiteral("QStatusBar { background: rgba(28, 34, 44, 0.98); border-top: 1px solid rgba(150,170,196,0.28); }")
						: QStringLiteral("QStatusBar { background: rgba(224, 232, 242, 0.96); border-top: 1px solid rgba(36,120,185,0.18); }"));
				}
				if (advancedLayerPropertiesCompartment_) advancedLayerPropertiesCompartment_->refreshThemeStyling();
				refreshStatusChipThemes();

				if (auto *lo = layout())
					lo->activate();

				// Recreate shadow effects after paint completes
				QTimer::singleShot(50, this, [this, darkOn]() {
					auto addShadow = [](QWidget *w, const QColor &col, qreal blur, qreal dx, qreal dy) {
						if (!w) return;
						auto *fx = new QGraphicsDropShadowEffect(w);
						fx->setBlurRadius(blur);
						fx->setColor(col);
						fx->setOffset(dx, dy);
						w->setGraphicsEffect(fx);
					};
					const QColor leftShadow  = darkOn ? QColor(20, 100, 200, 60) : QColor(80, 100, 120, 50);
					const QColor tabsShadow  = darkOn ? QColor(0, 0, 0, 120)     : QColor(80, 100, 120, 60);
					const QColor layerShadow = darkOn ? QColor(20, 100, 200, 50) : QColor(80, 100, 120, 45);
					const QColor railShadow  = darkOn ? QColor(20, 100, 200, 46) : QColor(80, 100, 120, 40);
					addShadow(leftToolCompartmentContainer_, leftShadow, 20, 0, 3);
					addShadow(projectTabsOverlay_, tabsShadow, 16, 0, 3);
					addShadow(layerPaletteOverlay_, layerShadow, 20, -2, 3);
					addShadow(rightRailCompartment_, railShadow, 16, -1, 2);
				});
			}
			if (bgToggleBtn_) {
				QSignalBlocker b(bgToggleBtn_);
				bgToggleBtn_->setChecked(newState);
			}

			// Convert layer colors and shape stroke colors for better visibility
			if (structuredDoc_.has_value()) {
				for (auto &layer : structuredDoc_->layers) {
					if (newState) {
						// Switching to light mode: convert white to black
						if (layer.color == QColor(Qt::white)) {
							layer.color = QColor(Qt::black);
						}
					} else {
						// Switching to dark mode: convert black to white
						if (layer.color == QColor(Qt::black)) {
							layer.color = QColor(Qt::white);
						}
					}
				}

				// Also convert shape stroke colors
				for (auto &shape : structuredDoc_->shapes) {
					if (newState) {
						// Switching to light mode: convert white strokes to black
						if (shape.style.stroke == QColor(Qt::white)) {
							shape.style.stroke = QColor(Qt::black);
						}
					} else {
						// Switching to dark mode: convert black strokes to white
						if (shape.style.stroke == QColor(Qt::black)) {
							shape.style.stroke = QColor(Qt::white);
						}
					}
				}

				// Apply the updated document to refresh the preview and UI
				applyDocument(*structuredDoc_, false);
			}

			QSettings s("AxisGlam", "AxisGlam");
			s.setValue("view/canvasBackgroundLight", newState);
			updateStatusStrip();
			return true;
		}
	}

	// --- Status pill click handlers: open corresponding dock/panel ---
	auto chipClicked = [&](QLabel *chip, QDockWidget *dock) -> bool {

		if (obj == chip && event && event->type() == QEvent::MouseButtonPress) {

			auto *me = static_cast<QMouseEvent *>(event);

			if (me->button() == Qt::LeftButton && dock) {

				const bool show = !dock->isVisible();

				if (show) {

					// Ensure dock content is attached (materials panel is lazy)
					if (dock == materialsDock_ && materialsPanelWidget_ && !dock->widget()) {
						materialsPanelWidget_->setParent(dock);
						dock->setWidget(materialsPanelWidget_);
					}

					// Only resize side docks; avoid resizing bottom docks that could push window offscreen
					const auto area = dockWidgetArea(dock);

					if (area != Qt::BottomDockWidgetArea && dock->width() < 280)
						dock->resize(280, dock->height());

					dock->setVisible(true);
					dock->raise();

				} else {

					dock->setVisible(false);
				}

				return true;
			}
		}

		return false;
	};

	// Material library status label handler
	if (obj == materialLibraryStatusLabel_ && event && event->type() == QEvent::MouseButtonPress) {
		auto *me = static_cast<QMouseEvent *>(event);
		if (me->button() == Qt::LeftButton) {
			const bool isVisible = materialsLibraryCompartment_ && materialsLibraryCompartment_->isVisible();
			showMaterialsLibrary(!isVisible);
			return true;
		}
	}

	// Camera overlay panel toggle via chip click
	if (obj == cameraStatusChip_ && event && event->type() == QEvent::MouseButtonPress) {
		auto *me = static_cast<QMouseEvent *>(event);
		if (me->button() == Qt::LeftButton && cameraDock_) {
			cameraDock_->setVisible(!cameraDock_->isVisible());
			if (toggleCameraDockAction_) {
				QSignalBlocker b(toggleCameraDockAction_);
				toggleCameraDockAction_->setChecked(cameraDock_->isVisible());
			}
			return true;
		}
	}

	// Raster tools status label handler
	if (obj == rasterToolsStatusLabel_ && event && event->type() == QEvent::MouseButtonPress) {

		auto *me = static_cast<QMouseEvent *>(event);

		if (me->button() == Qt::LeftButton) {

			if (rasterOverridesOverlay_) {
				// Position above selectionOverlay_ at bottom-right so they don't overlap
				if (canvasContainer_) {
					rasterOverridesOverlay_->adjustSize();

					static constexpr int kOverlayWidth  = 260;
					static constexpr int kMarginRight   = 36;
					static constexpr int kMarginBottom  = 36 + 36 + 10; // same as selectionOverlay_
					static constexpr int kGap           = 6;

					const int selH = (selectionOverlay_ && selectionOverlay_->isVisible())
						? selectionOverlay_->height() : 0;
					const int rh = rasterOverridesOverlay_->height();
					const int x  = canvasContainer_->width()  - kOverlayWidth - kMarginRight;
					const int y  = canvasContainer_->height() - rh - kMarginBottom
						- (selH > 0 ? selH + kGap : 0);

					rasterOverridesOverlay_->move(std::max(8, x), std::max(8, y));
				}
				rasterOverridesOverlay_->setVisible(true);
				rasterOverridesOverlay_->raise();
			}
			if (rasterOverridesPanel_) rasterOverridesPanel_->setVisible(true);
			if (rasterOverridesBox_) rasterOverridesBox_->setVisible(true);

			return true;
		}
	}

	// Document status label handler
	if (obj == docStatusLabel_ && event && event->type() == QEvent::MouseButtonPress) {

		auto *me = static_cast<QMouseEvent *>(event);

		if (me->button() == Qt::LeftButton) {

			if (zoomFitAction_) zoomFitAction_->trigger();

			return true;
		}
	}

	// Zoom status label handler
	if (obj == zoomStatusLabel_ && event && event->type() == QEvent::MouseButtonPress) {

		auto *me = static_cast<QMouseEvent *>(event);

		if (me->button() == Qt::LeftButton) {

			QMenu zoomMenu(this);

			zoomMenu.addAction("Fit to View", this, [this]{ if (zoomFitAction_) zoomFitAction_->trigger(); });
			zoomMenu.addSeparator();

			for (int pct : {25, 50, 100, 200, 400}) {
				zoomMenu.addAction(QString("%1%").arg(pct), this, [this, pct]{ if (preview_) preview_->zoomToPercent(pct); });
			}

			zoomMenu.addSeparator();
			zoomMenu.addAction("Reset (100%)", this, [this]{ if (zoomResetAction_) zoomResetAction_->trigger(); });

			zoomMenu.exec(zoomStatusLabel_->mapToGlobal(QPoint(0, -zoomMenu.sizeHint().height())));

			return true;
		}
	}

	// Cursor status label handler (toggle unit display)
	if (obj == cursorStatusLabel_ && event && event->type() == QEvent::MouseButtonPress) {

		auto *me = static_cast<QMouseEvent *>(event);

		if (me->button() == Qt::LeftButton) {

			// Toggle unit display
			setDocumentUnits((documentUnits_ == DocumentUnits::Millimeters) ? DocumentUnits::Inches : DocumentUnits::Millimeters);

			return true;
		}
	}

	// Selection status label handler
	if (obj == selectionStatusLabel_ && event && event->type() == QEvent::MouseButtonPress) {

		auto *me = static_cast<QMouseEvent *>(event);

		if (me->button() == Qt::LeftButton) {

			if (zoomFitAction_) zoomFitAction_->trigger();

			return true;
		}
	}

	// Selection status label tooltip handler
	if (obj == selectionStatusLabel_ && event && event->type() == QEvent::ToolTip) {
		const QPoint gp = selectionStatusLabel_->mapToGlobal(QPoint(0, selectionStatusLabel_->height() + 6));
		QToolTip::showText(gp, selectionStatusLabel_->toolTip(), selectionStatusLabel_);
		return true;
	}

	// Ruler update: resize, zoom (wheel), and any repaint that may come from transform changes.
	const bool isViewportObj = (preview_ && obj == preview_->viewport());
	const bool isViewObj = (preview_ && obj == preview_);
	const QEvent::Type t = event ? event->type() : QEvent::None;

	const bool wantRulerUpdate =
		(isViewportObj && (t == QEvent::Resize || t == QEvent::Paint || t == QEvent::Wheel)) ||
		(isViewObj && (t == QEvent::Wheel));

	if (preview_ && wantRulerUpdate) {

		auto hRuler = findChild<RulerWidget*>("hRuler");
		auto vRuler = findChild<RulerWidget*>("vRuler");

		if (hRuler && vRuler) {

			const QTransform vt = preview_->viewportTransform();
			double pxPerMmX = std::abs(vt.m11());
			double pxPerMmY = std::abs(vt.m22());

			QPointF sceneAtTopLeft = preview_->mapToScene(QPoint(0,0));
			double gridStep = preview_->gridStep();

			double unitToMm = 1.0;
			QString unitName = "mm";

			if (documentUnits_ == DocumentUnits::Inches) {
				unitToMm = 25.4;
				unitName = "in";
			}

			double pxPerUnitX = pxPerMmX * unitToMm;
			double pxPerUnitY = pxPerMmY * unitToMm;

			hRuler->setProperty("sceneAtTopLeft", sceneAtTopLeft.x() / unitToMm);
			vRuler->setProperty("sceneAtTopLeft", sceneAtTopLeft.y() / unitToMm);

			hRuler->setProperty("gridStep", gridStep / unitToMm);
			vRuler->setProperty("gridStep", gridStep / unitToMm);

			hRuler->setProperty("unitName", unitName);
			vRuler->setProperty("unitName", unitName);

			hRuler->setTransform(vt);
			vRuler->setTransform(vt);

			hRuler->setScale(pxPerUnitX);
			vRuler->setScale(pxPerUnitY);

			hRuler->setOrigin(0);
			vRuler->setOrigin(0);

			hRuler->setLength(preview_->viewport()->width());
			vRuler->setLength(preview_->viewport()->height());
		}
	}

	// Update cursor position display while mouse moves over viewport
	if (preview_ && isViewportObj) {

		if (t == QEvent::MouseMove) {

			auto *me = static_cast<QMouseEvent *>(event);
			updateCursorStatus(preview_->mapToScene(me->pos()), true);

		} else if (t == QEvent::Leave) {

			updateCursorStatus(QPointF(), false);
		}
	}

	// Boolean preview event handling (left compartment Btn_ and top toolbar Button_)
	const bool isBoolButton = (obj == boolUnionButton_ || obj == boolSubtractButton_ || obj == boolIntersectButton_
							|| obj == boolUnionBtn_ || obj == boolSubtractBtn_ || obj == boolIntersectBtn_);

	if (isBoolButton) {

		if (event->type() == QEvent::Enter || event->type() == QEvent::HoverEnter || event->type() == QEvent::HoverMove) {

			if (obj == boolUnionButton_ || obj == boolUnionBtn_) {
				updateBooleanPreview(BooleanOp::Union);
			} else if (obj == boolSubtractButton_ || obj == boolSubtractBtn_) {
				updateBooleanPreview(BooleanOp::Subtract);
			} else if (obj == boolIntersectButton_ || obj == boolIntersectBtn_) {
				updateBooleanPreview(BooleanOp::Intersect);
			}

		} else if (event->type() == QEvent::Leave || event->type() == QEvent::HoverLeave) {

			if (preview_) {
				preview_->clearExternalPreview(nullptr, QStringLiteral("boolean"));
			}
		}
	}

	// Layer swatch hover preview and drag/reorder handling
	if (layerSwatchHoverMap_.contains(obj)) {

		const int idx = layerSwatchHoverMap_.value(obj, -1);

		if (event->type() == QEvent::Enter || event->type() == QEvent::HoverEnter || event->type() == QEvent::HoverMove) {

			if (idx >= 0) {
				showLayerHoverPreview(idx);
			}

		} else if (event->type() == QEvent::Leave || event->type() == QEvent::HoverLeave) {

			clearLayerHoverPreview();
		}

		// Drag reorder + long press handling
		if (event->type() == QEvent::MouseButtonPress) {

			auto *me = static_cast<QMouseEvent *>(event);

			if (me->button() == Qt::LeftButton) {

				layerSwatchDragStartPos_ = me->globalPosition().toPoint();
				layerSwatchDragIndex_ = idx;
				layerSwatchDragging_ = false;
				layerSwatchLongPressTriggered_.remove(obj);

				QTimer *t = layerSwatchLongPressTimers_.value(obj, nullptr);

				if (!t) {

					t = new QTimer(this);
					t->setSingleShot(true);
					layerSwatchLongPressTimers_.insert(obj, t);
				}

				t->stop();

				connect(t, &QTimer::timeout, this, [this, obj, idx] {

					if (idx < 0) return;
					if (!structuredDoc_.has_value() || idx >= structuredDoc_->layers.size()) return;
					if (layerSwatchDragging_) return;

					layerSwatchLongPressTriggered_.insert(obj);

					QMenu menu(this);

					auto *visAct = menu.addAction("Visible");
					visAct->setCheckable(true);
					visAct->setChecked(structuredDoc_->layers[idx].visible);

					auto *lockAct = menu.addAction("Locked");
					lockAct->setCheckable(true);
					lockAct->setChecked(structuredDoc_->layers[idx].locked);

					QAction *chosen = menu.exec(QCursor::pos());

					if (!chosen) return;

					if (chosen == visAct) setLayerVisibility(idx, visAct->isChecked());
					if (chosen == lockAct) setLayerLocked(idx, lockAct->isChecked());
				});

				t->start(500);
			}
		}

		// Drag motion and release
		if (event->type() == QEvent::MouseMove) {

			auto *me = static_cast<QMouseEvent *>(event);

			if (me->buttons() & Qt::LeftButton) {

				const int dragDistance = (me->globalPosition().toPoint() - layerSwatchDragStartPos_).manhattanLength();

				if (dragDistance > 12 && !layerSwatchLongPressTriggered_.contains(obj)) {

					layerSwatchDragging_ = true;

					// Lazily create drag ghost (colored swatch that follows cursor)
					if (!layerSwatchDragHint_) {
						layerSwatchDragHint_ = new QLabel(this);
						layerSwatchDragHint_->setAttribute(Qt::WA_TransparentForMouseEvents);
						layerSwatchDragHint_->setAlignment(Qt::AlignCenter);
					}
					// Lazily create drop indicator (thin line showing insertion point)
					if (!layerSwatchDropIndicator_) {
						layerSwatchDropIndicator_ = new QWidget(this);
						layerSwatchDropIndicator_->setAttribute(Qt::WA_TransparentForMouseEvents);
						layerSwatchDropIndicator_->setFixedHeight(3);
						layerSwatchDropIndicator_->setStyleSheet(
							QStringLiteral("background: qlineargradient(x1:0, y1:0, x2:1, y2:0, "
							"stop:0 transparent, stop:0.15 rgba(64,180,255,0.9), "
							"stop:0.85 rgba(64,180,255,0.9), stop:1 transparent); "
							"border-radius: 1px;"));
					}
					// Style the ghost with the dragged layer's color
					if (structuredDoc_.has_value() && layerSwatchDragIndex_ >= 0 &&
						layerSwatchDragIndex_ < structuredDoc_->layers.size()) {
						const auto &layer = structuredDoc_->layers[layerSwatchDragIndex_];
						const QString name = layer.name.trimmed().isEmpty()
							? QString("Layer %1").arg(layerSwatchDragIndex_ + 1) : layer.name;
						layerSwatchDragHint_->setText(name);
						layerSwatchDragHint_->setStyleSheet(
							QString("background: %1; color: %2; border: 2px solid rgba(255,255,255,0.7); "
							"border-radius: 6px; padding: 2px 8px; font-size: 10px; font-weight: 600;")
							.arg(layer.color.name())
							.arg(layer.color.lightnessF() > 0.6 ? "black" : "white"));
						layerSwatchDragHint_->adjustSize();
					}
				}

				if (layerSwatchDragging_) {
					// Move ghost near cursor
					if (layerSwatchDragHint_) {
						const QPoint local = mapFromGlobal(me->globalPosition().toPoint());
						layerSwatchDragHint_->move(local + QPoint(14, -layerSwatchDragHint_->height() / 2));
						layerSwatchDragHint_->show();
						layerSwatchDragHint_->raise();
					}
					// Show drop indicator at target position
					int targetIdx = computeLayerReorderTargetIndex(me->globalPosition().toPoint());
					if (targetIdx >= 0 && layerPaletteBar_ && !layerPaletteActions_.isEmpty() && layerSwatchDropIndicator_) {
						// Position the indicator between swatches
						int indicatorY = 0;
						QWidget *refWidget = nullptr;
						if (targetIdx <= 0) {
							refWidget = layerPaletteBar_->widgetForAction(layerPaletteActions_.first());
							if (refWidget) indicatorY = refWidget->mapToGlobal(QPoint(0, 0)).y() - 2;
						} else if (targetIdx >= layerPaletteActions_.size()) {
							refWidget = layerPaletteBar_->widgetForAction(layerPaletteActions_.last());
							if (refWidget) indicatorY = refWidget->mapToGlobal(QPoint(0, refWidget->height())).y() - 1;
						} else {
							refWidget = layerPaletteBar_->widgetForAction(layerPaletteActions_[targetIdx]);
							if (refWidget) indicatorY = refWidget->mapToGlobal(QPoint(0, 0)).y() - 2;
						}
						if (refWidget) {
							const QPoint localInd = mapFromGlobal(QPoint(refWidget->mapToGlobal(QPoint(0, 0)).x(), indicatorY));
							layerSwatchDropIndicator_->setFixedWidth(refWidget->width());
							layerSwatchDropIndicator_->move(localInd);
							layerSwatchDropIndicator_->show();
							layerSwatchDropIndicator_->raise();
						}
					}
					// Dim the source swatch
					auto *srcWidget = qobject_cast<QWidget *>(obj);
					if (srcWidget) srcWidget->setWindowOpacity(0.4);
				}
			}
		}

		if (event->type() == QEvent::MouseButtonRelease) {

			auto *me = static_cast<QMouseEvent *>(event);

			if (me->button() == Qt::LeftButton) {

				// Stop long-press timer on release to prevent menu from appearing
				QTimer *t = layerSwatchLongPressTimers_.value(obj, nullptr);
				if (t) {
					t->stop();
				}

				if (layerSwatchDragging_) {

					// Compute target position based on cursor
					int targetIdx = computeLayerReorderTargetIndex(me->globalPosition().toPoint());

					if (targetIdx >= 0 && targetIdx != layerSwatchDragIndex_) {
						reorderLayersByMove(layerSwatchDragIndex_, targetIdx);
					}
				}

				if (layerSwatchDragHint_) {
					layerSwatchDragHint_->hide();
				}
				if (layerSwatchDropIndicator_) {
					layerSwatchDropIndicator_->hide();
				}
				// Restore source swatch opacity
				auto *srcWidget = qobject_cast<QWidget *>(obj);
				if (srcWidget) srcWidget->setWindowOpacity(1.0);

#ifdef Q_OS_ANDROID
				// On Android, handle ALL simple taps here and consume the event.
				if (!layerSwatchDragging_) {
					activeLayerIndex_ = idx;
					// Show the layers table if hidden
					if (layersDock_ && !layersDock_->isVisible()) {
						layersDock_->setVisible(true);
					}
					if (layersTable_) {
						const QSignalBlocker tb(layersTable_);
						layersTable_->setCurrentCell(idx, 0);
					}
					if (operationsTable_) {
						const QSignalBlocker tb(operationsTable_);
						operationsTable_->setCurrentCell(idx, 0);
					}
					selectAllShapesInLayer(idx);
					// Update checked state visually
					for (int ai = 0; ai < layerPaletteActions_.size(); ++ai) {
						layerPaletteActions_[ai]->setChecked(ai == idx);
					}
					layerSwatchDragIndex_ = -1;
					layerSwatchDragging_ = false;
					return true;  // Consume
				}
#endif

				layerSwatchDragIndex_ = -1;
				layerSwatchDragging_ = false;
			}
		}
	}

	// Hint label for layer toolbar buttons
	if (layerPaletteHintLabel_) {

		auto setHint = [this](const QString &text) {

			if (!layerPaletteHintLabel_) return;

			layerPaletteHintLabel_->setText(text);
			layerPaletteHintLabel_->setVisible(!text.isEmpty());
		};

		if (obj == addLayerButton_) {

			if (event->type() == QEvent::Enter || event->type() == QEvent::HoverEnter) setHint("Add layer");
			if (event->type() == QEvent::Leave || event->type() == QEvent::HoverLeave) setHint(QString());
		}

		if (obj == deleteLayerButton_) {

			if (event->type() == QEvent::Enter || event->type() == QEvent::HoverEnter) setHint("Delete layer");
			if (event->type() == QEvent::Leave || event->type() == QEvent::HoverLeave) setHint(QString());
		}

		if (auto *btn = qobject_cast<QToolButton *>(obj)) {

			if (btn->toolTip().contains("Layer actions")) {

				if (event->type() == QEvent::Enter || event->type() == QEvent::HoverEnter) setHint("Layer actions");
				if (event->type() == QEvent::Leave || event->type() == QEvent::HoverLeave) setHint(QString());
			}
		}
	}

	return QMainWindow::eventFilter(obj, event);
}


// ============================================================================
// WINDOW EVENT HANDLERS
// ============================================================================

void MainWindow::closeEvent(QCloseEvent *event) {

	autosave_helpers::logAppEvent("MainWindow closeEvent triggered");

	if (!maybeSaveAllTabs()) {

		autosave_helpers::logAppEvent("MainWindow closeEvent ignored (unsaved changes)");
		event->ignore();
		return;
	}

	saveWindowStateToSettings();

	// Save auxiliary I/O settings
	if (auxiliaryManager_) {
		QSettings s;
		auxiliaryManager_->saveSettings(s);
	}

	autosave_helpers::logAppEvent("MainWindow closeEvent accepted");
	event->accept();
}


#if !defined(__ANDROID__) && !defined(Q_OS_IOS)
// Frameless window dragging — drag the window by clicking the top strip
// (above the canvas area) or any empty area.
static constexpr int kDragStripHeight = 36; // px from top of window

void MainWindow::mousePressEvent(QMouseEvent *event) {
	if (!(windowFlags() & Qt::FramelessWindowHint)) {
		QMainWindow::mousePressEvent(event);
		return;
	}

	if (event->button() == Qt::LeftButton && event->pos().y() <= kDragStripHeight) {
		// Only start drag if the click isn't on an interactive child widget
		QWidget *child = childAt(event->pos());
		if (!child || child == this || qobject_cast<QMenuBar *>(child)) {
			framelessDragging_ = true;
			framelessDragStartPos_ = event->globalPosition().toPoint() - frameGeometry().topLeft();
			event->accept();
			return;
		}
	}
	QMainWindow::mousePressEvent(event);
}

void MainWindow::mouseMoveEvent(QMouseEvent *event) {
	if (!(windowFlags() & Qt::FramelessWindowHint)) {
		QMainWindow::mouseMoveEvent(event);
		return;
	}

	if (framelessDragging_) {
		if (isMaximized()) {
			// Un-maximize first, then drag from proportional position
			const double ratio = static_cast<double>(event->pos().x()) / width();
			showNormal();
			const int newX = static_cast<int>(ratio * width());
			framelessDragStartPos_ = QPoint(newX, event->pos().y());
		}
		move(event->globalPosition().toPoint() - framelessDragStartPos_);
		event->accept();
		return;
	}
	QMainWindow::mouseMoveEvent(event);
}

void MainWindow::mouseReleaseEvent(QMouseEvent *event) {
	if (event->button() == Qt::LeftButton && framelessDragging_) {
		framelessDragging_ = false;
		event->accept();
		return;
	}
	QMainWindow::mouseReleaseEvent(event);
}

void MainWindow::mouseDoubleClickEvent(QMouseEvent *event) {
	if (!(windowFlags() & Qt::FramelessWindowHint)) {
		QMainWindow::mouseDoubleClickEvent(event);
		return;
	}

	if (event->button() == Qt::LeftButton && event->pos().y() <= kDragStripHeight) {
		QWidget *child = childAt(event->pos());
		if (!child || child == this || qobject_cast<QMenuBar *>(child)) {
			if (isMaximized())
				showNormal();
			else
				showMaximized();
			event->accept();
			return;
		}
	}
	QMainWindow::mouseDoubleClickEvent(event);
}
#endif // !ANDROID && !IOS


void MainWindow::resizeEvent(QResizeEvent *event) {

	QMainWindow::resizeEvent(event);

	QTimer::singleShot(0, this, [this]() {
		sanitizeWindowGeometryForCurrentScreen(false);
		ensurePanelsVisible();
		repositionCanvasOverlays();

		// Reposition selection overlay (bottom-right above Process Job button)
		if (selectionOverlay_ && selectionOverlay_->isVisible() && canvasContainer_) {
			static constexpr int kOverlayWidth  = 260;
			static constexpr int kMarginRight   = 36;
			static constexpr int kMarginBottom  = 36 + 36 + 10;
			const int overlayH = selectionOverlay_->height();
			const int x = canvasContainer_->width()  - kOverlayWidth - kMarginRight;
			const int y = canvasContainer_->height() - overlayH      - kMarginBottom;
			selectionOverlay_->move(std::max(8, x), std::max(8, y));
			selectionOverlay_->raise();
		}

		// Reposition raster overrides overlay (above selectionOverlay_)
		if (rasterOverridesOverlay_ && rasterOverridesOverlay_->isVisible() && canvasContainer_) {
			static constexpr int kOverlayWidth  = 260;
			static constexpr int kMarginRight   = 36;
			static constexpr int kMarginBottom  = 36 + 36 + 10;
			static constexpr int kGap           = 6;

			const int selH = (selectionOverlay_ && selectionOverlay_->isVisible())
				? selectionOverlay_->height() : 0;
			const int rh = rasterOverridesOverlay_->height();
			const int x  = canvasContainer_->width()  - kOverlayWidth - kMarginRight;
			const int y  = canvasContainer_->height() - rh - kMarginBottom
				- (selH > 0 ? selH + kGap : 0);
			rasterOverridesOverlay_->move(std::max(8, x), std::max(8, y));
			rasterOverridesOverlay_->raise();
		}

		if (!projectTabsOverlay_) return;

		const int mobileTabsNudgeX =
#if defined(__ANDROID__) || defined(Q_OS_IOS)
			16;
#else
			0;
#endif
		int tx = 8;
		int ty = 8;
		QWidget *parent = projectTabsOverlay_->parentWidget();
		if (parent == canvasContainer_) {
			if (leftToolCompartmentContainer_ && leftToolCompartmentContainer_->isVisible()
				&& leftToolCompartmentContainer_->parentWidget() == canvasContainer_) {
				tx = leftToolCompartmentContainer_->x() + leftToolCompartmentContainer_->width() + 10 + mobileTabsNudgeX;
			} else if (vRuler_ && vRuler_->isVisible()) {
				tx = vRuler_->width() + 10 + mobileTabsNudgeX;
			}
			if (hRuler_ && hRuler_->isVisible()) {
				ty = hRuler_->height() + 4;
			}
		} else if (parent == designCanvas3dContainer_) {
			tx = 8;
			ty = 8;
		}

		if (compartmentManager_ && parent == canvasContainer_) {
			compartmentManager_->setCompartmentPosition(QStringLiteral("ProjectTabs"), QPointF(tx, ty), true);
		} else {
			projectTabsOverlay_->move(tx, ty);
		}
		projectTabsOverlay_->raise();
	});
}


void MainWindow::changeEvent(QEvent *event) {

	QMainWindow::changeEvent(event);

	if (event && event->type() == QEvent::WindowStateChange) {

		QTimer::singleShot(0, this, [this]() {
			sanitizeWindowGeometryForCurrentScreen(false);
			ensurePanelsVisible();
		});
	}
}


void MainWindow::dragEnterEvent(QDragEnterEvent *event) {

	// Accept image files dragged onto the window
	if (event->mimeData()->hasUrls() || event->mimeData()->hasFormat("image/png") || event->mimeData()->hasFormat("image/jpeg")) {
		event->acceptProposedAction();
	} else if (event->mimeData()->hasFormat("application/x-axisglam-catalog-item")) {
		event->acceptProposedAction();
	} else if (event->mimeData()->hasText()) {
		event->acceptProposedAction();
	}
}


void MainWindow::dragMoveEvent(QDragMoveEvent *event) {

	event->acceptProposedAction();
}


void MainWindow::dropEvent(QDropEvent *event) {

	// Handle dropped files with smart type routing
	const auto mimeData = event->mimeData();

	if (mimeData->hasFormat("application/x-axisglam-catalog-item")) {
		const QByteArray payload = mimeData->data("application/x-axisglam-catalog-item");
		QJsonParseError parseError;
		const QJsonDocument doc = QJsonDocument::fromJson(payload, &parseError);
		if (parseError.error == QJsonParseError::NoError && doc.isObject()) {
			installCatalogAsset(doc.object());
			event->acceptProposedAction();
			return;
		}
	}

	if (mimeData->hasUrls()) {
		for (const QUrl &url : mimeData->urls()) {
			const QString filePath = url.toLocalFile();
			if (filePath.isEmpty())
				continue;
			const QString ext = QFileInfo(filePath).suffix().trimmed().toLower();

			// Route by file type
			if (ext == QStringLiteral("laserapp") || ext == QStringLiteral("axisglam") || ext == QStringLiteral("svg")
				|| ext == QStringLiteral("dxf") || ext == QStringLiteral("lbrn")
				|| ext == QStringLiteral("lbrn2") || ext == QStringLiteral("xcs")
				|| ext == QStringLiteral("plt") || ext == QStringLiteral("hpgl")
				|| ext == QStringLiteral("pdf") || ext == QStringLiteral("ai")
				|| ext == QStringLiteral("eps")) {
				// Vector/project files → open in new tab via standard file loader
				openFileInNewTab(filePath);
			} else {
				// Images (png, jpg, bmp, etc.) → import into current document
#ifdef QT_DEBUG
				qDebug() << "[DragDrop] Image dropped:" << filePath;
#endif
				importImageAtPath(filePath);
			}
		}
		event->acceptProposedAction();
		return;
	}

	if (mimeData->hasText()) {
		const QString text = mimeData->text().trimmed();
		if (text.startsWith(QStringLiteral("http://"), Qt::CaseInsensitive)
			|| text.startsWith(QStringLiteral("https://"), Qt::CaseInsensitive)) {
			QJsonObject asset;
			asset.insert(QStringLiteral("secure_url"), text);
			installCatalogAsset(asset);
			event->acceptProposedAction();
			return;
		}
	}
}


void MainWindow::keyPressEvent(QKeyEvent *event) {

	// Check for Esc key to exit framing mode
	if (event->key() == Qt::Key_Escape && framingModeActive_) {
		exitFramingMode();
		event->accept();
		return;
	}

	// Check for F7 while in framing mode to toggle off
	if (event->key() == Qt::Key_F7 && framingModeActive_) {
		exitFramingMode();
		event->accept();
		return;
	}

	if (event->key() == Qt::Key_Escape) {

		// Close active generator overlay on ESC
		if (activeGeneratorOverlay_ && activeGeneratorOverlay_->isActive()) {
			activeGeneratorOverlay_->deactivate();
			activeGeneratorOverlay_ = nullptr;
			event->accept();
			return;
		}

		// Close polygon overlay on ESC
		if (polygonToolActive_) {
			hidePolygonOverlay();
			event->accept();
			return;
		}

		// Close text tool overlay on ESC
		if (textToolActive_) {
			hideTextToolOverlay();
			event->accept();
			return;
		}
	}

	// Enter commits active overlay
	if ((event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter)
		&& event->modifiers() == Qt::NoModifier) {
		if (activeGeneratorOverlay_ && activeGeneratorOverlay_->isActive()) {
			activeGeneratorOverlay_->commitAndClose();
			activeGeneratorOverlay_ = nullptr;
			event->accept();
			return;
		}
		if (polygonToolActive_) {
			commitPolygonFromOverlay();
			event->accept();
			return;
		}
	}

	QMainWindow::keyPressEvent(event);
}


// ============================================================================
// WINDOW STATE PERSISTENCE
// ============================================================================

void MainWindow::saveWindowStateToSettings() {
	// Geometry save is intentionally disabled.  The app always launches
	// maximized and restoreGeometry() corrupts the maximized frame on
	// Windows.  Nothing to save or restore.
}


bool MainWindow::restoreWindowStateFromSettings() {

	QSettings s;

	// Clear stale saved geometry/state — we always launch maximized and
	// let the window manager compute correct bounds.  Restoring saved
	// geometry via restoreGeometry() corrupts maximized frame bounds on
	// Windows, pushing the bottom under the taskbar.
	s.remove(QStringLiteral("MainWindow/geometry"));
	s.remove(QStringLiteral("MainWindow/state"));

	bool ok = false;

	// Do NOT call restoreGeometry().  The app always launches maximized via
	// showMaximized() in main_new.cpp.  restoreGeometry() internally calls
	// setWindowState() and setGeometry() which corrupt the maximized frame
	// bounds on Windows, pushing the bottom of the window under the taskbar.
	// Just let the window manager handle it.

#if !defined(__ANDROID__) && !defined(Q_OS_IOS)
	if (isFullScreen()) {
		setWindowState(windowState() & ~Qt::WindowFullScreen);
	}
#endif

	// Don't restore toolbar state - use fresh layout from createToolbar()
	// if (!state.isEmpty()) {
	// 	ok = restoreState(state) || ok;
	// }

	return ok;
}

void MainWindow::sanitizeWindowGeometryForCurrentScreen(bool enforceMinimumSize) {
	if (isMinimized() || isFullScreen()) {
		return;
	}

	QScreen *screen = nullptr;
	if (windowHandle() && windowHandle()->screen()) {
		screen = windowHandle()->screen();
	}
	if (!screen) {
		screen = QGuiApplication::screenAt(frameGeometry().center());
	}
	if (!screen) {
		screen = QGuiApplication::primaryScreen();
	}
	if (!screen) {
		return;
	}

	const QRect available = screen->availableGeometry();

#if !defined(__ANDROID__) && !defined(Q_OS_IOS)
	// Guard against ANY non-normal window state. isMaximized() can return false
	// during a transient resize/changeEvent cycle even when the WM considers the
	// window maximized. Checking windowState() directly is authoritative.
	const Qt::WindowStates ws = windowState();
	if (ws & Qt::WindowFullScreen) {
		return;
	}
	if (ws & Qt::WindowMaximized) {
		// Never call setGeometry() on a maximized window — the WM controls geometry.
		// Do not call showNormal()/showMaximized() here either; that causes a visible
		// grow/shrink flash on every resize event. The root geometry corruption has been
		// fixed by not adding hidden docks to the bottom area in applyDefaultDockLayout.
		return;
	}
#endif

	QRect g = geometry();
	if (!g.isValid()) {
		g = available;
	}

	bool intersectsAnyScreen = false;
	for (QScreen *s : QGuiApplication::screens()) {
		if (s && g.intersects(s->availableGeometry())) {
			intersectsAnyScreen = true;
			break;
		}
	}
	if (!intersectsAnyScreen) {
		g.moveTopLeft(available.topLeft() + QPoint(24, 24));
	}

	const int minWidthPx = qMin(available.width(), qMax(900, (available.width() * 55) / 100));
	const int minHeightPx = qMin(available.height(), qMax(620, (available.height() * 55) / 100));
	if (enforceMinimumSize || g.width() < minWidthPx || g.height() < minHeightPx) {
		g.setWidth(qMax(g.width(), minWidthPx));
		g.setHeight(qMax(g.height(), minHeightPx));
	}

	g.setWidth(qMin(g.width(), available.width()));
	g.setHeight(qMin(g.height(), available.height()));

	const int maxX = qMax(available.left(), available.right() - g.width() + 1);
	const int maxY = qMax(available.top(), available.bottom() - g.height() + 1);
	g.moveLeft(qBound(available.left(), g.left(), maxX));
	g.moveTop(qBound(available.top(), g.top(), maxY));

	if (g != geometry()) {
		setGeometry(g);
	}
}


void MainWindow::clearWindowStateInSettings(bool clearGeometry, bool clearDockState) {

	QSettings s;

	if (clearGeometry) s.remove(QStringLiteral("MainWindow/geometry"));
	if (clearDockState) s.remove(QStringLiteral("MainWindow/state"));
}


// ============================================================================
// DOCK LAYOUT MANAGEMENT
// ============================================================================

void MainWindow::applyDefaultDockLayout() {

	if (!operationsDock_) {
		return;
	}

	layersDock_->setVisible(false);

	// NOTE: Do NOT call operationsDock_->setVisible(true) here. Briefly making
	// a right-area dock visible before hiding it forces Qt's dock layout engine
	// to recalculate QMainWindow's internal crect to accommodate the dock's
	// minimum height, corrupting it to a value larger than availableGeometry().
	// This causes the window to physically extend behind the taskbar.

	if (materialsDock_) materialsDock_->setVisible(false);  // Hidden by default
	if (transformDock_) transformDock_->setVisible(false);
	if (grblConnectionDock_) grblConnectionDock_->setVisible(false);
	if (grblMovementDock_) grblMovementDock_->setVisible(false);
	if (grblQueueDock_) grblQueueDock_->setVisible(false);
	if (grblConsoleDock_) grblConsoleDock_->setVisible(false);
	if (cameraDock_) cameraDock_->setVisible(false);
	if (toggleCameraDockAction_) {
		QSignalBlocker b(toggleCameraDockAction_);
		toggleCameraDockAction_->setChecked(false);
	}
	if (materialPreviewDock_) materialPreviewDock_->setVisible(false);
	if (shapeLibraryDock_) shapeLibraryDock_->setVisible(false);

	// operationsDock_ and transformDock_ are already registered in their creation functions
	// (hidden before addDockWidget — see createOperationsDock / createTransformDock).
	// Only tabify here so they share a tab group when the user first shows them.
	if (transformDock_) {
		tabifyDockWidget(operationsDock_, transformDock_);
	}

	// NOTE: Bottom-area GRBL docks (grblQueueDock_, grblConsoleDock_, grblConnectionDock_,
	// grblMovementDock_) and materialPreviewDock_ are NOT added here. Adding hidden docks
	// to the bottom dock area corrupts QMainWindow's internal geometry tracking, causing
	// the window to extend behind the taskbar. These docks are added to the bottom area
	// on-demand in mainwindow_docks_grbl.cpp when the user first enables machine control.

	if (grblConnectionDock_) grblConnectionDock_->raise();

	if (toggleOperationsDockAction_) toggleOperationsDockAction_->setChecked(true);

	if (toggleMaterialsDockAction_) toggleMaterialsDockAction_->setChecked(materialsLibraryCompartment_ && materialsLibraryCompartment_->isVisible());

	forceHideMaterialsDock();

	syncDockToggleActionsFromVisibility();
}

void MainWindow::registerDockForLayoutSafety(QDockWidget *dock, int preferredSideWidth) {
	if (!dock) {
		return;
	}
	if (dock->property("axisDockSafetyRegistered").toBool()) {
		return;
	}

	dock->setProperty("axisDockSafetyRegistered", true);
	dock->setProperty("axisPreferredSideWidth", qMax(280, preferredSideWidth));

	connect(dock, &QDockWidget::visibilityChanged, this, [this, dock](bool visible) {
		if (visible) {
			enforceDockLayoutSafety(dock);
		}
	});
	connect(dock, &QDockWidget::topLevelChanged, this, [this, dock](bool) {
		enforceDockLayoutSafety(dock);
	});
	connect(dock, &QDockWidget::dockLocationChanged, this,
		[this, dock](Qt::DockWidgetArea) {
			enforceDockLayoutSafety(dock);
		});

	enforceDockLayoutSafety(dock);
}

QVector<QDockWidget *> MainWindow::dockWidgetsForLayoutSafety() const {
	QVector<QDockWidget *> docks;
	const QList<QDockWidget *> all = findChildren<QDockWidget *>();
	for (QDockWidget *dock : all) {
		if (dock) {
			docks.push_back(dock);
		}
	}
	return docks;
}

void MainWindow::enforceDockLayoutSafety(QDockWidget *triggerDock) {
	Q_UNUSED(triggerDock)
	if (isMinimized()) {
		return;
	}

	QScreen *screen = nullptr;
	if (windowHandle() && windowHandle()->screen()) {
		screen = windowHandle()->screen();
	}
	if (!screen) {
		screen = QGuiApplication::primaryScreen();
	}
	if (!screen) {
		return;
	}

	const QRect available = screen->availableGeometry();
	const int maxSideWidth = qMax(320, (available.width() * 45) / 100);
	const int hardMaxBottomHeight = qMax(180, (available.height() * 50) / 100);

	QList<QDockWidget *> sideDocks;
	QList<int> sideWidths;

	for (QDockWidget *dock : dockWidgetsForLayoutSafety()) {
		if (!dock) {
			continue;
		}

		if (dock->isFloating()) {
			QRect fixed = dock->geometry();
			if (!fixed.isValid()) {
				fixed = QRect(available.topLeft() + QPoint(24, 24), QSize(420, 300));
			}

			fixed.setWidth(qMin(fixed.width(), qMax(320, available.width() - 32)));
			fixed.setHeight(qMin(fixed.height(), qMax(200, available.height() - 32)));

			if (!fixed.intersects(available)) {
				fixed.moveTopLeft(available.topLeft() + QPoint(24, 24));
			}

			const int maxX = qMax(available.left(), available.right() - fixed.width() + 1);
			const int maxY = qMax(available.top(), available.bottom() - fixed.height() + 1);
			fixed.moveLeft(qBound(available.left(), fixed.left(), maxX));
			fixed.moveTop(qBound(available.top(), fixed.top(), maxY));

			if (fixed != dock->geometry()) {
				dock->setGeometry(fixed);
			}
			continue;
		}

		const Qt::DockWidgetArea area = dockWidgetArea(dock);
		QWidget *dockContent = dock->widget();

		if (area == Qt::LeftDockWidgetArea || area == Qt::RightDockWidgetArea) {
			const int preferred = qBound(
				280,
				dock->property("axisPreferredSideWidth").toInt() > 0
					? dock->property("axisPreferredSideWidth").toInt()
					: 380,
				maxSideWidth);

			dock->setMinimumWidth(260);
			dock->setMaximumWidth(maxSideWidth);
			dock->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
			if (dockContent) {
				dockContent->setMinimumHeight(0);
				dockContent->setMaximumHeight(QWIDGETSIZE_MAX);
				dockContent->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Ignored);
			}

			if (dock->isVisible()) {
				sideDocks.push_back(dock);
				sideWidths.push_back(preferred);
			}
		} else if (area == Qt::BottomDockWidgetArea) {
			dock->setMaximumHeight(hardMaxBottomHeight);
			if (dockContent) {
				dockContent->setMaximumHeight(QWIDGETSIZE_MAX);
				dockContent->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
			}
		}
	}

	if (!sideDocks.isEmpty()) {
		resizeDocks(sideDocks, sideWidths, Qt::Horizontal);
	}
}


void MainWindow::repositionCanvasOverlays() {
	if (!canvasContainer_) return;
	const int cw = canvasContainer_->width();
	const int ch = canvasContainer_->height();
	if (cw < 1 || ch < 1) return;

	// Left inset (right edge of the left tool compartment)
	int leftInset = 8;
	if (leftToolCompartmentContainer_ && leftToolCompartmentContainer_->isVisible()
		&& leftToolCompartmentContainer_->parentWidget() == canvasContainer_) {
		leftInset = leftToolCompartmentContainer_->geometry().right() + 4;
	}

	// AI tools compartment: left side, vertically centered
	if (aiToolsCompartment_ && aiToolsCompartment_->parentWidget() == canvasContainer_) {
		aiToolsCompartment_->adjustSize();
		const int ah = aiToolsCompartment_->sizeHint().height();
		const int ay = std::max(8, (ch - ah) / 2);
		aiToolsCompartment_->move(leftInset, ay);
		if (aiToolsCompartment_->isVisible()) aiToolsCompartment_->raise();
	}

	// Raster compartment: bottom-left
	if (rasterCompartment_ && rasterCompartment_->parentWidget() == canvasContainer_) {
		rasterCompartment_->adjustSize();
		const int rh = rasterCompartment_->height();
		const int ry = std::max(8, ch - rh - 8);
		rasterCompartment_->move(leftInset, ry);
		if (rasterCompartment_->isVisible()) rasterCompartment_->raise();
	}

	// Layers dock: bottom-left, stacked above the layer palette swatch bar.
	// Use the swatch bar's actual position when available (it may be managed by
	// compartmentManager and thus not at the computed bottom edge yet).
	if (layersDock_ && layersDock_->parentWidget() == canvasContainer_) {
		layersDock_->adjustSize();
		const int lh = layersDock_->height();
		int paletteTop = ch - 8; // fallback: near bottom
		if (layerPaletteOverlay_
		    && layerPaletteOverlay_->isVisible()
		    && layerPaletteOverlay_->parentWidget() == canvasContainer_) {
			const int py = layerPaletteOverlay_->y();
			const int ph = layerPaletteOverlay_->height();
			if (py > 40) {
				// swatch bar has been given a real position — sit just above it
				paletteTop = py;
			} else {
				// not yet positioned — estimate from height
				paletteTop = ch - ph - 12;
			}
		}
		const int ly = std::max(8, paletteTop - lh - 8);
		layersDock_->move(leftInset, ly);
		if (layersDock_->isVisible()) layersDock_->raise();
	}

	// Raster settings dock: bottom-right
	if (rasterSettingsDock_ && rasterSettingsDock_->parentWidget() == canvasContainer_) {
		rasterSettingsDock_->adjustSize();
		const int sw = rasterSettingsDock_->width();
		const int sh = rasterSettingsDock_->height();
		const int sx = std::max(8, cw - sw - 36);
		const int sy = std::max(8, ch - sh - 8);
		rasterSettingsDock_->move(sx, sy);
		if (rasterSettingsDock_->isVisible()) rasterSettingsDock_->raise();
	}

	// Camera dock: bottom-center
	if (cameraDockWidget_ && cameraDockWidget_->parentWidget() == canvasContainer_) {
		cameraDockWidget_->adjustSize();
		const int camW = cameraDockWidget_->width();
		const int camH = cameraDockWidget_->height();
		const int cx = std::max(8, (cw - camW) / 2);
		const int cy = std::max(8, ch - camH - 8);
		cameraDockWidget_->move(cx, cy);
		if (cameraDockWidget_->isVisible()) cameraDockWidget_->raise();
	}
}


void MainWindow::ensurePanelsVisible() {
	sanitizeWindowGeometryForCurrentScreen(false);

	auto dockGlobalRect = [](QDockWidget *dock) {

		if (!dock) return QRect();

		const QPoint tl = dock->mapToGlobal(QPoint(0, 0));
		return QRect(tl, dock->size());
	};

	auto dockVisibleOnscreen = [dockGlobalRect](QDockWidget *dock) {

		if (!dock || !dock->isVisible()) return false;

		const QRect g = dockGlobalRect(dock);

		if (!g.isValid()) return false;

		const auto screens = QGuiApplication::screens();

		for (QScreen *screen : screens) {

			if (!screen) continue;

			if (g.intersects(screen->availableGeometry())) return true;
		}

		return false;
	};

	const QVector<QDockWidget *> managedDocks = dockWidgetsForLayoutSafety();

	// Only reset if a dock that IS shown by the user ends up off-screen.
	// Never reset just because all docks are hidden — that is normal operating
	// state and does NOT warrant a layout reset. The old `needReset = !anyVisible`
	// logic was wrong: it triggered applyDefaultDockLayout() on every resizeEvent
	// when all docks were deliberately hidden, causing repeated dock layout
	// operations that pushed the maximized window geometry behind the taskbar.
	bool needReset = false;
	for (QDockWidget *dock : managedDocks) {
		if (!dock || !dock->isVisible()) continue;
		if (!dockVisibleOnscreen(dock)) {
			needReset = true;
			break;
		}
	}

	if (needReset) {

		for (QDockWidget *dock : managedDocks) {

			if (dock && dock->isFloating()) {
				dock->setFloating(false);
			}
		}

		clearWindowStateInSettings(false, true);
		applyDefaultDockLayout();
	}

	enforceDockLayoutSafety();

	if (canvasContainer_) {
		auto anchorOverlayRight = [this](QWidget *w, int marginX, int minY) {
			if (!w || !w->isVisible() || w->parentWidget() != canvasContainer_) {
				return;
			}
			const int ww = qMax(40, w->width());
			const int wh = qMax(40, w->height());
			const int nx = qMax(marginX, canvasContainer_->width() - ww - marginX);
			const int yMax = qMax(minY, canvasContainer_->height() - wh - marginX);
			const int ny = std::clamp(w->y(), minY, yMax);
			if (nx != w->x() || ny != w->y()) {
				if (compartmentManager_) {
					QString id;
					if (w == layerPaletteOverlay_) id = QStringLiteral("LayerPalette");
					if (!id.isEmpty()) {
						compartmentManager_->setCompartmentPosition(id, QPointF(nx, ny), true);
						return;
					}
				}
				w->move(nx, ny);
			}
		};

		auto anchorOverlayBottomLeft = [this](QWidget *w, int marginX, int marginY) {
			if (!w || !w->isVisible() || w->parentWidget() != canvasContainer_) {
				return;
			}
			const int wh = qMax(40, w->height());
			int nx = marginX;
			if (leftToolCompartmentContainer_ && leftToolCompartmentContainer_->isVisible() &&
				leftToolCompartmentContainer_->parentWidget() == canvasContainer_) {
				nx = qMax(nx, leftToolCompartmentContainer_->geometry().right() + 10);
			}
			const int ny = qMax(marginY, canvasContainer_->height() - wh - marginY);
			if (nx != w->x() || ny != w->y()) {
				if (compartmentManager_) {
					QString id;
					if (w == layerPaletteOverlay_) id = QStringLiteral("LayerPalette");
					if (!id.isEmpty()) {
						compartmentManager_->setCompartmentPosition(id, QPointF(nx, ny), true);
						return;
					}
				}
				w->move(nx, ny);
			}
		};

		auto anchorOverlayBottomRight = [this](QWidget *w, int marginX, int marginY) {
			if (!w || !w->isVisible() || w->parentWidget() != canvasContainer_) {
				return;
			}
			const int ww = qMax(40, w->width());
			const int wh = qMax(40, w->height());
			const int nx = qMax(marginX, canvasContainer_->width() - ww - marginX);
			const int ny = qMax(marginY, canvasContainer_->height() - wh - marginY);
			if (nx != w->x() || ny != w->y()) {
				if (compartmentManager_) {
					QString id;
					if (w == layerPaletteOverlay_) id = QStringLiteral("LayerPalette");
					if (!id.isEmpty()) {
						compartmentManager_->setCompartmentPosition(id, QPointF(nx, ny), true);
						return;
					}
				}
				w->move(nx, ny);
			}
		};

		// Layers palette stays bottom-left; layer properties now reuse bottom-right selection compartment anchoring.
		anchorOverlayBottomLeft(layerPaletteOverlay_, 12, 12);

		auto clampOverlay = [this](QWidget *w, int marginX, int marginY) {
			if (!w || !w->isVisible() || w->parentWidget() != canvasContainer_) {
				return;
			}
			const int ww = qMax(40, w->width());
			const int wh = qMax(40, w->height());
			const int xMax = qMax(marginX, canvasContainer_->width() - ww - marginX);
			const int yMax = qMax(marginY, canvasContainer_->height() - wh - marginY);
			const int nx = std::clamp(w->x(), marginX, xMax);
			const int ny = std::clamp(w->y(), marginY, yMax);
			if (nx != w->x() || ny != w->y()) {
				if (compartmentManager_) {
					QString id;
					if (w == layerPaletteOverlay_) id = QStringLiteral("LayerPalette");
					else if (w == aiToolsCompartment_) id = QStringLiteral("AiTools");
					else if (w == menuCompartment_) id = QStringLiteral("MenuCompartment");
					if (!id.isEmpty()) {
						compartmentManager_->setCompartmentPosition(id, QPointF(nx, ny), true);
						return;
					}
				}
				w->move(nx, ny);
			}
		};

		// Keep right-side overlays (and menu) fully visible within canvas.
		clampOverlay(layerPaletteOverlay_, 8, 8);
		clampOverlay(aiToolsCompartment_, 8, 8);
		clampOverlay(menuCompartment_, 8, 8);
	}

	// Re-anchor the right rail to the canvas right edge.
	// The rail is a floating overlay so this is the only automatic positioning.
	anchorRightRailCompartment();

	syncDockToggleActionsFromVisibility();
}


void MainWindow::restoreWindowStateOrDefault() {
	installWindowGeometryWatchdog();

	const bool restored = restoreWindowStateFromSettings();
	sanitizeWindowGeometryForCurrentScreen(!restored);

	if (!restored) {
		applyDefaultDockLayout();
	}

	for (QDockWidget *dock : dockWidgetsForLayoutSafety()) {
		registerDockForLayoutSafety(dock);
	}

	ensurePanelsVisible();
	normalizeTopToolbars();
	syncDockToggleActionsFromVisibility();

	// Post-show safety pass: once the event loop is running and native window
	// metrics are finalized, keep the main window and bottom overlays on-screen.
	QTimer::singleShot(0, this, [this]() {
		sanitizeWindowGeometryForCurrentScreen(false);
		if (statusBar() && !statusBar()->isVisible()) {
			statusBar()->setVisible(true);
		}
		ensurePanelsVisible();
	});
}

void MainWindow::installWindowGeometryWatchdog() {
	if (windowGeometryWatchdogInstalled_) {
		return;
	}
	windowGeometryWatchdogInstalled_ = true;

	rebindScreenGeometryWatchdog();

	if (!windowGeometryWatchdogTimer_) {
		windowGeometryWatchdogTimer_ = new QTimer(this);
		windowGeometryWatchdogTimer_->setInterval(1200);
		windowGeometryWatchdogTimer_->setSingleShot(false);
		connect(windowGeometryWatchdogTimer_, &QTimer::timeout, this, [this]() {
			if (!isVisible() || isMinimized()) {
				return;
			}

			QScreen *screen = nullptr;
			if (windowHandle() && windowHandle()->screen()) {
				screen = windowHandle()->screen();
			}
			if (!screen) {
				screen = QGuiApplication::screenAt(frameGeometry().center());
			}
			if (!screen) {
				screen = QGuiApplication::primaryScreen();
			}
			if (!screen) {
				return;
			}

			const QRect available = screen->availableGeometry();
			const QRect fg = frameGeometry();
			const bool completelyOffScreen = !fg.intersects(available);
			const bool needsStatusRecover = statusBar() && !statusBar()->isVisible();
			const Qt::WindowStates ws = windowState();
			const bool isSpecialState = (ws & (Qt::WindowMaximized | Qt::WindowFullScreen)) != 0;

			if ((completelyOffScreen && !isSpecialState) || needsStatusRecover) {
				ensurePanelsVisible();
			}
		});
	}
	windowGeometryWatchdogTimer_->start();

	connect(qApp, &QGuiApplication::screenAdded, this, [this](QScreen *) {
		rebindScreenGeometryWatchdog();
		QTimer::singleShot(0, this, [this]() {
			if (!isVisible() || isMinimized()) return;
			ensurePanelsVisible();
		});
	});

	connect(qApp, &QGuiApplication::screenRemoved, this, [this](QScreen *) {
		rebindScreenGeometryWatchdog();
		QTimer::singleShot(0, this, [this]() {
			if (!isVisible() || isMinimized()) return;
			ensurePanelsVisible();
		});
	});

	QTimer::singleShot(0, this, [this]() {
		if (!isVisible() || isMinimized()) return;
		ensurePanelsVisible();
	});
}

void MainWindow::rebindScreenGeometryWatchdog() {
	for (const auto &c : screenGeometryWatchConnections_) {
		QObject::disconnect(c);
	}
	screenGeometryWatchConnections_.clear();

	const auto screens = QGuiApplication::screens();
	for (QScreen *screen : screens) {
		if (!screen) continue;

		screenGeometryWatchConnections_.append(
			connect(screen, &QScreen::availableGeometryChanged, this, [this](const QRect &) {
				if (!isVisible() || isMinimized()) return;
				QTimer::singleShot(0, this, [this]() { ensurePanelsVisible(); });
			})
		);

		screenGeometryWatchConnections_.append(
			connect(screen, &QScreen::geometryChanged, this, [this](const QRect &) {
				if (!isVisible() || isMinimized()) return;
				QTimer::singleShot(0, this, [this]() { ensurePanelsVisible(); });
			})
		);
	}
}


// ============================================================================
// DOCK VISIBILITY SYNCHRONIZATION
// ============================================================================

void MainWindow::syncDockToggleActionsFromVisibility() {

	if (toggleOperationsDockAction_ && operationsDock_) {

		QSignalBlocker b(toggleOperationsDockAction_);
		toggleOperationsDockAction_->setChecked(operationsDock_->isVisible());
	}

	if (toggleMaterialsDockAction_) {

		QSignalBlocker b(toggleMaterialsDockAction_);
		toggleMaterialsDockAction_->setChecked(materialsLibraryCompartment_ && materialsLibraryCompartment_->isVisible());
	}

	if (toggleGrblConnectionDockAction_ && grblConnectionDock_) {

		QSignalBlocker b(toggleGrblConnectionDockAction_);
		toggleGrblConnectionDockAction_->setChecked(grblConnectionDock_->isVisible());
	}

	if (toggleGrblMovementDockAction_ && grblMovementDock_) {

		QSignalBlocker b(toggleGrblMovementDockAction_);
		toggleGrblMovementDockAction_->setChecked(grblMovementDock_->isVisible());
	}

	if (toggleGrblQueueDockAction_ && grblQueueDock_) {

		QSignalBlocker b(toggleGrblQueueDockAction_);
		toggleGrblQueueDockAction_->setChecked(grblQueueDock_->isVisible());
	}

	if (toggleGrblConsoleDockAction_ && grblConsoleDock_) {

		QSignalBlocker b(toggleGrblConsoleDockAction_);
		toggleGrblConsoleDockAction_->setChecked(grblConsoleDock_->isVisible());
	}

	if (toggleLayersDockAction_ && layersDock_) {

		QSignalBlocker b(toggleLayersDockAction_);
		toggleLayersDockAction_->setChecked(layersDock_->isVisible());
	}

	if (toggleCameraDockAction_ && cameraDock_) {

		QSignalBlocker b(toggleCameraDockAction_);
		toggleCameraDockAction_->setChecked(cameraDock_->isVisible());
	}

	if (toggleMaterialPreviewDockAction_ && materialPreviewDock_) {

		QSignalBlocker b(toggleMaterialPreviewDockAction_);
		toggleMaterialPreviewDockAction_->setChecked(materialPreviewDock_->isVisible());
	}
}


void MainWindow::showMaterialsLibrary(bool visible) {

	if (materialsLibraryCompartment_) {

		if (visible) {
			if (!materialsPanelWidget_) {
				createMaterialsDock();
			}
			if (materialsPanelWidget_ && materialsLibraryCompartment_->panelWidget() != materialsPanelWidget_) {
				if (materialsDock_) materialsDock_->setWidget(nullptr);
				materialsLibraryCompartment_->setPanelWidget(materialsPanelWidget_);
			}
			if (materialsSearchEdit_) {
				QSignalBlocker b(materialsSearchEdit_);
				materialsSearchEdit_->clear();
			}
			if (materialsCategoryCombo_) {
				QSignalBlocker b(materialsCategoryCombo_);
				materialsCategoryCombo_->setCurrentIndex(0);
			}
			syncMaterialsUiFromProfiles();
		}

		if (visible && canvasContainer_) {
			const int verticalMargin = 32;
			const int minHeight = 520;
			const int maxHeight = 760;
			const int available = std::max(0, canvasContainer_->height() - verticalMargin);
			const int targetHeight = std::clamp(available, minHeight, maxHeight);
			materialsLibraryCompartment_->setFixedHeight(targetHeight);
			const int margin = 16;
			const int topOffset = 24;
			const int w = materialsLibraryCompartment_->width();
			const int x = std::max(margin, canvasContainer_->width() - w - margin);
			materialsLibraryCompartment_->move(x, topOffset);
		}

		materialsLibraryCompartment_->setVisible(visible);

		if (visible) {
			materialsLibraryCompartment_->raise();
		}
	}

	if (toggleMaterialsDockAction_) {

		QSignalBlocker b(toggleMaterialsDockAction_);
		toggleMaterialsDockAction_->setChecked(visible);
	}

	forceHideMaterialsDock();
}


void MainWindow::forceHideMaterialsDock() {

	if (!materialsDock_) return;

	removeDockWidget(materialsDock_);
	materialsDock_->setFloating(false);
	materialsDock_->setVisible(false);
	materialsDock_->hide();
	materialsDock_->setGeometry(-10000, -10000, 1, 1);
}


// ============================================================================
// TOOLBAR MANAGEMENT
// ============================================================================

void MainWindow::normalizeTopToolbars() {

	// Users may have an old saved QMainWindow state where these toolbars end up
	// docked on the right (vertical) or sharing rows. Keep them as horizontal
	// top toolbars with deterministic row breaks so nothing goes off-screen.
	//
	// NOTE: All traditional toolbars are permanently hidden (setVisible(false)
	// + setMaximumHeight(0)) at the end of createToolBar(); the floating
	// compartment system replaced them. Do NOT re-show them here — doing so
	// makes Qt allocate toolbar-area rows (with spacing/margins) for each
	// visible toolbar even at maxHeight(0), stealing vertical space from the
	// central widget and pushing the status bar off-screen.

	auto pinTop = [this](QToolBar *tb) {

		if (!tb) return;
		tb->setOrientation(Qt::Horizontal);
	};

	auto byName = [this](const char *name) {

		return findChild<QToolBar *>(QString::fromUtf8(name));
	};

	QToolBar *fileTb = byName("FileToolbar");
	QToolBar *profilesTb = byName("ProfilesToolbar");
	QToolBar *editTb = byName("EditToolbar");
	QToolBar *viewTb = byName("ViewToolbar");
	QToolBar *selectionTb = byName("SelectionToolbar");
	QToolBar *layerPropsTb = byName("LayerPropertiesToolbar");
	QToolBar *imagePropsTb = byName("ImagePropertiesToolbar");

	// Set orientation for all toolbars
	for (QToolBar *tb : {fileTb, profilesTb, editTb, viewTb, selectionTb, layerPropsTb, imagePropsTb}) {

		if (tb) pinTop(tb);
	}
}

// ============================================================
// Threading Helpers (Extracted/Implemented)
// ============================================================

void MainWindow::threadSafeDeleteLater(QObject *obj) {
	if (!obj) return;
	// Schedule deletion on main thread via meta-call
	QMetaObject::invokeMethod(obj, "deleteLater", Qt::QueuedConnection);
}

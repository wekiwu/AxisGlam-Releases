// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "mainwindow.h"
#include "main_parts/dialogs_chunk1.h"
#include "penbox.h"
#include "icons_helpers.h"
#include "ai_tools_compartment.h"
#include "themed_overlay_widget.h"

#include <QToolBar>
#include <QTabBar>
#include <QToolButton>
#include <QMenu>
#include <QLabel>
#include <QDoubleSpinBox>
#include <QCheckBox>
#include <QLineEdit>
#include <QComboBox>
#include <QSpinBox>
#include <QGroupBox>
#include <QActionGroup>
#include <QListWidget>
#include <QTextBrowser>
#include <QGraphicsDropShadowEffect>
#include <QStackedWidget>
#include <QPropertyAnimation>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QFrame>
#include <QTimer>
#include <QSettings>

namespace {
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
#include <QInputDialog>

void MainWindow::createToolBar() {
		const bool darkUi = palette().color(QPalette::Window).lightness() < 128;

		// Top toolbars are split into logical rows to avoid overflow and improve scanning.

		auto configureToolbar = [](QToolBar *tb) {

			tb->setMovable(false);

			tb->setFloatable(false);

			tb->setAllowedAreas(Qt::TopToolBarArea);

			tb->setOrientation(Qt::Horizontal);

			tb->setIconSize(QSize(20, 20));

			// Icon-only keeps the toolbar compact; tooltips provide text.

			tb->setToolButtonStyle(Qt::ToolButtonIconOnly);

			tb->setStyleSheet(QStringLiteral(

				"QToolBar { spacing: 6px; padding: 4px; }"

				"QToolButton { padding: 4px 6px; border-radius: 6px; }"

				"QToolButton:hover { background: rgba(255,255,255,0.12); }"

				"QToolButton:checked { background: rgba(64,180,255,0.22); border: 1px solid rgba(64,180,255,0.6); }"

				"QToolButton[primary=\"true\"] {"

				" background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 rgba(64,180,255,0.95), stop:1 rgba(52,120,240,0.95));"

				" border: 1px solid rgba(120,200,255,0.9); color: white; font-weight: 600; }"

				"QToolButton[primary=\"true\"]:hover {"

				" background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 rgba(80,200,255,1.0), stop:1 rgba(64,140,255,1.0)); }"

			));

		};



		// Project tabs as floating overlay on canvas
		projectTabsOverlay_ = new ThemedOverlayWidget(canvasContainer_);
		projectTabsOverlay_->setObjectName(QStringLiteral("ProjectTabsOverlay"));
		projectTabsOverlay_->setProperty("compartmentIgnoreDismiss", true);
		projectTabsOverlay_->setThemes(
			{ QColor(22,30,44,224), {}, QColor(16,22,34,217), -1.0,
			  QColor(80,160,255,41), QColor(100,190,255,56) },
			{ QColor(235,240,247,245), {}, QColor(224,232,242,240), -1.0,
			  QColor(36,120,185,51), QColor(88,162,220,77) },
			10);
		projectTabsOverlay_->setDarkTheme(darkUi);
		{
			const bool darkUi = palette().color(QPalette::Window).lightness() < 128;
			auto *shadow = new QGraphicsDropShadowEffect(projectTabsOverlay_);
			shadow->setBlurRadius(16);
			shadow->setOffset(0, 3);
			shadow->setColor(darkUi ? QColor(0, 0, 0, 120) : QColor(80, 100, 120, 60));
			projectTabsOverlay_->setGraphicsEffect(shadow);
		}

		auto *tabsLayout = new QHBoxLayout(projectTabsOverlay_);
		tabsLayout->setContentsMargins(6, 5, 6, 5);
		tabsLayout->setSpacing(0);

		// Generate tab close button icon (× glyph) as temp PNG for stylesheet use
		static QString s_closeIconUrl;
		if (s_closeIconUrl.isEmpty()) {
			QPixmap px(14, 14);
			px.fill(Qt::transparent);
			{
				QPainter p(&px);
				p.setRenderHint(QPainter::Antialiasing);
				QPen pen(QColor(160, 174, 192, 180), 1.6);
				pen.setCapStyle(Qt::RoundCap);
				p.setPen(pen);
				p.drawLine(4, 4, 10, 10);
				p.drawLine(10, 4, 4, 10);
			}
			const QString path = QDir::temp().filePath(QStringLiteral("axisglam_tab_close.png"));
			px.save(path, "PNG");
			s_closeIconUrl = QString(path).replace(QLatin1Char('\\'), QLatin1Char('/'));
		}

		projectTabsBar_ = new QTabBar(projectTabsOverlay_);
		projectTabsBar_->setDocumentMode(true);
		projectTabsBar_->setTabsClosable(true);
		projectTabsBar_->setMovable(false);
		projectTabsBar_->setElideMode(Qt::ElideMiddle);
		projectTabsBar_->setUsesScrollButtons(true);
		projectTabsBar_->setExpanding(false);
		const QString projectTabsStyle =
			(darkUi ? QStringLiteral(
			"QTabBar { background: transparent; border: none; }"
			"QTabBar::tab {"
			" background: rgba(22, 30, 44, 0.82);"
			" color: #9caabe;"
			" border: 1px solid rgba(80, 160, 255, 0.12);"
			" border-bottom: 2px solid transparent;"
			" border-radius: 7px;"
			) : QStringLiteral(
			"QTabBar { background: transparent; border: none; }"
			"QTabBar::tab {"
			" background: rgba(220, 230, 240, 0.95);"
			" color: #4e6787;"
			" border: 1px solid rgba(36, 120, 185, 0.14);"
			" border-bottom: 2px solid transparent;"
			" border-radius: 7px;"
			" }"
			))
#if defined(__ANDROID__) || defined(Q_OS_IOS)
			+ QStringLiteral(
			" padding: 4px 10px 4px 8px;"
			" margin-right: 3px;"
			" min-width: 70px;"
			" font-size: 11px;"
			)
#else
			+ QStringLiteral(
			" padding: 6px 16px 6px 10px;"
			" margin-right: 4px;"
			" min-width: 110px;"
			" font-size: 12px;"
			)
#endif
			+ (darkUi ? QStringLiteral(
			" font-weight: 500;"
			"}"
			"QTabBar::tab:selected {"
			" background: qlineargradient(x1:0,y1:0,x2:0,y2:1,"
			"   stop:0 rgba(40,100,200,0.92), stop:1 rgba(30,72,160,0.92));"
			" color: #ffffff;"
			" border: 1px solid rgba(80, 160, 255, 0.45);"
			" border-bottom: 2px solid rgba(100, 190, 255, 0.8);"
			"}"
			"QTabBar::tab:hover:!selected {"
			" background: rgba(35, 52, 78, 0.88);"
			" color: #c8d4e6;"
			" border: 1px solid rgba(80, 160, 255, 0.22);"
			"}"
			) : QStringLiteral(
			" font-weight: 500;"
			"}"
			"QTabBar::tab:selected {"
			" background: qlineargradient(x1:0,y1:0,x2:0,y2:1,"
			"   stop:0 rgba(72,132,204,0.95), stop:1 rgba(52,104,176,0.95));"
			" color: #ffffff;"
			" border: 1px solid rgba(36, 120, 185, 0.50);"
			" border-bottom: 2px solid rgba(114, 178, 232, 0.92);"
			"}"
			"QTabBar::tab:hover:!selected {"
			" background: rgba(218, 232, 246, 0.98);"
			" color: #324c6e;"
			" border: 1px solid rgba(36, 120, 185, 0.24);"
			"}"
			))
			+ QStringLiteral(
			"QTabBar::tab:last {"
			" min-width: 0px;"
			" padding: 5px 9px;"
			" font-size: 14px;"
			" font-weight: bold;"
			" color: rgba(98, 122, 148, 0.78);"
			" background: rgba(255, 255, 255, 0.45);"
			" border: 1px solid rgba(36, 120, 185, 0.12);"
			" border-bottom: 2px solid transparent;"
			"}"
			"QTabBar::tab:last:hover {"
			" color: #355274;"
			" background: rgba(214, 230, 246, 0.95);"
			" border: 1px solid rgba(36, 120, 185, 0.28);"
			"}"
			"QTabBar::close-button {"
			" image: url(%1);"
			" subcontrol-position: right;"
			" padding: 0px;"
			" margin: 0px 2px 0px 4px;"
			" min-width: 14px;"
			" min-height: 14px;"
			" max-width: 14px;"
			" max-height: 14px;"
			" border-radius: 7px;"
			" background: transparent;"
			" border: none;"
			"}"
			"QTabBar::close-button:hover {"
			" background: rgba(220, 60, 60, 0.55);"
			"}"
			"QTabBar::close-button:last {"
			" width: 0px; max-width: 0px; padding: 0px; margin: 0px;"
			" image: none;"
			"}"
			);
		projectTabsBar_->setStyleSheet(projectTabsStyle.arg(s_closeIconUrl));

		tabsLayout->addWidget(projectTabsBar_);

#if !defined(Q_OS_IOS)
		// Vertical separator between tabs and workspace mode buttons
		auto *modeSeparator = new QFrame(projectTabsOverlay_);
		modeSeparator->setFixedWidth(1);
		modeSeparator->setFixedHeight(24);
		modeSeparator->setStyleSheet(QStringLiteral(
			"background: %1; border: none;")
			.arg(darkUi ? QStringLiteral("rgba(80, 160, 255, 0.18)")
				: QStringLiteral("rgba(36, 120, 185, 0.22)")));
		tabsLayout->addSpacing(6);
		tabsLayout->addWidget(modeSeparator, 0, Qt::AlignVCenter);
		tabsLayout->addSpacing(2);

		auto *workspaceSwitchRow = new QWidget(projectTabsOverlay_);
		auto *workspaceSwitchLayout = new QHBoxLayout(workspaceSwitchRow);
		workspaceSwitchLayout->setContentsMargins(4, 0, 0, 0);
		workspaceSwitchLayout->setSpacing(2);

		auto makeWorkspaceButton = [this, darkUi](const QString &text, const QString &toolTip) {
			auto *btn = new QToolButton(projectTabsOverlay_);
			btn->setText(text);
			btn->setToolTip(toolTip);
			btn->setCheckable(true);
			btn->setAutoExclusive(true);
			btn->setCursor(Qt::PointingHandCursor);
			btn->setToolButtonStyle(Qt::ToolButtonTextOnly);
			btn->setStyleSheet(darkUi ? QStringLiteral(
				"QToolButton {"
				"  color: rgba(156, 174, 200, 0.90);"
				"  background: rgba(20, 28, 42, 0.65);"
				"  border: 1px solid rgba(80, 160, 255, 0.15);"
				"  border-radius: 5px;"
				"  padding: 4px 10px;"
				"  min-width: 32px;"
				"  font-size: 11px;"
				"  font-weight: 600;"
				"  letter-spacing: 0.3px;"
				"}"
				"QToolButton:hover {"
				"  color: rgba(200, 218, 240, 0.95);"
				"  background: rgba(30, 48, 74, 0.82);"
				"  border: 1px solid rgba(100, 180, 255, 0.36);"
				"}"
				"QToolButton:checked {"
				"  color: rgba(220, 240, 255, 0.98);"
				"  background: qlineargradient(x1:0,y1:0,x2:0,y2:1,"
				"    stop:0 rgba(40,90,160,0.82), stop:1 rgba(30,70,130,0.82));"
				"  border: 1px solid rgba(100, 190, 255, 0.55);"
				"}"
				"QToolButton:disabled {"
				"  color: rgba(120, 138, 160, 0.65);"
				"  background: rgba(16, 22, 34, 0.45);"
				"  border: 1px solid rgba(60, 80, 110, 0.18);"
				"}") : QStringLiteral(
				"QToolButton {"
				"  color: rgba(66, 88, 116, 0.95);"
				"  background: rgba(236, 242, 249, 0.92);"
				"  border: 1px solid rgba(36, 120, 185, 0.18);"
				"  border-radius: 5px;"
				"  padding: 4px 10px;"
				"  min-width: 32px;"
				"  font-size: 11px;"
				"  font-weight: 600;"
				"  letter-spacing: 0.3px;"
				"}"
				"QToolButton:hover {"
				"  color: rgba(32, 58, 86, 0.96);"
				"  background: rgba(218, 232, 246, 0.98);"
				"  border: 1px solid rgba(36, 120, 185, 0.30);"
				"}"
				"QToolButton:checked {"
				"  color: rgba(255, 255, 255, 0.98);"
				"  background: qlineargradient(x1:0,y1:0,x2:0,y2:1,"
				"    stop:0 rgba(72,132,204,0.94), stop:1 rgba(52,104,176,0.94));"
				"  border: 1px solid rgba(36, 120, 185, 0.55);"
				"}"
				"QToolButton:disabled {"
				"  color: rgba(120, 138, 160, 0.65);"
				"  background: rgba(226, 234, 242, 0.78);"
				"  border: 1px solid rgba(140, 160, 184, 0.22);"
				"}"));
			return btn;
		};

		workspaceOverlay2dButton_ = makeWorkspaceButton(
			QStringLiteral("2D"),
			QStringLiteral("2D laser/cutter workspace"));
		workspaceOverlay3dButton_ = makeWorkspaceButton(
			QStringLiteral("3D"),
			QStringLiteral("3D modeling workspace"));
		workspaceOverlayManufactureButton_ = makeWorkspaceButton(
			QStringLiteral("Manufacture"),
			QStringLiteral("Manufacturing workspace (print/CNC/laser output)"));

		workspaceSwitchLayout->addWidget(workspaceOverlay2dButton_);
		workspaceSwitchLayout->addWidget(workspaceOverlay3dButton_);
		workspaceSwitchLayout->addWidget(workspaceOverlayManufactureButton_);
		tabsLayout->addWidget(workspaceSwitchRow, 0, Qt::AlignVCenter);

		connect(workspaceOverlay2dButton_, &QToolButton::clicked, this, [this]() {
			setUnifiedWorkspaceMode(UnifiedWorkspaceMode::Laser2D);
		});

		connect(workspaceOverlay3dButton_, &QToolButton::clicked, this, [this]() {
			setUnifiedWorkspaceMode(UnifiedWorkspaceMode::Design3D);
		});

		connect(workspaceOverlayManufactureButton_, &QToolButton::clicked, this, [this]() {
			setUnifiedWorkspaceMode(UnifiedWorkspaceMode::Manufacture);
		});

		syncUnifiedWorkspaceModeButtons();
#endif

		// Helper: resize overlay to exactly fit tab bar contents.
		auto resizeTabsOverlay = [this]() {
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
				if (leftToolCompartmentContainer_ && leftToolCompartmentContainer_->isVisible()) {
					leftInset = leftToolCompartmentContainer_->x() + leftToolCompartmentContainer_->width() + 10 + mobileTabsNudgeX;
				} else if (vRuler_ && vRuler_->isVisible()) {
					leftInset = vRuler_->width() + 10 + mobileTabsNudgeX;
				}
				const int available = qMax(minOverlayWidth, canvasContainer_->width() - leftInset - sideMargin);
				targetWidth = (available >= minOverlayWidth)
					? qMax(minOverlayWidth, qMin(overlaySize.width(), available))
					: available;
			}
			const int minHeight = qMax(overlaySize.height(), 38);
			projectTabsOverlay_->setFixedSize(targetWidth, minHeight);
		};

		// Catch LayoutRequest on the tab bar â€” fires on tab insert/remove/resize
		projectTabsBar_->installEventFilter(this);

		// Helper: compute x position for tabs – right of the left tool compartment
		auto tabsLeftX = [this]() -> int {
			const int mobileTabsNudgeX =
#if defined(__ANDROID__) || defined(Q_OS_IOS)
				16;
#else
				0;
#endif
			int x = 8; // fallback margin from left
			if (leftToolCompartmentContainer_ && leftToolCompartmentContainer_->isVisible())
				x = leftToolCompartmentContainer_->x() + leftToolCompartmentContainer_->width() + 6 + mobileTabsNudgeX;
			else if (vRuler_ && vRuler_->isVisible())
				x = vRuler_->width() + 6 + mobileTabsNudgeX;
			return x;
		};

		// Helper: compute y position for tabs – below the horizontal ruler
		auto tabsTopY = [this]() -> int {
			if (hRuler_ && hRuler_->isVisible())
				return hRuler_->height() + 4;
			return 8;
		};

		if (compartmentManager_) {
			compartmentManager_->registerCompartment("ProjectTabs", projectTabsOverlay_, 60);
			// Clear any stale saved position so the new default is used
			{
				QSettings s("AxisGlam", "AxisGlam");
				s.remove(QStringLiteral("ui/compartments/ProjectTabs/x"));
				s.remove(QStringLiteral("ui/compartments/ProjectTabs/y"));
			}
			QTimer::singleShot(0, this, [this, resizeTabsOverlay, tabsLeftX, tabsTopY]() {
				if (!canvasContainer_ || !projectTabsOverlay_ || !compartmentManager_) return;
				resizeTabsOverlay();
				const int tx = tabsLeftX();
				const int ty = tabsTopY();
				compartmentManager_->setCompartmentDefaultPosition("ProjectTabs", QPointF(tx, ty));
				compartmentManager_->setCompartmentPosition("ProjectTabs", QPointF(tx, ty), true);
				projectTabsOverlay_->show();
				projectTabsOverlay_->raise();
			});
			// On mobile, the initial deferred timer may fire before the window is fully laid out.
			// Re-position tabs after a short delay to ensure correct sizing.
#if defined(__ANDROID__) || defined(Q_OS_IOS)
			QTimer::singleShot(500, this, [this, resizeTabsOverlay, tabsLeftX, tabsTopY]() {
				if (!canvasContainer_ || !projectTabsOverlay_ || !compartmentManager_) return;
				resizeTabsOverlay();
				const int tx = tabsLeftX();
				const int ty = tabsTopY();
				compartmentManager_->setCompartmentPosition("ProjectTabs", QPointF(tx, ty), true);
				projectTabsOverlay_->show();
				projectTabsOverlay_->raise();
			});
#endif
		}

		connect(projectTabsBar_, &QTabBar::currentChanged, this, [this, resizeTabsOverlay](int idx) {
			// Deferred resize so the tab bar has settled its layout
			QTimer::singleShot(0, this, resizeTabsOverlay);
			if (switchingTabs_) return;
			if (isPlusTabIndex(idx)) {
				// Show a popup menu letting the user pick 2D or 3D tab
				QMenu menu;
				menu.setStyleSheet(QStringLiteral(
					"QMenu { background: rgba(18,22,32,0.96); border: 1px solid rgba(64,180,255,0.25); border-radius: 6px; padding: 4px; }"
					"QMenu::item { color: #c0d0e8; padding: 6px 22px; border-radius: 4px; font-size: 11px; }"
					"QMenu::item:selected { background: rgba(40,86,132,0.7); color: #fff; }"
					"QMenu::separator { height: 1px; background: rgba(64,180,255,0.15); margin: 3px 8px; }"
				));
				auto *act2d = menu.addAction(QStringLiteral("\u25A1  New 2D Tab"));
				act2d->setToolTip(QStringLiteral("Create a new 2D laser/vector editing tab"));
#if !defined(Q_OS_IOS)
				auto *act3d = menu.addAction(QStringLiteral("\u25A6  New 3D Tab"));
				act3d->setToolTip(QStringLiteral("Create a new 3D design/modeling tab"));
#endif
				// Position the menu below the "+" tab
				const QRect tabRect = projectTabsBar_->tabRect(idx);
				const QPoint pos = projectTabsBar_->mapToGlobal(tabRect.bottomLeft());
				auto *chosen = menu.exec(pos);
				if (chosen == act2d) {
					createNewTab();
#if !defined(Q_OS_IOS)
				} else if (chosen == act3d) {
					createNew3dTab();
#endif
				} else {
					// User cancelled — go back to the previous tab
					if (currentTabIndex_ >= 0 && currentTabIndex_ < projectTabsBar_->count()) {
						const QSignalBlocker blocker(projectTabsBar_);
						projectTabsBar_->setCurrentIndex(currentTabIndex_);
					}
				}
				return;
			}
			switchToTab(idx);
		});

		connect(projectTabsBar_, &QTabBar::tabCloseRequested, this, [this](int idx) {
			if (isPlusTabIndex(idx)) return;
			closeTab(idx);
		});

		// Right-click context menu on tabs
		projectTabsBar_->setContextMenuPolicy(Qt::CustomContextMenu);
		connect(projectTabsBar_, &QWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
			const int idx = projectTabsBar_->tabAt(pos);
			if (idx < 0 || isPlusTabIndex(idx)) return;

			QMenu menu;
			menu.setStyleSheet(QStringLiteral(
				"QMenu { background: rgba(18,22,32,0.96); border: 1px solid rgba(64,180,255,0.25); border-radius: 6px; padding: 4px; }"
				"QMenu::item { color: #c0d0e8; padding: 6px 18px; border-radius: 4px; font-size: 11px; }"
				"QMenu::item:selected { background: rgba(40,86,132,0.7); color: #fff; }"
				"QMenu::item:disabled { color: rgba(140,155,180,0.5); }"
				"QMenu::separator { height: 1px; background: rgba(64,180,255,0.15); margin: 3px 8px; }"
			));

			const bool is3d = (idx >= 0 && idx < projectTabs_.size()
				&& projectTabs_[idx].tabType == TabType::Design3D);

			// Type indicator (informational, disabled)
			auto *typeLabel = menu.addAction(is3d ? QStringLiteral("\u25A6  3D Design Tab")
												  : QStringLiteral("\u25A1  2D Laser Tab"));
			typeLabel->setEnabled(false);
			menu.addSeparator();

			// Duplicate: clone the current tab state into a new tab
			auto *duplicateAct = menu.addAction(QStringLiteral("Duplicate Tab"));

			// Rename
			auto *renameAct = menu.addAction(QStringLiteral("Rename Tab..."));

			menu.addSeparator();

			auto *closeAct = menu.addAction(QStringLiteral("Close Tab"));
			auto *closeOthers = menu.addAction(QStringLiteral("Close Other Tabs"));
			closeOthers->setEnabled(projectTabs_.size() > 1);

			auto *closeRight = menu.addAction(QStringLiteral("Close Tabs to the Right"));
			{
				int countRight = 0;
				for (int i = idx + 1; i < projectTabs_.size(); ++i) ++countRight;
				closeRight->setEnabled(countRight > 0);
			}

			auto *chosen = menu.exec(projectTabsBar_->mapToGlobal(pos));
			if (!chosen) return;

			if (chosen == closeAct) {
				closeTab(idx);
			} else if (chosen == closeOthers) {
				for (int i = projectTabs_.size() - 1; i >= 0; --i) {
					if (i != idx) closeTab(i, true);
				}
			} else if (chosen == closeRight) {
				for (int i = projectTabs_.size() - 1; i > idx; --i) {
					closeTab(i, true);
				}
			} else if (chosen == duplicateAct) {
				// Save current state, deep-copy the clicked tab's state
				storeCurrentTabState();
				const auto srcState = projectTabs_[idx]; // take a copy
				if (srcState.tabType == TabType::Design3D) {
					const int newIdx = createNew3dTab(
						srcState.title + QStringLiteral(" (copy)"));
					if (newIdx >= 0 && newIdx < projectTabs_.size()) {
						projectTabs_[newIdx].payload = srcState.payload;
						projectTabs_[newIdx].dirty = false;
						// Re-apply so the canvas shows the cloned scene
						apply3dTabState(projectTabs_[newIdx]);
						syncCurrentTabInfo();
					}
				} else {
					const int newIdx = createNewTab(
						srcState.title + QStringLiteral(" (copy)"));
					if (newIdx >= 0 && newIdx < projectTabs_.size()) {
						projectTabs_[newIdx].payload = srcState.payload;
						projectTabs_[newIdx].payloadIsProject = srcState.payloadIsProject;
						projectTabs_[newIdx].dirty = false;
						applyTabState(projectTabs_[newIdx]);
						syncCurrentTabInfo();
					}
				}
			} else if (chosen == renameAct) {
				// Inline rename via QInputDialog-style approach
				bool ok = false;
				const QString current = (idx < projectTabs_.size())
					? projectTabs_[idx].title : QString();
				const QString newName = QInputDialog::getText(
					this, QStringLiteral("Rename Tab"),
					QStringLiteral("New name:"), QLineEdit::Normal, current, &ok);
				if (ok && !newName.trimmed().isEmpty() && idx < projectTabs_.size()) {
					projectTabs_[idx].title = newName.trimmed();
					projectTabsBar_->setTabText(idx, tabTitleForState(projectTabs_[idx]));
					if (idx == currentTabIndex_) updateWindowTitleFromTab();
				}
			}
		});



		// Row 1: File Operations
		mainToolbar_ = addToolBar("File");
		mainToolbar_->setObjectName("FileToolbar");
		configureToolbar(mainToolbar_);
		if (newAction_) mainToolbar_->addAction(newAction_);
		if (openAction_) mainToolbar_->addAction(openAction_);
		if (saveAction_) mainToolbar_->addAction(saveAction_);
		mainToolbar_->addSeparator();
		// Export G-code is available via File menu and Laser menu â€” kept off the toolbar per user request.
		if (processJobAction_) {
			auto *processBtn = new QToolButton(this);
			processBtn->setDefaultAction(processJobAction_);
			processBtn->setProperty("primary", true);
			mainToolbar_->addWidget(processBtn);
		}
		// Hide traditional toolbar - now using floating compartment instead
		mainToolbar_->setVisible(false);

		// Row 1b: Profiles & Materials
		machineToolbar_ = addToolBar("Profiles");
		machineToolbar_->setObjectName("ProfilesToolbar");
		configureToolbar(machineToolbar_);

		materialProfileButton_ = new QToolButton(this);
		materialProfileButton_->setToolTip("Materials");
		materialProfileButton_->setPopupMode(QToolButton::InstantPopup);
		materialProfileButton_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
		machineToolbar_->addWidget(materialProfileButton_);
		if (quickStartAction_) {
			machineToolbar_->addSeparator();
			machineToolbar_->addAction(quickStartAction_);
		}

		if (manageMachinesAction_) {
			machineToolbar_->addAction(manageMachinesAction_);
		}
		// Hide traditional toolbar - now using floating compartment instead
		machineToolbar_->setVisible(false);

		// Materials library now uses compartment overlay - create panel widget directly
		if (!materialsPanelWidget_) {
			createMaterialsDock();  // This creates the panel widget we need
		}
		if (materialsLibraryCompartment_ && materialsPanelWidget_) {
			if (materialsDock_) materialsDock_->setWidget(nullptr);
			materialsLibraryCompartment_->setPanelWidget(materialsPanelWidget_);
			syncMaterialsUiFromProfiles();
		}
		// Note: materialsDock_ is created but NOT added to dock area - only used as a container
		forceHideMaterialsDock();



		auto updateMaterialButton = [this]() {

			const QString name = ProfilesManager::instance().activeMaterialName();

			materialProfileButton_->setText(name.trimmed().isEmpty() ? QStringLiteral("Materials") : name);

			materialProfileButton_->setIcon(makeMaterialIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));

		};

		updateMaterialButton();



		QMenu *materialsMenu = new QMenu(materialProfileButton_);
		auto *popOutAct = materialsMenu->addAction("Open Materials Panel");
		connect(popOutAct, &QAction::triggered, this, [this]() {
			showMaterialsLibrary(true);
		});
		auto *assetLibAct = materialsMenu->addAction("Open Asset Library");
		connect(assetLibAct, &QAction::triggered, this, [this]() {
			if (toggleAssetLibraryDockAction_) {
				toggleAssetLibraryDockAction_->setChecked(true);
			}
		});
		materialProfileButton_->setMenu(materialsMenu);



		connect(&ProfilesManager::instance(), &ProfilesManager::profilesChanged, this, [this, updateMaterialButton]() {

			updateMaterialButton();

			updateMachineStatus();

		});



		// Row 2: Edit + View (kept on the same row as File/Profiles)

		editToolbar_ = addToolBar("Edit");

		editToolbar_->setObjectName("EditToolbar");

		configureToolbar(editToolbar_);

		if (undoAction_) editToolbar_->addAction(undoAction_);

		if (redoAction_) editToolbar_->addAction(redoAction_);

		if (deleteSelectionAction_) editToolbar_->addAction(deleteSelectionAction_);



		viewToolbar_ = addToolBar("View");

		viewToolbar_->setObjectName("ViewToolbar");

		configureToolbar(viewToolbar_);		// Snap is controlled via the status chip to keep the top toolbar clean.

		if (toggle3dViewAction_) {

			toggle3dViewAction_->setIcon(make3DViewIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));

			viewToolbar_->addAction(toggle3dViewAction_);

		}

		if (toggleAssetLibraryDockAction_) {
			toggleAssetLibraryDockAction_->setText(QStringLiteral("Marketplace"));
			toggleAssetLibraryDockAction_->setToolTip(QStringLiteral("Open or hide the asset marketplace"));
			viewToolbar_->addAction(toggleAssetLibraryDockAction_);
		}		// Ensure actions used by the selection toolbar exist before building it.

		if (!toolEditNodesAction_) {

			toolEditNodesAction_ = new QAction(toolIconFor("nodes", palette()), "Edit Nodes", this);

			toolEditNodesAction_->setCheckable(true);

			toolEditNodesAction_->setToolTip("Edit Nodes (A) - Edit path points and curves");

			toolEditNodesAction_->setShortcut(QKeySequence("A"));

		}

		if (!toolCropAction_) {

			toolCropAction_ = new QAction(toolIconFor("crop", palette()), "Crop", this);

			toolCropAction_->setCheckable(true);

			toolCropAction_->setToolTip("Crop - Drag handles to resize canvas");

		}

		if (!toolOffsetAction_) {

			toolOffsetAction_ = new QAction(toolIconFor("offset", palette()), "Offset", this);

			toolOffsetAction_->setToolTip("Offset Path - Create inset or outset of selection");

			toolOffsetAction_->setEnabled(false);

			connect(toolOffsetAction_, &QAction::triggered, this, [this] {

				dialogs_chunk1::offsetSelection(this);

			});

		}

		if (!toolTraceAction_) {

			toolTraceAction_ = new QAction(toolIconFor("trace", palette()), "Trace", this);

			toolTraceAction_->setToolTip("Trace Image - Convert bitmap to vector paths");

			toolTraceAction_->setEnabled(false);

			connect(toolTraceAction_, &QAction::triggered, this, [this] {

				dialogs_chunk1::traceSelectedImage(this);

			});

		}



		// Keep the selection toolbar on its own row when it appears.

		addToolBarBreak();



		// Contextual selection toolbar (LightBurn-like): appears only when there is a selection.

		selectionToolbar_ = addToolBar("Selection");

		selectionToolbar_->setObjectName("SelectionToolbar");

		selectionToolbar_->setMovable(false);

		selectionToolbar_->setFloatable(false);

		selectionToolbar_->setOrientation(Qt::Horizontal);

		selectionToolbar_->setIconSize(QSize(32, 32));

		selectionToolbar_->setToolButtonStyle(Qt::ToolButtonIconOnly);

		selectionToolbar_->setStyleSheet(QStringLiteral(

			"QToolBar { spacing: 6px; padding: 4px; }"

			"QToolButton { padding: 4px 6px; border-radius: 6px; }"

			"QToolButton:hover { background: rgba(255,255,255,0.12); }"

			"QToolButton:checked { background: rgba(64,180,255,0.22); border: 1px solid rgba(64,180,255,0.6); }"

		));



		auto addSel = [this](QAction *a) {

			if (a && selectionToolbar_) selectionToolbar_->addAction(a);

		};



		addSel(groupAction_);

		addSel(ungroupAction_);

		// toolEditNodesAction_ moved to shape tools compartment

		if (toolCropAction_) {

			if (toolCropAction_->icon().isNull()) {

				toolCropAction_->setIcon(toolIconFor("crop", selectionToolbar_->palette()));

			}

			selectionToolbar_->addAction(toolCropAction_);

		}

		selectionToolbar_->addSeparator();

		{
			// Individual Boolean buttons so each one can show a live preview on hover.
			auto makeBtn = [&](QAction *action) -> QToolButton * {
				auto *btn = new QToolButton(selectionToolbar_);
				btn->setAutoRaise(true);
				btn->setDefaultAction(action);
				btn->installEventFilter(this);
				selectionToolbar_->addWidget(btn);
				return btn;
			};
			if (boolUnionAction_)    boolUnionButton_    = makeBtn(boolUnionAction_);
			if (boolSubtractAction_) boolSubtractButton_ = makeBtn(boolSubtractAction_);
			if (boolIntersectAction_) boolIntersectButton_ = makeBtn(boolIntersectAction_);
		}

		selectionToolbar_->addSeparator();

		{

			auto *alignMenuBtn = new QToolButton(selectionToolbar_);

			alignMenuBtn->setAutoRaise(true);

			alignMenuBtn->setPopupMode(QToolButton::InstantPopup);

			alignMenuBtn->setToolTip("Align / Distribute");

			if (alignHCenterAction_) {

				alignMenuBtn->setIcon(alignHCenterAction_->icon());

			} else {

				alignMenuBtn->setIcon(neonIcon(QStyle::SP_ArrowUp));

			}

			auto *alignMenu = new QMenu(alignMenuBtn);

			if (alignLeftAction_) alignMenu->addAction(alignLeftAction_);

			if (alignHCenterAction_) alignMenu->addAction(alignHCenterAction_);

			if (alignRightAction_) alignMenu->addAction(alignRightAction_);

			alignMenu->addSeparator();

			if (alignTopAction_) alignMenu->addAction(alignTopAction_);

			if (alignVCenterAction_) alignMenu->addAction(alignVCenterAction_);

			if (alignBottomAction_) alignMenu->addAction(alignBottomAction_);

			alignMenu->addSeparator();

			if (distributeHCentersAction_) alignMenu->addAction(distributeHCentersAction_);

			if (distributeVCentersAction_) alignMenu->addAction(distributeVCentersAction_);

			if (distributeHGapsAction_) alignMenu->addAction(distributeHGapsAction_);

			if (distributeVGapsAction_) alignMenu->addAction(distributeVGapsAction_);

			if (distributeHGapsAllAction_) alignMenu->addAction(distributeHGapsAllAction_);

			if (distributeVGapsAllAction_) alignMenu->addAction(distributeVGapsAllAction_);

			alignMenuBtn->setMenu(alignMenu);

			selectionToolbar_->addWidget(alignMenuBtn);

		}

		selectionToolbar_->addSeparator();

		{

			auto *centerMenuBtn = new QToolButton(selectionToolbar_);

			centerMenuBtn->setAutoRaise(true);

			centerMenuBtn->setPopupMode(QToolButton::InstantPopup);

			centerMenuBtn->setToolTip("Center");

			if (centerBothAction_) {

				centerMenuBtn->setIcon(centerBothAction_->icon());

			} else {

				centerMenuBtn->setIcon(neonIcon(QStyle::SP_ArrowUp));

			}

			auto *centerMenu = new QMenu(centerMenuBtn);

			if (centerXAction_) centerMenu->addAction(centerXAction_);

			if (centerYAction_) centerMenu->addAction(centerYAction_);

			if (centerBothAction_) centerMenu->addAction(centerBothAction_);

			centerMenuBtn->setMenu(centerMenu);

			selectionToolbar_->addWidget(centerMenuBtn);

		}

		selectionToolbar_->addSeparator();

		{

			auto *flipMenuBtn = new QToolButton(selectionToolbar_);

			flipMenuBtn->setAutoRaise(true);

			flipMenuBtn->setPopupMode(QToolButton::InstantPopup);

			flipMenuBtn->setToolTip("Flip");

			if (flipHorizontalAction_) {

				flipMenuBtn->setIcon(flipHorizontalAction_->icon());

			} else {

				flipMenuBtn->setIcon(neonIcon(QStyle::SP_BrowserReload));

			}

			auto *flipMenu = new QMenu(flipMenuBtn);

			if (flipHorizontalAction_) flipMenu->addAction(flipHorizontalAction_);

			if (flipVerticalAction_) flipMenu->addAction(flipVerticalAction_);

			flipMenuBtn->setMenu(flipMenu);

			selectionToolbar_->addWidget(flipMenuBtn);

		}

		selectionToolbar_->addSeparator();

		{

			auto *arrangeMenuBtn = new QToolButton(selectionToolbar_);

			arrangeMenuBtn->setAutoRaise(true);

			arrangeMenuBtn->setPopupMode(QToolButton::InstantPopup);

			arrangeMenuBtn->setToolTip("Arrange");

			if (bringToFrontAction_) {

				arrangeMenuBtn->setIcon(bringToFrontAction_->icon());

			} else {

				arrangeMenuBtn->setIcon(neonIcon(QStyle::SP_ArrowUp));

			}

			auto *arrangeMenu = new QMenu(arrangeMenuBtn);

			if (bringToFrontAction_) arrangeMenu->addAction(bringToFrontAction_);

			if (sendToBackAction_) arrangeMenu->addAction(sendToBackAction_);

			arrangeMenu->addSeparator();

			if (bringForwardAction_) arrangeMenu->addAction(bringForwardAction_);

			if (sendBackwardAction_) arrangeMenu->addAction(sendBackwardAction_);

			arrangeMenuBtn->setMenu(arrangeMenu);

			selectionToolbar_->addWidget(arrangeMenuBtn);

		}

		selectionToolbar_->addSeparator();

		{

			auto *layerMenuBtn = new QToolButton(selectionToolbar_);

			layerMenuBtn->setAutoRaise(true);

			layerMenuBtn->setPopupMode(QToolButton::InstantPopup);

			layerMenuBtn->setToolTip("Layer");

			if (layerUpAction_) {

				layerMenuBtn->setIcon(layerUpAction_->icon());

			} else {

				layerMenuBtn->setIcon(neonIcon(QStyle::SP_ArrowUp));

			}

			auto *layerMenu = new QMenu(layerMenuBtn);

			if (layerUpAction_) layerMenu->addAction(layerUpAction_);

			if (layerDownAction_) layerMenu->addAction(layerDownAction_);

			layerMenu->addSeparator();

			if (layerNewAction_) layerMenu->addAction(layerNewAction_);

			if (layerMaskAction_) layerMenu->addAction(layerMaskAction_);

			layerMenuBtn->setMenu(layerMenu);

			selectionToolbar_->addWidget(layerMenuBtn);

		}

		if (arrayAction_) {

			selectionToolbar_->addAction(arrayAction_);

		}

		selectionToolbar_->addSeparator();



		// Output checkbox

		auto *outputCheck = new QCheckBox("Output", selectionToolbar_);

		outputCheck->setTristate(true);

		outputCheck->setToolTip("Enable/disable selected objects for output");

		selectionToolbar_->addWidget(outputCheck);

		connectCheckStateChangedCompat(outputCheck, this, [this, outputCheck](Qt::CheckState state) {

			if (state == Qt::PartiallyChecked) {

				return;

			}

			if (!preview_) return;

			const QVector<int> sel = preview_->selectedShapeIndices();

			if (sel.isEmpty()) return;

			setOutputEnabledForSelection(sel, state == Qt::Checked);

		});



		selectionToolbar_->addSeparator();



		// Size controls

		auto *widthLabel = new QLabel("W:", selectionToolbar_);

		selectionToolbar_->addWidget(widthLabel);

		auto *widthSpin = new QDoubleSpinBox(selectionToolbar_);

		widthSpin->setDecimals(2);

		widthSpin->setRange(0.01, 100000.0);

		widthSpin->setSuffix(" mm");

		widthSpin->setKeyboardTracking(false);

		widthSpin->setMaximumWidth(100);

		widthSpin->setToolTip("Selection width");

		selectionToolbar_->addWidget(widthSpin);



		auto *heightLabel = new QLabel("H:", selectionToolbar_);

		selectionToolbar_->addWidget(heightLabel);

		auto *heightSpin = new QDoubleSpinBox(selectionToolbar_);

		heightSpin->setDecimals(2);

		heightSpin->setRange(0.01, 100000.0);

		heightSpin->setSuffix(" mm");

		heightSpin->setKeyboardTracking(false);

		heightSpin->setMaximumWidth(100);

		heightSpin->setToolTip("Selection height");

		selectionToolbar_->addWidget(heightSpin);



		auto *lockAspect = new QCheckBox("Lock", selectionToolbar_);

		lockAspect->setToolTip("Lock aspect ratio");
		lockAspect->setChecked(true);

		selectionToolbar_->addWidget(lockAspect);



		// Store references for later updates

		selectionOutputCheck_ = outputCheck;

		selectionWidthSpin_ = widthSpin;

		selectionHeightSpin_ = heightSpin;

		selectionLockAspectCheck_ = lockAspect;



		// Connect size spinboxes

		connect(widthSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this, widthSpin, heightSpin, lockAspect](double w) {

			if (!preview_ || syncingSelectionSizeUi_) return;

			const QVector<int> sel = preview_->selectedShapeIndices();

			if (sel.isEmpty()) return;

			syncingSelectionSizeUi_ = true;

			if (lockAspect->isChecked() && selectionAspectRatio_ > 0.0) {

				const double h = w / selectionAspectRatio_;

				heightSpin->setValue(h);

				resizeSelection(sel, w, h);

			} else {

				resizeSelection(sel, w, heightSpin->value());

			}

			syncingSelectionSizeUi_ = false;

		});

		connect(heightSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this, widthSpin, heightSpin, lockAspect](double h) {

			if (!preview_ || syncingSelectionSizeUi_) return;

			const QVector<int> sel = preview_->selectedShapeIndices();

			if (sel.isEmpty()) return;

			syncingSelectionSizeUi_ = true;

			if (lockAspect->isChecked() && selectionAspectRatio_ > 0.0) {

				const double w = h * selectionAspectRatio_;

				widthSpin->setValue(w);

				resizeSelection(sel, w, h);

			} else {

				resizeSelection(sel, widthSpin->value(), h);

			}

			syncingSelectionSizeUi_ = false;

		});



		// Add Offset/Trace actions and Image Tools button

		selectionToolbar_->addSeparator();

		if (toolOffsetAction_) {

			if (toolOffsetAction_->icon().isNull()) {

				toolOffsetAction_->setIcon(toolIconFor("offset", selectionToolbar_->palette()));

			}

			selectionToolbar_->addAction(toolOffsetAction_);

		}

		if (toolTraceAction_) {

			if (toolTraceAction_->icon().isNull()) {

				toolTraceAction_->setIcon(toolIconFor("trace", selectionToolbar_->palette()));

			}

			selectionToolbar_->addAction(toolTraceAction_);

		}

		selectionToolbar_->addSeparator();



		// Raster settings button (opens compact raster settings panel)

		auto *rasterSettingsBtn = new QToolButton(selectionToolbar_);

		rasterSettingsBtn->setIcon(makeRasterSettingsIcon(QColor(125, 249, 255), QColor(255, 255, 255)));

		rasterSettingsBtn->setToolTip("Image Raster Settings - Open compact raster mode panel");

		rasterSettingsBtn->setAutoRaise(true);

		rasterSettingsBtn->setCheckable(true);

		connect(rasterSettingsBtn, &QToolButton::toggled, this, [this](bool checked) {

			if (!rasterSettingsDock_) return;

			rasterSettingsDock_->setVisible(checked);

			if (checked) {

				repositionCanvasOverlays();
				rasterSettingsDock_->raise();

				if (preview_ && preview_->isStructuredMode()) {

					const QVector<int> indices = preview_->selectedShapeIndices();

					if (!indices.isEmpty()) {

						updateImageRasterOverrideUi(indices);

					}

				}

			}

		});

		selectionToolbar_->addWidget(rasterSettingsBtn);

		if (rasterSettingsDock_) {

			QSignalBlocker b(rasterSettingsBtn);

			rasterSettingsBtn->setChecked(rasterSettingsDock_->isVisible());

		}



		// AI button (compartment-first; advanced operations are launched from the compartment)

		auto *aiToolsBtn = new QToolButton(selectionToolbar_);

		aiToolsBtn->setIcon(makeAiToolsIcon(QColor(160, 32, 240), QColor(255, 255, 255)));

		aiToolsBtn->setToolTip("AI Compartment - Remove background, upscale, enhance images with AI");

		aiToolsBtn->setAutoRaise(true);

		aiToolsBtn->setCheckable(true);

		connect(aiToolsBtn, &QToolButton::clicked, this, [this](bool checked) {
			if (aiToolsCompartment_) {
				aiToolsCompartment_->setVisible(checked);
				if (checked) {
					repositionCanvasOverlays();
					aiToolsCompartment_->raise();
				}
			}
		});

		selectionToolbar_->addWidget(aiToolsBtn);



		if (aiToolsCompartment_) {
			QSignalBlocker b(aiToolsBtn);
			aiToolsBtn->setChecked(aiToolsCompartment_->isVisible());
		}



		auto *imageToolsBtn = new QToolButton(selectionToolbar_);

		imageToolsBtn->setText("Image Tools");

		imageToolsBtn->setAutoRaise(true);

		imageToolsBtn->setPopupMode(QToolButton::InstantPopup);

		imageToolsBtn->setToolTip("Image processing and tools");

		auto *imageMenu = new QMenu(imageToolsBtn);

		auto *traceAct = imageMenu->addAction("Trace Imageâ€¦");

		auto *alphaOutlineAct = imageMenu->addAction("Alpha Outline");

		auto *autoSplitAct = imageMenu->addAction("Auto-split (preview)â€¦");

		auto *hueSplitAct = imageMenu->addAction("Split into hue layers");

		imageMenu->addSeparator();

		auto *imagePropsAct = imageMenu->addAction("Image Propertiesâ€¦");

		connect(traceAct, &QAction::triggered, this, [this] { traceSelectedImage(); });

		connect(alphaOutlineAct, &QAction::triggered, this, [this] { traceSelectedImageAlphaOutline(); });

		connect(autoSplitAct, &QAction::triggered, this, [this] { autoSplitSelectedImagePreview(); });

		connect(hueSplitAct, &QAction::triggered, this, [this] { splitSelectedImageIntoHueLayers(); });

		connect(imagePropsAct, &QAction::triggered, this, [this] { showImagePropertiesDialog(); });

		imageToolsBtn->setMenu(imageMenu);

		selectionToolbar_->addWidget(imageToolsBtn);

		imageToolsButton_ = imageToolsBtn;



		updateSelectionToolbarVisibility();



		// Layer properties toolbar (shown when layer swatch clicked)

		addToolBarBreak();

		layerPropsToolbar_ = addToolBar("Layer Properties");

		layerPropsToolbar_->setObjectName("LayerPropertiesToolbar");

		layerPropsToolbar_->setMovable(false);

		layerPropsToolbar_->setFloatable(false);

		layerPropsToolbar_->setStyleSheet(QStringLiteral(

			"QToolBar { spacing: 6px; padding: 4px; }"

		));



		auto *layerNameLabel = new QLabel("Layer:", layerPropsToolbar_);

		layerPropsToolbar_->addWidget(layerNameLabel);

		auto *layerName = new QLineEdit(layerPropsToolbar_);

		layerName->setPlaceholderText("Layer name");

		layerName->setMaximumWidth(150);

		layerPropsToolbar_->addWidget(layerName);

		layerPropsToolbarName_ = layerName;



		layerPropsToolbar_->addSeparator();



		auto *layerTypeLabel = new QLabel("Type:", layerPropsToolbar_);

		layerPropsToolbar_->addWidget(layerTypeLabel);

		auto *layerType = new QComboBox(layerPropsToolbar_);

		layerType->addItem(opTypeToDisplayName(laserapp::LayerOperationType::Cut));

		layerType->addItem(opTypeToDisplayName(laserapp::LayerOperationType::Engrave));

		layerType->addItem(QStringLiteral("Score"));

		layerType->addItem(opTypeToDisplayName(laserapp::LayerOperationType::Tool));

		layerType->addItem(opTypeToDisplayName(laserapp::LayerOperationType::Label));

		layerType->setMaximumWidth(100);

		layerPropsToolbar_->addWidget(layerType);

		layerPropsToolbarType_ = layerType;



		layerPropsToolbar_->addSeparator();



		auto *layerModeLabel = new QLabel("Mode:", layerPropsToolbar_);

		layerPropsToolbar_->addWidget(layerModeLabel);

		auto *layerMode = new QComboBox(layerPropsToolbar_);

		layerMode->addItem(engraveModeToDisplayName(laserapp::EngraveMode::Fill));

		layerMode->addItem(engraveModeToDisplayName(laserapp::EngraveMode::Line));

		layerMode->setMaximumWidth(100);

		layerPropsToolbar_->addWidget(layerMode);

		layerPropsToolbarMode_ = layerMode;



		layerPropsToolbar_->addSeparator();



		auto *layerSpeedLabel = new QLabel("Speed:", layerPropsToolbar_);

		layerPropsToolbar_->addWidget(layerSpeedLabel);

		auto *layerSpeed = new QDoubleSpinBox(layerPropsToolbar_);

		layerSpeed->setDecimals(2);

		layerSpeed->setRange(0.01, 2000.0);

		layerSpeed->setSuffix(" mm/s");

		layerSpeed->setMaximumWidth(100);

		layerSpeed->setKeyboardTracking(false);

		layerPropsToolbar_->addWidget(layerSpeed);

		layerPropsToolbarSpeed_ = layerSpeed;



		layerPropsToolbar_->addSeparator();



		auto *layerPowerLabel = new QLabel("Power:", layerPropsToolbar_);

		layerPropsToolbar_->addWidget(layerPowerLabel);

		auto *layerPower = new QDoubleSpinBox(layerPropsToolbar_);

		layerPower->setDecimals(1);

		layerPower->setRange(0.0, 100.0);

		layerPower->setSuffix(" %");

		layerPower->setMaximumWidth(80);

		layerPower->setKeyboardTracking(false);

		layerPropsToolbar_->addWidget(layerPower);

		layerPropsToolbarPower_ = layerPower;



		layerPropsToolbar_->addSeparator();



		auto *layerPassesLabel = new QLabel("Passes:", layerPropsToolbar_);

		layerPropsToolbar_->addWidget(layerPassesLabel);

		auto *layerPasses = new QSpinBox(layerPropsToolbar_);

		layerPasses->setRange(1, 100);

		layerPasses->setMaximumWidth(70);

		layerPasses->setKeyboardTracking(false);

		layerPropsToolbar_->addWidget(layerPasses);

		layerPropsToolbarPasses_ = layerPasses;

		layerPropsToolbar_->addSeparator();

		// --- Wobble effect toggle ---
		auto *layerWobbleCheck = new QCheckBox("Wobble", layerPropsToolbar_);
		layerWobbleCheck->setToolTip("Apply wobble oscillation to cut paths for wider kerf or textured engraving");
		layerPropsToolbar_->addWidget(layerWobbleCheck);
		layerPropsToolbarWobble_ = layerWobbleCheck;

		auto *layerWobblePattern = new QComboBox(layerPropsToolbar_);
		layerWobblePattern->addItem("Circle", 0);
		layerWobblePattern->addItem("Sine", 1);
		layerWobblePattern->addItem("SawTooth", 2);
		layerWobblePattern->addItem("Square", 3);
		layerWobblePattern->addItem("Gear", 5);
		layerWobblePattern->addItem("Meander", 6);
		layerWobblePattern->addItem("Figure-8", 7);
		layerWobblePattern->addItem("Spiral", 9);
		layerWobblePattern->setMaximumWidth(85);
		layerWobblePattern->setEnabled(false);
		layerPropsToolbar_->addWidget(layerWobblePattern);
		layerPropsToolbarWobblePattern_ = layerWobblePattern;

		layerPropsToolbar_->addSeparator();

		// --- Fill strategy override ---
		auto *layerFillLabel = new QLabel("Fill:", layerPropsToolbar_);
		layerPropsToolbar_->addWidget(layerFillLabel);
		auto *layerFillStrategy = new QComboBox(layerPropsToolbar_);
		layerFillStrategy->addItem("Default", -1);
		layerFillStrategy->addItem("Scanline", 0);
		layerFillStrategy->addItem("Cross-Hatch", 1);
		layerFillStrategy->addItem("Eulerian", 2);
		layerFillStrategy->addItem("Spiral", 3);
		layerFillStrategy->setMaximumWidth(95);
		layerFillStrategy->setToolTip("Fill pattern strategy for engrave-fill layers");
		layerPropsToolbar_->addWidget(layerFillStrategy);
		layerPropsToolbarFillStrategy_ = layerFillStrategy;

		layerPropsToolbar_->addSeparator();

		// --- Penbox selector ---
		auto *layerPenboxLabel = new QLabel("Penbox:", layerPropsToolbar_);
		layerPropsToolbar_->addWidget(layerPenboxLabel);
		auto *layerPenbox = new QComboBox(layerPropsToolbar_);
		layerPenbox->addItem("(None)", QString());
		// Populate from PenboxLibrary
		{
			const auto allPb = laserapp::PenboxLibrary::instance().allPenboxes();
			for (const auto &pb : allPb) {
				layerPenbox->addItem(pb.name, pb.name);
			}
		}
		layerPenbox->setMaximumWidth(120);
		layerPenbox->setToolTip("Per-pass parameter modifier (power ramp, Z step, speed ramp)");
		layerPropsToolbar_->addWidget(layerPenbox);
		layerPropsToolbarPenbox_ = layerPenbox;

		layerPropsToolbar_->addSeparator();



		auto *layerVisibleCheck = new QCheckBox("Visible", layerPropsToolbar_);

		layerPropsToolbar_->addWidget(layerVisibleCheck);

		layerPropsToolbarVisible_ = layerVisibleCheck;



		auto *layerLockedCheck = new QCheckBox("Locked", layerPropsToolbar_);

		layerPropsToolbar_->addWidget(layerLockedCheck);

		layerPropsToolbarLocked_ = layerLockedCheck;



		layerPropsToolbar_->setVisible(false);



		// Connect layer property changes

		connect(layerName, &QLineEdit::editingFinished, this, [this, layerName]() {

			if (syncingLayerBasicUi_ || !structuredDoc_.has_value()) return;

			const int idx = qBound(0, activeLayerIndex_, structuredDoc_->layers.size() - 1);

			if (idx >= 0 && idx < structuredDoc_->layers.size()) {

				structuredDoc_->layers[idx].name = layerName->text();

				keepLayerPropsOnSelectionChange_ = true;
				applyDocument(*structuredDoc_, true);

				syncLayersUiFromDoc();

			}

		});

		connect(layerType, QOverload<int>::of(&QComboBox::activated), this, [this, layerType](int) {

			if (syncingLayerBasicUi_ || !structuredDoc_.has_value()) return;

			const int idx = qBound(0, activeLayerIndex_, structuredDoc_->layers.size() - 1);

			if (idx >= 0 && idx < structuredDoc_->layers.size()) {

				const int typeIdx = layerType->currentIndex();
				structuredDoc_->layers[idx].opType = opTypeFromIndex(typeIdx);

				if (structuredDoc_->layers[idx].opType == laserapp::LayerOperationType::Engrave) {

					structuredDoc_->layers[idx].engraveMode =
						(typeIdx == 2) ? laserapp::EngraveMode::Line : laserapp::EngraveMode::Fill;

				}

				keepLayerPropsOnSelectionChange_ = true;
				applyDocument(*structuredDoc_, true);

				syncLayersUiFromDoc();

				syncLayerToolbarFromDoc();

			}

		});

		connect(layerMode, QOverload<int>::of(&QComboBox::activated), this, [this, layerMode](int) {

			if (syncingLayerBasicUi_ || !structuredDoc_.has_value()) return;

			const int idx = qBound(0, activeLayerIndex_, structuredDoc_->layers.size() - 1);

			if (idx >= 0 && idx < structuredDoc_->layers.size() &&

				structuredDoc_->layers[idx].opType == laserapp::LayerOperationType::Engrave) {

				structuredDoc_->layers[idx].engraveMode = engraveModeFromIndex(layerMode->currentIndex());

				keepLayerPropsOnSelectionChange_ = true;
				applyDocument(*structuredDoc_, true);

				syncLayersUiFromDoc();

			}

		});

		connect(layerSpeed, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this, layerSpeed](double) {

			if (syncingLayerBasicUi_ || !structuredDoc_.has_value()) return;

			const int idx = qBound(0, activeLayerIndex_, structuredDoc_->layers.size() - 1);

			if (idx >= 0 && idx < structuredDoc_->layers.size()) {

				structuredDoc_->layers[idx].feedRateMmPerMin = std::max(0.01, layerSpeed->value()) * 60.0;

				keepLayerPropsOnSelectionChange_ = true;
				applyDocument(*structuredDoc_, true);

			}

		});

		connect(layerPower, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this, layerPower](double) {

			if (syncingLayerBasicUi_ || !structuredDoc_.has_value()) return;

			const int idx = qBound(0, activeLayerIndex_, structuredDoc_->layers.size() - 1);

			if (idx >= 0 && idx < structuredDoc_->layers.size()) {

				const int s = int(std::lround(std::clamp(layerPower->value(), 0.0, 100.0) * 10.0));

				structuredDoc_->layers[idx].powerS = std::clamp(s, 0, 1000);

				keepLayerPropsOnSelectionChange_ = true;
				applyDocument(*structuredDoc_, true);

			}

		});

		connect(layerPasses, QOverload<int>::of(&QSpinBox::valueChanged), this, [this, layerPasses](int) {

			if (syncingLayerBasicUi_ || !structuredDoc_.has_value()) return;

			const int idx = qBound(0, activeLayerIndex_, structuredDoc_->layers.size() - 1);

			if (idx >= 0 && idx < structuredDoc_->layers.size()) {

				structuredDoc_->layers[idx].passes = layerPasses->value();

				keepLayerPropsOnSelectionChange_ = true;
				applyDocument(*structuredDoc_, true);

			}

		});

		// --- Wobble connections ---
		connect(layerWobbleCheck, &QCheckBox::toggled, this, [this, layerWobbleCheck, layerWobblePattern](bool on) {
			layerWobblePattern->setEnabled(on);
			if (syncingLayerBasicUi_ || !structuredDoc_.has_value()) return;
			const int idx = qBound(0, activeLayerIndex_, structuredDoc_->layers.size() - 1);
			if (idx >= 0 && idx < structuredDoc_->layers.size()) {
				structuredDoc_->layers[idx].wobbleEnabled = on;
				keepLayerPropsOnSelectionChange_ = true;
				applyDocument(*structuredDoc_, true);
			}
		});
		connect(layerWobblePattern, QOverload<int>::of(&QComboBox::activated), this, [this, layerWobblePattern](int) {
			if (syncingLayerBasicUi_ || !structuredDoc_.has_value()) return;
			const int idx = qBound(0, activeLayerIndex_, structuredDoc_->layers.size() - 1);
			if (idx >= 0 && idx < structuredDoc_->layers.size()) {
				structuredDoc_->layers[idx].wobblePattern = layerWobblePattern->currentData().toInt();
				keepLayerPropsOnSelectionChange_ = true;
				applyDocument(*structuredDoc_, true);
			}
		});

		// --- Fill strategy connection ---
		connect(layerFillStrategy, QOverload<int>::of(&QComboBox::activated), this, [this, layerFillStrategy](int) {
			if (syncingLayerBasicUi_ || !structuredDoc_.has_value()) return;
			const int idx = qBound(0, activeLayerIndex_, structuredDoc_->layers.size() - 1);
			if (idx >= 0 && idx < structuredDoc_->layers.size()) {
				structuredDoc_->layers[idx].fillStrategy = layerFillStrategy->currentData().toInt();
				keepLayerPropsOnSelectionChange_ = true;
				applyDocument(*structuredDoc_, true);
			}
		});

		// --- Penbox connection ---
		connect(layerPenbox, QOverload<int>::of(&QComboBox::activated), this, [this, layerPenbox](int) {
			if (syncingLayerBasicUi_ || !structuredDoc_.has_value()) return;
			const int idx = qBound(0, activeLayerIndex_, structuredDoc_->layers.size() - 1);
			if (idx >= 0 && idx < structuredDoc_->layers.size()) {
				structuredDoc_->layers[idx].penboxName = layerPenbox->currentData().toString();
				keepLayerPropsOnSelectionChange_ = true;
				applyDocument(*structuredDoc_, true);
			}
		});

		connect(layerVisibleCheck, &QCheckBox::toggled, this, [this, layerVisibleCheck](bool on) {

			if (syncingLayerBasicUi_ || !structuredDoc_.has_value()) return;

			const int idx = qBound(0, activeLayerIndex_, structuredDoc_->layers.size() - 1);

			if (idx >= 0 && idx < structuredDoc_->layers.size()) {

				structuredDoc_->layers[idx].visible = on;

				keepLayerPropsOnSelectionChange_ = true;
				applyDocument(*structuredDoc_, true);

				syncLayersUiFromDoc();

			}

		});

		connect(layerLockedCheck, &QCheckBox::toggled, this, [this, layerLockedCheck](bool on) {

			if (syncingLayerBasicUi_ || !structuredDoc_.has_value()) return;

			const int idx = qBound(0, activeLayerIndex_, structuredDoc_->layers.size() - 1);

			if (idx >= 0 && idx < structuredDoc_->layers.size()) {

				structuredDoc_->layers[idx].locked = on;

				keepLayerPropsOnSelectionChange_ = true;
				applyDocument(*structuredDoc_, true);

				syncLayersUiFromDoc();

			}

		});



		// Image properties toolbar (shown when image selected)

		addToolBarBreak();

		imagePropsToolbar_ = addToolBar("Image Properties");

		imagePropsToolbar_->setObjectName("ImagePropertiesToolbar");

		imagePropsToolbar_->setMovable(false);

		imagePropsToolbar_->setFloatable(false);

		imagePropsToolbar_->setStyleSheet(QStringLiteral(

			"QToolBar { spacing: 8px; padding: 6px; background: rgba(30,40,50,0.8); border-bottom: 1px solid rgba(255,255,255,0.1); }"

			"QComboBox, QSpinBox { background: rgba(255,255,255,0.05); border: 1px solid rgba(255,255,255,0.15); border-radius: 4px; padding: 2px 4px; }"

			"QComboBox:focus, QSpinBox:focus { border: 1px solid rgba(64,180,255,0.6); }"

		));



		auto *rasterModeLabel = new QLabel("Raster:", imagePropsToolbar_);

		rasterModeLabel->setStyleSheet("color: rgba(255,255,255,170); font-weight: 600; font-size: 11px;");

		imagePropsToolbar_->addWidget(rasterModeLabel);

		auto *rasterMode = new QComboBox(imagePropsToolbar_);

		rasterMode->addItem("None", -1);

		rasterMode->addItem("Grayscale (var)", int(laserapp::RasterMode::GrayscalePower));

		rasterMode->addItem("Grayscale (fix)", int(laserapp::RasterMode::GrayscaleFixedPower));

		rasterMode->addItem("Jarvis", int(laserapp::RasterMode::JarvisDither));

		rasterMode->addItem("F-S", int(laserapp::RasterMode::FloydSteinbergDither));

		rasterMode->addItem("Atkinson", int(laserapp::RasterMode::AtkinsonDither));

		rasterMode->addItem("Bayer 4x4", int(laserapp::RasterMode::Bayer4x4Halftone));

		rasterMode->addItem("Bayer 8x8", int(laserapp::RasterMode::Bayer8x8Halftone));

		rasterMode->setMaximumWidth(110);

		imagePropsToolbar_->addWidget(rasterMode);

		imagePropsToolbarMode_ = rasterMode;



		imagePropsToolbar_->addSeparator();



		// Brightness with drag-adjustable label

		auto *brightness = new QSpinBox(imagePropsToolbar_);

		brightness->setRange(-100, 100);

		brightness->setMaximumWidth(60);

		auto *brightnessLabel = new DragAdjustLabel("Brightness", brightness, imagePropsToolbar_);

		brightnessLabel->setMaximumWidth(70);

		imagePropsToolbar_->addWidget(brightnessLabel);

		imagePropsToolbar_->addWidget(brightness);

		imagePropsToolbarBrightness_ = brightness;



		// Contrast with drag-adjustable label

		auto *contrast = new QSpinBox(imagePropsToolbar_);

		contrast->setRange(-100, 100);

		contrast->setMaximumWidth(60);

		auto *contrastLabel = new DragAdjustLabel("Contrast", contrast, imagePropsToolbar_);

		contrastLabel->setMaximumWidth(70);

		imagePropsToolbar_->addWidget(contrastLabel);

		imagePropsToolbar_->addWidget(contrast);

		imagePropsToolbarContrast_ = contrast;



		// Sharpen with drag-adjustable label

		auto *sharpen = new QSpinBox(imagePropsToolbar_);

		sharpen->setRange(0, 100);

		sharpen->setMaximumWidth(60);

		auto *sharpenLabel = new DragAdjustLabel("Sharpen", sharpen, imagePropsToolbar_);

		sharpenLabel->setMaximumWidth(70);

		imagePropsToolbar_->addWidget(sharpenLabel);

		imagePropsToolbar_->addWidget(sharpen);

		imagePropsToolbarSharpen_ = sharpen;



		imagePropsToolbar_->addSeparator();



		// DPI with drag-adjustable label

		auto *dpi = new QSpinBox(imagePropsToolbar_);

		dpi->setRange(50, 20000);

		dpi->setValue(254);

		dpi->setMaximumWidth(60);

		auto *dpiLabel = new DragAdjustLabel("DPI", dpi, imagePropsToolbar_);

		dpiLabel->setMaximumWidth(50);

		imagePropsToolbar_->addWidget(dpiLabel);

		imagePropsToolbar_->addWidget(dpi);

		imagePropsToolbarDpi_ = dpi;



		// Levels with drag-adjustable label

		auto *levels = new QSpinBox(imagePropsToolbar_);

		levels->setRange(2, 256);

		levels->setValue(256);

		levels->setMaximumWidth(60);

		auto *levelsLabel = new DragAdjustLabel("Levels", levels, imagePropsToolbar_);

		levelsLabel->setMaximumWidth(50);

		imagePropsToolbar_->addWidget(levelsLabel);

		imagePropsToolbar_->addWidget(levels);

		imagePropsToolbarLevels_ = levels;



		imagePropsToolbar_->addSeparator();



		auto *invertCheck = new QCheckBox("Invert", imagePropsToolbar_);

		imagePropsToolbar_->addWidget(invertCheck);

		imagePropsToolbarInvert_ = invertCheck;



		auto *bidirCheck = new QCheckBox("Bidirectional", imagePropsToolbar_);

		imagePropsToolbar_->addWidget(bidirCheck);

		imagePropsToolbarBidir_ = bidirCheck;



		imagePropsToolbar_->setVisible(false);
		// Hide permanently - raster compartment handles this now
		imagePropsToolbar_->setMaximumHeight(0);

		if (mainToolbar_) {
			mainToolbar_->setVisible(false);
			mainToolbar_->setMaximumHeight(0);
		}
		if (machineToolbar_) {
			machineToolbar_->setVisible(false);
			machineToolbar_->setMaximumHeight(0);
		}
		if (editToolbar_) {
			editToolbar_->setVisible(false);
			editToolbar_->setMaximumHeight(0);
		}
		if (viewToolbar_) {
			viewToolbar_->setVisible(false);
			viewToolbar_->setMaximumHeight(0);
		}
		if (selectionToolbar_) {
			selectionToolbar_->setVisible(false);
			selectionToolbar_->setMaximumHeight(0);
		}
		if (layerPropsToolbar_) {
			layerPropsToolbar_->setVisible(false);
			layerPropsToolbar_->setMaximumHeight(0);
		}

		// Connect image property changes

		connect(rasterMode, QOverload<int>::of(&QComboBox::activated), this, [this, rasterMode](int) {

			if (syncingRasterUi_) return;

			const int mode = rasterMode->currentData().toInt();

			if (mode < 0) {

				setRasterOverridesEnabledForSelectedImage(false);

				return;

			}

			setRasterOverridesEnabledForSelectedImage(true);

			setRasterOverrideFieldForSelectedImage("Raster Mode", [mode](laserapp::SvgShape &s) {

				s.rasterModeOverride = mode;

			});

		});

		connect(brightness, QOverload<int>::of(&QSpinBox::valueChanged), this, [this, brightness](int) {

			if (syncingRasterUi_) return;

			setRasterOverrideFieldForSelectedImage("Brightness", [brightness](laserapp::SvgShape &s) {

				s.rasterBrightnessOverride = brightness->value();

			});

		});

		connect(contrast, QOverload<int>::of(&QSpinBox::valueChanged), this, [this, contrast](int) {

			if (syncingRasterUi_) return;

			setRasterOverrideFieldForSelectedImage("Contrast", [contrast](laserapp::SvgShape &s) {

				s.rasterContrastOverride = contrast->value();

			});

		});

		connect(sharpen, QOverload<int>::of(&QSpinBox::valueChanged), this, [this, sharpen](int) {

			if (syncingRasterUi_) return;

			setRasterOverrideFieldForSelectedImage("Sharpen", [sharpen](laserapp::SvgShape &s) {

				s.rasterSharpenOverride = sharpen->value();

			});

		});

		connect(dpi, QOverload<int>::of(&QSpinBox::valueChanged), this, [this, dpi](int) {

			if (syncingRasterUi_) return;

			setRasterOverrideFieldForSelectedImage("DPI", [dpi](laserapp::SvgShape &s) {

				s.rasterDpiOverride = dpi->value();

			});

		});

		connect(levels, QOverload<int>::of(&QSpinBox::valueChanged), this, [this, levels](int) {

			if (syncingRasterUi_) return;

			setRasterOverrideFieldForSelectedImage("Power Levels", [levels](laserapp::SvgShape &s) {

				s.rasterPowerLevelsOverride = levels->value();

			});

		});

		connect(invertCheck, &QCheckBox::toggled, this, [this, invertCheck](bool on) {

			if (syncingRasterUi_) return;

			setRasterOverrideFieldForSelectedImage("Invert", [on](laserapp::SvgShape &s) {

				s.rasterInvertOverride = on;

			});

		});

		connect(bidirCheck, &QCheckBox::toggled, this, [this, bidirCheck](bool on) {

			if (syncingRasterUi_) return;

			setRasterOverrideFieldForSelectedImage("Bidirectional", [on](laserapp::SvgShape &s) {

				s.rasterBidirectionalOverride = on;

			});

		});

	}

void MainWindow::createLeftToolBar() {
	// Deprecated: tools now use compartment system via createToolCompartments()
}

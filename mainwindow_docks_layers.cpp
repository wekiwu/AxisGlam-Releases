// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "mainwindow.h"
#include "themed_overlay_widget.h"
#include "icons_helpers.h"
#include "layer_item_delegate.h"
#include "reorderable_operations_table.h"
#include "advanced_layer_properties_compartment.h"
#include "profiles_manager.h"
#include "camera_dock_widget.h"
#include "grbl_controller.h"

#include <QWidget>
#include <QDockWidget>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QToolButton>
#include <QToolBar>
#include <QLineEdit>
#include <QComboBox>
#include <QSpinBox>
#include <QDoubleSpinBox>
#include <QCheckBox>
#include <QHeaderView>
#include <QPainter>
#include <QPixmap>
#include <QIcon>
#include <QColor>
#include <QPalette>
#include <QSignalBlocker>
#include <QAbstractItemView>
#include <QAbstractButton>
#include <QGridLayout>
#include <QActionGroup>
#include <QShortcut>
#include <QInputDialog>
#include <QColorDialog>
#include <QSettings>
#include <QToolTip>
#include <QMenu>
#include <QFormLayout>
#include <QDialogButtonBox>
#include <QDialog>

void MainWindow::createLayersDock() {

	// Layers table section — lives INSIDE layerPaletteOverlay_ so both panels
	// share one ThemedOverlayWidget container (one background, one border).
	layersDock_ = new QWidget(layerPaletteOverlay_);

	layersDock_->setObjectName(QStringLiteral("LayersOverlay"));

	layersDock_->setAttribute(Qt::WA_StyledBackground, true);

	layersDock_->setStyleSheet(

		"QWidget#LayersOverlay { background: transparent; border: none; }");

	layersDock_->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
	layersDock_->setMinimumWidth(396);  // Layer(~80) + Type(72) + Mode(48) + Speed(55) + Power(55) + Passes(44) + Flags(40) + padding


	auto *container = layersDock_;

	auto *layout = new QVBoxLayout(container);

	layout->setContentsMargins(6, 6, 6, 6);

	layout->setSpacing(6);



	const auto panelLabelStyle = QStringLiteral(

		"QLabel { color: rgba(79,170,255,0.7); font-size: 9px; font-weight: 600; "

		"letter-spacing: 0.5px; background: transparent; border: none; }");

	auto *title = new QLabel("LAYERS", container);

	title->setStyleSheet(panelLabelStyle);

	layout->addWidget(title);

	// Create table widget for layers with resizable columns

	layersTable_ = new ReorderableOperationsTable(container);

	layersTable_->setColumnCount(8);

	layersTable_->setHorizontalHeaderLabels({"Layer", "Type", "Mode", "Speed", "Power", "Passes", "Machine", ""});
	{
		auto *hdr = layersTable_->horizontalHeader();
		hdr->setSectionResizeMode(0, QHeaderView::Stretch);
		hdr->setSectionResizeMode(1, QHeaderView::Interactive);
		hdr->setSectionResizeMode(2, QHeaderView::Interactive);
		hdr->setSectionResizeMode(3, QHeaderView::Interactive);
		hdr->setSectionResizeMode(4, QHeaderView::Interactive);
		hdr->setSectionResizeMode(5, QHeaderView::Interactive);
		hdr->setSectionResizeMode(6, QHeaderView::Interactive);
		hdr->setSectionResizeMode(7, QHeaderView::Stretch);
		hdr->setStretchLastSection(true);
		hdr->setDefaultSectionSize(100);
		hdr->setSectionsMovable(false);
		// Tooltips for truncated units
		layersTable_->horizontalHeaderItem(3)->setToolTip("Speed (mm/s)");
		layersTable_->horizontalHeaderItem(4)->setToolTip("Power (%)");
		layersTable_->horizontalHeaderItem(6)->setToolTip("Target machine (empty = active machine)");
	}

	layersTable_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	layersTable_->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	layersTable_->setSelectionBehavior(QAbstractItemView::SelectRows);

	layersTable_->setSelectionMode(QAbstractItemView::SingleSelection);

	// Initial column widths — snug for inline widgets
	layersTable_->setColumnWidth(1, 72);  // Type
	layersTable_->setColumnWidth(2, 48);  // Mode
	layersTable_->setColumnWidth(3, 55);  // Speed
	layersTable_->setColumnWidth(4, 55);  // Power
	layersTable_->setColumnWidth(5, 44);  // Passes
	layersTable_->setColumnWidth(6, 82);  // Machine
	layersTable_->setColumnWidth(7, 40);  // Flags
	{
		// Eye+lock icon combo in flags column header
		auto *flagsHeader = new QTableWidgetItem();
		flagsHeader->setTextAlignment(Qt::AlignCenter);
		const QColor iconColor = QColor(180, 190, 210);
		const QPixmap eyePm = icons_helpers::makeVisibilityToggleIcon(true, iconColor).pixmap(16, 16);
		const QPixmap lockPm = icons_helpers::makeLockToggleIcon(true, iconColor).pixmap(16, 16);
		QPixmap combo(40, 16);
		combo.fill(Qt::transparent);
		{ QPainter p(&combo); p.drawPixmap(0, 0, eyePm); p.drawPixmap(22, 0, lockPm); }
		flagsHeader->setIcon(QIcon(combo));
		layersTable_->setHorizontalHeaderItem(7, flagsHeader);
	}

	layersTable_->setRowHeight(0, 30);

	layersTable_->verticalHeader()->setVisible(false);



	// Keep layersList_ for backward compatibility

	layersList_ = nullptr;



	// Install custom delegate for enhanced layer rendering

	auto *layerDelegate = new LayerItemDelegate(layersTable_);

	layerDelegate->setShowLayerNames(true);

	layerDelegate->setCallbacks(

		[this](int layerIndex) { onLayerVisibilityToggled(layerIndex); },

		[this](int layerIndex) { onLayerLockToggled(layerIndex); }

	);

	layersTable_->setItemDelegateForColumn(0, layerDelegate);
	layersTable_->setItemDelegateForColumn(7, layerDelegate);
	layersTable_->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed);



	layout->addWidget(layersTable_, 0);

	// Wire drag-drop reordering for the overlay layers table
	layersTable_->onMove = [this](int fromRow, int toRow) {
		if (syncingOperationsUi_) return;
		reorderLayersByMove(fromRow, toRow);
	};


	auto *actionsRow = new QWidget(container);

	auto *actionsLayout = new QHBoxLayout(actionsRow);

	actionsLayout->setContentsMargins(0, 0, 0, 0);

	actionsLayout->setSpacing(6);



	addLayerButton_ = new QToolButton(actionsRow);

	static_cast<QToolButton *>(addLayerButton_)->setToolButtonStyle(Qt::ToolButtonIconOnly);

	static_cast<QToolButton *>(addLayerButton_)->setAutoRaise(true);

	static_cast<QToolButton *>(addLayerButton_)->setIconSize(QSize(20, 20));

	static_cast<QToolButton *>(addLayerButton_)->setIcon(makeAddLayerIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));

	addLayerButton_->setToolTip("Add layer");

	actionsLayout->addWidget(addLayerButton_);



	deleteLayerButton_ = new QToolButton(actionsRow);

	static_cast<QToolButton *>(deleteLayerButton_)->setToolButtonStyle(Qt::ToolButtonIconOnly);

	static_cast<QToolButton *>(deleteLayerButton_)->setAutoRaise(true);

	static_cast<QToolButton *>(deleteLayerButton_)->setIconSize(QSize(20, 20));

	static_cast<QToolButton *>(deleteLayerButton_)->setIcon(makeDeleteIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));

	deleteLayerButton_->setToolTip("Delete active layer");

	actionsLayout->addWidget(deleteLayerButton_);



	moveToLayerButton_ = new QToolButton(actionsRow);

	static_cast<QToolButton *>(moveToLayerButton_)->setToolButtonStyle(Qt::ToolButtonIconOnly);

	static_cast<QToolButton *>(moveToLayerButton_)->setAutoRaise(true);

	static_cast<QToolButton *>(moveToLayerButton_)->setIconSize(QSize(20, 20));

	static_cast<QToolButton *>(moveToLayerButton_)->setIcon(makeArrowRightIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));

	moveToLayerButton_->setToolTip("Move selection to active layer — select shapes first, then click a layer row, then press this");

	actionsLayout->addWidget(moveToLayerButton_);



	moveToNextLayerButton_ = new QToolButton(actionsRow);

	static_cast<QToolButton *>(moveToNextLayerButton_)->setToolButtonStyle(Qt::ToolButtonIconOnly);

	static_cast<QToolButton *>(moveToNextLayerButton_)->setAutoRaise(true);

	static_cast<QToolButton *>(moveToNextLayerButton_)->setIconSize(QSize(20, 20));

	static_cast<QToolButton *>(moveToNextLayerButton_)->setIcon(makeArrowDownIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));

	moveToNextLayerButton_->setToolTip("Move selection to next layer");

	actionsLayout->addWidget(moveToNextLayerButton_);



	smooshLayersButton_ = new QToolButton(actionsRow);

	static_cast<QToolButton *>(smooshLayersButton_)->setToolButtonStyle(Qt::ToolButtonIconOnly);

	static_cast<QToolButton *>(smooshLayersButton_)->setAutoRaise(true);

	static_cast<QToolButton *>(smooshLayersButton_)->setIconSize(QSize(20, 20));

	static_cast<QToolButton *>(smooshLayersButton_)->setIcon(makeSmooshLayersIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));

	smooshLayersButton_->setToolTip("Collapse to 1 layer per type (cut / engrave fill / engrave line)");

	actionsLayout->addWidget(smooshLayersButton_);



	actionsLayout->addStretch(1);

	layout->addWidget(actionsRow, 0);



	// Insert the table section at the top of the unified overlay layout
	// (swatch bar was added first in createLayerPaletteBar, so insertWidget(0) puts
	// the table above the swatches). Hidden by default — swatch click reveals it.
	if (auto *ol = qobject_cast<QVBoxLayout *>(layerPaletteOverlay_->layout()))
		ol->insertWidget(0, layersDock_);
	layersDock_->hide();

	if (toggleLayersDockAction_) {

		QSignalBlocker b(toggleLayersDockAction_);

		toggleLayersDockAction_->setChecked(false);  // hidden by default

		connect(toggleLayersDockAction_, &QAction::toggled, this, [this](bool visible) {

			if (layersDock_) {

				layersDock_->setVisible(visible);
				// Resize the container overlay so the table grows/shrinks the panel.
				if (layerPaletteOverlay_) layerPaletteOverlay_->adjustSize();

			}

		});

	}
	connect(layersTable_, &QTableWidget::currentCellChanged, this, [this](int row, int, int, int) {

		if (row >= 0) {

			activeLayerIndex_ = row;

		}

	});

	connect(layersTable_, &QTableWidget::itemClicked, this, [this](QTableWidgetItem *item) {

		if (!item || !layersTable_) {

			return;

		}

		const int row = layersTable_->row(item);
		const int col = item->column();

		if (row >= 0) {

			activeLayerIndex_ = row;

			// Only a click on the name column (col 0) selects all shapes in that layer.
			// Clicking other columns (type, speed, power, etc.) just sets the active layer
			// WITHOUT changing the canvas selection — so the user can first select shapes,
			// then click the target layer row, then press Move.
			if (col == 0) {
				selectAllShapesInLayer(activeLayerIndex_);
			}

		}

	});

	connect(addLayerButton_, &QAbstractButton::clicked, this, [this] {

		addLayer();

	});

	// moveToLayerButton_ and other buttons are connected in initLayerPaletteBar()

	connect(deleteLayerButton_, &QAbstractButton::clicked, this, [this] {

		deleteActiveLayer();

	});



		setLayersUiEnabled(false);

		// Right-click on a table row: Advanced settings
		layersTable_->setContextMenuPolicy(Qt::CustomContextMenu);
		connect(layersTable_, &QWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
			const int row = layersTable_->rowAt(pos.y());
			if (row < 0) return;
			activeLayerIndex_ = row;
			QMenu menu(layersTable_);
			auto *advAct = menu.addAction("Advanced settings\u2026");
			if (!advancedLayerPropertiesCompartment_) advAct->setEnabled(false);
			connect(advAct, &QAction::triggered, this, [this]() {
				if (!advancedLayerPropertiesCompartment_ || !structuredDoc_.has_value() ||
				    structuredDoc_->layers.isEmpty()) return;
				// Toggle visibility
				if (advancedLayerPropertiesCompartment_->isVisible()) {
					advancedLayerPropertiesCompartment_->setVisible(false);
					return;
				}
				const int idx = qBound(0, activeLayerIndex_, structuredDoc_->layers.size() - 1);
				const auto &layer = structuredDoc_->layers[idx];
				advancedLayerPropertiesCompartment_->wobbleCheck()->setChecked(layer.wobbleEnabled);
				const int cwi = advancedLayerPropertiesCompartment_->wobblePatternCombo()->findData(layer.wobblePattern);
				advancedLayerPropertiesCompartment_->wobblePatternCombo()->setCurrentIndex(cwi >= 0 ? cwi : 0);
				advancedLayerPropertiesCompartment_->wobblePatternCombo()->setEnabled(layer.wobbleEnabled);
				const int cfi = advancedLayerPropertiesCompartment_->fillStrategyCombo()->findData(layer.fillStrategy);
				advancedLayerPropertiesCompartment_->fillStrategyCombo()->setCurrentIndex(cfi >= 0 ? cfi : 0);
				const int cpi = advancedLayerPropertiesCompartment_->penboxCombo()->findData(layer.penboxName);
				advancedLayerPropertiesCompartment_->penboxCombo()->setCurrentIndex(cpi >= 0 ? cpi : 0);
				advancedLayerPropertiesCompartment_->visibleCheck()->setChecked(layer.visible);
				advancedLayerPropertiesCompartment_->lockedCheck()->setChecked(layer.locked);
				advancedLayerPropertiesCompartment_->setVisible(true);
				advancedLayerPropertiesCompartment_->raise();
			});
			menu.exec(layersTable_->viewport()->mapToGlobal(pos));
		});
}



QString MainWindow::opTypeToDisplayName(laserapp::LayerOperationType t) {

	switch (t) {

		case laserapp::LayerOperationType::Cut:

			return "Cut";

		case laserapp::LayerOperationType::Engrave:

			return "Engrave";

		case laserapp::LayerOperationType::Tool:

			return "Tool";

		case laserapp::LayerOperationType::Label:

			return "Label";

	}

	return "Cut";

}



static laserapp::LayerOperationType opTypeFromIndex(int index) {
	switch (index) {
		case 1:
			return laserapp::LayerOperationType::Engrave;
		case 2:
			return laserapp::LayerOperationType::Tool;
		case 3:
			return laserapp::LayerOperationType::Label;
		default:
			return laserapp::LayerOperationType::Cut;
	}

}



static int opTypeToIndex(laserapp::LayerOperationType t, laserapp::EngraveMode /*m*/ = laserapp::EngraveMode::Fill) {
	switch (t) {
		case laserapp::LayerOperationType::Cut:
			return 0;
		case laserapp::LayerOperationType::Engrave:
			return 1;
		case laserapp::LayerOperationType::Tool:
			return 2;
		case laserapp::LayerOperationType::Label:
			return 3;
	}
	return 0;

}

// Score is no longer a separate type index — it's Engrave + Line mode.



QString MainWindow::engraveModeToDisplayName(laserapp::EngraveMode m) {

	switch (m) {

		case laserapp::EngraveMode::Fill:

			return "Fill";

		case laserapp::EngraveMode::Line:

			return "Line";

	}

	return "Fill";

}



static laserapp::EngraveMode engraveModeFromIndex(int idx) {

	return idx == 1 ? laserapp::EngraveMode::Line : laserapp::EngraveMode::Fill;

}



static int engraveModeToIndex(laserapp::EngraveMode m) {

	return m == laserapp::EngraveMode::Line ? 1 : 0;

}



void MainWindow::createOperationsDock() {

	operationsDock_ = new QDockWidget("Cuts & Layers", this);

	operationsDock_->setObjectName(QStringLiteral("CutsLayersDock"));

	operationsDock_->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);

	operationsDock_->setFeatures(QDockWidget::NoDockWidgetFeatures);



	auto *container = new QWidget(operationsDock_);

	auto *layout = new QVBoxLayout(container);

	layout->setContentsMargins(6, 6, 6, 6);

	layout->setSpacing(6);

	applyModernPanelStyle(container);

	installAdvanceOnEnter(container);



	auto *opsTable = new ReorderableOperationsTable(container);

	operationsTable_ = opsTable;

	operationsTable_->setColumnCount(6);

	operationsTable_->setHorizontalHeaderLabels({"Layer", "Type", "Mode", "Speed (mm/s)", "Power (%)", "Passes"});

	operationsTable_->verticalHeader()->setVisible(false);

	operationsTable_->horizontalHeader()->setVisible(true); // show headers so Speed/Power/Passes are labeled

	operationsTable_->setAlternatingRowColors(true);

	operationsTable_->setShowGrid(false);

	// The dock is narrow; keep the horizontal scrollbar visible so Speed/Power/Passes are discoverable.

	operationsTable_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

	// Make columns user-resizable (drag header separators).

	operationsTable_->horizontalHeader()->setStretchLastSection(false);

	operationsTable_->horizontalHeader()->setMinimumSectionSize(24);

	for (int c = 0; c < operationsTable_->columnCount(); ++c) {

		operationsTable_->horizontalHeader()->setSectionResizeMode(c, QHeaderView::Interactive);

	}

	// Reasonable defaults; user can drag-adjust from here.

	operationsTable_->horizontalHeader()->resizeSection(0, 70);

	operationsTable_->horizontalHeader()->resizeSection(1, 90);

	operationsTable_->horizontalHeader()->resizeSection(2, 85);

	operationsTable_->horizontalHeader()->resizeSection(3, 115);

	operationsTable_->horizontalHeader()->resizeSection(4, 95);

	operationsTable_->horizontalHeader()->resizeSection(5, 75);



	// Custom render for the first column (layer swatch / image indicator).

	auto *opsLayerDelegate = new LayerItemDelegate(operationsTable_);

	opsLayerDelegate->setShowLayerNames(false);

	operationsTable_->setItemDelegateForColumn(0, opsLayerDelegate);

	layout->addWidget(operationsTable_, 1);

	operationsTable_->setVisible(false);

	// Show Speed/Power/Passes columns inline for quick editing
	// Column 0: Layer name/swatch (always visible)
	// Columns 1-2: Type, Mode (hidden — available in layer properties)
	// Columns 3-5: Speed, Power, Passes (visible for inline editing)
	for (int c = 1; c < operationsTable_->columnCount(); ++c) {
		operationsTable_->setColumnHidden(c, c < 3); // hide Type(1) and Mode(2)
	}



	layout->addStretch(1);



	operationsDock_->setWidget(container);

	// Hide before addDockWidget so QMainWindowLayout never computes layout geometry
	// with a visible dock. Adding a visible dock updates preferred height in the
	// internal crect, which can push the window past the taskbar when maximized.
	operationsDock_->hide();
	addDockWidget(Qt::RightDockWidgetArea, operationsDock_);

	if (toggleOperationsDockAction_) {

		QSignalBlocker b(toggleOperationsDockAction_);

		toggleOperationsDockAction_->setChecked(operationsDock_->isVisible());

		connect(toggleOperationsDockAction_, &QAction::toggled, this, [this](bool visible) {

			if (operationsDock_) {

				operationsDock_->setVisible(visible);

			}

		});

		connect(operationsDock_, &QDockWidget::visibilityChanged, this, [this](bool visible) {

			if (!toggleOperationsDockAction_) return;

			QSignalBlocker b2(toggleOperationsDockAction_);

			toggleOperationsDockAction_->setChecked(visible);

		});

	}



	connect(operationsTable_, &QTableWidget::currentCellChanged, this, [this](int currentRow) {

		if (syncingOperationsUi_) {

			return;

		}

		if (!structuredDoc_.has_value() || structuredDoc_->layers.isEmpty()) {

			return;

		}

		if (currentRow < 0 || currentRow >= structuredDoc_->layers.size()) {

			return;

		}

		activeLayerIndex_ = currentRow;

	});

	connect(operationsTable_, &QTableWidget::cellClicked, this, [this](int row, int col) {

		if (syncingOperationsUi_) {

			return;

		}

		if (!structuredDoc_.has_value() || structuredDoc_->layers.isEmpty()) {

			return;

		}

		if (row < 0 || row >= structuredDoc_->layers.size()) {

			return;

		}

		activeLayerIndex_ = row;

		// Only selecting the layer *name* should select all shapes in that layer.

		// Other columns should be immediately editable without changing canvas selection.

		if (col == 0) {

			selectAllShapesInLayer(activeLayerIndex_);

		}

	});



	opsTable->onMove = [this](int fromRow, int toRow) {
		if (syncingOperationsUi_) return;
		reorderLayersByMove(fromRow, toRow);
	};



	connect(addLayerButton_, &QAbstractButton::clicked, this, [this] {

		addLayer();

	});

	connect(moveToLayerButton_, &QAbstractButton::clicked, this, [this] {

		moveSelectionToLayer(activeLayerIndex_);

	});

	connect(moveToNextLayerButton_, &QAbstractButton::clicked, this, [this] {

		moveSelectionToNextLayer();

	});

	connect(smooshLayersButton_, &QAbstractButton::clicked, this, [this] {

		smooshLayersIntoActiveLayer();

	});

	connect(deleteLayerButton_, &QAbstractButton::clicked, this, [this] {

		deleteActiveLayer();

	});

	connect(layerBasicNameEdit_, &QLineEdit::editingFinished, this, [this] {

		if (syncingOperationsUi_ || syncingLayerBasicUi_) return;

		if (!structuredDoc_.has_value()) return;

		if (activeLayerIndex_ < 0 || activeLayerIndex_ >= structuredDoc_->layers.size()) return;

		structuredDoc_->layers[activeLayerIndex_].name = layerBasicNameEdit_->text();

		syncingOperationsUi_ = true;
		applyDocument(*structuredDoc_, true);
		QTimer::singleShot(0, this, [this]() {
			syncingOperationsUi_ = false;
		});

	});

	connect(layerBasicTypeCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int idx) {

		if (syncingOperationsUi_ || syncingLayerBasicUi_) return;

		if (!structuredDoc_.has_value()) return;

		if (activeLayerIndex_ < 0 || activeLayerIndex_ >= structuredDoc_->layers.size()) return;

		structuredDoc_->layers[activeLayerIndex_].opType = opTypeFromIndex(idx);

		// EngraveMode is now controlled by the separate Mode combo/column

		syncingOperationsUi_ = true;
		applyDocument(*structuredDoc_, true);
		QTimer::singleShot(0, this, [this]() {
			syncingOperationsUi_ = false;
		});

		syncBasicLayerPanelFromDoc();

	});

	connect(layerBasicModeCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int idx) {

		if (syncingOperationsUi_ || syncingLayerBasicUi_) return;

		if (!structuredDoc_.has_value()) return;

		if (activeLayerIndex_ < 0 || activeLayerIndex_ >= structuredDoc_->layers.size()) return;

		if (structuredDoc_->layers[activeLayerIndex_].opType != laserapp::LayerOperationType::Engrave) return;

		structuredDoc_->layers[activeLayerIndex_].engraveMode = engraveModeFromIndex(idx);

		syncingOperationsUi_ = true;
		applyDocument(*structuredDoc_, true);
		QTimer::singleShot(0, this, [this]() {
			syncingOperationsUi_ = false;
		});

		syncBasicLayerPanelFromDoc();

	});

	connect(layerBasicSpeedSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double v) {

		if (syncingOperationsUi_ || syncingLayerBasicUi_) return;

		if (!structuredDoc_.has_value()) return;

		if (activeLayerIndex_ < 0 || activeLayerIndex_ >= structuredDoc_->layers.size()) return;

		structuredDoc_->layers[activeLayerIndex_].feedRateMmPerMin = std::max(0.01, v) * 60.0;

		keepLayerPropsOnSelectionChange_ = true;
		applyDocument(*structuredDoc_, true);

	});

	connect(layerBasicPowerSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double v) {

		if (syncingOperationsUi_ || syncingLayerBasicUi_) return;

		if (!structuredDoc_.has_value()) return;

		if (activeLayerIndex_ < 0 || activeLayerIndex_ >= structuredDoc_->layers.size()) return;

		const int s = int(std::lround(std::clamp(v, 0.0, 100.0) * 10.0));

		structuredDoc_->layers[activeLayerIndex_].powerS = std::clamp(s, 0, 1000);

		keepLayerPropsOnSelectionChange_ = true;
		applyDocument(*structuredDoc_, true);

	});

	connect(layerBasicPassesSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int v) {

		if (syncingOperationsUi_ || syncingLayerBasicUi_) return;

		if (!structuredDoc_.has_value()) return;

		if (activeLayerIndex_ < 0 || activeLayerIndex_ >= structuredDoc_->layers.size()) return;

		structuredDoc_->layers[activeLayerIndex_].passes = v;

		keepLayerPropsOnSelectionChange_ = true;
		applyDocument(*structuredDoc_, true);

	});

	connect(layerAdvancedIntervalSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double v) {

		if (syncingOperationsUi_ || syncingLayerBasicUi_) return;

		if (!structuredDoc_.has_value()) return;

		if (activeLayerIndex_ < 0 || activeLayerIndex_ >= structuredDoc_->layers.size()) return;

		structuredDoc_->layers[activeLayerIndex_].engraveFillIntervalMm = std::max(0.0, v);

		keepLayerPropsOnSelectionChange_ = true;
		applyDocument(*structuredDoc_, true);

	});

	connect(layerAdvancedLeadInSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double v) {

		if (syncingOperationsUi_ || syncingLayerBasicUi_) return;

		if (!structuredDoc_.has_value()) return;

		if (activeLayerIndex_ < 0 || activeLayerIndex_ >= structuredDoc_->layers.size()) return;

		structuredDoc_->layers[activeLayerIndex_].leadInMm = std::max(0.0, v);

		keepLayerPropsOnSelectionChange_ = true;
		applyDocument(*structuredDoc_, true);

	});

	connect(layerAdvancedLeadOutSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double v) {

		if (syncingOperationsUi_ || syncingLayerBasicUi_) return;

		if (!structuredDoc_.has_value()) return;

		if (activeLayerIndex_ < 0 || activeLayerIndex_ >= structuredDoc_->layers.size()) return;

		structuredDoc_->layers[activeLayerIndex_].leadOutMm = std::max(0.0, v);

		keepLayerPropsOnSelectionChange_ = true;
		applyDocument(*structuredDoc_, true);

	});

	connect(layerAdvancedDashOnSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double v) {

		if (syncingOperationsUi_ || syncingLayerBasicUi_) return;

		if (!structuredDoc_.has_value()) return;

		if (activeLayerIndex_ < 0 || activeLayerIndex_ >= structuredDoc_->layers.size()) return;

		structuredDoc_->layers[activeLayerIndex_].dashOnMm = std::max(0.0, v);

		keepLayerPropsOnSelectionChange_ = true;
		applyDocument(*structuredDoc_, true);

	});

	connect(layerAdvancedDashOffSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double v) {

		if (syncingOperationsUi_ || syncingLayerBasicUi_) return;

		if (!structuredDoc_.has_value()) return;

		if (activeLayerIndex_ < 0 || activeLayerIndex_ >= structuredDoc_->layers.size()) return;

		structuredDoc_->layers[activeLayerIndex_].dashOffMm = std::max(0.0, v);

		keepLayerPropsOnSelectionChange_ = true;
		applyDocument(*structuredDoc_, true);

	});

	connect(layerAdvancedPassOffsetSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double v) {

		if (syncingOperationsUi_ || syncingLayerBasicUi_) return;

		if (!structuredDoc_.has_value()) return;

		if (activeLayerIndex_ < 0 || activeLayerIndex_ >= structuredDoc_->layers.size()) return;

		structuredDoc_->layers[activeLayerIndex_].passOffsetMm = v;

		keepLayerPropsOnSelectionChange_ = true;
		applyDocument(*structuredDoc_, true);

	});

	connect(layerAdvancedZOffsetSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double v) {

		if (syncingOperationsUi_ || syncingLayerBasicUi_) return;

		if (!structuredDoc_.has_value()) return;

		if (activeLayerIndex_ < 0 || activeLayerIndex_ >= structuredDoc_->layers.size()) return;

		structuredDoc_->layers[activeLayerIndex_].zOffsetMm = v;

		keepLayerPropsOnSelectionChange_ = true;
		applyDocument(*structuredDoc_, true);

	});

	connect(layerAdvancedMinPowerSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int v) {

		if (syncingOperationsUi_ || syncingLayerBasicUi_) return;

		if (!structuredDoc_.has_value()) return;

		if (activeLayerIndex_ < 0 || activeLayerIndex_ >= structuredDoc_->layers.size()) return;

		structuredDoc_->layers[activeLayerIndex_].minPowerS = v;

		applyDocument(*structuredDoc_, true);

	});

	connect(layerAdvancedMaxPowerSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int v) {

		if (syncingOperationsUi_ || syncingLayerBasicUi_) return;

		if (!structuredDoc_.has_value()) return;

		if (activeLayerIndex_ < 0 || activeLayerIndex_ >= structuredDoc_->layers.size()) return;

		structuredDoc_->layers[activeLayerIndex_].maxPowerS = v;

		applyDocument(*structuredDoc_, true);

	});

	connect(layerAdvancedGradientCheck_, &QCheckBox::toggled, this, [this](bool on) {

		if (syncingOperationsUi_ || syncingLayerBasicUi_) return;

		if (!structuredDoc_.has_value()) return;

		if (activeLayerIndex_ < 0 || activeLayerIndex_ >= structuredDoc_->layers.size()) return;

		structuredDoc_->layers[activeLayerIndex_].gradientFillEnabled = on;

		applyDocument(*structuredDoc_, true);

	});

	connect(layerAdvancedGradientStartSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int v) {

		if (syncingOperationsUi_ || syncingLayerBasicUi_) return;

		if (!structuredDoc_.has_value()) return;

		if (activeLayerIndex_ < 0 || activeLayerIndex_ >= structuredDoc_->layers.size()) return;

		structuredDoc_->layers[activeLayerIndex_].gradientStartPowerS = v;

		applyDocument(*structuredDoc_, true);

	});

	connect(layerAdvancedGradientEndSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int v) {

		if (syncingOperationsUi_ || syncingLayerBasicUi_) return;

		if (!structuredDoc_.has_value()) return;

		if (activeLayerIndex_ < 0 || activeLayerIndex_ >= structuredDoc_->layers.size()) return;

		structuredDoc_->layers[activeLayerIndex_].gradientEndPowerS = v;

		applyDocument(*structuredDoc_, true);

	});

	connect(layerAdvancedCornerRampSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double v) {

		if (syncingOperationsUi_ || syncingLayerBasicUi_) return;

		if (!structuredDoc_.has_value()) return;

		if (activeLayerIndex_ < 0 || activeLayerIndex_ >= structuredDoc_->layers.size()) return;

		structuredDoc_->layers[activeLayerIndex_].cornerRampMm = std::max(0.0, v);

		applyDocument(*structuredDoc_, true);

	});

	connect(layerAdvancedCornerPowerSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int v) {

		if (syncingOperationsUi_ || syncingLayerBasicUi_) return;

		if (!structuredDoc_.has_value()) return;

		if (activeLayerIndex_ < 0 || activeLayerIndex_ >= structuredDoc_->layers.size()) return;

		structuredDoc_->layers[activeLayerIndex_].cornerPowerS = v;

		applyDocument(*structuredDoc_, true);

	});

	connect(layerAdvancedCornerFeedSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double v) {

		if (syncingOperationsUi_ || syncingLayerBasicUi_) return;

		if (!structuredDoc_.has_value()) return;

		if (activeLayerIndex_ < 0 || activeLayerIndex_ >= structuredDoc_->layers.size()) return;

		structuredDoc_->layers[activeLayerIndex_].cornerFeedScale = std::clamp(v, 0.05, 1.0);

		applyDocument(*structuredDoc_, true);

	});

	connect(operationsTable_, &QTableWidget::itemChanged, this, [this](QTableWidgetItem *item) {

		if (syncingOperationsUi_) {

			return;

		}

		if (!structuredDoc_.has_value()) {

			return;

		}

		if (!item) {

			return;

		}

		const int row = item->row();

		const int col = item->column();

		if (col != 0) {

			return;

		}

		if (row < 0 || row >= structuredDoc_->layers.size()) {

			return;

		}

		structuredDoc_->layers[row].name = item->text();

		applyDocument(*structuredDoc_, true);

	});

	// Layer navigation keyboard shortcuts
	auto *layerUpShortcut = new QShortcut(QKeySequence(Qt::ALT | Qt::Key_Up), this);
	connect(layerUpShortcut, &QShortcut::activated, this, [this] {
		if (!structuredDoc_.has_value() || structuredDoc_->layers.isEmpty()) return;
		int idx = activeLayerIndex_ - 1;
		if (idx < 0) idx = structuredDoc_->layers.size() - 1;
		activeLayerIndex_ = idx;
		if (operationsTable_) {
			const QSignalBlocker tb(operationsTable_);
			operationsTable_->setCurrentCell(idx, 0);
		}
		selectAllShapesInLayer(idx);
	});
	auto *layerDownShortcut = new QShortcut(QKeySequence(Qt::ALT | Qt::Key_Down), this);
	connect(layerDownShortcut, &QShortcut::activated, this, [this] {
		if (!structuredDoc_.has_value() || structuredDoc_->layers.isEmpty()) return;
		int idx = activeLayerIndex_ + 1;
		if (idx >= structuredDoc_->layers.size()) idx = 0;
		activeLayerIndex_ = idx;
		if (operationsTable_) {
			const QSignalBlocker tb(operationsTable_);
			operationsTable_->setCurrentCell(idx, 0);
		}
		selectAllShapesInLayer(idx);
	});

	setOperationsUiEnabled(false);

}

// ============================================================================
// Layer UI State Management
// ============================================================================

void MainWindow::setLayersUiEnabled(bool enabled) {
	if (layersList_) {
		layersList_->setEnabled(enabled);
	}
	if (moveToLayerButton_) {
		moveToLayerButton_->setEnabled(enabled);
	}
	if (moveToNextLayerButton_) {
		moveToNextLayerButton_->setEnabled(enabled);
	}
	if (smooshLayersButton_) {
		smooshLayersButton_->setEnabled(enabled);
	}
	if (addLayerButton_) {
		addLayerButton_->setEnabled(enabled);
	}
	if (deleteLayerButton_) {
		deleteLayerButton_->setEnabled(enabled);
	}
}

void MainWindow::setOperationsUiEnabled(bool enabled) {
	if (operationsTable_) {
		operationsTable_->setEnabled(enabled);
		if (!enabled) {
			const QSignalBlocker b(operationsTable_);
			operationsTable_->setRowCount(0);
		}
	}
	if (layerBasicNameEdit_) layerBasicNameEdit_->setEnabled(enabled);
	if (layerBasicTypeCombo_) layerBasicTypeCombo_->setEnabled(enabled);
	if (layerBasicModeCombo_) layerBasicModeCombo_->setEnabled(enabled);
	if (layerBasicSpeedSpin_) layerBasicSpeedSpin_->setEnabled(enabled);
	if (layerBasicPowerSpin_) layerBasicPowerSpin_->setEnabled(enabled);
	if (layerBasicPassesSpin_) layerBasicPassesSpin_->setEnabled(enabled);
	if (layerAdvancedIntervalSpin_) layerAdvancedIntervalSpin_->setEnabled(enabled);
}

// ============================================================================
// Layer Reordering
// ============================================================================

void MainWindow::reorderLayersByMove(int fromRow, int toRow) {
	if (!structuredDoc_.has_value()) return;
	const auto before = *structuredDoc_;
	const int n = before.layers.size();
	if (n < 2) return;
	if (fromRow < 0 || fromRow >= n) return;
	if (toRow < 0 || toRow >= n) return;
	if (fromRow == toRow) return;

	QVector<int> order;
	order.reserve(n);
	for (int i = 0; i < n; ++i) order.push_back(i);
	const int moved = order.takeAt(fromRow);
	order.insert(toRow, moved);

	QVector<laserapp::SvgLayer> newLayers;
	newLayers.reserve(n);
	QVector<int> oldToNew(n, -1);
	for (int i = 0; i < n; ++i) {
		newLayers.push_back(before.layers[order[i]]);
		oldToNew[order[i]] = i;
	}

	auto after = before;
	after.layers = std::move(newLayers);
	for (auto &s : after.shapes) {
		if (s.layerIndex >= 0 && s.layerIndex < oldToNew.size() && oldToNew[s.layerIndex] != -1) {
			s.layerIndex = oldToNew[s.layerIndex];
			if (s.type != laserapp::SvgShapeType::Image) {
				s.style.stroke = after.layers[s.layerIndex].color;
			}
		}
	}

	int newActive = activeLayerIndex_;
	if (newActive >= 0 && newActive < oldToNew.size() && oldToNew[newActive] != -1) {
		newActive = oldToNew[newActive];
	} else {
		newActive = qBound(0, toRow, after.layers.size() - 1);
	}
	activeLayerIndex_ = newActive;
	undoStack_.push(new ReplaceDocumentCommand(this, "Reorder Layers", before, after));
}

void MainWindow::selectAllShapesInLayer(int layerIndex) {

	if (!preview_) {

		return;

	}

	if (!structuredDoc_.has_value() || structuredDoc_->layers.isEmpty()) {

		return;

	}

	if (layerIndex < 0 || layerIndex >= structuredDoc_->layers.size()) {

		return;

	}

	QVector<int> indices;

	indices.reserve(structuredDoc_->shapes.size());

	for (int i = 0; i < structuredDoc_->shapes.size(); ++i) {

		if (structuredDoc_->shapes[i].layerIndex == layerIndex) {

			indices.push_back(i);

		}

	}

	preview_->setSelectedShapeIndices(indices);

}

void MainWindow::moveSelectionToLayer(int layerIndex) {

	if (!structuredDoc_.has_value() || !preview_ || !preview_->isStructuredMode() || structuredDoc_->layers.isEmpty()) {

		return;

	}

	if (layerIndex < 0 || layerIndex >= structuredDoc_->layers.size()) {

		return;

	}

	QVector<int> selected = preview_->selectedShapeIndices();

	if (selected.isEmpty()) {

		statusBar()->showMessage("Select one or more shapes first.", 2000);

		return;

	}

	std::sort(selected.begin(), selected.end());

	selected.erase(std::unique(selected.begin(), selected.end()), selected.end());

	const laserapp::SvgDocument before = *structuredDoc_;

	auto after = *structuredDoc_;

	for (int idx : selected) {

		if (idx < 0 || idx >= after.shapes.size()) {

			continue;

		}

		after.shapes[idx].layerIndex = layerIndex;

		if (after.shapes[idx].type != laserapp::SvgShapeType::Image) {

			after.shapes[idx].style.stroke = after.layers[layerIndex].color;

		}

	}

	activeLayerIndex_ = layerIndex;

	pendingReselectIndices_ = selected;

	undoStack_.push(new ReplaceDocumentCommand(this, "Move To Layer", before, after));

}

void MainWindow::moveSelectionToRelativeLayer(int delta) {

	if (!structuredDoc_.has_value() || !preview_ || !preview_->isStructuredMode() || structuredDoc_->layers.isEmpty()) {

		return;

	}

	if (structuredDoc_->layers.size() < 2 || delta == 0) {

		return;

	}

	QVector<int> selected = preview_->selectedShapeIndices();

	if (selected.isEmpty()) {

		statusBar()->showMessage("Select one or more shapes first.", 2000);

		return;

	}

	std::sort(selected.begin(), selected.end());

	selected.erase(std::unique(selected.begin(), selected.end()), selected.end());

	const laserapp::SvgDocument before = *structuredDoc_;

	auto after = *structuredDoc_;

	bool anyChanged = false;

	for (int idx : selected) {

		if (idx < 0 || idx >= after.shapes.size()) continue;

		const int cur = after.shapes[idx].layerIndex;

		const int next = qBound(0, cur + delta, after.layers.size() - 1);

		if (next != cur) {

			anyChanged = true;

			after.shapes[idx].layerIndex = next;

			if (after.shapes[idx].type != laserapp::SvgShapeType::Image) {

				after.shapes[idx].style.stroke = after.layers[next].color;

			}

		}

	}

	if (!anyChanged) {

		return;

	}

	// Keep active layer synced to the first selected shape.

	const int firstIdx = selected.first();

	if (firstIdx >= 0 && firstIdx < after.shapes.size()) {

		activeLayerIndex_ = qBound(0, after.shapes[firstIdx].layerIndex, after.layers.size() - 1);

	}

	pendingReselectIndices_ = selected;

	undoStack_.push(new ReplaceDocumentCommand(this, delta < 0 ? "Move To Layer Above" : "Move To Layer Below", before, after));

}

void MainWindow::moveSelectionToNewLayer() {

	if (!structuredDoc_.has_value() || !preview_ || !preview_->isStructuredMode()) {

		statusBar()->showMessage("New Layer requires structured edit (simple SVG).", 5000);

		return;

	}

	QVector<int> selected = preview_->selectedShapeIndices();

	if (selected.isEmpty()) {

		statusBar()->showMessage("Select one or more shapes first.", 2000);

		return;

	}

	std::sort(selected.begin(), selected.end());

	selected.erase(std::unique(selected.begin(), selected.end()), selected.end());



	const laserapp::SvgDocument before = *structuredDoc_;

	auto after = *structuredDoc_;

	const int newIdx = after.layers.size();

	laserapp::SvgLayer layer;

	layer.name = QString("Layer %1").arg(newIdx + 1);

	layer.color = nextLayerColor(newIdx);

	after.layers.push_back(layer);

	for (int idx : selected) {

		if (idx < 0 || idx >= after.shapes.size()) continue;

		after.shapes[idx].layerIndex = newIdx;

		if (after.shapes[idx].type != laserapp::SvgShapeType::Image) {

			after.shapes[idx].style.stroke = after.layers[newIdx].color;

		}

	}

	activeLayerIndex_ = newIdx;

	pendingReselectIndices_ = selected;

	undoStack_.push(new ReplaceDocumentCommand(this, "Move To New Layer", before, after));

}

void MainWindow::moveSelectionToNextLayer() {

	moveSelectionToRelativeLayer(+1);

}

void MainWindow::addLayer() {

	if (!structuredDoc_.has_value()) {

		return;

	}

	const int idx = structuredDoc_->layers.size();

	laserapp::SvgLayer layer;

	layer.name = QString("Layer %1").arg(idx + 1);

	layer.color = nextLayerColor(idx);

	layer.opType = defaultLayerOpType_;

	layer.engraveMode = defaultLayerEngraveMode_;

	structuredDoc_->layers.push_back(layer);

	activeLayerIndex_ = idx;

	applyDocument(*structuredDoc_, true);

	syncLayersUiFromDoc();

}

void MainWindow::onLayerVisibilityToggled(int layerIndex) {

	if (!structuredDoc_.has_value() || layerIndex < 0 || layerIndex >= structuredDoc_->layers.size()) {

		return;

	}

	const auto before = *structuredDoc_;

	auto after = *structuredDoc_;

	// Alt+Click: Solo mode — show only this layer, hide all others.
	// If this layer is already the only visible one, restore all to visible.
	const bool altHeld = (QApplication::keyboardModifiers() & Qt::AltModifier);
	if (altHeld) {
		bool isAlreadySolo = true;
		for (int i = 0; i < after.layers.size(); ++i) {
			if (i == layerIndex) { if (!after.layers[i].visible) isAlreadySolo = false; }
			else { if (after.layers[i].visible) isAlreadySolo = false; }
		}
		if (isAlreadySolo) {
			// Un-solo: show all layers
			for (auto &ly : after.layers) ly.visible = true;
		} else {
			// Solo: show only this layer
			for (int i = 0; i < after.layers.size(); ++i)
				after.layers[i].visible = (i == layerIndex);
		}
		undoStack_.push(new ReplaceDocumentCommand(this, QStringLiteral("Solo Layer"), before, after));
		syncLayersUiFromDoc();
		return;
	}

	after.layers[layerIndex].visible = !after.layers[layerIndex].visible;



	undoStack_.push(new ReplaceDocumentCommand(

		this,

		after.layers[layerIndex].visible ? "Show Layer" : "Hide Layer",

		before,

		after));



	// Refresh the layers list to show updated visibility state

	syncLayersUiFromDoc();

}

void MainWindow::setLayerVisibility(int layerIndex, bool visible) {

	if (!structuredDoc_.has_value() || layerIndex < 0 || layerIndex >= structuredDoc_->layers.size()) {

		return;

	}

	if (structuredDoc_->layers[layerIndex].visible == visible) {

		return;

	}

	const auto before = *structuredDoc_;

	auto after = *structuredDoc_;

	after.layers[layerIndex].visible = visible;

	undoStack_.push(new ReplaceDocumentCommand(

		this,

		visible ? "Show Layer" : "Hide Layer",

		before,

		after));

	syncLayersUiFromDoc();

}

void MainWindow::onLayerLockToggled(int layerIndex) {

	if (!structuredDoc_.has_value() || layerIndex < 0 || layerIndex >= structuredDoc_->layers.size()) {

		return;

	}

	const auto before = *structuredDoc_;

	auto after = *structuredDoc_;



	after.layers[layerIndex].locked = !after.layers[layerIndex].locked;



	undoStack_.push(new ReplaceDocumentCommand(

		this,

		after.layers[layerIndex].locked ? "Lock Layer" : "Unlock Layer",

		before,

		after));



	// Refresh the layers list to show updated lock state

	syncLayersUiFromDoc();

}

void MainWindow::setLayerLocked(int layerIndex, bool locked) {

	if (!structuredDoc_.has_value() || layerIndex < 0 || layerIndex >= structuredDoc_->layers.size()) {

		return;

	}

	if (structuredDoc_->layers[layerIndex].locked == locked) {

		return;

	}

	const auto before = *structuredDoc_;

	auto after = *structuredDoc_;

	after.layers[layerIndex].locked = locked;

	undoStack_.push(new ReplaceDocumentCommand(

		this,

		locked ? "Lock Layer" : "Unlock Layer",

		before,

		after));

	syncLayersUiFromDoc();

}

// ============================================================================
// Layer Color Helper
// ============================================================================

QColor MainWindow::nextLayerColor(int index) const {
	// Generator layers should default to theme-friendly colors.
	// We keep `nextLayerColor()` as a fixed, vivid set for manual layers,
	// but generators can derive neutrals/accents from the current palette.
	// (Helpers are defined just below.)
	static const QVector<QColor> palette = {
		QColor("#ff0000"),
		QColor("#00a000"),
		QColor("#0066ff"),
		QColor("#ff00ff"),
		QColor("#ff8800"),
		QColor("#00c0c0"),
		QColor("#808000"),
		QColor("#800080"),
	};
	if (palette.isEmpty()) {
		return Qt::black;
	}
	return palette[index % palette.size()];
}

// ============================================================
// Layer Reordering Helper (Extracted/Implemented)
// ============================================================

int MainWindow::computeLayerReorderTargetIndex(const QPoint &globalPos) {
	// Compute target layer index based on global mouse position
	// during layer swatch drag-and-drop reordering.
	// Walk the swatch buttons and find which one the cursor is closest to.
	if (!layerPaletteBar_ || layerPaletteActions_.isEmpty()) return -1;
	for (int i = 0; i < layerPaletteActions_.size(); ++i) {
		QWidget *w = layerPaletteBar_->widgetForAction(layerPaletteActions_[i]);
		if (!w) continue;
		const QRect r = QRect(w->mapToGlobal(QPoint(0, 0)), w->size());
		if (r.contains(globalPos)) {
			// Cursor is over swatch i — decide above or below by midpoint
			const int midY = r.top() + r.height() / 2;
			return (globalPos.y() < midY) ? i : qMin(i + 1, layerPaletteActions_.size() - 1);
		}
	}
	// If cursor is past the last swatch, return last index
	if (!layerPaletteActions_.isEmpty()) {
		QWidget *last = layerPaletteBar_->widgetForAction(layerPaletteActions_.last());
		if (last) {
			const QRect r = QRect(last->mapToGlobal(QPoint(0, 0)), last->size());
			if (globalPos.y() > r.bottom()) return layerPaletteActions_.size() - 1;
		}
		QWidget *first = layerPaletteBar_->widgetForAction(layerPaletteActions_.first());
		if (first) {
			const QRect r = QRect(first->mapToGlobal(QPoint(0, 0)), first->size());
			if (globalPos.y() < r.top()) return 0;
		}
	}
	return -1;
}

void MainWindow::syncLayerPaletteUiFromDoc() {

	if (!layerPaletteBar_ || !layerPaletteGroup_) {

		return;

	}

	const QSignalBlocker b(layerPaletteGroup_);

	syncingLayerPaletteUi_ = true;

	for (QAction *a : layerPaletteActions_) {

		layerPaletteGroup_->removeAction(a);

	}

	layerPaletteActions_.clear();

	layerSwatchHoverMap_.clear();

	layerSwatchLongPressTriggered_.clear();

	for (auto it = layerSwatchLongPressTimers_.begin(); it != layerSwatchLongPressTimers_.end(); ++it) {

		if (it.value()) {

			it.value()->stop();

			it.value()->deleteLater();

		}

	}

	layerSwatchLongPressTimers_.clear();

	rebuildLayerPaletteBarBase();



	const bool has = structuredDoc_.has_value() && !structuredDoc_->layers.isEmpty();

	layerPaletteBar_->setEnabled(has);

	if (layerPaletteCountLabel_) {

		layerPaletteCountLabel_->setVisible(has);

		if (has) {

			layerPaletteCountLabel_->setText(QString("%1").arg(structuredDoc_->layers.size()));

		}

	}

	if (!has) {

		syncingLayerPaletteUi_ = false;

		return;

	}



	if (activeLayerIndex_ < 0 || activeLayerIndex_ >= structuredDoc_->layers.size()) {

		activeLayerIndex_ = 0;

	}

	for (int i = 0; i < structuredDoc_->layers.size(); ++i) {

		const auto &layer = structuredDoc_->layers[i];

		QPixmap pix(20, 20);

		pix.fill(Qt::transparent);

		{

			QPainter p(&pix);

			p.setRenderHint(QPainter::Antialiasing, true);

			QRect r(1, 1, 18, 18);

			QPainterPath path;

			path.addRoundedRect(r, 4, 4);

			p.fillPath(path, layer.color);

			QPen pen(QColor(255, 255, 255, 140));

			pen.setWidthF(1.0);

			p.setPen(pen);

			p.drawPath(path);

			// Overlay icons for hidden/locked state
			if (!layer.visible) {
				// Draw crossed-out eye icon
				p.setPen(QPen(QColor(255, 80, 80, 220), 1.5));
				p.setBrush(Qt::NoBrush);
				// Eye outline
				p.drawEllipse(QRectF(12.5, 14, 5, 3));
				// Diagonal slash
				p.drawLine(QPointF(12, 16), QPointF(18, 14));
			}

			if (layer.locked) {
				// Draw lock icon
				p.setBrush(QColor(255, 200, 80, 220));
				p.setPen(QPen(QColor(50, 50, 50, 180), 0.8));
				// Lock body (rectangle)
				const QRectF lockBody(2.5, 14, 4, 4);
				p.drawRect(lockBody);
				// Lock shackle (arc on top)
				p.setBrush(Qt::NoBrush);
				p.setPen(QPen(QColor(255, 200, 80, 220), 1.2));
				QPainterPath shackle;
				shackle.moveTo(3, 14);
				shackle.arcTo(QRectF(2.5, 11.5, 4, 5), 180, 180);
				p.drawPath(shackle);
			}

			const bool nonDefault = (layer.opType != defaultLayerOpType_) ||

				(layer.opType == laserapp::LayerOperationType::Engrave && layer.engraveMode != defaultLayerEngraveMode_);

			if (nonDefault) {

				p.setBrush(QColor(64, 180, 255));

				p.setPen(Qt::NoPen);

				p.drawEllipse(QPointF(15.0, 5.0), 2.6, 2.6);

			}

		}

		auto *act = new QAction(QIcon(pix), QString(), this);

		act->setCheckable(true);

		int shapeCount = 0;

		for (const auto &s : structuredDoc_->shapes) {

			if (s.layerIndex == i) shapeCount += 1;

		}

		act->setToolTip(QString("Layer %1: %2 (%3)\nShapes: %4")

						.arg(i + 1)

						.arg(layer.name.isEmpty() ? QString("Layer %1").arg(i + 1) : layer.name)

						.arg(opTypeToDisplayName(layer.opType))

						.arg(shapeCount));

		if (layerPaletteSpacerAction_) {

			layerPaletteBar_->insertAction(layerPaletteSpacerAction_, act);

		} else {

			layerPaletteBar_->addAction(act);

		}

		layerPaletteGroup_->addAction(act);

		layerPaletteActions_.push_back(act);

		if (auto *btn = qobject_cast<QToolButton *>(layerPaletteBar_->widgetForAction(act))) {

			btn->setToolTip(act->toolTip());

			layerSwatchHoverMap_.insert(btn, i);

			btn->setAttribute(Qt::WA_Hover, true);

			btn->installEventFilter(this);


#ifdef Q_OS_ANDROID
			btn->setContextMenuPolicy(Qt::NoContextMenu);
#else
			// Disable context menu on layer swatches - it interferes with left-click
			// All these options are available in the gear menu instead
			btn->setContextMenuPolicy(Qt::NoContextMenu);
#endif

		}

		if (i == activeLayerIndex_) {

			act->setChecked(true);

		}

		auto activateLayer = [this, i] {

			if (syncingLayerPaletteUi_) return;

			activeLayerIndex_ = i;

			// Show the layers table if it is hidden
			if (layersDock_ && !layersDock_->isVisible()) {
				layersDock_->setVisible(true);
				if (toggleLayersDockAction_) {
					QSignalBlocker b(toggleLayersDockAction_);
					toggleLayersDockAction_->setChecked(true);
				}
				if (layerPaletteOverlay_) layerPaletteOverlay_->adjustSize();
			}

			if (layersTable_) {
				const QSignalBlocker tb(layersTable_);
				layersTable_->setCurrentCell(i, 0);
			}

			if (operationsTable_) {
				const QSignalBlocker tb(operationsTable_);
				operationsTable_->setCurrentCell(i, 0);
			}
			selectAllShapesInLayer(i);

		};

		connect(act, &QAction::triggered, this, [activateLayer]() {
			activateLayer();
		});

	}

	// Resize the overlay to fit its current visible contents (swatch bar ± table above it).
	// Do NOT use setFixedSize — that would lock the height and prevent the table from expanding it.
	if (layerPaletteOverlay_ && layerPaletteBar_) {
		layerPaletteBar_->adjustSize();
		layerPaletteOverlay_->adjustSize();
	}

	syncingLayerPaletteUi_ = false;

}
void MainWindow::rebuildLayerPaletteBarBase() {

		if (!layerPaletteBar_) {

			return;

		}

		layerPaletteBar_->clear();

		layerPaletteSpacerAction_ = nullptr;

		addLayerButton_ = nullptr;

		deleteLayerButton_ = nullptr;



		auto *layerIcon = new QLabel("LAYERS", layerPaletteBar_);
		layerIcon->setStyleSheet("color: rgba(64, 180, 255, 0.85); font-size: 9px; font-weight: 700; letter-spacing: 1.5px; background: transparent; border: none; padding: 2px 0px;");
		layerIcon->setAlignment(Qt::AlignCenter);
		layerPaletteBar_->addWidget(layerIcon);



		layerPaletteHintLabel_ = new QLabel(layerPaletteBar_);

		layerPaletteHintLabel_->setStyleSheet("color: rgba(255,255,255,170); font-size: 11px;");

		layerPaletteHintLabel_->setVisible(false);

		layerPaletteBar_->addWidget(layerPaletteHintLabel_);



		layerPaletteCountLabel_ = new QLabel(layerPaletteBar_);

		layerPaletteCountLabel_->setStyleSheet("color: rgba(180,210,240,180); background: rgba(64,180,255,0.08); padding: 2px 6px; border-radius: 8px; font-size: 9px; border: none;");

		layerPaletteCountLabel_->setVisible(false);

		layerPaletteBar_->addWidget(layerPaletteCountLabel_);



		layerPaletteLegendLabel_ = new QLabel(layerPaletteBar_);

		layerPaletteLegendLabel_->setText(QStringLiteral("VIS  LOCK"));
		layerPaletteLegendLabel_->setStyleSheet("color: rgba(200,210,225,120); font-size: 8px; background: transparent; border: none; padding: 0px;");
		layerPaletteLegendLabel_->setAlignment(Qt::AlignCenter);
		layerPaletteLegendLabel_->setVisible(false); // Hidden - icons shown on swatches instead

		layerPaletteBar_->addWidget(layerPaletteLegendLabel_);



		QSettings s("AxisGlam", "AxisGlam");

		if (!s.value("layers/helpShown", false).toBool()) {

			QTimer::singleShot(250, this, [this] {

				if (!layerPaletteBar_) return;

				const QPoint gp = layerPaletteBar_->mapToGlobal(QPoint(20, 0));

				QToolTip::showText(gp, "Tip: Click a swatch to edit its layer.\nRight-click for more options.", layerPaletteBar_);

			});

			s.setValue("layers/helpShown", true);

		}



		auto *spacer = new QWidget(layerPaletteBar_);
		spacer->setFixedHeight(4);
		layerPaletteSpacerAction_ = layerPaletteBar_->addWidget(spacer);



		auto *addBtn = new QToolButton(layerPaletteBar_);

		addLayerButton_ = addBtn;

		addBtn->setAutoRaise(true);

		addBtn->setToolButtonStyle(Qt::ToolButtonIconOnly);

		addBtn->setIcon(makeAddLayerIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));

		addBtn->setToolTip("Add layer");

		layerPaletteBar_->addWidget(addBtn);

		addBtn->installEventFilter(this);

		connect(addBtn, &QAbstractButton::clicked, this, [this] {

			addLayer();

		});



		auto *delBtn = new QToolButton(layerPaletteBar_);

		deleteLayerButton_ = delBtn;

		delBtn->setAutoRaise(true);

		delBtn->setToolButtonStyle(Qt::ToolButtonIconOnly);

		delBtn->setIcon(makeDeleteIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));

		delBtn->setToolTip("Delete active layer");

		layerPaletteBar_->addWidget(delBtn);

		delBtn->installEventFilter(this);

		connect(delBtn, &QAbstractButton::clicked, this, [this] {

			deleteActiveLayer();

		});



		auto *gearBtn = new QToolButton(layerPaletteBar_);

		gearBtn->setAutoRaise(true);

		gearBtn->setToolButtonStyle(Qt::ToolButtonIconOnly);

		gearBtn->setPopupMode(QToolButton::InstantPopup);

		gearBtn->setIcon(makeDetailsIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));

		gearBtn->setToolTip("Layer actions");

		gearBtn->installEventFilter(this);

		auto *gearMenu = new QMenu(gearBtn);

		{

			auto *visibleAct = gearMenu->addAction(QIcon::fromTheme("view-visible", neonIcon(QStyle::SP_DialogYesButton)), "Visible");

			visibleAct->setCheckable(true);

			connect(visibleAct, &QAction::triggered, this, [this, visibleAct] {

				if (!structuredDoc_.has_value() || structuredDoc_->layers.isEmpty()) return;

				const int idx = qBound(0, activeLayerIndex_, structuredDoc_->layers.size() - 1);

				setLayerVisibility(idx, visibleAct->isChecked());

			});

			auto *lockedAct = gearMenu->addAction(QIcon::fromTheme("object-locked", neonIcon(QStyle::SP_DialogCancelButton)), "Locked");

			lockedAct->setCheckable(true);

			connect(lockedAct, &QAction::triggered, this, [this, lockedAct] {

				if (!structuredDoc_.has_value() || structuredDoc_->layers.isEmpty()) return;

				const int idx = qBound(0, activeLayerIndex_, structuredDoc_->layers.size() - 1);

				setLayerLocked(idx, lockedAct->isChecked());

			});

			auto *outputAct = gearMenu->addAction(QIcon::fromTheme("media-record", neonIcon(QStyle::SP_MediaPlay)), "Output enabled");

			outputAct->setCheckable(true);

			connect(outputAct, &QAction::triggered, this, [this, outputAct] {

				if (!structuredDoc_.has_value() || structuredDoc_->layers.isEmpty()) return;

				const int idx = qBound(0, activeLayerIndex_, structuredDoc_->layers.size() - 1);

				setOutputEnabledForLayer(idx, outputAct->isChecked());

			});

			gearMenu->addSeparator();

			auto *renameAct = gearMenu->addAction(QIcon::fromTheme("edit-rename", neonIcon(QStyle::SP_FileDialogContentsView)), "Rename layer…\tF2");

			connect(renameAct, &QAction::triggered, this, [this] {

				renameActiveLayer();

			});

			auto *dupAct = gearMenu->addAction(QIcon::fromTheme("edit-copy", neonIcon(QStyle::SP_DialogOpenButton)), "Duplicate layer\tCtrl+D");

			connect(dupAct, &QAction::triggered, this, [this] {

				duplicateActiveLayer();

			});

			auto *dupOffsetAct = gearMenu->addAction(QIcon::fromTheme("edit-copy", neonIcon(QStyle::SP_FileDialogContentsView)), "Duplicate with offsets…");

			connect(dupOffsetAct, &QAction::triggered, this, [this] {

				duplicateActiveLayerWithOffsets();

			});

			gearMenu->addSeparator();

			auto *moveHereAct = gearMenu->addAction(QIcon::fromTheme("go-jump", neonIcon(QStyle::SP_ArrowRight)), "Move selection to active layer");

			connect(moveHereAct, &QAction::triggered, this, [this] {

				moveSelectionToLayer(activeLayerIndex_);

			});

			auto *moveNextAct = gearMenu->addAction(QIcon::fromTheme("go-next", neonIcon(QStyle::SP_ArrowDown)), "Move selection to next layer");

			connect(moveNextAct, &QAction::triggered, this, [this] {

				moveSelectionToNextLayer();

			});

			gearMenu->addSeparator();

			auto *collapseAct = gearMenu->addAction(QIcon::fromTheme("view-restore", neonIcon(QStyle::SP_DialogResetButton)), "Collapse layers by type");

			connect(collapseAct, &QAction::triggered, this, [this] {

				smooshLayersIntoActiveLayer();

			});

			auto *recolorAct = gearMenu->addAction(QIcon::fromTheme("color-picker", neonIcon(QStyle::SP_DialogResetButton)), "Recolor layer…");

			connect(recolorAct, &QAction::triggered, this, [this, gearBtn] {

				if (!structuredDoc_.has_value() || structuredDoc_->layers.isEmpty()) return;

				const int idx = qBound(0, activeLayerIndex_, structuredDoc_->layers.size() - 1);

				const QColor current = structuredDoc_->layers[idx].color;

				QMenu presetMenu(this);

				const QVector<QColor> presets = {

					QColor("#00E5FF"), QColor("#00C853"), QColor("#FFD600"), QColor("#FF6D00"),

					QColor("#FF1744"), QColor("#D500F9"), QColor("#2979FF"), QColor("#1DE9B6")

				};

				for (const auto &c : presets) {

					QPixmap px(16, 16);

					px.fill(c);

					auto *a = presetMenu.addAction(QIcon(px), c.name(QColor::HexRgb).toUpper());

					a->setData(c);

				}

				presetMenu.addSeparator();

				auto *moreAct = presetMenu.addAction("More…");

				QAction *chosenAct = presetMenu.exec(gearBtn->mapToGlobal(QPoint(0, 0)));

				QColor chosen;

				if (chosenAct && chosenAct != moreAct) {

					chosen = chosenAct->data().value<QColor>();

				} else if (chosenAct == moreAct) {

					chosen = QColorDialog::getColor(current, this, "Layer Color");

				}

				if (!chosen.isValid() || chosen == current) return;

				const auto before = *structuredDoc_;

				auto after = *structuredDoc_;

				after.layers[idx].color = chosen;

				for (auto &s : after.shapes) {

					if (s.layerIndex == idx && s.type != laserapp::SvgShapeType::Image) {

						s.style.stroke = chosen;

					}

				}

				undoStack_.push(new ReplaceDocumentCommand(this, "Recolor Layer", before, after));

			});

			gearMenu->addSeparator();

			auto *hoverAct = gearMenu->addAction("Hover preview");

			hoverAct->setCheckable(true);

			hoverAct->setChecked(layerHoverPreviewEnabled_);

			connect(hoverAct, &QAction::toggled, this, [this](bool on) {

				layerHoverPreviewEnabled_ = on;

				QSettings s("AxisGlam", "AxisGlam");

				s.setValue("layers/hoverPreview", on);

				if (!on) clearLayerHoverPreview();

			});

			gearMenu->addSeparator();

			auto *settingsAct = gearMenu->addAction(QIcon::fromTheme("settings", neonIcon(QStyle::SP_FileDialogDetailedView)), "Layer settings…");

			connect(settingsAct, &QAction::triggered, this, [this] {

				QDialog dlg(this);
				QSettings s("AxisGlam", "AxisGlam");

				dlg.setWindowTitle("Layer Settings");

				auto *v = new QVBoxLayout(&dlg);

				auto *form = new QFormLayout();

				form->setContentsMargins(0, 0, 0, 0);

				form->setSpacing(6);

				auto *opCombo = new QComboBox(&dlg);

				opCombo->addItem(opTypeToDisplayName(laserapp::LayerOperationType::Cut), int(laserapp::LayerOperationType::Cut));

				opCombo->addItem(opTypeToDisplayName(laserapp::LayerOperationType::Engrave), int(laserapp::LayerOperationType::Engrave));

				opCombo->addItem(opTypeToDisplayName(laserapp::LayerOperationType::Tool), int(laserapp::LayerOperationType::Tool));

				opCombo->addItem(opTypeToDisplayName(laserapp::LayerOperationType::Label), int(laserapp::LayerOperationType::Label));

				opCombo->setCurrentIndex(opTypeToIndex(defaultLayerOpType_));

				form->addRow("Default type", opCombo);

				auto *modeCombo = new QComboBox(&dlg);

				modeCombo->addItem(engraveModeToDisplayName(laserapp::EngraveMode::Fill), int(laserapp::EngraveMode::Fill));

				modeCombo->addItem(engraveModeToDisplayName(laserapp::EngraveMode::Line), int(laserapp::EngraveMode::Line));

				modeCombo->setCurrentIndex(engraveModeToIndex(defaultLayerEngraveMode_));

				form->addRow("Default engrave mode", modeCombo);

				auto *compactCheck = new QCheckBox("Compact Layers bar", &dlg);

				compactCheck->setChecked(layerPaletteCompactMode_);

				form->addRow("UI", compactCheck);

				auto *enhancedTransitionsCheck = new QCheckBox("Enable enhanced transitions (spin)", &dlg);

				enhancedTransitionsCheck->setChecked(s.value("ui/enhancedTransitions", false).toBool());

				form->addRow("Motion", enhancedTransitionsCheck);

				v->addLayout(form);

				auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);

				v->addWidget(buttons);

				connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);

				connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

				if (dlg.exec() != QDialog::Accepted) return;

				defaultLayerOpType_ = opTypeFromIndex(opCombo->currentIndex());

				defaultLayerEngraveMode_ = engraveModeFromIndex(modeCombo->currentIndex());

				layerPaletteCompactMode_ = compactCheck->isChecked();

				s.setValue("layers/defaultOpType", int(defaultLayerOpType_));

				s.setValue("layers/defaultEngraveMode", int(defaultLayerEngraveMode_));

				s.setValue("layers/compactMode", layerPaletteCompactMode_);

				s.setValue("ui/enhancedTransitions", enhancedTransitionsCheck->isChecked());

				rebuildLayerPaletteBarBase();

				syncLayerPaletteUiFromDoc();

			});

		}

		connect(gearMenu, &QMenu::aboutToShow, this, [this, gearMenu] {

			if (!structuredDoc_.has_value() || structuredDoc_->layers.isEmpty()) {

				return;

			}

			const int idx = qBound(0, activeLayerIndex_, structuredDoc_->layers.size() - 1);

			const auto &layer = structuredDoc_->layers[idx];

			for (auto *act : gearMenu->actions()) {

				if (act->text() == "Visible") {

					act->setChecked(layer.visible);

				} else if (act->text() == "Locked") {

					act->setChecked(layer.locked);

				} else if (act->text() == "Output enabled") {

					bool any = false;

					bool allEnabled = true;

					for (const auto &s : structuredDoc_->shapes) {

						if (s.layerIndex != idx) continue;

						any = true;

						allEnabled = allEnabled && s.outputEnabled;

					}

					act->setEnabled(any);

					act->setChecked(allEnabled && any);

				} else if (act->text() == "Hover preview") {

					act->setChecked(layerHoverPreviewEnabled_);

				}

			}

		});

		gearBtn->setMenu(gearMenu);

		layerPaletteBar_->addWidget(gearBtn);

		// Layer shortcuts

		auto *addShortcut = new QShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+L")), this);

		connect(addShortcut, &QShortcut::activated, this, [this] { addLayer(); });

		auto *renameShortcut = new QShortcut(QKeySequence(QStringLiteral("F2")), this);

		connect(renameShortcut, &QShortcut::activated, this, [this] { renameActiveLayer(); });

		auto *dupShortcut = new QShortcut(QKeySequence(QStringLiteral("Ctrl+D")), this);

		connect(dupShortcut, &QShortcut::activated, this, [this] { duplicateActiveLayer(); });

		auto *deleteShortcut = new QShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+Delete")), this);

		connect(deleteShortcut, &QShortcut::activated, this, [this] { deleteActiveLayer(); });

	}



void MainWindow::renameActiveLayer() {

		if (!structuredDoc_.has_value() || structuredDoc_->layers.isEmpty()) {

			return;

		}

		const int idx = qBound(0, activeLayerIndex_, structuredDoc_->layers.size() - 1);

		const auto before = *structuredDoc_;

		auto after = before;

		const QString currentName = after.layers[idx].name.trimmed().isEmpty()

			? QString("Layer %1").arg(idx + 1)

			: after.layers[idx].name;

		bool ok = false;

		const QString newName = QInputDialog::getText(this, "Rename Layer", "Layer name:", QLineEdit::Normal, currentName, &ok).trimmed();

		if (!ok || newName.isEmpty() || newName == currentName) {

			return;

		}

		after.layers[idx].name = newName;

		undoStack_.push(new ReplaceDocumentCommand(this, "Rename Layer", before, after));

	}



void MainWindow::duplicateActiveLayer() {

		if (!structuredDoc_.has_value() || structuredDoc_->layers.isEmpty()) {

			return;

		}

		const int srcIdx = qBound(0, activeLayerIndex_, structuredDoc_->layers.size() - 1);

		const auto before = *structuredDoc_;

		auto after = before;

		laserapp::SvgLayer newLayer = after.layers[srcIdx];

		const int newIdx = after.layers.size();

		newLayer.color = nextLayerColor(newIdx);

		const QString baseName = newLayer.name.trimmed().isEmpty() ? QString("Layer %1").arg(srcIdx + 1) : newLayer.name.trimmed();

		newLayer.name = QString("%1 Copy").arg(baseName);

		after.layers.push_back(newLayer);

		// Duplicate shapes from source layer into new layer.

		const int originalShapeCount = after.shapes.size();

		for (int i = 0; i < originalShapeCount; ++i) {

			const auto &s = after.shapes[i];

			if (s.layerIndex != srcIdx) {

				continue;

			}

			auto dup = s;

			dup.layerIndex = newIdx;

			if (dup.type != laserapp::SvgShapeType::Image) {

				dup.style.stroke = newLayer.color;

			}

			after.shapes.push_back(dup);

		}

		activeLayerIndex_ = newIdx;

		undoStack_.push(new ReplaceDocumentCommand(this, "Duplicate Layer", before, after));

	}



void MainWindow::setOutputEnabledForLayer(int layerIndex, bool enabled) {

		if (!structuredDoc_.has_value() || layerIndex < 0 || layerIndex >= structuredDoc_->layers.size()) {

			return;

		}

		const auto before = *structuredDoc_;

		auto after = *structuredDoc_;

		bool any = false;

		for (auto &s : after.shapes) {

			if (s.layerIndex != layerIndex) continue;

			any = true;

			s.outputEnabled = enabled;

		}

		if (!any) {

			return;

		}

		undoStack_.push(new ReplaceDocumentCommand(this, enabled ? "Enable Output" : "Disable Output", before, after));

	}






void MainWindow::duplicateActiveLayerWithOffsets() {

		if (!structuredDoc_.has_value() || structuredDoc_->layers.isEmpty()) return;

		const int srcIdx = qBound(0, activeLayerIndex_, structuredDoc_->layers.size() - 1);

		QDialog dlg(this);

		dlg.setWindowTitle("Duplicate Layer with Offsets");

		auto *v = new QVBoxLayout(&dlg);

		auto *form = new QFormLayout();

		form->setContentsMargins(0, 0, 0, 0);

		form->setSpacing(6);

		auto *countSpin = new QSpinBox(&dlg);

		countSpin->setRange(1, 20);

		countSpin->setValue(1);

		form->addRow("Copies", countSpin);

		auto *dxSpin = new QDoubleSpinBox(&dlg);

		dxSpin->setDecimals(3);

		dxSpin->setRange(-10000.0, 10000.0);

		dxSpin->setValue(5.0);

		dxSpin->setSuffix(" mm");

		form->addRow("Offset X", dxSpin);

		auto *dySpin = new QDoubleSpinBox(&dlg);

		dySpin->setDecimals(3);

		dySpin->setRange(-10000.0, 10000.0);

		dySpin->setValue(5.0);

		dySpin->setSuffix(" mm");

		form->addRow("Offset Y", dySpin);

		v->addLayout(form);

		auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);

		v->addWidget(buttons);

		connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);

		connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

		if (dlg.exec() != QDialog::Accepted) return;



		const int copies = countSpin->value();

		const double dx = dxSpin->value();

		const double dy = dySpin->value();



		const auto before = *structuredDoc_;

		auto after = before;

		const auto &srcLayer = before.layers[srcIdx];

		int lastNewIdx = srcIdx;

		for (int c = 1; c <= copies; ++c) {

			laserapp::SvgLayer newLayer = srcLayer;

			const int newIdx = after.layers.size();

			newLayer.color = nextLayerColor(newIdx);

			const QString baseName = srcLayer.name.trimmed().isEmpty() ? QString("Layer %1").arg(srcIdx + 1) : srcLayer.name.trimmed();

			newLayer.name = QString("%1 Copy %2").arg(baseName).arg(c);

			after.layers.push_back(newLayer);

			const int originalShapeCount = after.shapes.size();

			for (int i = 0; i < originalShapeCount; ++i) {

				const auto &s = after.shapes[i];

				if (s.layerIndex != srcIdx) continue;

				auto dup = s;

				dup.layerIndex = newIdx;

				dup.translate += QPointF(dx * c, dy * c);

				if (dup.type != laserapp::SvgShapeType::Image) {

					dup.style.stroke = newLayer.color;

				}

				after.shapes.push_back(dup);

			}

			lastNewIdx = newIdx;

		}

		activeLayerIndex_ = lastNewIdx;

		undoStack_.push(new ReplaceDocumentCommand(this, "Duplicate Layer Offset", before, after));

	}




void MainWindow::syncLayersUiFromDoc() {

		if (!structuredDoc_.has_value() || structuredDoc_->layers.isEmpty()) {

			activeLayerIndex_ = 0;

			if (layersTable_) {
				const QSignalBlocker blk(layersTable_);
				layersTable_->clearContents();
				layersTable_->setRowCount(0);
			}

			if (layersDock_ && layersDock_->isVisible()) {
				layersDock_->setVisible(false);
				if (layerPaletteOverlay_) layerPaletteOverlay_->adjustSize();
			}

			if (!syncingOperationsUi_) {
				syncOperationsUiFromDoc();
			}

			syncLayerPaletteUiFromDoc();

			return;

		}

		// Populate the overlay layers table — all properties visible simultaneously (XCS style)
		if (layersTable_) {
			const QSignalBlocker blk(layersTable_);
			syncingOperationsUi_ = true; // block cell-widget lambdas during construction
			layersTable_->clearContents();
			layersTable_->setRowCount(structuredDoc_->layers.size());

			for (int i = 0; i < structuredDoc_->layers.size(); ++i) {
				const auto &layer = structuredDoc_->layers[i];
				const QString displayName = layer.name.trimmed().isEmpty() ? QString("Layer %1").arg(i + 1) : layer.name;

				// Check if this layer contains any image shapes
				bool hasImages = false;
				for (const auto &shape : structuredDoc_->shapes) {
					if (shape.layerIndex == i && shape.type == laserapp::SvgShapeType::Image) {
						hasImages = true;
						break;
					}
				}

				auto *nameItem = new QTableWidgetItem(displayName);
				nameItem->setForeground(layersTable_->palette().brush(QPalette::Text));
				nameItem->setData(Qt::UserRole + 1, layer.color);        // Color
				nameItem->setData(Qt::UserRole + 2, layer.visible);      // Visibility
				nameItem->setData(Qt::UserRole + 3, layer.locked);       // Lock
				nameItem->setData(Qt::UserRole + 4, (int)layer.opType);  // Operation type
				nameItem->setData(Qt::UserRole + 5, hasImages);          // Has images
				nameItem->setData(Qt::UserRole, i);
				nameItem->setFlags(nameItem->flags() | Qt::ItemIsEditable | Qt::ItemIsDragEnabled | Qt::ItemIsDropEnabled);
				layersTable_->setItem(i, 0, nameItem);

				// Type column — inline combo, editable without selecting the row
				auto *typeCombo = new QComboBox(layersTable_);
				typeCombo->addItem(opTypeToDisplayName(laserapp::LayerOperationType::Cut));
				typeCombo->addItem(opTypeToDisplayName(laserapp::LayerOperationType::Engrave));
				typeCombo->addItem(opTypeToDisplayName(laserapp::LayerOperationType::Tool));
				typeCombo->addItem(opTypeToDisplayName(laserapp::LayerOperationType::Label));
				typeCombo->setCurrentIndex(opTypeToIndex(layer.opType));
				layersTable_->setCellWidget(i, 1, typeCombo);
				connect(typeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this, i](int idx) {
					if (syncingOperationsUi_) return;
					if (!structuredDoc_.has_value() || i >= structuredDoc_->layers.size()) return;
					structuredDoc_->layers[i].opType = opTypeFromIndex(idx);
					// When switching TO Engrave, default to Fill; Mode combo handles the rest
					if (structuredDoc_->layers[i].opType == laserapp::LayerOperationType::Engrave
						&& structuredDoc_->layers[i].engraveMode != laserapp::EngraveMode::Fill
						&& structuredDoc_->layers[i].engraveMode != laserapp::EngraveMode::Line)
						structuredDoc_->layers[i].engraveMode = laserapp::EngraveMode::Fill;
					syncingOperationsUi_ = true;
					applyDocument(*structuredDoc_, true);
					QTimer::singleShot(0, this, [this]() { syncingOperationsUi_ = false; });
				});

				// Mode column — Fill/Line combo for Engrave layers, empty for others
				const bool isEngraveLayer = (layer.opType == laserapp::LayerOperationType::Engrave);
				if (isEngraveLayer) {
					auto *modeCombo = new QComboBox(layersTable_);
					modeCombo->addItem(engraveModeToDisplayName(laserapp::EngraveMode::Fill));
					modeCombo->addItem(engraveModeToDisplayName(laserapp::EngraveMode::Line));
					modeCombo->setCurrentIndex(engraveModeToIndex(layer.engraveMode));
					layersTable_->setCellWidget(i, 2, modeCombo);
					connect(modeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this, i](int idx) {
						if (syncingOperationsUi_) return;
						if (!structuredDoc_.has_value() || i >= structuredDoc_->layers.size()) return;
						structuredDoc_->layers[i].engraveMode = engraveModeFromIndex(idx);
						syncingOperationsUi_ = true;
						applyDocument(*structuredDoc_, true);
						QTimer::singleShot(0, this, [this]() { syncingOperationsUi_ = false; });
					});
				} else {
					// Non-engrave: show a dim dash
					auto *dash = new QLabel(QStringLiteral("—"), layersTable_);
					dash->setAlignment(Qt::AlignCenter);
					dash->setStyleSheet(QStringLiteral("color: rgba(120,130,150,0.5); background: transparent;"));
					layersTable_->setCellWidget(i, 2, dash);
				}

				// Speed column — inline spinbox (mm/s)
				auto *speedSpin = new QDoubleSpinBox(layersTable_);
				speedSpin->setDecimals(1);
				speedSpin->setRange(0.01, 2000.0);
				speedSpin->setSingleStep(10.0);
				speedSpin->setKeyboardTracking(false);
				speedSpin->setValue(std::max(0.0, layer.feedRateMmPerMin) / 60.0);
				layersTable_->setCellWidget(i, 3, speedSpin);
				connect(speedSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this, i](double v) {
					if (syncingOperationsUi_) return;
					if (!structuredDoc_.has_value() || i >= structuredDoc_->layers.size()) return;
					structuredDoc_->layers[i].feedRateMmPerMin = std::max(0.01, v) * 60.0;
					syncingOperationsUi_ = true;
					applyDocument(*structuredDoc_, true);
					QTimer::singleShot(0, this, [this]() { syncingOperationsUi_ = false; });
				});

				// Power column — inline spinbox (%)
				auto *powerSpin = new QDoubleSpinBox(layersTable_);
				powerSpin->setDecimals(1);
				powerSpin->setRange(0.0, 100.0);
				powerSpin->setSingleStep(1.0);
				powerSpin->setSuffix(QStringLiteral("%"));
				powerSpin->setKeyboardTracking(false);
				powerSpin->setValue(std::clamp(double(layer.powerS) / 10.0, 0.0, 100.0));
				layersTable_->setCellWidget(i, 4, powerSpin);
				connect(powerSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this, i](double v) {
					if (syncingOperationsUi_) return;
					if (!structuredDoc_.has_value() || i >= structuredDoc_->layers.size()) return;
					const int s = int(std::lround(std::clamp(v, 0.0, 100.0) * 10.0));
					structuredDoc_->layers[i].powerS = std::clamp(s, 0, 1000);
					syncingOperationsUi_ = true;
					applyDocument(*structuredDoc_, true);
					QTimer::singleShot(0, this, [this]() { syncingOperationsUi_ = false; });
				});

				// Passes column — inline spinbox
				auto *passesSpin = new QSpinBox(layersTable_);
				passesSpin->setRange(1, 100);
				passesSpin->setSingleStep(1);
				passesSpin->setKeyboardTracking(false);
				passesSpin->setValue(layer.passes);
				layersTable_->setCellWidget(i, 5, passesSpin);
				connect(passesSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, [this, i](int v) {
					if (syncingOperationsUi_) return;
					if (!structuredDoc_.has_value() || i >= structuredDoc_->layers.size()) return;
					structuredDoc_->layers[i].passes = v;
					syncingOperationsUi_ = true;
					applyDocument(*structuredDoc_, true);
					QTimer::singleShot(0, this, [this]() { syncingOperationsUi_ = false; });
				});

				// Machine column — inline combo for connected machines
				auto *machineCombo = new QComboBox(layersTable_);
				machineCombo->addItem(QStringLiteral("(Active)"));
				// Populate with connected GRBL sessions
				int connectedCount = 0;
				for (int si = 0; si < grblSessions_.size(); ++si) {
					auto &session = *grblSessions_[si];
					if (session.controller && session.controller->isConnected()) {
						const QString displayName = session.label.isEmpty()
							? QStringLiteral("Controller %1").arg(session.id)
							: session.label;
						machineCombo->addItem(displayName);
						++connectedCount;
					}
				}
				// Select current assignment
				if (layer.machineAssignment.isEmpty()) {
					machineCombo->setCurrentIndex(0);
				} else {
					const int mi = machineCombo->findText(layer.machineAssignment);
					machineCombo->setCurrentIndex(mi >= 0 ? mi : 0);
				}
				machineCombo->setToolTip(QStringLiteral("Send this layer to a specific connected machine\n(Active) = use whichever machine is currently active"));
				layersTable_->setCellWidget(i, 6, machineCombo);
				connect(machineCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this, i, machineCombo](int idx) {
					if (syncingOperationsUi_) return;
					if (!structuredDoc_.has_value() || i >= structuredDoc_->layers.size()) return;
					structuredDoc_->layers[i].machineAssignment = (idx <= 0) ? QString() : machineCombo->currentText();
					syncingOperationsUi_ = true;
					applyDocument(*structuredDoc_, true);
					QTimer::singleShot(0, this, [this]() { syncingOperationsUi_ = false; });
				});

				// Flags column (visibility + lock icons rendered by delegate)
				auto *flagsItem = new QTableWidgetItem();
				flagsItem->setData(Qt::UserRole + 2, layer.visible);
				flagsItem->setData(Qt::UserRole + 3, layer.locked);
				flagsItem->setFlags((flagsItem->flags() & ~Qt::ItemIsEditable) | Qt::ItemIsDragEnabled | Qt::ItemIsDropEnabled);
				layersTable_->setItem(i, 7, flagsItem);

				layersTable_->setRowHeight(i, 30);
			}

			syncingOperationsUi_ = false;
			layersTable_->setCurrentCell(activeLayerIndex_, 0);

			// Hide the Machine column when there's only one (or zero) connected sessions —
			// no need to pick a machine when there's only one option.
			{
				int totalConnected = 0;
				QStringList connectedLabels;
				for (int si = 0; si < grblSessions_.size(); ++si) {
					if (grblSessions_[si]->controller && grblSessions_[si]->controller->isConnected()) {
						++totalConnected;
						const QString label = grblSessions_[si]->label.isEmpty()
							? QStringLiteral("Controller %1").arg(grblSessions_[si]->id)
							: grblSessions_[si]->label;
						connectedLabels.append(label);
					}
				}
				layersTable_->setColumnHidden(6, totalConnected <= 1);
				// Grow dock width when Machine column is visible
				layersDock_->setMinimumWidth(totalConnected > 1 ? 480 : 396);
				if (cameraDockWidget_)
					cameraDockWidget_->updateMachineList(connectedLabels);
			}

			// Auto-fit table height to all rows — no scrollbar needed
			{
				int totalH = layersTable_->horizontalHeader()->height();
				for (int r = 0; r < layersTable_->rowCount(); ++r)
					totalH += layersTable_->rowHeight(r);
				layersTable_->setFixedHeight(totalH);
			}
			if (layersDock_ && layersDock_->isVisible()) {
				// compartmentManager_ re-anchors the overlay via QEvent::Resize automatically.
			}
		}

		if (!syncingOperationsUi_) {
			syncOperationsUiFromDoc();
		}

		syncLayerPaletteUiFromDoc();

	}


// ===== END OF FUNCTION =====
void MainWindow::syncBasicLayerPanelFromDoc() {

		if (!layerPropsVisible_) {

			return;

		}

		if (!layerBasicNameEdit_ || !layerBasicTypeCombo_ || !layerBasicModeCombo_ || !layerBasicSpeedSpin_ || !layerBasicPowerSpin_ || !layerBasicPassesSpin_) {

			return;

		}

		syncingLayerBasicUi_ = true;

		if (!structuredDoc_.has_value() || structuredDoc_->layers.isEmpty() || activeLayerIndex_ < 0 || activeLayerIndex_ >= structuredDoc_->layers.size()) {

			layerBasicNameEdit_->setText(QString());

			layerBasicTypeCombo_->setCurrentIndex(0);

			layerBasicModeCombo_->setCurrentIndex(0);

			layerBasicModeCombo_->setEnabled(false);

			layerBasicSpeedSpin_->setValue(0.0);

			layerBasicPowerSpin_->setValue(0.0);

			layerBasicPassesSpin_->setValue(1);

			if (layerAdvancedIntervalSpin_) {

				layerAdvancedIntervalSpin_->setValue(0.0);

				layerAdvancedIntervalSpin_->setEnabled(false);

			}

			if (layerAdvancedLeadInSpin_) layerAdvancedLeadInSpin_->setValue(0.0);

			if (layerAdvancedLeadOutSpin_) layerAdvancedLeadOutSpin_->setValue(0.0);

			if (layerAdvancedDashOnSpin_) layerAdvancedDashOnSpin_->setValue(0.0);

			if (layerAdvancedDashOffSpin_) layerAdvancedDashOffSpin_->setValue(0.0);

			if (layerAdvancedPassOffsetSpin_) layerAdvancedPassOffsetSpin_->setValue(0.0);

			if (layerAdvancedZOffsetSpin_) layerAdvancedZOffsetSpin_->setValue(0.0);

			if (layerAdvancedMinPowerSpin_) layerAdvancedMinPowerSpin_->setValue(-1);

			if (layerAdvancedMaxPowerSpin_) layerAdvancedMaxPowerSpin_->setValue(-1);

			if (layerAdvancedGradientCheck_) layerAdvancedGradientCheck_->setChecked(false);

			if (layerAdvancedGradientStartSpin_) layerAdvancedGradientStartSpin_->setValue(0);

			if (layerAdvancedGradientEndSpin_) layerAdvancedGradientEndSpin_->setValue(1000);

			if (layerAdvancedCornerRampSpin_) layerAdvancedCornerRampSpin_->setValue(0.0);

			if (layerAdvancedCornerPowerSpin_) layerAdvancedCornerPowerSpin_->setValue(-1);

			if (layerAdvancedCornerFeedSpin_) layerAdvancedCornerFeedSpin_->setValue(1.0);

			syncingLayerBasicUi_ = false;

			return;

		}

		const auto &layer = structuredDoc_->layers[activeLayerIndex_];

		if (layerPropsInfoLabel_) {

			const QString name = layer.name.trimmed().isEmpty() ? QString("Layer %1").arg(activeLayerIndex_ + 1) : layer.name.trimmed();

const QString typeStr = opTypeToDisplayName(layer.opType);

			const QString modeStr = (layer.opType == laserapp::LayerOperationType::Engrave)

				? engraveModeToDisplayName(layer.engraveMode)

				: QStringLiteral("Line");

			layerPropsInfoLabel_->setText(QString("%1 - %2 / %3").arg(name, typeStr, modeStr));

		}

		if (layerPropsActiveBadge_) layerPropsActiveBadge_->setVisible(true);

		if (layerPropsVisibleCheck_) layerPropsVisibleCheck_->setChecked(layer.visible);

		if (layerPropsLockedCheck_) layerPropsLockedCheck_->setChecked(layer.locked);

		layerBasicNameEdit_->setText(layer.name);

		layerBasicTypeCombo_->setCurrentIndex(opTypeToIndex(layer.opType));

		layerBasicModeCombo_->setCurrentIndex(engraveModeToIndex(layer.engraveMode));

		const bool modeEnabled = (layer.opType == laserapp::LayerOperationType::Engrave);

		layerBasicModeCombo_->setEnabled(modeEnabled);

		layerBasicSpeedSpin_->setValue(std::max(0.0, layer.feedRateMmPerMin) / 60.0);

		layerBasicPowerSpin_->setValue(std::clamp(double(layer.powerS) / 10.0, 0.0, 100.0));

		layerBasicPassesSpin_->setValue(layer.passes);

		if (layerAdvancedIntervalSpin_) {

			layerAdvancedIntervalSpin_->setValue(layer.engraveFillIntervalMm);

			layerAdvancedIntervalSpin_->setEnabled(layer.opType == laserapp::LayerOperationType::Engrave && layer.engraveMode == laserapp::EngraveMode::Fill);

		}

		if (layerAdvancedLeadInSpin_) layerAdvancedLeadInSpin_->setValue(layer.leadInMm);

		if (layerAdvancedLeadOutSpin_) layerAdvancedLeadOutSpin_->setValue(layer.leadOutMm);

		if (layerAdvancedDashOnSpin_) layerAdvancedDashOnSpin_->setValue(layer.dashOnMm);

		if (layerAdvancedDashOffSpin_) layerAdvancedDashOffSpin_->setValue(layer.dashOffMm);

		if (layerAdvancedPassOffsetSpin_) layerAdvancedPassOffsetSpin_->setValue(layer.passOffsetMm);

		if (layerAdvancedZOffsetSpin_) layerAdvancedZOffsetSpin_->setValue(layer.zOffsetMm);

		if (layerAdvancedMinPowerSpin_) layerAdvancedMinPowerSpin_->setValue(layer.minPowerS);

		if (layerAdvancedMaxPowerSpin_) layerAdvancedMaxPowerSpin_->setValue(layer.maxPowerS);

		if (layerAdvancedGradientCheck_) layerAdvancedGradientCheck_->setChecked(layer.gradientFillEnabled);

		if (layerAdvancedGradientStartSpin_) layerAdvancedGradientStartSpin_->setValue(layer.gradientStartPowerS);

		if (layerAdvancedGradientEndSpin_) layerAdvancedGradientEndSpin_->setValue(layer.gradientEndPowerS);

		if (layerAdvancedCornerRampSpin_) layerAdvancedCornerRampSpin_->setValue(layer.cornerRampMm);

		if (layerAdvancedCornerPowerSpin_) layerAdvancedCornerPowerSpin_->setValue(layer.cornerPowerS);

		if (layerAdvancedCornerFeedSpin_) layerAdvancedCornerFeedSpin_->setValue(layer.cornerFeedScale);

		syncingLayerBasicUi_ = false;

	}

void MainWindow::syncOperationsUiFromDoc() {

		if (!operationsTable_) {

			return;

		}

		// If we're already syncing (e.g., from a spinbox value change), don't rebuild
		if (syncingOperationsUi_) {
			return;

		}

		const QSignalBlocker tableBlock(operationsTable_);

		syncingOperationsUi_ = true;

		operationsTable_->clearContents();

		operationsTable_->setRowCount(0);



		if (!structuredDoc_.has_value() || structuredDoc_->layers.isEmpty()) {

			operationsTable_->setVisible(false);
			syncingOperationsUi_ = false;

			return;

		}



		operationsTable_->setRowCount(structuredDoc_->layers.size());

		for (int i = 0; i < structuredDoc_->layers.size(); ++i) {

			const auto &layer = structuredDoc_->layers[i];

			const QString displayName = layer.name.trimmed().isEmpty() ? QString("Layer %1").arg(i + 1) : layer.name;



			// Layer name (editable). The first column is custom-painted by LayerItemDelegate.

			auto *nameItem = new QTableWidgetItem(displayName);

			// Ensure text is visible in dark themes.

			nameItem->setForeground(operationsTable_->palette().brush(QPalette::Text));

			nameItem->setData(Qt::UserRole + 1, layer.color);

			bool hasImages = false;

			for (const auto &shape : structuredDoc_->shapes) {

				if (shape.layerIndex == i && shape.type == laserapp::SvgShapeType::Image) {

					hasImages = true;

					break;

				}

			}

			nameItem->setData(Qt::UserRole + 5, hasImages);

			nameItem->setData(Qt::UserRole, i);

			nameItem->setFlags(nameItem->flags() | Qt::ItemIsEditable | Qt::ItemIsDragEnabled | Qt::ItemIsDropEnabled);

			operationsTable_->setItem(i, 0, nameItem);



			// Type

			auto *typeCombo = new QComboBox(operationsTable_);

			typeCombo->addItem(opTypeToDisplayName(laserapp::LayerOperationType::Cut));

			typeCombo->addItem(opTypeToDisplayName(laserapp::LayerOperationType::Engrave));

			typeCombo->addItem(opTypeToDisplayName(laserapp::LayerOperationType::Tool));

			typeCombo->addItem(opTypeToDisplayName(laserapp::LayerOperationType::Label));

			typeCombo->setCurrentIndex(opTypeToIndex(layer.opType));

			operationsTable_->setCellWidget(i, 1, typeCombo);

			connect(typeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this, i](int idx) {

				if (syncingOperationsUi_) {

					return;

				}

				if (!structuredDoc_.has_value()) {

					return;

				}

				if (i < 0 || i >= structuredDoc_->layers.size()) {

					return;

				}

				structuredDoc_->layers[i].opType = opTypeFromIndex(idx);

				// Prevent table rebuild during value change
				syncingOperationsUi_ = true;
				applyDocument(*structuredDoc_, true);
				// Defer reset to allow all pending events to process
				QTimer::singleShot(0, this, [this]() {
					syncingOperationsUi_ = false;
				});
				// Note: syncOperationsUiFromDoc() will be called by showStructuredDoc() if needed

			});



			// Mode (Fill/Line for Engrave; Line-only for Cut)

			auto *modeCombo = new QComboBox(operationsTable_);

			modeCombo->addItem(engraveModeToDisplayName(laserapp::EngraveMode::Fill));

			modeCombo->addItem(engraveModeToDisplayName(laserapp::EngraveMode::Line));

			modeCombo->setCurrentIndex(engraveModeToIndex(layer.engraveMode));

			const bool modeEnabled = (layer.opType == laserapp::LayerOperationType::Engrave);

			modeCombo->setEnabled(modeEnabled);

			operationsTable_->setCellWidget(i, 2, modeCombo);

			connect(modeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this, i](int idx) {

				if (syncingOperationsUi_) {

					return;

				}

				if (!structuredDoc_.has_value()) {

					return;

				}

				if (i < 0 || i >= structuredDoc_->layers.size()) {

					return;

				}

				if (structuredDoc_->layers[i].opType != laserapp::LayerOperationType::Engrave) {

					return;

				}

				structuredDoc_->layers[i].engraveMode = engraveModeFromIndex(idx);

				// Prevent table rebuild during value change
				syncingOperationsUi_ = true;
				applyDocument(*structuredDoc_, true);
				// Defer reset to allow all pending events to process
				QTimer::singleShot(0, this, [this]() {
					syncingOperationsUi_ = false;
				});
				// Note: syncOperationsUiFromDoc() will be called by showStructuredDoc() if needed

			});



			// Speed (mm/s)

			auto *speedSpin = new QDoubleSpinBox(operationsTable_);

			speedSpin->setDecimals(2);

			speedSpin->setRange(0.01, 2000.0);

			speedSpin->setSingleStep(1.0);

			speedSpin->setKeyboardTracking(false);

			speedSpin->setValue(std::max(0.0, layer.feedRateMmPerMin) / 60.0);

			operationsTable_->setCellWidget(i, 3, speedSpin);

			connect(speedSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this, i](double v) {
				if (syncingOperationsUi_) {
					return;

				}

				if (!structuredDoc_.has_value()) {

					return;

				}

				if (i < 0 || i >= structuredDoc_->layers.size()) {

					return;

				}

				structuredDoc_->layers[i].feedRateMmPerMin = std::max(0.01, v) * 60.0;

				// Prevent table rebuild during value change
				syncingOperationsUi_ = true;
				applyDocument(*structuredDoc_, true);
				// Defer reset to allow all pending events to process
				QTimer::singleShot(0, this, [this]() {
					syncingOperationsUi_ = false;
				});

			});



			// Power (%) of max S (assume GRBL-style S max = 1000)

			auto *powerSpin = new QDoubleSpinBox(operationsTable_);

			powerSpin->setDecimals(1);

			powerSpin->setRange(0.0, 100.0);

			powerSpin->setSingleStep(1.0);

			powerSpin->setSuffix(" %");

			powerSpin->setKeyboardTracking(false);

			powerSpin->setValue(std::clamp(double(layer.powerS) / 10.0, 0.0, 100.0));

			operationsTable_->setCellWidget(i, 4, powerSpin);

			connect(powerSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this, i](double v) {

				if (syncingOperationsUi_) {

					return;

				}

				if (!structuredDoc_.has_value()) {

					return;

				}

				if (i < 0 || i >= structuredDoc_->layers.size()) {

					return;

				}

				const int s = int(std::lround(std::clamp(v, 0.0, 100.0) * 10.0));

				structuredDoc_->layers[i].powerS = std::clamp(s, 0, 1000);

				// Prevent table rebuild during value change
				syncingOperationsUi_ = true;
				applyDocument(*structuredDoc_, true);
				// Defer reset to allow all pending events to process
				QTimer::singleShot(0, this, [this]() {
					syncingOperationsUi_ = false;
				});

			});



			// Passes

			auto *passesSpin = new QSpinBox(operationsTable_);

			passesSpin->setRange(1, 100);

			passesSpin->setSingleStep(1);

			passesSpin->setKeyboardTracking(false);

			passesSpin->setValue(layer.passes);

			operationsTable_->setCellWidget(i, 5, passesSpin);

			connect(passesSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, [this, i](int v) {

				if (syncingOperationsUi_) {

					return;

				}

				if (!structuredDoc_.has_value()) {

					return;

				}

				if (i < 0 || i >= structuredDoc_->layers.size()) {

					return;

				}

				structuredDoc_->layers[i].passes = v;

				// Prevent table rebuild during value change
				syncingOperationsUi_ = true;
				applyDocument(*structuredDoc_, true);
				// Defer reset to allow all pending events to process
				QTimer::singleShot(0, this, [this]() {
					syncingOperationsUi_ = false;
				});

			});

		}



		// Keep selection consistent with active layer.

		const int row = qBound(0, activeLayerIndex_, structuredDoc_->layers.size() - 1);

		operationsTable_->setCurrentCell(row, 0);

		operationsTable_->setVisible(true);

		syncingOperationsUi_ = false;

	}

void MainWindow::smooshLayersIntoActiveLayer() {

		if (!structuredDoc_.has_value() || structuredDoc_->layers.isEmpty()) {

			return;

		}

		if (structuredDoc_->layers.size() < 2) {

			statusBar()->showMessage("Already only one layer.", 2000);

			return;

		}

		const auto before = *structuredDoc_;



		auto groupIdForLayer = [](const laserapp::SvgLayer &layer) -> int {

			// 0 = Cut, 1 = Engrave (Fill), 2 = Engrave (Line)

			if (layer.opType == laserapp::LayerOperationType::Cut) {

				return 0;

			}

			return (layer.engraveMode == laserapp::EngraveMode::Fill) ? 1 : 2;

		};



		int repOldLayerIndex[3] = {-1, -1, -1};

		for (int i = 0; i < before.layers.size(); ++i) {

			const int gid = groupIdForLayer(before.layers[i]);

			if (gid >= 0 && gid < 3 && repOldLayerIndex[gid] < 0) {

				repOldLayerIndex[gid] = i;

			}

		}



		int groupIdToAfterIndex[3] = {-1, -1, -1};

		auto after = before;

		after.layers.clear();

		after.layers.reserve(3);

		{

			int nextIdx = 0;

			for (int gid = 0; gid < 3; ++gid) {

				const int rep = repOldLayerIndex[gid];

				if (rep < 0) {

					continue;

				}

				laserapp::SvgLayer layer = before.layers[rep];

				if (gid == 0) layer.name = QStringLiteral("Cut");

				else if (gid == 1) layer.name = QStringLiteral("Engrave");

				else layer.name = QStringLiteral("Engrave (Line)");

				after.layers.push_back(std::move(layer));

				groupIdToAfterIndex[gid] = nextIdx;

				nextIdx += 1;

			}

		}

		if (after.layers.isEmpty()) {

			return;

		}



		for (auto &s : after.shapes) {

			const int oldLayerIndex = qBound(0, s.layerIndex, before.layers.size() - 1);

			const int gid = groupIdForLayer(before.layers[oldLayerIndex]);

			const int newLayerIndex = (gid >= 0 && gid < 3 && groupIdToAfterIndex[gid] >= 0) ? groupIdToAfterIndex[gid] : 0;

			s.layerIndex = newLayerIndex;

			if (s.type != laserapp::SvgShapeType::Image) {

				s.style.stroke = after.layers[newLayerIndex].color;

			}

		}



		const int oldActive = qBound(0, activeLayerIndex_, before.layers.size() - 1);

		const int activeGroup = groupIdForLayer(before.layers[oldActive]);

		activeLayerIndex_ = (activeGroup >= 0 && activeGroup < 3 && groupIdToAfterIndex[activeGroup] >= 0) ? groupIdToAfterIndex[activeGroup] : 0;

		activeLayerIndex_ = qBound(0, activeLayerIndex_, after.layers.size() - 1);



		undoStack_.push(new ReplaceDocumentCommand(this, "Collapse Layers", before, after));

	}

void MainWindow::deleteActiveLayer() {

		if (!structuredDoc_.has_value() || structuredDoc_->layers.isEmpty()) {

			return;

		}

		if (structuredDoc_->layers.size() <= 1) {

			statusBar()->showMessage("Can't delete the last layer.", 2000);

			return;

		}

		const int del = qBound(0, activeLayerIndex_, structuredDoc_->layers.size() - 1);

		const auto before = *structuredDoc_;



		int shapesInLayer = 0;

		for (const auto &s : before.shapes) {

			if (s.layerIndex == del) {

				shapesInLayer += 1;

			}

		}



		enum class LayerDeleteShapeAction {

			KeepByMoving,

			DeleteShapes,

			Cancel,

		};

		LayerDeleteShapeAction shapeAction = LayerDeleteShapeAction::KeepByMoving;

		int targetOldLayerIndex = -1;



		if (shapesInLayer > 0) {

			const auto &layer = before.layers[del];

			const QString layerName = layer.name.trimmed().isEmpty() ? QString("Layer %1").arg(del + 1) : layer.name;

			QMessageBox msg(this);

			msg.setIcon(QMessageBox::Question);

			msg.setWindowTitle("Delete Layer");

			msg.setText(QString("The layer '%1' contains %2 shape%3.")

							 .arg(layerName)

							 .arg(shapesInLayer)

							 .arg(shapesInLayer == 1 ? "" : "s"));

			msg.setInformativeText("Do you want to delete those shapes, or move them to another layer?");

			auto *deleteBtn = msg.addButton("Delete Shapes", QMessageBox::DestructiveRole);

			auto *moveBtn = msg.addButton("Move To...", QMessageBox::AcceptRole);

			msg.addButton(QMessageBox::Cancel);

			msg.setDefaultButton(moveBtn);

			msg.exec();

			if (msg.clickedButton() == deleteBtn) {

				shapeAction = LayerDeleteShapeAction::DeleteShapes;

			} else if (msg.clickedButton() == moveBtn) {

				shapeAction = LayerDeleteShapeAction::KeepByMoving;

			} else {

				shapeAction = LayerDeleteShapeAction::Cancel;

			}

			if (shapeAction == LayerDeleteShapeAction::Cancel) {

				return;

			}

			if (shapeAction == LayerDeleteShapeAction::KeepByMoving) {

				QStringList items;

				QVector<int> oldIndices;

				items.reserve(before.layers.size() - 1);

				oldIndices.reserve(before.layers.size() - 1);

				for (int i = 0; i < before.layers.size(); ++i) {

					if (i == del) continue;

					const auto &l = before.layers[i];

					const QString name = l.name.trimmed().isEmpty() ? QString("Layer %1").arg(i + 1) : l.name;

					items.push_back(name);

					oldIndices.push_back(i);

				}

				int defaultItem = 0;

				// Prefer the next layer if possible, otherwise previous.

				for (int k = 0; k < oldIndices.size(); ++k) {

					if (oldIndices[k] == qMin(del + 1, before.layers.size() - 1)) {

						defaultItem = k;

						break;

					}

					if (oldIndices[k] == qMax(0, del - 1)) {

						defaultItem = k;

					}

				}

				bool ok = false;

				const QString chosen = QInputDialog::getItem(this, "Move Shapes", "Move shapes to layer:", items, defaultItem, false, &ok);

				if (!ok) {

					return;

				}

				const int chosenIdx = items.indexOf(chosen);

				if (chosenIdx < 0 || chosenIdx >= oldIndices.size()) {

					return;

				}

				targetOldLayerIndex = oldIndices[chosenIdx];

			}

		}



		auto after = before;

		after.layers.removeAt(del);

		const int newLayerCount = after.layers.size();

		if (newLayerCount <= 0) {

			return;

		}



		int targetAfterLayerIndex = qMin(del, newLayerCount - 1);

		if (shapesInLayer > 0 && shapeAction == LayerDeleteShapeAction::KeepByMoving) {

			if (targetOldLayerIndex < 0 || targetOldLayerIndex == del) {

				return;

			}

			targetAfterLayerIndex = (targetOldLayerIndex > del) ? (targetOldLayerIndex - 1) : targetOldLayerIndex;

			targetAfterLayerIndex = qBound(0, targetAfterLayerIndex, newLayerCount - 1);

		}



		after.shapes.clear();

		after.shapes.reserve(before.shapes.size());

		for (auto s : before.shapes) {

			int newIdx = s.layerIndex;

			if (newIdx == del) {

				if (shapesInLayer > 0 && shapeAction == LayerDeleteShapeAction::DeleteShapes) {

					continue;

				}

				newIdx = targetAfterLayerIndex;

			} else if (newIdx > del) {

				newIdx -= 1;

			}

			newIdx = qBound(0, newIdx, newLayerCount - 1);

			s.layerIndex = newIdx;

			if (s.type != laserapp::SvgShapeType::Image) {

				s.style.stroke = after.layers[newIdx].color;

			}

			after.shapes.push_back(std::move(s));

		}



		if (activeLayerIndex_ == del) {

			if (shapesInLayer > 0 && shapeAction == LayerDeleteShapeAction::KeepByMoving) {

				activeLayerIndex_ = targetAfterLayerIndex;

			} else {

				activeLayerIndex_ = qMin(del, newLayerCount - 1);

			}

		} else if (activeLayerIndex_ > del) {

			activeLayerIndex_ -= 1;

		}

		activeLayerIndex_ = qBound(0, activeLayerIndex_, newLayerCount - 1);



		undoStack_.push(new ReplaceDocumentCommand(this, "Delete Layer", before, after));

	}

// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

// Tool Compartment System Implementation
// Context-sensitive left toolbar that transforms based on selection
// Add this code to MainWindow class in main.cpp

// =============================================================================
// MEMBER VARIABLES (add after line 6859 in main.cpp, after cameraStatusChip_)
// =============================================================================

/*
	// Tool compartment system - context-sensitive left toolbar
	QWidget *leftToolCompartmentContainer_ = nullptr;
	QStackedWidget *leftToolCompartmentStack_ = nullptr;
	QWidget *defaultCompartment_ = nullptr;
	QWidget *rasterCompartment_ = nullptr;
	QWidget *aiCompartment_ = nullptr;
	QWidget *selectionCompartment_ = nullptr;
	QPropertyAnimation *compartmentSlideAnim_ = nullptr;
	int currentCompartmentIndex_ = 0;
	enum ToolCompartment { Default = 0, Raster = 1, AI = 2, Selection = 3 };
	QDoubleSpinBox *selectionCompartmentWidthSpin_ = nullptr;
	QDoubleSpinBox *selectionCompartmentHeightSpin_ = nullptr;
	QCheckBox *selectionCompartmentLockAspect_ = nullptr;
*/

// =============================================================================
// MEMBER FUNCTIONS (add these to MainWindow class private section)
// =============================================================================

void createToolCompartments() {
	// Container for the entire compartment system
	leftToolCompartmentContainer_ = new QWidget(this);
	leftToolCompartmentContainer_->setFixedWidth(64);
	leftToolCompartmentContainer_->setStyleSheet(
		"QWidget { background: rgba(16, 20, 28, 0.95); border-right: 1px solid rgba(64, 180, 255, 0.15); }");
	
	auto *containerLayout = new QVBoxLayout(leftToolCompartmentContainer_);
	containerLayout->setContentsMargins(0, 0, 0, 0);
	containerLayout->setSpacing(0);
	
	// Stacked widget holds all compartments
	leftToolCompartmentStack_ = new QStackedWidget(leftToolCompartmentContainer_);
	leftToolCompartmentStack_->setStyleSheet("QStackedWidget { background: transparent; }");
	containerLayout->addWidget(leftToolCompartmentStack_);
	
	// Create all compartments
	createDefaultCompartment();
	createRasterCompartment();
	createAICompartment();
	createSelectionCompartment();
	
	// Add to main window left area
	addToolBar(Qt::LeftToolBarArea, new QToolBar(this)); // Spacer
	auto *containerAction = new QWidgetAction(this);
	containerAction->setDefaultWidget(leftToolCompartmentContainer_);
	
	// Setup slide animation
	compartmentSlideAnim_ = new QPropertyAnimation(leftToolCompartmentStack_, "currentIndex", this);
	compartmentSlideAnim_->setDuration(250);
	compartmentSlideAnim_->setEasingCurve(Q EasingCurve::OutCubic);
	
	currentCompartmentIndex_ = Default;
}

void createDefaultCompartment() {
	defaultCompartment_ = new QWidget();
	defaultCompartment_->setStyleSheet("QWidget { background: transparent; }");
	
	auto *layout = new QVBoxLayout(defaultCompartment_);
	layout->setContentsMargins(6, 8, 6, 8);
	layout->setSpacing(8);
	
	auto addToolBtn = [&](const QString &iconName, const QString &tooltip, QAction *action) {
		auto *btn = new QToolButton(defaultCompartment_);
		btn->setIcon(toolIconFor(iconName, palette()));
		btn->setToolTip(tooltip);
		btn->setIconSize(QSize(24, 24));
		btn->setFixedSize(48, 48);
		btn->setCheckable(true);
		btn->setStyleSheet(
			"QToolButton { background: transparent; border: none; border-radius: 8px; }"
			"QToolButton:hover { background: rgba(255, 255, 255, 0.08); }"
			"QToolButton:checked { background: qlineargradient(x1:0, y1:0, x2:0, y2:1, "
			"stop:0 rgba(64, 180, 255, 0.25), stop:1 rgba(40, 140, 235, 0.15)); "
			"border: 1px solid rgba(64, 180, 255, 0.5); }");
		if (action) {
			btn->setDefaultAction(action);
		}
		layout->addWidget(btn, 0, Qt::AlignHCenter);
		return btn;
	};
	
	// Selection & editing
	addToolBtn("select", "Select (V)", toolSelectAction_);
	addToolBtn("nodes", "Edit Nodes (A)", toolEditNodesAction_);
	
	layout->addSpacing(4);
	
	// Shapes
	addToolBtn("rect", "Rectangle (R)", toolRectAction_);
	addToolBtn("circle", "Ellipse (E)", toolCircleAction_);
	addToolBtn("line", "Line (L)", toolLineAction_);
	
	layout->addSpacing(4);
	
	// Drawing
	addToolBtn("pencil", "Pencil (P)", toolPencilAction_);
	addToolBtn("pen", "Pen (B)", toolBezierPenAction_);
	addToolBtn("text", "Text (T)", toolTextAction_);
	
	layout->addSpacing(4);
	
	// Tools
	addToolBtn("measure", "Measure (M)", toolMeasureAction_);
	addToolBtn("import", "Import Image", importImageIntoLayerAction_);
	
	layout->addStretch();
	
	leftToolCompartmentStack_->addWidget(defaultCompartment_);
}

void createRasterCompartment() {
	rasterCompartment_ = new QWidget();
	rasterCompartment_->setStyleSheet(
		"QWidget { background: transparent; }"
		"QLabel { color: rgba(180, 200, 255, 0.9); font-size: 9px; font-weight: 600; }"
		"QComboBox, QSpinBox { background: rgba(30, 35, 45, 0.8); color: #e6edf3; "
		"border: 1px solid rgba(64, 180, 255, 0.3); border-radius: 4px; padding: 4px; font-size: 11px; }"
		"QPushButton { background: qlineargradient(x1:0, y1:0, x2:0, y2:1, "
		"stop:0 rgba(64, 180, 255, 0.35), stop:1 rgba(40, 140, 235, 0.25)); "
		"color: #fff; border: 1px solid rgba(64, 180, 255, 0.6); border-radius: 6px; "
		"padding: 6px 12px; font-weight: 600; }"
		"QPushButton:hover { background: qlineargradient(x1:0, y1:0, x2:0, y2:1, "
		"stop:0 rgba(84, 200, 255, 0.45), stop:1 rgba(60, 160, 255, 0.35)); }");
	
	auto *layout = new QVBoxLayout(rasterCompartment_);
	layout->setContentsMargins(8, 12, 8, 12);
	layout->setSpacing(10);
	
	// Icon/title
	auto *iconLabel = new QLabel(rasterCompartment_);
	iconLabel->setPixmap(toolIconFor("raster", palette()).pixmap(32, 32));
	iconLabel->setAlignment(Qt::AlignCenter);
	layout->addWidget(iconLabel);
	
	auto *titleLabel = new QLabel("RASTER", rasterCompartment_);
	titleLabel->setAlignment(Qt::AlignCenter);
	titleLabel->setStyleSheet("font-size: 10px; font-weight: 700; color: rgba(100, 180, 255, 1); letter-spacing: 1px;");
	layout->addWidget(titleLabel);
	
	layout->addSpacing(8);
	
	// Quick controls
	auto addControl = [&](const QString &label, QWidget *control) {
		auto *lbl = new QLabel(label, rasterCompartment_);
		lbl->setStyleSheet("font-size: 9px; color: rgba(180, 200, 220, 0.8);");
		layout->addWidget(lbl);
		layout->addWidget(control);
	};
	
	// Mode
	auto *modeCombo = new QComboBox(rasterCompartment_);
	modeCombo->addItem("Threshold", 0);
	modeCombo->addItem("Grayscale", 1);
	modeCombo->addItem("Dither", 5);
	modeCombo->setFixedHeight(28);
	addControl("MODE", modeCombo);
	
	// DPI presets
	auto *dpiCombo = new QComboBox(rasterCompartment_);
	dpiCombo->addItem("127 DPI", 127);
	dpiCombo->addItem("254 DPI", 254);
	dpiCombo->addItem("318 DPI", 318);
	dpiCombo->addItem("508 DPI", 508);
	dpiCombo->setFixedHeight(28);
	dpiCombo->setCurrentIndex(1);
	addControl("DPI", dpiCombo);
	
	// Power levels
	auto *levelsSpinрассед = new QSpinBox(rasterCompartment_);
	levelsSpinрассед->setRange(2, 256);
	levelsSpinрассед->setValue(16);
	levelsSpinрассед->setFixedHeight(28);
	addControl("LEVELS", levelsSpinрассед);
	
	layout->addSpacing(8);
	
	// Action buttons
	auto *traceBtn = new QPushButton("Trace Bitmap", rasterCompartment_);
	traceBtn->setFixedHeight(32);
	traceBtn->setIcon(toolIconFor("trace", palette()));
	layout->addWidget(traceBtn);
	connect(traceBtn, &QPushButton::clicked, this, [this] {
		if (toolTraceAction_) toolTraceAction_->trigger();
	});
	
	auto *cropBtn = new QPushButton("Crop Image", rasterCompartment_);
	cropBtn->setFixedHeight(32);
	cropBtn->setIcon(toolIconFor("crop", palette()));
	layout->addWidget(cropBtn);
	connect(cropBtn, &QPushButton::clicked, this, [this] {
		if (toolCropAction_) toolCropAction_->trigger();
	});
	
	layout->addStretch();
	
	// Back button
	auto *backBtn = new QPushButton("← Tools", rasterCompartment_);
	backBtn->setStyleSheet(
		"QPushButton { background: rgba(40, 45, 55, 0.6); border: 1px solid rgba(100, 110, 130, 0.4); }");
	backBtn->setFixedHeight(28);
	layout->addWidget(backBtn);
	connect(backBtn, &QPushButton::clicked, this, [this] {
		switchToCompartment(Default);
	});
	
	leftToolCompartmentStack_->addWidget(rasterCompartment_);
}

void createAICompartment() {
	aiCompartment_ = new QWidget();
	aiCompartment_->setStyleSheet(
		"QWidget { background: transparent; }"
		"QLabel { color: rgba(255, 180, 200, 0.9); font-size: 9px; font-weight: 600; }"
		"QPushButton { background: qlineargradient(x1:0, y1:0, x2:0, y2:1, "
		"stop:0 rgba(200, 100, 255, 0.35), stop:1 rgba(160, 80, 235, 0.25)); "
		"color: #fff; border: 1px solid rgba(200, 100, 255, 0.6); border-radius: 6px; "
		"padding: 6px 12px; font-weight: 600; }"
		"QPushButton:hover { background: qlineargradient(x1:0, y1:0, x2:0, y2:1, "
		"stop:0 rgba(220, 120, 255, 0.45), stop:1 rgba(180, 100, 255, 0.35)); }");
	
	auto *layout = new QVBoxLayout(aiCompartment_);
	layout->setContentsMargins(8, 12, 8, 12);
	layout->setSpacing(10);
	
	// Icon/title
	auto *iconLabel = new QLabel(aiCompartment_);
	iconLabel->setText("🤖");
	iconLabel->setStyleSheet("font-size: 32px;");
	iconLabel->setAlignment(Qt::AlignCenter);
	layout->addWidget(iconLabel);
	
	auto *titleLabel = new QLabel("AI TOOLS", aiCompartment_);
	titleLabel->setAlignment(Qt::AlignCenter);
	titleLabel->setStyleSheet("font-size: 10px; font-weight: 700; color: rgba(200, 120, 255, 1); letter-spacing: 1px;");
	layout->addWidget(titleLabel);
	
	layout->addSpacing(12);
	
	// AI action buttons
	auto *rmBgBtn = new QPushButton("Remove\nBackground", aiCompartment_);
	rmBgBtn->setFixedHeight(48);
	rmBgBtn->setIcon(toolIconFor("ai", palette()));
	layout->addWidget(rmBgBtn);
	connect(rmBgBtn, &QPushButton::clicked, this, [this] {
		if (aiRemoveBackgroundAction_) aiRemoveBackgroundAction_->trigger();
	});
	
	auto *upscaleBtn = new QPushButton("Upscale 2×", aiCompartment_);
	upscaleBtn->setFixedHeight(48);
	layout->addWidget(upscaleBtn);
	connect(upscaleBtn, &QPushButton::clicked, this, [this] {
		if (aiUpscaleImage2xAction_) aiUpscaleImage2xAction_->trigger();
	});
	
	auto *enhanceBtn = new QPushButton("Auto Enhance", aiCompartment_);
	enhanceBtn->setFixedHeight(48);
	layout->addWidget(enhanceBtn);
	
	layout->addStretch();
	
	// Back button
	auto *backBtn = new QPushButton("← Tools", aiCompartment_);
	backBtn->setStyleSheet(
		"QPushButton { background: rgba(40, 45, 55, 0.6); border: 1px solid rgba(100, 110, 130, 0.4); }");
	backBtn->setFixedHeight(28);
	layout->addWidget(backBtn);
	connect(backBtn, &QPushButton::clicked, this, [this] {
		switchToCompartment(Default);
	});
	
	leftToolCompartmentStack_->addWidget(aiCompartment_);
}

void createSelectionCompartment() {
	selectionCompartment_ = new QWidget();
	selectionCompartment_->setStyleSheet(
		"QWidget { background: transparent; }"
		"QLabel { color: rgba(180, 220, 200, 0.9); font-size: 9px; font-weight: 600; }"
		"QDoubleSpinBox { background: rgba(30, 35, 45, 0.8); color: #e6edf3; "
		"border: 1px solid rgba(100, 200, 150, 0.3); border-radius: 4px; padding: 4px; font-size: 11px; }"
		"QCheckBox { color: rgba(180, 220, 200, 0.9); font-size: 10px; }");
	
	auto *layout = new QVBoxLayout(selectionCompartment_);
	layout->setContentsMargins(8, 12, 8, 12);
	layout->setSpacing(10);
	
	// Icon/title
	auto *iconLabel = new QLabel(selectionCompartment_);
	iconLabel->setPixmap(toolIconFor("select", palette()).pixmap(32, 32));
	iconLabel->setAlignment(Qt::AlignCenter);
	layout->addWidget(iconLabel);
	
	auto *titleLabel = new QLabel("DIMENSIONS", selectionCompartment_);
	titleLabel->setAlignment(Qt::AlignCenter);
	titleLabel->setStyleSheet("font-size: 10px; font-weight: 700; color: rgba(120, 220, 180, 1); letter-spacing: 1px;");
	layout->addWidget(titleLabel);
	
	layout->addSpacing(8);
	
	// Width
	auto *wLabel = new QLabel("WIDTH", selectionCompartment_);
	wLabel->setStyleSheet("font-size: 9px; color: rgba(180, 200, 220, 0.8);");
	layout->addWidget(wLabel);
	
	selectionCompartmentWidthSpin_ = new QDoubleSpinBox(selectionCompartment_);
	selectionCompartmentWidthSpin_->setRange(0.01, 10000);
	selectionCompartmentWidthSpin_->setDecimals(2);
	selectionCompartmentWidthSpin_->setSuffix(" mm");
	selectionCompartmentWidthSpin_->setFixedHeight(28);
	layout->addWidget(selectionCompartmentWidthSpin_);
	
	// Height
	auto *hLabel = new QLabel("HEIGHT", selectionCompartment_);
	hLabel->setStyleSheet("font-size: 9px; color: rgba(180, 200, 220, 0.8);");
	layout->addWidget(hLabel);
	
	selectionCompartmentHeightSpin_ = new QDoubleSpinBox(selectionCompartment_);
	selectionCompartmentHeightSpin_->setRange(0.01, 10000);
	selectionCompartmentHeightSpin_->setDecimals(2);
	selectionCompartmentHeightSpin_->setSuffix(" mm");
	selectionCompartmentHeightSpin_->setFixedHeight(28);
	layout->addWidget(selectionCompartmentHeightSpin_);
	
	// Lock aspect ratio
	selectionCompartmentLockAspect_ = new QCheckBox("🔒 Lock Aspect", selectionCompartment_);
	selectionCompartmentLockAspect_->setChecked(true);
	layout->addWidget(selectionCompartmentLockAspect_);
	
	layout->addStretch();
	
	// Back button
	auto *backBtn = new QPushButton("← Tools", selectionCompartment_);
	backBtn->setStyleSheet(
		"QPushButton { background: rgba(40, 45, 55, 0.6); border: 1px solid rgba(100, 110, 130, 0.4); "
		"color: #ccc; border-radius: 4px; padding: 4px; }"
		"QPushButton:hover { background: rgba(50, 55, 65, 0.7); }");
	backBtn->setFixedHeight(28);
	layout->addWidget(backBtn);
	connect(backBtn, &QPushButton::clicked, this, [this] {
		switchToCompartment(Default);
	});
	
	leftToolCompartmentStack_->addWidget(selectionCompartment_);
}

void switchToCompartment(int compartmentIndex) {
	if (compartmentIndex == currentCompartmentIndex_) return;
	if (compartmentIndex < 0 || compartmentIndex >= leftToolCompartmentStack_->count()) return;
	
	currentCompartmentIndex_ = compartmentIndex;
	
	if (compartmentSlideAnim_ && compartmentSlideAnim_->state() == QAbstractAnimation::Running) {
		compartmentSlideAnim_->stop();
	}
	
	leftToolCompartmentStack_->setCurrentIndex(compartmentIndex);
	
	// Optional: animate opacity or slide effect here
}

void updateToolCompartmentForSelection() {
	if (!leftToolCompartmentStack_) return;
	
	const bool hasSelection = preview_ && !preview_->selectedShapeIndices().isEmpty();
	const int imageIdx = selectedImageShapeIndex();
	const bool hasRasterImage = (imageIdx >= 0);
	
	if (hasRasterImage) {
		// Show raster compartment for image selection
		switchToCompartment(Raster);
	} else if (hasSelection) {
		// Show selection dimensions compartment
		switchToCompartment(Selection);
		
		// Update dimension spinboxes
		if (selectionCompartmentWidthSpin_ && selectionCompartmentHeightSpin_) {
			const QVector<int> sel = preview_->selectedShapeIndices();
			QRectF bounds;
			if (selectionBounds(sel, bounds)) {
				const bool wasBlocked1 = selectionCompartmentWidthSpin_->blockSignals(true);
				const bool wasBlocked2 = selectionCompartmentHeightSpin_->blockSignals(true);
				selectionCompartmentWidthSpin_->setValue(bounds.width());
				selectionCompartmentHeightSpin_->setValue(bounds.height());
				selectionCompartmentWidthSpin_->blockSignals(wasBlocked1);
				selectionCompartmentHeightSpin_->blockSignals(wasBlocked2);
			}
		}
	} else {
		// No selection - show default tools
		switchToCompartment(Default);
	}
}

// =============================================================================
// INTEGRATION INSTRUCTIONS
// =============================================================================

/*
1. Add member variables to MainWindow class (around line 6859)
2. Add member functions to MainWindow class (private section)
3. In MainWindow constructor, replace createLeftToolBar() call with:
   createToolCompartments();
4. In the selection changed callback (line 2346), add:
   updateToolCompartmentForSelection();
5. Comment out raster status pill in status bar (around line 51928):
   // rasterToolsStatusLabel_ = makeChip("Raster: Off", ...);
   // setChipActive(rasterToolsStatusLabel_, false);
   // sb->addPermanentWidget(rasterToolsStatusLabel_);
6. Build and test!
*/

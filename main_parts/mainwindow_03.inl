
		textToOutlineAction_ = new QAction("Text to &Outline", this);
		textToOutlineAction_->setEnabled(false);
		connect(textToOutlineAction_, &QAction::triggered, this, [this](bool) {
			textToOutline();
		});

		resizeSelectionAction_ = new QAction("Resize &Selection...", this);
		resizeSelectionAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_R));
		connect(resizeSelectionAction_, &QAction::triggered, this, [this](bool) {
			resizeSelection();
		});

		rotateSelectionAction_ = new QAction("&Rotate Selection...", this);
		rotateSelectionAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_R));
		connect(rotateSelectionAction_, &QAction::triggered, this, [this](bool) {
			rotateSelection();
		});

		rotate90CwAction_ = new QAction("Rotate 90 deg &CW", this);
		rotate90CwAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_BracketRight));
		connect(rotate90CwAction_, &QAction::triggered, this, [this](bool) {
			rotateSelectionByDegrees(90.0, "Rotate 90 CW");
		});

		rotate90CcwAction_ = new QAction("Rotate 90 deg C&CW", this);
		rotate90CcwAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_BracketLeft));
		connect(rotate90CcwAction_, &QAction::triggered, this, [this](bool) {
			rotateSelectionByDegrees(-90.0, "Rotate 90 CCW");
		});

		flipHorizontalAction_ = new QAction("Flip &Horizontal", this);
		flipHorizontalAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_H));
		connect(flipHorizontalAction_, &QAction::triggered, this, [this](bool) {
			flipSelection(true, "Flip Horizontal");
		});

		flipVerticalAction_ = new QAction("Flip &Vertical", this);
		flipVerticalAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_V));
		connect(flipVerticalAction_, &QAction::triggered, this, [this](bool) {
			flipSelection(false, "Flip Vertical");
		});

		alignLeftAction_ = new QAction("Align &Left", this);
		alignLeftAction_->setEnabled(false);
		connect(alignLeftAction_, &QAction::triggered, this, [this](bool) {
			alignSelection(AlignMode::Left, "Align Left");
		});
		alignHCenterAction_ = new QAction("Align &Horizontal Center", this);
		alignHCenterAction_->setEnabled(false);
		connect(alignHCenterAction_, &QAction::triggered, this, [this](bool) {
			alignSelection(AlignMode::HCenter, "Align Horizontal Center");
		});
		alignRightAction_ = new QAction("Align &Right", this);
		alignRightAction_->setEnabled(false);
		connect(alignRightAction_, &QAction::triggered, this, [this](bool) {
			alignSelection(AlignMode::Right, "Align Right");
		});
		alignTopAction_ = new QAction("Align &Top", this);
		alignTopAction_->setEnabled(false);
		connect(alignTopAction_, &QAction::triggered, this, [this](bool) {
			alignSelection(AlignMode::Top, "Align Top");
		});
		alignVCenterAction_ = new QAction("Align &Vertical Center", this);
		alignVCenterAction_->setEnabled(false);
		connect(alignVCenterAction_, &QAction::triggered, this, [this](bool) {
			alignSelection(AlignMode::VCenter, "Align Vertical Center");
		});
		alignBottomAction_ = new QAction("Align &Bottom", this);
		alignBottomAction_->setEnabled(false);
		connect(alignBottomAction_, &QAction::triggered, this, [this](bool) {
			alignSelection(AlignMode::Bottom, "Align Bottom");
		});

		distributeHAction_ = new QAction("Distribute &Horizontally", this);
		distributeHAction_->setEnabled(false);
		connect(distributeHAction_, &QAction::triggered, this, [this](bool) {
			distributeSelection(true, "Distribute Horizontally");
		});
		distributeVAction_ = new QAction("Distribute &Vertically", this);
		distributeVAction_->setEnabled(false);
		connect(distributeVAction_, &QAction::triggered, this, [this](bool) {
			distributeSelection(false, "Distribute Vertically");
		});

		resizeDocumentAction_ = new QAction("Resize &Document...", this);
		connect(resizeDocumentAction_, &QAction::triggered, this, [this](bool) {
			resizeDocument();
		});

		snapAction_ = new QAction("&Snap To Grid", this);
		snapAction_->setIcon(makeSnapGridIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));
		snapAction_->setCheckable(true);
		snapAction_->setChecked(snapEnabled_);
		connect(snapAction_, &QAction::toggled, this, [this](bool checked) {
			snapEnabled_ = checked;
			preview_->setSnapEnabled(snapEnabled_);
			QSettings s("LaserApp", "LaserApp");
			s.setValue("view/snapToGrid", snapEnabled_);
			updateSnapGridStatus();
		});

		snapToObjectsAction_ = new QAction("Snap To &Objects", this);
		snapToObjectsAction_->setCheckable(true);
		snapToObjectsAction_->setChecked(snapToObjectsEnabled_);
		connect(snapToObjectsAction_, &QAction::toggled, this, [this](bool checked) {
			snapToObjectsEnabled_ = checked;
			preview_->setSnapToObjectsEnabled(snapToObjectsEnabled_);
			QSettings s("LaserApp", "LaserApp");
			s.setValue("view/snapToObjects", snapToObjectsEnabled_);
			updateSnapGridStatus();
		});

		snapSettingsAction_ = new QAction("Snap &Settings...", this);
		connect(snapSettingsAction_, &QAction::triggered, this, [this](bool) {
			QDialog dlg(this);
			dlg.setWindowTitle("Snap Settings");
			auto *layout = new QVBoxLayout(&dlg);
			auto *form = new QFormLayout();
			form->setContentsMargins(0, 0, 0, 0);
			form->setSpacing(8);
			layout->addLayout(form);

			auto *dist = new QDoubleSpinBox(&dlg);
			dist->setDecimals(2);
			dist->setSingleStep(0.10);
			dist->setRange(0.0, 100.0);
			dist->setValue(snapDistanceMm_);
			form->addRow("Snap distance (mm)", dist);

			auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
			layout->addWidget(buttons);
			connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
			connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

			if (dlg.exec() != QDialog::Accepted) {
				return;
			}

			snapDistanceMm_ = dist->value();
			preview_->setSnapDistanceMm(snapDistanceMm_);
			QSettings s("LaserApp", "LaserApp");
			s.setValue("view/snapDistanceMm", snapDistanceMm_);
		});

		auto *fileMenu = menuBar()->addMenu("&File");
		fileMenu->addAction(newAction_);
		fileMenu->addAction(openAction_);
		
		auto *importMenu = fileMenu->addMenu("&Import");
		importMenu->addAction(importIntoLayerAction_);
		importMenu->addAction(importImageIntoLayerAction_);
		
		recentFilesMenu_ = fileMenu->addMenu("&Recent Files");
		updateRecentFilesMenu();
		
		fileMenu->addSeparator();
		fileMenu->addAction(saveAction_);
		fileMenu->addAction(saveAsAction_);
		fileMenu->addAction(exportSvgTextOutlinedAction_);
		fileMenu->addSeparator();
		fileMenu->addAction(exportGcodeAction_);
		fileMenu->addAction(processJobAction_);

		auto *editMenu = menuBar()->addMenu("&Edit");
		editMenu->addAction(undoAction_);
		editMenu->addAction(redoAction_);
		editMenu->addSeparator();
		editMenu->addAction(deleteSelectionAction_);
		{
			auto *arrangeMenu = editMenu->addMenu("&Arrange");
			arrangeMenu->addAction(arrangeSelectionEarlierInLayerAction_);
			arrangeMenu->addAction(arrangeSelectionLaterInLayerAction_);
		}
		editMenu->addSeparator();
		editMenu->addAction(textOnPathAction_);
		editMenu->addAction(resizeSelectionAction_);
		editMenu->addAction(rotateSelectionAction_);
		editMenu->addAction(rotate90CwAction_);
		editMenu->addAction(rotate90CcwAction_);
		editMenu->addAction(flipHorizontalAction_);
		editMenu->addAction(flipVerticalAction_);
		{
			auto *alignMenu = editMenu->addMenu("A&lign / Distribute");
			alignMenu->addAction(alignLeftAction_);
			alignMenu->addAction(alignHCenterAction_);
			alignMenu->addAction(alignRightAction_);
			alignMenu->addSeparator();
			alignMenu->addAction(alignTopAction_);
			alignMenu->addAction(alignVCenterAction_);
			alignMenu->addAction(alignBottomAction_);
			alignMenu->addSeparator();
			alignMenu->addAction(distributeHAction_);
			alignMenu->addAction(distributeVAction_);
		}
		editMenu->addAction(resizeDocumentAction_);
		editMenu->addSeparator();
		editMenu->addAction(boolUnionAction_);
		editMenu->addAction(boolSubtractAction_);
		editMenu->addAction(boolIntersectAction_);
		editMenu->addSeparator();
		editMenu->addAction(textToOutlineAction_);
		auto *viewMenu = menuBar()->addMenu("&View");
		viewMenu->addAction(zoomInAction_);
		viewMenu->addAction(zoomOutAction_);
		viewMenu->addAction(zoomResetAction_);
		viewMenu->addAction(zoomFitAction_);
		viewMenu->addSeparator();
		viewMenu->addAction(snapAction_);
		viewMenu->addAction(snapToObjectsAction_);
		viewMenu->addAction(snapSettingsAction_);
		viewMenu->addSeparator();
		toggleToolsBarAction_ = new QAction("Show &Tools Bar", this);
		toggleToolsBarAction_->setCheckable(true);
		toggleToolsBarAction_->setChecked(true);
		viewMenu->addAction(toggleToolsBarAction_);

		toggleLayersDockAction_ = new QAction("Show &Layers Panel", this);
		toggleLayersDockAction_->setCheckable(true);
		toggleLayersDockAction_->setChecked(true);
		viewMenu->addAction(toggleLayersDockAction_);

		toggleOperationsDockAction_ = new QAction("Show Cuts / &Layers Panel", this);
		toggleOperationsDockAction_->setCheckable(true);
		toggleOperationsDockAction_->setChecked(true);
		viewMenu->addAction(toggleOperationsDockAction_);

		togglePropertiesDockAction_ = new QAction("Show &Properties (when selected)", this);
		togglePropertiesDockAction_->setCheckable(true);
		togglePropertiesDockAction_->setChecked(true);
		viewMenu->addAction(togglePropertiesDockAction_);
		connect(togglePropertiesDockAction_, &QAction::toggled, this, [this](bool enabled) {
			showPropertiesPanel_ = enabled;
			const bool has = !lastSelectionIndices_.isEmpty()
				&& lastSelectionBounds_.isValid()
				&& lastSelectionBounds_.width() > 1e-9
				&& lastSelectionBounds_.height() > 1e-9;
			if (transformDock_) {
				transformDock_->setVisible(showPropertiesPanel_ && has);
			}
			if (traceSelectedImageButton_) {
				traceSelectedImageButton_->setVisible(false);
			}
		});
		viewMenu->addSeparator();

		useCairoRendererAction_ = new QAction("Use Cairo Renderer (librsvg)", this);
		useCairoRendererAction_->setCheckable(true);
		{
			QSettings s("LaserApp", "LaserApp");
			useCairoRendererAction_->setChecked(s.value("Renderer/UseCairo", false).toBool());
		}
		connect(useCairoRendererAction_, &QAction::toggled, this, [this](bool checked) {
			QSettings s("LaserApp", "LaserApp");
			s.setValue("Renderer/UseCairo", checked);
			// Rebuild the preview using the new renderer preference
			refreshPreview();
		});
		viewMenu->addAction(useCairoRendererAction_);

		toggleGrblDockAction_ = new QAction("Show &Machine Control", this);
		toggleGrblDockAction_->setCheckable(true);
		toggleGrblDockAction_->setChecked(true);
		viewMenu->addAction(toggleGrblDockAction_);

		auto *toolsMenu = menuBar()->addMenu("&Tools");
		toolsMenu->addAction(traceImageAction_);
		toolsMenu->addAction(offsetSelectionAction_);

		auto *machineMenu = menuBar()->addMenu("&Machine");
		machineMenu->addAction(selectMachineAction_);
		machineMenu->addSeparator();
		machineMenu->addAction(processJobAction_);

		auto *helpMenu = menuBar()->addMenu("&Help");
		auto *shortcutsAction = new QAction("&Keyboard Shortcuts (Ctrl+?)", this);
		connect(shortcutsAction, &QAction::triggered, this, [this]() {
			ShortcutOverlay overlay(this);
			overlay.exec();
		});
		helpMenu->addAction(shortcutsAction);
		helpMenu->addSeparator();
		auto *aboutAction = new QAction("&About LaserApp", this);
		connect(aboutAction, &QAction::triggered, this, [this]() {
			QMessageBox::about(this, "About LaserApp", "LaserApp\n\nA laser workflow editor inspired by LightBurn and xTool Creative Space.");
		});
		helpMenu->addAction(aboutAction);
	}

	int ensureTraceLayer(int baseLayerIndex) {
		if (!structuredDoc_.has_value()) {
			return 0;
		}
		laserapp::SvgDocument doc = *structuredDoc_;
		if (doc.layers.isEmpty()) {
			laserapp::SvgLayer l;
			l.name = "Layer 1";
			l.color = Qt::white;
			l.opType = laserapp::LayerOperationType::Cut;
			l.feedRateMmPerMin = lastGcodeSettings_.feedRateMmPerMin;
			l.powerS = lastGcodeSettings_.powerS;
			l.passes = 1;
			doc.layers.push_back(l);
		}
		if (baseLayerIndex < 0 || baseLayerIndex >= doc.layers.size()) {
			baseLayerIndex = 0;
		}
		const QString baseName = doc.layers[baseLayerIndex].name;
		const QString traceName = baseName.isEmpty() ? QString("Layer %1 (Trace)").arg(baseLayerIndex + 1)
									 : QString("%1 (Trace)").arg(baseName);
		for (int i = 0; i < doc.layers.size(); ++i) {
			if (doc.layers[i].name == traceName) {
				return i;
			}
		}
		laserapp::SvgLayer trace = doc.layers[baseLayerIndex];
		trace.name = traceName;
		trace.opType = laserapp::LayerOperationType::Cut;
		trace.passes = 1;
		doc.layers.push_back(trace);
		// Apply the layer creation as an undoable change.
		const laserapp::SvgDocument before = *structuredDoc_;
		const laserapp::SvgDocument after = doc;
		undoStack_.push(new ReplaceDocumentCommand(this, "Add Trace Layer", before, after));
		return after.layers.size() - 1;
	}

	void traceSelectedImage() {
		if (!structuredDoc_.has_value() || !preview_->isStructuredMode()) {
			statusBar()->showMessage("Trace requires structured edit (simple SVG).", 2500);
			return;
		}
		const QVector<int> selected = preview_->selectedShapeIndices();
		if (selected.size() != 1) {
			statusBar()->showMessage("Select exactly one image to trace.", 2500);
			return;
		}
		const int idx = selected[0];
		if (idx < 0 || idx >= structuredDoc_->shapes.size()) {
			return;
		}
		const laserapp::SvgShape &shape = structuredDoc_->shapes[idx];
		if (shape.type != laserapp::SvgShapeType::Image) {
			statusBar()->showMessage("Selected shape is not an image.", 2500);
			return;
		}

		QDialog dlg(this);
		dlg.setWindowTitle("Trace Image");
		auto *form = new QFormLayout(&dlg);
		form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

		auto *colorModeCombo = new QComboBox(&dlg);
		colorModeCombo->addItem("Single Color", 0);
		colorModeCombo->addItem("Multi-color", 1);
		colorModeCombo->setCurrentIndex(0);
		form->addRow("Color Mode", colorModeCombo);

		auto *methodCombo = new QComboBox(&dlg);
		methodCombo->addItem("Threshold (Manual)", 0);
		methodCombo->addItem("Threshold (Auto)", 1);
		methodCombo->addItem("Edge Detect", 2);
		methodCombo->setCurrentIndex(0);
		form->addRow("Trace Type", methodCombo);

		auto *thrRow = new QWidget(&dlg);
		auto *thrLayout = new QHBoxLayout(thrRow);
		thrLayout->setContentsMargins(0, 0, 0, 0);
		auto *thresholdSlider = new QSlider(Qt::Horizontal, thrRow);
		thresholdSlider->setRange(0, 255);
		thresholdSlider->setValue(128);
		auto *thresholdSpin = new QSpinBox(thrRow);
		thresholdSpin->setRange(0, 255);
		thresholdSpin->setValue(128);
		thrLayout->addWidget(thresholdSlider, 1);
		thrLayout->addWidget(thresholdSpin);
		auto *thresholdLabel = new QLabel("Threshold", &dlg);
		form->addRow(thresholdLabel, thrRow);
		QObject::connect(thresholdSlider, &QSlider::valueChanged, thresholdSpin, &QSpinBox::setValue);
		QObject::connect(thresholdSpin, QOverload<int>::of(&QSpinBox::valueChanged), thresholdSlider, &QSlider::setValue);

		auto *invert = new QCheckBox("Invert", &dlg);
		invert->setChecked(false);
		form->addRow("", invert);

		auto *despeckleSpin = new QSpinBox(&dlg);
		despeckleSpin->setRange(0, 500000);
		despeckleSpin->setValue(25);
		despeckleSpin->setToolTip("Remove small islands. 0 disables. Value is minimum component area in pixels.");
		form->addRow("Despeckle (min px)", despeckleSpin);

		auto *blurSpin = new QSpinBox(&dlg);
		blurSpin->setRange(0, 8);
		blurSpin->setValue(0);
		blurSpin->setToolTip("Blur grayscale image before tracing. Helps reduce noise. 0 disables.");
		form->addRow("Blur (px)", blurSpin);

		auto *edgeThicknessSpin = new QSpinBox(&dlg);
		edgeThicknessSpin->setRange(1, 6);
		edgeThicknessSpin->setValue(1);
		edgeThicknessSpin->setToolTip("Thicken detected edges before tracing.");
		form->addRow("Edge thickness", edgeThicknessSpin);

		auto *mcRow = new QWidget(&dlg);
		auto *mcLayout = new QHBoxLayout(mcRow);
		mcLayout->setContentsMargins(0, 0, 0, 0);
		auto *colorsSpin = new QSpinBox(mcRow);
		colorsSpin->setRange(2, 12);
		colorsSpin->setValue(4);
		auto *ignoreBackground = new QCheckBox("Ignore near-white", mcRow);
		ignoreBackground->setChecked(true);
		ignoreBackground->setToolTip("Skips near-white pixels when choosing colors and tracing.");
		mcLayout->addWidget(colorsSpin);
		mcLayout->addWidget(ignoreBackground);
		mcLayout->addStretch(1);
		form->addRow("Colors", mcRow);

		auto *simpRow = new QWidget(&dlg);
		auto *simpLayout = new QHBoxLayout(simpRow);
		simpLayout->setContentsMargins(0, 0, 0, 0);
		auto *simplifySlider = new QSlider(Qt::Horizontal, simpRow);
		// 0..1000 => 0.000..10.000mm
		simplifySlider->setRange(0, 1000);
		simplifySlider->setValue(25); // 0.25mm
		auto *simplifySpin = new QDoubleSpinBox(simpRow);
		simplifySpin->setRange(0.0, 10.0);
		simplifySpin->setDecimals(3);
		simplifySpin->setSingleStep(0.05);
		simplifySpin->setValue(0.25);
		simplifySpin->setSuffix(" mm");
		simpLayout->addWidget(simplifySlider, 1);
		simpLayout->addWidget(simplifySpin);
		form->addRow("Simplify", simpRow);
		QObject::connect(simplifySlider, &QSlider::valueChanged, &dlg, [simplifySpin](int v) {
			QSignalBlocker b(*simplifySpin);
			simplifySpin->setValue(double(v) / 100.0);
		});
		QObject::connect(simplifySpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, [simplifySlider](double v) {
			QSignalBlocker b(*simplifySlider);
			simplifySlider->setValue(int(std::lround(v * 100.0)));
		});

		auto *outerOnly = new QCheckBox("Outer shapes only", &dlg);
		outerOnly->setChecked(true);
		form->addRow("", outerOnly);

		auto *offsetAfter = new QCheckBox("Offset traced outline", &dlg);
		offsetAfter->setChecked(false);
		form->addRow("", offsetAfter);

		auto *offsetDistRow = new QWidget(&dlg);
		auto *offsetDistLayout = new QHBoxLayout(offsetDistRow);
		offsetDistLayout->setContentsMargins(0, 0, 0, 0);
		auto *offsetDistSlider = new QSlider(Qt::Horizontal, offsetDistRow);
		// -50.0..50.0 mm in 0.1mm steps
		offsetDistSlider->setRange(-500, 500);
		offsetDistSlider->setValue(0);
		auto *offsetDistSpin = new QDoubleSpinBox(offsetDistRow);
		offsetDistSpin->setDecimals(3);
		offsetDistSpin->setRange(-50.0, 50.0);
		offsetDistSpin->setSingleStep(0.1);
		offsetDistSpin->setValue(0.0);
		offsetDistSpin->setSuffix(" mm");
		offsetDistLayout->addWidget(offsetDistSlider, 1);
		offsetDistLayout->addWidget(offsetDistSpin);
		form->addRow("Offset", offsetDistRow);
		QObject::connect(offsetDistSlider, &QSlider::valueChanged, &dlg, [offsetDistSpin](int v) {
			QSignalBlocker b(*offsetDistSpin);
			offsetDistSpin->setValue(double(v) / 10.0);
		});
		QObject::connect(offsetDistSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, [offsetDistSlider](double v) {
			QSignalBlocker b(*offsetDistSlider);
			offsetDistSlider->setValue(int(std::lround(v * 10.0)));
		});

		auto *cornerStyleCombo = new QComboBox(&dlg);
		cornerStyleCombo->addItems({"Miter", "Bevel", "Round"});
		form->addRow("Corners", cornerStyleCombo);

		// Load last-used settings.
		{
			QSettings s("LaserApp", "LaserApp");
			const int colorMode = s.value("trace/colorMode", 0).toInt();
			const int methodIdx = s.value("trace/method", 0).toInt();
			const int thr = s.value("trace/threshold", 128).toInt();
			const bool inv = s.value("trace/invert", false).toBool();
			const int despeckleMinPx = s.value("trace/despeckleMinPx", 25).toInt();
			const int blurRadiusPx = s.value("trace/blurRadiusPx", 0).toInt();
			const int edgeThicknessPx = s.value("trace/edgeThicknessPx", 1).toInt();
			const int numColors = s.value("trace/colors", 4).toInt();
			const bool ignoreBg = s.value("trace/ignoreBackground", true).toBool();
			const double simpMm = s.value("trace/simplifyMm", 0.25).toDouble();
			const bool outer = s.value("trace/outerOnly", true).toBool();
			const bool offAfter = s.value("trace/offsetAfter", false).toBool();
			const double offMm = s.value("trace/offsetMm", 0.0).toDouble();
			const int cornerIdx = s.value("trace/cornerStyle", 0).toInt();

			colorModeCombo->setCurrentIndex(qBound(0, colorMode, 1));
			methodCombo->setCurrentIndex(qBound(0, methodIdx, 2));
			thresholdSpin->setValue(qBound(0, thr, 255));
			invert->setChecked(inv);
			despeckleSpin->setValue(qMax(0, despeckleMinPx));
			blurSpin->setValue(qBound(0, blurRadiusPx, 8));
			edgeThicknessSpin->setValue(qBound(1, edgeThicknessPx, 6));
			colorsSpin->setValue(qBound(2, numColors, 12));
			ignoreBackground->setChecked(ignoreBg);
			simplifySpin->setValue(qBound(0.0, simpMm, 10.0));
			outerOnly->setChecked(outer);
			offsetAfter->setChecked(offAfter);
			offsetDistSpin->setValue(qBound(-50.0, offMm, 50.0));
			cornerStyleCombo->setCurrentIndex(qBound(0, cornerIdx, 2));
		}

		auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
		form->addRow(buttons);
		QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
		QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

		QImage src = loadImageFromHref(shape.href);
		if (src.isNull()) {
			QMessageBox::warning(this, "Trace Image", "Failed to load image for tracing.");
			preview_->clearExternalPreview();
			return;
		}
		// Avoid pathological tracing times on large rasters.
		constexpr int kMaxTraceDim = 800;
		if (src.width() > kMaxTraceDim || src.height() > kMaxTraceDim) {
			src = src.scaled(kMaxTraceDim, kMaxTraceDim, Qt::KeepAspectRatio, Qt::FastTransformation);
		}
		const QImage img = src.convertToFormat(QImage::Format_ARGB32);
		if (img.isNull() || img.width() <= 1 || img.height() <= 1) {
			QMessageBox::warning(this, "Trace Image", "Image is empty or too small to trace.");
			return;
		}

		const QRectF r = shape.rect.normalized();
		if (r.width() <= 0.0 || r.height() <= 0.0) {
			QMessageBox::warning(this, "Trace Image", "Image has non-positive SVG width/height.");
			return;
		}

		const int w = img.width();
		const int h = img.height();
		QVector<quint8> gray;
		QVector<quint8> alpha;
		gray.resize(w * h);
		alpha.resize(w * h);
		for (int y = 0; y < h; ++y) {
			for (int x = 0; x < w; ++x) {
				const int i = y * w + x;
				const QRgb px = img.pixel(x, y);
				alpha[i] = quint8(qAlpha(px));
				gray[i] = quint8(qGray(px));
			}
		}
		QVector<quint8> inside;
		inside.resize(w * h);
		// Live preview plumbing. This vector always represents the *output* paths.
		QVector<QPainterPath> previewPaths;
		QVector<QColor> previewPathColors;
		auto recomputeTracePreview = [&]() {
			previewPaths.clear();
			previewPathColors.clear();
			const int methodIdx = methodCombo->currentIndex();
			int thr = thresholdSpin->value();
			const bool inv = invert->isChecked();
			const int despeckleMinPx = despeckleSpin->value();
			const int blurRadiusPx = blurSpin->value();
			const int edgeThicknessPx = edgeThicknessSpin->value();
			const double simpMm = simplifySpin->value();
			const bool outerOnlyEnabled = outerOnly->isChecked();
			const bool offsetEnabled = offsetAfter->isChecked();
			const double offsetMm = offsetDistSpin->value();
			const bool multiColor = (colorModeCombo->currentIndex() == 1);
			const int numColors = colorsSpin->value();
			const bool ignoreBg = ignoreBackground->isChecked();
			CornerStyle cornerStyle = CornerStyle::Miter;
			switch (cornerStyleCombo->currentIndex()) {
				case 1: cornerStyle = CornerStyle::Bevel; break;
				case 2: cornerStyle = CornerStyle::Round; break;
				default: cornerStyle = CornerStyle::Miter; break;
			}

			auto despeckleMask = [&](QVector<quint8> &mask, int minAreaPx) {
				if (minAreaPx <= 0) return;
				QVector<qint32> comp;
				comp.resize(w * h);
				std::fill(comp.begin(), comp.end(), -1);
				QVector<int> q;
				q.reserve(4096);
				int nextId = 0;
				QVector<int> area;
				for (int y = 0; y < h; ++y) {
					for (int x = 0; x < w; ++x) {
						const int start = y * w + x;
						if (!mask[start] || comp[start] != -1) continue;
						q.clear();
						q.push_back(start);
						comp[start] = nextId;
						int a = 0;
						for (int qi = 0; qi < q.size(); ++qi) {
							const int p = q[qi];
							++a;
							const int px = p % w;
							const int py = p / w;
							for (int dy = -1; dy <= 1; ++dy) {
								for (int dx = -1; dx <= 1; ++dx) {
									if (dx == 0 && dy == 0) continue;
									const int nx = px + dx;
									const int ny = py + dy;
									if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue;
									const int ni = ny * w + nx;
									if (!mask[ni] || comp[ni] != -1) continue;
									comp[ni] = nextId;
									q.push_back(ni);
								}
							}
						}
						area.push_back(a);
						++nextId;
					}
				}
				if (area.isEmpty()) return;
				for (int i = 0; i < w * h; ++i) {
					const int cid = comp[i];
					if (cid < 0) continue;
					if (area[cid] < minAreaPx) mask[i] = 0;
				}
			};

			auto applyBoxBlur = [&](QVector<quint8> &outGray, int radius) {
				outGray.resize(w * h);
				if (radius <= 0) {
					outGray = gray;
					return;
				}
				for (int y = 0; y < h; ++y) {
					for (int x = 0; x < w; ++x) {
						int sum = 0;
						int count = 0;
						for (int dy = -radius; dy <= radius; ++dy) {
							const int yy = y + dy;
							if (yy < 0 || yy >= h) continue;
							for (int dx = -radius; dx <= radius; ++dx) {
								const int xx = x + dx;
								if (xx < 0 || xx >= w) continue;
								const int i = yy * w + xx;
								sum += int(gray[i]);
								++count;
							}
						}
						outGray[y * w + x] = quint8(count > 0 ? (sum / count) : 0);
					}
				}
			};

			QVector<quint8> grayWork;
			if (blurRadiusPx > 0) {
				applyBoxBlur(grayWork, blurRadiusPx);
			}
			const QVector<quint8> &graySrc = (blurRadiusPx > 0) ? grayWork : gray;
			auto grayAt = [&](int i) -> int {
				return int(graySrc[i]);
			};

			auto computeOtsuThreshold = [&]() -> int {
				QVector<int> hist(256, 0);
				int total = 0;
				for (int i = 0; i < w * h; ++i) {
					if (alpha[i] <= 8) continue;
					++hist[grayAt(i)];
					++total;
				}
				if (total <= 0) return thr;
				double sum = 0.0;
				for (int i = 0; i < 256; ++i) sum += double(i) * double(hist[i]);
				double sumB = 0.0;
				int wB = 0;
				int wF = 0;
				double varMax = -1.0;
				int threshold = thr;
				for (int i = 0; i < 256; ++i) {
					wB += hist[i];
					if (wB == 0) continue;
					wF = total - wB;
					if (wF == 0) break;
					sumB += double(i) * double(hist[i]);
					const double mB = sumB / double(wB);
					const double mF = (sum - sumB) / double(wF);
					const double varBetween = double(wB) * double(wF) * (mB - mF) * (mB - mF);
					if (varBetween > varMax) {
						varMax = varBetween;
						threshold = i;
					}
				}
				return threshold;
			};

			auto dilateMask = [&](QVector<quint8> &mask, int radius) {
				if (radius <= 1) return;
				QVector<quint8> tmp;
				for (int pass = 1; pass < radius; ++pass) {
					tmp = mask;
					for (int y = 0; y < h; ++y) {
						for (int x = 0; x < w; ++x) {
							const int i = y * w + x;
							if (tmp[i]) continue;
							bool hit = false;
							for (int dy = -1; dy <= 1 && !hit; ++dy) {
								const int yy = y + dy;
								if (yy < 0 || yy >= h) continue;
								for (int dx = -1; dx <= 1; ++dx) {
									const int xx = x + dx;
									if (xx < 0 || xx >= w) continue;
									if (tmp[yy * w + xx]) { hit = true; break; }
								}
							}
							if (hit) mask[i] = 1;
						}
					}
				}
			};

			if (!multiColor && methodIdx == 1) {
				const int autoThr = computeOtsuThreshold();
				thr = autoThr;
				QSignalBlocker b1(*thresholdSpin);
				QSignalBlocker b2(*thresholdSlider);
				thresholdSpin->setValue(autoThr);
				thresholdSlider->setValue(autoThr);
			}

			auto traceMaskToPaths = [&](QVector<quint8> mask, const QColor &pathColor) {
				despeckleMask(mask, despeckleMinPx);
				auto inAt = [&](int x, int y) -> bool {
					if (x < 0 || y < 0 || x >= w || y >= h) {
						return false;
					}
					return mask[y * w + x] != 0;
				};

				struct Seg { quint64 a; quint64 b; };
				QVector<Seg> segments;
				segments.reserve((w - 1) * (h - 1));
				auto keyOf = [](int x2, int y2) -> quint64 {
					return (quint64(quint32(x2)) << 32) | quint32(y2);
				};
				auto addSeg = [&](int ax2, int ay2, int bx2, int by2) {
					Seg s{keyOf(ax2, ay2), keyOf(bx2, by2)};
					segments.push_back(s);
				};

				for (int y = 0; y < h - 1; ++y) {
					for (int x = 0; x < w - 1; ++x) {
						const bool a = inAt(x, y);
						const bool b = inAt(x + 1, y);
						const bool c = inAt(x + 1, y + 1);
						const bool d = inAt(x, y + 1);
						const int idx4 = (a ? 1 : 0) | (b ? 2 : 0) | (c ? 4 : 0) | (d ? 8 : 0);
						if (idx4 == 0 || idx4 == 15) {
							continue;
						}
						const int x2 = x * 2;
						const int y2 = y * 2;
						const int topx = x2 + 1;
						const int topy = y2;
						const int rightx = x2 + 2;
						const int righty = y2 + 1;
						const int botx = x2 + 1;
						const int boty = y2 + 2;
						const int leftx = x2;
						const int lefty = y2 + 1;
						switch (idx4) {
							case 1:  addSeg(leftx, lefty, topx, topy); break;
							case 2:  addSeg(topx, topy, rightx, righty); break;
							case 3:  addSeg(leftx, lefty, rightx, righty); break;
							case 4:  addSeg(rightx, righty, botx, boty); break;
							case 5:
								if (((x + y) & 1) == 0) {
									addSeg(leftx, lefty, topx, topy);
									addSeg(rightx, righty, botx, boty);
								} else {
									addSeg(topx, topy, rightx, righty);
									addSeg(leftx, lefty, botx, boty);
								}
								break;
							case 6:  addSeg(topx, topy, botx, boty); break;
							case 7:  addSeg(leftx, lefty, botx, boty); break;
							case 8:  addSeg(leftx, lefty, botx, boty); break;
							case 9:  addSeg(topx, topy, botx, boty); break;
							case 10:
								if (((x + y) & 1) == 0) {
									addSeg(topx, topy, rightx, righty);
									addSeg(leftx, lefty, botx, boty);
								} else {
									addSeg(leftx, lefty, topx, topy);
									addSeg(rightx, righty, botx, boty);
								}
								break;
							case 11: addSeg(rightx, righty, botx, boty); break;
							case 12: addSeg(leftx, lefty, rightx, righty); break;
							case 13: addSeg(topx, topy, rightx, righty); break;
							case 14: addSeg(leftx, lefty, topx, topy); break;
							default: break;
						}
					}
				}
				if (segments.isEmpty()) {
					return;
				}

				QHash<quint64, QVector<quint64>> adj;
				adj.reserve(segments.size() * 2);
				QHash<quint64, QHash<quint64, int>> edgeCount;
				for (const Seg &s : segments) {
					adj[s.a].push_back(s.b);
					adj[s.b].push_back(s.a);
					edgeCount[s.a][s.b] += 1;
					edgeCount[s.b][s.a] += 1;
				}
				auto takeEdge = [&](quint64 u, quint64 v) -> bool {
					auto itU = edgeCount.find(u);
					if (itU == edgeCount.end()) {
						return false;
					}
					auto itUV = itU->find(v);
					if (itUV == itU->end() || itUV.value() <= 0) {
						return false;
					}
					itUV.value() -= 1;
					auto itV = edgeCount.find(v);
					if (itV != edgeCount.end()) {
						auto itVU = itV->find(u);
						if (itVU != itV->end()) {
							itVU.value() -= 1;
						}
					}
					return true;
				};
				auto hasUnusedFrom = [&](quint64 u) -> bool {
					auto itU = edgeCount.find(u);
					if (itU == edgeCount.end()) {
						return false;
					}
					for (auto it = itU->begin(); it != itU->end(); ++it) {
						if (it.value() > 0) {
							return true;
						}
					}
					return false;
				};

				QVector<QPolygonF> polygons;
				polygons.reserve(64);
				for (auto it = adj.begin(); it != adj.end(); ++it) {
					const quint64 start = it.key();
					while (hasUnusedFrom(start)) {
						quint64 next = 0;
						for (quint64 cand : adj[start]) {
							if (edgeCount[start].value(cand, 0) > 0) { next = cand; break; }
						}
						if (next == 0) break;
						QVector<quint64> chain;
						chain.reserve(256);
						chain.push_back(start);
						quint64 prev = start;
						quint64 cur = next;
						takeEdge(prev, cur);
						chain.push_back(cur);
						int guard = segments.size() + 10;
						while (guard-- > 0) {
							if (cur == start) break;
							quint64 chosen = 0;
							for (quint64 cand : adj[cur]) {
								if (cand == prev) continue;
								if (edgeCount[cur].value(cand, 0) > 0) { chosen = cand; break; }
							}
							if (chosen == 0) {
								for (quint64 cand : adj[cur]) {
									if (edgeCount[cur].value(cand, 0) > 0) { chosen = cand; break; }
								}
							}
							if (chosen == 0) break;
							prev = cur;
							cur = chosen;
							takeEdge(prev, cur);
							chain.push_back(cur);
						}
						if (chain.size() < 4) continue;
						if (chain.last() != start) continue;

						QPolygonF poly;
						poly.reserve(chain.size());
						for (quint64 k : chain) {
							const int x2p = int((k >> 32) & 0xFFFFFFFFu);
							const int y2p = int(k & 0xFFFFFFFFu);
							const double xf = double(x2p) * 0.5;
							const double yf = double(y2p) * 0.5;
							const double lx = r.left() + (xf / double(w)) * r.width();
							const double ly = r.top() + (yf / double(h)) * r.height();
							poly.push_back(mapImageLocalToSvgScene(shape, QPointF(lx, ly)));
						}
						if (poly.first() != poly.last()) poly.push_back(poly.first());
						QPolygonF simp = rdpSimplify(poly, simpMm);
						if (simp.size() < 4) continue;
						polygons.push_back(simp);
					}
				}

				if (polygons.isEmpty()) {
					return;
				}
				if (outerOnlyEnabled) {
					polygons = keepOuterPolygonsOnly(polygons);
					if (polygons.isEmpty()) return;
				}

				for (const QPolygonF &simp : polygons) {
					if (simp.size() < 4) continue;
					if (!offsetEnabled) {
						QPainterPath p;
						p.moveTo(simp.first());
						for (int i = 1; i < simp.size(); ++i) p.lineTo(simp[i]);
						p.closeSubpath();
						previewPaths.push_back(p);
						previewPathColors.push_back(pathColor);
						continue;
					}
					if (qFuzzyIsNull(offsetMm)) {
						continue;
					}
					QPolygonF base = simp;
					if (!base.isEmpty() && base.first() == base.last()) {
						base.removeLast();
					}
					QPolygonF off = offsetClosedPolygon(base, offsetMm, cornerStyle);
					if (off.size() < 3) continue;
					off.push_back(off.first());
					QPolygonF simpOff = rdpSimplify(off, simpMm);
					if (simpOff.size() < 4) continue;
					QPainterPath p;
					p.moveTo(simpOff.first());
					for (int i = 1; i < simpOff.size(); ++i) p.lineTo(simpOff[i]);
					p.closeSubpath();
					previewPaths.push_back(p);
					previewPathColors.push_back(pathColor);
				}
			};

			if (!multiColor) {
				// Build inside mask (binary).
				if (methodIdx == 2) {
					std::fill(inside.begin(), inside.end(), 0);
					for (int y = 1; y < h - 1; ++y) {
						for (int x = 1; x < w - 1; ++x) {
							const int i = y * w + x;
							if (alpha[i] <= 8) continue;
							const int g00 = grayAt((y - 1) * w + (x - 1));
							const int g01 = grayAt((y - 1) * w + x);
							const int g02 = grayAt((y - 1) * w + (x + 1));
							const int g10 = grayAt(y * w + (x - 1));
							const int g12 = grayAt(y * w + (x + 1));
							const int g20 = grayAt((y + 1) * w + (x - 1));
							const int g21 = grayAt((y + 1) * w + x);
							const int g22 = grayAt((y + 1) * w + (x + 1));
							const int gx = -g00 + g02 - 2 * g10 + 2 * g12 - g20 + g22;
							const int gy = -g00 - 2 * g01 - g02 + g20 + 2 * g21 + g22;
							const int mag = qMin(255, qAbs(gx) + qAbs(gy));
							const bool in = inv ? (mag <= thr) : (mag >= thr);
							inside[i] = in ? 1 : 0;
						}
					}
					dilateMask(inside, edgeThicknessPx);
				} else {
					for (int y = 0; y < h; ++y) {
						for (int x = 0; x < w; ++x) {
							const int i = y * w + x;
							if (alpha[i] <= 8) {
								inside[i] = 0;
								continue;
							}
							const int g = grayAt(i);
							const bool in = inv ? (g > thr) : (g < thr);
							inside[i] = in ? 1 : 0;
						}
					}
				}

				traceMaskToPaths(inside, offsetEnabled ? QColor(255, 180, 0) : QColor(0, 200, 220));
				if (previewPaths.isEmpty()) {
					preview_->clearExternalPreview(&dlg, QStringLiteral("trace"));
					return;
				}
				QPainterPath combined;
				for (const QPainterPath &p : previewPaths) combined.addPath(p);
				preview_->setExternalPreview(&dlg, QStringLiteral("trace"), QVector<QPainterPath>{combined}, QVector<QColor>{ offsetEnabled ? QColor(255, 180, 0) : QColor(0, 200, 220) }, true);
				return;
			}

			// Multi-color tracing.
			QVector<QRgb> samples;
			samples.reserve(20000);
			const int stride = qMax(1, qMin(w, h) / 200);
			for (int y = 0; y < h; y += stride) {
				for (int x = 0; x < w; x += stride) {
					const QRgb px = img.pixel(x, y);
					if (qAlpha(px) <= 8) continue;
					const int g = grayAt(y * w + x);
					if (ignoreBg && g >= 245) continue;
					samples.push_back(px);
					if (samples.size() >= 20000) break;
				}
				if (samples.size() >= 20000) break;
			}
			if (samples.size() < 4) {
				preview_->clearExternalPreview(&dlg, QStringLiteral("trace"));
				return;
			}
			const int k = qBound(2, numColors, 12);
			struct Cent { double r; double g; double b; };
			QVector<Cent> cents;
			cents.resize(k);
			for (int i = 0; i < k; ++i) {
				const QRgb px = samples[(i * samples.size()) / k];
				cents[i] = Cent{double(qRed(px)), double(qGreen(px)), double(qBlue(px))};
			}
			auto dist2 = [](double r, double g, double b, const Cent &c) -> double {
				const double dr = r - c.r;
				const double dg = g - c.g;
				const double db = b - c.b;
				return dr * dr + dg * dg + db * db;
			};
			for (int iter = 0; iter < 8; ++iter) {
				QVector<double> sr(k, 0.0), sg(k, 0.0), sb(k, 0.0);
				QVector<int> cnt(k, 0);
				for (const QRgb px : samples) {
					const double r0 = double(qRed(px));
					const double g0 = double(qGreen(px));
					const double b0 = double(qBlue(px));
					int best = 0;
					double bestD = dist2(r0, g0, b0, cents[0]);
					for (int j = 1; j < k; ++j) {
						const double d = dist2(r0, g0, b0, cents[j]);
						if (d < bestD) { bestD = d; best = j; }
					}
					sr[best] += r0;
					sg[best] += g0;
					sb[best] += b0;
					cnt[best] += 1;
				}
				for (int j = 0; j < k; ++j) {
					if (cnt[j] <= 0) continue;
					cents[j].r = sr[j] / double(cnt[j]);
					cents[j].g = sg[j] / double(cnt[j]);
					cents[j].b = sb[j] / double(cnt[j]);
				}
			}

			QVector<quint8> labels;
			labels.resize(w * h);
			QVector<quint8> valid;
			valid.resize(w * h);
			for (int y = 0; y < h; ++y) {
				for (int x = 0; x < w; ++x) {
					const int i = y * w + x;
					const QRgb px = img.pixel(x, y);
					if (qAlpha(px) <= 8) { valid[i] = 0; labels[i] = 0; continue; }
					const int g = grayAt(i);
					if (ignoreBg && g >= 245) { valid[i] = 0; labels[i] = 0; continue; }
					const double r0 = double(qRed(px));
					const double g0 = double(qGreen(px));
					const double b0 = double(qBlue(px));
					int best = 0;
					double bestD = dist2(r0, g0, b0, cents[0]);
					for (int j = 1; j < k; ++j) {
						const double d = dist2(r0, g0, b0, cents[j]);
						if (d < bestD) { bestD = d; best = j; }
					}
					valid[i] = 1;
					labels[i] = quint8(best);
				}
			}

			QVector<QColor> byColorColors;
			byColorColors.reserve(k);
			for (int j = 0; j < k; ++j) {
				const QColor c(int(std::lround(cents[j].r)), int(std::lround(cents[j].g)), int(std::lround(cents[j].b)));
				byColorColors.push_back(c);
			}
			for (int j = 0; j < k; ++j) {
				QVector<quint8> mask;
				mask.resize(w * h);
				for (int i = 0; i < w * h; ++i) {
					mask[i] = (valid[i] && labels[i] == j) ? 1 : 0;
				}
				const QColor c = byColorColors[j];
				traceMaskToPaths(mask, c);
			}
			if (previewPaths.isEmpty()) {
				preview_->clearExternalPreview(&dlg, QStringLiteral("trace"));
				return;
			}
			QVector<QPainterPath> combinedByColor;
			combinedByColor.resize(k);
			for (int i = 0; i < previewPaths.size(); ++i) {
				const QColor c = (i < previewPathColors.size()) ? previewPathColors[i] : QColor(0, 200, 220);
				int best = 0;
				double bestD = dist2(c.red(), c.green(), c.blue(), cents[0]);
				for (int j = 1; j < k; ++j) {
					const double d = dist2(c.red(), c.green(), c.blue(), cents[j]);
					if (d < bestD) { bestD = d; best = j; }
				}
				combinedByColor[best].addPath(previewPaths[i]);
			}
			preview_->setExternalPreview(&dlg, QStringLiteral("trace"), combinedByColor, byColorColors, true);
		};

		QTimer previewTimer;
		previewTimer.setSingleShot(true);
		QObject::connect(&previewTimer, &QTimer::timeout, &dlg, [&] {
			recomputeTracePreview();
		});
		auto schedulePreview = [&] {
			previewTimer.start(150);
		};
		QObject::connect(thresholdSlider, &QSlider::valueChanged, &dlg, schedulePreview);
		QObject::connect(thresholdSpin, QOverload<int>::of(&QSpinBox::valueChanged), &dlg, schedulePreview);
		QObject::connect(invert, &QCheckBox::toggled, &dlg, schedulePreview);
		QObject::connect(despeckleSpin, QOverload<int>::of(&QSpinBox::valueChanged), &dlg, schedulePreview);
		QObject::connect(blurSpin, QOverload<int>::of(&QSpinBox::valueChanged), &dlg, schedulePreview);
		QObject::connect(edgeThicknessSpin, QOverload<int>::of(&QSpinBox::valueChanged), &dlg, schedulePreview);
		QObject::connect(colorsSpin, QOverload<int>::of(&QSpinBox::valueChanged), &dlg, schedulePreview);
		QObject::connect(ignoreBackground, &QCheckBox::toggled, &dlg, schedulePreview);
		QObject::connect(simplifySlider, &QSlider::valueChanged, &dlg, schedulePreview);
		QObject::connect(simplifySpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, schedulePreview);
		QObject::connect(outerOnly, &QCheckBox::toggled, &dlg, schedulePreview);
		QObject::connect(offsetAfter, &QCheckBox::toggled, &dlg, [&] {
			const bool en = offsetAfter->isChecked();
			offsetDistRow->setEnabled(en);
			cornerStyleCombo->setEnabled(en);
			schedulePreview();
		});
		QObject::connect(offsetDistSlider, &QSlider::valueChanged, &dlg, schedulePreview);
		QObject::connect(offsetDistSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, schedulePreview);
		QObject::connect(cornerStyleCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), &dlg, schedulePreview);
		QObject::connect(&dlg, &QDialog::finished, &dlg, [this, &dlg](int) {
			preview_->clearExternalPreview(&dlg, QStringLiteral("trace"));
		});
		auto refreshTraceControls = [&] {
			const int methodIdx = methodCombo->currentIndex();
			const bool isAuto = (methodIdx == 1);
			const bool isEdge = (methodIdx == 2);
			const bool isMulti = (colorModeCombo->currentIndex() == 1);
			methodCombo->setEnabled(!isMulti);
			thrRow->setEnabled(!isAuto && !isMulti);
			thresholdLabel->setEnabled(!isMulti);
			invert->setEnabled(!isMulti);
			edgeThicknessSpin->setEnabled(!isMulti && isEdge);
			mcRow->setEnabled(isMulti);
			thresholdLabel->setText(isEdge ? "Edge Threshold" : "Threshold");
		};
		QObject::connect(methodCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), &dlg, [&] {
			refreshTraceControls();
			schedulePreview();
		});
		QObject::connect(colorModeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), &dlg, [&] {
			refreshTraceControls();
			schedulePreview();
		});
		{
			const bool en = offsetAfter->isChecked();
			offsetDistRow->setEnabled(en);
			cornerStyleCombo->setEnabled(en);
		}
		refreshTraceControls();

		// Initial preview.
		recomputeTracePreview();

		if (dlg.exec() != QDialog::Accepted) {
			preview_->clearExternalPreview(&dlg, QStringLiteral("trace"));
			return;
		}

		// Save last-used settings.
		{
			QSettings s("LaserApp", "LaserApp");
			s.setValue("trace/colorMode", colorModeCombo->currentIndex());
			s.setValue("trace/method", methodCombo->currentIndex());
			s.setValue("trace/threshold", thresholdSpin->value());
			s.setValue("trace/invert", invert->isChecked());
			s.setValue("trace/despeckleMinPx", despeckleSpin->value());
			s.setValue("trace/blurRadiusPx", blurSpin->value());
			s.setValue("trace/edgeThicknessPx", edgeThicknessSpin->value());
			s.setValue("trace/colors", colorsSpin->value());
			s.setValue("trace/ignoreBackground", ignoreBackground->isChecked());
			s.setValue("trace/simplifyMm", simplifySpin->value());
			s.setValue("trace/outerOnly", outerOnly->isChecked());
			s.setValue("trace/offsetAfter", offsetAfter->isChecked());
			s.setValue("trace/offsetMm", offsetDistSpin->value());
			s.setValue("trace/cornerStyle", cornerStyleCombo->currentIndex());
		}

		if (previewPaths.isEmpty()) {
			recomputeTracePreview();
		}
		preview_->clearExternalPreview(&dlg, QStringLiteral("trace"));
		if (previewPaths.isEmpty()) {
			statusBar()->showMessage("Trace produced no contours (try adjusting trace type/threshold).", 3500);
			return;
		}

		laserapp::SvgDocument before = *structuredDoc_;
		laserapp::SvgDocument after = *structuredDoc_;
		const int baseLayer = (shape.layerIndex >= 0) ? shape.layerIndex : activeLayerIndex_;
		if (after.layers.isEmpty()) {
			laserapp::SvgLayer l;
			l.name = "Layer 1";
			l.color = Qt::white;
			l.opType = laserapp::LayerOperationType::Cut;
			l.feedRateMmPerMin = lastGcodeSettings_.feedRateMmPerMin;
			l.powerS = lastGcodeSettings_.powerS;
			l.passes = 1;
			after.layers.push_back(l);
		}
		const int baseLayerClamped = (baseLayer >= 0 && baseLayer < after.layers.size()) ? baseLayer : 0;
		const QString baseName = after.layers[baseLayerClamped].name.trimmed().isEmpty()
			? QString("Layer %1").arg(baseLayerClamped + 1)
			: after.layers[baseLayerClamped].name.trimmed();

		QHash<QRgb, int> layerForColor;
		layerForColor.reserve(16);
		auto ensureLayerForColor = [&](const QColor &c) -> int {
			QColor rgb = c;
			if (!rgb.isValid()) {
				rgb = after.layers[baseLayerClamped].color;
			}
			rgb = rgb.toRgb();
			const QRgb key = rgb.rgb() & 0x00FFFFFF;
			auto it = layerForColor.find(key);
			if (it != layerForColor.end()) {
				return it.value();
			}
			const QString hex = rgb.name(QColor::HexRgb).toUpper();
			const QString traceName = QString("%1 (Trace %2)").arg(baseName, hex);
			const int li = ensureTraceLayerInDoc(after, baseLayerClamped, traceName, rgb);
			layerForColor.insert(key, li);
			return li;
		};
		auto ensureSingleTraceLayer = [&]() -> int {
			const QString traceName = QString("%1 (Trace)").arg(baseName);
			return ensureTraceLayerInDoc(after, baseLayerClamped, traceName, after.layers[baseLayerClamped].color);
		};

		const bool multiColor = (colorModeCombo->currentIndex() == 1);
		const int traceLayer = multiColor ? -1 : ensureSingleTraceLayer();

		int added = 0;
		for (int i = 0; i < previewPaths.size(); ++i) {
			const QPainterPath &p = previewPaths[i];
			if (p.isEmpty()) continue;
			laserapp::SvgShape outShape;
			outShape.type = laserapp::SvgShapeType::Path;
			outShape.style = shape.style;
			if (multiColor && i < previewPathColors.size()) {
				const QColor c = previewPathColors[i].toRgb();
				outShape.style.stroke = c;
				outShape.style.fill = Qt::transparent;
				outShape.style.fillNone = true;
				outShape.layerIndex = ensureLayerForColor(c);
			} else {
				outShape.layerIndex = traceLayer;
			}
			outShape.translate = QPointF(0, 0);
			outShape.transform = QTransform();
			outShape.path = p;
			after.shapes.push_back(outShape);
			added++;
		}

		if (added == 0) {
			statusBar()->showMessage("Trace produced no paths.", 2500);
			return;
		}

		undoStack_.push(new ReplaceDocumentCommand(this, "Trace Image", before, after));
		statusBar()->showMessage(QString("Traced image into %1 path(s).").arg(added), 3000);
		return;
		// (Old non-preview implementation removed)
	}

	void offsetSelection() {
		if (!structuredDoc_.has_value() || !preview_->isStructuredMode()) {
			statusBar()->showMessage("Offset requires structured edit (simple SVG).", 2500);
			return;
		}
		const QVector<int> selected = preview_->selectedShapeIndices();
		if (selected.isEmpty()) {
			statusBar()->showMessage("Select one or more closed shapes first.", 2500);
			return;
		}

		QDialog dlg(this);
		dlg.setWindowTitle("Offset");
		auto *form = new QFormLayout(&dlg);
		form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

		auto *distRow = new QWidget(&dlg);
		auto *distLayout = new QHBoxLayout(distRow);
		distLayout->setContentsMargins(0, 0, 0, 0);
		auto *distSlider = new QSlider(Qt::Horizontal, distRow);
		// -50.0..50.0 mm in 0.1mm steps
		distSlider->setRange(-500, 500);
		distSlider->setValue(10);
		auto *distSpin = new QDoubleSpinBox(distRow);
		distSpin->setDecimals(3);
		distSpin->setRange(-50.0, 50.0);
		distSpin->setSingleStep(0.1);
		distSpin->setValue(1.0);
		distSpin->setSuffix(" mm");
		distLayout->addWidget(distSlider, 1);
		distLayout->addWidget(distSpin);
		form->addRow("Distance", distRow);
		QObject::connect(distSlider, &QSlider::valueChanged, &dlg, [distSpin](int v) {
			QSignalBlocker b(*distSpin);
			distSpin->setValue(double(v) / 10.0);
		});
		QObject::connect(distSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, [distSlider](double v) {
			QSignalBlocker b(*distSlider);
			distSlider->setValue(int(std::lround(v * 10.0)));
		});

		auto *simpRow = new QWidget(&dlg);
		auto *simpLayout = new QHBoxLayout(simpRow);
		simpLayout->setContentsMargins(0, 0, 0, 0);
		auto *simplifySlider = new QSlider(Qt::Horizontal, simpRow);
		// 0..1000 => 0.000..10.000mm
		simplifySlider->setRange(0, 1000);
		simplifySlider->setValue(5);
		auto *simplifySpin = new QDoubleSpinBox(simpRow);
		simplifySpin->setRange(0.0, 10.0);
		simplifySpin->setDecimals(3);
		simplifySpin->setSingleStep(0.05);
		simplifySpin->setValue(0.05);
		simplifySpin->setSuffix(" mm");
		simpLayout->addWidget(simplifySlider, 1);
		simpLayout->addWidget(simplifySpin);
		form->addRow("Simplify", simpRow);
		QObject::connect(simplifySlider, &QSlider::valueChanged, &dlg, [simplifySpin](int v) {
			QSignalBlocker b(*simplifySpin);
			simplifySpin->setValue(double(v) / 100.0);
		});
		QObject::connect(simplifySpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, [simplifySlider](double v) {
			QSignalBlocker b(*simplifySlider);
			simplifySlider->setValue(int(std::lround(v * 100.0)));
		});

		auto *cornerStyleCombo = new QComboBox(&dlg);
		cornerStyleCombo->addItems({"Miter", "Bevel", "Round"});
		form->addRow("Corners", cornerStyleCombo);

		auto *outerOnly = new QCheckBox("Outer shapes only", &dlg);
		outerOnly->setChecked(false);
		form->addRow("", outerOnly);

		// Load last-used settings.
		{
			QSettings s("LaserApp", "LaserApp");
			const double distMm = s.value("offset/distanceMm", 1.0).toDouble();
			const double simpMm = s.value("offset/simplifyMm", 0.05).toDouble();
			const int cornerIdx = s.value("offset/cornerStyle", 0).toInt();
			const bool outer = s.value("offset/outerOnly", false).toBool();

			distSpin->setValue(qBound(-50.0, distMm, 50.0));
			simplifySpin->setValue(qBound(0.0, simpMm, 10.0));
			cornerStyleCombo->setCurrentIndex(qBound(0, cornerIdx, 2));
			outerOnly->setChecked(outer);
		}

		auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
		form->addRow(buttons);
		QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
		QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);


		QVector<QPainterPath> previewPaths;
		QVector<int> previewShapeIndices;
		auto recomputeOffsetPreview = [&]() {
			previewPaths.clear();
			previewShapeIndices.clear();
			const double d = distSpin->value();
			const double simpMm = simplifySpin->value();
			const bool outerOnlyEnabled = outerOnly->isChecked();
			CornerStyle cornerStyle = CornerStyle::Miter;
			switch (cornerStyleCombo->currentIndex()) {
				case 1: cornerStyle = CornerStyle::Bevel; break;
				case 2: cornerStyle = CornerStyle::Round; break;
				default: cornerStyle = CornerStyle::Miter; break;
			}
			if (qFuzzyIsNull(d)) {
				preview_->clearExternalPreview();
				return;
			}
			QPainterPath combined;
			for (int idx : selected) {
				if (idx < 0 || idx >= structuredDoc_->shapes.size()) continue;
				const laserapp::SvgShape &s = structuredDoc_->shapes[idx];
				if (s.type == laserapp::SvgShapeType::Image || s.type == laserapp::SvgShapeType::Text) continue;
				QPainterPath scenePath = shapeToScenePath(s);
				if (scenePath.isEmpty()) continue;
				const QList<QPolygonF> polys = pathPolygonsPreferFill(scenePath);
				QVector<QPolygonF> closedPolys;
				closedPolys.reserve(polys.size());
				for (const QPolygonF &polyIn : polys) {
					if (polyIn.size() < 3) continue;
					QPolygonF poly = polyIn;
					if (poly.first() != poly.last()) poly.push_back(poly.first());
					if (poly.size() < 4) continue;
					closedPolys.push_back(poly);
				}
				if (closedPolys.isEmpty()) continue;
				if (outerOnlyEnabled) {
					closedPolys = keepOuterPolygonsOnly(closedPolys);
					if (closedPolys.isEmpty()) continue;
				}
				QPainterPath outPath;
				for (const QPolygonF &poly : closedPolys) {
					QPolygonF base = poly;
					base.removeLast();
					QPolygonF off = offsetClosedPolygon(base, d, cornerStyle);
					if (off.size() < 3) continue;
					off.push_back(off.first());
					QPolygonF simp = rdpSimplify(off, simpMm);
					if (simp.size() < 4) continue;
					QPainterPath p;
					p.addPolygon(simp);
					outPath.addPath(p);
				}
				if (!outPath.isEmpty()) {
					previewPaths.push_back(outPath);
					previewShapeIndices.push_back(idx);
					combined.addPath(outPath);
				}
			}
			preview_->setExternalPreview(&dlg, QStringLiteral("offset"), QVector<QPainterPath>{combined}, QVector<QColor>{QColor(255, 180, 0)}, true);
		};

		QTimer previewTimer;
		previewTimer.setSingleShot(true);
		QObject::connect(&previewTimer, &QTimer::timeout, &dlg, [&] {
			recomputeOffsetPreview();
		});
		auto schedulePreview = [&] {
			previewTimer.start(75);
		};
		QObject::connect(distSlider, &QSlider::valueChanged, &dlg, schedulePreview);
		QObject::connect(distSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, schedulePreview);
		QObject::connect(simplifySlider, &QSlider::valueChanged, &dlg, schedulePreview);
		QObject::connect(simplifySpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, schedulePreview);
		QObject::connect(cornerStyleCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), &dlg, schedulePreview);
		QObject::connect(outerOnly, &QCheckBox::toggled, &dlg, schedulePreview);
		QObject::connect(&dlg, &QDialog::finished, &dlg, [this, &dlg](int) {
			preview_->clearExternalPreview(&dlg, QStringLiteral("offset"));
		});

		recomputeOffsetPreview();
		if (dlg.exec() != QDialog::Accepted) {
			preview_->clearExternalPreview(&dlg, QStringLiteral("offset"));
			return;
		}

		// Save last-used settings.
		{
			QSettings s("LaserApp", "LaserApp");
			s.setValue("offset/distanceMm", distSpin->value());
			s.setValue("offset/simplifyMm", simplifySpin->value());
			s.setValue("offset/cornerStyle", cornerStyleCombo->currentIndex());
			s.setValue("offset/outerOnly", outerOnly->isChecked());
		}
		if (previewPaths.isEmpty()) {
			recomputeOffsetPreview();
		}
		preview_->clearExternalPreview(&dlg, QStringLiteral("offset"));

		if (previewPaths.isEmpty()) {
			statusBar()->showMessage("Offset produced no paths (requires closed shapes).", 3000);
			return;
		}

		laserapp::SvgDocument before = *structuredDoc_;
		laserapp::SvgDocument after = *structuredDoc_;
		int added = 0;
		for (int k = 0; k < previewPaths.size() && k < previewShapeIndices.size(); ++k) {
			const int idx = previewShapeIndices[k];
			if (idx < 0 || idx >= before.shapes.size()) continue;
			const laserapp::SvgShape &src = before.shapes[idx];
			if (src.type == laserapp::SvgShapeType::Image || src.type == laserapp::SvgShapeType::Text) continue;
			const QPainterPath &p = previewPaths[k];
			if (p.isEmpty()) continue;
			laserapp::SvgShape out;
			out.type = laserapp::SvgShapeType::Path;
			out.style = src.style;
			out.layerIndex = src.layerIndex;
			out.translate = QPointF(0, 0);
			out.transform = QTransform();
			out.path = p;
			after.shapes.push_back(out);
			added++;
		}
		if (added == 0) {
			statusBar()->showMessage("Offset produced no paths (requires closed shapes).", 3000);
			return;
		}
		undoStack_.push(new ReplaceDocumentCommand(this, "Offset", before, after));
		statusBar()->showMessage(QString("Offset created %1 path(s).").arg(added), 2500);
	}

	void createToolBar() {
		// Multiple compact rows to avoid overflow and group actions logically.
		auto configureToolbar = [](QToolBar *tb) {
			tb->setMovable(false);
			tb->setFloatable(false);
			tb->setIconSize(QSize(18, 18));
			// Icon-only keeps the top bar compact; action text remains available via tooltips.
			tb->setToolButtonStyle(Qt::ToolButtonIconOnly);
		};

		auto makePrimaryCta = [this](QAction *action, const QString &text) {
			auto *btn = new QToolButton(this);
			btn->setDefaultAction(action);
			btn->setText(text);
			btn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
			btn->setCursor(Qt::PointingHandCursor);
			btn->setStyleSheet(
				"QToolButton {"
				" color: #ffffff;"
				" background-color: #1f6feb;"
				" border: 1px solid rgba(255,255,255,0.15);"
				" border-radius: 6px;"
				" padding: 4px 10px;"
				" font-weight: 600;"
				" }"
				"QToolButton:hover { background-color: #2b7fff; }"
				"QToolButton:pressed { background-color: #1b5fcb; }"
			);
			return btn;
		};

		// Row 1: File + Profiles
		auto *fileOutToolbar = addToolBar("File");
		fileOutToolbar->setObjectName("FileToolbar");
		configureToolbar(fileOutToolbar);
		fileOutToolbar->addAction(openAction_);
		fileOutToolbar->addAction(importIntoLayerAction_);
		fileOutToolbar->addAction(importImageIntoLayerAction_);
		fileOutToolbar->addAction(saveAction_);
		fileOutToolbar->addAction(saveAsAction_);
		fileOutToolbar->addSeparator();
		fileOutToolbar->addWidget(makePrimaryCta(processJobAction_, "Process Job"));
		fileOutToolbar->addSeparator();

		auto *profilesToolbar = addToolBar("Profiles");
		profilesToolbar->setObjectName("ProfilesToolbar");
		configureToolbar(profilesToolbar);
		materialProfileButton_ = new QToolButton(this);
		materialProfileButton_->setToolTip("Material profile");
		materialProfileButton_->setPopupMode(QToolButton::InstantPopup);
		materialProfileButton_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
		profilesToolbar->addWidget(materialProfileButton_);
		if (quickStartAction_) {
			profilesToolbar->addSeparator();
			profilesToolbar->addAction(quickStartAction_);
		}

		// Populate menus from ProfilesManager and keep them updated.
	
auto populateProfileMenus = [this]() {
			QMenu *mMat = new QMenu(materialProfileButton_);
			auto &pm = ProfilesManager::instance();
			for (const auto &mat : pm.materials()) {
				QAction *a = mMat->addAction(mat.name);
				connect(a, &QAction::triggered, this, [=]() { ProfilesManager::instance().setActiveMaterial(mat.name); });
			}
			materialProfileButton_->setMenu(mMat);
			materialProfileButton_->setText(pm.activeMaterialName());
			materialProfileButton_->setIcon(makeMaterialIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));
		};

		populateProfileMenus();
		connect(&ProfilesManager::instance(), &ProfilesManager::profilesChanged, this, [this]() {
			populateProfileMenus();
		});

		// Row 2: Edit + View (kept on the same top row)
		auto *editToolbar = addToolBar("Edit");
		editToolbar->setObjectName("EditToolbar");
		configureToolbar(editToolbar);
		editToolbar->addAction(undoAction_);
		editToolbar->addAction(redoAction_);
		editToolbar->addAction(deleteSelectionAction_);

		auto *viewToolbar = addToolBar("View");
		viewToolbar->setObjectName("ViewToolbar");
		configureToolbar(viewToolbar);
		
		// Zoom dropdown menu with presets - REMOVED from toolbar (access via View menu)
		
		viewToolbar->addAction(snapAction_);
		if (toggle3dViewAction_) {
			viewToolbar->addSeparator();
			viewToolbar->addAction(toggle3dViewAction_);
		}
	}

	void createStatusBar() {
		auto *sb = statusBar();
		sb->setSizeGripEnabled(true);
		sb->setStyleSheet(
			"QStatusBar { background: #0f141c; border-top: 1px solid rgba(255,255,255,0.06); }"
		);

		auto makeChip = [this](const QString &text, const QString &tooltip) {
			auto *label = new QLabel(text, this);
			label->setToolTip(tooltip);
			label->setCursor(Qt::PointingHandCursor);
			label->setMaximumWidth(180);
			label->setEllipsisMode(Qt::ElideRight);
			label->setAlignment(Qt::AlignCenter);
			label->setStyleSheet(
				"QLabel {"
				" color: #e6edf3;"
				" background-color: rgba(56, 189, 248, 0.15);"
				" border: 1px solid rgba(56, 189, 248, 0.3);"
				" border-radius: 6px;"
				" padding: 4px 10px;"
				" }"
			);
			return label;
		};

		docStatusLabel_ = makeChip("Workspace: -", "Workspace size");
		zoomStatusLabel_ = makeChip("Zoom: -", "Current zoom level");
		cursorStatusLabel_ = makeChip("Cursor: -", "Cursor position on canvas");
		selectionStatusLabel_ = makeChip("Selection: -", "Selection count and bounds");
		snapStatusLabel_ = makeChip("Snap: -", "Toggle snap to grid/objects");
		gridStatusLabel_ = makeChip("Grid: -", "Toggle grid visibility");
		canvasBackgroundStatusLabel_ = makeChip("Canvas: Light", "Toggle between light and dark canvas background");

		sb->addPermanentWidget(docStatusLabel_);
		sb->addPermanentWidget(zoomStatusLabel_);
		sb->addPermanentWidget(cursorStatusLabel_);
		sb->addPermanentWidget(selectionStatusLabel_);
		sb->addPermanentWidget(snapStatusLabel_);
		sb->addPermanentWidget(gridStatusLabel_);
		sb->addPermanentWidget(canvasBackgroundStatusLabel_);

		// Machine status indicator
		machineStatusLabel_ = makeChip("Machine: -", "Click to change active machine");
		machineStatusLabel_->setMinimumWidth(150);
		machineStatusLabel_->installEventFilter(this);
		updateMachineStatus();
		sb->addPermanentWidget(machineStatusLabel_);

		if (gridStatusLabel_) gridStatusLabel_->installEventFilter(this);
		if (snapStatusLabel_) snapStatusLabel_->installEventFilter(this);
		if (canvasBackgroundStatusLabel_) canvasBackgroundStatusLabel_->installEventFilter(this);

		updateStatusStrip();
	}

	QString statusUnitSuffix() const {
		return (documentUnits_ == DocumentUnits::Inches) ? QStringLiteral("in") : QStringLiteral("mm");
	}

	double toDocumentUnits(double mm) const {
		return (documentUnits_ == DocumentUnits::Inches) ? (mm / 25.4) : mm;
	}

	void setChipActive(QLabel *label, bool active, const QColor &accent = QColor(56, 189, 248)) {
		if (!label) return;
		const QString base = active
			? QString("QLabel { color: #e6edf3; background-color: rgba(%1,%2,%3,0.25); border: 1px solid rgba(%1,%2,%3,0.6); border-radius: 9px; padding: 2px 8px; }")
				.arg(accent.red()).arg(accent.green()).arg(accent.blue())
			: QString("QLabel { color: #e6edf3; background-color: rgba(20, 24, 32, 200); border: 1px solid rgba(148, 163, 184, 0.25); border-radius: 9px; padding: 2px 8px; }");
		label->setStyleSheet(base);
	}

	void updateStatusStrip() {
		updateWorkspaceStatus();
		updateZoomStatus();
		updateSelectionStatus(lastSelectionIndices_, lastSelectionBounds_);
		updateSnapGridStatus();
	}

	void updateWorkspaceStatus() {
		if (!docStatusLabel_ || !preview_) return;
		const QRectF r = preview_->workAreaRect();
		const double w = toDocumentUnits(r.width());
		const double h = toDocumentUnits(r.height());
		docStatusLabel_->setText(QString("Workspace: %1 × %2 %3")
			.arg(QString::number(w, 'f', 2))
			.arg(QString::number(h, 'f', 2))
			.arg(statusUnitSuffix()));
	}

	void updateZoomStatus() {
		if (!zoomStatusLabel_ || !preview_) return;
		const QTransform t = preview_->transform();
		const double zoom = t.m11();
		zoomStatusLabel_->setText(QString("Zoom: %1%")
			.arg(QString::number(zoom * 100.0, 'f', 0)));
	}

	void updateCursorStatus(const QPointF &scenePos, bool valid) {
		if (!cursorStatusLabel_) return;
		if (!valid) {
			cursorStatusLabel_->setText("Cursor: —");
			return;
		}
		const double x = toDocumentUnits(scenePos.x());
		const double y = toDocumentUnits(scenePos.y());
		cursorStatusLabel_->setText(QString("Cursor: %1, %2 %3")
			.arg(QString::number(x, 'f', 2))
			.arg(QString::number(y, 'f', 2))
			.arg(statusUnitSuffix()));
	}

	void updateSelectionStatus(const QVector<int> &indices, const QRectF &bounds) {
		if (!selectionStatusLabel_) return;
		if (indices.isEmpty()) {
			selectionStatusLabel_->setText("Selection: None");
			setChipActive(selectionStatusLabel_, false);
			return;
		}
		const QString countStr = QString::number(indices.size());
		if (bounds.isValid() && bounds.width() > 1e-9 && bounds.height() > 1e-9) {
			const double w = toDocumentUnits(bounds.width());
			const double h = toDocumentUnits(bounds.height());
			selectionStatusLabel_->setText(QString("Selection: %1 | %2 × %3 %4")
				.arg(countStr)
				.arg(QString::number(w, 'f', 2))
				.arg(QString::number(h, 'f', 2))
				.arg(statusUnitSuffix()));
		} else {
			selectionStatusLabel_->setText(QString("Selection: %1")
				.arg(countStr));
		}
		setChipActive(selectionStatusLabel_, true, QColor(16, 185, 129));
	}

	void updateSnapGridStatus() {
		if (snapStatusLabel_) {
			const bool snapGrid = snapEnabled_;
			const bool snapObj = snapToObjectsEnabled_;
			QString label = "Snap: Off";
			if (snapGrid && snapObj) label = "Snap: Grid + Obj";
			else if (snapGrid) label = "Snap: Grid";
			else if (snapObj) label = "Snap: Objects";
			snapStatusLabel_->setText(label);
			setChipActive(snapStatusLabel_, snapGrid || snapObj, QColor(59, 130, 246));
		}
		if (gridStatusLabel_ && preview_) {
			const bool gridOn = preview_->isGridEnabled();
			gridStatusLabel_->setText(gridOn ? "Grid: On" : "Grid: Off");
			setChipActive(gridStatusLabel_, gridOn, QColor(56, 189, 248));
		}
	}

	void updateMachineStatus() {
		if (!machineStatusLabel_) return;
		const QString activeMachine = ProfilesManager::instance().activeMachineName();
		const bool configured = !activeMachine.trimmed().isEmpty();
		if (configured) {
			machineStatusLabel_->setText(QString("Machine: %1").arg(activeMachine));
			setChipActive(machineStatusLabel_, true, QColor(34, 197, 94));
		} else {
			machineStatusLabel_->setText("Machine: Not set");
			setChipActive(machineStatusLabel_, true, QColor(239, 68, 68));
		}
	}

	void loadRecentFiles() {
		// Recent files are managed by main.cpp functions
		// This is called during initialization but files are lazy-loaded when menu is shown
	}

	void updateRecentFilesMenu() {
		if (!recentFilesMenu_) return;
		recentFilesMenu_->clear();
		QStringList recent = loadRecentFilesInternal();
		if (recent.isEmpty()) {
			auto *emptyAct = recentFilesMenu_->addAction("(No recent files)");
			emptyAct->setEnabled(false);
			return;
		}
		for (const QString &file : recent) {
			auto *act = recentFilesMenu_->addAction(QFileInfo(file).fileName());
			act->setToolTip(file);
			connect(act, &QAction::triggered, this, [this, file]() {
				openFileAtPath(file);
			});
		}
	}

	QStringList loadRecentFilesInternal() const {
		QSettings s("LaserApp", "LaserApp");
		return s.value("recentFiles").toStringList();
	}

	// DEPRECATED: createLeftToolBar() removed
	// Using createToolCompartments() from main.cpp instead
}

// Commands reference MainWindow, which is defined in this TU and lives in this
// anonymous namespace. Keep the command declarations in the same namespace so
// the types match.
#include "commands.h"

class MainWindow;

/**
 * @brief Main application window for LaserApp SVG editor.
 * 
 * Comprehensive laser cutting design workbench featuring:
 * - **File I/O**: Open/save SVG, import XCS/DXF/LightBurn/.lbrn, export G-code
 * - **3D Support**: Import STL/OBJ with automatic slicing
 * - **Image Processing**: Import raster images, automatic tracing, background removal
 * - **Vector Tools**: Complete drawing toolkit with boolean operations
 * - **Gear Design**: Integrated gear generator with animation and mesh analysis
 * - **Machine Integration**: GRBL controller, real-time jog, G-code preview
 * - **Material/Machine Profiles**: EasySet cloud integration, machine presets
 * 
 * Architecture:
 * - Dockable UI panels for tools, layers, operations, properties
 * - Non-modal dialogs for assistants (import, export, generators)
 * - Undo/redo system for all edits
 * - Project serialization with viewport state persistence
 * 
 * @see SvgView for canvas/editing logic
 * @see GearAnimatorDialog for gear design interface
 * @see GrblController for machine communication
 */
class MainWindow final : public QMainWindow {
public:
	MainWindow() {
		setWindowTitle("LaserApp - SVG Editor");
		setDockOptions(QMainWindow::AllowTabbedDocks | QMainWindow::AllowNestedDocks);

		loadMachineType();
		{
			QSettings s("LaserApp", "LaserApp");
			snapEnabled_ = s.value("view/snapToGrid", false).toBool();
			snapToObjectsEnabled_ = s.value("view/snapToObjects", false).toBool();
			snapDistanceMm_ = s.value("view/snapDistanceMm", 0.5).toDouble();
			toolStrokeWidthMm_ = s.value("tool/strokeWidthMm", 1.0).toDouble();
			toolPencilPointSpacingMm_ = s.value("tool/pencilPointSpacingMm", 0.25).toDouble();
			toolPencilSimplifyMm_ = s.value("tool/pencilSimplifyMm", 0.15).toDouble();
			toolPencilCloseDistanceMm_ = s.value("tool/pencilAutoCloseDistanceMm", 0.5).toDouble();
			toolTextFontSize_ = s.value("tool/textFontSize", 24.0).toDouble();
		}

		// Keep SVG source text for load/save/serialization, but don't show it.
		editor_ = new QTextEdit(this);
		editor_->setAcceptRichText(false);
		editor_->setLineWrapMode(QTextEdit::NoWrap);
		editor_->hide();

		preview_ = new SvgView(this);
		preview_->setWorkAreaRect(QRectF(0, 0, lastGcodeSettings_.canvasWidthMm, lastGcodeSettings_.canvasHeightMm));
		preview_->setSnapEnabled(snapEnabled_);
		preview_->setSnapToObjectsEnabled(snapToObjectsEnabled_);
		preview_->setSnapDistanceMm(snapDistanceMm_);
		preview_->setNewShapeStrokeWidthMm(toolStrokeWidthMm_);
		preview_->setPencilPointSpacingMm(toolPencilPointSpacingMm_);
		preview_->setPencilSimplifyMm(toolPencilSimplifyMm_);
		preview_->setPencilAutoCloseDistanceMm(toolPencilCloseDistanceMm_);
		preview_->setDefaultTextSize(toolTextFontSize_);
		preview_->fitToView();
		setCentralWidget(preview_);
		statusBar();
		measureStatusLabel_ = new QLabel(this);
		measureStatusLabel_->setVisible(false);
		statusBar()->addPermanentWidget(measureStatusLabel_);
		editNodesStatusLabel_ = new QLabel(this);
		editNodesStatusLabel_->setVisible(false);
		editNodesStatusLabel_->setText("Edit Nodes: drag node | double-click segment to add | Del to delete | B curve | L line | C smooth/cusp | Esc cancel");
		statusBar()->addPermanentWidget(editNodesStatusLabel_);

		preview_->onSelectionTransformCommitted = [this](QVector<int> indices, QTransform t, QString label) {
			commitSelectionTransform(indices, t, label);
		};
		preview_->onTextBendCommitted = [this](int shapeIndex, QPointF baseline, bool hasCenter, QPointF center, double arcRadius, QString label) {
			commitTextBend(shapeIndex, baseline, hasCenter, center, arcRadius, label);
		};
		preview_->onMeasureDistanceChanged = [this](double mm) {
			if (!measureStatusLabel_) return;
			const bool show = (preview_ && preview_->tool() == SvgView::Tool::Measure);
			measureStatusLabel_->setVisible(show);
			if (show) {
				measureStatusLabel_->setText(QString("Measure: %1 mm").arg(mm, 0, 'f', 3));
			}
		};
		preview_->onSelectionChanged = [this](QVector<int> indices, QRectF bounds) {
			lastSelectionIndices_ = indices;
			lastSelectionBounds_ = bounds;

			const bool structured = structuredDoc_.has_value() && preview_ && preview_->isStructuredMode();
			const bool multiSel = structured && indices.size() >= 2;
			const bool canDistribute = structured && indices.size() >= 3;
			if (alignLeftAction_) alignLeftAction_->setEnabled(multiSel);
			if (alignHCenterAction_) alignHCenterAction_->setEnabled(multiSel);
			if (alignRightAction_) alignRightAction_->setEnabled(multiSel);
			if (alignTopAction_) alignTopAction_->setEnabled(multiSel);
			if (alignVCenterAction_) alignVCenterAction_->setEnabled(multiSel);
			if (alignBottomAction_) alignBottomAction_->setEnabled(multiSel);
			if (distributeHAction_) distributeHAction_->setEnabled(canDistribute);
			if (distributeVAction_) distributeVAction_->setEnabled(canDistribute);

			// Selecting a shape should highlight its layer (including bitmaps).
			if (structuredDoc_.has_value() && !indices.isEmpty()) {
				const int shapeIdx = indices.first();
				if (shapeIdx >= 0 && shapeIdx < structuredDoc_->shapes.size()) {
					const int li = structuredDoc_->shapes[shapeIdx].layerIndex;
					if (li >= 0 && li < structuredDoc_->layers.size() && li != activeLayerIndex_) {
						activeLayerIndex_ = li;
						if (operationsTable_) {
							const QSignalBlocker tb(operationsTable_);
							operationsTable_->setCurrentCell(activeLayerIndex_, 0);
						}
						if (layersList_) {
							const QSignalBlocker lb(layersList_);
							layersList_->setCurrentRow(activeLayerIndex_);
						}
					}
				}
			}

			if (!selWidthSpin_ || !selHeightSpin_) return;
			const bool hasSelection = !indices.isEmpty() && bounds.isValid();
			const bool hasSize = hasSelection && bounds.width() > 1e-9 && bounds.height() > 1e-9;
			if (transformDock_) {
				transformDock_->setVisible(showPropertiesPanel_ && hasSelection);
			}
			if (selectionInfoLabel_) {
				QString info;
				if (!indices.isEmpty() && structuredDoc_.has_value()) {
					if (indices.size() == 1) {
						const int idx = indices.first();
						if (idx >= 0 && idx < structuredDoc_->shapes.size()) {
							const auto &shape = structuredDoc_->shapes[idx];
							const QString typeName = (shape.type == laserapp::SvgShapeType::Image)
								? "Image"
								: "Object";
							QString layerName;
							if (shape.layerIndex >= 0 && shape.layerIndex < structuredDoc_->layers.size()) {
								layerName = structuredDoc_->layers[shape.layerIndex].name;
								if (layerName.trimmed().isEmpty()) {
									layerName = QString("Layer %1").arg(shape.layerIndex + 1);
								}
							}
							info = layerName.isEmpty() ? typeName : QString("%1 (%2)").arg(typeName, layerName);
						}
					} else {
						info = QString("%1 objects selected").arg(indices.size());
					}
				}
				selectionInfoLabel_->setText(info);
			}
			if (traceSelectedImageButton_) {
				bool showTrace = false;
				if (structuredDoc_.has_value() && indices.size() == 1) {
					const int idx = indices.first();
					if (idx >= 0 && idx < structuredDoc_->shapes.size()) {
						showTrace = (structuredDoc_->shapes[idx].type == laserapp::SvgShapeType::Image);
					}
				}
				traceSelectedImageButton_->setVisible(showPropertiesPanel_ && showTrace);
			}
			if (toolOffsetAction_) {
				toolOffsetAction_->setEnabled(structuredDoc_.has_value() && hasSelection);
			}
			if (toolTraceAction_) {
				bool ok = false;
				if (structuredDoc_.has_value() && indices.size() == 1) {
					const int idx = indices.first();
					if (idx >= 0 && idx < structuredDoc_->shapes.size()) {
						ok = (structuredDoc_->shapes[idx].type == laserapp::SvgShapeType::Image);
					}
				}
				toolTraceAction_->setEnabled(ok);
			}
			if (textOnPathAction_) {
				bool ok = false;
				if (structuredDoc_.has_value() && indices.size() == 2) {
					const int a = indices[0];
					const int b = indices[1];
					if (a >= 0 && a < structuredDoc_->shapes.size() && b >= 0 && b < structuredDoc_->shapes.size()) {
						const auto ta = structuredDoc_->shapes[a].type;
						const auto tb = structuredDoc_->shapes[b].type;
						const bool oneText = (ta == laserapp::SvgShapeType::Text) ^ (tb == laserapp::SvgShapeType::Text);
						const bool anyImage = (ta == laserapp::SvgShapeType::Image) || (tb == laserapp::SvgShapeType::Image);
						ok = oneText && !anyImage;
					}
				}
				textOnPathAction_->setEnabled(ok);
			}
			if (textToOutlineAction_) {
				bool ok = false;
				if (structuredDoc_.has_value() && !indices.isEmpty()) {
					ok = true;
					for (int idx : indices) {
						if (idx < 0 || idx >= structuredDoc_->shapes.size()) {
							ok = false;
							break;
						}
						const auto t = structuredDoc_->shapes[idx].type;
						if (t != laserapp::SvgShapeType::Text) {
							ok = false;
							break;
						}
					}
				}
				textToOutlineAction_->setEnabled(ok);
			}
			if (toolEditNodesAction_) {
				bool ok = false;
				if (structuredDoc_.has_value() && indices.size() == 1) {
					const int idx = indices.first();
					if (idx >= 0 && idx < structuredDoc_->shapes.size()) {
						const auto t = structuredDoc_->shapes[idx].type;
						ok = (t != laserapp::SvgShapeType::Image);
					}
				}
				toolEditNodesAction_->setEnabled(ok);
				if (!ok && toolEditNodesAction_->isChecked()) {
					toolSelectAction_->setChecked(true);
					preview_->setTool(SvgView::Tool::Select);
					updateToolSettingsDock(SvgView::Tool::Select);
				}
			}
			syncingTransformUi_ = true;
			selWidthSpin_->setEnabled(hasSize);
			selHeightSpin_->setEnabled(hasSize);
			if (lockAspectCheck_) lockAspectCheck_->setEnabled(hasSize);
			if (hasSize) {
				selWidthSpin_->setValue(bounds.width());
				selHeightSpin_->setValue(bounds.height());
			}
			syncingTransformUi_ = false;
		};

		createActions();
		createToolBar();
		createLeftToolBar();
		createTransformDock();
		createToolSettingsDock();
		createOperationsDock();
		createGrblDock();

		preview_->onShapeCreated = [this](const laserapp::SvgShape &shape) {
			addShape(shape);
		};
		preview_->onShapeEdited = [this](int shapeIndex, const laserapp::SvgShape &shape, QString label) {
			if (!structuredDoc_.has_value()) {
				return;
			}
			if (shapeIndex < 0 || shapeIndex >= structuredDoc_->shapes.size()) {
				return;
			}
			auto before = *structuredDoc_;
			auto after = before;
			after.shapes[shapeIndex] = shape;
			undoStack_.push(new ReplaceDocumentCommand(
				before, after, "Shape edited", &structuredDoc_, this));
		};
		
		// Handle dropped images (drag & drop and clipboard paste)
		preview_->onImagesDropped = [this](const QStringList &imagePaths) {
			for (const QString &path : imagePaths) {
				QImageReader reader(path);
				reader.setAutoTransform(true);
				const QImage img = reader.read();
				if (img.isNull()) {
					continue;
				}
				
				laserapp::SvgDocument before = structuredDoc_.value_or(laserapp::SvgDocument());
				laserapp::SvgDocument after = before;
				
				if (!structuredDoc_.has_value()) {
					after = laserapp::SvgDocument();
					after.units = laserapp::DocumentUnits::Millimeters;
					after.width = 100;
					after.height = 100;
				}
				
				// Create a new layer if needed
				if (after.layers.isEmpty()) {
					laserapp::SvgLayer layer;
					layer.name = "Images";
					layer.color = Qt::white;
					after.layers.push_back(layer);
				}
				
				const int parentLayerIndex = std::max(0, activeLayerIndex_);
				if (parentLayerIndex >= after.layers.size()) continue;
				
				const auto &parentLayer = after.layers[parentLayerIndex];
				laserapp::SvgLayer newLayer = parentLayer;
				newLayer.name = uniqueLayerName(after.layers, QString("Image Layer"));
				newLayer.opType = laserapp::LayerOperationType::Engrave;
				newLayer.engraveMode = laserapp::EngraveMode::Fill;
				const int newLayerIndex = after.layers.size();
				after.layers.push_back(newLayer);
				
				// Calculate image size (use DPI if available, otherwise use default 96 DPI)
				int imageDpi = 96;
				const int dpmX = img.dotsPerMeterX();
				const int dpmY = img.dotsPerMeterY();
				if (dpmX > 0 && dpmY > 0) {
					imageDpi = std::max(1, static_cast<int>(std::round((dpmX + dpmY) / 2.0 / 39.3701)));
				}
				const double mmPerPixel = 25.4 / static_cast<double>(imageDpi);
				const double wMm = img.width() * mmPerPixel;
				const double hMm = img.height() * mmPerPixel;
				
				// Create image shape
				laserapp::SvgShape shape;
				shape.type = laserapp::SvgShapeType::Image;
				shape.layerIndex = newLayerIndex;
				shape.x = 50;  // Center roughly in document
				shape.y = 50;
				shape.width = wMm;
				shape.height = hMm;
				
				// Convert image to data URI
				QByteArray imageData;
				{
					QBuffer buffer(&imageData);
					buffer.open(QIODevice::WriteOnly);
					img.save(&buffer, "PNG");
					buffer.close();
				}
				shape.href = dataUriFromImageData(imageData);
				
				after.shapes.push_back(shape);
				
				// Push undo command
				undoStack_.push(new ReplaceDocumentCommand(
					before, after, "Images dropped", &structuredDoc_, this));
			}
		};

		// Handle dropped project files (SVG, DXF, G-code, etc.)
		preview_->onFilesDropped = [this](const QStringList &filePaths) {
			for (const QString &path : filePaths) {
				openFilePath(path);
			}
		};
				this,
				label.trimmed().isEmpty() ? QString("Edit Nodes") : label,
				before,
				after));
		};

		// No user text editing UI, so we don't need debounce on text changes.

		setDirty(false);
		editor_->setPlainText(defaultSvgTemplate());
		refreshPreview();

		// First-run prompt if not set.
		if (!machineTypeWasLoaded_) {
			selectMachineType(true);
		}
	}

	bool openFileAtPath(const QString &path) {
		return openFilePath(path);
	}

protected:
	void closeEvent(QCloseEvent *event) override {
		if (!maybeSave()) {
			event->ignore();
			return;
		}
		event->accept();
	}

private:
	QTextEdit *editor_ = nullptr;
	SvgView *preview_ = nullptr;

	QString currentPath_;
	bool dirty_ = false;
	bool promptFitOnNextPreview_ = false;

	QAction *openAction_ = nullptr;
	QAction *importIntoLayerAction_ = nullptr;
		QAction *importImageIntoLayerAction_ = nullptr;
	QAction *saveAction_ = nullptr;
	QAction *saveAsAction_ = nullptr;
	QAction *exportSvgTextOutlinedAction_ = nullptr;
	QAction *exportGcodeAction_ = nullptr;
	QAction *processJobAction_ = nullptr;
	QAction *selectMachineAction_ = nullptr;
	QAction *zoomInAction_ = nullptr;
	QAction *zoomOutAction_ = nullptr;
	QAction *zoomResetAction_ = nullptr;
	QAction *zoomFitAction_ = nullptr;
	QAction *undoAction_ = nullptr;
	QAction *redoAction_ = nullptr;
	QAction *deleteSelectionAction_ = nullptr;
	QAction *traceImageAction_ = nullptr;
	QAction *offsetSelectionAction_ = nullptr;
	QAction *textOnPathAction_ = nullptr;
	QAction *textToOutlineAction_ = nullptr;
	QAction *snapAction_ = nullptr;
	QAction *snapToObjectsAction_ = nullptr;
	QAction *snapSettingsAction_ = nullptr;
	QAction *toggleToolsBarAction_ = nullptr;
	QAction *toggleLayersDockAction_ = nullptr;
	QAction *toggleOperationsDockAction_ = nullptr;
	QAction *togglePropertiesDockAction_ = nullptr;
	QAction *toggleGrblDockAction_ = nullptr;
	QAction *boolUnionAction_ = nullptr;
	QAction *boolSubtractAction_ = nullptr;
	QAction *boolIntersectAction_ = nullptr;
	QAction *resizeSelectionAction_ = nullptr;
	QAction *resizeDocumentAction_ = nullptr;
	QAction *rotateSelectionAction_ = nullptr;
	QAction *rotate90CwAction_ = nullptr;
	QAction *rotate90CcwAction_ = nullptr;
	QAction *flipHorizontalAction_ = nullptr;
	QAction *flipVerticalAction_ = nullptr;
	QAction *alignLeftAction_ = nullptr;
	QAction *alignHCenterAction_ = nullptr;
	QAction *alignRightAction_ = nullptr;
	QAction *alignTopAction_ = nullptr;
	QAction *alignVCenterAction_ = nullptr;
	QAction *alignBottomAction_ = nullptr;
	QAction *distributeHAction_ = nullptr;
	QAction *distributeVAction_ = nullptr;
	QAction *toolSelectAction_ = nullptr;
	QAction *toolEditNodesAction_ = nullptr;
	QAction *toolMeasureAction_ = nullptr;
	QAction *toolRectAction_ = nullptr;
	QAction *toolCircleAction_ = nullptr;
	QAction *toolLineAction_ = nullptr;
	QAction *toolPencilAction_ = nullptr;
	QAction *toolTextAction_ = nullptr;
	QAction *toolOffsetAction_ = nullptr;
	QAction *toolTraceAction_ = nullptr;
	QAction *toolImageToolsAction_ = nullptr;
	QToolBar *leftToolsBar_ = nullptr;
	ToolPaletteWidget *toolPalette_ = nullptr;
	QLabel *machineStatusLabel_ = nullptr;
	QLabel *docStatusLabel_ = nullptr;
	QLabel *zoomStatusLabel_ = nullptr;
	QLabel *cursorStatusLabel_ = nullptr;
	QLabel *selectionStatusLabel_ = nullptr;
	QLabel *snapStatusLabel_ = nullptr;
	QLabel *gridStatusLabel_ = nullptr;
	QLabel *materialLibraryStatusLabel_ = nullptr;
	QLabel *rasterToolsStatusLabel_ = nullptr;
	QLabel *cameraStatusChip_ = nullptr;
	QMenu *recentFilesMenu_ = nullptr;
	QLabel *measureStatusLabel_ = nullptr;
	QLabel *editNodesStatusLabel_ = nullptr;
	QDockWidget *transformDock_ = nullptr;
	QDockWidget *toolSettingsDock_ = nullptr;
	QStackedWidget *toolSettingsStack_ = nullptr;
	QWidget *toolSettingsPageMeasure_ = nullptr;
	QWidget *toolSettingsPageEditNodes_ = nullptr;
	QWidget *toolSettingsPageRect_ = nullptr;
	QWidget *toolSettingsPageCircle_ = nullptr;
	QWidget *toolSettingsPageLine_ = nullptr;
	QWidget *toolSettingsPagePencil_ = nullptr;
	QWidget *toolSettingsPageText_ = nullptr;
	QLabel *selectionInfoLabel_ = nullptr;
	QPushButton *traceSelectedImageButton_ = nullptr;
	bool showPropertiesPanel_ = true;
	QDoubleSpinBox *selWidthSpin_ = nullptr;
	QDoubleSpinBox *selHeightSpin_ = nullptr;
	QCheckBox *lockAspectCheck_ = nullptr;
	bool syncingTransformUi_ = false;
	QVector<int> lastSelectionIndices_;
	QRectF lastSelectionBounds_;
	QDockWidget *layersDock_ = nullptr;
	QListWidget *layersList_ = nullptr;
	QAbstractButton *addLayerButton_ = nullptr;
	QAbstractButton *deleteLayerButton_ = nullptr;
	QAbstractButton *moveToLayerButton_ = nullptr;
	QAbstractButton *moveToNextLayerButton_ = nullptr;
	int activeLayerIndex_ = 0;
	QDockWidget *operationsDock_ = nullptr;
	QTableWidget *operationsTable_ = nullptr;
	bool syncingOperationsUi_ = false;
	// When true, the layers UI is being programmatically updated and should not
	// trigger rowsMoved handling.
	bool syncingLayersUi_ = false;
	QDockWidget *grblDock_ = nullptr;
	QComboBox *grblPortCombo_ = nullptr;
	QComboBox *grblBaudCombo_ = nullptr;
	QCheckBox *grblAssertDtrCheck_ = nullptr;
	QCheckBox *grblUseJJogCheck_ = nullptr;
	QPushButton *grblRefreshPortsButton_ = nullptr;
	QPushButton *grblConnectButton_ = nullptr;
	QPushButton *grblDisconnectButton_ = nullptr;
	QPushButton *grblUnlockButton_ = nullptr;
	QPushButton *grblHomeButton_ = nullptr;
	QPushButton *grblInfoButton_ = nullptr;
	QPushButton *grblSendDocButton_ = nullptr;
	QPushButton *grblCancelSendButton_ = nullptr;
	QComboBox *grblJogStepCombo_ = nullptr;
	QSpinBox *grblJogFeedSpin_ = nullptr;
	QPushButton *grblJogXNegButton_ = nullptr;
	QPushButton *grblJogXPosButton_ = nullptr;
	QPushButton *grblJogYNegButton_ = nullptr;
	QPushButton *grblJogYPosButton_ = nullptr;
	QPushButton *grblJogZNegButton_ = nullptr;
	QPushButton *grblJogZPosButton_ = nullptr;
	QLabel *grblProgressLabel_ = nullptr;
	QTextBrowser *grblLog_ = nullptr;
	laserapp::GrblController grbl_{this};
	laserapp::MachineType machineType_ = laserapp::MachineType::GrblLaser;
	bool machineTypeWasLoaded_ = true;
	laserapp::GcodeSettings lastGcodeSettings_{};

	QUndoStack undoStack_;
	std::optional<laserapp::SvgDocument> structuredDoc_;
	bool applyingText_ = false;
	bool snapEnabled_ = false;
	bool snapToObjectsEnabled_ = false;
	double snapDistanceMm_ = 0.5;
	double toolStrokeWidthMm_ = 1.0;
	double toolPencilPointSpacingMm_ = 0.25;
	double toolPencilSimplifyMm_ = 0.15;
	double toolPencilCloseDistanceMm_ = 0.5;
	double toolTextFontSize_ = 24.0;
	QVector<int> pendingReselectIndices_;

	enum class BooleanOp {
		Union,
		Subtract,
		Intersect,
	};

	static QString defaultSvgTemplate() {
		return QString::fromUtf8(
			"<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"400mm\" height=\"400mm\" viewBox=\"0 0 400 400\">\n"
			"</svg>\n");
	}

	QRectF workAreaRect() const { return QRectF(0, 0, lastGcodeSettings_.canvasWidthMm, lastGcodeSettings_.canvasHeightMm); }

	QRectF documentBoundsInScene(const laserapp::SvgDocument &doc) const {
		QRectF bounds;
		bool any = false;
		for (const auto &s : doc.shapes) {
			const QRectF b = shapeToScenePath(s).boundingRect();
			if (!b.isValid() || b.isEmpty()) {
				continue;
			}
			bounds = any ? (bounds | b) : b;
			any = true;
		}
		return bounds;
	}

	static void splitToTranslateAndAffine(const QTransform &m, QPointF &outTranslate, QTransform &outAffine) {
		outTranslate = QPointF(m.dx(), m.dy());
		outAffine = m;
		outAffine.setMatrix(
			outAffine.m11(), outAffine.m12(), outAffine.m13(),
			outAffine.m21(), outAffine.m22(), outAffine.m23(),
			0.0, 0.0, outAffine.m33());
	}

	void applyGlobalTransformToDocument(laserapp::SvgDocument &doc, const QTransform &t) {
		for (auto &shape : doc.shapes) {
			QTransform old;
			old.translate(shape.translate.x(), shape.translate.y());
			old = old * shape.transform;
			const QTransform m = t * old;
			splitToTranslateAndAffine(m, shape.translate, shape.transform);
		}
	}

	bool maybePromptScaleToFitWorkspace(laserapp::SvgDocument &doc, const QString &title) {
		const QRectF b = documentBoundsInScene(doc);
		if (!b.isValid() || b.isEmpty()) {
			return false;
		}
		const QRectF work = workAreaRect();
		const QRectF target = work.adjusted(
			kWorkAreaMarginMm,
			kWorkAreaMarginMm,
			-kWorkAreaMarginMm,
			-kWorkAreaMarginMm);
		const qreal eps = 1e-6;
		const QRectF workEps = work.adjusted(-eps, -eps, eps, eps);
		const bool exceeds = (b.width() > work.width() + eps) || (b.height() > work.height() + eps) || !workEps.contains(b);
		if (!exceeds) {
			return false;
		}
		const auto res = QMessageBox::question(
			this,
			title,
			QString("Artwork is outside the %1mm x %2mm workspace.\n\nResize to fit workspace?")
				.arg(QString::number(workAreaRect().width(), 'g', 12))
				.arg(QString::number(workAreaRect().height(), 'g', 12)),
			QMessageBox::Yes | QMessageBox::No,
			QMessageBox::Yes);
		if (res != QMessageBox::Yes) {
			return false;
		}
		const qreal s = qMin(target.width() / b.width(), target.height() / b.height());
		QTransform t;
		t.translate(-b.left(), -b.top());
		t.scale(s, s);
		const QRectF b2 = t.mapRect(b);
		const QPointF delta = target.center() - b2.center();
		t = QTransform::fromTranslate(delta.x(), delta.y()) * t;
		applyGlobalTransformToDocument(doc, t);
		if (statusBar()) {
			statusBar()->showMessage(
					QString("Scaled artwork to fit %1mm x %2mm workspace.")
						.arg(QString::number(workAreaRect().width(), 'g', 12))
						.arg(QString::number(workAreaRect().height(), 'g', 12)),
				2500);
		}
		return true;
	}

	QPointF clampTranslateToWorkspace(int shapeIndex, const QPointF &desired) const {
		if (!structuredDoc_.has_value() || shapeIndex < 0 || shapeIndex >= structuredDoc_->shapes.size()) {
			return desired;
		}
		laserapp::SvgShape s = structuredDoc_->shapes[shapeIndex];
		s.translate = desired;
		const QRectF b = shapeToScenePath(s).boundingRect();
		if (!b.isValid() || b.isEmpty()) {
			return desired;
		}
		const QRectF target = workAreaRect();
		qreal dx = 0.0;
		qreal dy = 0.0;
		if (b.left() < target.left()) {
			dx = target.left() - b.left();
		} else if (b.right() > target.right()) {
			dx = target.right() - b.right();
		}
		if (b.top() < target.top()) {
			dy = target.top() - b.top();
		} else if (b.bottom() > target.bottom()) {
			dy = target.bottom() - b.bottom();
		}
		return desired + QPointF(dx, dy);
	}

	static QString machineTypeToString(laserapp::MachineType t) {
		switch (t) {
			case laserapp::MachineType::GrblLaser:
				return "grbl_laser";
			case laserapp::MachineType::GrblSpindle:
				return "grbl_spindle";
			case laserapp::MachineType::GrblBlade:
				return "grbl_blade";
			case laserapp::MachineType::RuidaDsp:
				return "ruida_dsp";
			case laserapp::MachineType::Moshiboard:
				return "moshiboard";
			case laserapp::MachineType::NewlyDraw:
				return "newly_draw";
			case laserapp::MachineType::K40:
				return "k40";
			case laserapp::MachineType::GalvoEzcad:
				return "galvo_ezcad";
			case laserapp::MachineType::Smoothie:
				return "smoothie";
			case laserapp::MachineType::Industrial:
				return "industrial";
		}
		return "grbl_laser";
	}

	static laserapp::MachineType machineTypeFromString(const QString &s) {
		const QString v = s.trimmed().toLower();
		if (v == "grbl_spindle") return laserapp::MachineType::GrblSpindle;
		if (v == "grbl_blade") return laserapp::MachineType::GrblBlade;
		if (v == "ruida_dsp") return laserapp::MachineType::RuidaDsp;
		if (v == "moshiboard") return laserapp::MachineType::Moshiboard;
		if (v == "newly_draw") return laserapp::MachineType::NewlyDraw;
		if (v == "k40") return laserapp::MachineType::K40;
		if (v == "galvo_ezcad") return laserapp::MachineType::GalvoEzcad;
		if (v == "smoothie") return laserapp::MachineType::Smoothie;
		if (v == "industrial") return laserapp::MachineType::Industrial;
		return laserapp::MachineType::GrblLaser;
	}

	static QString machineTypeDisplayName(laserapp::MachineType t) {
		switch (t) {
			case laserapp::MachineType::GrblLaser:
				return "GRBL Laser";
			case laserapp::MachineType::GrblSpindle:
				return "GRBL Spindle (CNC)";
			case laserapp::MachineType::GrblBlade:
				return "GRBL Blade (Drag Knife)";
			case laserapp::MachineType::RuidaDsp:
				return "Ruida DSP (CO2)";
			case laserapp::MachineType::Moshiboard:
				return "Moshiboard (CO2)";
			case laserapp::MachineType::NewlyDraw:
				return "NewlyDraw / RayLaser (CO2)";
			case laserapp::MachineType::K40:
				return "K40 / Lihuiyu M2/M3";
			case laserapp::MachineType::GalvoEzcad:
				return "Galvo / EZCAD (Fiber)";
			case laserapp::MachineType::Smoothie:
				return "Smoothie / RepRap";
			case laserapp::MachineType::Industrial:
				return "Industrial (Modbus TCP)";
		}
		return "GRBL Laser";
	}

	void applyMachinePreset(laserapp::MachineType t) {
		machineType_ = t;
		lastGcodeSettings_.machineType = t;
		// Defaults tuned for typical GRBL setups; user can override in settings dialog.
		lastGcodeSettings_.mmPerSvgUnit = 1.0;
		lastGcodeSettings_.invertY = true;
		lastGcodeSettings_.useAbsolute = true;
		lastGcodeSettings_.simplifyEpsilon = 0.0;
		lastGcodeSettings_.circleSegments = 72;
		if (t == laserapp::MachineType::GrblLaser) {
			lastGcodeSettings_.feedRateMmPerMin = 800.0;
			lastGcodeSettings_.rapidRateMmPerMin = 3000.0;
			lastGcodeSettings_.powerS = 1000;
			lastGcodeSettings_.useM4DynamicPower = false;
		} else if (t == laserapp::MachineType::GrblSpindle) {
			lastGcodeSettings_.feedRateMmPerMin = 600.0;
			lastGcodeSettings_.rapidRateMmPerMin = 1500.0;
			lastGcodeSettings_.powerS = 12000;
			lastGcodeSettings_.useM4DynamicPower = false;
		} else {
			lastGcodeSettings_.feedRateMmPerMin = 1200.0;
			lastGcodeSettings_.rapidRateMmPerMin = 3000.0;
			lastGcodeSettings_.powerS = 0;
			lastGcodeSettings_.useM4DynamicPower = false;
		}
		updateMachineUi();
	}

	void updateMachineUi() {
		setWindowTitle(QString("LaserApp - SVG Editor (%1)").arg(machineTypeDisplayName(machineType_)));
		if (grblSendDocButton_) {
			grblSendDocButton_->setText(QString("Send Current (%1)").arg(machineTypeDisplayName(machineType_)));
		}
		if (preview_) {
			preview_->setWorkAreaRect(QRectF(0, 0, lastGcodeSettings_.canvasWidthMm, lastGcodeSettings_.canvasHeightMm));
		}
		// Baud defaults are commonly 115200 for GRBL, but keep list as-is.
	}

	void saveMachineType() {
		QSettings s("LaserApp", "LaserApp");
		s.setValue("machine/type", machineTypeToString(machineType_));
		s.setValue("machine/canvasWidthMm", lastGcodeSettings_.canvasWidthMm);
		s.setValue("machine/canvasHeightMm", lastGcodeSettings_.canvasHeightMm);
		s.setValue("machine/beamWidthMm", lastGcodeSettings_.beamWidthMm);
		s.setValue("machine/kerfWidthMm", lastGcodeSettings_.kerfWidthMm);
		s.setValue("machine/kerfMode", int(lastGcodeSettings_.kerfMode));
	}

	void loadMachineType() {
		QSettings s("LaserApp", "LaserApp");
		if (!s.contains("machine/type")) {
			machineTypeWasLoaded_ = false;
			applyMachinePreset(laserapp::MachineType::GrblLaser);
			return;
		}
		// Machine details are optional (older settings files won't have them).
		lastGcodeSettings_.canvasWidthMm = s.value("machine/canvasWidthMm", lastGcodeSettings_.canvasWidthMm).toDouble();
		lastGcodeSettings_.canvasHeightMm = s.value("machine/canvasHeightMm", lastGcodeSettings_.canvasHeightMm).toDouble();
		lastGcodeSettings_.beamWidthMm = s.value("machine/beamWidthMm", lastGcodeSettings_.beamWidthMm).toDouble();
		lastGcodeSettings_.kerfWidthMm = s.value("machine/kerfWidthMm", lastGcodeSettings_.kerfWidthMm).toDouble();
		lastGcodeSettings_.kerfMode = laserapp::KerfMode(s.value("machine/kerfMode", int(lastGcodeSettings_.kerfMode)).toInt());
		machineTypeWasLoaded_ = true;
		applyMachinePreset(machineTypeFromString(s.value("machine/type").toString()));
	}

	void selectMachineType(bool forceDialog) {
		QDialog dlg(this);
		dlg.setWindowTitle("Select Machine Type");
		auto *layout = new QVBoxLayout(&dlg);
		layout->setContentsMargins(10, 10, 10, 10);
		layout->setSpacing(10);

		auto *combo = new QComboBox(&dlg);
		combo->addItem(machineTypeDisplayName(laserapp::MachineType::GrblLaser), machineTypeToString(laserapp::MachineType::GrblLaser));
		combo->addItem(machineTypeDisplayName(laserapp::MachineType::GrblSpindle), machineTypeToString(laserapp::MachineType::GrblSpindle));
		const int idx = combo->findData(machineTypeToString(machineType_));
		if (idx >= 0) {
			combo->setCurrentIndex(idx);
		}

		layout->addWidget(new QLabel("Machine type:", &dlg));
		layout->addWidget(combo);

		auto *detailsGroup = new QGroupBox("Machine Details", &dlg);
		auto *form = new QFormLayout(detailsGroup);
		form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

		auto *canvasW = new QDoubleSpinBox(&dlg);
		canvasW->setDecimals(1);
		canvasW->setRange(10.0, 100000.0);
		canvasW->setSuffix(" mm");
		canvasW->setValue(lastGcodeSettings_.canvasWidthMm);
		form->addRow("Canvas width", canvasW);

		auto *canvasH = new QDoubleSpinBox(&dlg);
		canvasH->setDecimals(1);
		canvasH->setRange(10.0, 100000.0);
		canvasH->setSuffix(" mm");
		canvasH->setValue(lastGcodeSettings_.canvasHeightMm);
		form->addRow("Canvas height", canvasH);

		auto *beamW = new QDoubleSpinBox(&dlg);
		beamW->setDecimals(3);
		beamW->setRange(0.001, 50.0);
		beamW->setSuffix(" mm");
		beamW->setValue(lastGcodeSettings_.beamWidthMm);
		form->addRow("Beam width", beamW);

		auto *kerfW = new QDoubleSpinBox(&dlg);
		kerfW->setDecimals(3);
		kerfW->setRange(0.0, 50.0);
		kerfW->setSuffix(" mm");
		kerfW->setValue(lastGcodeSettings_.kerfWidthMm);
		form->addRow("Kerf width", kerfW);

		auto *kerfMode = new QComboBox(&dlg);
		kerfMode->addItems({"On path", "Inside", "Outside"});
		kerfMode->setCurrentIndex(int(lastGcodeSettings_.kerfMode));
		form->addRow("Kerf mode", kerfMode);

		layout->addWidget(detailsGroup);

		auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
		layout->addWidget(buttons);
		QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
		QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

		if (!forceDialog) {
			// Allow cancel.
			if (dlg.exec() != QDialog::Accepted) {
				return;
			}
		} else {
			// Force a selection on first run.
			if (dlg.exec() != QDialog::Accepted) {
				return;
			}
		}

		const laserapp::MachineType selected = machineTypeFromString(combo->currentData().toString());
		applyMachinePreset(selected);
		lastGcodeSettings_.canvasWidthMm = std::max(10.0, canvasW->value());
		lastGcodeSettings_.canvasHeightMm = std::max(10.0, canvasH->value());
		lastGcodeSettings_.beamWidthMm = std::max(0.001, beamW->value());
		lastGcodeSettings_.kerfWidthMm = std::max(0.0, kerfW->value());
		lastGcodeSettings_.kerfMode = laserapp::KerfMode(kerfMode->currentIndex());
		saveMachineType();
		statusBar()->showMessage(QString("Machine set to %1").arg(machineTypeDisplayName(machineType_)), 2000);
	}

	bool promptGcodeSettings(laserapp::GcodeSettings &settings) {
		QDialog dlg(this);
		dlg.setWindowTitle("G-code Settings (GRBL)");
		auto *form = new QFormLayout(&dlg);
		form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

		auto *mmPerUnit = new QDoubleSpinBox(&dlg);
		mmPerUnit->setDecimals(6);
		mmPerUnit->setRange(0.000001, 10000.0);
		mmPerUnit->setValue(settings.mmPerSvgUnit);
		form->addRow("mm per SVG unit", mmPerUnit);

		auto *feed = new QDoubleSpinBox(&dlg);
		feed->setDecimals(1);
		feed->setRange(1.0, 50000.0);
		feed->setValue(settings.feedRateMmPerMin);
		form->addRow("Feed (mm/min)", feed);

		auto *rapid = new QDoubleSpinBox(&dlg);
		rapid->setDecimals(1);
		rapid->setRange(1.0, 50000.0);
		rapid->setValue(settings.rapidRateMmPerMin);
		form->addRow("Rapid (mm/min)", rapid);

		auto *power = new QSpinBox(&dlg);
		power->setRange(0, 100000);
		power->setValue(settings.powerS);
		form->addRow(settings.machineType == laserapp::MachineType::GrblLaser ? "Laser power S" : "Spindle speed S", power);

		auto *m4 = new QCheckBox("Use M4 (dynamic power)", &dlg);
		m4->setChecked(settings.useM4DynamicPower);
		m4->setEnabled(settings.machineType == laserapp::MachineType::GrblLaser);
		form->addRow("", m4);

		auto *invertY = new QCheckBox("Invert Y (SVG down -> machine up)", &dlg);
		invertY->setChecked(settings.invertY);
		form->addRow("", invertY);

		auto *circleSeg = new QSpinBox(&dlg);
		circleSeg->setRange(12, 720);
		circleSeg->setValue(settings.circleSegments);
		form->addRow("Circle segments", circleSeg);

		auto *simp = new QDoubleSpinBox(&dlg);
		simp->setDecimals(4);
		simp->setRange(0.0, 100.0);
		simp->setValue(settings.simplifyEpsilon);
		form->addRow("Simplify (mm)", simp);

		auto *optOrder = new QCheckBox("Optimize path order (reduce travel)", &dlg);
		optOrder->setChecked(settings.optimizePathOrder);
		form->addRow("", optOrder);

		auto *maxOnSec = new QDoubleSpinBox(&dlg);
		maxOnSec->setDecimals(1);
		maxOnSec->setRange(0.0, 36000.0);
		maxOnSec->setSingleStep(1.0);
		maxOnSec->setSuffix(" s");
		maxOnSec->setValue(settings.maxContinuousLaserOnSec);
		form->addRow("Max continuous laser-on", maxOnSec);

		// Raster (images)
		auto *rasterDpi = new QSpinBox(&dlg);
		rasterDpi->setRange(50, 2000);
		rasterDpi->setValue(settings.rasterDpi);
		rasterDpi->setSuffix(" DPI");
		form->addRow("Raster DPI", rasterDpi);

		auto *rasterLevels = new QSpinBox(&dlg);
		rasterLevels->setRange(2, 256);
		rasterLevels->setValue(settings.rasterPowerLevels);
		form->addRow("Raster power levels", rasterLevels);

		auto *rasterInvert = new QCheckBox("Invert raster (white burns)", &dlg);
		rasterInvert->setChecked(settings.rasterInvert);
		form->addRow("", rasterInvert);

		auto *rasterOverScan = new QDoubleSpinBox(&dlg);
		rasterOverScan->setDecimals(3);
		rasterOverScan->setRange(0.0, 50.0);
		rasterOverScan->setSingleStep(0.1);
		rasterOverScan->setSuffix(" mm");
		rasterOverScan->setValue(settings.rasterOverScanMm);
		form->addRow("Raster overscan (mm)", rasterOverScan);

		auto *fillAngle = new QDoubleSpinBox(&dlg);
		fillAngle->setDecimals(1);
		fillAngle->setRange(-180.0, 180.0);
		fillAngle->setSingleStep(5.0);
		fillAngle->setSuffix("°");
		fillAngle->setValue(settings.fillScanAngleDeg);
		form->addRow("Fill scan angle (deg)", fillAngle);

		auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
		form->addRow(buttons);
		QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
		QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

		if (dlg.exec() != QDialog::Accepted) {
			return false;
		}
		settings.mmPerSvgUnit = mmPerUnit->value();
		settings.feedRateMmPerMin = feed->value();
		settings.rapidRateMmPerMin = rapid->value();
		settings.powerS = power->value();
		settings.useM4DynamicPower = m4->isChecked();
		settings.invertY = invertY->isChecked();
		settings.circleSegments = circleSeg->value();
		settings.simplifyEpsilon = simp->value();
		settings.optimizePathOrder = optOrder->isChecked();
		settings.maxContinuousLaserOnSec = maxOnSec->value();
		settings.rasterDpi = rasterDpi->value();
		settings.rasterPowerLevels = rasterLevels->value();
		settings.rasterInvert = rasterInvert->isChecked();
		settings.rasterOverScanMm = rasterOverScan->value();
		settings.fillScanAngleDeg = fillAngle->value();
		return true;
	}

	static QStringList splitWsComma(const QString &s) {
		QString tmp = s;
		tmp.replace(',', ' ');
		QStringList parts;
		QString token;
		token.reserve(tmp.size());
		for (QChar ch : tmp) {
			if (ch.isSpace()) {
				if (!token.isEmpty()) {
					parts.push_back(token);
					token.clear();
				}
			} else {
				token.append(ch);
			}
		}
		if (!token.isEmpty()) {
			parts.push_back(token);
		}
		return parts;
	}

	static bool tryParseViewBoxRect(const QString &viewBox, QRectF &out) {
		const QStringList parts = splitWsComma(viewBox.trimmed());
		if (parts.size() != 4) {
			return false;
		}
		bool ok0 = false, ok1 = false, ok2 = false, ok3 = false;
		const double minX = parts[0].toDouble(&ok0);
		const double minY = parts[1].toDouble(&ok1);
		const double w = parts[2].toDouble(&ok2);
		const double h = parts[3].toDouble(&ok3);
		if (!(ok0 && ok1 && ok2 && ok3) || w <= 0.0 || h <= 0.0) {
			return false;
		}
		out = QRectF(minX, minY, w, h);
		return true;
	}

	static void applyTransformToShape(laserapp::SvgShape &shape, const QTransform &t) {
		// Delegate to the misc_helpers implementation
		::misc_helpers::applyTransformToShape(shape, t);
	}

	void commitSelectionTransform(const QVector<int> &indices, const QTransform &t, const QString &label) {
		if (!structuredDoc_.has_value() || indices.isEmpty() || t.isIdentity()) {
			return;
		}
		laserapp::SvgDocument before = *structuredDoc_;
		laserapp::SvgDocument after = *structuredDoc_;
		for (int idx : indices) {
			if (idx < 0 || idx >= after.shapes.size()) {
				continue;
			}
			applyTransformToShape(after.shapes[idx], t);
		}
		pendingReselectIndices_ = indices;
		undoStack_.push(new ReplaceDocumentCommand(this, label, before, after));
	}

	void commitTextBend(int shapeIndex, QPointF baseline, bool hasCenter, QPointF center, double arcRadius, const QString &label) {
		if (!structuredDoc_.has_value()) {
			return;
		}
		if (shapeIndex < 0 || shapeIndex >= structuredDoc_->shapes.size()) {
			return;
		}
		if (structuredDoc_->shapes[shapeIndex].type != laserapp::SvgShapeType::Text) {
			return;
		}
		laserapp::SvgDocument before = *structuredDoc_;
		laserapp::SvgDocument after = *structuredDoc_;
		after.shapes[shapeIndex].p1 = baseline;
		after.shapes[shapeIndex].textArcRadius = arcRadius;
		after.shapes[shapeIndex].hasTextArcCenter = hasCenter;
		after.shapes[shapeIndex].textArcCenter = center;
		pendingReselectIndices_.clear();
		pendingReselectIndices_.push_back(shapeIndex);
		undoStack_.push(new ReplaceDocumentCommand(this, label, before, after));
	}

	void deleteSelection() {
		if (!structuredDoc_.has_value() || !preview_->isStructuredMode()) {
			statusBar()->showMessage("Delete requires structured edit (simple SVG).", 2500);
			return;
		}
		// Avoid hijacking Delete while typing in spinboxes/line edits.
		if (auto *fw = QApplication::focusWidget(); fw && fw->inherits("QLineEdit")) {
			return;
		}
		QVector<int> selected = preview_->selectedShapeIndices();
		if (selected.isEmpty()) {
			statusBar()->showMessage("Select one or more shapes first.", 2000);
			return;
		}
		std::sort(selected.begin(), selected.end());
		selected.erase(std::unique(selected.begin(), selected.end()), selected.end());
		laserapp::SvgDocument before = *structuredDoc_;
		laserapp::SvgDocument after = *structuredDoc_;
		// Remove from back to front to preserve indices.
		for (int i = selected.size() - 1; i >= 0; --i) {
			const int idx = selected[i];
			if (idx < 0 || idx >= after.shapes.size()) {
				continue;
			}
			after.shapes.removeAt(idx);
		}
		pendingReselectIndices_.clear();
		undoStack_.push(new ReplaceDocumentCommand(this, "Delete", before, after));
		statusBar()->showMessage("Deleted selection.", 2000);
	}

	bool selectionBounds(const QVector<int> &selected, QRectF &outBounds) const {
		if (!structuredDoc_.has_value()) {
			return false;
		}
		QRectF bounds;
		bool any = false;
		for (int idx : selected) {
			if (idx < 0 || idx >= structuredDoc_->shapes.size()) {
				continue;
			}
			const QRectF b = shapeToScenePath(structuredDoc_->shapes[idx]).boundingRect();
			if (!b.isValid() || b.isEmpty()) {
				continue;
			}
			bounds = any ? (bounds | b) : b;
			any = true;
		}
		if (!any || bounds.width() <= 0.0 || bounds.height() <= 0.0) {
			return false;
		}
		outBounds = bounds;
		return true;
	}

	void resizeSelection() {
		if (!structuredDoc_.has_value() || !preview_->isStructuredMode()) {
			statusBar()->showMessage("Resize requires structured edit (simple SVG).", 2500);
			return;
		}

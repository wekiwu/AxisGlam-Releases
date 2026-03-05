#include "pch.h"
#include "mainwindow.h"
#include "canvas_3d_widget.h"
#include "license_manager.h"
#include "shape_library_panel.h"
#include "asset_library_panel.h"
#include "cloud_library_client.h"
#include "canvas_compartment_manager.h"
#include "canvas_compartment.h"
#include "layer_toolbar_compartment.h"
#include "advanced_layer_properties_compartment.h"
#include "materials_library_compartment.h"
#include "machine_manager_compartment.h"
#include "machine_library_compartment.h"
#include "discovered_machines_compartment.h"
#include "machine_editor_compartment.h"
#include "ai_tools_compartment.h"
#include "machine_control_compartment.h"
#include "cam_compartment.h"
#include "monitoring_dashboard.h"
#include "remote_monitor_compartment.h"
#include "remote_monitor_server.h"
#include "fleet_manager.h"
#include "fleet_dashboard_compartment.h"
#include "production_batch.h"
#include "production_compartment.h"
#include "barcode_scanner.h"
#include "fleet_job_router.h"
#include "fleet_job_router_compartment.h"
#include "automation_pipeline.h"
#include "automation_compartment.h"
#include "probe_compartment.h"
#include "tool_library_compartment.h"
#include "work_offset_compartment.h"
#include "height_map_compartment.h"
#include "height_map_scanner.h"
#include "height_map_overlay.h"
#include "penbox.h"
#include "sensor_manager.h"
#include "menu_compartment.h"
#include "raster_toolchain.h"
#include "mesh_import.h"
#include "design_3d_dock.h"
#include "svg_view.h"
#include "icons_helpers.h"
#include "slider_helpers.h"
#include "generator_ui_helpers.h"
#include "misc_helpers.h"
#include "compartment_style.h"
#include <QLabel>
#include <QGroupBox>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QComboBox>
#include <QPushButton>
#include <QCheckBox>
#include <QSettings>
#include <QGraphicsDropShadowEffect>
#include <QStatusBar>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QStandardPaths>
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QDateTime>

void MainWindow::createToolCompartments() {
		// Tool compartment overlay – floats on top of left side of canvas
		leftToolCompartmentContainer_ = new QWidget(canvasContainer_);
		leftToolCompartmentContainer_->setObjectName(QStringLiteral("ToolCompartmentOverlay"));
		leftToolCompartmentContainer_->setAttribute(Qt::WA_StyledBackground, true);
		leftToolCompartmentContainer_->setStyleSheet(QStringLiteral(
			"QWidget#ToolCompartmentOverlay {"
			"  background: qlineargradient(x1:0, y1:0, x2:0, y2:1,"
			"    stop:0 rgba(14, 18, 28, 0.92), stop:0.5 rgba(10, 14, 22, 0.90),"
			"    stop:1 rgba(8, 10, 18, 0.88));"
			"  border: 1px solid rgba(64, 180, 255, 0.16);"
			"  border-top: 1px solid rgba(100, 200, 255, 0.22);"
			"  border-radius: 10px;"
			"}"));
		
		const int kCompartmentWidth = compartment_style::kCompartmentWidth;
		leftToolCompartmentContainer_->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
		leftToolCompartmentContainer_->setFixedWidth(kCompartmentWidth);
		
		// Add shadow effect - subtle blue glow
		{
			auto *shadow = new QGraphicsDropShadowEffect(leftToolCompartmentContainer_);
			shadow->setBlurRadius(compartment_style::kShadowBlurRadius);
			shadow->setColor(QColor(20, 100, 200, 60));
			shadow->setOffset(compartment_style::kShadowOffsetX,
			                  compartment_style::kShadowOffsetY);
			leftToolCompartmentContainer_->setGraphicsEffect(shadow);
		}
		
		auto *containerLayout = new QVBoxLayout(leftToolCompartmentContainer_);
		containerLayout->setContentsMargins(4, 6, 4, 6);
		containerLayout->setSpacing(compartment_style::kSpacing);
		
		// Stacked widget holds all compartments
		leftToolCompartmentStack_ = new QStackedWidget(leftToolCompartmentContainer_);
		leftToolCompartmentStack_->setStyleSheet("QStackedWidget { background: transparent; }");
		containerLayout->addWidget(leftToolCompartmentStack_);
		
		// Create all compartments
		createDefaultCompartment();
		createRasterCompartment();
		
		// Setup slide animation
		compartmentSlideAnim_ = new QPropertyAnimation(leftToolCompartmentStack_, "currentIndex", this);
		compartmentSlideAnim_->setDuration(250);
		compartmentSlideAnim_->setEasingCurve(QEasingCurve::OutCubic);
		
		currentCompartmentIndex_ = Default;
		leftToolCompartmentStack_->setCurrentIndex(Default);
		
		// Float over canvas at (1,1) with left/top alignment - not (0,0) which stretches ruler column
		if (auto *cGrid = qobject_cast<QGridLayout*>(canvasContainer_->layout())) {
			cGrid->addWidget(leftToolCompartmentContainer_, 1, 1, Qt::AlignLeft | Qt::AlignTop);
		}
		
		leftToolCompartmentContainer_->setVisible(true);

		// Hide the old left tools bar since the compartment replaces it
		if (leftToolsBar_) leftToolsBar_->setVisible(false);
		leftToolCompartmentContainer_->raise();
		
		if (aiToolsCompartment_) aiToolsCompartment_->setVisible(false);
		updateToolCompartmentForSelection();
	}

void MainWindow:: createLayerToolbarCompartment() {
		// Create the layer toolbar as a floating overlay compartment
		layerToolbarCompartment_ = new LayerToolbarCompartment(canvasContainer_);
		layerToolbarCompartment_->setProperty("compartmentIgnoreDismiss", true);
		// Set initial position before registration (will be overridden by saved state if it exists)
		layerToolbarCompartment_->move(921, 24);
		
		// Register with compartment manager
		if (compartmentManager_) {
#ifndef Q_OS_ANDROID
			compartmentManager_->registerCompartment("LayerToolbar", layerToolbarCompartment_, 45);
			compartmentManager_->setCompartmentDefaultPosition("LayerToolbar", QPointF(921, 24));
#endif
		}
		
		// Keep floating; position when shown
		
		layerToolbarCompartment_->setVisible(false);  // Hidden by default
		layerToolbarCompartment_->raise();
		
		// Wire up compartment controls to update the document (same handlers as toolbar)
		auto updateDocFromCompartment = [this]() {
			if (syncingLayerBasicUi_ || !structuredDoc_.has_value()) return;
			const int idx = qBound(0, activeLayerIndex_, structuredDoc_->layers.size() - 1);
			if (idx < 0 || idx >= structuredDoc_->layers.size()) return;
		};
		
		// Name changes
		auto *nameEdit = layerToolbarCompartment_->nameEdit();
		connect(nameEdit, &QLineEdit::editingFinished, this, [this, nameEdit]() {
			if (syncingLayerBasicUi_ || !structuredDoc_.has_value()) return;
			const int idx = qBound(0, activeLayerIndex_, structuredDoc_->layers.size() - 1);
			if (idx >= 0 && idx < structuredDoc_->layers.size()) {
				structuredDoc_->layers[idx].name = nameEdit->text();
				// Also update toolbar for consistency
				if (layerPropsToolbarName_) layerPropsToolbarName_->setText(nameEdit->text());
				keepLayerPropsOnSelectionChange_ = true;  // Keep layer properties open during edit
				applyDocument(*structuredDoc_, true);
				syncLayersUiFromDoc();
			}
		});
		
		// Type changes
		auto *typeCombo = layerToolbarCompartment_->typeCombo();
		connect(typeCombo, QOverload<int>::of(&QComboBox::activated), this, [this, typeCombo](int) {
			if (syncingLayerBasicUi_ || !structuredDoc_.has_value()) return;
			const int idx = qBound(0, activeLayerIndex_, structuredDoc_->layers.size() - 1);
			if (idx >= 0 && idx < structuredDoc_->layers.size()) {
				structuredDoc_->layers[idx].opType = opTypeFromIndex(typeCombo->currentIndex());
				if (structuredDoc_->layers[idx].opType == laserapp::LayerOperationType::Engrave) {
					structuredDoc_->layers[idx].engraveMode = laserapp::EngraveMode::Fill;
				}
				if (layerPropsToolbarType_) layerPropsToolbarType_->setCurrentIndex(typeCombo->currentIndex());
				keepLayerPropsOnSelectionChange_ = true;  // Keep layer properties open during edit
				applyDocument(*structuredDoc_, true);
				syncLayersUiFromDoc();
				syncLayerToolbarFromDoc();
			}
		});

		// Mode changes
		auto *modeCombo = layerToolbarCompartment_->modeCombo();
		connect(modeCombo, QOverload<int>::of(&QComboBox::activated), this, [this, modeCombo](int) {
			if (syncingLayerBasicUi_ || !structuredDoc_.has_value()) return;
			const int idx = qBound(0, activeLayerIndex_, structuredDoc_->layers.size() - 1);
			if (idx >= 0 && idx < structuredDoc_->layers.size() &&
				structuredDoc_->layers[idx].opType == laserapp::LayerOperationType::Engrave) {
				structuredDoc_->layers[idx].engraveMode = engraveModeFromIndex(modeCombo->currentIndex());
				if (layerPropsToolbarMode_) layerPropsToolbarMode_->setCurrentIndex(modeCombo->currentIndex());
				keepLayerPropsOnSelectionChange_ = true;  // Keep layer properties open during edit
				applyDocument(*structuredDoc_, true);
				syncLayersUiFromDoc();
			}
		});
		
		// Speed changes
		auto *speedSpin = layerToolbarCompartment_->speedSpin();
		connect(speedSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this, speedSpin](double) {
			if (syncingLayerBasicUi_ || !structuredDoc_.has_value()) return;
			const int idx = qBound(0, activeLayerIndex_, structuredDoc_->layers.size() - 1);
			if (idx >= 0 && idx < structuredDoc_->layers.size()) {
				structuredDoc_->layers[idx].feedRateMmPerMin = std::max(0.01, speedSpin->value()) * 60.0;
				if (layerPropsToolbarSpeed_) layerPropsToolbarSpeed_->setValue(speedSpin->value());
				keepLayerPropsOnSelectionChange_ = true;  // Keep layer properties open during edit
				applyDocument(*structuredDoc_, true);
			}
		});

		// Power changes
		auto *powerSpin = layerToolbarCompartment_->powerSpin();
		connect(powerSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this, powerSpin](double) {
			if (syncingLayerBasicUi_ || !structuredDoc_.has_value()) return;
			const int idx = qBound(0, activeLayerIndex_, structuredDoc_->layers.size() - 1);
			if (idx >= 0 && idx < structuredDoc_->layers.size()) {
				const int s = int(std::lround(std::clamp(powerSpin->value(), 0.0, 100.0) * 10.0));
				structuredDoc_->layers[idx].powerS = std::clamp(s, 0, 1000);
				if (layerPropsToolbarPower_) layerPropsToolbarPower_->setValue(powerSpin->value());
				keepLayerPropsOnSelectionChange_ = true;  // Keep layer properties open during edit
				applyDocument(*structuredDoc_, true);
			}
		});

			// Passes changes
		auto *passesSpin = layerToolbarCompartment_->passesSpin();
		connect(passesSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, [this, passesSpin](int) {
			if (syncingLayerBasicUi_ || !structuredDoc_.has_value()) return;
			const int idx = qBound(0, activeLayerIndex_, structuredDoc_->layers.size() - 1);
			if (idx >= 0 && idx < structuredDoc_->layers.size()) {
				structuredDoc_->layers[idx].passes = passesSpin->value();
				if (layerPropsToolbarPasses_) layerPropsToolbarPasses_->setValue(passesSpin->value());
				keepLayerPropsOnSelectionChange_ = true;  // Keep layer properties open during edit
				applyDocument(*structuredDoc_, true);
			}
		});
		
		// Connect Advanced button to show advanced compartment
		connect(layerToolbarCompartment_, &LayerToolbarCompartment::advancedClicked, this, [this]() {
			if (advancedLayerPropertiesCompartment_) {
				advancedLayerPropertiesCompartment_->setVisible(!advancedLayerPropertiesCompartment_->isVisible());
				advancedLayerPropertiesCompartment_->raise();
			}
		});
	}
	
void MainWindow:: createAdvancedLayerPropertiesCompartment() {
		// Create the advanced layer properties as a floating overlay compartment
		advancedLayerPropertiesCompartment_ = new AdvancedLayerPropertiesCompartment(canvasContainer_);
		// Set initial position before registration (will be overridden by saved state if it exists)
		advancedLayerPropertiesCompartment_->move(632, 26);
		
		//Populate penbox combo with available penboxes
		{
			const auto allPb = laserapp::PenboxLibrary::instance().allPenboxes();
			for (const auto &pb : allPb) {
				advancedLayerPropertiesCompartment_->penboxCombo()->addItem(pb.name, pb.name);
			}
		}
		
		// Register with compartment manager
		if (compartmentManager_) {
			compartmentManager_->registerCompartment("AdvancedLayerProperties", advancedLayerPropertiesCompartment_, 46);
			// Set default position (will be overridden by saved state if it exists)
			compartmentManager_->setCompartmentDefaultPosition("AdvancedLayerProperties", QPointF(632, 26));
		}
		
		advancedLayerPropertiesCompartment_->setVisible(false);  // Hidden by default
		advancedLayerPropertiesCompartment_->raise();
		
		// Wobble enable toggle
		auto *wobbleCheck = advancedLayerPropertiesCompartment_->wobbleCheck();
		auto *wobblePatternCombo = advancedLayerPropertiesCompartment_->wobblePatternCombo();
		connect(wobbleCheck, &QCheckBox::toggled, this, [this, wobbleCheck, wobblePatternCombo](bool on) {
			wobblePatternCombo->setEnabled(on);
			if (syncingLayerBasicUi_ || !structuredDoc_.has_value()) return;
			const int idx = qBound(0, activeLayerIndex_, structuredDoc_->layers.size() - 1);
			if (idx >= 0 && idx < structuredDoc_->layers.size()) {
				structuredDoc_->layers[idx].wobbleEnabled = on;
				if (layerPropsToolbarWobble_) layerPropsToolbarWobble_->setChecked(on);
				keepLayerPropsOnSelectionChange_ = true;  // Keep layer properties open during edit
				applyDocument(*structuredDoc_, true);
			}
		});

		// Wobble pattern
		connect(wobblePatternCombo, QOverload<int>::of(&QComboBox::activated), this, [this, wobblePatternCombo](int) {
			if (syncingLayerBasicUi_ || !structuredDoc_.has_value()) return;
			const int idx = qBound(0, activeLayerIndex_, structuredDoc_->layers.size() - 1);
			if (idx >= 0 && idx < structuredDoc_->layers.size()) {
				structuredDoc_->layers[idx].wobblePattern = wobblePatternCombo->currentData().toInt();
				if (layerPropsToolbarWobblePattern_) layerPropsToolbarWobblePattern_->setCurrentIndex(wobblePatternCombo->currentIndex());
				keepLayerPropsOnSelectionChange_ = true;  // Keep layer properties open during edit
				applyDocument(*structuredDoc_, true);
			}
		});
		
	}

void MainWindow:: createMaterialsLibraryCompartment() {
		// Create the materials library as a floating overlay compartment
		materialsLibraryCompartment_ = new MaterialsLibraryCompartment(canvasContainer_);
		
		// Register with compartment manager
		if (compartmentManager_) {
			compartmentManager_->registerCompartment("MaterialsLibrary", materialsLibraryCompartment_, 44);
			// Set default position (will be overridden by saved state if it exists)
			compartmentManager_->setCompartmentDefaultPosition("MaterialsLibrary", QPointF(863, 18));
		}
		
		materialsLibraryCompartment_->setVisible(false);  // Hidden by default
		materialsLibraryCompartment_->move(1100, 150);  // Top-right on canvas
	}

void MainWindow::createAiToolsDock() {

		aiToolsDock_ = new QDockWidget(QStringLiteral("AI Tools"), this);

		aiToolsDock_->setObjectName(QStringLiteral("AiToolsDock"));

		aiToolsDock_->setAllowedAreas(Qt::NoDockWidgetArea);  // Force floating

		aiToolsDock_->setFeatures(QDockWidget::DockWidgetClosable | QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable);
		
		aiToolsDock_->setFloating(true);  // Start as floating window



		aiToolsPanel_ = new laserapp::ai::AiToolsPanel(aiToolsDock_);

		applyModernPanelStyle(aiToolsPanel_);

		installAdvanceOnEnter(aiToolsPanel_);

		aiToolsDock_->setWidget(aiToolsPanel_);

		addDockWidget(Qt::RightDockWidgetArea, aiToolsDock_);

		aiToolsDock_->setVisible(false);



		// Connect apply callback

		aiToolsPanel_->onApplyRequested = [this](laserapp::ai::AiToolsPanel::Operation op) {

			// Finalize the preview - it's already applied to the shape

			if (aiPreviewActive_) {

				aiPreviewOriginalHref_.clear();

				aiPreviewShapeIndex_ = -1;

				aiPreviewActive_ = false;

				setDirty(true);

				statusBar()->showMessage(QStringLiteral("AI operation applied"), 2000);

			} else {

				// No preview active, apply directly

				if (op == laserapp::ai::AiToolsPanel::Operation::BackgroundRemoval) {

					aiRemoveBackgroundWithPanelSettings();

				} else if (op == laserapp::ai::AiToolsPanel::Operation::Upscale) {

					aiUpscaleWithPanelSettings();

				} else {

					aiGenerateLivePreview(op);
					statusBar()->showMessage(QStringLiteral("Preview generated. Click Apply again to commit."), 3000);

				}

			}

		};



		// Connect preview callback

		aiToolsPanel_->onPreviewRequested = [this](laserapp::ai::AiToolsPanel::Operation op) {

			aiGenerateLivePreview(op);

		};

		

		// Connect cancel callback

		aiToolsPanel_->onCancelRequested = [this]() {

			aiCancelPreview();

		};



		// Connect settings changed callback for live preview

		aiToolsPanel_->onSettingsChanged = [this]() {

			if (aiToolsPanel_->isLivePreviewEnabled()) {

				aiGenerateLivePreview(aiToolsPanel_->currentOperation());

			}

		};



		// Toggle action wiring

		if (toggleAiToolsDockAction_) {

			QSignalBlocker b(toggleAiToolsDockAction_);

			toggleAiToolsDockAction_->setChecked(false);

			connect(toggleAiToolsDockAction_, &QAction::toggled, this, [this](bool visible) {

				if (aiToolsDock_) {

					aiToolsDock_->setVisible(visible);

					if (visible) {

						aiToolsDock_->raise();

						updateAiToolsPanelForSelection();

					}

				}

			});

		}

		connect(aiToolsDock_, &QDockWidget::visibilityChanged, this, [this](bool visible) {

			if (toggleAiToolsDockAction_) {

				QSignalBlocker b(toggleAiToolsDockAction_);

				toggleAiToolsDockAction_->setChecked(visible);

			}

			if (visible) {

				updateAiToolsPanelForSelection();

			}

		});

	}

	// ========================================================================
	// Shape Library Dock
	// ========================================================================
void MainWindow::createShapeLibraryDock() {
		shapeLibraryDock_ = new QDockWidget(QStringLiteral("Shape Library"), this);
		shapeLibraryDock_->setObjectName(QStringLiteral("ShapeLibraryDock"));
		shapeLibraryDock_->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
		shapeLibraryDock_->setFeatures(QDockWidget::DockWidgetClosable | QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable);

		// Create the new modern shape library panel
		auto *shapePanel = new laserapp::ShapeLibraryPanel(shapeLibraryDock_);
		
		// Connect shape insertion signal
		connect(shapePanel, &laserapp::ShapeLibraryPanel::shapeInsertRequested, this, 
				[this](const laserapp::ShapeAsset &shape) {
			insertShapeFromAsset(shape);
		});
		
		shapeLibraryDock_->setWidget(shapePanel);
		addDockWidget(Qt::LeftDockWidgetArea, shapeLibraryDock_);
		shapeLibraryDock_->setFloating(false);
		shapeLibraryDock_->setVisible(false);

		// Toggle action
		if (toggleShapeLibraryDockAction_) {
			connect(toggleShapeLibraryDockAction_, &QAction::toggled, this, [this](bool checked) {
				if (shapeLibraryDock_) {
					shapeLibraryDock_->setVisible(checked);
					if (checked) {
						shapeLibraryDock_->raise();
					}
				}
			});
			connect(shapeLibraryDock_, &QDockWidget::visibilityChanged, this, [this](bool visible) {
				if (toggleShapeLibraryDockAction_) {
					QSignalBlocker blk(toggleShapeLibraryDockAction_);
					toggleShapeLibraryDockAction_->setChecked(visible);
				}
			});
		}
	}

void MainWindow::createAssetLibraryDock() {
		assetLibraryDock_ = new QDockWidget(QStringLiteral("Asset Library"), this);
		assetLibraryDock_->setObjectName(QStringLiteral("AssetLibraryDock"));
		assetLibraryDock_->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
		assetLibraryDock_->setFeatures(QDockWidget::DockWidgetClosable | QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable);

		assetLibraryPanel_ = new laserapp::AssetLibraryPanel(assetLibraryDock_);
		cloudLibraryClient_ = new laserapp::CloudLibraryClient(this);

		QSettings settings;
		const QString apiBaseUrl = settings.value(
			QStringLiteral("CloudLibrary/apiBaseUrl"),
			QStringLiteral("https://api.axisglam.com")).toString().trimmed();
		const QString bearerToken = settings.value(
			QStringLiteral("CloudLibrary/token"),
			QString()).toString().trimmed();
		const QString defaultLibraryId = settings.value(
			QStringLiteral("CloudLibrary/defaultLibraryId"),
			QStringLiteral("default-library")).toString();
		const QString defaultCreatorId = settings.value(
			QStringLiteral("CloudLibrary/defaultCreatorId"),
			QStringLiteral("anonymous")).toString();

		cloudLibraryClient_->setApiBaseUrl(apiBaseUrl);
		cloudLibraryClient_->setBearerToken(bearerToken);
		assetLibraryPanel_->setCloudClient(cloudLibraryClient_);
		assetLibraryPanel_->setDefaultLibraryId(defaultLibraryId);
		assetLibraryPanel_->setDefaultCreatorId(defaultCreatorId);
		assetLibraryPanel_->setDesignMode(
			(currentTabIndex_ >= 0 && currentTabIndex_ < projectTabs_.size()
				&& projectTabs_[currentTabIndex_].tabType == TabType::Design3D)
				? laserapp::AssetLibraryPanel::DesignMode::Mode3D
				: laserapp::AssetLibraryPanel::DesignMode::Mode2D);

		connect(cloudLibraryClient_, &laserapp::CloudLibraryClient::operationFailed,
			this, [this](const QString &message) {
				if (statusBar()) statusBar()->showMessage(message, 4500);
			});
		connect(cloudLibraryClient_, &laserapp::CloudLibraryClient::statusMessage,
			this, [this](const QString &message) {
				if (statusBar()) statusBar()->showMessage(message, 2500);
			});

		connect(assetLibraryPanel_, &laserapp::AssetLibraryPanel::installRequested,
			this, [this](const QJsonObject &catalogItem) {
				installCatalogAsset(catalogItem);
			});

		assetLibraryDock_->setWidget(assetLibraryPanel_);
		addDockWidget(Qt::LeftDockWidgetArea, assetLibraryDock_);
		assetLibraryDock_->setFloating(false);
		assetLibraryDock_->setVisible(false);

		if (toggleAssetLibraryDockAction_) {
			connect(toggleAssetLibraryDockAction_, &QAction::toggled, this, [this](bool checked) {
				if (assetLibraryDock_) {
					assetLibraryDock_->setVisible(checked);
					if (checked) {
						assetLibraryDock_->raise();
						if (assetLibraryPanel_) assetLibraryPanel_->refreshAssets();
					}
				}
			});
			connect(assetLibraryDock_, &QDockWidget::visibilityChanged, this, [this](bool visible) {
				if (toggleAssetLibraryDockAction_) {
					QSignalBlocker blk(toggleAssetLibraryDockAction_);
					toggleAssetLibraryDockAction_->setChecked(visible);
				}
			});
		}
}

void MainWindow::installCatalogAsset(const QJsonObject &catalogItem) {
	const QJsonObject asset = catalogItem.contains(QStringLiteral("asset"))
		? catalogItem.value(QStringLiteral("asset")).toObject()
		: catalogItem;
	const QString secureUrl = asset.value(QStringLiteral("secure_url")).toString().trimmed();
	if (secureUrl.isEmpty()) {
		if (statusBar()) statusBar()->showMessage(QStringLiteral("Install failed: asset download URL is missing."), 4500);
		return;
	}

	QString fileName = asset.value(QStringLiteral("original_filename")).toString().trimmed();
	if (fileName.isEmpty()) {
		fileName = QFileInfo(asset.value(QStringLiteral("public_id")).toString()).fileName().trimmed();
	}
	const QString format = asset.value(QStringLiteral("format")).toString().trimmed().toLower();
	if (QFileInfo(fileName).suffix().isEmpty() && !format.isEmpty()) {
		fileName += QStringLiteral(".") + format;
	}
	if (fileName.trimmed().isEmpty()) {
		fileName = QStringLiteral("asset_%1").arg(QDateTime::currentMSecsSinceEpoch());
	}

	QString safeName = fileName;
	for (QChar &ch : safeName) {
		if (!(ch.isLetterOrNumber() || ch == QLatin1Char('.') || ch == QLatin1Char('_') || ch == QLatin1Char('-'))) {
			ch = QLatin1Char('_');
		}
	}

	if (statusBar()) statusBar()->showMessage(QStringLiteral("Downloading asset..."), 2500);
	auto *downloadNam = new QNetworkAccessManager(this);
	QNetworkRequest req{QUrl(secureUrl)};
	req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("AxisGlam/1.0"));
	QNetworkReply *reply = downloadNam->get(req);

	connect(reply, &QNetworkReply::finished, this, [this, reply, downloadNam, safeName]() {
		QScopedPointer<QNetworkReply, QScopedPointerDeleteLater> guard(reply);
		downloadNam->deleteLater();
		if (reply->error() != QNetworkReply::NoError) {
			if (statusBar()) statusBar()->showMessage(
				QStringLiteral("Install failed: download error (%1)").arg(reply->errorString()), 5000);
			return;
		}

		const QByteArray bytes = reply->readAll();
		if (bytes.isEmpty()) {
			if (statusBar()) statusBar()->showMessage(QStringLiteral("Install failed: downloaded file is empty."), 5000);
			return;
		}

		const QString tempRoot = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
		QDir cacheDir(tempRoot + QStringLiteral("/AxisGlamAssetCache"));
		if (!cacheDir.exists()) {
			cacheDir.mkpath(QStringLiteral("."));
		}
		const QString localPath = cacheDir.filePath(safeName);
		QFile local(localPath);
		if (!local.open(QIODevice::WriteOnly)) {
			if (statusBar()) statusBar()->showMessage(QStringLiteral("Install failed: cannot write temporary file."), 5000);
			return;
		}
		if (local.write(bytes) != bytes.size()) {
			local.close();
			if (statusBar()) statusBar()->showMessage(QStringLiteral("Install failed: incomplete file write."), 5000);
			return;
		}
		local.close();

		const bool active3d = (currentTabIndex_ >= 0 && currentTabIndex_ < projectTabs_.size()
			&& projectTabs_[currentTabIndex_].tabType == TabType::Design3D);

		if (active3d) {
			auto result = laserapp::loadMeshFromFile(localPath);
			if (!result.ok()) {
				if (statusBar()) statusBar()->showMessage(
					QStringLiteral("Install failed: %1").arg(result.error.isEmpty() ? QStringLiteral("Unsupported 3D format.") : result.error),
					5500);
				return;
			}

			if (!scene3dDoc_.has_value()) {
				createNew3dTab(QStringLiteral("Asset"));
			}
			if (!scene3dDoc_.has_value()) {
				if (statusBar()) statusBar()->showMessage(QStringLiteral("Install failed: no active 3D scene."), 5000);
				return;
			}

			laserapp::TriangleMesh mesh = std::move(result.mesh);
			laserapp::SceneObject3d obj;
			obj.name = QFileInfo(localPath).baseName();
			obj.primitiveType = QStringLiteral("imported");
			obj.originalMesh = mesh;
			obj.transformedMesh = mesh;
			const int newIndex = scene3dDoc_->addObject(std::move(obj));
			scene3dDoc_->setSelectedIndices({newIndex});
			if (design3dToolsDock_) {
				design3dToolsDock_->refreshObjectTree();
				if (newIndex >= 0) {
					design3dToolsDock_->showPropertiesTab();
				}
			}
			update3dCanvasFromScene();
			record3dSceneChangeForUndo(QStringLiteral("Import 3D Asset"), QStringLiteral("asset.import3d"));
			if (statusBar()) statusBar()->showMessage(QStringLiteral("3D asset installed."), 3500);
			return;
		}

		const QString ext = QFileInfo(localPath).suffix().toLower();
		if (ext == QStringLiteral("png") || ext == QStringLiteral("jpg") || ext == QStringLiteral("jpeg")
			|| ext == QStringLiteral("bmp") || ext == QStringLiteral("webp")
			|| ext == QStringLiteral("gif") || ext == QStringLiteral("tif") || ext == QStringLiteral("tiff")) {
			importImageAtPath(localPath);
		} else {
			importSvgIntoNewLayer(localPath, true);
		}
		if (statusBar()) statusBar()->showMessage(QStringLiteral("2D asset installed."), 3500);
	});
}

void MainWindow::createMachineManagerCompartment() {
		// Create the machine manager as a floating overlay compartment
		machineManagerCompartment_ = new MachineManagerCompartment(canvasContainer_);
		
		// Register with compartment manager
		if (compartmentManager_) {
			compartmentManager_->registerCompartment("MachineManager", machineManagerCompartment_, 55);
		}
		
		if (compartmentManager_) {
			QTimer::singleShot(0, this, [this]() {
				if (!machineManagerCompartment_ || !canvasContainer_ || !compartmentManager_) return;
				const int margin = 12;
				const QSize hint = machineManagerCompartment_->sizeHint();
				const int w = std::max(hint.width(), machineManagerCompartment_->width());
				const int h = std::max(hint.height(), machineManagerCompartment_->height());
				const int x = canvasContainer_->width() - w - margin;
				const int y = margin;
				compartmentManager_->setCompartmentDefaultPosition("MachineManager", QPointF(x, y));
			});
		}
		
		machineManagerCompartment_->setVisible(false);  // Start hidden, toggle by clicking status bar
		machineManagerCompartment_->raise();
		
		// Populate initial machine list
		refreshMachineManagerCompartment();
		
		// Probe xTool WiFi connection if the active machine has wifiHost configured
		QTimer::singleShot(500, this, [this]() {
			const QString active = ProfilesManager::instance().activeMachineName();
#ifdef QT_DEBUG
			qDebug() << "[xTool WiFi] startup probe: active machine=" << active << "xtoolWifiHost_=" << xtoolWifiHost_;
#endif
			if (active.isEmpty()) return;
			const auto mp = ProfilesManager::instance().machineByName(active);
			if (mp.extras.contains(QStringLiteral("wifiHost"))) {
				xtoolWifiHost_ = mp.extras.value(QStringLiteral("wifiHost")).toString().trimmed();
				xtoolWifiHostConfigured_ = !xtoolWifiHost_.isEmpty();
				if (mp.extras.contains(QStringLiteral("wifiPort"))) {
					xtoolWifiPort_ = std::clamp(mp.extras.value(QStringLiteral("wifiPort")).toInt(8080), 1, 65535);
				}
				saveMachineType();
				probeXtoolWifiConnection();
			} else if (!xtoolWifiHost_.trimmed().isEmpty()) {
				// Even without extras, probe the default/saved host
				probeXtoolWifiConnection();
			}
		});
		
		// Wire up machine selection changes
		connect(machineManagerCompartment_, &MachineManagerCompartment::machineSelectionChanged,
				this, [this](const QString &machineName) {
			if (machineName.isEmpty() || machineName.startsWith("(")) return;
			
			// Update active machine
			ProfilesManager::instance().setActiveMachine(machineName);
			
			// Check if the new machine has WiFi settings
			const auto mp = ProfilesManager::instance().machineByName(machineName);
			if (mp.extras.contains(QStringLiteral("wifiHost"))) {
				xtoolWifiHost_ = mp.extras.value(QStringLiteral("wifiHost")).toString().trimmed();
				xtoolWifiHostConfigured_ = !xtoolWifiHost_.isEmpty();
				if (mp.extras.contains(QStringLiteral("wifiPort"))) {
					xtoolWifiPort_ = std::clamp(mp.extras.value(QStringLiteral("wifiPort")).toInt(8080), 1, 65535);
				}
				saveMachineType();
				xtoolWifiConnected_ = false;  // reset until probe confirms
				probeXtoolWifiConnection();
			} else {
				xtoolWifiConnected_ = false;
			}
			
			// Update UI status
			updateMachineStatus();
			updateMachineManagerConnectionStatus();
			
			// Show success notification (optional)
			if (statusBar()) {
				statusBar()->showMessage(QString("Switched to machine: %1").arg(machineName), 3000);
			}
		});
		
		// Wire up manage button
		connect(machineManagerCompartment_, &MachineManagerCompartment::manageButtonClicked,
				this, [this]() {
			// Toggle the auto-discovery compartment only
			bool shouldShow = discoveredMachinesCompartment_ && !discoveredMachinesCompartment_->isVisible();
			
			if (shouldShow && canvasContainer_) {
				int centerX = canvasContainer_->width() / 2;
				int startY = 150;
				if (discoveredMachinesCompartment_) {
					discoveredMachinesCompartment_->move(centerX - 210, startY);
					discoveredMachinesCompartment_->setVisible(true);
					discoveredMachinesCompartment_->raise();
				}
			} else {
				if (discoveredMachinesCompartment_) {
					discoveredMachinesCompartment_->setVisible(false);
				}
			}
		});
		
		// Update connection status (initially disconnected)
		updateMachineManagerConnectionStatus();
	}
	
void MainWindow::createMachineLibraryCompartment() {
		// Create the machine library compartment as a floating overlay
		machineLibraryCompartment_ = new MachineLIbraryCompartment(canvasContainer_);
		
		// Connect signals
		connect(machineLibraryCompartment_, &MachineLIbraryCompartment::editMachineRequested,
				this, [this](const QString &machineName) {
			if (machineEditorCompartment_ && canvasContainer_) {
				// Position editor in center when opening
				int centerX = canvasContainer_->width() / 2;
				int centerY = canvasContainer_->height() / 2;
				machineEditorCompartment_->move(centerX - 210, centerY - 260);
				machineEditorCompartment_->loadMachine(machineName);
				machineEditorCompartment_->setVisible(true);
				machineEditorCompartment_->raise();
			}
		});
		connect(machineLibraryCompartment_, &MachineLIbraryCompartment::newMachineRequested,
				this, [this]() {
			if (machineEditorCompartment_ && canvasContainer_) {
				// Position editor in center when opening
				int centerX = canvasContainer_->width() / 2;
				int centerY = canvasContainer_->height() / 2;
				machineEditorCompartment_->move(centerX - 210, centerY - 260);
				machineEditorCompartment_->newMachine();
				machineEditorCompartment_->setVisible(true);
				machineEditorCompartment_->raise();
			}
		});
		
		// Register with compartment manager
		if (compartmentManager_) {
			compartmentManager_->registerCompartment("MachineLibrary", machineLibraryCompartment_, 52);
		}
		
		machineLibraryCompartment_->setVisible(false);  // Start hidden
		machineLibraryCompartment_->raise();
	}

void MainWindow::createDiscoveredMachinesCompartment() {
		// Create the discovered machines compartment
		discoveredMachinesCompartment_ = new DiscoveredMachinesCompartment(canvasContainer_);
		
		// Connect signals
		connect(discoveredMachinesCompartment_, &DiscoveredMachinesCompartment::machineAdded,
				this, [this](const QString &machineName) {
			if (machineLibraryCompartment_) {
				machineLibraryCompartment_->refreshMachineList();
			}
			// Also refresh the machine manager so the new machine appears in the selections
			refreshMachineManagerCompartment();

			// Set this machine as the active machine
			ProfilesManager::instance().setActiveMachine(machineName);

			// Check if this is an xTool WiFi machine and activate WiFi connection
			const auto mp = ProfilesManager::instance().machineByName(machineName);
			const auto ex = mp.extras;
			if (ex.contains(QStringLiteral("wifiHost"))) {
				xtoolWifiHost_ = ex.value(QStringLiteral("wifiHost")).toString().trimmed();
				xtoolWifiHostConfigured_ = !xtoolWifiHost_.isEmpty();
				xtoolWifiPort_ = 8080;
				if (ex.contains(QStringLiteral("wifiPort"))) {
					xtoolWifiPort_ = std::clamp(ex.value(QStringLiteral("wifiPort")).toInt(8080), 1, 65535);
				}
				saveMachineType();
				probeXtoolWifiConnection();
			}

			updateMachineStatus();
		});
		connect(discoveredMachinesCompartment_, &DiscoveredMachinesCompartment::machineConfigured,
				this, [this](const QString &machineId) {
			if (!machineEditorCompartment_ || !canvasContainer_ || !discoveredMachinesCompartment_) return;
			const auto discovered = discoveredMachinesCompartment_->getDiscoveredMachines();
			for (const auto &dm : discovered) {
				if (dm.id != machineId) continue;
				QString type = dm.machineType.trimmed();
				if (type == "xtool_wifi") type = "grbl_laser";
				// Position editor in center when opening
				int centerX = canvasContainer_->width() / 2;
				int centerY = canvasContainer_->height() / 2;
				machineEditorCompartment_->move(centerX - 210, centerY - 260);
				machineEditorCompartment_->setPrefilledData(dm.displayName, type, dm.connectionStr);
				machineEditorCompartment_->setVisible(true);
				machineEditorCompartment_->raise();
				break;
			}
		});
		connect(discoveredMachinesCompartment_, &DiscoveredMachinesCompartment::manualCreateRequested,
				this, [this]() {
			if (machineEditorCompartment_ && canvasContainer_) {
				int centerX = canvasContainer_->width() / 2;
				int centerY = canvasContainer_->height() / 2;
				machineEditorCompartment_->move(centerX - 210, centerY - 260);
				machineEditorCompartment_->newMachine();
				machineEditorCompartment_->setVisible(true);
				machineEditorCompartment_->raise();
			}
		});
		
		// Register with compartment manager
		if (compartmentManager_) {
			compartmentManager_->registerCompartment("DiscoveredMachines", discoveredMachinesCompartment_, 53);
			// Set default position (will be overridden by saved state if it exists)
			compartmentManager_->setCompartmentDefaultPosition("DiscoveredMachines", QPointF(487, 190));
		}
		
		discoveredMachinesCompartment_->setVisible(false);
		discoveredMachinesCompartment_->raise();
	}

void MainWindow::createMachineEditorCompartment() {
		// Create the machine editor compartment
		machineEditorCompartment_ = new MachineEditorCompartment(canvasContainer_);
		
		// Connect signals
		connect(machineEditorCompartment_, &MachineEditorCompartment::machinesSaved,
				this, [this](const QString &machineName) {
			if (machineLibraryCompartment_) {
				machineLibraryCompartment_->refreshMachineList();
			}
			if (machineEditorCompartment_) {
				machineEditorCompartment_->setVisible(false);
			}
		});
		connect(machineEditorCompartment_, &MachineEditorCompartment::editCancelled,
				this, [this]() {
			if (machineEditorCompartment_) {
				machineEditorCompartment_->setVisible(false);
			}
		});
		
		// Register with compartment manager
		if (compartmentManager_) {
			compartmentManager_->registerCompartment("MachineEditor", machineEditorCompartment_, 54);
		}
		
		machineEditorCompartment_->setVisible(false);
		machineEditorCompartment_->raise();
	}

void MainWindow::createAiToolsCompartment() {
		// Create the AI tools compartment as a floating overlay
		aiToolsCompartment_ = new AiToolsCompartment(canvasContainer_);
		
		// Register with compartment manager
		if (compartmentManager_) {
			compartmentManager_->registerCompartment("AiTools", aiToolsCompartment_, 50);
		}
		
		// Place on canvas grid at left side
		if (auto *cGrid = qobject_cast<QGridLayout*>(canvasContainer_->layout())) {
			cGrid->addWidget(aiToolsCompartment_, 1, 1, Qt::AlignLeft | Qt::AlignVCenter);
		}
		
		aiToolsCompartment_->setVisible(false);  // Start hidden, toggle by clicking AI button
		aiToolsCompartment_->raise();
		
		// Any button opens the AI Tools dock with the selected operation
		connect(aiToolsCompartment_, &AiToolsCompartment::operationRequested, this, [this](int opIndex) {
			if (!aiToolsDock_ || !aiToolsPanel_) return;
			auto op = static_cast<laserapp::ai::AiToolsPanel::Operation>(opIndex);
			aiToolsPanel_->setCurrentOperation(op);
			aiToolsDock_->setVisible(true);
			aiToolsDock_->raise();
			updateAiToolsPanelForSelection();
			if (toggleAiToolsDockAction_) {
				QSignalBlocker b(toggleAiToolsDockAction_);
				toggleAiToolsDockAction_->setChecked(true);
			}
		});

		connect(aiToolsCompartment_, &AiToolsCompartment::marketplaceOpenRequested, this, [this]() {
			if (!assetLibraryDock_) {
				return;
			}
			assetLibraryDock_->setVisible(true);
			assetLibraryDock_->raise();
			if (assetLibraryPanel_) {
				assetLibraryPanel_->refreshAssets();
			}
			if (toggleAssetLibraryDockAction_) {
				QSignalBlocker blk(toggleAssetLibraryDockAction_);
				toggleAssetLibraryDockAction_->setChecked(true);
			}
			if (statusBar()) {
				statusBar()->showMessage(QStringLiteral("Asset marketplace opened."), 2200);
			}
		});

		connect(aiToolsCompartment_, &AiToolsCompartment::marketplaceRefreshRequested, this, [this]() {
			if (assetLibraryPanel_) {
				assetLibraryPanel_->refreshAssets();
			}
			if (statusBar()) {
				statusBar()->showMessage(QStringLiteral("Refreshing marketplace catalog..."), 2200);
			}
		});
	}

void MainWindow::createHeightMapCompartment() {
	heightMapCompartment_ = new HeightMapCompartment(canvasContainer_);

	// Register with compartment manager
	if (compartmentManager_) {
		compartmentManager_->registerCompartment("HeightMap", heightMapCompartment_, 56);
	}

	heightMapCompartment_->setVisible(false);
	heightMapCompartment_->raise();

	// Wire up scanner and height map
	heightMapCompartment_->setContext(heightMapScanner_, sensorManager_, preview_, activeHeightMap_);

	// Create overlay item and attach to view
	auto *overlayItem = new HeightMapOverlayItem();
	preview_->setHeightMapOverlay(overlayItem);
	heightMapCompartment_->setOverlayItem(overlayItem);

	// Handle scan requests
	connect(heightMapCompartment_, &HeightMapCompartment::scanRequested,
	        this, [this](const QRectF &area, int cols, int rows,
	                     double feed, double safeZ, double settleMs, int avgCount) {
		if (!heightMapScanner_ || !sensorManager_) return;
		auto *sensor = sensorManager_->primarySensor();
		if (!sensor || !getActiveController()) return;

		laserapp::HeightMapScanConfig config;
		config.areaMm = area;
		config.cols = cols;
		config.rows = rows;
		config.probeFeedMmPerMin = feed;
		config.safeZMm = safeZ;
		config.settleTimeMs = settleMs;
		config.averagingCount = avgCount;

		heightMapScanner_->startScan(config, getActiveController(), sensor);
	});

	// Handle scan completion: copy map data to active
	connect(heightMapScanner_, &laserapp::HeightMapScanner::scanCompleted,
	        this, [this](const laserapp::HeightMap &map) {
		if (activeHeightMap_) {
			*activeHeightMap_ = map;
			heightMapCompartment_->updateStats();
		}
	});

	// Save/load
	connect(heightMapCompartment_, &HeightMapCompartment::saveRequested,
	        this, [this]() {
		if (!activeHeightMap_) return;
		const QString path = QFileDialog::getSaveFileName(
			this, "Save Height Map", QString(), "Height Map JSON (*.json)");
		if (!path.isEmpty())
			activeHeightMap_->saveToFile(path);
	});

	connect(heightMapCompartment_, &HeightMapCompartment::loadRequested,
	        this, [this]() {
		const QString path = QFileDialog::getOpenFileName(
			this, "Load Height Map", QString(), "Height Map JSON (*.json)");
		if (path.isEmpty()) return;
		auto loaded = laserapp::HeightMap::loadFromFile(path);
		if (!loaded.isEmpty() && activeHeightMap_) {
			*activeHeightMap_ = loaded;
			heightMapCompartment_->updateStats();
		}
	});

	// Pause/cancel
	connect(heightMapCompartment_, &HeightMapCompartment::scanPauseToggled,
	        this, [this]() {
		if (!heightMapScanner_) return;
		if (heightMapScanner_->state() == laserapp::HeightMapScanner::ScanState::Running)
			heightMapScanner_->pauseScan();
		else if (heightMapScanner_->state() == laserapp::HeightMapScanner::ScanState::Paused)
			heightMapScanner_->resumeScan();
	});

	connect(heightMapCompartment_, &HeightMapCompartment::scanCancelled,
	        this, [this]() {
		if (heightMapScanner_)
			heightMapScanner_->cancelScan();
	});
}

void MainWindow::insertShapeFromAsset(const laserapp::ShapeAsset &asset) {
		if (!structuredDoc_.has_value()) {
			// Create a new document
			newDocumentFromTemplate();
		}
		if (!structuredDoc_.has_value()) return;

		laserapp::SvgDocument before = *structuredDoc_;
		laserapp::SvgDocument after = before;

		// Load and parse the SVG file
		QFile file(asset.filePath);
		if (!file.open(QIODevice::ReadOnly)) {
			if (statusBar()) {
				statusBar()->showMessage(QString("Failed to load shape: %1").arg(asset.name), 3000);
			}
			return;
		}
		
		QByteArray svgData = file.readAll();
		file.close();
		
		// Parse the SVG to get the shapes
		auto parseResult = laserapp::tryParseStructuredSvg(svgData, laserapp::StructuredSvgMode::BestEffortEditable);
		if (!parseResult.doc.has_value() || parseResult.doc->shapes.isEmpty()) {
			if (statusBar()) {
				statusBar()->showMessage(QString("Failed to parse shape: %1").arg(asset.name), 3000);
			}
			return;
		}
		
		// Get the first shape from the parsed SVG
		laserapp::SvgShape importedShape = parseResult.doc->shapes[0];
		
		// Scale to reasonable size (20mm) and center on work area
		QRectF shapeBounds = importedShape.path.boundingRect();
		if (!shapeBounds.isEmpty()) {
			double targetSizeMm = 20.0;
			double scaleFactor = targetSizeMm / qMax(shapeBounds.width(), shapeBounds.height());
			QTransform xform;
			xform.translate(-shapeBounds.center().x(), -shapeBounds.center().y());
			xform.scale(scaleFactor, scaleFactor);
			importedShape.path = xform.map(importedShape.path);
		}
		
		// Place at work area center
		const QRectF wa = workAreaRect();
		importedShape.translate = wa.center();
		importedShape.layerIndex = activeLayerIndex_;
		importedShape.outputEnabled = true;
		importedShape.style.fillNone = true;

		const int strokeLayer = (activeLayerIndex_ >= 0 && activeLayerIndex_ < after.layers.size())
			? activeLayerIndex_ : 0;
		if (strokeLayer < after.layers.size()) {
			importedShape.style.stroke = after.layers[strokeLayer].color;
		}

		int newIdx = after.shapes.size();
		after.shapes.push_back(std::move(importedShape));
		pendingReselectIndices_ = {newIdx};
		undoStack_.push(new ReplaceDocumentCommand(this, QString("Insert %1").arg(asset.name), before, after));
		statusBar()->showMessage(QString("Inserted '%1' shape.").arg(asset.name), 2000);
	}


void MainWindow::refreshMachineManagerCompartment() {
		if (!machineManagerCompartment_) return;
		
		// Get all machine profiles
		const auto machines = ProfilesManager::instance().machines();
		QStringList machineNames;
		for (const auto &m : machines) {
			if (!m.name.trimmed().isEmpty()) {
				machineNames.append(m.name);
			}
		}
		const QString activeMachine = ProfilesManager::instance().activeMachineName();
		
		// Update the compartment
		machineManagerCompartment_->refreshMachineList(machineNames, activeMachine);
	}

// ---------------------------------------------------------------------------
// Phase 6-9 compartment creation
// ---------------------------------------------------------------------------

void MainWindow::createMachineControlCompartment() {
	using namespace laserapp;
	machineControlCompartment_ = new MachineControlCompartment(canvasContainer_);

	if (compartmentManager_) {
		compartmentManager_->registerCompartment(
			QStringLiteral("MachineControl"), machineControlCompartment_, 56);

		QTimer::singleShot(0, this, [this]() {
			if (!machineControlCompartment_ || !canvasContainer_ || !compartmentManager_) return;
			const int margin = 12;
			const QSize hint = machineControlCompartment_->sizeHint();
			const int w = std::max(hint.width(), machineControlCompartment_->width());
			const int x = canvasContainer_->width() - w - margin;
			const int y = 250;
			compartmentManager_->setCompartmentDefaultPosition(
				QStringLiteral("MachineControl"), QPointF(x, y));
		});
	}

	machineControlCompartment_->setVisible(false);
	machineControlCompartment_->raise();

	// Toggle action for panels menu
	toggleMachineControlPanelAction_ = new QAction(QStringLiteral("Machine Control Panel"), this);
	toggleMachineControlPanelAction_->setCheckable(true);
	connect(toggleMachineControlPanelAction_, &QAction::triggered, this, [this](bool checked) {
		if (machineControlCompartment_) {
			machineControlCompartment_->setVisible(checked);
			if (checked) machineControlCompartment_->raise();
		}
	});

	// Set initial category from active machine type
	machineControlCompartment_->setMachineCategory(
		laserapp::categoryForMachineType(machineType_));

	// Wire send-gcode requests to GRBL queue
	connect(machineControlCompartment_, &MachineControlCompartment::sendGcodeRequested,
		this, [this](const QString &gcode) {
			enqueueGrblGcodeJob(QStringLiteral("Manual Command"), gcode, true);
		});

	// Wire controller and session — updated dynamically when connection changes
	if (auto *ctrl = getActiveController())
		machineControlCompartment_->setController(ctrl);
}

void MainWindow::createCamCompartment() {
	using namespace laserapp;
	camCompartment_ = new CamCompartment(canvasContainer_);

	if (compartmentManager_) {
		compartmentManager_->registerCompartment(
			QStringLiteral("CamOperations"), camCompartment_, 57);

		QTimer::singleShot(0, this, [this]() {
			if (!camCompartment_ || !canvasContainer_ || !compartmentManager_) return;
			const int margin = 12;
			const int x = margin;
			const int y = 300;
			compartmentManager_->setCompartmentDefaultPosition(
				QStringLiteral("CamOperations"), QPointF(x, y));
		});
	}

	camCompartment_->setVisible(false);
	camCompartment_->raise();

	// Toggle action for panels menu
	toggleCamOperationsAction_ = new QAction(QStringLiteral("CAM Operations"), this);
	toggleCamOperationsAction_->setCheckable(true);
	connect(toggleCamOperationsAction_, &QAction::triggered, this, [this](bool checked) {
		if (camCompartment_) {
			camCompartment_->setVisible(checked);
			if (checked) camCompartment_->raise();
		}
	});

	// Wire generated G-code to the GRBL job queue
	connect(camCompartment_, &CamCompartment::gcodeGenerated,
		this, [this](const QString &gcode) {
			enqueueGrblGcodeJob(QStringLiteral("CAM Job"), gcode, false);
		});

	// Feed selected shape contour to CAM when shown
	connect(toggleCamOperationsAction_, &QAction::triggered, this, [this](bool checked) {
		if (checked && camCompartment_ && structuredDoc_.has_value()) {
			QPainterPath combined;
			for (int idx : lastSelectionIndices_) {
				if (idx >= 0 && idx < structuredDoc_->shapes.size()) {
					const auto &shape = structuredDoc_->shapes[idx];
					if (shape.type == laserapp::SvgShapeType::Path && !shape.path.isEmpty())
						combined.addPath(shape.path);
				}
			}
			if (!combined.isEmpty())
				camCompartment_->setContour(combined);
		}
	});
}

void MainWindow::createMonitoringDashboard() {
	using namespace laserapp;
	monitoringDashboard_ = new MonitoringDashboard(canvasContainer_);

	if (compartmentManager_) {
		compartmentManager_->registerCompartment(
			QStringLiteral("MonitoringDashboard"), monitoringDashboard_, 58);

		QTimer::singleShot(0, this, [this]() {
			if (!monitoringDashboard_ || !canvasContainer_ || !compartmentManager_) return;
			const int margin = 12;
			const QSize hint = monitoringDashboard_->sizeHint();
			const int w = std::max(hint.width(), monitoringDashboard_->width());
			const int x = canvasContainer_->width() - w - margin;
			const int y = 450;
			compartmentManager_->setCompartmentDefaultPosition(
				QStringLiteral("MonitoringDashboard"), QPointF(x, y));
		});
	}

	monitoringDashboard_->setVisible(false);
	monitoringDashboard_->raise();

	// Toggle action for panels menu
	toggleMonitoringDashboardAction_ = new QAction(QStringLiteral("Monitoring Dashboard"), this);
	toggleMonitoringDashboardAction_->setCheckable(true);
	connect(toggleMonitoringDashboardAction_, &QAction::triggered, this, [this](bool checked) {
		if (monitoringDashboard_) {
			monitoringDashboard_->setVisible(checked);
			if (checked) monitoringDashboard_->raise();
		}
	});
}

void MainWindow::createRemoteMonitorCompartment() {
	using namespace laserapp;

	// Create the server instance first
	remoteMonitorServer_ = new RemoteMonitorServer(this);

	remoteMonitorCompartment_ = new RemoteMonitorCompartment(canvasContainer_);

	if (compartmentManager_) {
		compartmentManager_->registerCompartment(
			QStringLiteral("RemoteMonitor"), remoteMonitorCompartment_, 59);

		QTimer::singleShot(0, this, [this]() {
			if (!remoteMonitorCompartment_ || !canvasContainer_ || !compartmentManager_) return;
			const int margin = 12;
			const QSize hint = remoteMonitorCompartment_->sizeHint();
			const int w = std::max(hint.width(), remoteMonitorCompartment_->width());
			const int x = canvasContainer_->width() - w - margin;
			const int y = 600;
			compartmentManager_->setCompartmentDefaultPosition(
				QStringLiteral("RemoteMonitor"), QPointF(x, y));
		});
	}

	remoteMonitorCompartment_->setVisible(false);
	remoteMonitorCompartment_->raise();

	// Toggle action for panels menu
	toggleRemoteMonitorAction_ = new QAction(QStringLiteral("Remote Monitor"), this);
	toggleRemoteMonitorAction_->setCheckable(true);
	connect(toggleRemoteMonitorAction_, &QAction::triggered, this, [this](bool checked) {
		if (checked) {
			if (LicenseManager::instance().licenseType() != LicenseManager::LicenseType::Enterprise) {
				QMessageBox::information(this, QStringLiteral("Enterprise License Required"),
					QStringLiteral("Fleet management and production tracking require an Enterprise ($299) license.\n\n"
					               "Visit https://axisglam.com/buy to upgrade."));
				toggleRemoteMonitorAction_->setChecked(false);
				return;
			}
		}
		if (remoteMonitorCompartment_) {
			remoteMonitorCompartment_->setVisible(checked);
			if (checked) remoteMonitorCompartment_->raise();
		}
	});

	// Wire the server to the compartment
	remoteMonitorCompartment_->setServer(remoteMonitorServer_);
}

void MainWindow::createFleetCompartments() {
	using namespace laserapp;

	// --- Fleet Manager ---
	fleetManager_ = &FleetManager::instance();
	{
		QSettings s;
		fleetManager_->loadFromSettings(s);
	}

	// Wire RemoteMonitorServer to FleetManager
	if (remoteMonitorServer_)
		remoteMonitorServer_->setFleetManager(fleetManager_);

	// Wire fleet manager to remote monitor compartment
	if (remoteMonitorCompartment_)
		remoteMonitorCompartment_->setFleetManager(fleetManager_);

	// --- Fleet Dashboard Compartment (priority 60) ---
	fleetDashboardCompartment_ = new FleetDashboardCompartment(canvasContainer_);
	fleetDashboardCompartment_->setFleetManager(fleetManager_);
	fleetDashboardCompartment_->setVisible(false);

	// Wire session selection
	connect(fleetDashboardCompartment_, &FleetDashboardCompartment::sessionSelectRequested,
		this, [this](const QString &sessionId) {
			if (fleetManager_)
				fleetManager_->setActiveSession(sessionId);
		});

	if (compartmentManager_) {
		compartmentManager_->registerCompartment(
			QStringLiteral("FleetDashboard"), fleetDashboardCompartment_, 60);
		compartmentManager_->setCompartmentDefaultPosition(
			QStringLiteral("FleetDashboard"), QPointF(400, 40));
	}

	// --- Production Tracking (priority 61) ---
	productionManager_ = &ProductionManager::instance();
	barcodeScanner_ = new BarcodeScanner(this);

	productionCompartment_ = new ProductionCompartment(canvasContainer_);
	productionCompartment_->setProductionManager(productionManager_);
	productionCompartment_->setBarcodeScanner(barcodeScanner_);
	productionCompartment_->setVisible(false);

	if (compartmentManager_) {
		compartmentManager_->registerCompartment(
			QStringLiteral("Production"), productionCompartment_, 61);
		compartmentManager_->setCompartmentDefaultPosition(
			QStringLiteral("Production"), QPointF(400, 100));
	}

	// --- Fleet Job Router (priority 62) ---
	fleetJobRouter_ = new FleetJobRouter(this);
	fleetJobRouter_->setFleetManager(fleetManager_);

	fleetJobRouterCompartment_ = new FleetJobRouterCompartment(canvasContainer_);
	fleetJobRouterCompartment_->setRouter(fleetJobRouter_);
	fleetJobRouterCompartment_->setFleetManager(fleetManager_);
	fleetJobRouterCompartment_->setVisible(false);

	if (compartmentManager_) {
		compartmentManager_->registerCompartment(
			QStringLiteral("FleetJobRouter"), fleetJobRouterCompartment_, 62);
		compartmentManager_->setCompartmentDefaultPosition(
			QStringLiteral("FleetJobRouter"), QPointF(400, 160));
	}

	// --- Automation Pipeline (priority 63) ---
	automationPipeline_ = new AutomationPipeline(this);

	automationCompartment_ = new AutomationCompartment(canvasContainer_);
	automationCompartment_->setPipeline(automationPipeline_);
	automationCompartment_->setVisible(false);

	if (compartmentManager_) {
		compartmentManager_->registerCompartment(
			QStringLiteral("Automation"), automationCompartment_, 63);
		compartmentManager_->setCompartmentDefaultPosition(
			QStringLiteral("Automation"), QPointF(400, 220));
	}

	// --- Toggle actions for Panels menu (Enterprise-gated) ---
	auto enterpriseGate = [this](bool checked, QWidget *comp) {
		if (!checked) {
			if (comp) comp->setVisible(false);
			return;
		}
		if (LicenseManager::instance().licenseType() != LicenseManager::LicenseType::Enterprise) {
			QMessageBox::information(this, QStringLiteral("Enterprise License Required"),
				QStringLiteral("Fleet management and production tracking require an Enterprise ($299) license.\n\n"
				               "Visit https://axisglam.com/buy to upgrade."));
			// Uncheck the action since we blocked it
			if (auto *act = qobject_cast<QAction *>(sender()))
				act->setChecked(false);
			return;
		}
		if (comp) {
			comp->setVisible(true);
			comp->raise();
		}
	};

	toggleFleetDashboardAction_ = new QAction(QStringLiteral("Fleet Dashboard"), this);
	toggleFleetDashboardAction_->setCheckable(true);
	connect(toggleFleetDashboardAction_, &QAction::triggered, this, [this, enterpriseGate](bool checked) {
		enterpriseGate(checked, fleetDashboardCompartment_);
	});

	toggleProductionAction_ = new QAction(QStringLiteral("Production Tracking"), this);
	toggleProductionAction_->setCheckable(true);
	connect(toggleProductionAction_, &QAction::triggered, this, [this, enterpriseGate](bool checked) {
		enterpriseGate(checked, productionCompartment_);
	});

	toggleFleetJobRouterAction_ = new QAction(QStringLiteral("Fleet Job Router"), this);
	toggleFleetJobRouterAction_->setCheckable(true);
	connect(toggleFleetJobRouterAction_, &QAction::triggered, this, [this, enterpriseGate](bool checked) {
		enterpriseGate(checked, fleetJobRouterCompartment_);
	});

	toggleAutomationAction_ = new QAction(QStringLiteral("Automation Pipeline"), this);
	toggleAutomationAction_->setCheckable(true);
	connect(toggleAutomationAction_, &QAction::triggered, this, [this, enterpriseGate](bool checked) {
		enterpriseGate(checked, automationCompartment_);
	});
}

void MainWindow::createCncCompartments() {
	using namespace laserapp;

	// --- Probe Compartment (priority 64) ---
	probeCompartment_ = new ProbeCompartment(canvasContainer_);
	if (auto *ctrl = getActiveController())
		probeCompartment_->setController(ctrl);
	probeCompartment_->setVisible(false);

	if (compartmentManager_) {
		compartmentManager_->registerCompartment(
			QStringLiteral("Probe"), probeCompartment_, 64);
		compartmentManager_->setCompartmentDefaultPosition(
			QStringLiteral("Probe"), QPointF(400, 280));
	}

	connect(probeCompartment_, &ProbeCompartment::sendGcodeRequested,
		this, [this](const QStringList &lines) {
			const QString gcode = lines.join(QStringLiteral("\n"));
			enqueueGrblGcodeJob(QStringLiteral("Probe Cycle"), gcode, true);
		});

	toggleProbeAction_ = new QAction(QStringLiteral("Probing"), this);
	toggleProbeAction_->setCheckable(true);
	connect(toggleProbeAction_, &QAction::triggered, this, [this](bool checked) {
		if (probeCompartment_) {
			probeCompartment_->setVisible(checked);
			if (checked) probeCompartment_->raise();
		}
	});

	// --- Tool Library Compartment (priority 65) ---
	toolLibraryCompartment_ = new ToolLibraryCompartment(canvasContainer_);
	toolLibraryCompartment_->setVisible(false);

	if (compartmentManager_) {
		compartmentManager_->registerCompartment(
			QStringLiteral("ToolLibrary"), toolLibraryCompartment_, 65);
		compartmentManager_->setCompartmentDefaultPosition(
			QStringLiteral("ToolLibrary"), QPointF(400, 340));
	}

	connect(toolLibraryCompartment_, &ToolLibraryCompartment::toolSelected,
		this, [this](int toolNumber) {
			// Send tool change command to active controller
			if (auto *ctrl = getActiveController())
				ctrl->sendCommand(QStringLiteral("T%1 M6").arg(toolNumber));
		});

	toggleToolLibraryAction_ = new QAction(QStringLiteral("Tool Library"), this);
	toggleToolLibraryAction_->setCheckable(true);
	connect(toggleToolLibraryAction_, &QAction::triggered, this, [this](bool checked) {
		if (toolLibraryCompartment_) {
			toolLibraryCompartment_->setVisible(checked);
			if (checked) {
				toolLibraryCompartment_->refreshToolTable();
				toolLibraryCompartment_->raise();
			}
		}
	});

	// --- Work Offset Compartment (priority 66) ---
	workOffsetCompartment_ = new WorkOffsetCompartment(canvasContainer_);
	if (auto *ctrl = getActiveController())
		workOffsetCompartment_->setController(ctrl);
	workOffsetCompartment_->setVisible(false);

	if (compartmentManager_) {
		compartmentManager_->registerCompartment(
			QStringLiteral("WorkOffsets"), workOffsetCompartment_, 66);
		compartmentManager_->setCompartmentDefaultPosition(
			QStringLiteral("WorkOffsets"), QPointF(400, 400));
	}

	connect(workOffsetCompartment_, &WorkOffsetCompartment::sendGcodeRequested,
		this, [this](const QString &gcode) {
			enqueueGrblGcodeJob(QStringLiteral("Work Offset"), gcode, true);
		});

	connect(workOffsetCompartment_, &WorkOffsetCompartment::workOffsetSelected,
		this, [this](int index) {
			// Activate the selected work coordinate system (G54=0, G55=1, etc.)
			const QString cmd = QStringLiteral("G%1").arg(54 + index);
			if (auto *ctrl = getActiveController())
				ctrl->sendCommand(cmd);
		});

	toggleWorkOffsetsAction_ = new QAction(QStringLiteral("Work Offsets"), this);
	toggleWorkOffsetsAction_->setCheckable(true);
	connect(toggleWorkOffsetsAction_, &QAction::triggered, this, [this](bool checked) {
		if (workOffsetCompartment_) {
			workOffsetCompartment_->setVisible(checked);
			if (checked) {
				workOffsetCompartment_->refreshTable();
				workOffsetCompartment_->raise();
			}
		}
	});
}

void MainWindow::createMenuCompartment() {
	menuCompartment_ = new MenuCompartment(canvasContainer_);
	menuCompartment_->setProperty("compartmentIgnoreDismiss", true);
	menuCompartment_->move(60, 10);

	QAction *design3dAction = findChild<QAction*>(QStringLiteral("design3dAction"));
	QAction *licenseAction = findChild<QAction*>(QStringLiteral("licenseAction"));

	// Populate FILE section
	menuCompartment_->populateFileSection(
		quickStartAction_, showStartScreenAction_, selectMachineAction_,
		newAction_, openAction_, openGcodeProcessAction_,
		recentFilesMenu_,
		saveAction_, saveAsAction_,
		{importIntoLayerAction_, importImageIntoLayerAction_},
		{exportGcodeAction_, exportBatchGcodeCsvAction_,
		 exportSvgAction_, exportSelectionToSvgAction_, exportSvgTextOutlinedAction_, exportDspInterchangeAction_, uploadDspAction_},
		printDesignAction_, printPreviewDesignAction_);

	// Populate EDIT section
	menuCompartment_->populateEditSection(
		undoAction_, redoAction_, undoHistoryAction_,
		copyAction_, pasteAction_, deleteSelectionAction_,
		groupAction_, ungroupAction_,
		preferencesAction_);

	// Populate DESIGN section
	menuCompartment_->populateDesignSection(
		/* shapes */ {toolRectAction_, toolCircleAction_, toolLineAction_,
					  toolTextAction_, toolPencilAction_},
		/* transform */ {resizeSelectionAction_, rotateSelectionAction_,
						 rotate90CwAction_, rotate90CcwAction_,
						 flipHorizontalAction_, flipVerticalAction_,
						 arrayCopyAction_, autoArrangeAction_},
		/* align */ {alignLeftAction_, alignHCenterAction_, alignRightAction_,
					 alignTopAction_, alignVCenterAction_, alignBottomAction_,
					 distributeHCentersAction_, distributeVCentersAction_},
		/* arrange */ {bringForwardAction_, sendBackwardAction_,
					   bringToFrontAction_, sendToBackAction_},
		/* path */ {offsetSelectionAction_, addTabsAction_,
					boolUnionAction_, boolSubtractAction_, boolIntersectAction_,
					cropToShapeAction_, releasePathAction_, breakApartPathAction_,
					reversePathAction_, weldJoinAction_, joinPathsAction_,
					weldCloseOpenPathsAction_, weldUnionCloseGapsAction_,
					weldMergeOverlapsAction_},
		/* image */ {traceImageAction_, alphaOutlineAction_,
					 aiRemoveBackgroundAction_, aiUpscaleImage2xAction_,
					 generateSquiggleCamAction_,
					 maskImageWithSelectionAction_, maskImageWithSelectionEvenOddAction_,
					 clearImageMaskAction_},
		/* text */ {textOnPathAction_, variableTextAction_, textToOutlineAction_},
		resizeDocumentAction_);

	// Populate GENERATE section
	menuCompartment_->populateGenerateSection({
		{QStringLiteral("Boxes && Enclosures"), {
			generateBoxAction_, generateCardboardBoxAction_,
			generateHingedLidBoxAction_, generateSlidingLidBoxAction_,
			generateElectronicsEnclosureAction_, generateLampBoxAction_,
			generateStorageBinAction_, generateDividerTrayAction_,
			generateGridfinityAction_}},
		{QStringLiteral("Gears && Mechanical"), {
			showGearAnimatorAction_, generatePlanetaryGearAction_,
			generateGearTrainSolverAction_,
			generateBearingAction_, generateShaftAction_,
			generateCamProfileAction_, generatePulleyAction_,
			generateSpoolAction_, generateFlexureSpringAction_}},
		{QStringLiteral("Joinery"), {
			generateDovetailJointAction_, generateSlotTabJointAction_,
			generateCrossLapJointAction_,
			generateLivingHingeAction_, generateMountingPlateAction_}},
		{QStringLiteral("Displays && Fixtures"), {
			generateShelfAction_, generatePictureFrameAction_,
			generateEaselAction_, generateLaptopStandAction_,
			generatePhoneStandAction_, generateWallHookAction_,
			generatePegboardAction_, generateConsolePanelAction_,
			generateNameplateAction_, generateClockFaceAction_}},
		{QStringLiteral("Patterns && Decorative"), {
			generateSpirographAction_, generateHoneycombAction_,
			generateWaveLatticeAction_, generateVoronoiAction_,
			generateCelticKnotAction_, generateMandalaAction_,
			generateFractalAction_, generateMazeAction_,
			generateCoasterAction_}},
		{QStringLiteral("Ornaments"), {
			generateOrnamentAction_, generateSnowflakeAction_,
			generateInterlockingBaubleAction_, generateShadowBoxOrnamentAction_,
			generateNameOrnamentAction_, generateGeometricStarAction_,
			generateChristmasTree3dAction_, generateArticulatedFigureAction_,
			generateWreathAction_, generateNestingOrnamentAction_,
			generateGeodesicOrnamentAction_}},
		{QStringLiteral("Codes && Labels"), {
			generateQrCodeAction_, generateBarcodeAction_,
			generateDataMatrixAction_, generateAztecAction_,
			generateMicroQrAction_,
			generateMapSignAction_, generateStencilTextAction_}},
		{QStringLiteral("Fun && Games"), {
			generatePuzzleAction_, generateDiceTowerAction_}},
		{QStringLiteral("Testing && Calibration"), {
			generateKerfTestAction_, generateMaterialTestAction_,
			generateRulerScaleAction_, generate3dSlicesAction_}},
		{QStringLiteral("3D / UV Laser"), {
			ssleLaserAction_}},
	});

	// Populate VIEW section
	menuCompartment_->populateViewSection(
		zoomInAction_, zoomOutAction_, zoomResetAction_, zoomFitAction_,
		toggle3dViewAction_,
		/* grid & snap */ {showGridAction_, gridSettingsAction_, snapAction_, snapToObjectsAction_},
		/* rulers & guides */ {showRulersAction_, showGuidesAction_, clearGuidesAction_},
		showKerfPreviewAction_, showPathOrderAction_, lighterCanvasAction_,
		/* units */ {unitsMmAction_, unitsInAction_},
		/* panels */ {toggleToolsBarAction_, toggleOperationsDockAction_,
					  toggleMaterialsDockAction_, togglePropertiesDockAction_,
					  toggleCameraDockAction_,
					  toggleGrblConnectionDockAction_, toggleGrblMovementDockAction_,
					  toggleGrblQueueDockAction_, toggleGrblConsoleDockAction_,
					  toggleAiToolsDockAction_, toggle3dControlsDockAction_,
					  toggleShapeLibraryDockAction_, toggleAssetLibraryDockAction_,
					  toggleAuxiliaryDockAction_,
					  toggleMachineControlPanelAction_, toggleCamOperationsAction_,
					  toggleMonitoringDashboardAction_, toggleRemoteMonitorAction_,
					  toggleFleetDashboardAction_, toggleProductionAction_,
					  toggleFleetJobRouterAction_, toggleAutomationAction_,
				  toggleProbeAction_, toggleToolLibraryAction_,
				  toggleWorkOffsetsAction_},
		toggleHeightMapAction_,
		resetCanvasCompartmentsAction_);

	// Populate LASER section
	menuCompartment_->populateLaserSection(
		selectMachineAction_, manageMachinesAction_,
		rotarySetupWizardAction_, firmwareUpdateAction_,
		processJobAction_, exportGcodeAction_,
		{frameXtoolWifiAction_, frameSelectionAction_, frameAllAction_, frameOutlineAction_},
		grblSettingsViewerAction_, toggleRuidaEmulatorAction_,
		print3dAction_,
		design3dAction);

	// Populate HELP section
	menuCompartment_->populateHelpSection(keyboardShortcutsAction_,
		openExamplesFolderAction_,
		licenseAction,
		exitAction_);

	// Register with compartment manager
	if (compartmentManager_) {
		compartmentManager_->registerCompartment(QStringLiteral("MenuCompartment"), menuCompartment_, 70);
		compartmentManager_->setCompartmentDefaultPosition(QStringLiteral("MenuCompartment"), QPointF(60, 10));
	}

	menuCompartment_->setVisible(false);

	// Connect hamburger button to toggle menu compartment
	if (menuHamburgerBtn_) {
		connect(menuHamburgerBtn_, &QToolButton::toggled, this, [this](bool checked) {
			if (compartmentManager_) {
				compartmentManager_->setCompartmentVisible(QStringLiteral("MenuCompartment"), checked);
			}
			if (menuCompartment_) {
				menuCompartment_->setVisible(checked);
				if (checked) menuCompartment_->raise();
			}
			// Sync 3D tool compartment burger button state
			if (designCanvas3d_ && designCanvas3d_->toolCompartment()) {
				if (auto *mb = designCanvas3d_->toolCompartment()->menuButton()) {
					QSignalBlocker b(mb);
					mb->setChecked(checked);
				}
			}
		});
	}

	// Sync hamburger button state when compartment is dismissed externally
	if (compartmentManager_ && menuHamburgerBtn_) {
		connect(compartmentManager_, &CanvasCompartmentManager::compartmentDismissed,
				this, [this](const QString &id) {
			if (id == QStringLiteral("MenuCompartment")) {
				QSignalBlocker blocker(menuHamburgerBtn_);
				menuHamburgerBtn_->setChecked(false);
				// Also uncheck 3D tool compartment burger if active
				if (designCanvas3d_ && designCanvas3d_->toolCompartment()) {
					if (auto *mb = designCanvas3d_->toolCompartment()->menuButton()) {
						QSignalBlocker b2(mb);
						mb->setChecked(false);
					}
				}
			}
		});
	}
}

void MainWindow::createDefaultCompartment() {
		defaultCompartment_ = new QWidget();
		defaultCompartment_->setAttribute(Qt::WA_StyledBackground, true);
		defaultCompartment_->setStyleSheet(
			"QWidget { background: transparent; border: none; }");
		
		auto *layout = new QVBoxLayout(defaultCompartment_);
		layout->setContentsMargins(4, 4, 4, 4);
		layout->setSpacing(2);

		// Hamburger menu button - toggles the main menu compartment
		menuHamburgerBtn_ = new QToolButton(defaultCompartment_);
		menuHamburgerBtn_->setToolTip(QStringLiteral("Menu"));
		menuHamburgerBtn_->setIcon(makeHamburgerIcon(QColor(64, 180, 255), QColor(245, 245, 255)));
		menuHamburgerBtn_->setIconSize(QSize(18, 18));
		menuHamburgerBtn_->setFixedSize(40, 40);
		menuHamburgerBtn_->setCheckable(true);
		menuHamburgerBtn_->setCursor(Qt::PointingHandCursor);
		menuHamburgerBtn_->setStyleSheet(
			"QToolButton {"
			"  background: rgba(64, 180, 255, 0.05);"
			"  border: 1px solid rgba(64, 180, 255, 0.15);"
			"  border-radius: 6px;"
			"  padding: 2px;"
			"}"
			"QToolButton:hover {"
			"  background: rgba(64, 180, 255, 0.12);"
			"  border: 1px solid rgba(64, 180, 255, 0.35);"
			"}"
			"QToolButton:checked {"
			"  background: rgba(64, 180, 255, 0.22);"
			"  border: 1px solid rgba(64, 180, 255, 0.60);"
			"}"
			"QToolButton:pressed {"
			"  background: rgba(64, 180, 255, 0.30);"
			"}");
		layout->addWidget(menuHamburgerBtn_, 0, Qt::AlignHCenter);

		auto *menuDivider = new QFrame(defaultCompartment_);
		menuDivider->setFixedHeight(1);
		menuDivider->setStyleSheet(compartment_style::kDividerStyle);
		layout->addWidget(menuDivider);
		layout->addSpacing(2);

		// Global lock aspect ratio toggle - always visible at top
		lockAspectRatioBtn_ = new QToolButton(defaultCompartment_);
		lockAspectRatioBtn_->setText(QString::fromUtf8("\xf0\x9f\x94\x97")); // 🔗
		lockAspectRatioBtn_->setToolTip("Lock aspect ratio (draw + resize)\nShift: temporary constraint");
		lockAspectRatioBtn_->setCheckable(true);
		lockAspectRatioBtn_->setChecked(initialLockAspectEnabled_);
		lockAspectRatioBtn_->setIconSize(QSize(16, 16));
		lockAspectRatioBtn_->setFixedSize(40, 40);
		lockAspectRatioBtn_->setCursor(Qt::PointingHandCursor);
		lockAspectRatioBtn_->setStyleSheet(
			"QToolButton {"
			"  background: rgba(64, 180, 255, 0.05);"
			"  border: 1px solid rgba(64, 180, 255, 0.15);"
			"  border-radius: 6px;"
			"  padding: 2px;"
			"  color: rgba(140, 190, 240, 0.6);"
			"  font-size: 14px;"
			"  font-weight: bold;"
			"}"
			"QToolButton:hover {"
			"  background: rgba(64, 180, 255, 0.12);"
			"  border: 1px solid rgba(64, 180, 255, 0.35);"
			"  color: rgba(140, 190, 240, 0.8);"
			"}"
			"QToolButton:checked {"
			"  background: rgba(64, 180, 255, 0.22);"
			"  border: 1px solid rgba(64, 180, 255, 0.60);"
			"  color: rgba(64, 180, 255, 1.0);"
			"}"
			"QToolButton:pressed {"
			"  background: rgba(64, 180, 255, 0.30);"
			"}");
		layout->addWidget(lockAspectRatioBtn_, 0, Qt::AlignHCenter);

		auto *lockDivider = new QFrame(defaultCompartment_);
		lockDivider->setFixedHeight(1);
		lockDivider->setStyleSheet(compartment_style::kDividerStyle);
		layout->addWidget(lockDivider);
		layout->addSpacing(2);

		auto *groupContainer = new QWidget(defaultCompartment_);
		toolGroupStack_ = new QStackedLayout(groupContainer);
		toolGroupStack_->setContentsMargins(0, 0, 0, 0);
		toolGroupStack_->setSpacing(0);
		layout->addWidget(groupContainer);

		mainToolsGroup_ = new QWidget(groupContainer);
		auto *mainLayout = new QVBoxLayout(mainToolsGroup_);
		mainLayout->setContentsMargins(0, 0, 0, 0);
		mainLayout->setSpacing(2);
		toolGroupStack_->addWidget(mainToolsGroup_);

		shapeToolsGroup_ = new QWidget(groupContainer);
		auto *shapeLayout = new QVBoxLayout(shapeToolsGroup_);
		shapeLayout->setContentsMargins(0, 0, 0, 0);
		shapeLayout->setSpacing(2);
		toolGroupStack_->addWidget(shapeToolsGroup_);
		
		// Helper to add a tool-switching button that directly calls setTool
		auto addToolBtn = [&](QVBoxLayout *targetLayout, const QString &iconName, const QString &tooltip, QAction * /*action*/) {
			auto *btn = new QToolButton(defaultCompartment_);
			btn->setIcon(toolIconFor(iconName, palette()));
			btn->setToolTip(tooltip);
			btn->setIconSize(QSize(20, 20));
			btn->setFixedSize(40, 40);
			btn->setCheckable(false);
			btn->setCursor(Qt::PointingHandCursor);
			btn->setStyleSheet(QStringLiteral(
				"QToolButton {"
				"  background: rgba(12, 18, 28, 0.45);"
				"  border: 1px solid rgba(64, 180, 255, 0.14);"
				"  border-radius: 8px;"
				"  padding: 2px;"
				"}"
				"QToolButton:hover {"
				"  background: rgba(64, 180, 255, 0.12);"
				"  border-top: 1px solid rgba(64, 180, 255, 0.30);"
				"  border-right: 1px solid rgba(64, 180, 255, 0.30);"
				"  border-bottom: 1px solid rgba(64, 180, 255, 0.30);"
				"  border-left: 2px solid rgba(64, 180, 255, 0.5);"
				"}"
				"QToolButton[active=\"true\"] {"
				"  background: rgba(64, 180, 255, 0.20);"
				"  border-top: 1px solid rgba(64, 180, 255, 0.50);"
				"  border-right: 1px solid rgba(64, 180, 255, 0.50);"
				"  border-bottom: 1px solid rgba(64, 180, 255, 0.50);"
				"  border-left: 2px solid rgba(64, 180, 255, 0.9);"
				"}"
				"QToolButton:pressed {"
				"  background: rgba(64, 180, 255, 0.26);"
				"}"));
			targetLayout->addWidget(btn, 0, Qt::AlignHCenter);
			return btn;
		};
		auto addIconBtn = [&](QVBoxLayout *targetLayout, const QIcon &icon, const QString &tooltip, QAction *action) {
			auto *btn = new QToolButton(defaultCompartment_);
			btn->setIcon(icon);
			btn->setToolTip(tooltip);
			btn->setIconSize(QSize(18, 18));
			btn->setFixedSize(40, 40);
			btn->setCheckable(false);
			btn->setCursor(Qt::PointingHandCursor);
			btn->setStyleSheet(QStringLiteral(
				"QToolButton {"
				"  background: rgba(12, 18, 28, 0.45);"
				"  border: 1px solid rgba(64, 180, 255, 0.14);"
				"  border-radius: 8px;"
				"  padding: 2px;"
				"}"
				"QToolButton:hover {"
				"  background: rgba(64, 180, 255, 0.12);"
				"  border: 1px solid rgba(64, 180, 255, 0.30);"
				"}"
				"QToolButton:pressed {"
				"  background: rgba(64, 180, 255, 0.26);"
				"}"));
			if (action) {
				btn->setEnabled(action->isEnabled());
				connect(action, &QAction::changed, btn, [btn, action]() {
					btn->setEnabled(action->isEnabled());
				});
				connect(btn, &QToolButton::clicked, action, &QAction::trigger);
			}
			targetLayout->addWidget(btn, 0, Qt::AlignHCenter);
			return btn;
		};
		
		// Map of compartment buttons for visual sync
		auto &toolBtns = compartmentToolButtons_;
		toolBtns.clear();
		
		auto wireToolBtn = [&](QToolButton *btn, QAction *act, auto toolEnum) {
			connect(btn, &QToolButton::clicked, this, [this, act, toolEnum]() {
				if (!preview_) return;
				preview_->setTool(toolEnum);
				if (act) act->setChecked(true);
				hideToolStatusLabels();
			});
			toolBtns.push_back({btn, act});
		};
		
		auto makeGroupLabel = [&](const QString &text) -> QLabel* {
			auto *lbl = new QLabel(text, mainToolsGroup_);
			lbl->setAlignment(Qt::AlignCenter);
			lbl->setStyleSheet(compartment_style::kGroupLabelStyle);
			return lbl;
		};
		auto makeGroupDivider = [&]() -> QFrame* {
			auto *div = new QFrame(mainToolsGroup_);
			div->setFixedHeight(1);
			div->setStyleSheet(compartment_style::kDividerStyle);
			return div;
		};

		// Selection & editing
		auto *selBtn = addToolBtn(mainLayout, "select", "Select (V)", toolSelectAction_);
		wireToolBtn(selBtn, toolSelectAction_, SvgView::Tool::Select);
		
		mainLayout->addWidget(makeGroupDivider());
		mainLayout->addWidget(makeGroupLabel(QStringLiteral("DRAW")));

		// Shapes
		auto *rectBtn = addToolBtn(mainLayout, "rect", "Rectangle (R)", toolRectAction_);
		wireToolBtn(rectBtn, toolRectAction_, SvgView::Tool::Rect);
		
		auto *circBtn = addToolBtn(mainLayout, "circle", "Ellipse (E)", toolCircleAction_);
		wireToolBtn(circBtn, toolCircleAction_, SvgView::Tool::Circle);
		
		if (addPolygonAction_) {
			auto *polyBtn = addToolBtn(mainLayout, "hex", "Polygon", addPolygonAction_);
			connect(polyBtn, &QToolButton::clicked, addPolygonAction_, &QAction::trigger);
		}
		
		auto *lineBtn = addToolBtn(mainLayout, "line", "Line (L)", toolLineAction_);
		wireToolBtn(lineBtn, toolLineAction_, SvgView::Tool::Line);
		
		mainLayout->addWidget(makeGroupDivider());
		mainLayout->addWidget(makeGroupLabel(QStringLiteral("PATH")));

		// Drawing
		auto *pencilBtn = addToolBtn(mainLayout, "pencil", "Pencil (P)", toolPencilAction_);
		wireToolBtn(pencilBtn, toolPencilAction_, SvgView::Tool::Pencil);
		
		auto *penBtn = addToolBtn(mainLayout, "pen", "Pen (B)", toolBezierPenAction_);
		connect(penBtn, &QToolButton::clicked, this, [this]() {
			if (!preview_) return;
			preview_->setTool(SvgView::Tool::BezierPen);
			if (toolBezierPenAction_) toolBezierPenAction_->setChecked(true);
			hideToolStatusLabels();
			statusBar()->showMessage("Pen: click points, drag for curves, Enter to finish, Esc to cancel", 3200);
		});
		toolBtns.push_back({penBtn, toolBezierPenAction_});
		
		auto *textBtn = addToolBtn(mainLayout, "text", "Text (T)", toolTextAction_);
		wireToolBtn(textBtn, toolTextAction_, SvgView::Tool::Text);
		
		mainLayout->addWidget(makeGroupDivider());
		mainLayout->addWidget(makeGroupLabel(QStringLiteral("UTIL")));

		// Measure
		auto *measBtn = addToolBtn(mainLayout, "measure", "Measure (M)", toolMeasureAction_);
		connect(measBtn, &QToolButton::clicked, this, [this]() {
			if (!preview_) return;
			preview_->setTool(SvgView::Tool::Measure);
			if (toolMeasureAction_) toolMeasureAction_->setChecked(true);
			hideToolStatusLabels(false, true);
			if (measureStatusLabel_) {
				measureStatusLabel_->setText(QString("Measure: %1 %2")
					.arg(0.0, 0, 'f', 3)
					.arg(statusUnitSuffix()));
			}
			statusBar()->showMessage("Measure: click and drag between two points", 2600);
		});
		toolBtns.push_back({measBtn, toolMeasureAction_});
		
		// Import (non-tool, just triggers action)
		auto *importBtn = addToolBtn(mainLayout, "import", "Import Image", importImageIntoLayerAction_);
		if (importImageIntoLayerAction_) {
			connect(importBtn, &QToolButton::clicked, importImageIntoLayerAction_, &QAction::trigger);
		}
		
		// Sync visual active state: when any tool action changes, update all buttons
		for (auto &entry : toolBtns) {
			if (entry.action && entry.action->isCheckable()) {
				connect(entry.action, &QAction::toggled, entry.btn, [entry](bool checked) {
					entry.btn->setProperty("active", checked);
					entry.btn->style()->unpolish(entry.btn);
					entry.btn->style()->polish(entry.btn);
					entry.btn->update();
				});
				// Set initial state
				entry.btn->setProperty("active", entry.action->isChecked());
			}
		}
		
		mainLayout->addStretch();

#ifdef Q_OS_ANDROID
		// Android: canvas control icons at bottom of tool compartment
		// These replace the status bar pills that don't fit on mobile
		auto *canvasDivider = new QFrame(defaultCompartment_);
		canvasDivider->setFixedHeight(1);
		canvasDivider->setStyleSheet(
			"background: rgba(64, 180, 255, 0.18);"
			"border: none;"
			"margin: 3px 6px;"
		);
		mainLayout->addWidget(canvasDivider);
		mainLayout->addSpacing(2);

		auto makeToggleIcon = [&](const QString &emoji, const QString &tooltip) {
			auto *btn = new QToolButton(defaultCompartment_);
			btn->setText(emoji);
			btn->setToolTip(tooltip);
			btn->setFixedSize(40, 40);
			btn->setCheckable(true);
			btn->setCursor(Qt::PointingHandCursor);
			btn->setStyleSheet(
				"QToolButton {"
				"  background: rgba(64, 180, 255, 0.05);"
				"  border: 1px solid rgba(64, 180, 255, 0.15);"
				"  border-radius: 6px;"
				"  padding: 2px;"
				"  color: rgba(140, 190, 240, 0.5);"
				"  font-size: 16px;"
				"}"
				"QToolButton:hover {"
				"  background: rgba(64, 180, 255, 0.12);"
				"  border: 1px solid rgba(64, 180, 255, 0.35);"
				"  color: rgba(140, 190, 240, 0.8);"
				"}"
				"QToolButton:checked {"
				"  background: rgba(64, 180, 255, 0.22);"
				"  border: 1px solid rgba(64, 180, 255, 0.60);"
				"  color: rgba(64, 180, 255, 1.0);"
				"}"
				"QToolButton:pressed {"
				"  background: rgba(64, 180, 255, 0.30);"
				"}");
			mainLayout->addWidget(btn, 0, Qt::AlignHCenter);
			return btn;
		};

		// Snap toggle
		snapToggleBtn_ = makeToggleIcon(QString::fromUtf8("\u2b8c"), "Snap to grid");
		snapToggleBtn_->setText(QString::fromUtf8("\xf0\x9f\xa7\xb2")); // 🧲 magnet
		snapToggleBtn_->setChecked(snapEnabled_);
		connect(snapToggleBtn_, &QToolButton::toggled, this, [this](bool on) {
			snapEnabled_ = on;
			if (preview_) preview_->setSnapEnabled(on);
			updateSnapGridStatus();
		});

		// Grid toggle
		gridToggleBtn_ = makeToggleIcon(QString::fromUtf8("#"), "Show grid");
		gridToggleBtn_->setText(QString::fromUtf8("\xf0\x9f\x94\xb2")); // 🔲 grid-ish
		gridToggleBtn_->setChecked(preview_ && preview_->isGridEnabled());
		connect(gridToggleBtn_, &QToolButton::toggled, this, [this](bool on) {
			if (preview_) preview_->setGridEnabled(on);
			updateSnapGridStatus();
		});

		// Canvas background toggle (light/dark)
		bgToggleBtn_ = makeToggleIcon(QString::fromUtf8("\u2600"), "Light/dark canvas");
		bgToggleBtn_->setText(QString::fromUtf8("\xf0\x9f\x8c\x93")); // 🌓 half moon
		bgToggleBtn_->setChecked(preview_ && preview_->isCanvasBackgroundLight());
		connect(bgToggleBtn_, &QToolButton::toggled, this, [this](bool on) {
			if (preview_) preview_->setCanvasBackgroundLight(on);
			updateSnapGridStatus();
		});

		// Machine (opens machine manager compartment)
		machineToggleBtn_ = makeToggleIcon(QString::fromUtf8("\u2699"), "Machine");
		machineToggleBtn_->setText(QString::fromUtf8("\xe2\x9a\x99\xef\xb8\x8f")); // ⚙️
		machineToggleBtn_->setCheckable(false);
		connect(machineToggleBtn_, &QToolButton::clicked, this, [this]() {
			if (compartmentManager_) {
				bool vis = compartmentManager_->isCompartmentVisible("MachineManager");
				compartmentManager_->setCompartmentVisible("MachineManager", !vis);
			}
		});

		// Material library (opens material compartment)
		materialToggleBtn_ = makeToggleIcon(QString::fromUtf8("\U0001F4E6"), "Materials");
		materialToggleBtn_->setText(QString::fromUtf8("\xf0\x9f\x93\x8b")); // 📋 clipboard
		materialToggleBtn_->setCheckable(false);
		connect(materialToggleBtn_, &QToolButton::clicked, this, [this]() {
			if (compartmentManager_) {
				bool vis = compartmentManager_->isCompartmentVisible("MaterialsLibrary");
				compartmentManager_->setCompartmentVisible("MaterialsLibrary", !vis);
			}
		});

		mainLayout->addSpacing(2);
#endif
		
		// Shape tools group (shown on vector selection)
		const QColor boolAccent(255, 140, 50);
		const QColor boolStroke(220, 190, 160);
		
		auto *shapeSelBtn = addToolBtn(shapeLayout, "select", "Select (V)", toolSelectAction_);
		wireToolBtn(shapeSelBtn, toolSelectAction_, SvgView::Tool::Select);
		shapeLayout->addSpacing(2);

		auto *nodesBtn = addToolBtn(shapeLayout, "nodes", "Edit Nodes (A)", toolEditNodesAction_);
		connect(nodesBtn, &QToolButton::clicked, this, [this]() {
			if (!preview_) return;
			preview_->setTool(SvgView::Tool::EditNodes);
			if (toolEditNodesAction_) toolEditNodesAction_->setChecked(true);
			hideToolStatusLabels(true);
		});
		toolBtns.push_back({nodesBtn, toolEditNodesAction_});

		shapeLayout->addSpacing(2);
		if (groupAction_) {
			addIconBtn(shapeLayout, groupAction_->icon(), "Group (Ctrl+G)", groupAction_);
		}
		if (ungroupAction_) {
			addIconBtn(shapeLayout, ungroupAction_->icon(), "Ungroup (Ctrl+Shift+G)", ungroupAction_);
		}

		shapeLayout->addSpacing(2);
		{
			auto *alignMenuBtn = new QToolButton(defaultCompartment_);
			alignMenuBtn->setAutoRaise(true);
			alignMenuBtn->setPopupMode(QToolButton::InstantPopup);
			alignMenuBtn->setToolTip("Align / Distribute");
			alignMenuBtn->setIconSize(QSize(18, 18));
			alignMenuBtn->setFixedSize(40, 40);
			alignMenuBtn->setCursor(Qt::PointingHandCursor);
			alignMenuBtn->setStyleSheet(QStringLiteral(
				"QToolButton {"
				"  background: rgba(12, 18, 28, 0.45);"
				"  border: 1px solid rgba(64, 180, 255, 0.14);"
				"  border-radius: 8px;"
				"  padding: 2px;"
				"}"
				"QToolButton:hover {"
				"  background: rgba(64, 180, 255, 0.12);"
				"  border: 1px solid rgba(64, 180, 255, 0.30);"
				"}"
				"QToolButton:pressed {"
				"  background: rgba(64, 180, 255, 0.26);"
				"}"));
			if (alignHCenterAction_) {
				alignMenuBtn->setIcon(alignHCenterAction_->icon());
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
			shapeLayout->addWidget(alignMenuBtn, 0, Qt::AlignHCenter);
		}

		{
			auto *arrangeMenuBtn = new QToolButton(defaultCompartment_);
			arrangeMenuBtn->setAutoRaise(true);
			arrangeMenuBtn->setPopupMode(QToolButton::InstantPopup);
			arrangeMenuBtn->setToolTip("Arrange");
			arrangeMenuBtn->setIconSize(QSize(18, 18));
			arrangeMenuBtn->setFixedSize(40, 40);
			arrangeMenuBtn->setCursor(Qt::PointingHandCursor);
			arrangeMenuBtn->setStyleSheet(QStringLiteral(
				"QToolButton {"
				"  background: rgba(12, 18, 28, 0.45);"
				"  border: 1px solid rgba(64, 180, 255, 0.14);"
				"  border-radius: 8px;"
				"  padding: 2px;"
				"}"
				"QToolButton:hover {"
				"  background: rgba(64, 180, 255, 0.12);"
				"  border: 1px solid rgba(64, 180, 255, 0.30);"
				"}"
				"QToolButton:pressed {"
				"  background: rgba(64, 180, 255, 0.26);"
				"}"));
			if (bringToFrontAction_) {
				arrangeMenuBtn->setIcon(bringToFrontAction_->icon());
			}
			auto *arrangeMenu = new QMenu(arrangeMenuBtn);
			if (bringToFrontAction_) arrangeMenu->addAction(bringToFrontAction_);
			if (sendToBackAction_) arrangeMenu->addAction(sendToBackAction_);
			arrangeMenu->addSeparator();
			if (bringForwardAction_) arrangeMenu->addAction(bringForwardAction_);
			if (sendBackwardAction_) arrangeMenu->addAction(sendBackwardAction_);
			arrangeMenuBtn->setMenu(arrangeMenu);
			shapeLayout->addWidget(arrangeMenuBtn, 0, Qt::AlignHCenter);
		}
		shapeLayout->addSpacing(4);
		
		boolUnionBtn_ = addIconBtn(shapeLayout, makeBooleanIcon(BooleanOp::Union, boolAccent, boolStroke), "Union", boolUnionAction_);
		boolSubtractBtn_ = addIconBtn(shapeLayout, makeBooleanIcon(BooleanOp::Subtract, boolAccent, boolStroke), "Subtract", boolSubtractAction_);
		boolIntersectBtn_ = addIconBtn(shapeLayout, makeBooleanIcon(BooleanOp::Intersect, boolAccent, boolStroke), "Intersect", boolIntersectAction_);
		// Install event filters for live preview on hover
		if (boolUnionBtn_) boolUnionBtn_->installEventFilter(this);
		if (boolSubtractBtn_) boolSubtractBtn_->installEventFilter(this);
		if (boolIntersectBtn_) boolIntersectBtn_->installEventFilter(this);
		if (cropToShapeAction_) addIconBtn(shapeLayout, cropToShapeAction_->icon(), "Crop to Shape", cropToShapeAction_);
		reversePathBtn_ = addIconBtn(shapeLayout, makeArrowDownIcon(boolAccent, boolStroke), "Reverse Path", reversePathAction_);
		releasePathBtn_ = addIconBtn(shapeLayout, makeArrowUpIcon(boolAccent, boolStroke), "Release Path", releasePathAction_);
		
		shapeLayout->addStretch();
		
		// Image tools group (shown on raster image selection)
		imageToolsGroup_ = new QWidget(groupContainer);
		auto *imageLayout = new QVBoxLayout(imageToolsGroup_);
		imageLayout->setContentsMargins(0, 0, 0, 0);
		imageLayout->setSpacing(2);
		toolGroupStack_->addWidget(imageToolsGroup_);
		
		const QColor imageAccent(100, 200, 255);
		const QColor imageStroke(180, 220, 255);
		
		auto *imageSelBtn = addToolBtn(imageLayout, "select", "Select (V)", toolSelectAction_);
		wireToolBtn(imageSelBtn, toolSelectAction_, SvgView::Tool::Select);
		imageLayout->addSpacing(2);

		rasterSettingsBtn_ = addIconBtn(imageLayout, makeRasterSettingsIcon(imageAccent, imageStroke), "Raster Settings", nullptr);
		rasterSettingsBtn_->setCheckable(true);
		connect(rasterSettingsBtn_, &QToolButton::toggled, this, [this](bool checked) {
			if (!rasterSettingsDock_) return;
			rasterSettingsDock_->setVisible(checked);
			if (checked) rasterSettingsDock_->raise();
		});
		if (rasterSettingsDock_) {
			QSignalBlocker b(rasterSettingsBtn_);
			rasterSettingsBtn_->setChecked(rasterSettingsDock_->isVisible());
		}
		
		imageLayout->addSpacing(4);

		cropBtn_ = addToolBtn(imageLayout, "crop", "Crop Image", toolCropAction_);
		wireToolBtn(cropBtn_, toolCropAction_, SvgView::Tool::Crop);

		imageLayout->addSpacing(4);
		
		traceBtn_ = addToolBtn(imageLayout, "trace", "Trace Image (vectorize)", traceImageAction_);
		if (traceImageAction_) {
			connect(traceBtn_, &QToolButton::clicked, traceImageAction_, &QAction::trigger);
		}
		
		imageLayout->addSpacing(4);
		
		maskBtn_ = addIconBtn(imageLayout, makeMaskIcon(imageAccent, imageStroke), "Mask", layerMaskAction_);
		
		imageLayout->addSpacing(4);
		
		aiToolsBtn_ = addIconBtn(imageLayout, makeAiToolsIcon(imageAccent, imageStroke), "AI Tools", nullptr);
		connect(aiToolsBtn_, &QToolButton::clicked, this, [this] {
			if (!aiToolsCompartment_) return;
			const bool isVisible = aiToolsCompartment_->isVisible();
			aiToolsCompartment_->setVisible(!isVisible);
			if (!isVisible) aiToolsCompartment_->raise();
		});
		
		imageLayout->addStretch();
		
		toolGroupStack_->setCurrentIndex(0);
		
		leftToolCompartmentStack_->addWidget(defaultCompartment_);
	}

void MainWindow::createRasterCompartment() {
		// Raster overlay - floats at bottom of canvas (like selection/camera overlays)
		rasterCompartment_ = new QWidget(canvasContainer_);
		rasterCompartment_->setObjectName(QStringLiteral("RasterCompartmentOverlay"));
		rasterCompartment_->setAttribute(Qt::WA_StyledBackground, true);
		rasterCompartment_->setStyleSheet(
			"QWidget#RasterCompartmentOverlay {"
			" background: qlineargradient(x1:0, y1:0, x2:1, y2:0,"
			"   stop:0 rgba(18, 22, 32, 0.95), stop:0.5 rgba(14, 18, 28, 0.93),"
			"   stop:1 rgba(10, 14, 22, 0.90));"
			" border: 1px solid rgba(64, 180, 255, 0.20);"
			" border-top: 1px solid rgba(100, 200, 255, 0.28);"
			" border-radius: 12px;"
			"}"
			"QLabel { color: rgba(160, 200, 245, 0.85); font-size: 9px; font-weight: 600;"
			"  background: transparent; border: none; }"
			"QComboBox, QSpinBox { background: rgba(22, 28, 38, 0.9); color: #d8e4f0;"
			"  border: 1px solid rgba(64, 180, 255, 0.22); border-radius: 6px;"
			"  padding: 3px 6px; font-size: 10px; }"
			"QComboBox:hover, QSpinBox:hover { border: 1px solid rgba(64, 180, 255, 0.45); }"
			"QComboBox::drop-down { border: none; padding-right: 4px; }"
			"QPushButton {"
			"  background: rgba(64, 180, 255, 0.12);"
			"  color: rgba(180, 220, 255, 0.95); border: 1px solid rgba(64, 180, 255, 0.35);"
			"  border-radius: 6px; padding: 5px 12px; font-weight: 600; font-size: 10px; }"
			"QPushButton:hover {"
			"  background: rgba(64, 180, 255, 0.22);"
			"  border: 1px solid rgba(64, 180, 255, 0.55); color: #fff; }"
			"QPushButton:pressed { background: rgba(64, 180, 255, 0.30); }");
		
		// Horizontal layout for bottom bar
		auto *layout = new QHBoxLayout(rasterCompartment_);
		layout->setContentsMargins(10, 6, 10, 6);
		layout->setSpacing(10);
		
		// Title pill
		auto *titleLabel = new QLabel("RASTER", rasterCompartment_);
		titleLabel->setStyleSheet(
			"font-size: 9px; font-weight: 700; color: rgba(64, 180, 255, 0.95);"
			"letter-spacing: 1.5px; background: rgba(64, 180, 255, 0.08);"
			"border: 1px solid rgba(64, 180, 255, 0.2); border-radius: 8px;"
			"padding: 2px 8px;");
		layout->addWidget(titleLabel);
		
		// Separator
		auto *sep1 = new QFrame(rasterCompartment_);
		sep1->setFrameShape(QFrame::VLine);
		sep1->setStyleSheet("color: rgba(64, 180, 255, 0.3);");
		layout->addWidget(sep1);
		
		// Mode
		layout->addWidget(new QLabel("Mode:", rasterCompartment_));
		auto *modeCombo = new QComboBox(rasterCompartment_);
		populateRasterModeCombo(modeCombo, true);
		modeCombo->setMinimumWidth(140);
		layout->addWidget(modeCombo);
		
		// Wire mode combo to raster override system
		connect(modeCombo, &QComboBox::activated, this, [this, modeCombo](int) {
			if (syncingRasterUi_) return;
			const int mode = modeCombo->currentData().toInt();
			if (mode < 0) {
				setRasterOverridesEnabledForSelectedImage(false);
				return;
			}
			setRasterOverridesEnabledForSelectedImage(true);
			setRasterOverrideFieldForSelectedImage("Raster Mode", [mode](laserapp::SvgShape &s) {
				s.rasterModeOverride = mode;
			});
			// Sync the other raster mode combo if present
			if (rasterModeCombo_) {
				syncingRasterUi_ = true;
				const int idx = rasterModeCombo_->findData(mode);
				if (idx >= 0) rasterModeCombo_->setCurrentIndex(idx);
				syncingRasterUi_ = false;
			}
		});
		rasterBarModeCombo_ = modeCombo;
		
		// DPI
		layout->addWidget(new QLabel("DPI:", rasterCompartment_));
		auto *dpiCombo = new QComboBox(rasterCompartment_);
		dpiCombo->addItem("127", 127);
		dpiCombo->addItem("254", 254);
		dpiCombo->addItem("318", 318);
		dpiCombo->addItem("508", 508);
		dpiCombo->setCurrentIndex(1);
		dpiCombo->setFixedWidth(60);
		layout->addWidget(dpiCombo);
		
		// Levels
		layout->addWidget(new QLabel("Levels:", rasterCompartment_));
		auto *levelsSpin = new QSpinBox(rasterCompartment_);
		levelsSpin->setRange(2, 256);
		levelsSpin->setValue(16);
		levelsSpin->setFixedWidth(50);
		layout->addWidget(levelsSpin);
		
		// Separator
		auto *sep2 = new QFrame(rasterCompartment_);
		sep2->setFrameShape(QFrame::VLine);
		sep2->setStyleSheet("color: rgba(64, 180, 255, 0.3);");
		layout->addWidget(sep2);
		
		// Action buttons
		auto *traceBtn = new QPushButton("Trace", rasterCompartment_);
		traceBtn->setIcon(toolIconFor("trace", palette()));
		layout->addWidget(traceBtn);
		connect(traceBtn, &QPushButton::clicked, this, [this] {
			if (toolTraceAction_) toolTraceAction_->trigger();
		});
		
		auto *cropBtn = new QPushButton("Crop", rasterCompartment_);
		cropBtn->setIcon(toolIconFor("crop", palette()));
		layout->addWidget(cropBtn);
		connect(cropBtn, &QPushButton::clicked, this, [this] {
			if (toolCropAction_) toolCropAction_->trigger();
		});
		
		auto *selectBtn = new QPushButton("Select", rasterCompartment_);
		selectBtn->setIcon(toolIconFor("select", palette()));
		layout->addWidget(selectBtn);
		connect(selectBtn, &QPushButton::clicked, this, [this] {
			if (toolSelectAction_) toolSelectAction_->trigger();
		});
		
		// AI Tools button
		auto *aiBtn = new QPushButton("AI", rasterCompartment_);
		aiBtn->setIcon(toolIconFor("ai", palette()));
		aiBtn->setToolTip("Toggle AI Tools - Remove background, upscale, enhance");
		aiBtn->setStyleSheet(
			"QPushButton {"
			"  background: rgba(160, 80, 255, 0.12);"
			"  color: rgba(220, 190, 255, 0.95); border: 1px solid rgba(160, 80, 255, 0.35);"
			"  border-radius: 6px; padding: 5px 12px; font-weight: 600; font-size: 10px; }"
			"QPushButton:hover {"
			"  background: rgba(160, 80, 255, 0.22);"
			"  border: 1px solid rgba(160, 80, 255, 0.55); color: #fff; }"
			"QPushButton:pressed { background: rgba(160, 80, 255, 0.30); }");
		layout->addWidget(aiBtn);
		connect(aiBtn, &QPushButton::clicked, this, [this] {
			if (aiToolsCompartment_) {
				const bool isVisible = aiToolsCompartment_->isVisible();
				aiToolsCompartment_->setVisible(!isVisible);
				if (!isVisible) {
					aiToolsCompartment_->raise();
				}
			}
		});
		
		// Position at bottom-left of canvas
		if (auto *cGrid = qobject_cast<QGridLayout*>(canvasContainer_->layout())) {
			cGrid->addWidget(rasterCompartment_, 1, 1, Qt::AlignBottom | Qt::AlignLeft);
		}
		
		// Shadow for raster bar
		{
			auto *shadow = new QGraphicsDropShadowEffect(rasterCompartment_);
			shadow->setBlurRadius(20);
			shadow->setColor(QColor(20, 100, 200, 60));
			shadow->setOffset(0, -3);
			rasterCompartment_->setGraphicsEffect(shadow);
		}
		rasterCompartment_->setVisible(false);  // Hidden until raster image selected
		rasterCompartment_->raise();
	}

	

				dialogs_chunk1::traceSelectedImage(this);
			});
		}

		auto applySize = [this](bool editedWidth) {
			if (syncingTransformUi_) return;
			if (!structuredDoc_.has_value() || !preview_ || !preview_->isStructuredMode()) return;
			if (lastSelectionIndices_.isEmpty()) return;
			const double oldW = lastSelectionBounds_.width();
			const double oldH = lastSelectionBounds_.height();
			if (!(oldW > 1e-9 && oldH > 1e-9)) {
				statusBar()->showMessage("Selection has zero size; can't set dimensions.", 2500);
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
	}

	void createLayersDock() {
		layersDock_ = new QDockWidget("Layers", this);
		layersDock_->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
		layersDock_->setFeatures(QDockWidget::NoDockWidgetFeatures);

		auto *container = new QWidget(layersDock_);
		auto *layout = new QVBoxLayout(container);
		layout->setContentsMargins(6, 6, 6, 6);
		layout->setSpacing(6);

		layersList_ = new QListWidget(container);
		layersList_->setSelectionMode(QAbstractItemView::SingleSelection);
		// Allow internal drag & drop to reorder layers visually.
		layersList_->setDragEnabled(true);
		layersList_->setAcceptDrops(true);
		layersList_->setDropIndicatorShown(true);
		layersList_->setDragDropMode(QAbstractItemView::InternalMove);
		layersList_->setDefaultDropAction(Qt::MoveAction);
		layout->addWidget(layersList_, 1);

		moveToLayerButton_ = new QPushButton("Move Selection Here", container);
		layout->addWidget(moveToLayerButton_, 0);

		moveToNextLayerButton_ = new QPushButton("Move Selection To Next", container);
		layout->addWidget(moveToNextLayerButton_, 0);

		addLayerButton_ = new QPushButton("Add Layer", container);
		layout->addWidget(addLayerButton_, 0);

		layersDock_->setWidget(container);
		// Don't add to left dock area - using canvas overlay positioning instead (main.cpp)
		// addDockWidget(Qt::LeftDockWidgetArea, layersDock_);
		if (toggleLayersDockAction_) {
			QSignalBlocker b(toggleLayersDockAction_);
			toggleLayersDockAction_->setChecked(layersDock_->isVisible());
			connect(toggleLayersDockAction_, &QAction::toggled, this, [this](bool visible) {
				if (layersDock_) layersDock_->setVisible(visible);
			});
			connect(layersDock_, &QDockWidget::visibilityChanged, this, [this](bool visible) {
				if (!toggleLayersDockAction_) return;
				QSignalBlocker b2(toggleLayersDockAction_);
				toggleLayersDockAction_->setChecked(visible);
			});
		}

		connect(layersList_, &QListWidget::currentRowChanged, this, [this](int row) {
			if (row >= 0) {
				activeLayerIndex_ = row;
			}
		});
		// When the user moves rows in the list, update the document layer ordering
		// and push an undo command. We store the original layer index in each
		// QListWidgetItem's Qt::UserRole so we can remap after the visual move.
		connect(layersList_->model(), &QAbstractItemModel::rowsMoved, this, [this](const QModelIndex &parent, int start, int end, const QModelIndex &destination, int row) {
			Q_UNUSED(parent);
			Q_UNUSED(start);
			Q_UNUSED(end);
			Q_UNUSED(destination);
			Q_UNUSED(row);
			if (syncingLayersUi_) return;
			if (!structuredDoc_.has_value()) return;
			const auto before = *structuredDoc_;
			// Build new layer order from the list widget's item UserRole mapping.
			QVector<laserapp::SvgLayer> newLayers;
			newLayers.reserve(layersTable_->rowCount());
			QVector<int> oldToNew(before.layers.size(), -1);
			for (int i = 0; i < layersTable_->rowCount(); ++i) {
				auto *it = layersTable_->item(i, 0);
				int oldIdx = it->data(Qt::UserRole).toInt();
				if (oldIdx < 0 || oldIdx >= before.layers.size()) {
					oldIdx = i;
				}
				newLayers.push_back(before.layers[oldIdx]);
				oldToNew[oldIdx] = i;
			}
			// Build the after-document and remap shape layer indices.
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
			undoStack_.push(new ReplaceDocumentCommand(this, "Reorder Layers", before, after));
		});
		connect(addLayerButton_, &QPushButton::clicked, this, [this] {
			addLayer();
		});
		connect(moveToLayerButton_, &QPushButton::clicked, this, [this] {
			moveSelectionToLayer(activeLayerIndex_);
		});
		connect(moveToNextLayerButton_, &QPushButton::clicked, this, [this] {
			moveSelectionToNextLayer();
		});

		setLayersUiEnabled(false);
	}

	static QString opTypeToDisplayName(laserapp::LayerOperationType t) {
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
			case 1: return laserapp::LayerOperationType::Engrave;
			case 2: return laserapp::LayerOperationType::Tool;
			case 3: return laserapp::LayerOperationType::Label;
			default: return laserapp::LayerOperationType::Cut;
		}
	}

	static int opTypeToIndex(laserapp::LayerOperationType t) {
		switch (t) {
			case laserapp::LayerOperationType::Cut: return 0;
			case laserapp::LayerOperationType::Engrave: return 1;
			case laserapp::LayerOperationType::Tool: return 2;
			case laserapp::LayerOperationType::Label: return 3;
		}
		return 0;
	}

	static QString engraveModeToDisplayName(laserapp::EngraveMode m) {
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

	void createOperationsDock() {
		operationsDock_ = new QDockWidget("Cuts / Layers", this);
		operationsDock_->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
		operationsDock_->setFeatures(QDockWidget::NoDockWidgetFeatures);

		auto *container = new QWidget(operationsDock_);
		auto *layout = new QVBoxLayout(container);
		layout->setContentsMargins(6, 6, 6, 6);
		layout->setSpacing(6);

		auto *opsTable = new ReorderableOperationsTable(container);
		operationsTable_ = opsTable;
		operationsTable_->setColumnCount(6);
		operationsTable_->setHorizontalHeaderLabels({"Layer", "Type", "Mode", "Speed", "Power", "Passes"});
		operationsTable_->verticalHeader()->setVisible(false);
		operationsTable_->setAlternatingRowColors(true);
		operationsTable_->setShowGrid(false);
		// The dock is narrow; keep the horizontal scrollbar visible so Speed/Power/Passes are discoverable.
		operationsTable_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
		operationsTable_->horizontalHeader()->setStretchLastSection(true);
		operationsTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
		operationsTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
		operationsTable_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
		operationsTable_->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
		operationsTable_->horizontalHeader()->setSectionResizeMode(4, QHeaderView::ResizeToContents);
		operationsTable_->horizontalHeader()->setSectionResizeMode(5, QHeaderView::ResizeToContents);
		layout->addWidget(operationsTable_, 1);

		// Layer actions live here now (Operations replaces the Layers panel).
		auto *actionsRow = new QWidget(container);
		auto *actionsLayout = new QHBoxLayout(actionsRow);
		actionsLayout->setContentsMargins(0, 0, 0, 0);
		actionsLayout->setSpacing(6);

		addLayerButton_ = new QToolButton(actionsRow);
		addLayerButton_->setToolButtonStyle(Qt::ToolButtonIconOnly);
		addLayerButton_->setAutoRaise(true);
		addLayerButton_->setIcon(makeAddLayerIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));
		addLayerButton_->setToolTip("Add layer");
		actionsLayout->addWidget(addLayerButton_);

		deleteLayerButton_ = new QToolButton(actionsRow);
		deleteLayerButton_->setToolButtonStyle(Qt::ToolButtonIconOnly);
		deleteLayerButton_->setAutoRaise(true);
		deleteLayerButton_->setIcon(makeDeleteIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));
		deleteLayerButton_->setToolTip("Delete active layer");
		actionsLayout->addWidget(deleteLayerButton_);

		moveToLayerButton_ = new QToolButton(actionsRow);
		moveToLayerButton_->setToolButtonStyle(Qt::ToolButtonIconOnly);
		moveToLayerButton_->setAutoRaise(true);
		moveToLayerButton_->setIcon(makeArrowRightIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));
		moveToLayerButton_->setToolTip("Move selection to active layer");
		actionsLayout->addWidget(moveToLayerButton_);

		moveToNextLayerButton_ = new QToolButton(actionsRow);
		moveToNextLayerButton_->setToolButtonStyle(Qt::ToolButtonIconOnly);
		moveToNextLayerButton_->setAutoRaise(true);
		moveToNextLayerButton_->setIcon(makeArrowDownIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));
		moveToNextLayerButton_->setToolTip("Move selection to next layer");
		actionsLayout->addWidget(moveToNextLayerButton_);

		auto *detailsBtn = new QToolButton(actionsRow);
		detailsBtn->setToolButtonStyle(Qt::ToolButtonIconOnly);
		detailsBtn->setAutoRaise(true);
		detailsBtn->setCheckable(true);
		detailsBtn->setChecked(false);
		detailsBtn->setIcon(makeDetailsIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));
		detailsBtn->setToolTip("Show layer properties");
		actionsLayout->addWidget(detailsBtn);

		actionsLayout->addStretch(1);
		layout->addWidget(actionsRow, 0);

		auto setDetailsVisible = [this](bool visible) {
			if (!operationsTable_) return;
			for (int c = 1; c < operationsTable_->columnCount(); ++c) {
				operationsTable_->setColumnHidden(c, !visible);
			}
			operationsTable_->setHorizontalScrollBarPolicy(visible ? Qt::ScrollBarAlwaysOn : Qt::ScrollBarAlwaysOff);
		};
		setDetailsVisible(false);
		connect(detailsBtn, &QToolButton::toggled, this, [setDetailsVisible](bool visible) {
			setDetailsVisible(visible);
		});

		operationsDock_->setWidget(container);
		addDockWidget(Qt::RightDockWidgetArea, operationsDock_);
		if (toggleOperationsDockAction_) {
			QSignalBlocker b(toggleOperationsDockAction_);
			toggleOperationsDockAction_->setChecked(operationsDock_->isVisible());
			connect(toggleOperationsDockAction_, &QAction::toggled, this, [this](bool visible) {
				if (operationsDock_) operationsDock_->setVisible(visible);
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

		opsTable->onMove = [this](int fromRow, int toRow) {
			if (syncingOperationsUi_) return;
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
		};

		connect(addLayerButton_, &QToolButton::clicked, this, [this] {
			addLayer();
		});
		connect(moveToLayerButton_, &QToolButton::clicked, this, [this] {
			moveSelectionToLayer(activeLayerIndex_);
		});
		connect(moveToNextLayerButton_, &QToolButton::clicked, this, [this] {
			moveSelectionToNextLayer();
		});
		connect(deleteLayerButton_, &QToolButton::clicked, this, [this] {
			deleteActiveLayer();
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

		setOperationsUiEnabled(false);
	}

	// (Layer palette toolbar removed)

	void setOperationsUiEnabled(bool enabled) {
		if (operationsTable_) {
			operationsTable_->setEnabled(enabled);
			if (!enabled) {
				const QSignalBlocker b(operationsTable_);
				operationsTable_->setRowCount(0);
			}
		}
	}

	void syncOperationsUiFromDoc() {
		if (!operationsTable_) {
			return;
		}
		const QSignalBlocker tableBlock(operationsTable_);
		syncingOperationsUi_ = true;
		operationsTable_->clearContents();
		operationsTable_->setRowCount(0);

		if (!structuredDoc_.has_value() || structuredDoc_->layers.isEmpty()) {
			syncingOperationsUi_ = false;
			return;
		}

		operationsTable_->setRowCount(structuredDoc_->layers.size());
		for (int i = 0; i < structuredDoc_->layers.size(); ++i) {
			const auto &layer = structuredDoc_->layers[i];
			const QString displayName = layer.name.trimmed().isEmpty() ? QString("Layer %1").arg(i + 1) : layer.name;

			bool hasImages = false;
			for (const auto &shape : structuredDoc_->shapes) {
				if (shape.layerIndex == i && shape.type == laserapp::SvgShapeType::Image) {
					hasImages = true;
					break;
				}
			}

			// Layer name (editable). Column 0 uses a custom delegate to draw swatch/image.
			auto *nameItem = new QTableWidgetItem(displayName);
			// Ensure text is visible in dark themes.
			nameItem->setForeground(operationsTable_->palette().brush(QPalette::Text));
			nameItem->setData(Qt::UserRole, i);
			nameItem->setData(Qt::UserRole + 1, layer.color);
			nameItem->setData(Qt::UserRole + 5, hasImages);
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
				if (structuredDoc_->layers[i].opType == laserapp::LayerOperationType::Engrave) {
					// Default engrave mode for new engrave layers.
					structuredDoc_->layers[i].engraveMode = laserapp::EngraveMode::Fill;
				}
				applyDocument(*structuredDoc_, true);
				syncOperationsUiFromDoc();
			});

			// Mode (Fill/Line for Engrave; Line-only for Cut)
			auto *modeCombo = new QComboBox(operationsTable_);
			modeCombo->addItem(engraveModeToDisplayName(laserapp::EngraveMode::Fill));
			modeCombo->addItem(engraveModeToDisplayName(laserapp::EngraveMode::Line));
			modeCombo->setCurrentIndex(engraveModeToIndex(layer.engraveMode));
			const bool modeEnabled = (layer.opType == laserapp::LayerOperationType::Engrave);
			modeCombo->setEnabled(modeEnabled);
			if (!modeEnabled) {
				modeCombo->setCurrentIndex(engraveModeToIndex(laserapp::EngraveMode::Line));
			}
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
				applyDocument(*structuredDoc_, true);
				syncOperationsUiFromDoc();
			});

			// Speed (mm/min)
			auto *speedSpin = new QDoubleSpinBox(operationsTable_);
			speedSpin->setDecimals(0);
			speedSpin->setRange(1.0, 50000.0);
			speedSpin->setSingleStep(50.0);
			speedSpin->setValue(layer.feedRateMmPerMin);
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
				structuredDoc_->layers[i].feedRateMmPerMin = v;
				applyDocument(*structuredDoc_, true);
			});

			// Power (S)
			auto *powerSpin = new QSpinBox(operationsTable_);
			powerSpin->setRange(0, 10000);
			powerSpin->setSingleStep(10);
			powerSpin->setValue(layer.powerS);
			operationsTable_->setCellWidget(i, 4, powerSpin);
			connect(powerSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, [this, i](int v) {
				if (syncingOperationsUi_) {
					return;
				}
				if (!structuredDoc_.has_value()) {
					return;
				}
				if (i < 0 || i >= structuredDoc_->layers.size()) {
					return;
				}
				structuredDoc_->layers[i].powerS = v;
				applyDocument(*structuredDoc_, true);
			});

			// Passes
			auto *passesSpin = new QSpinBox(operationsTable_);
			passesSpin->setRange(1, 100);
			passesSpin->setSingleStep(1);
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
				applyDocument(*structuredDoc_, true);
			});
		}

		// Keep selection consistent with active layer.
		const int row = qBound(0, activeLayerIndex_, structuredDoc_->layers.size() - 1);
		operationsTable_->setCurrentCell(row, 0);

		syncingOperationsUi_ = false;
	}

	void setLayersUiEnabled(bool enabled) {
		if (layersTable_) {
			layersTable_->setEnabled(enabled);
		}
		if (moveToLayerButton_) {
			moveToLayerButton_->setEnabled(enabled);
		}
		if (moveToNextLayerButton_) {
			moveToNextLayerButton_->setEnabled(enabled);
		}
		if (addLayerButton_) {
			addLayerButton_->setEnabled(enabled);
		}
	}

	void moveSelectionToLayer(int layerIndex) {
		if (!structuredDoc_.has_value() || structuredDoc_->layers.isEmpty()) {
			return;
		}
		if (layerIndex < 0 || layerIndex >= structuredDoc_->layers.size()) {
			return;
		}
		const QVector<int> selected = preview_->selectedShapeIndices();
		if (selected.isEmpty()) {
			statusBar()->showMessage("Select one or more shapes first.", 2000);
			return;
		}
		for (int idx : selected) {
			if (idx < 0 || idx >= structuredDoc_->shapes.size()) {
				continue;
			}
			structuredDoc_->shapes[idx].layerIndex = layerIndex;
			if (structuredDoc_->shapes[idx].type != laserapp::SvgShapeType::Image) {
				structuredDoc_->shapes[idx].style.stroke = structuredDoc_->layers[layerIndex].color;
			}
		}
		applyDocument(*structuredDoc_, true);
	}

	void moveSelectionToNextLayer() {
		if (!structuredDoc_.has_value() || structuredDoc_->layers.size() < 2) {
			statusBar()->showMessage("Create at least 2 layers first.", 2000);
			return;
		}
		const QVector<int> selected = preview_->selectedShapeIndices();
		if (selected.isEmpty()) {
			statusBar()->showMessage("Select one or more shapes first.", 2000);
			return;
		}
		for (int idx : selected) {
			if (idx < 0 || idx >= structuredDoc_->shapes.size()) {
				continue;
			}
			const int cur = structuredDoc_->shapes[idx].layerIndex;
			const int next = qBound(0, cur + 1, structuredDoc_->layers.size() - 1);
			structuredDoc_->shapes[idx].layerIndex = next;
			if (structuredDoc_->shapes[idx].type != laserapp::SvgShapeType::Image) {
				structuredDoc_->shapes[idx].style.stroke = structuredDoc_->layers[next].color;
			}
		}
		applyDocument(*structuredDoc_, true);
	}

	QColor nextLayerColor(int index) const {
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

	void syncLayersUiFromDoc() {
		if (layersTable_) {
			syncingLayersUi_ = true;
			layersTable_->setRowCount(0);
		}
		if (!structuredDoc_.has_value() || structuredDoc_->layers.isEmpty()) {
			activeLayerIndex_ = 0;
			syncOperationsUiFromDoc();
			return;
		}

		if (layersTable_) {
			layersTable_->setRowCount(structuredDoc_->layers.size());
			for (int i = 0; i < structuredDoc_->layers.size(); ++i) {
				const auto &layer = structuredDoc_->layers[i];
				const QString displayName = layer.name.trimmed().isEmpty() ? QString("Layer %1").arg(i + 1) : layer.name;

				auto *nameItem = new QTableWidgetItem(displayName);
				nameItem->setData(Qt::UserRole, i);
				nameItem->setData(Qt::UserRole + 1, layer.color);
				nameItem->setData(Qt::UserRole + 5, false);
				nameItem->setFlags(nameItem->flags() | Qt::ItemIsSelectable | Qt::ItemIsEnabled);
				layersTable_->setItem(i, 0, nameItem);

				QString typeStr = opTypeToDisplayName(layer.opType);
				auto *typeItem = new QTableWidgetItem(typeStr);
				typeItem->setFlags(typeItem->flags() & ~Qt::ItemIsEditable);
				layersTable_->setItem(i, 1, typeItem);

				QString modeStr;
				if (layer.opType == laserapp::LayerOperationType::Engrave) {
					modeStr = (layer.engraveMode == laserapp::EngraveMode::Fill ? "Fill" : "Line");
				} else if (layer.opType == laserapp::LayerOperationType::Tool) {
					modeStr = "Tool";
				} else if (layer.opType == laserapp::LayerOperationType::Label) {
					modeStr = "Label";
				} else {
					modeStr = "Cut";
				}
				auto *modeItem = new QTableWidgetItem(modeStr);
				modeItem->setFlags(modeItem->flags() & ~Qt::ItemIsEditable);
				layersTable_->setItem(i, 2, modeItem);

				auto *intervalItem = new QTableWidgetItem(QString::number(layer.engraveFillIntervalMm, 'f', 3));
				intervalItem->setFlags(intervalItem->flags() & ~Qt::ItemIsEditable);
				layersTable_->setItem(i, 3, intervalItem);

				auto *speedItem = new QTableWidgetItem(QString::number(layer.feedRateMmPerMin, 'f', 0));
				speedItem->setFlags(speedItem->flags() & ~Qt::ItemIsEditable);
				layersTable_->setItem(i, 4, speedItem);

				auto *powerItem = new QTableWidgetItem(QString::number(layer.powerS));
				powerItem->setFlags(powerItem->flags() & ~Qt::ItemIsEditable);
				layersTable_->setItem(i, 5, powerItem);

				auto *iconItem = new QTableWidgetItem();
				iconItem->setData(Qt::UserRole + 2, layer.visible);
				iconItem->setData(Qt::UserRole + 3, layer.locked);
				iconItem->setFlags(iconItem->flags() & ~Qt::ItemIsEditable);
				layersTable_->setItem(i, 6, iconItem);

				layersTable_->setRowHeight(i, 32);
			}
			if (activeLayerIndex_ < 0 || activeLayerIndex_ >= structuredDoc_->layers.size()) {
				activeLayerIndex_ = 0;
			}
			layersTable_->setCurrentCell(activeLayerIndex_, 0);
			syncingLayersUi_ = false;
		}
		syncOperationsUiFromDoc();
	}

	void addLayer() {
		if (!structuredDoc_.has_value()) {
			return;
		}
		const int idx = structuredDoc_->layers.size();
		laserapp::SvgLayer layer;
		layer.name = QString("Layer %1").arg(idx + 1);
		layer.color = nextLayerColor(idx);
		structuredDoc_->layers.push_back(layer);
		activeLayerIndex_ = idx;
		applyDocument(*structuredDoc_, true);
		syncLayersUiFromDoc();
	}

	void setToolActionsEnabled(bool enabled) {
		if (!toolRectAction_) {
			return;
		}
		toolRectAction_->setEnabled(enabled);
		toolCircleAction_->setEnabled(enabled);
		toolLineAction_->setEnabled(enabled);
		toolPencilAction_->setEnabled(enabled);
		if (toolMeasureAction_) {
			toolMeasureAction_->setEnabled(enabled);
		}
		if (toolEditNodesAction_) {
			toolEditNodesAction_->setEnabled(false);
		}
		if (toolTextAction_) {
			toolTextAction_->setEnabled(enabled);
		}
		if (toolOffsetAction_) {
			toolOffsetAction_->setEnabled(false);
		}
		if (toolTraceAction_) {
			toolTraceAction_->setEnabled(false);
		}
		if (!enabled) {
			toolSelectAction_->setChecked(true);
			preview_->setTool(SvgView::Tool::Select);
			updateToolSettingsDock(SvgView::Tool::Select);
			if (measureStatusLabel_) measureStatusLabel_->setVisible(false);
			if (editNodesStatusLabel_) editNodesStatusLabel_->setVisible(false);
		}
	}

	void setDirty(bool dirty) {
		dirty_ = dirty;
		const QString name = currentPath_.isEmpty() ? "Untitled" : QFileInfo(currentPath_).fileName();
		setWindowTitle(QString("LaserApp - %1%2").arg(name, dirty_ ? "*" : ""));
		saveAction_->setEnabled(dirty_);
	}

	bool maybeSave() {
		if (!dirty_) {
			return true;
		}
		const auto result = QMessageBox::warning(
			this,
			"Unsaved Changes",
			"The document has unsaved changes. Save them?",
			QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
			QMessageBox::Save);

		if (result == QMessageBox::Cancel) {
			return false;
		}
		if (result == QMessageBox::Discard) {
			return true;
		}
		return save();
	}

	void openFile() {
		if (!maybeSave()) {
			return;
		}

		const QString path = QFileDialog::getOpenFileName(
			this,
			"Open File",
			QString(),
			"SVG / Images / LightBurn / XCS (*.svg *.png *.jpg *.jpeg *.bmp *.lbrn *.lbrn2 *.xcs);;XCS Files (*.xcs);;LightBurn Files (*.lbrn *.lbrn2);;SVG Files (*.svg);;Image Files (*.png *.jpg *.jpeg *.bmp);;All Files (*.*)");
		if (path.isEmpty()) {
			return;
		}

		openFilePath(path);
	}

	bool openFilePath(const QString &path) {
		if (path.isEmpty()) {
			return false;
		}

		const QString ext = QFileInfo(path).suffix().trimmed().toLower();
		const bool isSvg = (ext == "svg");
		const bool isLaserApp = (ext == "laserapp");
		const bool isRaster = (ext == "png" || ext == "jpg" || ext == "jpeg" || ext == "bmp");
		const bool isLightBurn = (ext == "lbrn" || ext == "lbrn2");
		const bool isXcs = (ext == "xcs");
		
		// Handle LaserApp project files (enhanced format with metadata)
		if (isLaserApp) {
			QFile file(path);
			if (!file.open(QIODevice::ReadOnly)) {
				QMessageBox::critical(this, "Open Failed", QString("Failed to open file:\n%1").arg(path));
				return false;
			}

			QByteArray bytes = file.readAll();
			file.close();

			auto result = laserapp::deserializeProject(bytes);
			if (!result.success()) {
				QMessageBox::critical(this, "Open Failed", 
					QString("Failed to load project:\n%1").arg(result.error));
				return false;
			}

			// Restore the document
			laserapp::SvgDocument doc = *result.doc;
			const QString svgText = laserapp::documentToSvg(doc);
			editor_->blockSignals(true);
			editor_->setPlainText(svgText);
			editor_->blockSignals(false);

			currentPath_ = path;
			setDirty(false);
			promptFitOnNextPreview_ = true;
			refreshPreview();
			
			// Restore metadata state
			if (preview_) {
				// Restore viewport state
				preview_->fitInView(preview_->sceneRect(), Qt::KeepAspectRatio);
				if (std::abs(result.metadata.viewportScale - 1.0) > 0.01) {
					preview_->scale(result.metadata.viewportScale, result.metadata.viewportScale);
				}
				
				// Restore selection
				preview_->setSelectedShapeIndices(result.metadata.selectedShapeIndices);
			}
			
			// Restore UI state
			activeLayerIndex_ = result.metadata.activeLayerIndex;
			showPropertiesPanel_ = result.metadata.showPropertiesPanel;
			if (togglePropertiesDockAction_ && transformDock_) {
				togglePropertiesDockAction_->blockSignals(true);
				togglePropertiesDockAction_->setChecked(showPropertiesPanel_);
				togglePropertiesDockAction_->blockSignals(false);
				const bool hasSelection = !lastSelectionIndices_.isEmpty();
				transformDock_->setVisible(showPropertiesPanel_ && hasSelection);
			}
			
			statusBar()->showMessage(QString("Loaded %1").arg(QFileInfo(path).fileName()), 3000);
			return true;
		}
		
		if (isRaster) {
			QImageReader reader(path);
			reader.setAutoTransform(true);
			const QSize imgSize = reader.size();
			if (!reader.canRead() || !imgSize.isValid() || imgSize.isEmpty()) {
				QMessageBox::critical(this, "Open Failed", QString("Failed to read image:\n%1\n\n%2").arg(path, reader.errorString()));
				return false;
			}

			// Actually load the image for embedding
			QImage loadedImage = reader.read();
			if (loadedImage.isNull()) {
				QMessageBox::critical(this, "Open Failed", QString("Failed to read image data:\n%1").arg(path));
				return false;
			}

			// Size imported image in mm based on the configured raster DPI.
			const int dpi = std::max(1, lastGcodeSettings_.rasterDpi);
			const double mmPerPixel = 25.4 / static_cast<double>(dpi);
			const double wMm = loadedImage.width() * mmPerPixel;
			const double hMm = loadedImage.height() * mmPerPixel;

			// Check if we have an existing document with objects
			const bool hasExistingDoc = structuredDoc_.has_value() && !structuredDoc_->shapes.isEmpty();

			laserapp::SvgDocument doc;
			if (hasExistingDoc) {
				// Use existing document as base
				doc = *structuredDoc_;
			} else {
				// Create new document
				doc.width = QString::number(wMm, 'f', 3);
				doc.height = QString::number(hMm, 'f', 3);
				doc.viewBox = QString("0 0 %1 %2").arg(QString::number(wMm, 'f', 3), QString::number(hMm, 'f', 3));
			}

			// Ensure there's at least one layer for the image
			if (doc.layers.isEmpty()) {
				laserapp::SvgLayer layer;
				layer.name = "Image";
				layer.color = Qt::white;
				layer.opType = laserapp::LayerOperationType::Engrave;
				layer.feedRateMmPerMin = lastGcodeSettings_.feedRateMmPerMin;
				layer.powerS = lastGcodeSettings_.powerS;
				layer.passes = 1;
				doc.layers.push_back(layer);
			}

			// Create the image shape
			laserapp::SvgShape shape;
			shape.type = laserapp::SvgShapeType::Image;
			shape.layerIndex = 0; // Add to first layer
			
			// Position the image sensibly
			if (hasExistingDoc) {
				// If adding to existing document, position at offset and expand canvas
				shape.rect = QRectF(10, 10, wMm, hMm);
			} else {
				// New document: image starts at origin
				shape.rect = QRectF(0, 0, wMm, hMm);
			}
			
			// Use file URL for image - the ImageItem loader handles loading properly
			shape.href = QUrl::fromLocalFile(QFileInfo(path).absoluteFilePath()).toString();
			doc.shapes.push_back(shape);

			// If adding to existing document, expand canvas to fit all content
			if (hasExistingDoc) {
				double minX = 0, minY = 0, maxX = shape.rect.right(), maxY = shape.rect.bottom();
				
				// Include all existing shapes in bounds calculation
				for (const auto &s : doc.shapes) {
					if (s.type == laserapp::SvgShapeType::Image || s.type == laserapp::SvgShapeType::Path || s.type == laserapp::SvgShapeType::Text) {
						const QRectF &r = s.rect;
						minX = std::min(minX, r.left());
						minY = std::min(minY, r.top());
						maxX = std::max(maxX, r.right());
						maxY = std::max(maxY, r.bottom());
					}
				}
				
				// Expand by 10% margin
				const double marginX = (maxX - minX) * 0.05;
				const double marginY = (maxY - minY) * 0.05;
				minX -= marginX;
				minY -= marginY;
				maxX += marginX;
				maxY += marginY;
				
				const double newWidth = maxX - minX;
				const double newHeight = maxY - minY;
				
				doc.width = QString::number(newWidth, 'f', 3);
				doc.height = QString::number(newHeight, 'f', 3);
				doc.viewBox = QString("%1 %2 %3 %4")
					.arg(QString::number(minX, 'f', 3))
					.arg(QString::number(minY, 'f', 3))
					.arg(QString::number(newWidth, 'f', 3))
					.arg(QString::number(newHeight, 'f', 3));
			}

			// Update the document
			structuredDoc_ = doc;

			const QString svgText = laserapp::documentToSvg(doc);
			editor_->blockSignals(true);
			editor_->setPlainText(svgText);
			editor_->blockSignals(false);

			// Only clear path if this is a new document import
			if (!hasExistingDoc) {
				currentPath_.clear();
			}
			setDirty(true);
			promptFitOnNextPreview_ = true;
			refreshPreview();
			statusBar()->showMessage(QString("Loaded image %1 (%2x%3 px, %4x%5 mm @ %6 DPI)")
							 .arg(QFileInfo(path).fileName())
						 .arg(imgSize.width())
						 .arg(imgSize.height())
							 .arg(QString::number(wMm, 'f', 1))
							 .arg(QString::number(hMm, 'f', 1))
							 .arg(dpi),
							 4000);
			return true;
		}
		if (isLightBurn) {
			QFile file(path);
			if (!file.open(QIODevice::ReadOnly)) {
				QMessageBox::critical(this, "Open Failed", QString("Failed to open file:\n%1").arg(path));
				return false;
			}
			const QByteArray bytes = file.readAll();
			const QString baseDir = QFileInfo(path).absoluteDir().absolutePath();
			auto parsed = laserapp::tryParseLightBurnProjectXml(bytes, baseDir, lastGcodeSettings_);
			if (!parsed.doc.has_value()) {
				QMessageBox::critical(this, "Import Failed", parsed.reason.isEmpty() ? "Failed to import LightBurn project." : parsed.reason);
				return false;
			}

			laserapp::SvgDocument doc = *parsed.doc;
			const bool scaled = maybePromptScaleToFitWorkspace(doc, "Open LightBurn");
			const QString svgText = laserapp::documentToSvg(doc);
			editor_->blockSignals(true);
			editor_->setPlainText(svgText);
			editor_->blockSignals(false);

			// Import-only: don't bind Save() to overwrite the LightBurn file.
			currentPath_.clear();
			setDirty(true);
			promptFitOnNextPreview_ = true;
			refreshPreview();
			statusBar()->showMessage(QString("Imported %1%2")
						 .arg(QFileInfo(path).fileName())
						 .arg(scaled ? " (scaled)" : ""),
						 4000);
			return true;
		}
		if (isXcs) {
			QFile file(path);
			if (!file.open(QIODevice::ReadOnly)) {
				QMessageBox::critical(this, "Open Failed", QString("Failed to open file:\n%1").arg(path));
				return false;
			}
			const QByteArray bytes = file.readAll();
			const QString baseDir = QFileInfo(path).absoluteDir().absolutePath();
			auto parsed = laserapp::tryParseXcsProjectJson(bytes, baseDir, lastGcodeSettings_);
			if (!parsed.doc.has_value()) {
				QMessageBox::critical(this, "Import Failed", parsed.reason.isEmpty() ? "Failed to import XCS project." : parsed.reason);
				return false;
			}

			laserapp::SvgDocument doc = *parsed.doc;
			const bool scaled = maybePromptScaleToFitWorkspace(doc, "Open XCS");
			const QString svgText = laserapp::documentToSvg(doc);
			editor_->blockSignals(true);
			editor_->setPlainText(svgText);
			editor_->blockSignals(false);

			// Import-only: don't bind Save() to overwrite the XCS file.
			currentPath_.clear();
			setDirty(true);
			promptFitOnNextPreview_ = true;
			refreshPreview();
			statusBar()->showMessage(QString("Imported %1%2")
						 .arg(QFileInfo(path).fileName())
						 .arg(scaled ? " (scaled)" : ""),
						 4000);
			return true;
		}
		if (!isSvg) {
			QMessageBox::information(this, "Unsupported File", "Only SVG, LightBurn (.lbrn/.lbrn2), XCS (.xcs), and common raster images (.png/.jpg/.bmp) are supported.");
			return false;
		}

		QFile file(path);
		if (!file.open(QIODevice::ReadOnly)) {
			QMessageBox::critical(this, "Open Failed", QString("Failed to open file:\n%1").arg(path));
			return false;
		}

		QByteArray bytes = file.readAll();
		bool scaled = false;

		// Import/open options: allow disabling heuristics and show overlay
		QDialog optDlg(this);
		optDlg.setWindowTitle("Import Options");
		QVBoxLayout *optLayout = new QVBoxLayout(&optDlg);
		QCheckBox *cbHeur = new QCheckBox("Enable import heuristics (background removal & suppression)");
		cbHeur->setChecked(true);
		QCheckBox *cbOverlay = new QCheckBox("Show import debug overlay (suppressed areas)");
		cbOverlay->setChecked(false);
		optLayout->addWidget(cbHeur);
		optLayout->addWidget(cbOverlay);
		QDialogButtonBox *bbs = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
		optLayout->addWidget(bbs);
		connect(bbs, &QDialogButtonBox::accepted, &optDlg, &QDialog::accept);
		connect(bbs, &QDialogButtonBox::rejected, &optDlg, &QDialog::reject);
		if (optDlg.exec() != QDialog::Accepted) {
			return;
		}

		const auto parsed = laserapp::tryParseStructuredSvg(bytes, laserapp::StructuredSvgMode::StrictPreviewOnly, cbHeur->isChecked());
		if (cbOverlay->isChecked() && (!parsed.suppressedRects.isEmpty() || !parsed.suppressedMessages.isEmpty())) {
			preview_->setImportDebugOverlayRects(parsed.suppressedRects, parsed.suppressedMessages);
			// preview_->setShowImportDebugOverlay(true); // REMOVED - method deleted
			statusBar()->showMessage("Import debug overlay enabled (suppressed areas shown)", 5000);
		} else {
			preview_->clearImportDebugOverlay();
			// preview_->setShowImportDebugOverlay(false); // REMOVED - method deleted
		}
		if (parsed.doc.has_value()) {
			laserapp::SvgDocument doc = *parsed.doc;
			scaled = maybePromptScaleToFitWorkspace(doc, "Open SVG");
			if (scaled) {
				bytes = laserapp::documentToSvg(doc).toUtf8();
			}
		}
		editor_->blockSignals(true);
		editor_->setPlainText(QString::fromUtf8(bytes));
		editor_->blockSignals(false);

		currentPath_ = path;
		setDirty(scaled);
		promptFitOnNextPreview_ = false;
		refreshPreview();
		statusBar()->showMessage(QString("Opened %1").arg(QFileInfo(path).fileName()), 3000);
		return true;
	}

	static QString uniqueLayerName(const QVector<laserapp::SvgLayer> &layers, const QString &baseName) {
		QString name = baseName.trimmed();
		if (name.isEmpty()) {
			name = "Imported";
		}
		auto exists = [&](const QString &n) {
			for (const auto &l : layers) {
				if (l.name.trimmed().compare(n.trimmed(), Qt::CaseInsensitive) == 0) {
					return true;
				}
			}
			return false;
		};
		if (!exists(name)) {
			return name;
		}
		for (int i = 2; i < 1000; ++i) {
			const QString candidate = QString("%1 (%2)").arg(name).arg(i);
			if (!exists(candidate)) {
				return candidate;
			}
		}
		return name;
	}

	void importSvgIntoNewLayer() {
		if (!structuredDoc_.has_value()) {
			statusBar()->showMessage("Import requires structured edit (simple SVG).", 2500);
			return;
		}

		const QString path = QFileDialog::getOpenFileName(
			this,
			"Import SVG Into New Layer",
			QFileInfo(currentPath_).absolutePath(),
			"SVG Files (*.svg);;All Files (*.*)");
		if (path.isEmpty()) {
			return;
		}

		QFile f(path);
		if (!f.open(QIODevice::ReadOnly)) {
			QMessageBox::critical(this, "Import Failed", QString("Failed to read file:\n%1").arg(path));
			return;
		}
		const QByteArray svg = f.readAll();

		// Prompt import options: allow user to enable/disable heuristics and
		// request the import debug overlay. This helps diagnose false positives.
		QDialog optDlg(this);
		optDlg.setWindowTitle("Import Options");
		QVBoxLayout *optLayout = new QVBoxLayout(&optDlg);
		QCheckBox *cbHeur = new QCheckBox("Enable import heuristics (background removal & suppression)");
		cbHeur->setChecked(true);
		QCheckBox *cbOverlay = new QCheckBox("Show import debug overlay (suppressed areas)");
		cbOverlay->setChecked(false);
		optLayout->addWidget(cbHeur);
		optLayout->addWidget(cbOverlay);
		QDialogButtonBox *bbs = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
		optLayout->addWidget(bbs);
		connect(bbs, &QDialogButtonBox::accepted, &optDlg, &QDialog::accept);
		connect(bbs, &QDialogButtonBox::rejected, &optDlg, &QDialog::reject);
		if (optDlg.exec() != QDialog::Accepted) {
			return;
		}

		auto parsed = laserapp::tryParseStructuredSvg(svg, laserapp::StructuredSvgMode::StrictPreviewOnly, cbHeur->isChecked());
		if (cbOverlay->isChecked() && (!parsed.suppressedRects.isEmpty() || !parsed.suppressedMessages.isEmpty())) {
			preview_->setImportDebugOverlayRects(parsed.suppressedRects, parsed.suppressedMessages);
			// preview_->setShowImportDebugOverlay(true); // REMOVED - method deleted
			statusBar()->showMessage("Import debug overlay enabled (suppressed areas shown)", 5000);
		} else {
			preview_->clearImportDebugOverlay();
			// preview_->setShowImportDebugOverlay(false); // REMOVED - method deleted
		}

		if (!parsed.doc.has_value() && parsed.reason.contains("preview-only", Qt::CaseInsensitive)) {
			// User explicitly asked to import into an editable layer; try best-effort geometry import.
			parsed = laserapp::tryParseStructuredSvg(svg, laserapp::StructuredSvgMode::BestEffortEditable, cbHeur->isChecked());
			if (parsed.doc.has_value()) {
				statusBar()->showMessage("Imported best-effort: masks/filters may be ignored.", 3500);
			}
		}
		if (!parsed.doc.has_value()) {
			// Last resort: import as a raster image layer.
			QSvgRenderer r(svg);
			if (!r.isValid()) {
				QMessageBox::information(
					this,
					"Import Not Supported",
					QString("This SVG can't be imported into an editable layer yet.\n\nReason: %1").arg(parsed.reason));
				return;
			}

			laserapp::SvgDocument before = *structuredDoc_;
			laserapp::SvgDocument after = *structuredDoc_;
			if (after.layers.isEmpty()) {
				laserapp::SvgLayer layer;
				layer.name = "Layer 1";
				layer.color = Qt::white;
				after.layers.push_back(layer);
			}

			laserapp::SvgLayer newLayer;
			newLayer.name = uniqueLayerName(after.layers, QFileInfo(path).completeBaseName());
			newLayer.color = nextLayerColor(after.layers.size());
			const int newLayerIndex = after.layers.size();

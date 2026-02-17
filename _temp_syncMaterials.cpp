
void MainWindow::syncMaterialsUiFromProfiles() {

	if (!materialsList_) {

		return;

	}

	// Load PBR materials on-demand when materials selector opens (first sync after startup)
	static bool pbrMaterialsLoaded = false;
	if (!pbrMaterialsLoaded) {
		ProfilesManager::instance().ensurePbrMaterialsPresent();
		pbrMaterialsLoaded = true;
	}

	const QString searchText = materialsSearchEdit_ ? materialsSearchEdit_->text().trimmed() : QString();

	QString categoryFilter;

	if (materialsCategoryCombo_) {

		categoryFilter = materialsCategoryCombo_->currentData().toString();

	}

	const QSignalBlocker b(materialsList_);

	materialsList_->clear();

	const auto mats = ProfilesManager::instance().materials();

	const QString activeMachineName = ProfilesManager::instance().activeMachineName();

	const auto activeMachine = ProfilesManager::instance().machineByName(activeMachineName);

	const QString activeLens = activeMachine.extras.value(QStringLiteral("lens")).toString().trimmed();

	const bool filterByWatts = (machineType_ == laserapp::MachineType::GrblLaser) && (machineLaserWatts_ > 0);

	const bool filterBySurface = (machineType_ == laserapp::MachineType::GrblLaser);



	constexpr int kMaterialKeyRole = Qt::UserRole;

	constexpr int kMaterialRepNameRole = Qt::UserRole + 1;



	auto makeSingleKey = [](const QString &name) { return QStringLiteral("single:") + name; };

	auto makeEasySetKey = [](int materialParaId) { return QStringLiteral("easyset:%1").arg(materialParaId); };

	auto parseEasySetKey = [](const QString &key, int *outId) {

		if (!key.startsWith(QStringLiteral("easyset:"))) return false;

		bool ok = false;

		const int id = key.mid(QStringLiteral("easyset:").size()).toInt(&ok);

		if (!ok || id <= 0) return false;

		if (outId) *outId = id;

		return true;

	};

	auto isSingleKey = [](const QString &key) { return key.startsWith(QStringLiteral("single:")); };

	auto easySetBaseNameFor = [](const ProfilesManager::MaterialProfile &m) {

		QString base = m.extras.value(QStringLiteral("materialName")).toString().trimmed();

		if (!base.isEmpty()) return base;

		base = m.name;

		const int idx = base.indexOf(QStringLiteral(" - "));

		if (idx > 0) base = base.left(idx);

		return base.trimmed();

	};

	auto materialCategoryFor = [](const ProfilesManager::MaterialProfile &m) {

		QString cat = m.extras.value(QStringLiteral("category")).toString().trimmed();

		if (!cat.isEmpty()) return cat;

		return guessMaterialCategoryFromName(m.name);

	};

	auto loadIconFromPath = [](const QString &path) -> QIcon {
		if (path.isEmpty()) return QIcon();
		QImage img(path);
		if (img.isNull()) return QIcon();
		const QImage scaled = img.scaled(44, 44, Qt::KeepAspectRatio, Qt::SmoothTransformation);
		return QIcon(QPixmap::fromImage(scaled));
	};

	auto materialThumbnailIcon = [&](const ProfilesManager::MaterialProfile &m) -> QIcon {
		if (laserapp::PBRMaterialProfile::hasPBRData(m)) {
			const QString assetId = laserapp::PBRMaterialProfile::getPBRAssetId(m);
			if (!assetId.isEmpty()) {
				const QString thumbPath = laserapp::PBRMaterialManager::instance().thumbnailPath(assetId);
				QIcon icon = loadIconFromPath(thumbPath);
				if (!icon.isNull()) return icon;
			}
			const auto paths = laserapp::PBRMaterialProfile::getTexturePaths(m);
			QIcon icon = loadIconFromPath(paths.colorMap);
			if (!icon.isNull()) return icon;
		}

		const QString legacyPath = m.extras.value(QStringLiteral("pbrTexturePath")).toString();
		return loadIconFromPath(legacyPath);
	};



	struct Entry {

		QString label;

		QString key;

		QString repName;

		QString category;

	};

	QVector<Entry> entries;

	entries.reserve(mats.size());



	QMap<int, Entry> easySetGroups;

	QMap<int, QString> easySetCategoryMap;

	QSet<QString> categoriesInUse;



	for (const auto &m : mats) {

		const QString cat = materialCategoryFor(m);

		if (!cat.isEmpty()) categoriesInUse.insert(cat);

	}

	if (materialsCategoryCombo_) {

		const QString prevData = materialsCategoryCombo_->currentData().toString();

		const QString prevText = materialsCategoryCombo_->currentText();

		QSignalBlocker comboBlock(materialsCategoryCombo_);

		materialsCategoryCombo_->clear();

		materialsCategoryCombo_->addItem(QStringLiteral("All Categories"), QString());

		materialsCategoryCombo_->addItem(QStringLiteral("Uncategorized"), QStringLiteral("__uncategorized__"));

		QSet<QString> combined = categoriesInUse;

		for (const auto &c : defaultMaterialCategories()) combined.insert(c);

		QStringList cats = combined.values();

		std::sort(cats.begin(), cats.end(), [](const QString &a, const QString &b) {

			return QString::localeAwareCompare(a, b) < 0;

		});

		for (const auto &c : cats) {

			if (c.trimmed().isEmpty()) continue;

			materialsCategoryCombo_->addItem(c, c);

		}

		int idx = materialsCategoryCombo_->findData(prevData);

		if (idx < 0 && !prevText.isEmpty()) idx = materialsCategoryCombo_->findText(prevText);

		if (idx < 0) idx = 0;

		materialsCategoryCombo_->setCurrentIndex(idx);

	}



	for (int i = 0; i < mats.size(); ++i) {

		const auto &m = mats[i];

		// Optional machine/lens targeting for "it just works" presets.

		{

			const QString requiredMachine = m.extras.value(QStringLiteral("machineName")).toString().trimmed();

			if (!requiredMachine.isEmpty() && requiredMachine != activeMachineName) {

				continue;

			}

			const QString requiredLens = m.extras.value(QStringLiteral("lens")).toString().trimmed();

			if (!requiredLens.isEmpty()) {

				if (activeLens.isEmpty() || requiredLens != activeLens) {

					continue;

				}

			}

		}

		if (filterByWatts) {

			int requiredWatts = m.extras.value(QStringLiteral("laserWatts")).toInt(0);

			if (requiredWatts <= 0) {

				requiredWatts = easySetLaserWattsFromLaserPower(m.extras.value(QStringLiteral("laserPower")).toObject());

			}

			if (requiredWatts > 0 && requiredWatts != machineLaserWatts_) {

				continue;

			}

		}

		if (filterBySurface) {

			int requiredSurface = m.extras.value(QStringLiteral("surfaceMode")).toInt(-1);

			if (requiredSurface < 0) {

				const auto pm = m.extras.value(QStringLiteral("processingMode")).toObject();

				if (!pm.isEmpty()) {

					requiredSurface = machineSurfaceModeToInt(easySetSurfaceModeFromProcessingMode(pm));

				}

			}

			if (requiredSurface >= 0 && requiredSurface != machineSurfaceModeToInt(machineSurfaceMode_)) {

				continue;

			}

		}



		const bool isEasySet = (m.extras.value(QStringLiteral("source")).toString() == QStringLiteral("xtool_easyset"));

		const int materialParaId = m.extras.value(QStringLiteral("materialParaId")).toInt(0);

		const QString category = materialCategoryFor(m);

		if (isEasySet && materialParaId > 0) {

			if (!easySetGroups.contains(materialParaId)) {

				Entry e;

				e.label = easySetBaseNameFor(m);

				if (e.label.isEmpty()) e.label = QStringLiteral("EasySet Material %1").arg(materialParaId);

				e.key = makeEasySetKey(materialParaId);

				e.repName = m.name;

				e.category = category;

				easySetGroups.insert(materialParaId, e);

				if (!category.isEmpty() && !easySetCategoryMap.contains(materialParaId)) {

					easySetCategoryMap.insert(materialParaId, category);

				}

			}

			continue;

		}



		QString label = m.name.trimmed();

		if (label.isEmpty()) {

			label = QString("Material %1").arg(i + 1);

		}

		entries.push_back(Entry{label, makeSingleKey(m.name), m.name, category});

	}



	for (auto it = easySetGroups.begin(); it != easySetGroups.end(); ++it) {

		Entry e = it.value();

		if (e.category.isEmpty()) e.category = easySetCategoryMap.value(it.key());

		entries.push_back(e);

	}



	std::sort(entries.begin(), entries.end(), [](const Entry &a, const Entry &b) {

		return QString::localeAwareCompare(a.label, b.label) < 0;

	});



	for (const auto &e : entries) {

		if (!searchText.isEmpty()) {

			const QString hay = (e.label + QStringLiteral(" ") + e.repName).toLower();

			if (!hay.contains(searchText.toLower())) continue;

		}

		if (!categoryFilter.isEmpty()) {

			const QString entryCat = e.category.trimmed();

			if (categoryFilter == QStringLiteral("__uncategorized__")) {

				if (!entryCat.isEmpty()) continue;

			} else if (entryCat.compare(categoryFilter, Qt::CaseInsensitive) != 0) {

				continue;

			}

		}

		auto *item = new QListWidgetItem(e.label, materialsList_);

		item->setData(kMaterialKeyRole, e.key);

		item->setData(kMaterialRepNameRole, e.repName);

		if (!e.repName.isEmpty()) {
			const auto m = ProfilesManager::instance().materialByName(e.repName);
			const QIcon icon = materialThumbnailIcon(m);
			if (!icon.isNull()) {
				item->setIcon(icon);
				item->setSizeHint(QSize(0, 52));
			}
		}

		if (!e.repName.isEmpty()) {

			const auto m = ProfilesManager::instance().materialByName(e.repName);

			QString tip = QStringLiteral("Category: %1\nThickness: %2 mm\nSpeed: %3 mm/min\nPower: %4%")

				.arg(materialCategoryFor(m).isEmpty() ? QStringLiteral("Uncategorized") : materialCategoryFor(m))

				.arg(m.thicknessMm, 0, 'f', 2)

				.arg(m.speedMmPerMin, 0, 'f', 0)

				.arg(m.powerPercent);

			item->setToolTip(tip);

		}

		materialsList_->addItem(item);

	}



	// Try to select the active material.

	const QString active = ProfilesManager::instance().activeMaterialName();

	int selectRow = materialsList_->count() > 0 ? 0 : -1;

	for (int row = 0; row < materialsList_->count(); ++row) {

		auto *it = materialsList_->item(row);

		if (it && it->data(kMaterialRepNameRole).toString() == active) {

			selectRow = row;

			break;

		}

	}

	if (selectRow >= 0) {

		materialsList_->setCurrentRow(selectRow);

	}



	const int selectedCount = materialsList_->selectedItems().size();

	if (deleteMaterialButton_) deleteMaterialButton_->setEnabled(selectedCount > 0);

	if (editMaterialButton_) {

		bool canEdit = false;

		if (selectedCount == 1) {

			auto *it = materialsList_->selectedItems().first();

			const QString key = it ? it->data(kMaterialKeyRole).toString() : QString();

			canEdit = isSingleKey(key);

		}

		editMaterialButton_->setEnabled(canEdit);

	}

	const bool canApply = (selectedCount == 1) && structuredDoc_.has_value() && !structuredDoc_->layers.isEmpty();

	if (applyMaterialButton_) applyMaterialButton_->setEnabled(canApply);

	if (applyMaterialToAllLayersButton_) applyMaterialToAllLayersButton_->setEnabled(canApply);

	if (autoMapAndApplyMaterialButton_) autoMapAndApplyMaterialButton_->setEnabled(canApply);



	rebuildCustomMaterialsFromProfiles();

	rebuildMain3dMaterialLibraryEntries();

	// Update Material status pill

	if (materialLibraryStatusLabel_) {

		const QString name = ProfilesManager::instance().activeMaterialName().trimmed();

		materialLibraryStatusLabel_->setText(name.isEmpty() ? QStringLiteral("No Material") : name.left(14));

		setChipActive(materialLibraryStatusLabel_, !name.isEmpty());

	}

}

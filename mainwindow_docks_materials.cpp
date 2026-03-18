// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "mainwindow.h"
#include "pbr_material_manager.h"
#include "pbr_material_profile.h"
#include "icons_helpers.h"
#include "easyset_material_import.h"
#include "main_helpers.h"

// Qt Core
#include <QAbstractItemView>
#include <QAction>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileDialog>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QDesktopServices>
#include <QMessageBox>
#if QT_CONFIG(process)
#include <QProcess>
#endif
#include <QSet>
#include <QSettings>
#include <QSignalBlocker>
#include <QStandardPaths>
#include <QUuid>
#include <QVector>
#include <QTemporaryDir>

// Qt Widgets
#include <QComboBox>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>

// Qt Gui
#include <QStyle>

// Standard library
#include <cmath>
#include <algorithm>

static constexpr const char *kMaterialSetExtrasKey = "laserappMaterialSet";

QString MainWindow::materialSetKindKey(EasySetOpKind kind) {
	switch (kind) {
		case EasySetOpKind::Cut:     return QStringLiteral("cut");
		case EasySetOpKind::Engrave: return QStringLiteral("engrave");
		case EasySetOpKind::Score:   return QStringLiteral("score");
		case EasySetOpKind::Unknown:
		default:                     return QString();
	}
}

void MainWindow::createMaterialsDock() {

	materialsDock_ = new QDockWidget("Materials", this);

	materialsDock_->setObjectName(QStringLiteral("MaterialsDock"));

	materialsDock_->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);

	materialsDock_->setFeatures(QDockWidget::NoDockWidgetFeatures);

	materialsDock_->setMinimumWidth(280);



	auto *container = new QWidget(materialsDock_);

	materialsPanelWidget_ = container;

	auto *layout = new QVBoxLayout(container);

	layout->setContentsMargins(6, 6, 6, 6);

	layout->setSpacing(6);

	applyModernPanelStyle(container);

	installAdvanceOnEnter(container);



	auto *filterRow = new QWidget(container);

	auto *filterLayout = new QHBoxLayout(filterRow);

	filterLayout->setContentsMargins(4, 4, 4, 4);

	filterLayout->setSpacing(6);

	filterRow->setStyleSheet("background-color: rgba(50,100,150,0.1); border-radius: 4px; border: 1px solid rgba(100,180,255,0.15);");

	materialsSearchEdit_ = new QLineEdit(filterRow);

	materialsSearchEdit_->setPlaceholderText(QStringLiteral("🔍 Search materials..."));

	materialsSearchEdit_->setClearButtonEnabled(true);

	materialsSearchEdit_->setMaximumHeight(28);

	materialsSearchEdit_->setStyleSheet("QLineEdit { border: 1px solid rgba(100,150,200,0.4); border-radius: 3px; padding: 4px; }");

	materialsCategoryCombo_ = new QComboBox(filterRow);

	materialsCategoryCombo_->setMaximumHeight(28);

	materialsCategoryCombo_->setStyleSheet("QComboBox { border: 1px solid rgba(100,150,200,0.4); border-radius: 3px; padding: 4px; }");

	materialsClearFilterButton_ = new QToolButton(filterRow);

	materialsClearFilterButton_->setIcon(neonIcon(QStyle::SP_DialogResetButton));

	materialsClearFilterButton_->setToolTip(QStringLiteral("Clear filters"));

	materialsClearFilterButton_->setAutoRaise(true);

	filterLayout->addWidget(materialsSearchEdit_, 1);

	filterLayout->addWidget(materialsCategoryCombo_);

	filterLayout->addWidget(materialsClearFilterButton_);

	layout->addWidget(filterRow, 0);



	materialsList_ = new QListWidget(container);

	materialsList_->setSelectionMode(QAbstractItemView::ExtendedSelection);
	materialsList_->setIconSize(QSize(44, 44));
	materialsList_->setUniformItemSizes(true);
	materialsList_->setSpacing(4);

	layout->addWidget(materialsList_, 1);

	// Initialize PBR material manager for thumbnails
	laserapp::PBRMaterialManager::instance().initialize();



	auto *actionsRow = new QWidget(container);

	auto *actionsLayout = new QHBoxLayout(actionsRow);

	actionsLayout->setContentsMargins(0, 0, 0, 0);

	actionsLayout->setSpacing(6);



	auto *addBtn = new QToolButton(actionsRow);

	addMaterialButton_ = addBtn;

	addBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);

	addBtn->setAutoRaise(false);

	addBtn->setIcon(makeAddLayerIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));

	addBtn->setText("Add");

	addBtn->setToolTip("Add material from library or create custom");

	addBtn->setStyleSheet("QToolButton { border: 1px solid rgba(100,200,255,0.3); border-radius: 3px; padding: 4px 8px; "
		"background-color: rgba(100,200,255,0.15); } QToolButton:hover { background-color: rgba(100,200,255,0.25); }");

	actionsLayout->addWidget(addBtn, 1);

	auto *editBtn = new QToolButton(actionsRow);

	editMaterialButton_ = editBtn;

	editBtn->setToolButtonStyle(Qt::ToolButtonIconOnly);

	editBtn->setAutoRaise(false);

	editBtn->setIcon(makeDetailsIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));

	editBtn->setToolTip("Edit material");

	editBtn->setStyleSheet("QToolButton { border: 1px solid rgba(100,200,255,0.3); border-radius: 3px; padding: 4px; "
		"background-color: rgba(100,200,255,0.15); } QToolButton:hover { background-color: rgba(100,200,255,0.25); }");

	actionsLayout->addWidget(editBtn);



	auto *applyBtn = new QToolButton(actionsRow);

	applyMaterialButton_ = applyBtn;

	applyBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);

	applyBtn->setAutoRaise(true);

	applyBtn->setIcon(makePlayIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));

	applyBtn->setText("Apply");

	applyBtn->setToolTip("Apply to active layer");

	actionsLayout->addWidget(applyBtn);

	// Auto-Map + Apply — promoted to primary row for beginners
	auto *autoMapBtn = new QToolButton(actionsRow);
	autoMapAndApplyMaterialButton_ = autoMapBtn;
	autoMapBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	autoMapBtn->setAutoRaise(true);
	autoMapBtn->setIcon(neonIcon(QStyle::SP_BrowserReload));
	autoMapBtn->setText("Auto-Map");
	autoMapBtn->setToolTip("Auto-assign Cut/Engrave from shapes, then apply selected material to all layers");
	actionsLayout->addWidget(autoMapBtn);

	auto *moreBtn = new QToolButton(actionsRow);

	moreBtn->setText("More");

	moreBtn->setCheckable(true);

	moreBtn->setToolTip("Show advanced material actions");

	actionsLayout->addWidget(moreBtn);



	auto *advancedRow = new QWidget(container);

	auto *advancedLayout = new QHBoxLayout(advancedRow);

	advancedLayout->setContentsMargins(0, 0, 0, 0);

	advancedLayout->setSpacing(6);

	advancedRow->setVisible(false);



	auto *delBtn = new QToolButton(advancedRow);

	deleteMaterialButton_ = delBtn;

	delBtn->setToolButtonStyle(Qt::ToolButtonIconOnly);

	delBtn->setAutoRaise(true);

	delBtn->setIcon(neonIcon(QStyle::SP_TrashIcon));

	delBtn->setToolTip("Delete material");

	advancedLayout->addWidget(delBtn);



	auto *importBtn = new QToolButton(advancedRow);

	importEasySetButton_ = importBtn;

	importBtn->setToolButtonStyle(Qt::ToolButtonIconOnly);

	importBtn->setAutoRaise(true);

	importBtn->setIcon(neonIcon(QStyle::SP_ArrowDown));

	importBtn->setToolTip("Import from xTool EasySet (by ID)");

	advancedLayout->addWidget(importBtn);



	auto *importFileBtn = new QToolButton(advancedRow);

	importFileBtn->setToolButtonStyle(Qt::ToolButtonIconOnly);

	importFileBtn->setAutoRaise(true);

	importFileBtn->setIcon(neonIcon(QStyle::SP_DialogOpenButton));

	importFileBtn->setToolTip("Import material presets from file");

	advancedLayout->addWidget(importFileBtn);



	auto *exportFileBtn = new QToolButton(advancedRow);

	exportFileBtn->setToolButtonStyle(Qt::ToolButtonIconOnly);

	exportFileBtn->setAutoRaise(true);

	exportFileBtn->setIcon(neonIcon(QStyle::SP_DialogSaveButton));

	exportFileBtn->setToolTip("Export selected materials to file");

	advancedLayout->addWidget(exportFileBtn);



	auto *applyAllBtn = new QToolButton(advancedRow);

	applyMaterialToAllLayersButton_ = applyAllBtn;

	applyAllBtn->setToolButtonStyle(Qt::ToolButtonIconOnly);

	applyAllBtn->setAutoRaise(true);

	applyAllBtn->setIcon(neonIcon(QStyle::SP_DialogApplyButton));

	applyAllBtn->setToolTip("Apply to all layers");

	advancedLayout->addWidget(applyAllBtn);



	auto *autoMapSettingsBtn = new QToolButton(advancedRow);

	autoMapSettingsButton_ = autoMapSettingsBtn;

	autoMapSettingsBtn->setToolButtonStyle(Qt::ToolButtonIconOnly);

	autoMapSettingsBtn->setAutoRaise(true);

	autoMapSettingsBtn->setIcon(neonIcon(QStyle::SP_FileDialogDetailedView));

	autoMapSettingsBtn->setToolTip("Auto-map settings");

	advancedLayout->addWidget(autoMapSettingsBtn);

	auto *communityBtn = new QToolButton(advancedRow);
	communityBtn->setToolButtonStyle(Qt::ToolButtonIconOnly);
	communityBtn->setAutoRaise(true);
	communityBtn->setIcon(neonIcon(QStyle::SP_CommandLink));
	communityBtn->setToolTip("Browse community material presets online");
	advancedLayout->addWidget(communityBtn);

	advancedLayout->addStretch(1);



	actionsLayout->addStretch(1);

	layout->addWidget(actionsRow, 0);

	layout->addWidget(advancedRow, 0);

	connect(moreBtn, &QToolButton::toggled, this, [advancedRow](bool visible) {

		advancedRow->setVisible(visible);

	});



	connect(materialsSearchEdit_, &QLineEdit::textChanged, this, [this] {

		syncMaterialsUiFromProfiles();

	});

	connect(materialsCategoryCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {

		syncMaterialsUiFromProfiles();

	});

	connect(materialsClearFilterButton_, &QAbstractButton::clicked, this, [this] {

		if (materialsSearchEdit_) materialsSearchEdit_->clear();

		if (materialsCategoryCombo_) {

			QSignalBlocker b(materialsCategoryCombo_);

			materialsCategoryCombo_->setCurrentIndex(0);

		}

		syncMaterialsUiFromProfiles();

	});



	materialsDock_->setWidget(container);

	// DO NOT add to dock area - materials now show only as floating compartment
	// addDockWidget(Qt::RightDockWidgetArea, materialsDock_);

	materialsDock_->setVisible(false);

	// if (operationsDock_) {
	// 	tabifyDockWidget(operationsDock_, materialsDock_);
	// 	operationsDock_->raise();
	// }



	if (toggleMaterialsDockAction_) {

		QSignalBlocker b(toggleMaterialsDockAction_);

		toggleMaterialsDockAction_->setChecked(false);  // Materials now in compartment

		connect(toggleMaterialsDockAction_, &QAction::toggled, this, [this](bool visible) {

			showMaterialsLibrary(visible);

		});

	}



	connect(materialsList_, &QListWidget::itemSelectionChanged, this, [this]() {

		if (!materialsList_) return;

		const auto selected = materialsList_->selectedItems();

		const int n = selected.size();

		if (deleteMaterialButton_) deleteMaterialButton_->setEnabled(n > 0);

		const bool single = (n == 1);

		if (editMaterialButton_) {

			bool canEdit = false;

			if (single) {

				const QString key = selected[0]->data(Qt::UserRole).toString();

				canEdit = key.startsWith(QStringLiteral("single:"));

			}

			editMaterialButton_->setEnabled(canEdit);

		}

		const bool canApply = single && structuredDoc_.has_value() && !structuredDoc_->layers.isEmpty();

		if (applyMaterialButton_) applyMaterialButton_->setEnabled(canApply);

		if (applyMaterialToAllLayersButton_) applyMaterialToAllLayersButton_->setEnabled(canApply);

		if (autoMapAndApplyMaterialButton_) autoMapAndApplyMaterialButton_->setEnabled(canApply);

		if (single) {

			const QString repName = selected[0]->data(Qt::UserRole + 1).toString();

			if (!repName.isEmpty()) {

				ProfilesManager::instance().setActiveMaterial(repName);

			}

		}

	});



	connect(addMaterialButton_, &QAbstractButton::clicked, this, [this] {

		ProfilesManager::MaterialProfile m;

		m.name = "";

		m.thicknessMm = 3.0;

		m.speedMmPerMin = 800.0;

		m.powerPercent = 60;

		if (!editMaterialDialog(this, m)) {

			return;

		}

		if (!ProfilesManager::instance().addMaterial(m)) {

			QMessageBox::warning(this, "Add Material", "A material with that name already exists (or the name is invalid).");

			return;

		}

		ProfilesManager::instance().setActiveMaterial(m.name);

	});



	connect(editMaterialButton_, &QAbstractButton::clicked, this, [this] {

		if (!materialsList_ || !materialsList_->currentItem()) return;

		const QString key = materialsList_->currentItem()->data(Qt::UserRole).toString();

		if (!key.startsWith(QStringLiteral("single:"))) {

			QMessageBox::information(this, "Edit Material", "Imported EasySet materials are grouped. Edit is only available for custom materials.");

			return;

		}

		const QString oldName = materialsList_->currentItem()->data(Qt::UserRole + 1).toString();

		auto m = ProfilesManager::instance().materialByName(oldName);

		if (!editMaterialDialog(this, m)) return;

		if (!ProfilesManager::instance().updateMaterial(oldName, m)) {

			QMessageBox::warning(this, "Edit Material", "Failed to update material (name may already exist or be invalid).");

			return;

		}

		ProfilesManager::instance().setActiveMaterial(m.name);

	});



	connect(deleteMaterialButton_, &QAbstractButton::clicked, this, [this] {

		if (!materialsList_) return;

		const auto selected = materialsList_->selectedItems();

		if (selected.isEmpty()) return;

		QSet<QString> namesToDelete;

		QSet<int> easySetIds;

		QString singleLabel;

		bool singleIsEasySet = false;

		if (selected.size() == 1 && selected[0]) {

			singleLabel = selected[0]->text();

			int id = 0;

			singleIsEasySet = selected[0]->data(Qt::UserRole).toString().startsWith(QStringLiteral("easyset:"));

			if (singleIsEasySet && selected[0]->data(Qt::UserRole).toString().startsWith(QStringLiteral("easyset:"))) {

				bool ok = false;

				id = selected[0]->data(Qt::UserRole).toString().mid(QStringLiteral("easyset:").size()).toInt(&ok);

				if (ok && id > 0) easySetIds.insert(id);

			}

		}

		for (auto *it : selected) {

			if (!it) continue;

			const QString key = it->data(Qt::UserRole).toString();

			if (key.startsWith(QStringLiteral("easyset:"))) {

				bool ok = false;

				const int id = key.mid(QStringLiteral("easyset:").size()).toInt(&ok);

				if (ok && id > 0) easySetIds.insert(id);

			} else {

				const QString name = it->data(Qt::UserRole + 1).toString();

				if (!name.isEmpty()) namesToDelete.insert(name);

			}

		}

		if (!easySetIds.isEmpty()) {

			const auto matsAll = ProfilesManager::instance().materials();

			for (const auto &m : matsAll) {

				if (m.extras.value(QStringLiteral("materialParaId")).toInt(0) > 0 && easySetIds.contains(m.extras.value(QStringLiteral("materialParaId")).toInt(0))) {

					namesToDelete.insert(m.name);

				}

			}

		}

		if (namesToDelete.isEmpty()) return;



		QString prompt;

		if (selected.size() == 1 && singleIsEasySet) {

			prompt = QString("Delete material '%1'?\n\nThis removes all imported presets for it.").arg(singleLabel);

		} else if (selected.size() == 1) {

			prompt = QString("Delete material '%1'?").arg(singleLabel);

		} else {

			prompt = QString("Delete %1 selected material entries?").arg(selected.size());

		}

		const auto res = QMessageBox::question(this, "Delete Material", prompt, QMessageBox::Yes | QMessageBox::No, QMessageBox::No);

		if (res != QMessageBox::Yes) return;



		bool anyFail = false;

		QStringList texturesToDelete;

		for (const auto &name : namesToDelete) {

			const auto m = ProfilesManager::instance().materialByName(name);

			const QString texPath = m.extras.value(QStringLiteral("pbrTexturePath")).toString();

			if (!texPath.isEmpty() && isMaterialLibraryPath(texPath)) {

				texturesToDelete << texPath;

			}

			if (!ProfilesManager::instance().removeMaterial(name)) {

				anyFail = true;

			}

		}

		for (const auto &path : texturesToDelete) {

			QFile::remove(path);

		}

		if (anyFail) {

			QMessageBox::warning(this, "Delete Material", "Some materials could not be deleted.");

		}

	});



	connect(importEasySetButton_, &QAbstractButton::clicked, this, [this] {

		bool ok = false;

		const int id = QInputDialog::getInt(this,

											"Import xTool EasySet",

											"EasySet Material ID (from the URL /easyset/materials/<id>):",

											1,

											1,

											2000000,

											1,

											&ok);

		if (!ok) return;

		easySetTryImportMaterialParaIntoLibrary(this, id);

	});



	connect(autoMapSettingsButton_, &QAbstractButton::clicked, this, [this] {

		constexpr double kDefault = 0.35;

		QSettings s;

		double current = s.value(QStringLiteral("AutoMap/scoreStrokeWidthMm"), kDefault).toDouble();

		if (!std::isfinite(current)) current = kDefault;

		current = std::clamp(current, 0.01, 5.0);



		QDialog dlg(this);

		dlg.setWindowTitle(QStringLiteral("Auto-map Settings"));

		auto *layout = new QVBoxLayout(&dlg);

		layout->setContentsMargins(10, 10, 10, 10);

		layout->setSpacing(8);



		auto *label = new QLabel(

			QStringLiteral("Score stroke width threshold (mm)\n\nStroke-only layers with max stroke width ≤ this value become Engrave (Line)."),

			&dlg);

		label->setWordWrap(true);

		layout->addWidget(label);



		auto *spin = new QDoubleSpinBox(&dlg);

		spin->setRange(0.01, 5.0);

		spin->setDecimals(2);

		spin->setSingleStep(0.05);

		spin->setValue(current);

		layout->addWidget(spin);



		auto *buttons = new QDialogButtonBox(&dlg);

		auto *resetBtn = buttons->addButton(QStringLiteral("Reset (0.35)"), QDialogButtonBox::ResetRole);

		buttons->addButton(QDialogButtonBox::Cancel);

		buttons->addButton(QDialogButtonBox::Ok);

		layout->addWidget(buttons);



		QObject::connect(resetBtn, &QAbstractButton::clicked, &dlg, [spin] {

			spin->setValue(kDefault);

		});

		QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);

		QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

		applyCompactValueInputs(&dlg);



		if (dlg.exec() != QDialog::Accepted) return;

		const double v = spin->value();

		s.setValue(QStringLiteral("AutoMap/scoreStrokeWidthMm"), v);

		statusBar()->showMessage(QString("Auto-map score threshold set to %1 mm.").arg(v, 0, 'f', 2), 5000);

	});

	connect(communityBtn, &QAbstractButton::clicked, this, [] {
		QDesktopServices::openUrl(QUrl(QStringLiteral("https://axisglam.com/materials")));
	});

	auto exportMaterialsToFile = [this](const QString &path, const QVector<QString> &names) {

		QJsonArray arr;

		for (const auto &name : names) {

			const auto m = ProfilesManager::instance().materialByName(name);

			if (m.name.trimmed().isEmpty()) continue;

			QJsonObject o;

			o.insert(QStringLiteral("name"), m.name);

			o.insert(QStringLiteral("thicknessMm"), m.thicknessMm);

			o.insert(QStringLiteral("speedMmPerMin"), m.speedMmPerMin);

			o.insert(QStringLiteral("powerPercent"), m.powerPercent);

			o.insert(QStringLiteral("extras"), m.extras);

			arr.append(o);

		}

		QJsonObject root;

		root.insert(QStringLiteral("format"), QStringLiteral("laserapp_materials"));

		root.insert(QStringLiteral("version"), 1);

		root.insert(QStringLiteral("materials"), arr);

		QFile f(path);

		if (!f.open(QIODevice::WriteOnly)) {

			QMessageBox::warning(this, QStringLiteral("Export Materials"), QStringLiteral("Failed to write file."));

			return;

		}

		f.write(QJsonDocument(root).toJson(QJsonDocument::Indented));

		f.close();

		statusBar()->showMessage(QStringLiteral("Materials exported."), 2000);

	};



	connect(exportFileBtn, &QAbstractButton::clicked, this, [this, exportMaterialsToFile] {

		QSet<QString> names;

		const auto matsAll = ProfilesManager::instance().materials();

		const auto selected = materialsList_ ? materialsList_->selectedItems() : QList<QListWidgetItem *>();

		if (!selected.isEmpty()) {

			for (auto *it : selected) {

				if (!it) continue;

				const QString key = it->data(Qt::UserRole).toString();

				const QString repName = it->data(Qt::UserRole + 1).toString();

				if (key.startsWith(QStringLiteral("easyset:"))) {

					bool ok = false;

					const int id = key.mid(QStringLiteral("easyset:").size()).toInt(&ok);

					if (ok && id > 0) {

						for (const auto &m : matsAll) {

							if (m.extras.value(QStringLiteral("materialParaId")).toInt(0) == id) {

								names.insert(m.name);

							}

						}

					}

				} else if (!repName.isEmpty()) {

					names.insert(repName);

				}

			}

		} else {

			// Default: export all custom (non-EasySet) materials.

			for (const auto &m : matsAll) {

				if (m.extras.value(QStringLiteral("source")).toString() == QStringLiteral("xtool_easyset")) continue;

				names.insert(m.name);

			}

		}

		if (names.isEmpty()) {

			QMessageBox::information(this, QStringLiteral("Export Materials"), QStringLiteral("No materials to export."));

			return;

		}

		const QString path = QFileDialog::getSaveFileName(this, QStringLiteral("Export Materials"), QString(), QStringLiteral("JSON (*.json)"));

		if (path.isEmpty()) return;

		exportMaterialsToFile(path, names.values().toVector());

	});



	connect(importFileBtn, &QAbstractButton::clicked, this, [this] {

		const QString path = QFileDialog::getOpenFileName(this, QStringLiteral("Import Materials"), QString(), QStringLiteral("JSON (*.json)"));

		if (path.isEmpty()) return;

		QFile f(path);

		if (!f.open(QIODevice::ReadOnly)) {

			QMessageBox::warning(this, QStringLiteral("Import Materials"), QStringLiteral("Failed to open file."));

			return;

		}

		const QByteArray bytes = f.readAll();

		f.close();

		QJsonParseError pe{};

		const QJsonDocument doc = QJsonDocument::fromJson(bytes, &pe);

		if (!doc.isObject()) {

			QMessageBox::warning(this, QStringLiteral("Import Materials"), QStringLiteral("Invalid JSON file."));

			return;

		}

		const QJsonObject root = doc.object();

		if (root.value(QStringLiteral("format")).toString() != QStringLiteral("laserapp_materials")) {

			QMessageBox::warning(this, QStringLiteral("Import Materials"), QStringLiteral("Unrecognized file format."));

			return;

		}

		const QJsonArray arr = root.value(QStringLiteral("materials")).toArray();

		if (arr.isEmpty()) {

			QMessageBox::information(this, QStringLiteral("Import Materials"), QStringLiteral("No materials found in file."));

			return;

		}

		enum class ConflictMode { Ask, OverwriteAll, SkipAll, KeepAll };

		ConflictMode mode = ConflictMode::Ask;

		int imported = 0;

		int overwritten = 0;

		int skipped = 0;

		int renamed = 0;

		QString firstName;

		QSet<QString> existingNames;

		for (const auto &m : ProfilesManager::instance().materials()) {

			existingNames.insert(m.name);

		}

		auto makeUniqueName = [&](const QString &base) {

			QString trimmed = base.trimmed();

			if (trimmed.isEmpty()) trimmed = QStringLiteral("Material");

			QString candidate = trimmed + QStringLiteral(" (imported)");

			int n = 2;

			while (existingNames.contains(candidate)) {

				candidate = QStringLiteral("%1 (imported %2)").arg(trimmed).arg(n++);

			}

			return candidate;

		};

		for (const auto &v : arr) {

			if (!v.isObject()) continue;

			const QJsonObject o = v.toObject();

			ProfilesManager::MaterialProfile m;

			m.name = o.value(QStringLiteral("name")).toString().trimmed();

			m.thicknessMm = o.value(QStringLiteral("thicknessMm")).toDouble(m.thicknessMm);

			m.speedMmPerMin = o.value(QStringLiteral("speedMmPerMin")).toDouble(m.speedMmPerMin);

			m.powerPercent = o.value(QStringLiteral("powerPercent")).toInt(m.powerPercent);

			m.extras = o.value(QStringLiteral("extras")).toObject();

			if (m.name.isEmpty()) continue;

			bool ok = ProfilesManager::instance().addMaterial(m);

			if (!ok) {

				if (mode == ConflictMode::Ask) {

					QMessageBox msg(this);

					msg.setWindowTitle(QStringLiteral("Import Materials"));

					msg.setText(QStringLiteral("Material '%1' already exists.").arg(m.name));

					msg.setInformativeText(QStringLiteral("Choose how to resolve this conflict."));

					auto *overwriteBtn = msg.addButton(QStringLiteral("Overwrite"), QMessageBox::AcceptRole);

					auto *skipBtn = msg.addButton(QStringLiteral("Skip"), QMessageBox::RejectRole);

					auto *keepBtn = msg.addButton(QStringLiteral("Keep Both"), QMessageBox::ActionRole);

					auto *cancelBtn = msg.addButton(QMessageBox::Cancel);

					msg.exec();

					if (msg.clickedButton() == cancelBtn) {

						break;

					}

					if (msg.clickedButton() == overwriteBtn) {

						mode = ConflictMode::OverwriteAll;

					} else if (msg.clickedButton() == keepBtn) {

						mode = ConflictMode::KeepAll;

					} else {

						mode = ConflictMode::SkipAll;

					}

				}

				if (mode == ConflictMode::OverwriteAll) {

					ok = ProfilesManager::instance().updateMaterial(m.name, m);

					if (ok) overwritten++;

				} else if (mode == ConflictMode::KeepAll) {

					const QString newName = makeUniqueName(m.name);

					m.name = newName;

					ok = ProfilesManager::instance().addMaterial(m);

					if (ok) renamed++;

				} else {

					ok = false;

				}

			}

			if (ok) {

				existingNames.insert(m.name);

				if (firstName.isEmpty()) firstName = m.name;

				imported++;

			} else {

				skipped++;

			}

		}

		if (imported > 0 && !firstName.isEmpty()) {

			ProfilesManager::instance().setActiveMaterial(firstName);

		}

		statusBar()->showMessage(QStringLiteral("Materials imported: %1 (overwritten %2, kept both %3, skipped %4).").arg(imported).arg(overwritten).arg(renamed).arg(skipped), 3500);

	});



	auto resolveEasySetSet = [this](int materialParaId,

							const ProfilesManager::MaterialProfile **outCut,

							const ProfilesManager::MaterialProfile **outScore,

							const ProfilesManager::MaterialProfile **outEngrave) {

		if (outCut) *outCut = nullptr;

		if (outScore) *outScore = nullptr;

		if (outEngrave) *outEngrave = nullptr;

		const int machineWatts = (machineType_ == laserapp::MachineType::GrblLaser) ? machineLaserWatts_ : 0;

		const MachineSurfaceMode surfaceMode = machineSurfaceMode_;

		const QString deviceModeCode = easySetPreferredDeviceModeCode();

		const auto matsAll = ProfilesManager::instance().materials();

		for (const auto &m : matsAll) {

			if (m.extras.value(QStringLiteral("materialParaId")).toInt(0) != materialParaId) continue;

			if (!easySetMatchesMachineProfileFilters(m, machineWatts, surfaceMode, deviceModeCode)) continue;

			const auto pt = m.extras.value(QStringLiteral("processingType")).toObject();

			switch (easySetOpKindFromProcessingType(pt)) {

				case EasySetOpKind::Cut:

					if (outCut && !*outCut) *outCut = &m;

					break;

				case EasySetOpKind::Score:

					if (outScore && !*outScore) *outScore = &m;

					break;

				case EasySetOpKind::Engrave:

					if (outEngrave && !*outEngrave) *outEngrave = &m;

					break;

				case EasySetOpKind::Unknown:

				default:

					break;

			}

		}

		// Fallbacks.

		if (outScore && !*outScore) *outScore = (outEngrave ? *outEngrave : nullptr);

		if (outEngrave && !*outEngrave) *outEngrave = (outScore ? *outScore : nullptr);

	};



	auto layerDesiredEasySetKind = [](const laserapp::SvgLayer &layer) {

		if (layer.opType == laserapp::LayerOperationType::Cut) return EasySetOpKind::Cut;

		if (layer.opType == laserapp::LayerOperationType::Engrave) {

			return (layer.engraveMode == laserapp::EngraveMode::Fill) ? EasySetOpKind::Engrave : EasySetOpKind::Score;

		}

		return EasySetOpKind::Unknown;

	};



	connect(applyMaterialButton_, &QAbstractButton::clicked, this, [this, resolveEasySetSet, layerDesiredEasySetKind] {

		if (!materialsList_ || !materialsList_->currentItem()) return;

		if (!structuredDoc_.has_value() || structuredDoc_->layers.isEmpty()) return;

		const QString key = materialsList_->currentItem()->data(Qt::UserRole).toString();

		const QString repName = materialsList_->currentItem()->data(Qt::UserRole + 1).toString();



		int materialParaId = 0;

		if (key.startsWith(QStringLiteral("easyset:"))) {

			bool ok = false;

			materialParaId = key.mid(QStringLiteral("easyset:").size()).toInt(&ok);

			if (!ok) materialParaId = 0;

		}



		const auto before = *structuredDoc_;

		auto after = before;

		const int li = qBound(0, activeLayerIndex_, after.layers.size() - 1);

		auto &layer = after.layers[li];



		if (materialParaId > 0) {

			const ProfilesManager::MaterialProfile *cutMat = nullptr;

			const ProfilesManager::MaterialProfile *scoreMat = nullptr;

			const ProfilesManager::MaterialProfile *engraveMat = nullptr;

			resolveEasySetSet(materialParaId, &cutMat, &scoreMat, &engraveMat);

			const EasySetOpKind desired = layerDesiredEasySetKind(layer);

			const ProfilesManager::MaterialProfile *m = nullptr;

			if (desired == EasySetOpKind::Cut) m = cutMat;

			else if (desired == EasySetOpKind::Engrave) m = engraveMat;

			else if (desired == EasySetOpKind::Score) m = scoreMat;

			if (!m) return;

			layer.feedRateMmPerMin = m->speedMmPerMin;

			layer.powerS = qBound(0, static_cast<int>(std::lround(m->powerPercent * 10.0)), 1000);

			undoStack_.push(new ReplaceDocumentCommand(this, QString("Apply Material: -%1").arg(materialsList_->currentItem()->text()), before, after));

			statusBar()->showMessage(
				QStringLiteral("Applied '%1' → %2: %3 mm/min, %4% power")
					.arg(materialsList_->currentItem()->text())
					.arg(layer.name.isEmpty() ? QStringLiteral("Layer %1").arg(li) : layer.name)
					.arg(m->speedMmPerMin, 0, 'f', 0)
					.arg(m->powerPercent),
				4000);

			return;

		}



		if (repName.isEmpty()) return;

		const auto selectedMat = ProfilesManager::instance().materialByName(repName);

		// Prefer per-type set settings when present.

		double speed = selectedMat.speedMmPerMin;

		int powerPct = selectedMat.powerPercent;

		{

			const QJsonObject set = selectedMat.extras.value(QStringLiteral("laserappMaterialSet")).toObject();

			QString key;

			if (layer.opType == laserapp::LayerOperationType::Cut) key = QStringLiteral("cut");

			else if (layer.opType == laserapp::LayerOperationType::Engrave) {

				key = (layer.engraveMode == laserapp::EngraveMode::Fill) ? QStringLiteral("engrave") : QStringLiteral("score");

			}

			if (!key.isEmpty() && set.contains(key) && set.value(key).isObject()) {

				const QJsonObject entry = set.value(key).toObject();

				speed = entry.value(QStringLiteral("speedMmPerMin")).toDouble(speed);

				powerPct = entry.value(QStringLiteral("powerPercent")).toInt(powerPct);

			}

		}

		layer.feedRateMmPerMin = speed;

		layer.powerS = qBound(0, static_cast<int>(std::lround(std::clamp(powerPct, 0, 100) * 10.0)), 1000);

		undoStack_.push(new ReplaceDocumentCommand(this, QString("Apply Material: -%1").arg(selectedMat.name), before, after));

		// Show feedback toast with applied settings
		statusBar()->showMessage(
			QStringLiteral("Applied '%1' → %2: %3 mm/min, %4% power")
				.arg(selectedMat.name)
				.arg(layer.name.isEmpty() ? QStringLiteral("Layer %1").arg(li) : layer.name)
				.arg(speed, 0, 'f', 0)
				.arg(powerPct),
			4000);

	});



	connect(applyMaterialToAllLayersButton_, &QAbstractButton::clicked, this, [this, resolveEasySetSet] {

		if (!materialsList_ || !materialsList_->currentItem()) return;

		if (!structuredDoc_.has_value() || structuredDoc_->layers.isEmpty()) return;

		const QString key = materialsList_->currentItem()->data(Qt::UserRole).toString();

		const QString repName = materialsList_->currentItem()->data(Qt::UserRole + 1).toString();



		int materialParaId = 0;

		if (key.startsWith(QStringLiteral("easyset:"))) {

			bool ok = false;

			materialParaId = key.mid(QStringLiteral("easyset:").size()).toInt(&ok);

			if (!ok) materialParaId = 0;

		}



		const auto before = *structuredDoc_;

		auto after = before;



		int appliedLayers = 0;

		if (materialParaId > 0) {

			const ProfilesManager::MaterialProfile *cutMat = nullptr;

			const ProfilesManager::MaterialProfile *scoreMat = nullptr;

			const ProfilesManager::MaterialProfile *engraveMat = nullptr;

			resolveEasySetSet(materialParaId, &cutMat, &scoreMat, &engraveMat);



			for (int i = 0; i < after.layers.size(); ++i) {

				auto &layer = after.layers[i];

				const ProfilesManager::MaterialProfile *m = nullptr;

				if (layer.opType == laserapp::LayerOperationType::Cut) {

					m = cutMat;

				} else if (layer.opType == laserapp::LayerOperationType::Engrave) {

					m = (layer.engraveMode == laserapp::EngraveMode::Fill) ? engraveMat : scoreMat;

				}

				if (!m) continue;

				layer.feedRateMmPerMin = m->speedMmPerMin;

				layer.powerS = qBound(0, static_cast<int>(std::lround(m->powerPercent * 10.0)), 1000);

				appliedLayers++;

			}



			if (appliedLayers > 0) {

				undoStack_.push(new ReplaceDocumentCommand(this, QString("Apply Material Set: %1").arg(materialsList_->currentItem()->text()), before, after));

				statusBar()->showMessage(QString("Applied material set to %1 layer(s).").arg(appliedLayers), 2000);

			}

			return;

		}



		if (repName.isEmpty()) return;

		const auto selectedMat = ProfilesManager::instance().materialByName(repName);

		applyMaterialProfileToAllLayers(after, selectedMat);

		appliedLayers = after.layers.size();

		if (appliedLayers > 0) {

			undoStack_.push(new ReplaceDocumentCommand(this, QString("Apply Material: -%1 (All Layers)").arg(selectedMat.name), before, after));

			statusBar()->showMessage(QString("Applied material to %1 layer(s).").arg(appliedLayers), 2000);

		}

	});



	connect(autoMapAndApplyMaterialButton_, &QAbstractButton::clicked, this, [this, resolveEasySetSet] {

		if (!materialsList_ || !materialsList_->currentItem()) return;

		if (!structuredDoc_.has_value() || structuredDoc_->layers.isEmpty()) return;

		const QString key = materialsList_->currentItem()->data(Qt::UserRole).toString();

		const QString repName = materialsList_->currentItem()->data(Qt::UserRole + 1).toString();



		int materialParaId = 0;

		if (key.startsWith(QStringLiteral("easyset:"))) {

			bool ok = false;

			materialParaId = key.mid(QStringLiteral("easyset:").size()).toInt(&ok);

			if (!ok) materialParaId = 0;

		}

		if (materialParaId <= 0 && repName.isEmpty()) return;



		const auto before = *structuredDoc_;

		auto after = before;



		QStringList changes;

		QStringList warnings;

		const int changedLayers = autoAssignLayerOpsFromShapes(after, &changes, &warnings);



		int appliedLayers = 0;

		if (materialParaId > 0) {

			const ProfilesManager::MaterialProfile *cutMat = nullptr;

			const ProfilesManager::MaterialProfile *scoreMat = nullptr;

			const ProfilesManager::MaterialProfile *engraveMat = nullptr;

			resolveEasySetSet(materialParaId, &cutMat, &scoreMat, &engraveMat);



			for (int i = 0; i < after.layers.size(); ++i) {

				auto &layer = after.layers[i];

				const ProfilesManager::MaterialProfile *m = nullptr;

				if (layer.opType == laserapp::LayerOperationType::Cut) {

					m = cutMat;

				} else if (layer.opType == laserapp::LayerOperationType::Engrave) {

					m = (layer.engraveMode == laserapp::EngraveMode::Fill) ? engraveMat : scoreMat;

				}

				if (!m) continue;

				layer.feedRateMmPerMin = m->speedMmPerMin;

				layer.powerS = qBound(0, static_cast<int>(std::lround(m->powerPercent * 10.0)), 1000);

				appliedLayers++;

			}

		} else {

			const auto selectedMat = ProfilesManager::instance().materialByName(repName);

			applyMaterialProfileToAllLayers(after, selectedMat);

			appliedLayers = after.layers.size();

		}



		if (changedLayers > 0 || appliedLayers > 0) {

			undoStack_.push(new ReplaceDocumentCommand(this, QString("Auto Map + Apply: %1").arg(materialsList_->currentItem()->text()), before, after));

			statusBar()->showMessage(QString("Auto-mapped %1 layer(s); applied to %2 layer(s).").arg(changedLayers).arg(appliedLayers), 5000);

		}



		if (!warnings.isEmpty()) {

			QMessageBox mb(this);

			mb.setIcon(QMessageBox::Information);

			mb.setWindowTitle(QStringLiteral("Auto Map + Apply"));

			mb.setText(QString("Auto-mapped %1 layer(s) and applied to %2 layer(s).").arg(changedLayers).arg(appliedLayers));

			mb.setInformativeText(QStringLiteral("Some layers had mixed or empty content. Review the details if results look off."));

			QString details;

			if (!changes.isEmpty()) {

				details += QStringLiteral("Changes:\n");

				details += changes.join(QStringLiteral("\n"));

				details += QStringLiteral("\n\n");

			}

			details += QStringLiteral("Notes:\n");

			details += warnings.join(QStringLiteral("\n"));

			mb.setDetailedText(details);

			mb.exec();

		}

	});



	if (editMaterialButton_) editMaterialButton_->setEnabled(false);

	if (deleteMaterialButton_) deleteMaterialButton_->setEnabled(false);

	if (applyMaterialButton_) applyMaterialButton_->setEnabled(false);

	if (applyMaterialToAllLayersButton_) applyMaterialToAllLayersButton_->setEnabled(false);

	if (autoMapAndApplyMaterialButton_) autoMapAndApplyMaterialButton_->setEnabled(false);

}

// ============================================================
// Material Helper Functions (Extracted/Implemented)
// ============================================================

QString MainWindow::easySetPreferredDeviceModeCode() const {
	// Return device mode code based on current machine configuration
	// Used for EasySet material imports from xTool/Lightburn
	// TODO: Customize based on machineType_ if needed
	return QString("GENERIC_CO2");
}

bool MainWindow::isMaterialLibraryPath(const QString &path) {
	const QString root = QDir(materialLibraryRoot()).absolutePath() + QDir::separator();
	const QString abs = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
	return abs.startsWith(root, Qt::CaseInsensitive);
}

bool MainWindow::applyLibraryMaterialSelection(const QString &name) {
	const auto m = ProfilesManager::instance().materialByName(name);
	const QString path = m.extras.value(QStringLiteral("pbrTexturePath")).toString();
	if (path.isEmpty()) return false;
	QImage img(path);
	if (img.isNull()) return false;
	main3dBaseImage_ = img;
	main3dBaseImageName_ = name;
	return true;
}

bool MainWindow::importPbrFromFolder(const QString &folder, QString *outName, const QString &nameOverride) {
	QString name;
	QImage img = loadAmbientCgBaseImage(folder, &name);
	if (img.isNull()) return false;
	const QString finalName = nameOverride.isEmpty() ? name : nameOverride;
	const QString importedName = addImportedMaterialFromImage(finalName, img);
	if (importedName.isEmpty()) return false;
	if (outName) *outName = importedName;
	return true;
}

bool MainWindow::importPbrFromZip(const QString &zipPath, QString *outName, QString *outError, const QString &nameOverride) {
	QTemporaryDir tmp;
	if (!tmp.isValid()) {
		if (outError) *outError = QStringLiteral("Failed to create temp folder.");
		return false;
	}
	if (!extractZipToDir(zipPath, tmp.path(), outError)) {
		return false;
	}
	return importPbrFromFolder(tmp.path(), outName, nameOverride);
}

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
void MainWindow::rebuildCustomMaterialsFromProfiles() {

		static bool migrated = false;

		if (!migrated) {

			migrated = true;

			QSettings s(QStringLiteral("AxisGlam"), QStringLiteral("AxisGlam"));

			s.beginGroup(QStringLiteral("MaterialLibrary"));

			const int count = s.beginReadArray(QStringLiteral("items"));

			for (int i = 0; i < count; ++i) {

				s.setArrayIndex(i);

				const QString name = s.value(QStringLiteral("name")).toString();

				const QString imagePath = s.value(QStringLiteral("imagePath")).toString();

				if (name.isEmpty() || imagePath.isEmpty() || !QFileInfo::exists(imagePath)) continue;

				const auto mats = ProfilesManager::instance().materials();

				bool exists = false;

				for (const auto &m : mats) {

					if (m.name == name) { exists = true; break; }

				}

				if (exists) continue;

				QImage img(imagePath);

				if (img.isNull()) continue;

				addImportedMaterialFromImage(name, img, false);

			}

			s.endArray();

			s.endGroup();

			if (count > 0) {

				s.remove(QStringLiteral("MaterialLibrary"));

			}

		}

		customMaterials_.clear();

		const auto mats = ProfilesManager::instance().materials();

		for (const auto &m : mats) {

			const QString path = m.extras.value(QStringLiteral("pbrTexturePath")).toString();

			if (path.isEmpty() || !QFileInfo::exists(path)) continue;

			customMaterials_.push_back(CustomMaterialEntry{m.name, path});

		}

	}
void MainWindow::rebuildMain3dMaterialLibraryEntries() {

		if (!main3dMaterialTypeCombo_) return;

		const QString current = main3dMaterialTypeCombo_->currentData().toString();

		for (int i = main3dMaterialTypeCombo_->count() - 1; i >= 0; --i) {

			const QString data = main3dMaterialTypeCombo_->itemData(i).toString();

			if (data.startsWith(QStringLiteral("lib:"))) {

				main3dMaterialTypeCombo_->removeItem(i);

			}

		}

		for (const auto &e : customMaterials_) {

			const QString key = QStringLiteral("lib:") + e.name;

			const QString label = QStringLiteral("Library: ") + e.name;

			const int customIdx = main3dMaterialTypeCombo_->findData(QStringLiteral("custom"));

			const int insertAt = (customIdx >= 0) ? customIdx : main3dMaterialTypeCombo_->count();

			main3dMaterialTypeCombo_->insertItem(insertAt, label, key);

		}

		const int restoreIdx = main3dMaterialTypeCombo_->findData(current);

		if (restoreIdx >= 0) main3dMaterialTypeCombo_->setCurrentIndex(restoreIdx);

	}
bool MainWindow::setWorkpieceFromSelection(const QVector<int> &indices) {

		if (!structuredDoc_.has_value() || indices.isEmpty()) {

			return false;

		}

		QPainterPath acc;

		for (int idx : indices) {

			if (idx < 0 || idx >= structuredDoc_->shapes.size()) continue;

			const auto &shape = structuredDoc_->shapes[idx];

			if (!shape.outputEnabled) continue;

			if (shape.type == laserapp::SvgShapeType::Image) {

				QRectF r = shape.rect.normalized();

				if (r.isEmpty()) continue;

				QPainterPath p;

				p.addRect(r);

				const QTransform translateM = QTransform::fromTranslate(shape.translate.x(), shape.translate.y());

				QTransform combined = translateM * shape.transform;

				acc.addPath(combined.map(p));

				continue;

			}

			QPainterPath p = shapeToScenePath(shape);

			if (!p.isEmpty()) acc.addPath(p);

		}

		const QRectF bounds = acc.boundingRect();

		if (!bounds.isValid() || bounds.width() <= 0.0 || bounds.height() <= 0.0) {

			return false;

		}

		main3dWorkpiecePath_ = acc;

		main3dWorkpieceRect_ = bounds;

		main3dHasWorkpieceShape_ = true;

		if (main3dUseWorkpieceShapeCheck_) {

			QSignalBlocker b(main3dUseWorkpieceShapeCheck_);

			main3dUseWorkpieceShapeCheck_->setChecked(true);

		}

		if (main3dUseDocumentSizeCheck_) {

			QSignalBlocker b(main3dUseDocumentSizeCheck_);

			main3dUseDocumentSizeCheck_->setChecked(false);

		}

		if (main3dWorkpieceWidthSpin_ && main3dWorkpieceHeightSpin_) {

			QSignalBlocker b1(main3dWorkpieceWidthSpin_);

			QSignalBlocker b2(main3dWorkpieceHeightSpin_);

			main3dWorkpieceWidthSpin_->setValue(bounds.width());

			main3dWorkpieceHeightSpin_->setValue(bounds.height());

		}

		return true;

	}
void MainWindow::applyMaterialProfileToAllLayers(laserapp::SvgDocument &doc, const ProfilesManager::MaterialProfile &mat) const {

		for (auto &layer : doc.layers) {

			EasySetOpKind kind = EasySetOpKind::Unknown;

			if (layer.opType == laserapp::LayerOperationType::Cut) {

				kind = EasySetOpKind::Cut;

			} else if (layer.opType == laserapp::LayerOperationType::Engrave) {

				kind = (layer.engraveMode == laserapp::EngraveMode::Fill) ? EasySetOpKind::Engrave : EasySetOpKind::Score;

			}

			double speed = mat.speedMmPerMin;

			int powerPct = mat.powerPercent;

			materialSetLookup(mat, kind, &speed, &powerPct);

			layer.feedRateMmPerMin = std::max(0.01, speed);

			layer.powerS = qBound(0, int(std::lround(std::clamp(powerPct, 0, 100) * 10.0)), 1000);

		}

	}

QString MainWindow::guessMaterialCategoryFromName(const QString &name) {

		const QString n = name.trimmed().toLower();

		if (n.contains("plywood")) return QStringLiteral("Plywood");

		if (n.contains("mdf")) return QStringLiteral("MDF");

		if (n.contains("acrylic")) return QStringLiteral("Acrylic");

		if (n.contains("leather")) return QStringLiteral("Leather");

		if (n.contains("cardboard")) return QStringLiteral("Cardboard");

		if (n.contains("paper")) return QStringLiteral("Paper");

		if (n.contains("wood")) return QStringLiteral("Wood");

		if (n.contains("glass")) return QStringLiteral("Glass");

		if (n.contains("fabric") || n.contains("cloth") || n.contains("textile")) return QStringLiteral("Fabric");

		if (n.contains("rubber")) return QStringLiteral("Rubber");

		if (n.contains("stone") || n.contains("slate") || n.contains("granite") || n.contains("marble")) return QStringLiteral("Stone");

		if (n.contains("metal") || n.contains("steel") || n.contains("aluminum") || n.contains("aluminium") || n.contains("brass") || n.contains("copper")) {

			return QStringLiteral("Metal");

		}

		return QString();

	}

QImage MainWindow::loadAmbientCgBaseImage(const QString &folder, QString *outName) {

		QDir dir(folder);

		if (!dir.exists()) return QImage();

		const QString baseColor = findTextureByTokens(dir, {"color"});

		QString albedo = baseColor;

		if (albedo.isEmpty()) albedo = findTextureByTokens(dir, {"basecolor"});

		if (albedo.isEmpty()) albedo = findTextureByTokens(dir, {"albedo"});

		if (albedo.isEmpty()) albedo = findTextureByTokens(dir, {"diffuse"});

		if (albedo.isEmpty()) return QImage();



		QImage colorImg(albedo);

		if (colorImg.isNull()) return QImage();

		QImage aoImg;

		const QString ao = findTextureByTokens(dir, {"ao"});

		if (!ao.isEmpty()) {

			aoImg = QImage(ao);

		}

		if (!aoImg.isNull()) {

			aoImg = aoImg.convertToFormat(QImage::Format_Grayscale8);

			if (aoImg.size() != colorImg.size()) {

				aoImg = aoImg.scaled(colorImg.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);

			}

			colorImg = colorImg.convertToFormat(QImage::Format_ARGB32);

			for (int y = 0; y < colorImg.height(); ++y) {

				QRgb *line = reinterpret_cast<QRgb *>(colorImg.scanLine(y));

				const uchar *aoLine = aoImg.constScanLine(y);

				for (int x = 0; x < colorImg.width(); ++x) {

					const int aoVal = aoLine[x];

					const double aoFactor = 0.5 + 0.5 * (aoVal / 255.0);

					const QColor c = QColor::fromRgb(line[x]);

					line[x] = qRgb(

						std::clamp(int(c.red() * aoFactor), 0, 255),

						std::clamp(int(c.green() * aoFactor), 0, 255),

						std::clamp(int(c.blue() * aoFactor), 0, 255));

				}

			}

		}

		if (outName) {

			*outName = QFileInfo(albedo).completeBaseName();

		}

		return colorImg;

	}

QString MainWindow::materialLibraryRoot() {

		const QString base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);

		QDir dir(base);

		if (!dir.exists()) dir.mkpath(base);

		const QString mats = dir.filePath(QStringLiteral("materials"));

		QDir matsDir(mats);

		if (!matsDir.exists()) matsDir.mkpath(mats);

		return mats;

	}

bool MainWindow::extractZipToDir(const QString &zipPath, const QString &dstDir, QString *outError) {

		QDir base(dstDir);

		if (!base.exists() && !base.mkpath(dstDir)) {

			if (outError) *outError = QStringLiteral("Failed to create destination folder.");

			return false;

		}

#if !QT_CONFIG(process)
		Q_UNUSED(zipPath)
		if (outError) *outError = QStringLiteral("Zip extraction is unavailable on this platform.");
		return false;
#else

		QProcess proc;

#if defined(Q_OS_WIN)

		const QString cmd = QStringLiteral("Expand-Archive -LiteralPath \"%1\" -DestinationPath \"%2\" -Force")

			.arg(zipPath, dstDir);

		proc.start(QStringLiteral("powershell"), {QStringLiteral("-NoProfile"), QStringLiteral("-Command"), cmd});

#else

		proc.start(QStringLiteral("unzip"), {QStringLiteral("-o"), zipPath, QStringLiteral("-d"), dstDir});

#endif

		if (!proc.waitForFinished(60000)) {

			if (outError) *outError = QStringLiteral("Zip extraction timed out.");

			return false;

		}

		if (proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0) {

			if (outError) *outError = QStringLiteral("Zip extraction failed. Ensure unzip tools are available.");

			return false;

		}

		return true;

#endif

	}

bool MainWindow::editMaterialDialog(QWidget *parent, ProfilesManager::MaterialProfile &m) {

		QDialog dlg(parent);

		dlg.setWindowTitle("Material");

		auto *form = new QFormLayout(&dlg);

		auto *nameEdit = new QLineEdit(&dlg);

		nameEdit->setText(m.name);

		auto *machineCombo = new QComboBox(&dlg);

		machineCombo->addItem(QStringLiteral("(Any machine)"), QString());

		{

			QVector<ProfilesManager::MachineProfile> machines = ProfilesManager::instance().machines();

			std::sort(machines.begin(), machines.end(), [](const auto &a, const auto &b) {

				return QString::localeAwareCompare(a.name, b.name) < 0;

			});

			for (const auto &mp : machines) {

				if (mp.name.trimmed().isEmpty()) continue;

				machineCombo->addItem(mp.name, mp.name);

			}

			const QString requiredMachine = m.extras.value(QStringLiteral("machineName")).toString().trimmed();

			const int idx = requiredMachine.isEmpty() ? 0 : machineCombo->findData(requiredMachine);

			if (idx >= 0) machineCombo->setCurrentIndex(idx);

		}

		auto *lensEdit = new QLineEdit(&dlg);

		lensEdit->setPlaceholderText(QStringLiteral("Optional (e.g. 2in, 4in, diode)"));

		lensEdit->setText(m.extras.value(QStringLiteral("lens")).toString());

		auto *categoryCombo = new QComboBox(&dlg);

		categoryCombo->setEditable(true);

		categoryCombo->addItem(QString());

		for (const auto &c : defaultMaterialCategories()) categoryCombo->addItem(c);

		const QString categoryValue = m.extras.value(QStringLiteral("category")).toString().trimmed();

		if (!categoryValue.isEmpty()) {

			const int idx = categoryCombo->findText(categoryValue, Qt::MatchFixedString);

			if (idx >= 0) categoryCombo->setCurrentIndex(idx);

			else categoryCombo->setEditText(categoryValue);

		}

		auto *thicknessSpin = new QDoubleSpinBox(&dlg);

		thicknessSpin->setRange(0.0, 200.0);

		thicknessSpin->setDecimals(2);

		thicknessSpin->setValue(m.thicknessMm);

		auto *speedSpin = new QDoubleSpinBox(&dlg);

		speedSpin->setRange(0.01, 5000.0);

		speedSpin->setDecimals(2);

		speedSpin->setValue(std::max(0.0, m.speedMmPerMin) / 60.0);

		auto *powerSpin = new QSpinBox(&dlg);

		powerSpin->setRange(0, 100);

		powerSpin->setValue(m.powerPercent);

		auto *textureRow = new QWidget(&dlg);

		auto *textureLayout = new QHBoxLayout(textureRow);

		textureLayout->setContentsMargins(0, 0, 0, 0);

		auto *textureEdit = new QLineEdit(textureRow);

		textureEdit->setPlaceholderText(QStringLiteral("Optional PBR base color texture"));

		textureEdit->setText(m.extras.value(QStringLiteral("pbrTexturePath")).toString());

		auto *textureBrowse = new QPushButton(QStringLiteral("Browse"), textureRow);

		auto *textureClear = new QPushButton(QStringLiteral("Clear"), textureRow);

		textureLayout->addWidget(textureEdit, 1);

		textureLayout->addWidget(textureBrowse);

		textureLayout->addWidget(textureClear);

		form->addRow("Name", nameEdit);

		form->addRow("Machine", machineCombo);

		form->addRow("Lens", lensEdit);

		form->addRow("Category", categoryCombo);

		form->addRow("Thickness (mm)", thicknessSpin);

		form->addRow("Speed (mm/s)", speedSpin);

		form->addRow("Power (%)", powerSpin);

		form->addRow("Texture (PBR)", textureRow);

		QObject::connect(textureBrowse, &QAbstractButton::clicked, &dlg, [textureEdit, parent]() {

			const QString path = QFileDialog::getOpenFileName(parent,

				QStringLiteral("Select texture image"),

				QString(),

				QStringLiteral("Images (*.png *.jpg *.jpeg *.bmp *.tif *.tiff *.webp);;All Files (*.*)"));

			if (path.isEmpty()) return;

			textureEdit->setText(path);

		});

		QObject::connect(textureClear, &QAbstractButton::clicked, &dlg, [textureEdit]() {

			textureEdit->clear();

		});

		auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);

		form->addRow(buttons);

		QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);

		QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

		if (dlg.exec() != QDialog::Accepted) {

			return false;

		}

		m.name = nameEdit->text().trimmed();

		{

			const QString requiredMachine = machineCombo->currentData().toString().trimmed();

			if (requiredMachine.isEmpty()) {

				m.extras.remove(QStringLiteral("machineName"));

			} else {

				m.extras.insert(QStringLiteral("machineName"), requiredMachine);

			}

			const QString lens = lensEdit->text().trimmed();

			if (lens.isEmpty()) {

				m.extras.remove(QStringLiteral("lens"));

			} else {

				m.extras.insert(QStringLiteral("lens"), lens);

			}

				const QString category = categoryCombo->currentText().trimmed();

				if (category.isEmpty()) {

					m.extras.remove(QStringLiteral("category"));

				} else {

					m.extras.insert(QStringLiteral("category"), category);

				}

		}

		m.thicknessMm = thicknessSpin->value();

		m.speedMmPerMin = std::max(0.01, speedSpin->value()) * 60.0;

		m.powerPercent = powerSpin->value();

		{

			const QString texPath = textureEdit->text().trimmed();

			if (texPath.isEmpty()) {

				m.extras.remove(QStringLiteral("pbrTexturePath"));

			} else if (isMaterialLibraryPath(texPath)) {

				m.extras.insert(QStringLiteral("pbrTexturePath"), texPath);

			} else {

				const QString copied = importTextureToLibrary(texPath, m.name);

				if (copied.isEmpty()) {

					QMessageBox::warning(parent, QStringLiteral("Material"), QStringLiteral("Failed to import texture into the material library."));

					return false;

				}

				m.extras.insert(QStringLiteral("pbrTexturePath"), copied);

			}

		}

		return !m.name.isEmpty();

	}

	QStringList MainWindow::defaultMaterialCategories() {

		return {

			QStringLiteral("Wood"),

			QStringLiteral("Plywood"),

			QStringLiteral("MDF"),

			QStringLiteral("Acrylic"),

			QStringLiteral("Leather"),

			QStringLiteral("Cardboard"),

			QStringLiteral("Paper"),

			QStringLiteral("Glass"),

			QStringLiteral("Metal"),

			QStringLiteral("Fabric"),

			QStringLiteral("Rubber"),

			QStringLiteral("Stone"),

			QStringLiteral("Other")

		};

	}

QString MainWindow::addImportedMaterialFromImage(const QString &name,  const QImage &img,  bool setActive) {

	if (img.isNull()) return QString();

	const QString finalName = makeUniqueMaterialName(name);

	const QString filePath = saveTextureToLibrary(finalName, img);

	if (filePath.isEmpty()) return QString();



	ProfilesManager::MaterialProfile base;

	const QString activeName = ProfilesManager::instance().activeMaterialName();

	if (!activeName.isEmpty()) {

		base = ProfilesManager::instance().materialByName(activeName);

	}

	ProfilesManager::MaterialProfile m = base;

	m.name = finalName;

	m.extras.insert(QStringLiteral("pbrTexturePath"), filePath);

	m.extras.insert(QStringLiteral("source"), QStringLiteral("pbr_import"));

	if (m.thicknessMm <= 0.0) m.thicknessMm = 3.0;

	if (m.speedMmPerMin <= 0.0) m.speedMmPerMin = 800.0;

	m.powerPercent = std::clamp(m.powerPercent, 0, 100);

	if (!ProfilesManager::instance().addMaterial(m)) {

		return QString();

	}

	if (setActive) {

		ProfilesManager::instance().setActiveMaterial(m.name);

		if (main3dMaterialTypeCombo_) {

			const QString key = QStringLiteral("lib:") + m.name;

			const int idx = main3dMaterialTypeCombo_->findData(key);

			if (idx >= 0) main3dMaterialTypeCombo_->setCurrentIndex(idx);

		}

	}

	return m.name;

}

int MainWindow::autoAssignLayerOpsFromShapes(laserapp::SvgDocument &doc,  QStringList *outNotes,  QStringList *outWarnings) const {

	if (outNotes) outNotes->clear();

	if (outWarnings) outWarnings->clear();

	if (doc.layers.isEmpty() || doc.shapes.isEmpty()) {

		return 0;

	}



	// User-tunable heuristic thresholds.

	// NOTE: SVG stroke widths are not always in mm; keep defaults conservative.

	QSettings s;

	double scoreStrokeWidth = s.value(QStringLiteral("AutoMap/scoreStrokeWidthMm"), 0.35).toDouble();

	if (!std::isfinite(scoreStrokeWidth)) scoreStrokeWidth = 0.35;

	scoreStrokeWidth = std::clamp(scoreStrokeWidth, 0.01, 5.0);

	struct LayerStats {

		int enabledShapes = 0;

		bool hasImage = false;

		bool hasText = false;

		bool hasFill = false;

		bool hasStrokeOnly = false;

		bool hasAnyStroke = false;

		double minStrokeWidth = 0.0;

		double maxStrokeWidth = 0.0;

	};

	QVector<LayerStats> stats;

	stats.resize(doc.layers.size());

	for (const auto &s : doc.shapes) {

		if (!s.outputEnabled) continue;

		if (s.layerIndex < 0 || s.layerIndex >= stats.size()) continue;

		auto &st = stats[s.layerIndex];

		st.enabledShapes++;

		if (s.type == laserapp::SvgShapeType::Image) st.hasImage = true;

		if (s.type == laserapp::SvgShapeType::Text) st.hasText = true;

		if (!s.style.fillNone) st.hasFill = true;

		const bool strokePresent = (s.style.strokeStyle != Qt::NoPen) && (s.style.strokeWidth > 0.0);

		if (strokePresent) {

			st.hasAnyStroke = true;

			if (st.minStrokeWidth <= 0.0) st.minStrokeWidth = s.style.strokeWidth;

			st.minStrokeWidth = std::min(st.minStrokeWidth, s.style.strokeWidth);

			st.maxStrokeWidth = std::max(st.maxStrokeWidth, s.style.strokeWidth);

		}

		if (strokePresent && s.style.fillNone) st.hasStrokeOnly = true;

	}



	int changedLayers = 0;

	for (int i = 0; i < doc.layers.size(); ++i) {

		auto &layer = doc.layers[i];

		const auto &st = stats[i];

		if (st.enabledShapes <= 0) {

			if (outWarnings) {

				outWarnings->push_back(QString("Layer %1: no output shapes; left as %2.")

									.arg(i + 1)

									.arg(opTypeToDisplayName(layer.opType)));

			}

			continue;

		}



		laserapp::LayerOperationType suggestedOp = laserapp::LayerOperationType::Cut;

		laserapp::EngraveMode suggestedMode = layer.engraveMode;

		QString reason;



		// 1) Layer name hints override when present.

		const QString nameHint = layer.name.toLower();

		const bool hintCut = nameHint.contains(QStringLiteral("cut"));

		const bool hintScore = nameHint.contains(QStringLiteral("score")) || nameHint.contains(QStringLiteral("etch"));

		const bool hintEngrave = nameHint.contains(QStringLiteral("engrave")) || nameHint.contains(QStringLiteral("raster"));

		if (hintCut) {

			suggestedOp = laserapp::LayerOperationType::Cut;

			reason = QStringLiteral("name hint");

		} else if (hintScore) {

			suggestedOp = laserapp::LayerOperationType::Engrave;

			suggestedMode = laserapp::EngraveMode::Line;

			reason = QStringLiteral("name hint");

		} else if (hintEngrave) {

			suggestedOp = laserapp::LayerOperationType::Engrave;

			suggestedMode = (st.hasFill || st.hasImage) ? laserapp::EngraveMode::Fill : laserapp::EngraveMode::Line;

			reason = QStringLiteral("name hint");

		} else {

			// 2) Content-based default.

			if (st.hasImage) {

				suggestedOp = laserapp::LayerOperationType::Engrave;

				suggestedMode = laserapp::EngraveMode::Fill;

				reason = QStringLiteral("image");

			} else if (st.hasFill) {

				suggestedOp = laserapp::LayerOperationType::Engrave;

				suggestedMode = laserapp::EngraveMode::Fill;

				reason = QStringLiteral("filled shapes");

			} else if (st.hasText) {

				suggestedOp = laserapp::LayerOperationType::Engrave;

				suggestedMode = laserapp::EngraveMode::Line;

				reason = QStringLiteral("text");

			} else if (st.hasStrokeOnly && st.hasAnyStroke) {

				// Heuristic: thin stroke-only layers are usually "score".

				// This is intentionally conservative because SVG stroke widths may be in px; warn when ambiguous.

				if (st.maxStrokeWidth > 0.0 && st.maxStrokeWidth <= scoreStrokeWidth) {

					suggestedOp = laserapp::LayerOperationType::Engrave;

					suggestedMode = laserapp::EngraveMode::Line;

					reason = QStringLiteral("thin stroke");

				} else {

					suggestedOp = laserapp::LayerOperationType::Cut;

					reason = QStringLiteral("stroke shapes");

				}

				if (outWarnings && st.maxStrokeWidth > 0.0 && st.minStrokeWidth > 0.0 && (st.maxStrokeWidth / st.minStrokeWidth) > 4.0) {

					const QString nm = layer.name.trimmed().isEmpty() ? QStringLiteral("(unnamed)") : layer.name.trimmed();

					outWarnings->push_back(QString("Layer %1 '%2': stroke widths vary a lot; mapping may be wrong.")

									.arg(i + 1)

									.arg(nm));

				}

			} else {

				suggestedOp = laserapp::LayerOperationType::Cut;

				reason = QStringLiteral("line shapes");

			}

		}



		const bool mixed = (st.hasFill && (st.hasStrokeOnly || st.hasText)) || (st.hasImage && (st.hasFill || st.hasStrokeOnly || st.hasText));

		if (mixed && outWarnings) {

			const QString nm = layer.name.trimmed().isEmpty() ? QStringLiteral("(unnamed)") : layer.name.trimmed();

			outWarnings->push_back(QString("Layer %1 '%2': mixed content; auto-picked %3.")

									.arg(i + 1)

									.arg(nm)

									.arg(suggestedOp == laserapp::LayerOperationType::Cut

											 ? QStringLiteral("Cut")

											 : (suggestedMode == laserapp::EngraveMode::Fill ? QStringLiteral("Engrave (Fill)") : QStringLiteral("Engrave (Line)"))));

		}



		if (layer.opType != suggestedOp || (suggestedOp == laserapp::LayerOperationType::Engrave && layer.engraveMode != suggestedMode)) {

			const QString beforeOp = (layer.opType == laserapp::LayerOperationType::Cut)

				? QStringLiteral("Cut")

				: (layer.engraveMode == laserapp::EngraveMode::Fill ? QStringLiteral("Engrave (Fill)") : QStringLiteral("Engrave (Line)"));

			layer.opType = suggestedOp;

			if (suggestedOp == laserapp::LayerOperationType::Engrave) {

				layer.engraveMode = suggestedMode;

			}

			const QString afterOp = (layer.opType == laserapp::LayerOperationType::Cut)

				? QStringLiteral("Cut")

				: (layer.engraveMode == laserapp::EngraveMode::Fill ? QStringLiteral("Engrave (Fill)") : QStringLiteral("Engrave (Line)"));

			changedLayers++;

			if (outNotes) {

				const QString nm = layer.name.trimmed().isEmpty() ? QStringLiteral("(unnamed)") : layer.name.trimmed();

				outNotes->push_back(QString("Layer %1 '%2': %3 → %4 (%5)")

									.arg(i + 1)

									.arg(nm)

									.arg(beforeOp)

									.arg(afterOp)

									.arg(reason));

			}

		}

	}

	return changedLayers;

}

bool MainWindow::materialSetLookup(const ProfilesManager::MaterialProfile &m,  EasySetOpKind kind,  double *outSpeedMmPerMin,  int *outPowerPercent) {

	if (outSpeedMmPerMin) *outSpeedMmPerMin = m.speedMmPerMin;

	if (outPowerPercent) *outPowerPercent = m.powerPercent;

	const QJsonObject set = m.extras.value(QString::fromUtf8(kMaterialSetExtrasKey)).toObject();

	if (set.isEmpty()) {

		return false;

	}

	const QString key = materialSetKindKey(kind);

	if (key.isEmpty()) {

		return false;

	}

	const QJsonObject entry = set.value(key).toObject();

	if (entry.isEmpty()) {

		return false;

	}

	if (outSpeedMmPerMin) {

		*outSpeedMmPerMin = entry.value(QStringLiteral("speedMmPerMin")).toDouble(m.speedMmPerMin);

	}

	if (outPowerPercent) {

		*outPowerPercent = entry.value(QStringLiteral("powerPercent")).toInt(m.powerPercent);

	}

	return true;

}

void MainWindow::easySetTryImportMaterialParaIntoLibrary(QWidget *parent, int materialId) {
	main_helpers::easySetTryImportMaterialParaIntoLibrary(parent, materialId);
}

QString MainWindow::findTextureByTokens(const QDir &dir, const QStringList &tokens) {
	const QStringList files = dir.entryList(QStringList() << "*.png" << "*.jpg" << "*.jpeg" << "*.tif" << "*.tiff" << "*.webp", QDir::Files);
	for (const QString &f : files) {
		const QString lower = f.toLower();
		bool hit = true;
		for (const QString &t : tokens) {
			if (!lower.contains(t)) { hit = false; break; }
		}
		if (hit) return dir.absoluteFilePath(f);
	}
	return QString();
}

QString MainWindow::sanitizeFileName(QString name) {
	if (name.isEmpty()) return QStringLiteral("material");
	for (int i = 0; i < name.size(); ++i) {
		const QChar c = name[i];
		if (!(c.isLetterOrNumber() || c == QLatin1Char('_') || c == QLatin1Char('-'))) {
			name[i] = QLatin1Char('_');
		}
	}
	return name;
}

QString MainWindow::makeUniqueMaterialName(const QString &baseName) {
	QString candidate = baseName.trimmed().isEmpty() ? QStringLiteral("Imported") : baseName.trimmed();
	QSet<QString> names;
	for (const auto &m : ProfilesManager::instance().materials()) {
		names.insert(m.name);
	}
	if (!names.contains(candidate)) return candidate;
	int i = 2;
	while (names.contains(QStringLiteral("%1 (%2)").arg(candidate).arg(i))) {
		++i;
	}
	return QStringLiteral("%1 (%2)").arg(candidate).arg(i);
}

QString MainWindow::saveTextureToLibrary(const QString &nameHint, const QImage &img) {
	if (img.isNull()) return QString();
	const QString fileBase = sanitizeFileName(nameHint.isEmpty() ? QUuid::createUuid().toString(QUuid::WithoutBraces) : nameHint);
	const QString filePath = QDir(materialLibraryRoot()).filePath(fileBase + QStringLiteral(".png"));
	QImage saveImg = img.convertToFormat(QImage::Format_ARGB32);
	if (!saveImg.save(filePath, "PNG")) return QString();
	return filePath;
}

QString MainWindow::importTextureToLibrary(const QString &srcPath, const QString &nameHint) {
	if (srcPath.isEmpty()) return QString();
	QImage img(srcPath);
	if (img.isNull()) return QString();
	return saveTextureToLibrary(nameHint, img);
}

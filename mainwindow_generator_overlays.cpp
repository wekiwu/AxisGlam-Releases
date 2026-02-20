#include "pch.h"
#include "mainwindow.h"
#include "generator_overlay.h"
#include "box_generator_overlay.h"
#include "kerf_test_overlay.h"
#include "puzzle_overlay.h"
#include "bearing_overlay.h"
#include "shaft_overlay.h"
#include "living_hinge_overlay.h"
#include "mounting_plate_overlay.h"
#include "material_test_overlay.h"
#include "cardboard_box_overlay.h"
#include "planetary_gears_overlay.h"
#include "qr_code_overlay.h"
#include "barcode_overlay.h"
#include "map_sign_overlay.h"
#include "ornament_overlay.h"
#include "slices_3d_overlay.h"
#include "gear_train_overlay.h"
#include "gear_animator_overlay.h"

// ---- GeneratorOverlayHost interface implementation ----

SvgView *MainWindow::canvasPreview() const {
	return preview_;
}

QRectF MainWindow::hostWorkAreaRect() const {
	return workAreaRect();
}

bool MainWindow::hasStructuredDoc() const {
	return structuredDoc_.has_value();
}

laserapp::SvgDocument MainWindow::currentDocument() const {
	return structuredDoc_.has_value() ? *structuredDoc_ : laserapp::SvgDocument{};
}

laserapp::SvgDocument MainWindow::makeGeneratorBaseDoc() const {
	return makeGeneratorBaseDocument();
}

QVector<int> MainWindow::ensureGenLayers(laserapp::SvgDocument &doc, int count,
										  const QString &baseName) {
	return ensureGeneratorLayers(doc, count, baseName);
}

void MainWindow::pushGeneratorCommand(const QString &label,
										const laserapp::SvgDocument &before,
										const laserapp::SvgDocument &after,
										const QVector<int> &selectIndices) {
	pendingReselectIndices_ = selectIndices;
	undoStack_.push(new ReplaceDocumentCommand(this, label, before, after));
}

void MainWindow::showStatusMessage(const QString &msg, int ms) {
	statusBar()->showMessage(msg, ms);
}

int MainWindow::activeLayerIndex() const {
	return activeLayerIndex_;
}

double MainWindow::mmPerDocUnit() const {
	return mmPerDocumentUnit();
}

bool MainWindow::usesInches() const {
	return documentUnits_ == DocumentUnits::Inches;
}

// ---- Generator overlay management ----

void MainWindow::showGeneratorOverlay(const QString &id) {
	// Deactivate any currently active overlay
	if (activeGeneratorOverlay_ && activeGeneratorOverlay_->isActive()) {
		activeGeneratorOverlay_->deactivate();
	}

	// Lazy-create and cache the overlay
	auto it = generatorOverlays_.find(id);
	if (it == generatorOverlays_.end()) {
		GeneratorOverlay *overlay = createGeneratorOverlay(id);
		if (!overlay) return;

		// Register with compartment manager for z-ordering
		if (compartmentManager_) {
			compartmentManager_->registerCompartment(
				QStringLiteral("gen-") + id, overlay, 70);
		}

		generatorOverlays_.insert(id, overlay);
		it = generatorOverlays_.find(id);
	}

	activeGeneratorOverlay_ = it.value();
	activeGeneratorOverlay_->activate();
}

void MainWindow::hideActiveGeneratorOverlay() {
	if (activeGeneratorOverlay_ && activeGeneratorOverlay_->isActive()) {
		activeGeneratorOverlay_->deactivate();
	}
	activeGeneratorOverlay_ = nullptr;
}

GeneratorOverlay *MainWindow::createGeneratorOverlay(const QString &id) {
	GeneratorOverlay *overlay = nullptr;

	if (id == QStringLiteral("box")) {
		overlay = new BoxGeneratorOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("kerf-test")) {
		overlay = new KerfTestOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("puzzle")) {
		overlay = new PuzzleOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("bearing")) {
		overlay = new BearingOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("shaft")) {
		overlay = new ShaftOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("living-hinge")) {
		overlay = new LivingHingeOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("mounting-plate")) {
		overlay = new MountingPlateOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("material-test")) {
		overlay = new MaterialTestOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("cardboard-box")) {
		overlay = new CardboardBoxOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("planetary-gears")) {
		overlay = new PlanetaryGearsOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("qr-code")) {
		overlay = new QrCodeOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("barcode")) {
		overlay = new BarcodeOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("map-sign")) {
		overlay = new MapSignOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("ornament")) {
		overlay = new OrnamentOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("3d-slices")) {
		overlay = new Slices3dOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("gear-train")) {
		overlay = new GearTrainOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("gear-animator")) {
		overlay = new GearAnimatorOverlay(this, canvasContainer_);
	}

	if (overlay) {
		overlay->initOverlay();
		overlay->setVisible(false);
	}
	return overlay;
}

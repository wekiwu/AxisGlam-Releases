// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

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
#include "spirograph_overlay.h"
#include "honeycomb_overlay.h"
#include "wave_lattice_overlay.h"
#include "voronoi_overlay.h"
#include "celtic_knot_overlay.h"
#include "coaster_overlay.h"
#include "ruler_scale_overlay.h"
#include "maze_overlay.h"
#include "fractal_overlay.h"
#include "mandala_overlay.h"
#include "layered_wall_art_overlay.h"
#include "mandala_silhouette_overlay.h"
#include "stencil_text_overlay.h"
#include "dovetail_joint_overlay.h"
#include "slot_tab_joint_overlay.h"
#include "phone_stand_overlay.h"
#include "divider_tray_overlay.h"
#include "hinged_lid_box_overlay.h"
#include "sliding_lid_box_overlay.h"
#include "electronics_enclosure_overlay.h"
#include "shelf_overlay.h"
#include "nameplate_overlay.h"
#include "picture_frame_overlay.h"
#include "easel_overlay.h"
#include "laptop_stand_overlay.h"
#include "clock_face_overlay.h"
#include "lamp_box_overlay.h"
#include "pegboard_overlay.h"
#include "storage_bin_overlay.h"
#include "console_panel_overlay.h"
#include "spool_overlay.h"
#include "wall_hook_overlay.h"
#include "cam_profile_overlay.h"
#include "flexure_spring_overlay.h"
#include "cross_lap_joint_overlay.h"
#include "gridfinity_overlay.h"
#include "dice_tower_overlay.h"
#include "pulley_overlay.h"
#include "squigglecam_overlay.h"
#include "soundwave_overlay.h"
#include "snowflake_overlay.h"
#include "interlocking_bauble_overlay.h"
#include "shadow_box_ornament_overlay.h"
#include "name_ornament_overlay.h"
#include "geometric_star_overlay.h"
#include "christmas_tree_3d_overlay.h"
#include "articulated_figure_overlay.h"
#include "wreath_overlay.h"
#include "nesting_ornament_overlay.h"
#include "geodesic_ornament_overlay.h"
#include "earring_overlay.h"
#include "pendant_overlay.h"
#include "ring_overlay.h"
#include "bracelet_overlay.h"
#include "brooch_overlay.h"
#include "hair_comb_overlay.h"
#include "charm_set_overlay.h"
#include "tiara_overlay.h"
#include "bolo_tie_overlay.h"
#include "collar_necklace_overlay.h"
#include "lampshade_overlay.h"
#include "tea_light_overlay.h"
#include "lantern_overlay.h"
#include "light_box_overlay.h"
#include "night_light_overlay.h"
#include "chandelier_overlay.h"
#include "candle_wrap_overlay.h"
#include "chess_set_overlay.h"
#include "tangram_overlay.h"
#include "tic_tac_toe_overlay.h"
#include "card_box_overlay.h"
#include "fidget_spinner_overlay.h"
#include "math_tiles_overlay.h"
#include "board_game_overlay.h"
#include "blueprint_editor_overlay.h"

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
	// Auto-create a new document if none is loaded
	if (!structuredDoc_.has_value()) {
		newDocumentFromTemplate();
		if (!structuredDoc_.has_value())
			return; // safety bail
	}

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
	} else if (id == QStringLiteral("spirograph")) {
		overlay = new SpirographOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("honeycomb")) {
		overlay = new HoneycombOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("wave-lattice")) {
		overlay = new WaveLatticeOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("voronoi")) {
		overlay = new VoronoiOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("celtic-knot")) {
		overlay = new CelticKnotOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("coaster")) {
		overlay = new CoasterOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("ruler-scale")) {
		overlay = new RulerScaleOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("maze")) {
		overlay = new MazeOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("fractal")) {
		overlay = new FractalOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("mandala")) {
		overlay = new MandalaOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("layered-wall-art")) {
		overlay = new LayeredWallArtOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("mandala-silhouette")) {
		overlay = new MandalaSilhouetteOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("stencil-text")) {
		overlay = new StencilTextOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("dovetail-joint")) {
		overlay = new DovetailJointOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("slot-tab-joint")) {
		overlay = new SlotTabJointOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("phone-stand")) {
		overlay = new PhoneStandOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("divider-tray")) {
		overlay = new DividerTrayOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("hinged-lid-box")) {
		overlay = new HingedLidBoxOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("sliding-lid-box")) {
		overlay = new SlidingLidBoxOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("electronics-enclosure")) {
		overlay = new ElectronicsEnclosureOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("shelf")) {
		overlay = new ShelfOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("nameplate")) {
		overlay = new NameplateOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("picture-frame")) {
		overlay = new PictureFrameOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("easel")) {
		overlay = new EaselOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("laptop-stand")) {
		overlay = new LaptopStandOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("clock-face")) {
		overlay = new ClockFaceOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("lamp-box")) {
		overlay = new LampBoxOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("pegboard")) {
		overlay = new PegboardOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("storage-bin")) {
		overlay = new StorageBinOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("console-panel")) {
		overlay = new ConsolePanelOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("spool")) {
		overlay = new SpoolOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("wall-hook")) {
		overlay = new WallHookOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("cam-profile")) {
		overlay = new CamProfileOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("flexure-spring")) {
		overlay = new FlexureSpringOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("cross-lap-joint")) {
		overlay = new CrossLapJointOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("gridfinity")) {
		overlay = new GridfinityOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("dice-tower")) {
		overlay = new DiceTowerOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("pulley")) {
		overlay = new PulleyOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("squigglecam")) {
		overlay = new SquiggleCamOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("soundwave")) {
		overlay = new SoundwaveOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("snowflake")) {
		overlay = new SnowflakeOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("interlocking-bauble")) {
		overlay = new InterlockingBaubleOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("shadow-box-ornament")) {
		overlay = new ShadowBoxOrnamentOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("name-ornament")) {
		overlay = new NameOrnamentOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("geometric-star")) {
		overlay = new GeometricStarOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("christmas-tree-3d")) {
		overlay = new ChristmasTree3dOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("articulated-figure")) {
		overlay = new ArticulatedFigureOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("wreath")) {
		overlay = new WreathOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("nesting-ornament")) {
		overlay = new NestingOrnamentOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("geodesic-ornament")) {
		overlay = new GeodesicOrnamentOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("earring")) {
		overlay = new EarringOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("pendant")) {
		overlay = new PendantOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("ring")) {
		overlay = new RingOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("bracelet")) {
		overlay = new BraceletOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("brooch")) {
		overlay = new BroochOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("hair-comb")) {
		overlay = new HairCombOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("charm-set")) {
		overlay = new CharmSetOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("tiara")) {
		overlay = new TiaraOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("bolo-tie")) {
		overlay = new BoloTieOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("collar-necklace")) {
		overlay = new CollarNecklaceOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("lampshade")) {
		overlay = new LampshadeOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("tea-light")) {
		overlay = new TeaLightOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("lantern")) {
		overlay = new LanternOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("light-box")) {
		overlay = new LightBoxOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("night-light")) {
		overlay = new NightLightOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("chandelier")) {
		overlay = new ChandelierOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("candle-wrap")) {
		overlay = new CandleWrapOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("chess-set")) {
		overlay = new ChessSetOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("tangram")) {
		overlay = new TangramOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("tic-tac-toe")) {
		overlay = new TicTacToeOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("card-box")) {
		overlay = new CardBoxOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("fidget-spinner")) {
		overlay = new FidgetSpinnerOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("math-tiles")) {
		overlay = new MathTilesOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("board-game")) {
		overlay = new BoardGameOverlay(this, canvasContainer_);
	} else if (id == QStringLiteral("blueprint")) {
		overlay = new BlueprintEditorOverlay(this, canvasContainer_);
	} else if (id.startsWith(QStringLiteral("blueprint:"))) {
		// Blueprint installed from marketplace/user directory — load from file.
		const QString path = id.mid(10);
		auto *bpOverlay = new BlueprintEditorOverlay(this, canvasContainer_);
		if (!path.isEmpty()) {
			auto loaded = blueprint::Blueprint::loadFromFile(path);
			if (loaded.has_value())
				bpOverlay->loadBlueprint(*loaded);
		}
		overlay = bpOverlay;
	}

	if (overlay) {
		overlay->initOverlay();
		overlay->setVisible(false);
	}
	return overlay;
}

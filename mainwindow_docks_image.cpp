// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

void MainWindow::updateImageRasterOverrideUi(const QVector<int> &indices) {

		const bool canEdit = structuredDoc_.has_value() && preview_ && preview_->isStructuredMode();

		bool show = false;

		int idx = -1;

		

		// Debug logging for crash investigation

		{

			QFile debugFile("ai_debug.txt");

			if (debugFile.open(QIODevice::Append | QIODevice::Text)) {

				QTextStream out(&debugFile);

				out << "updateImageRasterOverrideUi called - canEdit:" << canEdit 

					<< " indices.size():" << indices.size()

					<< " structuredDoc_.has_value():" << structuredDoc_.has_value() << "\n";

				if (structuredDoc_.has_value() && !indices.isEmpty()) {

					int testIdx = indices.first();

					out << "  testIdx:" << testIdx << " shapes.size():" << structuredDoc_->shapes.size() << "\n";

					if (testIdx >= 0 && testIdx < structuredDoc_->shapes.size()) {

						out << "  shape.type:" << int(structuredDoc_->shapes[testIdx].type) << " (Image=8)\n";

					}

				}

				debugFile.close();

			}

		}

		

		if (canEdit && indices.size() == 1 && structuredDoc_.has_value()) {

			idx = indices.first();

			if (idx >= 0 && idx < structuredDoc_->shapes.size()) {

				show = (structuredDoc_->shapes[idx].type == laserapp::SvgShapeType::Image);

			}

		}

		if (!show || idx < 0 || !structuredDoc_.has_value()) {
			if (rasterOverridesOverlay_) rasterOverridesOverlay_->setVisible(false);
			if (rasterOverridesBox_) rasterOverridesBox_->setVisible(false);

			if (rasterQuickModeCombo_) {

				rasterQuickModeCombo_->setCurrentIndex(rasterQuickModeCombo_->findData(-1));

				rasterQuickModeCombo_->setEnabled(false);

			}

			if (rasterQuickDpiSpin_) rasterQuickDpiSpin_->setEnabled(false);

			if (rasterQuickLevelsSpin_) rasterQuickLevelsSpin_->setEnabled(false);

			if (rasterQuickInvertCheck_) rasterQuickInvertCheck_->setEnabled(false);

			if (rasterQuickBidirCheck_) rasterQuickBidirCheck_->setEnabled(false);

			updateRasterSummaryStripFromUi();

			return;

		}

		const auto &s = structuredDoc_->shapes[idx];

		syncingRasterUi_ = true;

		// Checkbox removed - raster overrides are auto-enabled

		const bool en = s.rasterOverridesEnabled;

		if (rasterModeCombo_) {

			const int mi = en ? rasterModeCombo_->findData(s.rasterModeOverride)

				: rasterModeCombo_->findData(-1);

			rasterModeCombo_->setCurrentIndex(mi >= 0 ? mi : 0);

			rasterModeCombo_->setEnabled(true);

		}

		// Also sync the raster bar mode combo
		if (rasterBarModeCombo_) {
			const int bmi = en ? rasterBarModeCombo_->findData(s.rasterModeOverride)
				: rasterBarModeCombo_->findData(-1);
			rasterBarModeCombo_->setCurrentIndex(bmi >= 0 ? bmi : 0);
		}

		if (rasterDpiSpin_) {

			rasterDpiSpin_->setValue(std::max(1, s.rasterDpiOverride));

			rasterDpiSpin_->setEnabled(en);

		}

		if (rasterDpiPresetCombo_) {

			const int pi = rasterDpiPresetCombo_->findData(std::max(1, s.rasterDpiOverride));

			rasterDpiPresetCombo_->setCurrentIndex(pi);

			rasterDpiPresetCombo_->setEnabled(en);

		}

		if (rasterLevelsSpin_) {

			rasterLevelsSpin_->setValue(std::clamp(s.rasterPowerLevelsOverride, 2, 256));

			rasterLevelsSpin_->setEnabled(en);

		}

		if (rasterMinPowerSpin_) {

			rasterMinPowerSpin_->setValue(std::max(0, s.rasterMinPowerSOverride));

			rasterMinPowerSpin_->setEnabled(en);

		}

		if (rasterInvertCheck_) {

			rasterInvertCheck_->setChecked(s.rasterInvertOverride);

			rasterInvertCheck_->setEnabled(en);

		}

		if (rasterThresholdEnabledCheck_) {

			rasterThresholdEnabledCheck_->setChecked(s.rasterThresholdEnabled);

			rasterThresholdEnabledCheck_->setEnabled(en);

		}

		if (rasterThresholdAutoCheck_) {

			rasterThresholdAutoCheck_->setChecked(s.rasterThresholdAuto);

			rasterThresholdAutoCheck_->setEnabled(en && s.rasterThresholdEnabled);

		}

		if (rasterThresholdSlider_) {

			syncingRasterUi_ = true;

			rasterThresholdSlider_->setValue(std::clamp(s.rasterThresholdValue, 0, 255));

			rasterThresholdSlider_->setEnabled(en && s.rasterThresholdEnabled && !s.rasterThresholdAuto);

			syncingRasterUi_ = false;

		}

		if (rasterThresholdSpin_) {

			syncingRasterUi_ = true;

			rasterThresholdSpin_->setValue(std::clamp(s.rasterThresholdValue, 0, 255));

			rasterThresholdSpin_->setEnabled(en && s.rasterThresholdEnabled && !s.rasterThresholdAuto);

			syncingRasterUi_ = false;

		}

		if (rasterToneEnabledCheck_) {

			rasterToneEnabledCheck_->setChecked(s.rasterToneEnabled);

			rasterToneEnabledCheck_->setEnabled(en);

		}

		if (rasterToneBlackSpin_) {

			rasterToneBlackSpin_->setValue(std::clamp(s.rasterToneBlack, 0, 255));

			rasterToneBlackSpin_->setEnabled(en && s.rasterToneEnabled);

		}

		if (rasterToneWhiteSpin_) {

			rasterToneWhiteSpin_->setValue(std::clamp(s.rasterToneWhite, 0, 255));

			rasterToneWhiteSpin_->setEnabled(en && s.rasterToneEnabled);

		}

		if (rasterToneGammaSpin_) {

			rasterToneGammaSpin_->setValue(std::clamp(double(s.rasterToneGamma100) / 100.0, 0.10, 5.00));

			rasterToneGammaSpin_->setEnabled(en && s.rasterToneEnabled);

		}

		if (rasterAutoLevelCheck_) {

			rasterAutoLevelCheck_->setChecked(s.rasterAutoLevelOverride);

			rasterAutoLevelCheck_->setEnabled(en);

		}

		if (rasterContrastSpin_) {

			rasterContrastSpin_->setValue(std::clamp(s.rasterContrastOverride, -100, 100));

			rasterContrastSpin_->setEnabled(en);

		}

		if (rasterContrastSlider_) {

			rasterContrastSlider_->setValue(std::clamp(s.rasterContrastOverride, -100, 100));

			rasterContrastSlider_->setEnabled(en);

		}

		if (rasterBrightnessSpin_) {

			rasterBrightnessSpin_->setValue(std::clamp(s.rasterBrightnessOverride, -100, 100));

			rasterBrightnessSpin_->setEnabled(en);

		}

		if (rasterBrightnessSlider_) {

			rasterBrightnessSlider_->setValue(std::clamp(s.rasterBrightnessOverride, -100, 100));

			rasterBrightnessSlider_->setEnabled(en);

		}

		if (rasterSharpenSpin_) {

			rasterSharpenSpin_->setValue(std::clamp(s.rasterSharpenOverride, 0, 100));

			rasterSharpenSpin_->setEnabled(en);

		}

		if (rasterSharpenSlider_) {

			rasterSharpenSlider_->setValue(std::clamp(s.rasterSharpenOverride, 0, 100));

			rasterSharpenSlider_->setEnabled(en);

		}

		if (rasterDespeckleSpin_) {

			rasterDespeckleSpin_->setValue(std::clamp(s.rasterDespeckleOverride, 0, 8));

			rasterDespeckleSpin_->setEnabled(en);

		}

		if (rasterBidirCheck_) {

			rasterBidirCheck_->setChecked(s.rasterBidirectionalOverride);

			rasterBidirCheck_->setEnabled(en);

		}

		if (rasterScanStrategyCombo_) {
			const int si = rasterScanStrategyCombo_->findData(s.rasterScanStrategyOverride);
			rasterScanStrategyCombo_->setCurrentIndex(si >= 0 ? si : 1);
			rasterScanStrategyCombo_->setEnabled(en);
		}
		if (rasterSkipBlankGapSpin_) {
			rasterSkipBlankGapSpin_->setValue(s.rasterSkipBlankGapMmOverride);
			rasterSkipBlankGapSpin_->setEnabled(en);
			rasterSkipBlankGapSpin_->setVisible(s.rasterScanStrategyOverride != 0);
		}

		if (rasterQuickModeCombo_) {

			const int mi = en ? rasterQuickModeCombo_->findData(s.rasterModeOverride)

				: rasterQuickModeCombo_->findData(-1);

			rasterQuickModeCombo_->setCurrentIndex(mi >= 0 ? mi : 0);

			rasterQuickModeCombo_->setEnabled(true);

			updateRasterQuickModePanel(en ? s.rasterModeOverride : -1);

		}

		if (rasterQuickDpiSpin_) {

			rasterQuickDpiSpin_->setValue(std::max(1, s.rasterDpiOverride));

			rasterQuickDpiSpin_->setEnabled(en);

		}

		if (rasterQuickLevelsSpin_) {

			rasterQuickLevelsSpin_->setValue(std::clamp(s.rasterPowerLevelsOverride, 2, 256));

			rasterQuickLevelsSpin_->setEnabled(en);

		}

		if (rasterQuickInvertCheck_) {

			rasterQuickInvertCheck_->setChecked(s.rasterInvertOverride);

			rasterQuickInvertCheck_->setEnabled(en);

		}

		if (rasterQuickBidirCheck_) {

			rasterQuickBidirCheck_->setChecked(s.rasterBidirectionalOverride);

			rasterQuickBidirCheck_->setEnabled(en);

		}

		if (rasterQuickScanStrategyCombo_) {
			const int si = rasterQuickScanStrategyCombo_->findData(s.rasterScanStrategyOverride);
			rasterQuickScanStrategyCombo_->setCurrentIndex(si >= 0 ? si : 1);
			rasterQuickScanStrategyCombo_->setEnabled(en);
		}
		if (rasterQuickSkipBlankGapSpin_) {
			rasterQuickSkipBlankGapSpin_->setValue(s.rasterSkipBlankGapMmOverride);
			rasterQuickSkipBlankGapSpin_->setEnabled(en);
			rasterQuickSkipBlankGapSpin_->setVisible(s.rasterScanStrategyOverride != 0);
		}

		if (rasterQuickThresholdAutoCheck_) {

			rasterQuickThresholdAutoCheck_->setChecked(s.rasterThresholdAuto);

			rasterQuickThresholdAutoCheck_->setEnabled(en && s.rasterThresholdEnabled);

		}

		if (rasterQuickThresholdSlider_) {

			syncingRasterUi_ = true;

			rasterQuickThresholdSlider_->setValue(std::clamp(s.rasterThresholdValue, 0, 255));

			rasterQuickThresholdSlider_->setEnabled(en && s.rasterThresholdEnabled && !s.rasterThresholdAuto);

			syncingRasterUi_ = false;

		}

		if (rasterQuickThresholdSpin_) {

			syncingRasterUi_ = true;

			rasterQuickThresholdSpin_->setValue(std::clamp(s.rasterThresholdValue, 0, 255));

			rasterQuickThresholdSpin_->setEnabled(en && s.rasterThresholdEnabled && !s.rasterThresholdAuto);

			syncingRasterUi_ = false;

		}

		if (rasterQuickMinPowerSpin_) {

			rasterQuickMinPowerSpin_->setValue(std::max(0, s.rasterMinPowerSOverride));

			rasterQuickMinPowerSpin_->setEnabled(en);

		}

		if (rasterQuickHeightMapStepsSpin_) {

			rasterQuickHeightMapStepsSpin_->setValue(std::clamp(s.rasterHeightMapStepsOverride, 2, 64));

			rasterQuickHeightMapStepsSpin_->setEnabled(en);

		}

		// Crop UI (independent of raster overrides)

		syncingCropUi_ = true;

		if (imageCropCombo_) {

			int preset = 0;

			if (s.cropEnabled) {

				preset = (s.cropPreset != 0) ? s.cropPreset : 99;

			}

			const int ci = imageCropCombo_->findData(preset);

			imageCropCombo_->setCurrentIndex(ci >= 0 ? ci : 0);

			imageCropCombo_->setEnabled(true);

		}

		if (applyCropButton_) {

			const QRectF cr = s.cropRect01.normalized();

			const bool hasCrop = s.cropEnabled && (std::abs(cr.x()) > 1e-6 || std::abs(cr.y()) > 1e-6 || std::abs(cr.width() - 1.0) > 1e-6 || std::abs(cr.height() - 1.0) > 1e-6);

			applyCropButton_->setEnabled(hasCrop);

		}

		syncingCropUi_ = false;

		syncingRasterUi_ = false;

		// Update Raster status pill

		if (rasterToolsStatusLabel_) {

			const bool en = s.rasterOverridesEnabled && s.rasterModeOverride >= 0;

			if (en && rasterModeCombo_) {

				const int ci = rasterModeCombo_->findData(s.rasterModeOverride);

				const QString modeName = ci >= 0 ? rasterModeCombo_->itemText(ci).section('(', 0, 0).trimmed() : QStringLiteral("Active");

				rasterToolsStatusLabel_->setText(QStringLiteral("Raster: %1").arg(modeName));

				setChipActive(rasterToolsStatusLabel_, true);

			} else {

				rasterToolsStatusLabel_->setText(QStringLiteral("Raster: Off"));

				setChipActive(rasterToolsStatusLabel_, false);

			}

		}



		// Hue band UI

		syncingHueUi_ = true;

		if (hueBandEnabledCheck_) {

			hueBandEnabledCheck_->setChecked(s.hueBandEnabled);

		}

		const bool hen = s.hueBandEnabled;

		auto setHue = [&](QSlider *sl, QSpinBox *sp, int v, int lo, int hi) {

			if (sl) {

				QSignalBlocker b(sl);

				sl->setRange(lo, hi);

				sl->setValue(std::clamp(v, lo, hi));

				sl->setEnabled(hen);

			}

			if (sp) {

				QSignalBlocker b2(sp);

				sp->setRange(lo, hi);

				sp->setValue(std::clamp(v, lo, hi));

				sp->setEnabled(hen);

			}

		};

		setHue(hueStartSlider_, hueStartSpin_, s.hueStartDeg, 0, 359);

		setHue(hueEndSlider_, hueEndSpin_, s.hueEndDeg, 0, 359);

		setHue(hueOverlapSlider_, hueOverlapSpin_, s.hueOverlapDeg, 0, 180);

		setHue(hueNeutralAlphaSlider_, hueNeutralAlphaSpin_, s.hueNeutralAlpha, 0, 255);

		if (hueSplitLayersSpin_) {

			hueSplitLayersSpin_->setEnabled(true);

		}

		if (hueSplitModeCombo_) {

			hueSplitModeCombo_->setEnabled(true);

		}

		if (hueSplitApplyButton_) {

			hueSplitApplyButton_->setEnabled(true);

		}

		syncingHueUi_ = false;

		updateRasterSummaryStripFromUi();

	}


// ===== END OF FUNCTION =====

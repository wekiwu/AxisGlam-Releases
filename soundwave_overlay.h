// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QSpinBox;
class QComboBox;
class QLabel;
class QPushButton;

/**
 * @brief Canvas overlay for the Soundwave Engraver generator.
 *
 * Loads a WAV audio file, extracts the amplitude envelope, and renders it
 * as a series of bars or a filled outline path ready for laser engraving.
 * A voice message from a loved one can be captured, engraved onto wood,
 * and preserved as a physical keepsake.
 *
 * Pure RIFF/WAV parser — no Qt Multimedia dependency. Supports 8/16/24/32-bit
 * PCM and 32/64-bit IEEE float WAV on all platforms.
 */
class SoundwaveOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit SoundwaveOverlay(GeneratorOverlayHost *host,
							  QWidget *canvasContainer,
							  QWidget *parent = nullptr);

protected:
	QString generatorTitle()  const override { return QStringLiteral("SOUNDWAVE ENGRAVER"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/Soundwave/"); }
	QColor  accentColor()     const override { return QColor(50, 200, 150); }

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s)  override;
	void saveSettings(QSettings &s)  override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	void onBrowseWav();
	bool loadWavIntoSamples(const QString &path, QString &err);
	static QVector<double> downsample(const QVector<double> &src, int n);
	static QPainterPath    buildBarPath(const QVector<double> &amps, double w, double h);
	static QPainterPath    buildLinePath(const QVector<double> &amps, double w, double h);

	QVector<double> samples_;
	QString         wavPath_;
	int             sampleRate_ = 0;

	QPushButton    *browseBtn_    = nullptr;
	QLabel         *wavInfoLabel_ = nullptr;
	QDoubleSpinBox *widthSpin_    = nullptr;
	QDoubleSpinBox *heightSpin_   = nullptr;
	QSpinBox       *barCountSpin_ = nullptr;
	QComboBox      *styleCombo_   = nullptr;
};

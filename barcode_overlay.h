// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QSpinBox;
class QLineEdit;
class QComboBox;
class QCheckBox;
class QLabel;

/**
 * @brief Canvas overlay for the barcode generator.
 *
 * Supports Code 128, Code 39, EAN-13, UPC-A (linear) and
 * Data Matrix, Aztec, Micro QR (2-D matrix) symbologies.
 * Uses 120 ms debounced preview with separate fill/outline layers.
 */
class BarcodeOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit BarcodeOverlay(GeneratorOverlayHost *host,
							QWidget *canvasContainer,
							QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("BARCODE"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/Barcode/"); }
	int overlayWidth() const override { return 300; }
	QColor accentColor() const override { return QColor(60, 60, 60); }

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	QString previewId() const override { return QString(); }
	void commitToCanvas() override;

	void updateLivePreview() override;

private:
	/// Barcode type indices (keep stable for presets).
	enum BarcodeType {
		kCode128 = 0,
		kCode39 = 1,
		kEan13 = 2,
		kUpcA = 3,
		kDataMatrix = 4,
		kAztec = 5,
		kMicroQr = 6
	};

	/// Build bar paths in local coordinates. Returns false on error.
	bool buildBarsLocal(QPainterPath &barsOut, double &totalWidthMm,
						double &totalHeightMm, double &quietXmm,
						double &quietYmm, QString &humanOut) const;

	QLineEdit *textEdit_ = nullptr;
	QComboBox *typeCombo_ = nullptr;
	QDoubleSpinBox *widthSpin_ = nullptr;
	QDoubleSpinBox *heightSpin_ = nullptr;
	QCheckBox *showTextCheck_ = nullptr;
	QCheckBox *addQuietCheck_ = nullptr;
};

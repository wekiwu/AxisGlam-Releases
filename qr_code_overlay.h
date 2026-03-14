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
 * @brief Canvas overlay for the QR code generator.
 *
 * Generates a QR code from user text with configurable error correction,
 * module shape (square, circle, star, rounded), quiet zone, padding,
 * inversion, and outline. Uses 120 ms debounced preview for responsiveness.
 */
class QrCodeOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit QrCodeOverlay(GeneratorOverlayHost *host,
						   QWidget *canvasContainer,
						   QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("QR CODE"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/QRCode/"); }
	int overlayWidth() const override { return 300; }
	QColor accentColor() const override { return QColor(40, 40, 40); }

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	QVector<QColor> previewColors() const override;
	QString previewId() const override { return QString(); }
	void commitToCanvas() override;

	void updateLivePreview() override;

private:
	/// Build the QR matrix from current UI state. Returns false on error.
	bool buildMatrix(QVector<QVector<bool>> &matrix,
					 QVector<QVector<bool>> &functionMask,
					 int &version, int &mask, QString &eccUsed) const;

	/// Build a QPainterPath of QR modules for preview.
	QPainterPath buildModulePath(const QVector<QVector<bool>> &matrix,
								const QVector<QVector<bool>> &functionMask,
								double moduleMm, double x0, double y0) const;

	/// Determine whether a cell should be painted (handles invert).
	bool cell(const QVector<QVector<bool>> &matrix, int r, int c) const;

	QLineEdit *textEdit_ = nullptr;
	QDoubleSpinBox *sizeSpin_ = nullptr;
	QComboBox *errorCombo_ = nullptr;
	QComboBox *verModeCombo_ = nullptr;
	QSpinBox *fixedVerSpin_ = nullptr;
	QSpinBox *quietSpin_ = nullptr;
	QCheckBox *invertCheck_ = nullptr;
	QCheckBox *outlineCheck_ = nullptr;
	QComboBox *shapeCombo_ = nullptr;
	QDoubleSpinBox *padSpin_ = nullptr;
	QCheckBox *stylizeDataOnlyCheck_ = nullptr;
	QDoubleSpinBox *roundSpin_ = nullptr;
	QLabel *qrInfoLabel_ = nullptr;
};

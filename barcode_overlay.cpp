// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "barcode_overlay.h"
#include "mainwindow.h"

#ifdef LASERAPP_USE_ZINT
#include "zint_bridge.h"
#include <zint.h>
#endif

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>

#include <cmath>

// ─── Constructor ───────────────────────────────────────────────────────────

BarcodeOverlay::BarcodeOverlay(GeneratorOverlayHost *host,
							   QWidget *canvasContainer,
							   QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {
	setPreviewDebounceMs(120);
}

// ─── Form ──────────────────────────────────────────────────────────────────

void BarcodeOverlay::buildForm(QFormLayout *form) {
	auto *note = new QLabel(QStringLiteral(
		"Generate a barcode from text with configurable\n"
		"symbology, size and quiet zones."), this);
	note->setWordWrap(true);
	note->setStyleSheet(QStringLiteral("color: rgba(255,255,255,0.6); font-size: 10px;"));
	form->addRow(note);

	// ── Content ──
	textEdit_ = new QLineEdit(this);
	textEdit_->setPlaceholderText(QStringLiteral("Enter numbers or text for barcode"));
	form->addRow(QStringLiteral("Text:"), textEdit_);

	// ── Type ──
	typeCombo_ = new QComboBox(this);
	typeCombo_->addItem(QStringLiteral("Code 128 (alphanumeric)"));
	typeCombo_->addItem(QStringLiteral("Code 39 (alphanumeric)"));
	typeCombo_->addItem(QStringLiteral("EAN-13 (13 digits)"));
	typeCombo_->addItem(QStringLiteral("UPC-A (12 digits)"));
	typeCombo_->addItem(QStringLiteral("Data Matrix (ECC200)"));
	typeCombo_->addItem(QStringLiteral("Aztec"));
	typeCombo_->addItem(QStringLiteral("Micro QR"));
	form->addRow(QStringLiteral("Type:"), typeCombo_);

	// ── Size ──
	widthSpin_ = new QDoubleSpinBox(this);
	widthSpin_->setRange(10.0, 500.0);
	widthSpin_->setDecimals(1);
	widthSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Width:"), widthSpin_);

	heightSpin_ = new QDoubleSpinBox(this);
	heightSpin_->setRange(5.0, 200.0);
	heightSpin_->setDecimals(1);
	heightSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Height:"), heightSpin_);

	// ── Options ──
	showTextCheck_ = new QCheckBox(QStringLiteral("Show human-readable text"), this);
	form->addRow(showTextCheck_);

	addQuietCheck_ = new QCheckBox(QStringLiteral("Add quiet zones"), this);
	form->addRow(addQuietCheck_);

	// ── Connections ──
	auto sched = [this] { schedulePreviewUpdate(); };
	connect(textEdit_, &QLineEdit::textChanged, this, sched);
	connect(typeCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this, sched);
	connect(widthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, sched);
	connect(heightSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, sched);
	connect(addQuietCheck_, &QCheckBox::toggled, this, sched);
}

// ─── Settings ──────────────────────────────────────────────────────────────

void BarcodeOverlay::loadSettings(QSettings &s) {
	textEdit_->setText(s.value(QStringLiteral("text"), QStringLiteral("12345")).toString());
	typeCombo_->setCurrentIndex(s.value(QStringLiteral("type"), 0).toInt());
	widthSpin_->setValue(s.value(QStringLiteral("widthMm"), 50.0).toDouble());
	heightSpin_->setValue(s.value(QStringLiteral("heightMm"), 25.0).toDouble());
	showTextCheck_->setChecked(s.value(QStringLiteral("showText"), true).toBool());
	addQuietCheck_->setChecked(s.value(QStringLiteral("addQuiet"), true).toBool());
}

void BarcodeOverlay::saveSettings(QSettings &s) {
	s.setValue(QStringLiteral("text"), textEdit_->text());
	s.setValue(QStringLiteral("type"), typeCombo_->currentIndex());
	s.setValue(QStringLiteral("widthMm"), widthSpin_->value());
	s.setValue(QStringLiteral("heightMm"), heightSpin_->value());
	s.setValue(QStringLiteral("showText"), showTextCheck_->isChecked());
	s.setValue(QStringLiteral("addQuiet"), addQuietCheck_->isChecked());
}

// ─── Build bars in local coordinates ───────────────────────────────────────

bool BarcodeOverlay::buildBarsLocal(QPainterPath &barsOut, double &totalWidthMm,
									double &totalHeightMm, double &quietXmm,
									double &quietYmm, QString &humanOut) const {
	auto *mw = static_cast<MainWindow*>(host());
	const bool addQuiet = addQuietCheck_->isChecked();
	const int quietModules = addQuiet ? 10 : 0;
	const double reqWidthMm = widthSpin_->value();
	const double reqHeightMm = heightSpin_->value();
	const int type = typeCombo_->currentIndex();

	double unitXmm = 0.0;
	double unitYmm = 0.0;
	quietXmm = 0.0;
	quietYmm = 0.0;
	totalWidthMm = 0.0;
	totalHeightMm = 0.0;

	QPainterPath bars;

	if (type == kCode39 || type == kEan13 || type == kUpcA) {
		QString bits, human, err;
		if (!mw->encodeBarcodeBits(type, textEdit_->text(), bits, human, err) || bits.isEmpty())
			return false;
		humanOut = human;

		unitXmm = reqWidthMm / std::max(1, static_cast<int>(bits.size()));
		unitYmm = 1.0;
		quietXmm = quietModules * unitXmm;
		quietYmm = 0.0;
		totalWidthMm = reqWidthMm + 2.0 * quietXmm;
		totalHeightMm = reqHeightMm;

		int i = 0;
		while (i < bits.size()) {
			if (bits[i] != '1') { i++; continue; }
			int j = i;
			while (j < bits.size() && bits[j] == '1') j++;
			const int run = j - i;
			bars.addRect(QRectF(quietXmm + i * unitXmm, 0.0, run * unitXmm, reqHeightMm));
			i = j;
		}
	} else {
#ifdef LASERAPP_USE_ZINT
		int symbology = 0;
		bool isMatrix = false;
		switch (type) {
			case kCode128: symbology = BARCODE_CODE128; isMatrix = false; break;
			case kDataMatrix: symbology = BARCODE_DATAMATRIX; isMatrix = true; break;
			case kAztec: symbology = BARCODE_AZTEC; isMatrix = true; break;
			case kMicroQr: symbology = BARCODE_MICROQR; isMatrix = true; break;
			default: return false;
		}

		ZintVectorResult zv;
		QString err;
		if (!zintEncodeToVectorRects(symbology, textEdit_->text(), false, zv, err))
			return false;
		if (zv.rects.isEmpty() || zv.logicalSize.width() <= 0.0 || zv.logicalSize.height() <= 0.0)
			return false;

		humanOut = textEdit_->text().trimmed();

		if (isMatrix) {
			const double target = qMin(reqWidthMm, reqHeightMm);
			const double unit = target / qMax(zv.logicalSize.width(), zv.logicalSize.height());
			unitXmm = unit;
			unitYmm = unit;
			quietXmm = quietModules * unitXmm;
			quietYmm = quietModules * unitYmm;
			totalWidthMm = (zv.logicalSize.width() * unitXmm) + 2.0 * quietXmm;
			totalHeightMm = (zv.logicalSize.height() * unitYmm) + 2.0 * quietYmm;
		} else {
			unitXmm = reqWidthMm / zv.logicalSize.width();
			unitYmm = reqHeightMm / zv.logicalSize.height();
			quietXmm = quietModules * unitXmm;
			quietYmm = 0.0;
			totalWidthMm = reqWidthMm + 2.0 * quietXmm;
			totalHeightMm = reqHeightMm;
		}

		for (const QRectF &r : zv.rects) {
			bars.addRect(QRectF(
				quietXmm + r.x() * unitXmm,
				quietYmm + r.y() * unitYmm,
				r.width() * unitXmm,
				r.height() * unitYmm));
		}
#else
		return false;
#endif
	}

	if (bars.isEmpty() || totalWidthMm <= 0.0 || totalHeightMm <= 0.0)
		return false;

	barsOut = bars;
	return true;
}

// ─── Preview ───────────────────────────────────────────────────────────────

QVector<QPainterPath> BarcodeOverlay::generatePreviewPaths() {
	// Not used — updateLivePreview handles two preview IDs.
	return {};
}

void BarcodeOverlay::updateLivePreview() {
	auto *preview = host()->canvasPreview();
	if (!preview) return;

	QPainterPath barsLocal;
	double totalWidthMm = 0.0, totalHeightMm = 0.0;
	double quietXmm = 0.0, quietYmm = 0.0;
	QString human;

	if (!buildBarsLocal(barsLocal, totalWidthMm, totalHeightMm, quietXmm, quietYmm, human)) {
		preview->clearExternalPreview(this, QStringLiteral("barcode_bars"));
		preview->clearExternalPreview(this, QStringLiteral("barcode_outline"));
		return;
	}

	const QRectF wa = host()->hostWorkAreaRect();
	double x0 = wa.left() + (wa.width() - totalWidthMm) * 0.5;
	double y0 = wa.top() + (wa.height() - totalHeightMm) * 0.5;
	if (x0 < wa.left()) x0 = wa.left();
	if (y0 < wa.top()) y0 = wa.top();

	QPainterPath bars = barsLocal;
	bars.translate(x0, y0);
	preview->setExternalPreview(this, QStringLiteral("barcode_bars"),
								QVector<QPainterPath>{bars},
								QVector<QColor>{QColor(0, 200, 220)}, true);

	QPainterPath outline;
	outline.addRect(QRectF(x0, y0, totalWidthMm, totalHeightMm));
	preview->setExternalPreview(this, QStringLiteral("barcode_outline"),
								QVector<QPainterPath>{outline},
								QVector<QColor>{QColor(180, 180, 180)}, false);
}

// ─── Commit ────────────────────────────────────────────────────────────────

void BarcodeOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;
	auto *mw = static_cast<MainWindow*>(h);

	const int type = typeCombo_->currentIndex();
	QString bits, human, err;
#ifdef LASERAPP_USE_ZINT
	ZintVectorResult zv;
#endif
	bool useZint = false;
	bool isMatrix = false;
	int symbology = 0;

#ifdef LASERAPP_USE_ZINT
	if (type == kCode128) {
		useZint = true; isMatrix = false; symbology = BARCODE_CODE128;
	} else if (type == kDataMatrix) {
		useZint = true; isMatrix = true; symbology = BARCODE_DATAMATRIX;
	} else if (type == kAztec) {
		useZint = true; isMatrix = true; symbology = BARCODE_AZTEC;
	} else if (type == kMicroQr) {
		useZint = true; isMatrix = true; symbology = BARCODE_MICROQR;
	}
#endif

	if (useZint) {
#ifdef LASERAPP_USE_ZINT
		if (!zintEncodeToVectorRects(symbology, textEdit_->text(), false, zv, err)) {
			h->showStatusMessage(err, 3000);
			return;
		}
		human = textEdit_->text().trimmed();
#endif
	} else {
		if (!mw->encodeBarcodeBits(type, textEdit_->text(), bits, human, err)) {
			h->showStatusMessage(err, 3000);
			return;
		}
		if ((type == kEan13 || type == kUpcA) && bits.size() != 95) {
			h->showStatusMessage(QStringLiteral("Internal error: EAN/UPC bitstream length is not 95."), 3000);
			return;
		}
	}

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = before;
	const int baseLayer = (h->activeLayerIndex() >= 0 && h->activeLayerIndex() < after.layers.size())
							  ? h->activeLayerIndex() : 0;

	const QColor barsInk = mw->generatorBestInkOnWindow({
		mw->generatorAccent(0, 0.0),
		qApp ? qApp->palette().color(QPalette::Text) : palette().color(QPalette::Text),
		mw->generatorNeutral(0.92)
	});
	const int barsLayer = h->ensureTraceLayerInDoc(after, baseLayer, QStringLiteral("Barcode"), barsInk);
	after.layers[barsLayer].opType = laserapp::LayerOperationType::Engrave;
	after.layers[barsLayer].engraveMode = laserapp::EngraveMode::Line;

	int textLayer = -1;
	if (showTextCheck_->isChecked()) {
		textLayer = h->ensureTraceLayerInDoc(after, baseLayer, QStringLiteral("Barcode Text"),
											  mw->generatorNeutral(0.68));
		after.layers[textLayer].opType = laserapp::LayerOperationType::Label;
		after.layers[textLayer].engraveMode = laserapp::EngraveMode::Line;
	}

	const int quietModules = addQuietCheck_->isChecked() ? 10 : 0;
	const double reqWidthMm = widthSpin_->value();
	const double reqHeightMm = heightSpin_->value();

	double unitXmm = 0.0, unitYmm = 0.0;
	double quietXmm = 0.0, quietYmm = 0.0;
	double totalWidthMm = 0.0, totalHeightMm = 0.0;

	if (useZint) {
#ifdef LASERAPP_USE_ZINT
		if (zv.logicalSize.width() <= 0.0 || zv.logicalSize.height() <= 0.0) {
			h->showStatusMessage(QStringLiteral("Internal error: invalid symbol geometry."), 3000);
			return;
		}
		if (isMatrix) {
			const double target = qMin(reqWidthMm, reqHeightMm);
			const double unit = target / qMax(zv.logicalSize.width(), zv.logicalSize.height());
			unitXmm = unit; unitYmm = unit;
			quietXmm = quietModules * unitXmm;
			quietYmm = quietModules * unitYmm;
			totalWidthMm = (zv.logicalSize.width() * unitXmm) + 2.0 * quietXmm;
			totalHeightMm = (zv.logicalSize.height() * unitYmm) + 2.0 * quietYmm;
		} else {
			unitXmm = reqWidthMm / zv.logicalSize.width();
			unitYmm = reqHeightMm / zv.logicalSize.height();
			quietXmm = quietModules * unitXmm;
			quietYmm = 0.0;
			totalWidthMm = reqWidthMm + 2.0 * quietXmm;
			totalHeightMm = reqHeightMm;
		}
#endif
	} else {
		unitXmm = reqWidthMm / std::max(1, static_cast<int>(bits.size()));
		unitYmm = 1.0;
		quietXmm = quietModules * unitXmm;
		quietYmm = 0.0;
		totalWidthMm = reqWidthMm + 2.0 * quietXmm;
		totalHeightMm = reqHeightMm;
	}

	const double textMarginMm = showTextCheck_->isChecked() ? 3.0 : 0.0;
	const double textHeightMm = showTextCheck_->isChecked() ? 6.0 : 0.0;
	const double totalHeightWithTextMm = totalHeightMm + textMarginMm + textHeightMm;

	const QRectF wa = h->hostWorkAreaRect();
	double x0 = wa.left() + (wa.width() - totalWidthMm) * 0.5;
	double y0 = wa.top() + (wa.height() - totalHeightWithTextMm) * 0.5;
	if (x0 < wa.left()) x0 = wa.left();
	if (y0 < wa.top()) y0 = wa.top();

	QVector<int> newIndices;
	int addedBars = 0;

	if (useZint) {
#ifdef LASERAPP_USE_ZINT
		for (const QRectF &r : zv.rects) {
			laserapp::SvgShape s;
			s.type = laserapp::SvgShapeType::Rect;
			s.layerIndex = barsLayer;
			s.rect = QRectF(x0 + quietXmm + r.x() * unitXmm,
							y0 + quietYmm + r.y() * unitYmm,
							r.width() * unitXmm,
							r.height() * unitYmm);
			s.style.stroke = after.layers[barsLayer].color;
			s.style.strokeWidth = 0.0;
			s.style.fillNone = false;
			s.style.fill = after.layers[barsLayer].color;
			newIndices.push_back(after.shapes.size());
			after.shapes.push_back(s);
			addedBars++;
		}
#endif
	} else {
		int i = 0;
		while (i < bits.size()) {
			if (bits[i] != '1') { i++; continue; }
			int j = i;
			while (j < bits.size() && bits[j] == '1') j++;
			const int run = j - i;

			laserapp::SvgShape s;
			s.type = laserapp::SvgShapeType::Rect;
			s.layerIndex = barsLayer;
			s.rect = QRectF(x0 + quietXmm + i * unitXmm, y0, run * unitXmm, reqHeightMm);
			s.style.stroke = after.layers[barsLayer].color;
			s.style.strokeWidth = 0.0;
			s.style.fillNone = false;
			s.style.fill = after.layers[barsLayer].color;
			newIndices.push_back(after.shapes.size());
			after.shapes.push_back(s);
			addedBars++;
			i = j;
		}
	}

	if (showTextCheck_->isChecked() && textLayer >= 0) {
		laserapp::SvgShape t;
		t.type = laserapp::SvgShapeType::Text;
		t.layerIndex = textLayer;
		t.p1 = QPointF(x0, y0 + totalHeightMm + textMarginMm + textHeightMm);
		t.text = human;
		t.fontSize = textHeightMm;
		t.style.stroke = after.layers[textLayer].color;
		t.style.fillNone = true;
		after.shapes.push_back(t);
	}

	if (addedBars == 0) {
		h->showStatusMessage(QStringLiteral("Barcode produced no bars."), 3000);
		return;
	}

	h->pushGeneratorCommand(QStringLiteral("Generate Barcode"), before, after, newIndices);
	h->showStatusMessage(QString("Generated %1 (%2)").arg(typeCombo_->currentText()).arg(human), 5000);
}

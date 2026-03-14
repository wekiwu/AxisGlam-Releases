// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "qr_code_overlay.h"
#include "mainwindow.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QSpinBox>

#include <cmath>

// ─── Constructor ───────────────────────────────────────────────────────────

QrCodeOverlay::QrCodeOverlay(GeneratorOverlayHost *host,
							 QWidget *canvasContainer,
							 QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {
	setPreviewDebounceMs(120);
}

// ─── Form ──────────────────────────────────────────────────────────────────

void QrCodeOverlay::buildForm(QFormLayout *form) {
	auto *note = new QLabel(QStringLiteral(
		"Generate a QR code with configurable style,\n"
		"error correction, and module shape."), this);
	note->setWordWrap(true);
	note->setStyleSheet(QStringLiteral("color: rgba(255,255,255,0.6); font-size: 10px;"));
	form->addRow(note);

	// ── Content ──
	textEdit_ = new QLineEdit(this);
	textEdit_->setPlaceholderText(QStringLiteral("Enter text or URL"));
	form->addRow(QStringLiteral("Text:"), textEdit_);

	// ── Size ──
	sizeSpin_ = new QDoubleSpinBox(this);
	sizeSpin_->setRange(5.0, 500.0);
	sizeSpin_->setDecimals(1);
	sizeSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Code size:"), sizeSpin_);

	// ── Error correction ──
	errorCombo_ = new QComboBox(this);
	errorCombo_->addItem(QStringLiteral("Low (7%)"));
	errorCombo_->addItem(QStringLiteral("Medium (15%)"));
	errorCombo_->addItem(QStringLiteral("Quartile (25%)"));
	errorCombo_->addItem(QStringLiteral("High (30%)"));
	form->addRow(QStringLiteral("ECC:"), errorCombo_);

	// ── Version mode ──
	verModeCombo_ = new QComboBox(this);
	verModeCombo_->addItem(QStringLiteral("Auto version"), 0);
	verModeCombo_->addItem(QStringLiteral("Fixed version"), 1);
	form->addRow(QStringLiteral("Version:"), verModeCombo_);

	fixedVerSpin_ = new QSpinBox(this);
	fixedVerSpin_->setRange(1, 40);
	fixedVerSpin_->setEnabled(false);
	form->addRow(QStringLiteral("Fixed ver:"), fixedVerSpin_);

	// ── Quiet zone ──
	quietSpin_ = new QSpinBox(this);
	quietSpin_->setRange(0, 10);
	quietSpin_->setSuffix(QStringLiteral(" modules"));
	form->addRow(QStringLiteral("Quiet zone:"), quietSpin_);

	// ── Appearance ──
	invertCheck_ = new QCheckBox(QStringLiteral("Invert"), this);
	form->addRow(invertCheck_);

	outlineCheck_ = new QCheckBox(QStringLiteral("Show outline"), this);
	form->addRow(outlineCheck_);

	shapeCombo_ = new QComboBox(this);
	shapeCombo_->addItem(QStringLiteral("Square"), 0);
	shapeCombo_->addItem(QStringLiteral("Circle"), 1);
	shapeCombo_->addItem(QStringLiteral("Star"), 2);
	shapeCombo_->addItem(QStringLiteral("Rounded square"), 3);
	form->addRow(QStringLiteral("Module shape:"), shapeCombo_);

	padSpin_ = new QDoubleSpinBox(this);
	padSpin_->setRange(0.0, 25.0);
	padSpin_->setDecimals(1);
	padSpin_->setSuffix(QStringLiteral(" %"));
	form->addRow(QStringLiteral("Padding:"), padSpin_);

	stylizeDataOnlyCheck_ = new QCheckBox(QStringLiteral("Stylize data only"), this);
	form->addRow(stylizeDataOnlyCheck_);

	roundSpin_ = new QDoubleSpinBox(this);
	roundSpin_->setRange(0.0, 45.0);
	roundSpin_->setDecimals(1);
	roundSpin_->setSuffix(QStringLiteral(" %"));
	form->addRow(QStringLiteral("Corner radius:"), roundSpin_);

	// ── Info label ──
	qrInfoLabel_ = new QLabel(QStringLiteral("Version: -"), this);
	qrInfoLabel_->setStyleSheet(QStringLiteral("color: rgba(255,255,255,0.55); font-size: 10px;"));
	form->addRow(qrInfoLabel_);

	// ── Connections ──
	auto sched = [this] { schedulePreviewUpdate(); };
	connect(textEdit_, &QLineEdit::textChanged, this, sched);
	connect(sizeSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, sched);
	connect(errorCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this, sched);
	connect(verModeCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this, [this, sched](int idx) {
		fixedVerSpin_->setEnabled(idx == 1);
		sched();
	});
	connect(fixedVerSpin_, qOverload<int>(&QSpinBox::valueChanged), this, sched);
	connect(quietSpin_, qOverload<int>(&QSpinBox::valueChanged), this, sched);
	connect(invertCheck_, &QCheckBox::toggled, this, sched);
	connect(outlineCheck_, &QCheckBox::toggled, this, sched);
	connect(shapeCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this, [this, sched](int idx) {
		roundSpin_->setEnabled(idx == 3);
		sched();
	});
	connect(padSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, sched);
	connect(stylizeDataOnlyCheck_, &QCheckBox::toggled, this, sched);
	connect(roundSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, sched);
}

// ─── Settings ──────────────────────────────────────────────────────────────

void QrCodeOverlay::loadSettings(QSettings &s) {
	textEdit_->setText(s.value(QStringLiteral("text"), QStringLiteral("https://example.com")).toString());
	sizeSpin_->setValue(s.value(QStringLiteral("sizeMm"), 30.0).toDouble());
	errorCombo_->setCurrentIndex(s.value(QStringLiteral("errorCorrection"), 1).toInt());
	verModeCombo_->setCurrentIndex(s.value(QStringLiteral("versionMode"), 0).toInt());
	fixedVerSpin_->setValue(s.value(QStringLiteral("fixedVersion"), 5).toInt());
	fixedVerSpin_->setEnabled(verModeCombo_->currentIndex() == 1);
	quietSpin_->setValue(s.value(QStringLiteral("quietModules"), 4).toInt());
	invertCheck_->setChecked(s.value(QStringLiteral("invert"), false).toBool());
	outlineCheck_->setChecked(s.value(QStringLiteral("outline"), true).toBool());
	const int shapeIdx = s.value(QStringLiteral("moduleShape"), 0).toInt();
	for (int i = 0; i < shapeCombo_->count(); ++i) {
		if (shapeCombo_->itemData(i).toInt() == shapeIdx) {
			shapeCombo_->setCurrentIndex(i);
			break;
		}
	}
	padSpin_->setValue(s.value(QStringLiteral("modulePadPct"), 0.0).toDouble());
	stylizeDataOnlyCheck_->setChecked(s.value(QStringLiteral("stylizeDataOnly"), true).toBool());
	roundSpin_->setValue(s.value(QStringLiteral("cornerRadiusPct"), 20.0).toDouble());
	roundSpin_->setEnabled(shapeCombo_->currentData().toInt() == 3);
}

void QrCodeOverlay::saveSettings(QSettings &s) {
	s.setValue(QStringLiteral("text"), textEdit_->text());
	s.setValue(QStringLiteral("sizeMm"), sizeSpin_->value());
	s.setValue(QStringLiteral("errorCorrection"), errorCombo_->currentIndex());
	s.setValue(QStringLiteral("versionMode"), verModeCombo_->currentIndex());
	s.setValue(QStringLiteral("fixedVersion"), fixedVerSpin_->value());
	s.setValue(QStringLiteral("quietModules"), quietSpin_->value());
	s.setValue(QStringLiteral("invert"), invertCheck_->isChecked());
	s.setValue(QStringLiteral("outline"), outlineCheck_->isChecked());
	s.setValue(QStringLiteral("moduleShape"), shapeCombo_->currentData().toInt());
	s.setValue(QStringLiteral("modulePadPct"), padSpin_->value());
	s.setValue(QStringLiteral("stylizeDataOnly"), stylizeDataOnlyCheck_->isChecked());
	s.setValue(QStringLiteral("cornerRadiusPct"), roundSpin_->value());
}

// ─── QR matrix generation helper ───────────────────────────────────────────

bool QrCodeOverlay::buildMatrix(QVector<QVector<bool>> &matrix,
								QVector<QVector<bool>> &functionMask,
								int &version, int &mask, QString &eccUsed) const {
	const int verMode = verModeCombo_->currentData().toInt();
	const int minV = (verMode == 1) ? fixedVerSpin_->value() : 1;
	const int maxV = (verMode == 1) ? fixedVerSpin_->value() : 40;

	MainWindow::QrEccLevel ecc = MainWindow::QrEccLevel::M;
	switch (errorCombo_->currentIndex()) {
		case 0: ecc = MainWindow::QrEccLevel::L; break;
		case 1: ecc = MainWindow::QrEccLevel::M; break;
		case 2: ecc = MainWindow::QrEccLevel::Q; break;
		case 3: ecc = MainWindow::QrEccLevel::H; break;
		default: break;
	}

	QString err;
	if (!MainWindow::generateQrMatrix(textEdit_->text(), ecc, minV, maxV, true,
									   matrix, &functionMask, &version, &mask, &eccUsed, err)) {
		return false;
	}
	return true;
}

// ─── Cell helper (handles invert) ──────────────────────────────────────────

bool QrCodeOverlay::cell(const QVector<QVector<bool>> &matrix, int r, int c) const {
	const bool v = matrix[r][c];
	return invertCheck_->isChecked() ? !v : v;
}

// ─── Build module path for preview ─────────────────────────────────────────

QPainterPath QrCodeOverlay::buildModulePath(const QVector<QVector<bool>> &matrix,
											const QVector<QVector<bool>> &functionMask,
											double moduleMm, double x0, double y0) const {
	const int n = matrix.size();
	const int quiet = qMax(0, quietSpin_->value());
	const int moduleShape = shapeCombo_->currentData().toInt();
	const bool stylizeDataOnly = stylizeDataOnlyCheck_->isChecked();
	const double cornerRadiusPct = qBound(0.0, roundSpin_->value(), 45.0);
	const double cornerRadiusMm = (moduleShape == 3) ? (moduleMm * (cornerRadiusPct / 100.0)) : 0.0;
	const double padPct = qBound(0.0, padSpin_->value(), 25.0);
	const double padMm = moduleMm * (padPct / 100.0);

	QPainterPath acc;
	for (int r = 0; r < n; ++r) {
		for (int c = 0; c < n; ++c) {
			if (!cell(matrix, r, c)) continue;
			const bool isFunc = (r < functionMask.size() && c < functionMask[r].size())
									? functionMask[r][c] : false;
			const int shapeHere = (stylizeDataOnly && isFunc) ? 0 : moduleShape;
			const double padHere = (stylizeDataOnly && isFunc) ? 0.0 : padMm;
			const double w = qMax(0.0, moduleMm - 2.0 * padHere);
			if (w <= 1e-9) continue;

			const double x = x0 + (c + quiet) * moduleMm + padHere;
			const double y = y0 + (r + quiet) * moduleMm + padHere;
			const QRectF rr(x, y, w, w);
			const QPointF center(x + w * 0.5, y + w * 0.5);

			if (shapeHere == 1) {
				acc.addEllipse(center, w * 0.5, w * 0.5);
			} else if (shapeHere == 2) {
				QPolygonF poly;
				poly.reserve(10);
				const double outerR = w * 0.5;
				const double innerR = outerR * 0.45;
				for (int i = 0; i < 10; ++i) {
					const double ang = -M_PI_2 + (double(i) * M_PI / 5.0);
					const double rr2 = (i % 2 == 0) ? outerR : innerR;
					poly.push_back(QPointF(center.x() + rr2 * std::cos(ang),
										   center.y() + rr2 * std::sin(ang)));
				}
				acc.addPolygon(poly);
			} else if (shapeHere == 3) {
				const double rad = qBound(0.0, cornerRadiusMm, w * 0.5);
				acc.addRoundedRect(rr, rad, rad);
			} else {
				acc.addRect(rr);
			}
		}
	}
	return acc;
}

// ─── Preview ───────────────────────────────────────────────────────────────

QVector<QPainterPath> QrCodeOverlay::generatePreviewPaths() {
	// Not used directly — updateLivePreview() handles two separate preview IDs.
	return {};
}

QVector<QColor> QrCodeOverlay::previewColors() const {
	return { QColor(0, 200, 220) };
}

void QrCodeOverlay::updateLivePreview() {
	auto *preview = host()->canvasPreview();
	if (!preview) return;

	QVector<QVector<bool>> matrix;
	QVector<QVector<bool>> functionMask;
	int qrVersion = 0, qrMask = 0;
	QString eccUsed;

	if (!buildMatrix(matrix, functionMask, qrVersion, qrMask, eccUsed)) {
		preview->clearExternalPreview(this, QStringLiteral("qrcode_fill"));
		preview->clearExternalPreview(this, QStringLiteral("qrcode_outline"));
		if (qrInfoLabel_) qrInfoLabel_->setText(QStringLiteral("Version: -"));
		return;
	}

	if (qrInfoLabel_) {
		qrInfoLabel_->setText(QString("Version %1 (%2\u00d7%2), mask %3, ECC %4")
								  .arg(qrVersion).arg(matrix.size()).arg(qrMask).arg(eccUsed));
	}

	const int n = matrix.size();
	const int quiet = qMax(0, quietSpin_->value());
	const double codeSizeMm = sizeSpin_->value();
	const double moduleMm = codeSizeMm / std::max(1, n);
	const double totalSizeMm = (n + 2 * quiet) * moduleMm;

	const QRectF wa = host()->hostWorkAreaRect();
	double x0 = wa.left() + (wa.width() - totalSizeMm) * 0.5;
	double y0 = wa.top() + (wa.height() - totalSizeMm) * 0.5;
	if (x0 < wa.left()) x0 = wa.left();
	if (y0 < wa.top()) y0 = wa.top();

	QPainterPath acc = buildModulePath(matrix, functionMask, moduleMm, x0, y0);
	preview->setExternalPreview(this, QStringLiteral("qrcode_fill"),
								QVector<QPainterPath>{acc},
								QVector<QColor>{QColor(0, 200, 220)}, true);

	if (outlineCheck_->isChecked()) {
		QPainterPath outline;
		outline.addRect(QRectF(x0, y0, totalSizeMm, totalSizeMm));
		preview->setExternalPreview(this, QStringLiteral("qrcode_outline"),
									QVector<QPainterPath>{outline},
									QVector<QColor>{QColor(180, 180, 180)}, false);
	} else {
		preview->clearExternalPreview(this, QStringLiteral("qrcode_outline"));
	}
}

// ─── Commit ────────────────────────────────────────────────────────────────

void QrCodeOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;
	auto *mw = static_cast<MainWindow*>(h);

	QVector<QVector<bool>> matrix;
	QVector<QVector<bool>> functionMask;
	int qrVersion = 0, qrMask = 0;
	QString eccUsed;
	if (!buildMatrix(matrix, functionMask, qrVersion, qrMask, eccUsed))
		return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = before;

	const int baseLayer = (h->activeLayerIndex() >= 0 && h->activeLayerIndex() < after.layers.size())
							  ? h->activeLayerIndex() : 0;
	const QColor qrInk = mw->generatorBestInkOnWindow({
		mw->generatorAccent(0, 0.0),
		qApp ? qApp->palette().color(QPalette::Text) : palette().color(QPalette::Text),
		mw->generatorNeutral(0.92)
	});
	const int layerIdx = h->ensureTraceLayerInDoc(after, baseLayer, QStringLiteral("QR Code"), qrInk);
	after.layers[layerIdx].opType = laserapp::LayerOperationType::Engrave;
	after.layers[layerIdx].engraveMode = laserapp::EngraveMode::Line;

	const int n = matrix.size();
	const int quiet = qMax(0, quietSpin_->value());
	const double codeSizeMm = sizeSpin_->value();
	const double moduleMm = codeSizeMm / std::max(1, n);
	const double totalSizeMm = (n + 2 * quiet) * moduleMm;

	const QRectF wa = h->hostWorkAreaRect();
	double x0 = wa.left() + (wa.width() - totalSizeMm) * 0.5;
	double y0 = wa.top() + (wa.height() - totalSizeMm) * 0.5;
	if (x0 < wa.left()) x0 = wa.left();
	if (y0 < wa.top()) y0 = wa.top();

	const int moduleShape = shapeCombo_->currentData().toInt();
	const bool stylizeDataOnly = stylizeDataOnlyCheck_->isChecked();
	const double cornerRadiusPct = qBound(0.0, roundSpin_->value(), 45.0);
	const double cornerRadiusMm = (moduleShape == 3) ? (moduleMm * (cornerRadiusPct / 100.0)) : 0.0;
	const double padPct = qBound(0.0, padSpin_->value(), 25.0);
	const double padMm = moduleMm * (padPct / 100.0);

	QVector<int> newIndices;
	const QColor layerColor = after.layers[layerIdx].color;

	if (moduleShape == 0 && padMm <= 1e-9) {
		// Run-length encoding for squares without padding.
		for (int r = 0; r < n; ++r) {
			int c = 0;
			while (c < n) {
				while (c < n && !cell(matrix, r, c)) c++;
				if (c >= n) break;
				const int c0 = c;
				while (c < n && cell(matrix, r, c)) c++;
				const int run = c - c0;

				laserapp::SvgShape s;
				s.type = laserapp::SvgShapeType::Rect;
				s.layerIndex = layerIdx;
				s.rect = QRectF(x0 + (c0 + quiet) * moduleMm,
								y0 + (r + quiet) * moduleMm,
								run * moduleMm, moduleMm);
				s.style.stroke = layerColor;
				s.style.strokeWidth = 0.0;
				s.style.fillNone = false;
				s.style.fill = layerColor;
				newIndices.push_back(after.shapes.size());
				after.shapes.push_back(s);
			}
		}
	} else {
		// Per-module shapes.
		for (int r = 0; r < n; ++r) {
			for (int c = 0; c < n; ++c) {
				if (!cell(matrix, r, c)) continue;
				const bool isFunc = (r < functionMask.size() && c < functionMask[r].size())
										? functionMask[r][c] : false;
				const int shapeHere = (stylizeDataOnly && isFunc) ? 0 : moduleShape;
				const double padHere = (stylizeDataOnly && isFunc) ? 0.0 : padMm;
				const double w = qMax(0.0, moduleMm - 2.0 * padHere);
				if (w <= 1e-9) continue;

				const double x = x0 + (c + quiet) * moduleMm + padHere;
				const double y = y0 + (r + quiet) * moduleMm + padHere;
				const QPointF center(x + w * 0.5, y + w * 0.5);

				laserapp::SvgShape s;
				s.layerIndex = layerIdx;
				s.style.stroke = layerColor;
				s.style.strokeWidth = 0.0;
				s.style.fillNone = false;
				s.style.fill = layerColor;

				if (shapeHere == 1) {
					s.type = laserapp::SvgShapeType::Circle;
					s.p1 = center;
					s.rect = QRectF(0, 0, w * 0.5, 0.0);
				} else if (shapeHere == 2) {
					s.type = laserapp::SvgShapeType::Polygon;
					const double outerR = w * 0.5;
					const double innerR = outerR * 0.45;
					QVector<QPointF> pts;
					pts.reserve(10);
					for (int i = 0; i < 10; ++i) {
						const double ang = -M_PI_2 + (double(i) * M_PI / 5.0);
						const double rr = (i % 2 == 0) ? outerR : innerR;
						pts.push_back(QPointF(center.x() + rr * std::cos(ang),
											   center.y() + rr * std::sin(ang)));
					}
					s.points = pts;
				} else if (shapeHere == 3) {
					s.type = laserapp::SvgShapeType::Path;
					const QRectF rr(x, y, w, w);
					QPainterPath p;
					const double rad = qBound(0.0, cornerRadiusMm, w * 0.5);
					p.addRoundedRect(rr, rad, rad);
					s.path = p;
				} else {
					s.type = laserapp::SvgShapeType::Rect;
					s.rect = QRectF(x, y, w, w);
				}
				newIndices.push_back(after.shapes.size());
				after.shapes.push_back(s);
			}
		}
	}

	// Optional outline (non-output).
	if (outlineCheck_->isChecked()) {
		laserapp::SvgShape o;
		o.type = laserapp::SvgShapeType::Rect;
		o.layerIndex = layerIdx;
		o.outputEnabled = false;
		o.rect = QRectF(x0, y0, totalSizeMm, totalSizeMm);
		o.style.fillNone = true;
		o.style.stroke = mw->generatorNeutral(0.65);
		o.style.strokeWidth = 0.2;
		o.style.strokeStyle = Qt::DashLine;
		after.shapes.push_back(o);
	}

	if (newIndices.isEmpty()) {
		h->showStatusMessage(QStringLiteral("QR code produced no modules."), 3000);
		return;
	}

	h->pushGeneratorCommand(QStringLiteral("Generate QR Code"), before, after, newIndices);
	h->showStatusMessage(QString("Generated QR code (%1 modules).").arg(matrix.size()), 5000);
}

// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "mandala_silhouette_overlay.h"
#include "mainwindow.h"
#include "ai/potrace_vectorizer.h"

#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QPainter>
#include <QPen>
#include <QSettings>
#include <QSizePolicy>
#include <QApplication>
#include <QFrame>
#include <QStandardPaths>
#include <QTransform>

#include <QtConcurrent>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <random>

MandalaSilhouetteOverlay::MandalaSilhouetteOverlay(GeneratorOverlayHost *host,
                                                   QWidget *canvasContainer,
                                                   QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent)
	, cancelFlag_(QSharedPointer<std::atomic<bool>>::create(false))
{
	previewWatcher_ = new QFutureWatcher<QVector<QPainterPath>>(this);
	connect(previewWatcher_, &QFutureWatcher<QVector<QPainterPath>>::finished,
	        this, &MandalaSilhouetteOverlay::onPreviewReady);
}

MandalaSilhouetteOverlay::~MandalaSilhouetteOverlay()
{
	cancelFlag_->store(true);
	previewWatcher_->waitForFinished();
}

// ─── Form ─────────────────────────────────────────────────────────────────────

void MandalaSilhouetteOverlay::buildForm(QFormLayout *form) {
	// ── Image picker ─────────────────────────────────────────────────────
	auto *pickerRow = new QWidget(this);
	auto *hl = new QHBoxLayout(pickerRow);
	hl->setContentsMargins(0, 0, 0, 0);
	hl->setSpacing(4);

	chooseImageBtn_ = new QPushButton(QStringLiteral("Choose…"), pickerRow);
	imageNameLabel_ = new QLabel(QStringLiteral("(no image)"), pickerRow);
	imageNameLabel_->setWordWrap(false);
	imageNameLabel_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
	hl->addWidget(chooseImageBtn_);
	hl->addWidget(imageNameLabel_);
	form->addRow(QStringLiteral("Image:"), pickerRow);

	connect(chooseImageBtn_, &QPushButton::clicked, this, [this] {
		const QString startDir = imagePath_.isEmpty()
		    ? QStandardPaths::writableLocation(QStandardPaths::PicturesLocation)
		    : QFileInfo(imagePath_).absolutePath();
		const QString path = QFileDialog::getOpenFileName(
		    this, QStringLiteral("Open Image"), startDir,
		    QStringLiteral("Images (*.png *.jpg *.jpeg *.bmp *.tiff *.webp);;All Files (*)"));
		if (path.isEmpty()) return;
		QImage img(path);
		if (img.isNull()) {
			statusLabel_->setText(QStringLiteral("Failed to load image \u2014 unsupported format"));
			statusLabel_->setStyleSheet(QStringLiteral("color: rgba(255,140,60,0.9); font-size: 11px;"));
			return;
		}
		sourceImage_ = img;
		imagePath_   = path;
		imageNameLabel_->setText(QFileInfo(path).fileName());
		schedulePreviewUpdate();
	});
	{
		auto *sep = new QFrame(this);
		sep->setFrameShape(QFrame::HLine);
		form->addRow(sep);
	}
	// ── Silhouette extraction ─────────────────────────────────────────────
	thresholdSpin_ = new QSpinBox(this);
	thresholdSpin_->setRange(0, 255);
	thresholdSpin_->setToolTip(
	    QStringLiteral("Luminance threshold: pixels darker than this value form the silhouette (0–255).\n"
	                   "Use Invert if the subject is lighter than the background."));
	form->addRow(QStringLiteral("Threshold:"), thresholdSpin_);
	connect(thresholdSpin_, qOverload<int>(&QSpinBox::valueChanged),
	        this, &GeneratorOverlay::schedulePreviewUpdate);

	invertSilCheck_ = new QCheckBox(QStringLiteral("Invert silhouette (light subject on dark)"), this);
	form->addRow(invertSilCheck_);
	connect(invertSilCheck_, &QCheckBox::toggled, this, &GeneratorOverlay::schedulePreviewUpdate);

	// ── Output size ───────────────────────────────────────────────────────
	sizeSpin_ = new QDoubleSpinBox(this);
	sizeSpin_->setRange(20.0, 600.0);
	sizeSpin_->setDecimals(1);
	sizeSpin_->setSuffix(QStringLiteral(" mm"));
	sizeSpin_->setToolTip(QStringLiteral("Output size: longest edge of the silhouette bounding box"));
	form->addRow(QStringLiteral("Size:"), sizeSpin_);
	connect(sizeSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
	        this, &GeneratorOverlay::schedulePreviewUpdate);
	{
		auto *sep = new QFrame(this);
		sep->setFrameShape(QFrame::HLine);
		form->addRow(sep);
	}
	// ── Mandala parameters ───────────────────────────────────────────────
	symmetrySpin_ = new QSpinBox(this);
	symmetrySpin_->setRange(3, 24);
	symmetrySpin_->setToolTip(QStringLiteral("Rotational symmetry order (number of repeats per ring)"));
	form->addRow(QStringLiteral("Symmetry:"), symmetrySpin_);
	connect(symmetrySpin_, qOverload<int>(&QSpinBox::valueChanged),
	        this, &GeneratorOverlay::schedulePreviewUpdate);

	ringCountSpin_ = new QSpinBox(this);
	ringCountSpin_->setRange(1, 20);
	ringCountSpin_->setToolTip(QStringLiteral("Number of concentric mandala rings"));
	form->addRow(QStringLiteral("Rings:"), ringCountSpin_);
	connect(ringCountSpin_, qOverload<int>(&QSpinBox::valueChanged),
	        this, &GeneratorOverlay::schedulePreviewUpdate);

	detailSpin_ = new QSpinBox(this);
	detailSpin_->setRange(1, 5);
	detailSpin_->setToolTip(
	    QStringLiteral("Detail level: higher values add more motif repeats per sector ring (1 = sparse, 5 = dense)"));
	form->addRow(QStringLiteral("Detail:"), detailSpin_);
	connect(detailSpin_, qOverload<int>(&QSpinBox::valueChanged),
	        this, &GeneratorOverlay::schedulePreviewUpdate);

	seedSpin_ = new QSpinBox(this);
	seedSpin_->setRange(0, 99999);
	seedSpin_->setToolTip(QStringLiteral("Random seed controls which motif appears in each ring"));
	form->addRow(QStringLiteral("Seed:"), seedSpin_);
	connect(seedSpin_, qOverload<int>(&QSpinBox::valueChanged),
	        this, &GeneratorOverlay::schedulePreviewUpdate);

	// ── Stroke weight ─────────────────────────────────────────────────────
	strokeWeightSpin_ = new QDoubleSpinBox(this);
	strokeWeightSpin_->setRange(0.5, 3.0);
	strokeWeightSpin_->setDecimals(1);
	strokeWeightSpin_->setSingleStep(0.1);
	strokeWeightSpin_->setSuffix(QStringLiteral("\u00d7"));
	strokeWeightSpin_->setToolTip(
	    QStringLiteral("Line thickness multiplier for mandala strokes.\n"
	                   "1.0x = default; 0.5x = finer lines; 3.0x = thick engrave traces."));
	form->addRow(QStringLiteral("Line weight:"), strokeWeightSpin_);
	connect(strokeWeightSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
	        this, &GeneratorOverlay::schedulePreviewUpdate);

	// ── Options ─────────────────────────────────────────────────────────────
	includeOutlineCheck_ = new QCheckBox(QStringLiteral("Include silhouette outline (cut layer)"), this);
	form->addRow(includeOutlineCheck_);
	connect(includeOutlineCheck_, &QCheckBox::toggled, this, &GeneratorOverlay::schedulePreviewUpdate);

	// ── Status feedback ───────────────────────────────────────────────────
	statusLabel_ = new QLabel(QStringLiteral("Load an image to begin"), this);
	statusLabel_->setWordWrap(true);
	statusLabel_->setStyleSheet(QStringLiteral("color: rgba(255,255,255,0.45); font-size: 11px;"));
	form->addRow(statusLabel_);

	setPreviewDebounceMs(400);
}

void MandalaSilhouetteOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	thresholdSpin_->setValue(
	    std::clamp(s.value(kb + QStringLiteral("threshold"), 128).toInt(), 0, 255));
	invertSilCheck_->setChecked( s.value(kb + QStringLiteral("invertSil"),      false).toBool());
	sizeSpin_->setValue(         s.value(kb + QStringLiteral("sizeMm"),         150.0).toDouble());
	symmetrySpin_->setValue(
	    std::clamp(s.value(kb + QStringLiteral("symmetry"), 8).toInt(), 3, 24));
	ringCountSpin_->setValue(
	    std::clamp(s.value(kb + QStringLiteral("ringCount"), 6).toInt(), 1, 20));
	detailSpin_->setValue(
	    std::clamp(s.value(kb + QStringLiteral("detail"), 3).toInt(), 1, 5));
	seedSpin_->setValue(
	    std::clamp(s.value(kb + QStringLiteral("seed"), 7777).toInt(), 0, 99999));
	strokeWeightSpin_->setValue(
	    std::clamp(s.value(kb + QStringLiteral("strokeWeight"), 1.0).toDouble(), 0.5, 3.0));
	includeOutlineCheck_->setChecked(
	    s.value(kb + QStringLiteral("includeOutline"), true).toBool());

	const QString savedPath = s.value(kb + QStringLiteral("imagePath"), QString()).toString();
	if (!savedPath.isEmpty() && QFileInfo::exists(savedPath)) {
		QImage img(savedPath);
		if (!img.isNull()) {
			sourceImage_ = img;
			imagePath_   = savedPath;
			imageNameLabel_->setText(QFileInfo(savedPath).fileName());
		}
	}
}

void MandalaSilhouetteOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("threshold"),      thresholdSpin_->value());
	s.setValue(kb + QStringLiteral("invertSil"),      invertSilCheck_->isChecked());
	s.setValue(kb + QStringLiteral("sizeMm"),         sizeSpin_->value());
	s.setValue(kb + QStringLiteral("symmetry"),       symmetrySpin_->value());
	s.setValue(kb + QStringLiteral("ringCount"),      ringCountSpin_->value());
	s.setValue(kb + QStringLiteral("detail"),         detailSpin_->value());
	s.setValue(kb + QStringLiteral("seed"),           seedSpin_->value());
	s.setValue(kb + QStringLiteral("strokeWeight"),   strokeWeightSpin_->value());
	s.setValue(kb + QStringLiteral("includeOutline"), includeOutlineCheck_->isChecked());
	s.setValue(kb + QStringLiteral("imagePath"),      imagePath_);
}

// ─── Mandala path builder (static) ────────────────────────────────────────────────────

QPainterPath MandalaSilhouetteOverlay::buildMandalaPath(const Params &p,
                                                         double cx, double cy,
                                                         double radius) {
	constexpr double PI = 3.14159265358979323846;
	const int symOrder  = p.symmetry;
	const int ringCount = p.ringCount;
	const int detail    = p.detail;
	const int seed      = p.seed;

	const double sectorAngle = 2.0 * PI / symOrder;
	const double ringWidth   = radius / ringCount;

	QPainterPath mandala;

	for (int r = 0; r < ringCount; ++r) {
		const double innerR = r * ringWidth;
		const double outerR = (r + 1) * ringWidth;
		const double midR   = (innerR + outerR) * 0.5;

		// Ring outline
		mandala.addEllipse(QPointF(cx, cy), outerR, outerR);

		std::mt19937 rng(static_cast<unsigned>(seed + r));
		std::uniform_int_distribution<int> motifDist(0, 4);
		const int motif = motifDist(rng);

		QPainterPath sectorPath;

		switch (motif) {
		case 0: { // Petal — closed teardrop petal, wide middle tapering to pointed ends
			for (int d = 0; d < detail; ++d) {
				const double frac       = (detail == 1) ? 0.5 : (d + 1.0) / (detail + 1.0);
				const double petalAngle = sectorAngle * frac;
				const double pInner     = innerR + ringWidth * 0.15;
				const double pOuter     = outerR - ringWidth * 0.10;
				const double pMid       = (pInner + pOuter) * 0.5;
				const double pWidth     = ringWidth * 0.18 * (1.0 + 0.3 * d / std::max(detail, 1));
				const double cosA = std::cos(petalAngle), sinA = std::sin(petalAngle);
				const QPointF tip (cx + pOuter * cosA, cy + pOuter * sinA);
				const QPointF base(cx + pInner * cosA, cy + pInner * sinA);
				// Distinct handle pairs: wide near base, narrow near tip
				const QPointF cpBaseL(cx + pMid * cosA + pWidth       * (-sinA),
				                      cy + pMid * sinA + pWidth       * cosA);
				const QPointF cpTipL (cx + pMid * cosA + pWidth * 0.3 * (-sinA),
				                      cy + pMid * sinA + pWidth * 0.3 * cosA);
				const QPointF cpTipR (cx + pMid * cosA - pWidth * 0.3 * (-sinA),
				                      cy + pMid * sinA - pWidth * 0.3 * cosA);
				const QPointF cpBaseR(cx + pMid * cosA - pWidth       * (-sinA),
				                      cy + pMid * sinA - pWidth       * cosA);
				sectorPath.moveTo(base);
				sectorPath.cubicTo(cpBaseL, cpTipL, tip);   // left curve: base → tip
				sectorPath.cubicTo(cpTipR,  cpBaseR, base); // right curve: tip → base
			}
			break;
		}
		case 1: { // Teardrop — closed raindrop shape, pointed at inner radius, rounded at outer
			for (int d = 0; d < detail; ++d) {
				const double frac  = (detail == 1) ? 0.5 : (d + 1.0) / (detail + 1.0);
				const double angle = sectorAngle * frac;
				const double cosA = std::cos(angle), sinA = std::sin(angle);
				const double pointR = innerR + ringWidth * 0.10;
				const double bulgeR = outerR - ringWidth * 0.05;
				const double bWidth = ringWidth * 0.22;
				const QPointF pointed  (cx + pointR * cosA, cy + pointR * sinA);
				const QPointF roundCtr (cx + bulgeR * cosA, cy + bulgeR * sinA);
				// Four distinct handles give proper teardrop curvature:
				// h1 departs pointed slightly left; h2 arrives roundCtr fully left
				const QPointF h1(cx + (pointR + ringWidth * 0.2) * cosA + bWidth * 0.35 * (-sinA),
				                 cy + (pointR + ringWidth * 0.2) * sinA + bWidth * 0.35 * cosA);
				const QPointF h2(cx + bulgeR * cosA + bWidth * (-sinA),
				                 cy + bulgeR * sinA + bWidth * cosA);
				// h3 departs roundCtr fully right; h4 arrives pointed slightly right
				const QPointF h3(cx + bulgeR * cosA - bWidth * (-sinA),
				                 cy + bulgeR * sinA - bWidth * cosA);
				const QPointF h4(cx + (pointR + ringWidth * 0.2) * cosA - bWidth * 0.35 * (-sinA),
				                 cy + (pointR + ringWidth * 0.2) * sinA - bWidth * 0.35 * cosA);
				sectorPath.moveTo(pointed);
				sectorPath.cubicTo(h1, h2, roundCtr); // pointed → rounded apex, left curve
				sectorPath.cubicTo(h3, h4, pointed);  // rounded apex → pointed, right curve
			}
			break;
		}
		case 2: { // Arcs
			const int arcCount = detail + 1;
			for (int d = 0; d < arcCount; ++d) {
				const double frac  = (arcCount == 1) ? 0.5 : (d + 0.5) / arcCount;
				const double angle = sectorAngle * frac;
				const double cosA = std::cos(angle), sinA = std::sin(angle);
				const QPointF inner_(cx + innerR * cosA, cy + innerR * sinA);
				const QPointF outer_(cx + outerR * cosA, cy + outerR * sinA);
				const double bulge = ringWidth * 0.3 * ((d % 2 == 0) ? 1.0 : -1.0);
				const QPointF cp(cx + midR * cosA + bulge * (-sinA),
				                 cy + midR * sinA + bulge * cosA);
				sectorPath.moveTo(inner_);
				sectorPath.quadTo(cp, outer_);
			}
			break;
		}
		case 3: { // Zigzag
			for (int d = 0; d < detail; ++d) {
				const double frac      = (detail == 1) ? 0.5 : (d + 1.0) / (detail + 1.0);
				const double baseAngle = sectorAngle * frac;
				QPointF prev(cx + innerR * std::cos(baseAngle),
				             cy + innerR * std::sin(baseAngle));
				sectorPath.moveTo(prev);
				const int    zigCount = detail * 2 + 1;
				const double zigStep  = (outerR - innerR) / zigCount;
				const double zigWidth = sectorAngle * 0.12;
				for (int z = 0; z < zigCount; ++z) {
					const double currR   = innerR + (z + 1) * zigStep;
					const double zigAngle = baseAngle + ((z % 2 == 0) ? zigWidth : -zigWidth);
					sectorPath.lineTo(QPointF(cx + currR * std::cos(zigAngle),
					                          cy + currR * std::sin(zigAngle)));
				}
			}
			break;
		}
		case 4: { // Dots
			const int    dotCount  = detail + 2;
			const double dotRadius = ringWidth * 0.08 * (1.0 + 0.2 * detail);
			for (int d = 0; d < dotCount; ++d) {
				const double frac  = (d + 1.0) / (dotCount + 1.0);
				const double angle = sectorAngle * frac;
				const int    radialCount = std::min(detail, 3);
				for (int rd = 0; rd < radialCount; ++rd) {
					const double dotR = innerR + ringWidth *
					    (0.25 + 0.5 * rd / std::max(radialCount - 1, 1));
					sectorPath.addEllipse(
					    QPointF(cx + dotR * std::cos(angle), cy + dotR * std::sin(angle)),
					    dotRadius, dotRadius);
				}
			}
			break;
		}
		} // switch

		// Replicate sector around the full circle
		for (int i = 0; i < symOrder; ++i) {
			QTransform xf;
			xf.translate(cx, cy);
			xf.rotate(360.0 / symOrder * i);
			xf.translate(-cx, -cy);
			mandala.addPath(xf.map(sectorPath));
		}
	}

	return mandala;
}

// ─── Silhouette extraction (static) ──────────────────────────────────────────

QPainterPath MandalaSilhouetteOverlay::extractSilhouette(const QImage &src,
                                                          int rasterSize,
                                                          int threshold,
                                                          bool invert) {
	const QImage scaled = src.scaled(rasterSize, rasterSize, Qt::KeepAspectRatio,
	                                  Qt::SmoothTransformation);
	QImage gray = scaled.convertToFormat(QImage::Format_Grayscale8);
	const int w = gray.width(), h = gray.height();

	QImage mask(w, h, QImage::Format_Grayscale8);
	mask.fill(0);
	for (int y = 0; y < h; ++y) {
		const uchar *src_ = gray.constScanLine(y);
		uchar       *dst  = mask.scanLine(y);
		for (int x = 0; x < w; ++x) {
			const bool isFg = invert ? (src_[x] > threshold) : (src_[x] <= threshold);
			dst[x] = isFg ? 255 : 0;
		}
	}

	laserapp::ai::PotraceOptions opts;
	opts.simplifyLevel = 2;
	opts.detectCorners = true;
	opts.smoothness    = 0.7;
	opts.closedPaths   = true;
	opts.threshold     = 128;
	opts.invert        = false;
	opts.minArea       = 50;

	QPainterPath rawPath = laserapp::ai::PotraceVectorizer::vectorize(mask, opts);
	if (rawPath.isEmpty()) return {};

	// Translate to centre within the full rasterSize square
	const double ox = (rasterSize - w) * 0.5;
	const double oy = (rasterSize - h) * 0.5;
	QTransform tf;
	tf.translate(ox, oy);
	return tf.map(rawPath);
}

// ─── Params snapshot ─────────────────────────────────────────────────────────

MandalaSilhouetteOverlay::Params MandalaSilhouetteOverlay::snapshotParams() const {
	Params p;
	p.image          = sourceImage_;
	p.threshold      = thresholdSpin_->value();
	p.invertSil      = invertSilCheck_->isChecked();
	p.sizeMm         = sizeSpin_->value();
	p.symmetry       = symmetrySpin_->value();
	p.ringCount      = ringCountSpin_->value();
	p.detail         = detailSpin_->value();
	p.seed           = seedSpin_->value();
	p.strokeWeight   = strokeWeightSpin_->value();
	p.includeOutline = includeOutlineCheck_->isChecked();
	p.mmPerUnit      = host()->mmPerDocUnit();
	p.workArea       = host()->hostWorkAreaRect();
	return p;
}

// ─── Core computation (static, thread-safe) ───────────────────────────────────

QVector<QPainterPath> MandalaSilhouetteOverlay::computePaths(const Params &p,
                                                              const std::atomic<bool> *cancel) {
	constexpr int kRaster = 512;

	// 1. Extract silhouette
	QPainterPath silPath = extractSilhouette(p.image, kRaster, p.threshold, p.invertSil);
	if (silPath.isEmpty()) return {};
	if (cancel && cancel->load()) return {};

	// 2. Derive mandala centre + radius from silhouette bounds.
	//    Use max(w, h) so the mandala fills the full extent of portrait/landscape shapes.
	const QRectF siBounds = silPath.boundingRect();
	const double cx     = siBounds.center().x();
	const double cy     = siBounds.center().y();
	const double radius = std::max(siBounds.width(), siBounds.height()) * 0.5;
	if (radius < 1.0) return {};

	// 3. Build mandala in the same pixel space
	QPainterPath mandalaPath = buildMandalaPath(p, cx, cy, radius);
	if (cancel && cancel->load()) return {};

	// 4. Rasterise-AND clip: silhouette (filled) AND mandala (stroked) → re-vectorize
	QImage silRaster (kRaster, kRaster, QImage::Format_Grayscale8);
	QImage mandRaster(kRaster, kRaster, QImage::Format_Grayscale8);
	silRaster .fill(0);
	mandRaster.fill(0);

	{
		QPainter painter(&silRaster);
		painter.setRenderHint(QPainter::Antialiasing, false);
		painter.setBrush(Qt::white);
		painter.setPen(Qt::NoPen);
		painter.drawPath(silPath);
	}
	{
		QPainter painter(&mandRaster);
		painter.setRenderHint(QPainter::Antialiasing, false);
		const double strokePx = std::max(1.5, radius * 0.012 * p.strokeWeight);
		painter.setPen(QPen(Qt::white, strokePx, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
		painter.setBrush(Qt::NoBrush);
		painter.drawPath(mandalaPath);
	}

	QImage combined(kRaster, kRaster, QImage::Format_Grayscale8);
	for (int y = 0; y < kRaster; ++y) {
		const uchar *sr = silRaster .constScanLine(y);
		const uchar *mr = mandRaster.constScanLine(y);
		uchar       *dr = combined  .scanLine(y);
		for (int x = 0; x < kRaster; ++x)
			dr[x] = (sr[x] > 64 && mr[x] > 64) ? 255 : 0;
	}

	if (cancel && cancel->load()) return {};

	// 5. Vectorize combined mask
	laserapp::ai::PotraceOptions opts;
	opts.simplifyLevel = 2;
	opts.detectCorners = true;
	opts.smoothness    = 0.7;
	opts.closedPaths   = true;
	opts.threshold     = 128;
	opts.invert        = false;
	opts.minArea       = 4;

	QPainterPath mandalaClipped = laserapp::ai::PotraceVectorizer::vectorize(combined, opts);

	// 6. Scale to doc space
	const double maxDim   = static_cast<double>(kRaster);
	const double docScale = (p.mmPerUnit > 0.0) ? (p.sizeMm / maxDim) / p.mmPerUnit
	                                             : (p.sizeMm / maxDim);

	auto scaleAndCenterMS = [&](const QPainterPath &pixPath) -> QPainterPath {
		QTransform ts;
		ts.scale(docScale, docScale);
		QPainterPath scaled = ts.map(pixPath);
		const QRectF b = scaled.boundingRect();
		QTransform tc;
		tc.translate(p.workArea.center().x() - b.center().x(),
		             p.workArea.center().y() - b.center().y());
		return tc.map(scaled);
	};

	QVector<QPainterPath> result;
	if (!mandalaClipped.isEmpty())
		result.append(scaleAndCenterMS(mandalaClipped));
	if (p.includeOutline && !silPath.isEmpty())
		result.append(scaleAndCenterMS(silPath));

	return result;
}

// ─── Colour helpers ───────────────────────────────────────────────────────────

QVector<QColor> MandalaSilhouetteOverlay::previewColors() const {
	const bool hasOutline = includeOutlineCheck_ && includeOutlineCheck_->isChecked();
	if (hasOutline)
		return { QColor(200, 80, 200, 210), QColor(80, 180, 255, 210) };
	return { QColor(200, 80, 200, 210) };
}

// ─── Async preview ────────────────────────────────────────────────────────────

void MandalaSilhouetteOverlay::updateLivePreview() {
	if (!isActive() || !host()) return;
	if (sourceImage_.isNull()) {
		clearLivePreview();
		statusLabel_->setText(QStringLiteral("Load an image to begin"));
		statusLabel_->setStyleSheet(QStringLiteral("color: rgba(255,255,255,0.45); font-size: 11px;"));
		return;
	}

	cancelFlag_->store(true);
	cancelFlag_ = QSharedPointer<std::atomic<bool>>::create(false);
	const auto flag = cancelFlag_;

	statusLabel_->setText(QStringLiteral("Generating\u2026"));
	statusLabel_->setStyleSheet(QStringLiteral("color: rgba(255,200,80,0.9); font-size: 11px;"));

	const Params p = snapshotParams();
	previewWatcher_->setFuture(
	    QtConcurrent::run([p, flag]() -> QVector<QPainterPath> {
	        return MandalaSilhouetteOverlay::computePaths(p, flag.get());
	    }));
}

void MandalaSilhouetteOverlay::onPreviewReady() {
	if (!isActive() || !host()) return;
	const auto paths = previewWatcher_->result();
	auto *preview = host()->canvasPreview();
	if (!preview) return;

	if (paths.isEmpty()) {
		preview->clearExternalPreview(this, previewId());
		statusLabel_->setText(QStringLiteral("No result \u2014 try adjusting threshold, stroke weight or symmetry"));
		statusLabel_->setStyleSheet(QStringLiteral("color: rgba(255,140,60,0.9); font-size: 11px;"));
		return;
	}

	preview->setExternalPreview(this, previewId(), paths, previewColors(), previewFill());
	const bool hasOutline = includeOutlineCheck_->isChecked() && paths.size() > 1;
	statusLabel_->setText(
	    hasOutline ? QStringLiteral("Mandala + outline ready")
	              : QStringLiteral("Mandala ready"));
	statusLabel_->setStyleSheet(QStringLiteral("color: rgba(120,220,120,0.9); font-size: 11px;"));
}

// ─── generatePreviewPaths (sync fallback for pure-virtual contract) ────────────

QVector<QPainterPath> MandalaSilhouetteOverlay::generatePreviewPaths() {
	if (sourceImage_.isNull()) return {};
	return computePaths(snapshotParams());
}

// ─── Commit ───────────────────────────────────────────────────────────────────

void MandalaSilhouetteOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;
	if (sourceImage_.isNull()) return;

	QApplication::setOverrideCursor(Qt::WaitCursor);
	const auto paths = computePaths(snapshotParams());
	QApplication::restoreOverrideCursor();
	if (paths.isEmpty()) return;

	const int nLayers = static_cast<int>(paths.size());

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after  = h->makeGeneratorBaseDoc();

	const QVector<int> layerIndices = h->ensureGenLayers(
	    after, nLayers, QStringLiteral("Mandala"));

	QVector<int> newShapeIndices;
	for (int i = 0; i < nLayers; ++i) {
		if (paths[i].isEmpty()) continue;
		const int   layerIdx = (i < layerIndices.size()) ? layerIndices[i] : 0;
		const QColor c = after.layers[layerIdx].color;

		laserapp::SvgShape shape;
		shape.type              = laserapp::SvgShapeType::Path;
		shape.path              = paths[i];
		shape.layerIndex        = layerIdx;
		shape.style.stroke      = c;
		shape.style.strokeWidth = 1.0;
		shape.style.fillNone    = true;
		shape.outputEnabled     = true;
		newShapeIndices.append(static_cast<int>(after.shapes.size()));
		after.shapes.push_back(std::move(shape));
	}

	if (newShapeIndices.isEmpty()) return;

	h->pushGeneratorCommand(
	    QStringLiteral("Generate Mandala Silhouette"), before, after, newShapeIndices);
	h->showStatusMessage(
	    QStringLiteral("Mandala Silhouette generated (%1 layer%2)")
	        .arg(nLayers).arg(nLayers > 1 ? QStringLiteral("s") : QString()),
	    4000);
}


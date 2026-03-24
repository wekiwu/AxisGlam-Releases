// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "layered_wall_art_overlay.h"
#include "mainwindow.h"
#include "ai/potrace_vectorizer.h"

#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QPainterPath>
#include <QSettings>
#include <QSizePolicy>
#include <QApplication>
#include <QFrame>
#include <QStandardPaths>
#include <QTransform>

#include <QtConcurrent>

#include <algorithm>
#include <atomic>
#include <limits>
#include <numeric>
#include <random>

LayeredWallArtOverlay::LayeredWallArtOverlay(GeneratorOverlayHost *host,
                                             QWidget *canvasContainer,
                                             QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent)
	, cancelFlag_(QSharedPointer<std::atomic<bool>>::create(false))
{
	previewWatcher_ = new QFutureWatcher<QVector<QPainterPath>>(this);
	connect(previewWatcher_, &QFutureWatcher<QVector<QPainterPath>>::finished,
	        this, &LayeredWallArtOverlay::onPreviewReady);
}

LayeredWallArtOverlay::~LayeredWallArtOverlay()
{
	cancelFlag_->store(true);
	previewWatcher_->waitForFinished();
}

// ─── Form ─────────────────────────────────────────────────────────────────────

void LayeredWallArtOverlay::buildForm(QFormLayout *form) {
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

	// ── Slicing method ───────────────────────────────────────────────────
	methodCombo_ = new QComboBox(this);
	methodCombo_->addItem(QStringLiteral("Luminance Depth"),       0);
	methodCombo_->addItem(QStringLiteral("Color Clusters"),        1);
	methodCombo_->addItem(QStringLiteral("Brightness Bands (EQ)"), 2);
	methodCombo_->setToolTip(
	    QStringLiteral("Luminance Depth: maps pixel brightness to layer index — fast and predictable.\n"
	                   "Color Clusters: k-means colour grouping — vary Seed to get different groupings.\n"
	                   "Brightness Bands (EQ): histogram-equalized quantiles produce equal-area layers."));
	form->addRow(QStringLiteral("Method:"), methodCombo_);
	connect(methodCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int) {
		seedSpin_->setEnabled(methodCombo_->currentData().toInt() == 1);
		schedulePreviewUpdate();
	});

	// ── Layer count ──────────────────────────────────────────────────────
	layerCountSpin_ = new QSpinBox(this);
	layerCountSpin_->setRange(2, 20);
	layerCountSpin_->setToolTip(QStringLiteral("Number of depth layers; each becomes a separate cut layer in the document"));
	form->addRow(QStringLiteral("Layer count:"), layerCountSpin_);
	connect(layerCountSpin_, qOverload<int>(&QSpinBox::valueChanged),
	        this, &GeneratorOverlay::schedulePreviewUpdate);

	// ── k-means seed ─────────────────────────────────────────────────────
	seedSpin_ = new QSpinBox(this);
	seedSpin_->setRange(0, 99999);
	seedSpin_->setToolTip(
	    QStringLiteral("Random seed for Color Clusters k-means initialisation.\n"
	                   "Different values produce different colour groupings for the same image."));
	form->addRow(QStringLiteral("Seed:"), seedSpin_);
	connect(seedSpin_, qOverload<int>(&QSpinBox::valueChanged),
	        this, &GeneratorOverlay::schedulePreviewUpdate);
	seedSpin_->setEnabled(false); // enabled only for Color Clusters method

	// ── Invert ───────────────────────────────────────────────────────────
	invertCheck_ = new QCheckBox(QStringLiteral("Invert depth (swap near/far)"), this);
	form->addRow(invertCheck_);
	connect(invertCheck_, &QCheckBox::toggled, this, &GeneratorOverlay::schedulePreviewUpdate);

	// ── Boundary shape ───────────────────────────────────────────────────
	boundaryCombo_ = new QComboBox(this);
	boundaryCombo_->addItem(QStringLiteral("Circle"),    0);
	boundaryCombo_->addItem(QStringLiteral("Rectangle"), 1);
	boundaryCombo_->addItem(QStringLiteral("None"),      2);
	boundaryCombo_->setToolTip(QStringLiteral("Clips every layer path to the selected boundary shape"));
	form->addRow(QStringLiteral("Boundary:"), boundaryCombo_);
	connect(boundaryCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
	        this, &GeneratorOverlay::schedulePreviewUpdate);

	// ── Output size ───────────────────────────────────────────────────────
	sizeSpin_ = new QDoubleSpinBox(this);
	sizeSpin_->setRange(20.0, 600.0);
	sizeSpin_->setDecimals(1);
	sizeSpin_->setSuffix(QStringLiteral(" mm"));
	sizeSpin_->setToolTip(
	    QStringLiteral("Diameter for Circle boundary; longest edge for Rectangle"));
	form->addRow(QStringLiteral("Size:"), sizeSpin_);
	connect(sizeSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
	        this, &GeneratorOverlay::schedulePreviewUpdate);

	{
		auto *sep = new QFrame(this);
		sep->setFrameShape(QFrame::HLine);
		form->addRow(sep);
	}

	// ── Contour quality ──────────────────────────────────────────────────
	simplifyLevelSpin_ = new QSpinBox(this);
	simplifyLevelSpin_->setRange(0, 3);
	simplifyLevelSpin_->setToolTip(
	    QStringLiteral("0 = maximum detail (most nodes)  |  3 = heavy simplification (fewer nodes, smoother cuts)"));
	form->addRow(QStringLiteral("Simplify:"), simplifyLevelSpin_);
	connect(simplifyLevelSpin_, qOverload<int>(&QSpinBox::valueChanged),
	        this, &GeneratorOverlay::schedulePreviewUpdate);

	minAreaSpin_ = new QSpinBox(this);
	minAreaSpin_->setRange(0, 2000);
	minAreaSpin_->setSuffix(QStringLiteral(" px\u00b2"));
	minAreaSpin_->setToolTip(
	    QStringLiteral("Remove contour fragments smaller than this area.\n"
	                   "Measured at the 512 px working resolution (~1 px\u00b2 \u2248 0.15 mm\u00b2 at 200 mm output)."));
	form->addRow(QStringLiteral("Min area:"), minAreaSpin_);
	connect(minAreaSpin_, qOverload<int>(&QSpinBox::valueChanged),
	        this, &GeneratorOverlay::schedulePreviewUpdate);

	smoothCheck_ = new QCheckBox(QStringLiteral("Smooth contours (B\u00e9zier fit)"), this);
	smoothCheck_->setToolTip(QStringLiteral("Apply B\u00e9zier curve fitting for smoother cut paths"));
	form->addRow(smoothCheck_);
	connect(smoothCheck_, &QCheckBox::toggled, this, &GeneratorOverlay::schedulePreviewUpdate);

	outerBorderCheck_ = new QCheckBox(QStringLiteral("Outer border path"), this);
	outerBorderCheck_->setToolTip(QStringLiteral("Add an extra outer boundary path as a separate layer"));
	form->addRow(outerBorderCheck_);
	connect(outerBorderCheck_, &QCheckBox::toggled, this, &GeneratorOverlay::schedulePreviewUpdate);

	// ── Status feedback ───────────────────────────────────────────────────
	statusLabel_ = new QLabel(QStringLiteral("Load an image to begin"), this);
	statusLabel_->setWordWrap(true);
	statusLabel_->setStyleSheet(QStringLiteral("color: rgba(255,255,255,0.45); font-size: 11px;"));
	form->addRow(statusLabel_);

	setPreviewDebounceMs(450);
}

void LayeredWallArtOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	methodCombo_->setCurrentIndex(
	    std::clamp(s.value(kb + QStringLiteral("method"), 0).toInt(),
	               0, methodCombo_->count() - 1));
	layerCountSpin_->setValue(
	    std::clamp(s.value(kb + QStringLiteral("layerCount"), 5).toInt(), 2, 20));
	seedSpin_->setValue(
	    std::clamp(s.value(kb + QStringLiteral("seed"), 12345).toInt(), 0, 99999));
	invertCheck_->setChecked(     s.value(kb + QStringLiteral("invert"),      false).toBool());
	boundaryCombo_->setCurrentIndex(
	    std::clamp(s.value(kb + QStringLiteral("boundary"), 0).toInt(),
	               0, boundaryCombo_->count() - 1));
	sizeSpin_->setValue(          s.value(kb + QStringLiteral("sizeMm"),      200.0).toDouble());
	simplifyLevelSpin_->setValue(
	    std::clamp(s.value(kb + QStringLiteral("simplifyLevel"), 2).toInt(), 0, 3));
	minAreaSpin_->setValue(
	    std::clamp(s.value(kb + QStringLiteral("minArea"), 20).toInt(), 0, 2000));
	smoothCheck_->setChecked(     s.value(kb + QStringLiteral("smooth"),      true).toBool());
	outerBorderCheck_->setChecked(s.value(kb + QStringLiteral("outerBorder"), true).toBool());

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

void LayeredWallArtOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("method"),        methodCombo_->currentIndex());
	s.setValue(kb + QStringLiteral("layerCount"),    layerCountSpin_->value());
	s.setValue(kb + QStringLiteral("seed"),          seedSpin_->value());
	s.setValue(kb + QStringLiteral("invert"),        invertCheck_->isChecked());
	s.setValue(kb + QStringLiteral("boundary"),      boundaryCombo_->currentIndex());
	s.setValue(kb + QStringLiteral("sizeMm"),        sizeSpin_->value());
	s.setValue(kb + QStringLiteral("simplifyLevel"), simplifyLevelSpin_->value());
	s.setValue(kb + QStringLiteral("minArea"),       minAreaSpin_->value());
	s.setValue(kb + QStringLiteral("smooth"),        smoothCheck_->isChecked());
	s.setValue(kb + QStringLiteral("outerBorder"),   outerBorderCheck_->isChecked());
	s.setValue(kb + QStringLiteral("imagePath"),     imagePath_);
}

// ─── Colour helpers ───────────────────────────────────────────────────────────

static QVector<QColor> woodLayerColors(int n) {
	// Graduated warm palette: index 0 = deep walnut, last = pale birch
	QVector<QColor> colors;
	colors.reserve(n);
	for (int i = 0; i < n; ++i) {
		const double t = (n < 2) ? 0.5 : static_cast<double>(i) / (n - 1);
		colors.append(QColor(
		    static_cast<int>(60  + t * 170),   // R
		    static_cast<int>(30  + t * 140),   // G
		    static_cast<int>(10  + t *  80),   // B
		    210));
	}
	return colors;
}

QVector<QColor> LayeredWallArtOverlay::previewColors() const {
	if (!layerCountSpin_) return GeneratorOverlay::previewColors();
	const bool hasBorder = outerBorderCheck_ && outerBorderCheck_->isChecked();
	const int n = layerCountSpin_->value() + (hasBorder ? 1 : 0);
	return woodLayerColors(std::max(n, 1));
}

// ─── Params snapshot ─────────────────────────────────────────────────────────

LayeredWallArtOverlay::Params LayeredWallArtOverlay::snapshotParams() const {
	Params p;
	p.image       = sourceImage_;
	p.layerCount  = layerCountSpin_->value();
	p.method      = methodCombo_->currentData().toInt();
	p.invert      = invertCheck_->isChecked();
	p.boundary    = boundaryCombo_->currentData().toInt();
	p.sizeMm      = sizeSpin_->value();
	p.simplify    = simplifyLevelSpin_->value();
	p.minArea     = minAreaSpin_->value();
	p.smooth      = smoothCheck_->isChecked();
	p.outerBorder = outerBorderCheck_->isChecked();
	p.seed        = static_cast<unsigned int>(seedSpin_->value());
	p.mmPerUnit   = host()->mmPerDocUnit();
	p.workArea    = host()->hostWorkAreaRect();
	return p;
}

// ─── Depth-slicing helpers (static) ──────────────────────────────────────────

QVector<QImage> LayeredWallArtOverlay::sliceByLuminance(const QImage &gray, int n) {
	Q_ASSERT(gray.format() == QImage::Format_Grayscale8);
	const int w = gray.width(), h = gray.height();
	QVector<QImage> masks(n);
	for (int i = 0; i < n; ++i) {
		masks[i] = QImage(w, h, QImage::Format_Grayscale8);
		masks[i].fill(0);
	}
	for (int y = 0; y < h; ++y) {
		const uchar *src = gray.constScanLine(y);
		for (int x = 0; x < w; ++x) {
			const int band = std::min(static_cast<int>(src[x]) * n / 256, n - 1);
			masks[band].scanLine(y)[x] = 255;
		}
	}
	return masks;
}

QVector<QImage> LayeredWallArtOverlay::sliceByBrightnessBands(const QImage &src, int n) {
	QImage gray = src.convertToFormat(QImage::Format_Grayscale8);
	if (gray.isNull()) return {};
	const int w = gray.width(), h = gray.height();
	const int total = w * h;

	// Build histogram
	int hist[256] = {};
	for (int y = 0; y < h; ++y) {
		const uchar *row = gray.constScanLine(y);
		for (int x = 0; x < w; ++x) hist[row[x]]++;
	}

	// Compute n-1 quantile split points for equal-area bands
	QVector<int> thresholds;
	thresholds.reserve(n - 1);
	int cumul = 0;
	int tIdx  = 0;
	for (int v = 0; v < 256 && tIdx < n - 1; ++v) {
		cumul += hist[v];
		if (cumul * n >= total * (tIdx + 1)) {
			thresholds.append(v + 1);
			++tIdx;
		}
	}
	while (thresholds.size() < n - 1) thresholds.append(256); // guard: fill if flat histogram

	QVector<QImage> masks(n);
	for (int i = 0; i < n; ++i) {
		masks[i] = QImage(w, h, QImage::Format_Grayscale8);
		masks[i].fill(0);
	}
	for (int y = 0; y < h; ++y) {
		const uchar *row = gray.constScanLine(y);
		for (int x = 0; x < w; ++x) {
			// O(log n) binary search: find first threshold > row[x]
			const int b = static_cast<int>(
			    std::upper_bound(thresholds.cbegin(), thresholds.cend(), static_cast<int>(row[x]))
			    - thresholds.cbegin());
			masks[b].scanLine(y)[x] = 255;
		}
	}
	return masks;
}

QVector<QImage> LayeredWallArtOverlay::sliceByColorClusters(const QImage &src, int n,
                                                              unsigned int seed) {
	QImage rgb = src.convertToFormat(QImage::Format_RGB32);
	if (rgb.isNull()) return {};
	const int w = rgb.width(), h = rgb.height();

	// Downsample for fast k-means
	constexpr int kMaxDim = 160;
	QImage small = (w > kMaxDim || h > kMaxDim)
	    ? rgb.scaled(kMaxDim, kMaxDim, Qt::KeepAspectRatio, Qt::FastTransformation)
	    : rgb;
	const int sw = small.width(), sh = small.height();

	struct RGB3 { float r, g, b; };
	QVector<RGB3> centroids(n);

	// Seed centroids from random pixels
	std::mt19937 rng(seed);
	std::uniform_int_distribution<int> rx(0, sw - 1), ry(0, sh - 1);
	for (int i = 0; i < n; ++i) {
		const QRgb c = small.pixel(rx(rng), ry(rng));
		centroids[i] = { static_cast<float>(qRed(c)),
		                 static_cast<float>(qGreen(c)),
		                 static_cast<float>(qBlue(c)) };
	}

	// k-means iterations on the small image
	QVector<int> labels(sw * sh, 0);
	for (int iter = 0; iter < 10; ++iter) {
		// Assignment
		for (int y = 0; y < sh; ++y) {
			const QRgb *row = reinterpret_cast<const QRgb *>(small.constScanLine(y));
			for (int x = 0; x < sw; ++x) {
				const float r = static_cast<float>(qRed(row[x]));
				const float g = static_cast<float>(qGreen(row[x]));
				const float b = static_cast<float>(qBlue(row[x]));
				float best = std::numeric_limits<float>::max();
				int   bi   = 0;
				for (int k = 0; k < n; ++k) {
					const float d = (r - centroids[k].r) * (r - centroids[k].r)
					              + (g - centroids[k].g) * (g - centroids[k].g)
					              + (b - centroids[k].b) * (b - centroids[k].b);
					if (d < best) { best = d; bi = k; }
				}
				labels[y * sw + x] = bi;
			}
		}
		// Update
		QVector<RGB3> sums(n, {0, 0, 0});
		QVector<int>  counts(n, 0);
		for (int y = 0; y < sh; ++y) {
			const QRgb *row = reinterpret_cast<const QRgb *>(small.constScanLine(y));
			for (int x = 0; x < sw; ++x) {
				const int k = labels[y * sw + x];
				sums[k].r += static_cast<float>(qRed(row[x]));
				sums[k].g += static_cast<float>(qGreen(row[x]));
				sums[k].b += static_cast<float>(qBlue(row[x]));
				counts[k]++;
			}
		}
		for (int k = 0; k < n; ++k) {
			if (counts[k] > 0) {
				centroids[k] = { sums[k].r / counts[k],
				                 sums[k].g / counts[k],
				                 sums[k].b / counts[k] };
			}
		}
	}

	// Assign every pixel in the full-resolution image
	QVector<QImage> masks(n);
	for (int i = 0; i < n; ++i) {
		masks[i] = QImage(w, h, QImage::Format_Grayscale8);
		masks[i].fill(0);
	}
	for (int y = 0; y < h; ++y) {
		const QRgb *row = reinterpret_cast<const QRgb *>(rgb.constScanLine(y));
		for (int x = 0; x < w; ++x) {
			const float r = static_cast<float>(qRed(row[x]));
			const float g = static_cast<float>(qGreen(row[x]));
			const float b = static_cast<float>(qBlue(row[x]));
			float best = std::numeric_limits<float>::max();
			int   bi   = 0;
			for (int k = 0; k < n; ++k) {
				const float d = (r - centroids[k].r) * (r - centroids[k].r)
				              + (g - centroids[k].g) * (g - centroids[k].g)
				              + (b - centroids[k].b) * (b - centroids[k].b);
				if (d < best) { best = d; bi = k; }
			}
			masks[bi].scanLine(y)[x] = 255;
		}
	}

	// Sort clusters darkest-first (matches depth-layer convention)
	QVector<double> luminances(n);
	for (int k = 0; k < n; ++k)
		luminances[k] = 0.299 * centroids[k].r + 0.587 * centroids[k].g + 0.114 * centroids[k].b;
	QVector<int> order(n);
	std::iota(order.begin(), order.end(), 0);
	std::sort(order.begin(), order.end(),
	          [&](int a, int b_) { return luminances[a] < luminances[b_]; });
	QVector<QImage> sorted(n);
	for (int i = 0; i < n; ++i) sorted[i] = masks[order[i]];
	return sorted;
}

// ─── Boundary clipping (static) ──────────────────────────────────────────────

QPainterPath LayeredWallArtOverlay::clipToBoundary(const QPainterPath &path,
                                                    const QSizeF &imgSizePx,
                                                    int boundaryMode) {
	if (boundaryMode == 2) return path; // None

	const double cx = imgSizePx.width()  * 0.5;
	const double cy = imgSizePx.height() * 0.5;

	QPainterPath clip;
	if (boundaryMode == 0) {
		const double r = std::min(cx, cy);
		clip.addEllipse(QPointF(cx, cy), r, r);
	} else {
		clip.addRect(0, 0, imgSizePx.width(), imgSizePx.height());
	}
	return path.intersected(clip);
}

// ─── Scale helper ─────────────────────────────────────────────────────────────

static QPainterPath scaleAndCenterLWA(const QPainterPath &pixPath,
                                       double docScale,
                                       const QRectF &workArea) {
	QTransform ts;
	ts.scale(docScale, docScale);
	QPainterPath scaled = ts.map(pixPath);
	const QRectF b = scaled.boundingRect();
	QTransform tc;
	tc.translate(workArea.center().x() - b.center().x(),
	             workArea.center().y() - b.center().y());
	return tc.map(scaled);
}

// ─── Core computation (static, thread-safe) ───────────────────────────────────

QVector<QPainterPath> LayeredWallArtOverlay::computePaths(const Params &p,
                                                           const std::atomic<bool> *cancel) {
	if (p.image.isNull()) return {};

	constexpr int kMaxDim = 512;
	const QImage workImg = (p.image.width() > kMaxDim || p.image.height() > kMaxDim)
	    ? p.image.scaled(kMaxDim, kMaxDim, Qt::KeepAspectRatio, Qt::SmoothTransformation)
	    : p.image;

	QVector<QImage> masks;
	if (p.method == 0) {
		QImage gray = workImg.convertToFormat(QImage::Format_Grayscale8);
		if (p.invert) {
			for (int y = 0; y < gray.height(); ++y) {
				uchar *row = gray.scanLine(y);
				for (int x = 0; x < gray.width(); ++x) row[x] = 255u - row[x];
			}
		}
		masks = sliceByLuminance(gray, p.layerCount);
	} else if (p.method == 1) {
		masks = sliceByColorClusters(workImg, p.layerCount, p.seed);
		if (p.invert) std::reverse(masks.begin(), masks.end());
	} else {
		masks = sliceByBrightnessBands(workImg, p.layerCount);
		if (p.invert) std::reverse(masks.begin(), masks.end());
	}

	if (masks.isEmpty()) return {};
	if (cancel && cancel->load()) return {};

	laserapp::ai::PotraceOptions opts;
	opts.simplifyLevel = p.simplify;
	opts.detectCorners = true;
	opts.smoothness    = p.smooth ? 0.85 : 0.3;
	opts.closedPaths   = true;
	opts.threshold     = 128;
	opts.invert        = false;
	opts.minArea       = p.minArea;

	const QSizeF  imgSizePx(workImg.size());
	const double  maxDim   = static_cast<double>(std::max(workImg.width(), workImg.height()));
	const double  docScale = (p.mmPerUnit > 0.0) ? (p.sizeMm / maxDim) / p.mmPerUnit
	                                              : (p.sizeMm / maxDim);

	QVector<QPainterPath> result;
	result.reserve(masks.size() + (p.outerBorder ? 1 : 0));
	for (const QImage &mask : masks) {
		if (cancel && cancel->load()) return {};
		QPainterPath raw     = laserapp::ai::PotraceVectorizer::vectorize(mask, opts);
		QPainterPath clipped = clipToBoundary(raw, imgSizePx, p.boundary);
		result.append(scaleAndCenterLWA(clipped, docScale, p.workArea));
	}

	if (p.outerBorder && p.boundary != 2) {
		const double cx = imgSizePx.width()  * 0.5;
		const double cy = imgSizePx.height() * 0.5;
		QPainterPath border;
		if (p.boundary == 0)
			border.addEllipse(QPointF(cx, cy), std::min(cx, cy), std::min(cx, cy));
		else
			border.addRect(0, 0, imgSizePx.width(), imgSizePx.height());
		result.append(scaleAndCenterLWA(border, docScale, p.workArea));
	}

	return result;
}

// ─── Async preview ────────────────────────────────────────────────────────────

void LayeredWallArtOverlay::updateLivePreview() {
	if (!isActive() || !host()) return;
	if (sourceImage_.isNull()) {
		clearLivePreview();
		statusLabel_->setText(QStringLiteral("Load an image to begin"));
		statusLabel_->setStyleSheet(QStringLiteral("color: rgba(255,255,255,0.45); font-size: 11px;"));
		return;
	}

	// Invalidate any in-flight computation via its cancel flag.
	cancelFlag_->store(true);
	cancelFlag_ = QSharedPointer<std::atomic<bool>>::create(false);
	const auto flag = cancelFlag_;

	statusLabel_->setText(QStringLiteral("Generating\u2026"));
	statusLabel_->setStyleSheet(QStringLiteral("color: rgba(255,200,80,0.9); font-size: 11px;"));

	const Params p = snapshotParams();
	previewWatcher_->setFuture(
	    QtConcurrent::run([p, flag]() -> QVector<QPainterPath> {
	        return LayeredWallArtOverlay::computePaths(p, flag.get());
	    }));
}

void LayeredWallArtOverlay::onPreviewReady() {
	if (!isActive() || !host()) return;
	const auto paths = previewWatcher_->result();
	auto *preview = host()->canvasPreview();
	if (!preview) return;

	if (paths.isEmpty()) {
		preview->clearExternalPreview(this, previewId());
		statusLabel_->setText(QStringLiteral("No contours found \u2014 try a different method or fewer layers"));
		statusLabel_->setStyleSheet(QStringLiteral("color: rgba(255,140,60,0.9); font-size: 11px;"));
		return;
	}

	preview->setExternalPreview(this, previewId(), paths, woodLayerColors(paths.size()), previewFill());
	statusLabel_->setText(
	    QStringLiteral("%1 layer%2 ready").arg(paths.size()).arg(paths.size() != 1 ? "s" : ""));
	statusLabel_->setStyleSheet(QStringLiteral("color: rgba(120,220,120,0.9); font-size: 11px;"));
}

// ─── generatePreviewPaths (sync fallback for pure-virtual contract) ────────────

QVector<QPainterPath> LayeredWallArtOverlay::generatePreviewPaths() {
	if (sourceImage_.isNull()) return {};
	return computePaths(snapshotParams());
}

// ─── Commit ───────────────────────────────────────────────────────────────────

void LayeredWallArtOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;
	if (sourceImage_.isNull()) return;

	QApplication::setOverrideCursor(Qt::WaitCursor);
	const auto paths = computePaths(snapshotParams());
	QApplication::restoreOverrideCursor();
	if (paths.isEmpty()) return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after  = h->makeGeneratorBaseDoc();

	const int nLayers = static_cast<int>(paths.size());
	const QVector<int> layerIndices = h->ensureGenLayers(
	    after, nLayers, QStringLiteral("Art Layer"));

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
	    QStringLiteral("Generate Layered Wall Art"), before, after, newShapeIndices);
	h->showStatusMessage(
	    QStringLiteral("Layered Wall Art: %1 layers generated").arg(nLayers), 4000);
}

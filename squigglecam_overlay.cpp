// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "squigglecam_overlay.h"
#include "mainwindow.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QImage>
#include <QLabel>
#include <QPainterPath>
#include <QPushButton>
#include <QtMath>

SquiggleCamOverlay::SquiggleCamOverlay(GeneratorOverlayHost *host,
										QWidget *canvasContainer,
										QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent)
{
	setPreviewDebounceMs(120);
}

void SquiggleCamOverlay::buildForm(QFormLayout *form) {
	pickImageBtn_ = new QPushButton(QStringLiteral("Choose Image…"), this);
	form->addRow(QString(), pickImageBtn_);

	imageInfoLabel_ = new QLabel(QStringLiteral("No image loaded"), this);
	imageInfoLabel_->setWordWrap(true);
	imageInfoLabel_->setStyleSheet(QStringLiteral("color: #aaa; font-size: 10px;"));
	form->addRow(QString(), imageInfoLabel_);

	outputWidthSpin_ = new QDoubleSpinBox(this);
	outputWidthSpin_->setRange(10.0, 1000.0);
	outputWidthSpin_->setDecimals(1);
	outputWidthSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Width:"), outputWidthSpin_);

	outputHeightSpin_ = new QDoubleSpinBox(this);
	outputHeightSpin_->setRange(10.0, 1000.0);
	outputHeightSpin_->setDecimals(1);
	outputHeightSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Height:"), outputHeightSpin_);

	lineSpacingSpin_ = new QDoubleSpinBox(this);
	lineSpacingSpin_->setRange(0.3, 10.0);
	lineSpacingSpin_->setDecimals(2);
	lineSpacingSpin_->setSingleStep(0.1);
	lineSpacingSpin_->setSuffix(QStringLiteral(" mm"));
	lineSpacingSpin_->setToolTip(QStringLiteral("Distance between scan lines"));
	form->addRow(QStringLiteral("Line spacing:"), lineSpacingSpin_);

	amplitudeSpin_ = new QDoubleSpinBox(this);
	amplitudeSpin_->setRange(0.1, 10.0);
	amplitudeSpin_->setDecimals(2);
	amplitudeSpin_->setSingleStep(0.1);
	amplitudeSpin_->setSuffix(QStringLiteral(" mm"));
	amplitudeSpin_->setToolTip(QStringLiteral("Max squiggle deviation for darkest pixels"));
	form->addRow(QStringLiteral("Amplitude:"), amplitudeSpin_);

	minAmplitudeSpin_ = new QDoubleSpinBox(this);
	minAmplitudeSpin_->setRange(0.0, 5.0);
	minAmplitudeSpin_->setDecimals(2);
	minAmplitudeSpin_->setSingleStep(0.05);
	minAmplitudeSpin_->setSuffix(QStringLiteral(" mm"));
	minAmplitudeSpin_->setToolTip(QStringLiteral("Min squiggle deviation for lightest pixels (0 = flat line)"));
	form->addRow(QStringLiteral("Min amplitude:"), minAmplitudeSpin_);

	frequencySpin_ = new QDoubleSpinBox(this);
	frequencySpin_->setRange(0.5, 20.0);
	frequencySpin_->setDecimals(1);
	frequencySpin_->setSingleStep(0.5);
	frequencySpin_->setSuffix(QStringLiteral(" /mm"));
	frequencySpin_->setToolTip(QStringLiteral("Oscillations per millimetre"));
	form->addRow(QStringLiteral("Frequency:"), frequencySpin_);

	directionCombo_ = new QComboBox(this);
	directionCombo_->addItems({QStringLiteral("Horizontal"),
							   QStringLiteral("Vertical")});
	form->addRow(QStringLiteral("Direction:"), directionCombo_);

	invertCheck_ = new QCheckBox(QStringLiteral("Invert image"), this);
	form->addRow(QString(), invertCheck_);

	brightnessSpin_ = new QDoubleSpinBox(this);
	brightnessSpin_->setRange(-1.0, 1.0);
	brightnessSpin_->setDecimals(2);
	brightnessSpin_->setSingleStep(0.05);
	brightnessSpin_->setToolTip(QStringLiteral("Brightness adjustment (-1 to +1)"));
	form->addRow(QStringLiteral("Brightness:"), brightnessSpin_);

	contrastSpin_ = new QDoubleSpinBox(this);
	contrastSpin_->setRange(0.2, 5.0);
	contrastSpin_->setDecimals(2);
	contrastSpin_->setSingleStep(0.1);
	contrastSpin_->setToolTip(QStringLiteral("Contrast multiplier (1.0 = normal)"));
	form->addRow(QStringLiteral("Contrast:"), contrastSpin_);

	// Connections
	connect(pickImageBtn_, &QPushButton::clicked, this, &SquiggleCamOverlay::pickImage);
	connect(outputWidthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(outputHeightSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(lineSpacingSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(amplitudeSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(minAmplitudeSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(frequencySpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(directionCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(invertCheck_, &QCheckBox::toggled,
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(brightnessSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(contrastSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
}

void SquiggleCamOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	outputWidthSpin_->setValue(s.value(kb + QStringLiteral("widthMm"), 150.0).toDouble());
	outputHeightSpin_->setValue(s.value(kb + QStringLiteral("heightMm"), 150.0).toDouble());
	lineSpacingSpin_->setValue(s.value(kb + QStringLiteral("lineSpacing"), 1.0).toDouble());
	amplitudeSpin_->setValue(s.value(kb + QStringLiteral("amplitude"), 2.0).toDouble());
	minAmplitudeSpin_->setValue(s.value(kb + QStringLiteral("minAmplitude"), 0.0).toDouble());
	frequencySpin_->setValue(s.value(kb + QStringLiteral("frequency"), 4.0).toDouble());
	directionCombo_->setCurrentIndex(std::clamp(s.value(kb + QStringLiteral("direction"), 0).toInt(), 0, 1));
	invertCheck_->setChecked(s.value(kb + QStringLiteral("invert"), false).toBool());
	brightnessSpin_->setValue(s.value(kb + QStringLiteral("brightness"), 0.0).toDouble());
	contrastSpin_->setValue(s.value(kb + QStringLiteral("contrast"), 1.0).toDouble());

	const QString lastPath = s.value(kb + QStringLiteral("lastImagePath")).toString();
	if (!lastPath.isEmpty() && QFile::exists(lastPath)) {
		QImage img(lastPath);
		if (!img.isNull()) {
			sourceImage_ = img.convertToFormat(QImage::Format_Grayscale8);
			imagePath_ = lastPath;
			imageInfoLabel_->setText(QStringLiteral("%1\n%2 × %3 px")
				.arg(QFileInfo(lastPath).fileName())
				.arg(img.width()).arg(img.height()));
		}
	}
}

void SquiggleCamOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("widthMm"), outputWidthSpin_->value());
	s.setValue(kb + QStringLiteral("heightMm"), outputHeightSpin_->value());
	s.setValue(kb + QStringLiteral("lineSpacing"), lineSpacingSpin_->value());
	s.setValue(kb + QStringLiteral("amplitude"), amplitudeSpin_->value());
	s.setValue(kb + QStringLiteral("minAmplitude"), minAmplitudeSpin_->value());
	s.setValue(kb + QStringLiteral("frequency"), frequencySpin_->value());
	s.setValue(kb + QStringLiteral("direction"), directionCombo_->currentIndex());
	s.setValue(kb + QStringLiteral("invert"), invertCheck_->isChecked());
	s.setValue(kb + QStringLiteral("brightness"), brightnessSpin_->value());
	s.setValue(kb + QStringLiteral("contrast"), contrastSpin_->value());
	s.setValue(kb + QStringLiteral("lastImagePath"), imagePath_);
}

void SquiggleCamOverlay::pickImage() {
	const QString filter = QStringLiteral(
		"Image files (*.png *.jpg *.jpeg *.bmp *.tiff *.gif *.webp);;All files (*)");
	const QString path = QFileDialog::getOpenFileName(this,
		QStringLiteral("Select Image for SquiggleCam"), imagePath_, filter);
	if (path.isEmpty()) return;

	QImage img(path);
	if (img.isNull()) {
		imageInfoLabel_->setText(QStringLiteral("Failed to load image"));
		return;
	}

	sourceImage_ = img.convertToFormat(QImage::Format_Grayscale8);
	imagePath_ = path;
	imageInfoLabel_->setText(QStringLiteral("%1\n%2 × %3 px")
		.arg(QFileInfo(path).fileName())
		.arg(img.width()).arg(img.height()));

	// Auto-set output dimensions preserving aspect ratio
	const double aspect = static_cast<double>(img.width()) / img.height();
	const double curW = outputWidthSpin_->value();
	outputHeightSpin_->setValue(curW / aspect);

	schedulePreviewUpdate();
}

/// Sample the grayscale image at normalised coordinates (u, v) in [0,1].
/// Returns a darkness value in [0,1] where 0=white, 1=black.
static double sampleDarkness(const QImage &img, double u, double v,
							  bool invert, double brightness, double contrast) {
	if (img.isNull()) return 0.0;

	const int px = std::clamp(static_cast<int>(u * (img.width() - 1)), 0, img.width() - 1);
	const int py = std::clamp(static_cast<int>(v * (img.height() - 1)), 0, img.height() - 1);

	// Grayscale8: pixel index is the luminance [0..255]
	const uchar lum = img.constScanLine(py)[px];
	double val = 1.0 - (lum / 255.0); // darkness: 0=white, 1=black

	if (invert)
		val = 1.0 - val;

	// Brightness: shift
	val += brightness;

	// Contrast: scale around 0.5
	val = (val - 0.5) * contrast + 0.5;

	return std::clamp(val, 0.0, 1.0);
}

QPainterPath SquiggleCamOverlay::buildSquigglePath() const {
	QPainterPath path;
	if (sourceImage_.isNull()) return path;

	const double outW = outputWidthSpin_->value();
	const double outH = outputHeightSpin_->value();
	const double spacing = lineSpacingSpin_->value();
	const double maxAmp = amplitudeSpin_->value();
	const double minAmp = minAmplitudeSpin_->value();
	const double freq = frequencySpin_->value();
	const bool invert = invertCheck_->isChecked();
	const double brightness = brightnessSpin_->value();
	const double contrast = contrastSpin_->value();
	const bool vertical = directionCombo_->currentIndex() == 1;

	// Primary axis = direction of squiggle travel
	// Secondary axis = perpendicular (where amplitude displaces)
	const double primaryLen = vertical ? outH : outW;
	const double secondaryLen = vertical ? outW : outH;

	const int lineCount = std::max(1, static_cast<int>(std::floor(secondaryLen / spacing)));
	const double stepSize = 0.3; // mm per sample point along primary axis
	const int samplesPerLine = std::max(2, static_cast<int>(std::ceil(primaryLen / stepSize)));
	const double dt = primaryLen / samplesPerLine;

	for (int line = 0; line <= lineCount; ++line) {
		const double secondaryPos = line * spacing;
		if (secondaryPos > secondaryLen) break;

		const double sv = secondaryPos / secondaryLen; // normalised secondary position

		// Alternate direction for continuous serpentine path
		const bool reverse = (line % 2 == 1);

		for (int s = 0; s <= samplesPerLine; ++s) {
			const int si = reverse ? (samplesPerLine - s) : s;
			const double primaryPos = si * dt;
			const double pv = primaryPos / primaryLen; // normalised primary position

			// Map to image UV coordinates
			double u, v;
			if (vertical) {
				u = sv;
				v = pv;
			} else {
				u = pv;
				v = sv;
			}

			const double darkness = sampleDarkness(sourceImage_, u, v,
												   invert, brightness, contrast);

			// Amplitude modulated by darkness
			const double amp = minAmp + (maxAmp - minAmp) * darkness;

			// Sine oscillation
			const double phase = primaryPos * freq * 2.0 * M_PI;
			const double displacement = amp * qSin(phase);

			// Compute final x,y
			double x, y;
			if (vertical) {
				x = secondaryPos + displacement;
				y = primaryPos;
			} else {
				x = primaryPos;
				y = secondaryPos + displacement;
			}

			if (line == 0 && s == 0) {
				path.moveTo(x, y);
			} else if (s == 0) {
				// Connect from previous line end to this line start
				path.lineTo(x, y);
			} else {
				path.lineTo(x, y);
			}
		}
	}

	return path;
}

QVector<QPainterPath> SquiggleCamOverlay::generatePreviewPaths() {
	QPainterPath squiggle = buildSquigglePath();
	if (squiggle.isEmpty()) return {};
	return {centerInWorkArea(squiggle)};
}

void SquiggleCamOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	QPainterPath squiggle = buildSquigglePath();
	if (squiggle.isEmpty()) return;

	const QRectF wa = h->hostWorkAreaRect();
	const QRectF b = squiggle.boundingRect();
	const QPointF delta(wa.center().x() - b.center().x(),
						wa.center().y() - b.center().y());

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	auto layers = h->ensureGenLayers(after, 1, QStringLiteral("SquiggleCam"));

	QVector<int> newIndices;

	laserapp::SvgShape s;
	s.type = laserapp::SvgShapeType::Path;
	s.layerIndex = layers[0];
	s.path = squiggle;
	s.translate = delta;
	s.style.stroke = after.layers[layers[0]].color;
	s.style.strokeWidth = 1.0;
	s.style.fillNone = true;
	s.outputEnabled = true;
	newIndices.push_back(after.shapes.size());
	after.shapes.push_back(std::move(s));

	h->pushGeneratorCommand(QStringLiteral("Generate SquiggleCam"), before, after, newIndices);

	const int lineCount = std::max(1, static_cast<int>(std::floor(
		(directionCombo_->currentIndex() == 1 ? outputWidthSpin_->value() : outputHeightSpin_->value())
		/ lineSpacingSpin_->value())));
	h->showStatusMessage(QStringLiteral("SquiggleCam created: %1 × %2 mm, %3 lines, %4 osc/mm")
		.arg(outputWidthSpin_->value(), 0, 'f', 1)
		.arg(outputHeightSpin_->value(), 0, 'f', 1)
		.arg(lineCount)
		.arg(frequencySpin_->value(), 0, 'f', 1), 3000);
}

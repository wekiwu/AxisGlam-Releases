// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "soundwave_overlay.h"
#include "mainwindow.h"

#include <QPainterPath>
#include <QtMath>
#include <cstring>
#include <cmath>
#include <algorithm>

// ─── Construction ──────────────────────────────────────────────────────────

SoundwaveOverlay::SoundwaveOverlay(GeneratorOverlayHost *host,
								   QWidget *canvasContainer,
								   QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent)
{
	setPreviewDebounceMs(80);
}

// ─── Form ──────────────────────────────────────────────────────────────────

void SoundwaveOverlay::buildForm(QFormLayout *form)
{
	browseBtn_ = new QPushButton(QStringLiteral("Load WAV File\u2026"), this);
	form->addRow(QString(), browseBtn_);

	wavInfoLabel_ = new QLabel(QStringLiteral("No file loaded"), this);
	wavInfoLabel_->setWordWrap(true);
	wavInfoLabel_->setStyleSheet(
		QStringLiteral("color: rgba(255,255,255,0.55); font-size: 10px;"));
	form->addRow(QString(), wavInfoLabel_);

	widthSpin_ = new QDoubleSpinBox(this);
	widthSpin_->setRange(10.0, 1000.0);
	widthSpin_->setDecimals(1);
	widthSpin_->setSuffix(QStringLiteral(" mm"));
	widthSpin_->setToolTip(QStringLiteral("Engraved waveform width"));
	form->addRow(QStringLiteral("Width:"), widthSpin_);

	heightSpin_ = new QDoubleSpinBox(this);
	heightSpin_->setRange(2.0, 500.0);
	heightSpin_->setDecimals(1);
	heightSpin_->setSuffix(QStringLiteral(" mm"));
	heightSpin_->setToolTip(QStringLiteral("Engraved waveform height (peak amplitude)"));
	form->addRow(QStringLiteral("Height:"), heightSpin_);

	barCountSpin_ = new QSpinBox(this);
	barCountSpin_->setRange(16, 1024);
	barCountSpin_->setSingleStep(8);
	barCountSpin_->setToolTip(QStringLiteral("Number of amplitude bars or resolution of the outline"));
	form->addRow(QStringLiteral("Resolution:"), barCountSpin_);

	styleCombo_ = new QComboBox(this);
	styleCombo_->addItem(QStringLiteral("Bars"));
	styleCombo_->addItem(QStringLiteral("Outline"));
	styleCombo_->setToolTip(QStringLiteral(
		"Bars: individual vertical rectangles per amplitude sample.\n"
		"Outline: filled closed shape tracing the waveform envelope."));
	form->addRow(QStringLiteral("Style:"), styleCombo_);

	connect(browseBtn_, &QPushButton::clicked, this, &SoundwaveOverlay::onBrowseWav);

	auto sched = [this] { schedulePreviewUpdate(); };
	connect(widthSpin_,    qOverload<double>(&QDoubleSpinBox::valueChanged), this, sched);
	connect(heightSpin_,   qOverload<double>(&QDoubleSpinBox::valueChanged), this, sched);
	connect(barCountSpin_, qOverload<int>(&QSpinBox::valueChanged),          this, sched);
	connect(styleCombo_,   qOverload<int>(&QComboBox::currentIndexChanged),  this, sched);
}

// ─── Settings ──────────────────────────────────────────────────────────────

void SoundwaveOverlay::loadSettings(QSettings &s)
{
	const QString kb = settingsKeyBase();
	widthSpin_->setValue(s.value(kb + QStringLiteral("widthMm"),  100.0).toDouble());
	heightSpin_->setValue(s.value(kb + QStringLiteral("heightMm"), 20.0).toDouble());
	barCountSpin_->setValue(
		std::clamp(s.value(kb + QStringLiteral("barCount"), 128).toInt(), 16, 1024));
	styleCombo_->setCurrentIndex(
		std::clamp(s.value(kb + QStringLiteral("style"), 0).toInt(), 0, 1));

	const QString lastPath = s.value(kb + QStringLiteral("lastWavPath")).toString();
	if (!lastPath.isEmpty() && QFileInfo::exists(lastPath)) {
		QString err;
		if (loadWavIntoSamples(lastPath, err)) {
			wavPath_ = lastPath;
			const double dur = sampleRate_ > 0
				? static_cast<double>(samples_.size()) / sampleRate_
				: 0.0;
			wavInfoLabel_->setText(
				QStringLiteral("%1  |  %2s @ %3 Hz")
					.arg(QFileInfo(lastPath).fileName())
					.arg(dur, 0, 'f', 2)
					.arg(sampleRate_));
		}
	}
}

void SoundwaveOverlay::saveSettings(QSettings &s)
{
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("widthMm"),      widthSpin_->value());
	s.setValue(kb + QStringLiteral("heightMm"),     heightSpin_->value());
	s.setValue(kb + QStringLiteral("barCount"),     barCountSpin_->value());
	s.setValue(kb + QStringLiteral("style"),        styleCombo_->currentIndex());
	if (!wavPath_.isEmpty())
		s.setValue(kb + QStringLiteral("lastWavPath"), wavPath_);
}

// ─── WAV Loader ────────────────────────────────────────────────────────────

void SoundwaveOverlay::onBrowseWav()
{
	const QString startDir = wavPath_.isEmpty()
		? QStandardPaths::writableLocation(QStandardPaths::MusicLocation)
		: QFileInfo(wavPath_).absolutePath();

	const QString path = QFileDialog::getOpenFileName(
		this,
		QStringLiteral("Load Audio File"),
		startDir,
		QStringLiteral("WAV Audio (*.wav);;All Files (*.*)"));

	if (path.isEmpty()) return;

	QString err;
	if (!loadWavIntoSamples(path, err)) {
		wavInfoLabel_->setText(QStringLiteral("Error: %1").arg(err));
		return;
	}

	wavPath_ = path;
	const double dur = sampleRate_ > 0
		? static_cast<double>(samples_.size()) / sampleRate_
		: 0.0;
	wavInfoLabel_->setText(
		QStringLiteral("%1  |  %2s @ %3 Hz")
			.arg(QFileInfo(path).fileName())
			.arg(dur, 0, 'f', 2)
			.arg(sampleRate_));
	schedulePreviewUpdate();
}

bool SoundwaveOverlay::loadWavIntoSamples(const QString &path, QString &err)
{
	samples_.clear();
	sampleRate_ = 0;

	QFile f(path);
	if (!f.open(QIODevice::ReadOnly)) {
		err = QStringLiteral("Cannot open file.");
		return false;
	}

	QDataStream ds(&f);
	ds.setByteOrder(QDataStream::LittleEndian);

	// --- RIFF/WAVE header ---
	char id[4];
	if (ds.readRawData(id, 4) < 4 || memcmp(id, "RIFF", 4) != 0) {
		err = QStringLiteral("Not a RIFF file.");
		return false;
	}
	quint32 dummy; ds >> dummy; // file chunk size
	if (ds.readRawData(id, 4) < 4 || memcmp(id, "WAVE", 4) != 0) {
		err = QStringLiteral("Not a WAVE file.");
		return false;
	}

	quint16 audioFormat = 0, numChannels = 0, bitsPerSample = 0;
	quint32 sampleRate  = 0;
	bool    fmtFound    = false;
	QByteArray rawData;

	// --- Chunk scan ---
	while (!ds.atEnd()) {
		char chunkId[4];
		if (ds.readRawData(chunkId, 4) < 4) break;
		quint32 chunkSize = 0;
		ds >> chunkSize;

		if (memcmp(chunkId, "fmt ", 4) == 0) {
			quint32 byteRate;
			quint16 blockAlign;
			ds >> audioFormat >> numChannels >> sampleRate
			   >> byteRate >> blockAlign >> bitsPerSample;
			if (chunkSize > 16)
				ds.skipRawData(static_cast<int>(chunkSize) - 16);
			fmtFound = true;

		} else if (memcmp(chunkId, "data", 4) == 0) {
			rawData.resize(static_cast<int>(chunkSize));
			const int read = ds.readRawData(rawData.data(), static_cast<int>(chunkSize));
			if (read < static_cast<int>(chunkSize))
				rawData.resize(std::max(0, read));
			break; // data chunk first is all we need

		} else {
			// Unknown chunk — skip, respecting RIFF even-byte padding rule
			const int toSkip = static_cast<int>(chunkSize) + static_cast<int>(chunkSize & 1u);
			if (toSkip > 0) ds.skipRawData(toSkip);
		}
	}

	if (!fmtFound)  { err = QStringLiteral("No fmt chunk found.");    return false; }
	if (rawData.isEmpty()) { err = QStringLiteral("No audio data found."); return false; }
	if (numChannels == 0) { err = QStringLiteral("Invalid WAV: 0 channels."); return false; }
	if (audioFormat != 1 && audioFormat != 3) {
		err = QStringLiteral("Only PCM (int) and IEEE-float WAV supported.");
		return false;
	}

	const int bytesPerSample = std::max(1u, static_cast<unsigned>(bitsPerSample) / 8u);
	const int frameSize      = static_cast<int>(numChannels) * bytesPerSample;
	if (frameSize <= 0) { err = QStringLiteral("Invalid WAV frame size."); return false; }

	const int numFrames = rawData.size() / frameSize;
	if (numFrames == 0) { err = QStringLiteral("WAV contains no frames."); return false; }

	// --- Decode to normalised mono double ---
	const unsigned char *d = reinterpret_cast<const unsigned char *>(rawData.constData());
	samples_.reserve(numFrames);

	for (int i = 0; i < numFrames; ++i) {
		double sum = 0.0;
		for (int ch = 0; ch < static_cast<int>(numChannels); ++ch) {
			const unsigned char *p = d + i * frameSize + ch * bytesPerSample;
			double s = 0.0;

			if (audioFormat == 3) {
				// IEEE float
				if (bitsPerSample == 32) {
					float fv; memcpy(&fv, p, 4); s = static_cast<double>(fv);
				} else if (bitsPerSample == 64) {
					double dv; memcpy(&dv, p, 8); s = dv;
				}
			} else {
				// Linear PCM integer
				if (bitsPerSample == 8) {
					s = (static_cast<int>(p[0]) - 128) / 128.0;
				} else if (bitsPerSample == 16) {
					const qint16 v = static_cast<qint16>(
						static_cast<quint16>(p[0]) | (static_cast<quint16>(p[1]) << 8));
					s = v / 32768.0;
				} else if (bitsPerSample == 24) {
					qint32 v = static_cast<qint32>(
						static_cast<quint32>(p[0]) |
						(static_cast<quint32>(p[1]) << 8) |
						(static_cast<quint32>(p[2]) << 16));
					if (v & 0x800000) v -= 0x1000000; // sign extend
					s = v / 8388608.0;
				} else if (bitsPerSample == 32) {
					quint32 raw; memcpy(&raw, p, 4);
					s = static_cast<qint32>(raw) / 2147483648.0;
				}
			}
			sum += s;
		}
		samples_.push_back(sum / static_cast<double>(numChannels));
	}

	sampleRate_ = static_cast<int>(sampleRate);
	return true;
}

// ─── DSP Helpers ───────────────────────────────────────────────────────────

// Returns peak absolute amplitude in each of n equal-width windows.
// This produces the classic "Soundcloud-style" waveform envelope.
QVector<double> SoundwaveOverlay::downsample(const QVector<double> &src, int n)
{
	if (src.isEmpty() || n <= 0) return {};

	const int total = src.size();
	QVector<double> out;
	out.reserve(n);

	const double ratio = static_cast<double>(total) / n;
	for (int i = 0; i < n; ++i) {
		const int begin = static_cast<int>(i * ratio);
		const int end   = std::min(static_cast<int>((i + 1) * ratio), total);
		double peak = 0.0;
		for (int j = begin; j < end; ++j)
			peak = std::max(peak, std::abs(src[j]));
		out.push_back(peak);
	}
	return out;
}

// ─── Path Builders ─────────────────────────────────────────────────────────

// Bars: series of vertical rectangles symmetrically centred on the mid-line.
// Each bar width is 60% of the available cell so there is a small gap between bars.
QPainterPath SoundwaveOverlay::buildBarPath(const QVector<double> &amps, double w, double h)
{
	const int n = amps.size();
	if (n == 0) return {};

	const double step    = w / n;
	const double barW    = step * 0.60;
	const double halfH   = h * 0.5;
	const double centerY = halfH;
	const double minBarH = 0.15; // mm — keeps silence audible as a thin tick

	QPainterPath path;
	for (int i = 0; i < n; ++i) {
		const double amp  = std::clamp(amps[i], 0.0, 1.0);
		const double barH = std::max(minBarH, amp * h);
		const double x    = i * step + (step - barW) * 0.5;
		const double y    = centerY - barH * 0.5;
		path.addRect(QRectF(x, y, barW, barH));
	}
	return path;
}

// Outline: closed envelope path — upper contour left-to-right, lower mirror right-to-left.
// Ideal as a filled engrave or as scanned infill.
QPainterPath SoundwaveOverlay::buildLinePath(const QVector<double> &amps, double w, double h)
{
	const int n = amps.size();
	if (n == 0) return {};

	const double step    = w / n;
	const double halfH   = h * 0.5;
	const double centerY = halfH;
	const double minAmp  = 0.03; // 3% floor so outline never fully collapses

	QPainterPath path;

	// Upper edge: left → right
	for (int i = 0; i < n; ++i) {
		const double amp = std::max(minAmp, std::clamp(amps[i], 0.0, 1.0));
		const double x   = (i + 0.5) * step;
		const double y   = centerY - amp * halfH;
		if (i == 0) path.moveTo(x, y);
		else        path.lineTo(x, y);
	}

	// Lower edge: right → left (mirror)
	for (int i = n - 1; i >= 0; --i) {
		const double amp = std::max(minAmp, std::clamp(amps[i], 0.0, 1.0));
		const double x   = (i + 0.5) * step;
		const double y   = centerY + amp * halfH;
		path.lineTo(x, y);
	}

	path.closeSubpath();
	return path;
}

// ─── Preview ───────────────────────────────────────────────────────────────

QVector<QPainterPath> SoundwaveOverlay::generatePreviewPaths()
{
	if (samples_.isEmpty()) return {};

	const int    n   = barCountSpin_->value();
	const double w   = widthSpin_->value();
	const double h   = heightSpin_->value();

	const QVector<double> ds = downsample(samples_, n);
	QPainterPath local = (styleCombo_->currentIndex() == 0)
		? buildBarPath(ds, w, h)
		: buildLinePath(ds, w, h);

	if (local.isEmpty()) return {};

	const QRectF wa = host()->hostWorkAreaRect();
	QTransform t;
	t.translate(wa.left() + (wa.width()  - w) * 0.5,
				wa.top()  + (wa.height() - h) * 0.5);
	return {t.map(local)};
}

// ─── Commit ────────────────────────────────────────────────────────────────

void SoundwaveOverlay::commitToCanvas()
{
	auto *h = host();
	if (!h->hasStructuredDoc() || samples_.isEmpty()) return;

	const int    n  = barCountSpin_->value();
	const double w  = widthSpin_->value();
	const double hh = heightSpin_->value();

	const QVector<double> ds = downsample(samples_, n);
	QPainterPath local = (styleCombo_->currentIndex() == 0)
		? buildBarPath(ds, w, hh)
		: buildLinePath(ds, w, hh);

	if (local.isEmpty()) return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after  = before;

	const QVector<int> layers = h->ensureGenLayers(after, 1, QStringLiteral("Soundwave"));
	const int   layerIdx   = layers.isEmpty() ? 0 : layers[0];
	const QColor layerColor = after.layers[layerIdx].color;

	const QRectF   wa    = h->hostWorkAreaRect();
	const QPointF  delta(wa.left() + (wa.width()  - w)  * 0.5,
						 wa.top()  + (wa.height() - hh) * 0.5);

	laserapp::SvgShape shape;
	shape.type              = laserapp::SvgShapeType::Path;
	shape.path              = local;
	shape.translate         = delta;
	shape.layerIndex        = layerIdx;
	shape.style.stroke      = layerColor;
	shape.style.strokeWidth = 0.0;
	shape.style.fillNone    = false;
	shape.style.fill        = layerColor;
	shape.outputEnabled     = true;

	QVector<int> newIndices;
	newIndices.push_back(after.shapes.size());
	after.shapes.push_back(std::move(shape));

	h->pushGeneratorCommand(
		QStringLiteral("Generate Soundwave"), before, after, newIndices);

	h->showStatusMessage(
		QStringLiteral("Soundwave engraved: %1 bars, %2 \u00d7 %3 mm — \"%4\"")
			.arg(n)
			.arg(w,  0, 'f', 1)
			.arg(hh, 0, 'f', 1)
			.arg(QFileInfo(wavPath_).fileName()),
		4000);
}

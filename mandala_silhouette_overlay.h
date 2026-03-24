// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QFutureWatcher>
#include <QImage>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>

#include <atomic>

/**
 * @brief Generator overlay that fills an image silhouette with mandala patterns.
 *
 * The user loads a source image; its silhouette is extracted by luminance
 * thresholding. Mandala geometry (concentric rings of radially-symmetric motifs)
 * is then generated and clipped to the silhouette interior by rasterisation
 * masking, re-vectorized, and output as laser-ready paths.
 *
 * Output layers:
 *  - Layer 0  Mandala infill paths (clipped to silhouette)
 *  - Layer 1  Silhouette outline (cut boundary) — optional
 *
 * Options:
 *  - Image file
 *  - Silhouette threshold          0–255
 *  - Invert silhouette
 *  - Output size (mm)
 *  - Mandala: symmetry order, ring count, detail level, seed
 *  - Stroke weight (line thickness multiplier 0.5–3×)
 *  - Include silhouette outline as separate cut layer
 */
class MandalaSilhouetteOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit MandalaSilhouetteOverlay(GeneratorOverlayHost *host,
	                                  QWidget *canvasContainer,
	                                  QWidget *parent = nullptr);
	~MandalaSilhouetteOverlay() override;

	/// All tunable parameters, captured on the UI thread before async computation.
	struct Params {
		QImage  image;
		int     threshold      = 128;
		bool    invertSil      = false;
		double  sizeMm         = 150.0;
		int     symmetry       = 8;
		int     ringCount      = 6;
		int     detail         = 3;
		int     seed           = 7777;
		double  strokeWeight   = 1.0;   ///< line thickness multiplier 0.5–3×
		bool    includeOutline = true;
		double  mmPerUnit      = 1.0;
		QRectF  workArea;
	};

protected:
	QString generatorTitle()   const override { return QStringLiteral("MANDALA SILHOUETTE"); }
	QString settingsKeyBase()  const override { return QStringLiteral("Generators/MandalaSilhouette/"); }
	int     overlayWidth()     const override { return 310; }
	int     overlayMaxHeight() const override { return 710; }
	QColor  accentColor()      const override { return QColor(200, 80, 200); }

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s)   override;
	void saveSettings(QSettings &s)   override;

	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas()              override;
	void updateLivePreview()           override;

	QVector<QColor> previewColors() const override;
	bool previewFill()              const override { return false; }

private slots:
	void onPreviewReady();

private:
	// ── Widgets ──────────────────────────────────────────────────────────
	QPushButton    *chooseImageBtn_      = nullptr;
	QLabel         *imageNameLabel_      = nullptr;
	QSpinBox       *thresholdSpin_       = nullptr;
	QCheckBox      *invertSilCheck_      = nullptr;
	QDoubleSpinBox *sizeSpin_            = nullptr;
	QSpinBox       *symmetrySpin_        = nullptr;
	QSpinBox       *ringCountSpin_       = nullptr;
	QSpinBox       *detailSpin_          = nullptr;
	QSpinBox       *seedSpin_            = nullptr;
	QDoubleSpinBox *strokeWeightSpin_    = nullptr;  ///< line thickness multiplier
	QCheckBox      *includeOutlineCheck_ = nullptr;
	QLabel         *statusLabel_         = nullptr;  ///< generation state feedback

	// ── State ─────────────────────────────────────────────────────────────
	QImage  sourceImage_;
	QString imagePath_;

	// ── Async preview ─────────────────────────────────────────────────────
	QFutureWatcher<QVector<QPainterPath>> *previewWatcher_ = nullptr;
	QSharedPointer<std::atomic<bool>>      cancelFlag_;

	// ── Internal helpers ─────────────────────────────────────────────────
	Params snapshotParams() const;

	static QPainterPath buildMandalaPath(const Params &p, double cx, double cy,
	                                     double radius);
	static QPainterPath extractSilhouette(const QImage &src, int rasterSize,
	                                      int threshold, bool invert);
	static QVector<QPainterPath> computePaths(const Params &p,
	                                          const std::atomic<bool> *cancel = nullptr);
};

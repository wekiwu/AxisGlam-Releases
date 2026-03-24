// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFutureWatcher>
#include <QImage>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>

#include <atomic>

/**
 * @brief Generator overlay that converts a photo into stacked laser-cut wall art layers.
 *
 * The image is sliced into N depth bands (by luminance, colour clusters, or equalized
 * brightness quantiles) and each band's contour is vectorized to its own document layer —
 * ready to cut from stacked sheets of material to produce a 3-D shadow-box / layered
 * wall-art piece.
 *
 * Options:
 *  - Layer count        2–20
 *  - Method             Luminance Depth / Color Clusters / Brightness Bands (EQ)
 *  - Seed               k-means initialisation seed (Color Clusters method only)
 *  - Invert depth       swap near ↔ far
 *  - Boundary           Circle / Rectangle / None
 *  - Output size (mm)
 *  - Contour simplify level  0–3
 *  - Minimum fragment area filter (at 512 px working resolution)
 *  - Smooth contours (Bézier fitting)
 *  - Outer border path
 */
class LayeredWallArtOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit LayeredWallArtOverlay(GeneratorOverlayHost *host,
	                               QWidget *canvasContainer,
	                               QWidget *parent = nullptr);
	~LayeredWallArtOverlay() override;

	/// All tunable parameters, captured on the UI thread before async computation.
	struct Params {
		QImage       image;
		int          layerCount  = 5;
		int          method      = 0;      // 0=Luminance, 1=ColorClusters, 2=BrightnessBands
		bool         invert      = false;
		int          boundary    = 0;      // 0=Circle, 1=Rectangle, 2=None
		double       sizeMm      = 200.0;
		int          simplify    = 2;
		int          minArea     = 20;
		bool         smooth      = true;
		bool         outerBorder = true;
		unsigned int seed        = 12345u;
		double       mmPerUnit   = 1.0;
		QRectF       workArea;
	};

protected:
	QString generatorTitle()   const override { return QStringLiteral("LAYERED WALL ART"); }
	QString settingsKeyBase()  const override { return QStringLiteral("Generators/LayeredWallArt/"); }
	int     overlayWidth()     const override { return 310; }
	int     overlayMaxHeight() const override { return 710; }
	QColor  accentColor()      const override { return QColor(255, 140, 60); }

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s)   override;
	void saveSettings(QSettings &s)   override;

	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas()              override;
	void updateLivePreview()           override;

	QVector<QColor> previewColors()  const override;
	bool previewFill()               const override { return false; } // per-layer outlines

private slots:
	void onPreviewReady();

private:
	// ── Widgets ──────────────────────────────────────────────────────────
	QPushButton    *chooseImageBtn_    = nullptr;
	QLabel         *imageNameLabel_    = nullptr;
	QComboBox      *methodCombo_       = nullptr;
	QSpinBox       *layerCountSpin_    = nullptr;
	QSpinBox       *seedSpin_          = nullptr;  ///< k-means seed (Color Clusters)
	QCheckBox      *invertCheck_       = nullptr;
	QComboBox      *boundaryCombo_     = nullptr;
	QDoubleSpinBox *sizeSpin_          = nullptr;
	QSpinBox       *simplifyLevelSpin_ = nullptr;
	QSpinBox       *minAreaSpin_       = nullptr;
	QCheckBox      *smoothCheck_       = nullptr;
	QCheckBox      *outerBorderCheck_  = nullptr;
	QLabel         *statusLabel_       = nullptr;  ///< generation state feedback

	// ── State ─────────────────────────────────────────────────────────────
	QImage  sourceImage_;
	QString imagePath_;

	// ── Async preview ─────────────────────────────────────────────────────
	QFutureWatcher<QVector<QPainterPath>> *previewWatcher_ = nullptr;
	QSharedPointer<std::atomic<bool>>      cancelFlag_;

	// ── Internal helpers ─────────────────────────────────────────────────
	Params snapshotParams() const;

	static QVector<QImage>       sliceByLuminance      (const QImage &gray, int n);
	static QVector<QImage>       sliceByColorClusters  (const QImage &src,  int n,
	                                                    unsigned int seed);
	static QVector<QImage>       sliceByBrightnessBands(const QImage &src,  int n);
	static QPainterPath          clipToBoundary        (const QPainterPath &path,
	                                                    const QSizeF &imgSizePx,
	                                                    int boundaryMode);
	static QVector<QPainterPath> computePaths          (const Params &p,
	                                                    const std::atomic<bool> *cancel = nullptr);
};

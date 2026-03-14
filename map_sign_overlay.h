// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"
#include "map_sign_generator.h"

#include <QNetworkAccessManager>

class QDoubleSpinBox;
class QSpinBox;
class QLineEdit;
class QComboBox;
class QCheckBox;
class QPushButton;
class QLabel;
class QToolButton;

/**
 * @brief Inline map tile preview widget (OpenStreetMap).
 *
 * Renders cached 256x256 OSM tiles with pan/zoom. Reports visible bbox
 * changes via onViewChanged callback.
 */
class OverlayMapTileView : public QWidget {
public:
	explicit OverlayMapTileView(QWidget *parent);

	void setOnViewChanged(std::function<void(double, double, double, double)> cb);
	void setLinkBBox(bool enabled);
	void setBBox(double south, double west, double north, double east);
	void setCenterZoom(double lat, double lon, int zoom);

protected:
	void paintEvent(QPaintEvent *event) override;
	void wheelEvent(QWheelEvent *event) override;
	void mousePressEvent(QMouseEvent *event) override;
	void mouseMoveEvent(QMouseEvent *event) override;
	void mouseReleaseEvent(QMouseEvent *event) override;

private:
	void fetchTile(int x, int y);
	void emitBBox();

	QNetworkAccessManager *nam_ = nullptr;
	QHash<QString, QPixmap> tileCache_;
	QSet<QString> pending_;
	double centerLat_ = 0.0;
	double centerLon_ = 0.0;
	int zoom_ = 12;
	bool linkBBox_ = true;
	bool internalUpdate_ = false;
	bool panning_ = false;
	QPoint lastPos_;
	std::function<void(double, double, double, double)> onViewChanged_;
	static constexpr int minZoom_ = 4;
	static constexpr int maxZoom_ = 18;
};

/**
 * @brief Canvas overlay for the map sign generator.
 *
 * Fetches OpenStreetMap vector data from Overpass API and generates
 * native shapes for roads, water, and parks. Wider overlay (480px)
 * with embedded interactive map tile preview.
 *
 * Unlike simpler generators, preview requires an explicit "Fetch Map"
 * button click to download map data before preview can be shown.
 */
class MapSignOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit MapSignOverlay(GeneratorOverlayHost *host,
							QWidget *canvasContainer,
							QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("MAP SIGN"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/MapSign/"); }
	int overlayWidth() const override { return 420; }
	int overlayMaxHeight() const override { return 700; }
	QColor accentColor() const override { return QColor(60, 140, 80); }

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

	void updateLivePreview() override;

private slots:
	void onFetchClicked();
	void onGeocodeClicked();

private:
	laserapp::mapsign::Params buildParams() const;
	void updatePreviewFromResult();

	// Cached fetch result
	std::optional<laserapp::mapsign::Result> fetchedResult_;
	QByteArray lastJson_;

	// Network
	QNetworkAccessManager *nam_ = nullptr;

	// Widgets
	QLineEdit *queryEdit_ = nullptr;
	QPushButton *geocodeBtn_ = nullptr;
	QDoubleSpinBox *southSpin_ = nullptr;
	QDoubleSpinBox *westSpin_ = nullptr;
	QDoubleSpinBox *northSpin_ = nullptr;
	QDoubleSpinBox *eastSpin_ = nullptr;
	OverlayMapTileView *mapView_ = nullptr;
	QDoubleSpinBox *wSpin_ = nullptr;
	QDoubleSpinBox *hSpin_ = nullptr;
	QDoubleSpinBox *marginSpin_ = nullptr;
	QCheckBox *roadsCheck_ = nullptr;
	QCheckBox *roadsPiecesCheck_ = nullptr;
	QCheckBox *waterCheck_ = nullptr;
	QCheckBox *parksCheck_ = nullptr;
	QComboBox *roadDetailCombo_ = nullptr;
	QDoubleSpinBox *roadStrokeSpin_ = nullptr;
	QDoubleSpinBox *waterStrokeSpin_ = nullptr;
	QSpinBox *panelColsSpin_ = nullptr;
	QSpinBox *panelRowsSpin_ = nullptr;
	QDoubleSpinBox *panelGapSpin_ = nullptr;
	QCheckBox *basePlateCheck_ = nullptr;
	QCheckBox *alignHolesCheck_ = nullptr;
	QDoubleSpinBox *alignHoleDiaSpin_ = nullptr;
	QDoubleSpinBox *alignHoleInsetSpin_ = nullptr;
	QCheckBox *borderCheck_ = nullptr;
	QCheckBox *attribCheck_ = nullptr;
	QComboBox *overpassProviderCombo_ = nullptr;
	QPushButton *fetchBtn_ = nullptr;
	QLabel *statusLabel_ = nullptr;
};

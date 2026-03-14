// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "map_sign_overlay.h"
#include "mainwindow.h"
#include "map_helpers.h"
#include "network_helpers.h"
#include "map_sign_generator.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QToolButton>
#include <QPainter>
#include <QWheelEvent>
#include <QMouseEvent>
#include <QNetworkReply>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QApplication>

#include <cmath>

// ═══════════════════════════════════════════════════════════════════════════
// OverlayMapTileView implementation
// ═══════════════════════════════════════════════════════════════════════════

OverlayMapTileView::OverlayMapTileView(QWidget *parent)
	: QWidget(parent), nam_(new QNetworkAccessManager(this)) {
	setMinimumHeight(160);
	setMouseTracking(true);
}

void OverlayMapTileView::setOnViewChanged(std::function<void(double, double, double, double)> cb) {
	onViewChanged_ = std::move(cb);
}

void OverlayMapTileView::setLinkBBox(bool enabled) { linkBBox_ = enabled; }

void OverlayMapTileView::setBBox(double south, double west, double north, double east) {
	if (internalUpdate_) return;
	centerLat_ = clampLat(0.5 * (south + north));
	centerLon_ = wrapLon(0.5 * (west + east));
	// Approximate zoom to fit.
	const double spanLat = std::max(1e-9, north - south);
	const double latRad = clampLat(0.5 * spanLat) * M_PI / 180.0;
	const double m = std::log(std::tan(M_PI / 4.0 + latRad / 2.0));
	const double worldPx = 256.0 * std::pow(2.0, maxZoom_);
	const double spanPxAtMax = (std::abs(m) * worldPx / M_PI) * 2.0;
	const int h = std::max(1, height());
	const double scale = double(h) / std::max(1.0, spanPxAtMax);
	zoom_ = std::clamp(int(std::round(std::log2(scale) + maxZoom_)), minZoom_, maxZoom_);
	update();
}

void OverlayMapTileView::setCenterZoom(double lat, double lon, int zoom) {
	centerLat_ = clampLat(lat);
	centerLon_ = wrapLon(lon);
	zoom_ = std::clamp(zoom, minZoom_, maxZoom_);
	update();
	emitBBox();
}

void OverlayMapTileView::paintEvent(QPaintEvent *) {
	QPainter p(this);
	p.fillRect(rect(), QColor(20, 22, 26));
	const int tileSize = 256;
	const double n = std::pow(2.0, zoom_);
	const QPointF centerPx = latLonToPixel(centerLat_, centerLon_, zoom_);
	const QPointF topLeft = centerPx - QPointF(width() * 0.5, height() * 0.5);
	const QPointF bottomRight = centerPx + QPointF(width() * 0.5, height() * 0.5);
	const int x0 = int(std::floor(topLeft.x() / tileSize));
	const int y0 = int(std::floor(topLeft.y() / tileSize));
	const int x1 = int(std::floor(bottomRight.x() / tileSize));
	const int y1 = int(std::floor(bottomRight.y() / tileSize));
	for (int ty = y0; ty <= y1; ++ty) {
		if (ty < 0 || ty >= int(n)) continue;
		for (int tx = x0; tx <= x1; ++tx) {
			const int wrappedX = ((tx % int(n)) + int(n)) % int(n);
			const QString key = QStringLiteral("%1/%2/%3").arg(zoom_).arg(wrappedX).arg(ty);
			QPixmap pm;
			if (tileCache_.contains(key)) {
				pm = tileCache_.value(key);
			} else if (!pending_.contains(key)) {
				fetchTile(wrappedX, ty);
				pending_.insert(key);
			}
			const int px = int(std::round(double(tx) * tileSize - topLeft.x()));
			const int py = int(std::round(double(ty) * tileSize - topLeft.y()));
			if (!pm.isNull()) {
				p.drawPixmap(px, py, tileSize, tileSize, pm);
			} else {
				p.fillRect(QRect(px, py, tileSize, tileSize), QColor(32, 35, 40));
				p.setPen(QColor(45, 48, 55));
				p.drawRect(px, py, tileSize, tileSize);
			}
		}
	}
	p.setPen(QPen(QColor(220, 220, 220, 180), 1));
	p.drawLine(width() / 2 - 8, height() / 2, width() / 2 + 8, height() / 2);
	p.drawLine(width() / 2, height() / 2 - 8, width() / 2, height() / 2 + 8);
}

void OverlayMapTileView::wheelEvent(QWheelEvent *e) {
	const int delta = e->angleDelta().y();
	if (delta == 0) return;
	const int newZoom = std::clamp(zoom_ + (delta > 0 ? 1 : -1), minZoom_, maxZoom_);
	if (newZoom == zoom_) return;
	const QPointF bp = [&]() {
		const QPointF cp = latLonToPixel(centerLat_, centerLon_, zoom_);
		const QPointF tl = cp - QPointF(width() * 0.5, height() * 0.5);
		return pixelToLatLon(tl + e->position(), zoom_);
	}();
	zoom_ = newZoom;
	const QPointF ap = [&]() {
		const QPointF cp = latLonToPixel(centerLat_, centerLon_, zoom_);
		const QPointF tl = cp - QPointF(width() * 0.5, height() * 0.5);
		return pixelToLatLon(tl + e->position(), zoom_);
	}();
	centerLat_ = clampLat(centerLat_ + (bp.y() - ap.y()));
	centerLon_ = wrapLon(centerLon_ + (bp.x() - ap.x()));
	update();
	emitBBox();
	e->accept();
}

void OverlayMapTileView::mousePressEvent(QMouseEvent *e) {
	if (e->button() == Qt::LeftButton) {
		panning_ = true;
		lastPos_ = e->pos();
		setCursor(Qt::ClosedHandCursor);
	}
}

void OverlayMapTileView::mouseMoveEvent(QMouseEvent *e) {
	if (!panning_) return;
	const QPoint delta = e->pos() - lastPos_;
	lastPos_ = e->pos();
	const QPointF centerPx = latLonToPixel(centerLat_, centerLon_, zoom_);
	const QPointF ll = pixelToLatLon(centerPx - QPointF(delta.x(), delta.y()), zoom_);
	centerLat_ = clampLat(ll.y());
	centerLon_ = wrapLon(ll.x());
	update();
	emitBBox();
}

void OverlayMapTileView::mouseReleaseEvent(QMouseEvent *e) {
	if (e->button() == Qt::LeftButton) {
		panning_ = false;
		unsetCursor();
	}
}

void OverlayMapTileView::fetchTile(int x, int y) {
	const QString key = QStringLiteral("%1/%2/%3").arg(zoom_).arg(x).arg(y);
	const QUrl url(QStringLiteral("https://tile.openstreetmap.org/%1/%2/%3.png").arg(zoom_).arg(x).arg(y));
	QNetworkRequest req(url);
	req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("AxisGlam/1.0"));
	QNetworkReply *reply = nam_->get(req);
	connect(reply, &QNetworkReply::finished, this, [this, reply, key]() {
		pending_.remove(key);
		QPixmap pm;
		if (reply->error() == QNetworkReply::NoError)
			pm.loadFromData(reply->readAll());
		if (!pm.isNull())
			tileCache_.insert(key, pm);
		reply->deleteLater();
		update();
	});
}

void OverlayMapTileView::emitBBox() {
	if (!linkBBox_ || !onViewChanged_) return;
	internalUpdate_ = true;
	const QPointF centerPx = latLonToPixel(centerLat_, centerLon_, zoom_);
	const QPointF topLeft = centerPx - QPointF(width() * 0.5, height() * 0.5);
	const QPointF bottomRight = centerPx + QPointF(width() * 0.5, height() * 0.5);
	const QPointF llTL = pixelToLatLon(topLeft, zoom_);
	const QPointF llBR = pixelToLatLon(bottomRight, zoom_);
	onViewChanged_(clampLat(llBR.y()), wrapLon(llTL.x()), clampLat(llTL.y()), wrapLon(llBR.x()));
	internalUpdate_ = false;
}

// ═══════════════════════════════════════════════════════════════════════════
// MapSignOverlay implementation
// ═══════════════════════════════════════════════════════════════════════════

MapSignOverlay::MapSignOverlay(GeneratorOverlayHost *host,
							   QWidget *canvasContainer,
							   QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent)
	, nam_(new QNetworkAccessManager(this)) {}

// ─── Form ──────────────────────────────────────────────────────────────────

void MapSignOverlay::buildForm(QFormLayout *form) {
	auto *note = new QLabel(QStringLiteral(
		"Fetch OpenStreetMap vectors (roads/water/parks)\n"
		"and generate native shapes + layers."), this);
	note->setWordWrap(true);
	note->setStyleSheet(QStringLiteral("color: rgba(255,255,255,0.6); font-size: 10px;"));
	form->addRow(note);

	// ── Location search ──
	queryEdit_ = new QLineEdit(this);
	queryEdit_->setPlaceholderText(QStringLiteral("Search location..."));
	geocodeBtn_ = new QPushButton(QStringLiteral("Lookup"), this);
	auto *searchRow = new QHBoxLayout();
	searchRow->addWidget(queryEdit_, 1);
	searchRow->addWidget(geocodeBtn_);
	form->addRow(searchRow);

	connect(geocodeBtn_, &QPushButton::clicked, this, &MapSignOverlay::onGeocodeClicked);
	connect(queryEdit_, &QLineEdit::returnPressed, this, &MapSignOverlay::onGeocodeClicked);

	// ── Bbox spinboxes ──
	southSpin_ = new QDoubleSpinBox(this);
	southSpin_->setRange(-90.0, 90.0); southSpin_->setDecimals(6); southSpin_->setSingleStep(0.0005);
	form->addRow(QStringLiteral("South:"), southSpin_);

	westSpin_ = new QDoubleSpinBox(this);
	westSpin_->setRange(-180.0, 180.0); westSpin_->setDecimals(6); westSpin_->setSingleStep(0.0005);
	form->addRow(QStringLiteral("West:"), westSpin_);

	northSpin_ = new QDoubleSpinBox(this);
	northSpin_->setRange(-90.0, 90.0); northSpin_->setDecimals(6); northSpin_->setSingleStep(0.0005);
	form->addRow(QStringLiteral("North:"), northSpin_);

	eastSpin_ = new QDoubleSpinBox(this);
	eastSpin_->setRange(-180.0, 180.0); eastSpin_->setDecimals(6); eastSpin_->setSingleStep(0.0005);
	form->addRow(QStringLiteral("East:"), eastSpin_);

	// ── Map tile view ──
	mapView_ = new OverlayMapTileView(this);
	mapView_->setMinimumHeight(160);
	mapView_->setMaximumHeight(200);
	form->addRow(mapView_);

	mapView_->setOnViewChanged([this](double south, double west, double north, double east) {
		southSpin_->setValue(south);
		westSpin_->setValue(west);
		northSpin_->setValue(north);
		eastSpin_->setValue(east);
	});

	auto syncMapFromSpins = [this] {
		mapView_->setBBox(southSpin_->value(), westSpin_->value(),
						  northSpin_->value(), eastSpin_->value());
	};
	connect(southSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, syncMapFromSpins);
	connect(westSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, syncMapFromSpins);
	connect(northSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, syncMapFromSpins);
	connect(eastSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, syncMapFromSpins);

	// ── Output size ──
	wSpin_ = new QDoubleSpinBox(this);
	wSpin_->setRange(10.0, 5000.0); wSpin_->setDecimals(1); wSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Width:"), wSpin_);

	hSpin_ = new QDoubleSpinBox(this);
	hSpin_->setRange(10.0, 5000.0); hSpin_->setDecimals(1); hSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Height:"), hSpin_);

	marginSpin_ = new QDoubleSpinBox(this);
	marginSpin_->setRange(0.0, 500.0); marginSpin_->setDecimals(1); marginSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Margin:"), marginSpin_);

	// ── Features ──
	roadsCheck_ = new QCheckBox(QStringLiteral("Roads"), this);
	form->addRow(roadsCheck_);

	roadsPiecesCheck_ = new QCheckBox(QStringLiteral("Roads as cut pieces"), this);
	form->addRow(roadsPiecesCheck_);

	waterCheck_ = new QCheckBox(QStringLiteral("Water"), this);
	form->addRow(waterCheck_);

	parksCheck_ = new QCheckBox(QStringLiteral("Parks"), this);
	form->addRow(parksCheck_);

	roadDetailCombo_ = new QComboBox(this);
	roadDetailCombo_->addItem(QStringLiteral("Major roads"));
	roadDetailCombo_->addItem(QStringLiteral("City roads"));
	roadDetailCombo_->addItem(QStringLiteral("Neighborhood"));
	roadDetailCombo_->addItem(QStringLiteral("All ways"));
	form->addRow(QStringLiteral("Road detail:"), roadDetailCombo_);

	roadStrokeSpin_ = new QDoubleSpinBox(this);
	roadStrokeSpin_->setRange(0.05, 5.0); roadStrokeSpin_->setDecimals(3);
	roadStrokeSpin_->setSingleStep(0.05); roadStrokeSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Road width:"), roadStrokeSpin_);

	waterStrokeSpin_ = new QDoubleSpinBox(this);
	waterStrokeSpin_->setRange(0.05, 5.0); waterStrokeSpin_->setDecimals(3);
	waterStrokeSpin_->setSingleStep(0.05); waterStrokeSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Water width:"), waterStrokeSpin_);

	// ── Panelization ──
	panelColsSpin_ = new QSpinBox(this);
	panelColsSpin_->setRange(1, 32);
	form->addRow(QStringLiteral("Panel cols:"), panelColsSpin_);

	panelRowsSpin_ = new QSpinBox(this);
	panelRowsSpin_->setRange(1, 32);
	form->addRow(QStringLiteral("Panel rows:"), panelRowsSpin_);

	panelGapSpin_ = new QDoubleSpinBox(this);
	panelGapSpin_->setRange(0.0, 200.0); panelGapSpin_->setDecimals(1); panelGapSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Panel gap:"), panelGapSpin_);

	// ── Options ──
	basePlateCheck_ = new QCheckBox(QStringLiteral("Base plate (engrave fill)"), this);
	form->addRow(basePlateCheck_);

	alignHolesCheck_ = new QCheckBox(QStringLiteral("Alignment holes"), this);
	form->addRow(alignHolesCheck_);

	alignHoleDiaSpin_ = new QDoubleSpinBox(this);
	alignHoleDiaSpin_->setRange(0.5, 50.0); alignHoleDiaSpin_->setDecimals(1); alignHoleDiaSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Hole dia:"), alignHoleDiaSpin_);

	alignHoleInsetSpin_ = new QDoubleSpinBox(this);
	alignHoleInsetSpin_->setRange(0.0, 200.0); alignHoleInsetSpin_->setDecimals(1); alignHoleInsetSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Hole inset:"), alignHoleInsetSpin_);

	borderCheck_ = new QCheckBox(QStringLiteral("Border cut rectangle"), this);
	form->addRow(borderCheck_);

	attribCheck_ = new QCheckBox(QStringLiteral("OSM attribution"), this);
	form->addRow(attribCheck_);

	// ── Provider ──
	overpassProviderCombo_ = new QComboBox(this);
	overpassProviderCombo_->addItem(QStringLiteral("Overpass.de"));
	overpassProviderCombo_->addItem(QStringLiteral("Kumi"));
	overpassProviderCombo_->addItem(QStringLiteral("NCHC"));
	form->addRow(QStringLiteral("API:"), overpassProviderCombo_);

	// ── Fetch button ──
	fetchBtn_ = new QPushButton(QStringLiteral("Fetch Map Data"), this);
	fetchBtn_->setStyleSheet(QStringLiteral(
		"QPushButton { background: rgba(60,140,80,0.8); color: white; "
		"border: 1px solid rgba(60,140,80,0.5); border-radius: 4px; padding: 6px 12px; }"
		"QPushButton:hover { background: rgba(70,160,90,0.9); }"));
	form->addRow(fetchBtn_);

	connect(fetchBtn_, &QPushButton::clicked, this, &MapSignOverlay::onFetchClicked);

	// ── Status ──
	statusLabel_ = new QLabel(QStringLiteral("Ready."), this);
	statusLabel_->setWordWrap(true);
	statusLabel_->setStyleSheet(QStringLiteral("color: rgba(255,255,255,0.55); font-size: 10px;"));
	form->addRow(statusLabel_);
}

// ─── Settings ──────────────────────────────────────────────────────────────

void MapSignOverlay::loadSettings(QSettings &s) {
	southSpin_->setValue(s.value(QStringLiteral("south"), 48.8530).toDouble());
	westSpin_->setValue(s.value(QStringLiteral("west"), 2.3300).toDouble());
	northSpin_->setValue(s.value(QStringLiteral("north"), 48.8710).toDouble());
	eastSpin_->setValue(s.value(QStringLiteral("east"), 2.3600).toDouble());
	wSpin_->setValue(s.value(QStringLiteral("widthMm"), 300.0).toDouble());
	hSpin_->setValue(s.value(QStringLiteral("heightMm"), 200.0).toDouble());
	marginSpin_->setValue(s.value(QStringLiteral("marginMm"), 8.0).toDouble());
	roadsCheck_->setChecked(s.value(QStringLiteral("roads"), true).toBool());
	roadsPiecesCheck_->setChecked(s.value(QStringLiteral("roadsPieces"), false).toBool());
	waterCheck_->setChecked(s.value(QStringLiteral("water"), true).toBool());
	parksCheck_->setChecked(s.value(QStringLiteral("parks"), false).toBool());
	roadDetailCombo_->setCurrentIndex(s.value(QStringLiteral("roadDetail"), 1).toInt());
	roadStrokeSpin_->setValue(s.value(QStringLiteral("roadStrokeMm"), 0.25).toDouble());
	waterStrokeSpin_->setValue(s.value(QStringLiteral("waterStrokeMm"), 0.35).toDouble());
	panelColsSpin_->setValue(s.value(QStringLiteral("panelCols"), 1).toInt());
	panelRowsSpin_->setValue(s.value(QStringLiteral("panelRows"), 1).toInt());
	panelGapSpin_->setValue(s.value(QStringLiteral("panelGapMm"), 8.0).toDouble());
	basePlateCheck_->setChecked(s.value(QStringLiteral("basePlate"), false).toBool());
	alignHolesCheck_->setChecked(s.value(QStringLiteral("alignHoles"), false).toBool());
	alignHoleDiaSpin_->setValue(s.value(QStringLiteral("holeDiaMm"), 3.0).toDouble());
	alignHoleInsetSpin_->setValue(s.value(QStringLiteral("holeInsetMm"), 8.0).toDouble());
	borderCheck_->setChecked(s.value(QStringLiteral("border"), true).toBool());
	attribCheck_->setChecked(s.value(QStringLiteral("attrib"), true).toBool());
	overpassProviderCombo_->setCurrentIndex(s.value(QStringLiteral("overpassProvider"), 0).toInt());

	mapView_->setBBox(southSpin_->value(), westSpin_->value(),
					  northSpin_->value(), eastSpin_->value());
}

void MapSignOverlay::saveSettings(QSettings &s) {
	s.setValue(QStringLiteral("south"), southSpin_->value());
	s.setValue(QStringLiteral("west"), westSpin_->value());
	s.setValue(QStringLiteral("north"), northSpin_->value());
	s.setValue(QStringLiteral("east"), eastSpin_->value());
	s.setValue(QStringLiteral("widthMm"), wSpin_->value());
	s.setValue(QStringLiteral("heightMm"), hSpin_->value());
	s.setValue(QStringLiteral("marginMm"), marginSpin_->value());
	s.setValue(QStringLiteral("roads"), roadsCheck_->isChecked());
	s.setValue(QStringLiteral("roadsPieces"), roadsPiecesCheck_->isChecked());
	s.setValue(QStringLiteral("water"), waterCheck_->isChecked());
	s.setValue(QStringLiteral("parks"), parksCheck_->isChecked());
	s.setValue(QStringLiteral("roadDetail"), roadDetailCombo_->currentIndex());
	s.setValue(QStringLiteral("roadStrokeMm"), roadStrokeSpin_->value());
	s.setValue(QStringLiteral("waterStrokeMm"), waterStrokeSpin_->value());
	s.setValue(QStringLiteral("panelCols"), panelColsSpin_->value());
	s.setValue(QStringLiteral("panelRows"), panelRowsSpin_->value());
	s.setValue(QStringLiteral("panelGapMm"), panelGapSpin_->value());
	s.setValue(QStringLiteral("basePlate"), basePlateCheck_->isChecked());
	s.setValue(QStringLiteral("alignHoles"), alignHolesCheck_->isChecked());
	s.setValue(QStringLiteral("holeDiaMm"), alignHoleDiaSpin_->value());
	s.setValue(QStringLiteral("holeInsetMm"), alignHoleInsetSpin_->value());
	s.setValue(QStringLiteral("border"), borderCheck_->isChecked());
	s.setValue(QStringLiteral("attrib"), attribCheck_->isChecked());
	s.setValue(QStringLiteral("overpassProvider"), overpassProviderCombo_->currentIndex());
}

// ─── Build params ──────────────────────────────────────────────────────────

laserapp::mapsign::Params MapSignOverlay::buildParams() const {
	laserapp::mapsign::Params mp;
	mp.bbox.south = southSpin_->value();
	mp.bbox.west = westSpin_->value();
	mp.bbox.north = northSpin_->value();
	mp.bbox.east = eastSpin_->value();
	mp.widthMm = wSpin_->value();
	mp.heightMm = hSpin_->value();
	mp.marginMm = marginSpin_->value();
	mp.panelCols = panelColsSpin_->value();
	mp.panelRows = panelRowsSpin_->value();
	mp.panelGapMm = panelGapSpin_->value();
	mp.includeRoads = roadsCheck_->isChecked();
	mp.roadDetailPreset = roadDetailCombo_->currentIndex();
	mp.includeWater = waterCheck_->isChecked();
	mp.includeParks = parksCheck_->isChecked();
	mp.roadsAsRaisedPieces = roadsPiecesCheck_->isChecked();
	mp.addBorderCut = borderCheck_->isChecked();
	mp.roadStrokeMm = roadStrokeSpin_->value();
	mp.waterStrokeMm = waterStrokeSpin_->value();
	return mp;
}

// ─── Geocoding ─────────────────────────────────────────────────────────────

void MapSignOverlay::onGeocodeClicked() {
	const QString query = queryEdit_->text().trimmed();
	if (query.isEmpty()) return;

	statusLabel_->setText(QStringLiteral("Geocoding..."));
	QApplication::processEvents();

	QUrl url(QStringLiteral("https://nominatim.openstreetmap.org/search"));
	QUrlQuery q;
	q.addQueryItem(QStringLiteral("q"), query);
	q.addQueryItem(QStringLiteral("format"), QStringLiteral("json"));
	q.addQueryItem(QStringLiteral("limit"), QStringLiteral("1"));
	url.setQuery(q);

	QString err;
	const QByteArray body = network_helpers::httpGet(url, 15000, &err);
	if (body.isEmpty()) {
		statusLabel_->setText(QStringLiteral("Geocode failed: %1").arg(err));
		return;
	}

	const QJsonDocument doc = QJsonDocument::fromJson(body);
	if (!doc.isArray() || doc.array().isEmpty()) {
		statusLabel_->setText(QStringLiteral("No results found."));
		return;
	}

	const QJsonObject obj = doc.array().first().toObject();
	const QJsonArray bb = obj.value(QStringLiteral("boundingbox")).toArray();
	if (bb.size() >= 4) {
		southSpin_->setValue(bb[0].toString().toDouble());
		northSpin_->setValue(bb[1].toString().toDouble());
		westSpin_->setValue(bb[2].toString().toDouble());
		eastSpin_->setValue(bb[3].toString().toDouble());
		mapView_->setBBox(southSpin_->value(), westSpin_->value(),
						  northSpin_->value(), eastSpin_->value());
	} else {
		const double lat = obj.value(QStringLiteral("lat")).toString().toDouble();
		const double lon = obj.value(QStringLiteral("lon")).toString().toDouble();
		mapView_->setCenterZoom(lat, lon, 14);
	}
	statusLabel_->setText(QStringLiteral("Found: %1").arg(
		obj.value(QStringLiteral("display_name")).toString().left(60)));
}

// ─── Fetch map data ────────────────────────────────────────────────────────

void MapSignOverlay::onFetchClicked() {
	auto mp = buildParams();
	QString bboxErr;
	if (!mp.bbox.isValid(&bboxErr)) {
		statusLabel_->setText(QStringLiteral("Invalid bbox: %1").arg(bboxErr));
		return;
	}

	statusLabel_->setText(QStringLiteral("Fetching map data..."));
	fetchBtn_->setEnabled(false);
	QApplication::processEvents();

	const QByteArray queryBody = laserapp::mapsign::buildOverpassQuery(mp).toUtf8();

	// Select provider URL
	static const QVector<QUrl> providerUrls = {
		QUrl(QStringLiteral("https://overpass-api.de/api/interpreter")),
		QUrl(QStringLiteral("https://overpass.kumi.systems/api/interpreter")),
		QUrl(QStringLiteral("https://overpass.nchc.org.tw/api/interpreter")),
	};

	const int provIdx = std::clamp(overpassProviderCombo_->currentIndex(), 0,
								   int(providerUrls.size()) - 1);

	QString err;
	const QByteArray json = network_helpers::httpPostPlain(providerUrls[provIdx], queryBody, 45000, &err);

	fetchBtn_->setEnabled(true);

	if (json.isEmpty()) {
		statusLabel_->setText(QStringLiteral("Fetch failed: %1").arg(err));
		fetchedResult_.reset();
		return;
	}

	lastJson_ = json;
	QString parseErr;
	auto result = laserapp::mapsign::generateFromOverpassJson(json, mp, &parseErr);
	if (!result) {
		statusLabel_->setText(QStringLiteral("Parse failed: %1").arg(parseErr));
		fetchedResult_.reset();
		return;
	}

	fetchedResult_ = std::move(result);
	statusLabel_->setText(QString("Fetched %1 shapes. Press ENTER to commit.")
							  .arg(fetchedResult_->shapes.size()));
	updatePreviewFromResult();
}

// ─── Preview ───────────────────────────────────────────────────────────────

QVector<QPainterPath> MapSignOverlay::generatePreviewPaths() {
	return {}; // Manual fetch-based preview
}

void MapSignOverlay::updateLivePreview() {
	// No auto-preview for map sign — requires explicit fetch.
	// If we have cached data, update the preview from it.
	if (fetchedResult_)
		updatePreviewFromResult();
}

void MapSignOverlay::updatePreviewFromResult() {
	if (!fetchedResult_) return;
	auto *preview = host()->canvasPreview();
	if (!preview) return;

	const QRectF wa = host()->hostWorkAreaRect();
	const double w = wSpin_->value();
	const double h = hSpin_->value();
	double x0 = wa.left() + (wa.width() - w) * 0.5;
	double y0 = wa.top() + (wa.height() - h) * 0.5;
	if (x0 < wa.left()) x0 = wa.left();
	if (y0 < wa.top()) y0 = wa.top();

	QPainterPath acc;
	for (const auto &shape : fetchedResult_->shapes) {
		QPainterPath sp;
		if (shape.type == laserapp::SvgShapeType::Path) {
			sp = shape.path;
		} else if (shape.type == laserapp::SvgShapeType::Rect) {
			sp.addRect(shape.rect);
		} else if (shape.type == laserapp::SvgShapeType::Circle) {
			const double r = shape.rect.width();
			sp.addEllipse(shape.p1, r, r);
		} else if (shape.type == laserapp::SvgShapeType::Polygon && !shape.points.isEmpty()) {
			QPolygonF poly(shape.points);
			sp.addPolygon(poly);
		}
		sp.translate(x0 + shape.translate.x(), y0 + shape.translate.y());
		acc.addPath(sp);
	}

	preview->setExternalPreview(this, QStringLiteral("mapsign"),
								QVector<QPainterPath>{acc},
								QVector<QColor>{QColor(60, 180, 100, 200)}, true);
}

// ─── Commit ────────────────────────────────────────────────────────────────

void MapSignOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;
	if (!fetchedResult_) {
		h->showStatusMessage(QStringLiteral("No map data fetched. Click 'Fetch Map Data' first."), 3000);
		return;
	}
	auto *mw = static_cast<MainWindow*>(h);

	// Re-generate from cached JSON with current params to get fresh shapes.
	auto mp = buildParams();
	QString parseErr;
	auto result = laserapp::mapsign::generateFromOverpassJson(lastJson_, mp, &parseErr);
	if (!result) {
		h->showStatusMessage(QStringLiteral("Failed to regenerate: %1").arg(parseErr), 3000);
		return;
	}

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();

	const QRectF wa = h->hostWorkAreaRect();
	const double w = mp.widthMm;
	const double ht = mp.heightMm;
	double x0 = wa.left() + (wa.width() - w) * 0.5;
	double y0 = wa.top() + (wa.height() - ht) * 0.5;
	if (x0 < wa.left()) x0 = wa.left();
	if (y0 < wa.top()) y0 = wa.top();

	// Create layers using accent colors.
	const int baseLayer = h->ensureTraceLayerInDoc(after, 0, QStringLiteral("Map Panels"),
												   mw->generatorAccent(0, 0.0));
	after.layers[baseLayer].opType = laserapp::LayerOperationType::Cut;

	int roadsLayer = -1;
	if (mp.includeRoads) {
		const auto roadOp = mp.roadsAsRaisedPieces ? laserapp::LayerOperationType::Cut
												   : laserapp::LayerOperationType::Engrave;
		const QString rName = mp.roadsAsRaisedPieces ? QStringLiteral("Map Road Pieces")
													 : QStringLiteral("Map Roads");
		roadsLayer = h->ensureTraceLayerInDoc(after, baseLayer, rName, mw->generatorAccent(30, 0.15));
		after.layers[roadsLayer].opType = roadOp;
		if (!mp.roadsAsRaisedPieces)
			after.layers[roadsLayer].engraveMode = laserapp::EngraveMode::Line;
	}

	int waterFillLayer = -1, waterLineLayer = -1;
	if (mp.includeWater) {
		waterFillLayer = h->ensureTraceLayerInDoc(after, baseLayer, QStringLiteral("Map Water"),
												  mw->generatorAccent(200, 0.15));
		after.layers[waterFillLayer].opType = laserapp::LayerOperationType::Engrave;
		after.layers[waterFillLayer].engraveMode = laserapp::EngraveMode::Fill;

		waterLineLayer = h->ensureTraceLayerInDoc(after, baseLayer, QStringLiteral("Map Water Lines"),
												  mw->generatorAccent(210, 0.15));
		after.layers[waterLineLayer].opType = laserapp::LayerOperationType::Engrave;
		after.layers[waterLineLayer].engraveMode = laserapp::EngraveMode::Line;
	}

	int parksLayer = -1;
	if (mp.includeParks) {
		parksLayer = h->ensureTraceLayerInDoc(after, baseLayer, QStringLiteral("Map Parks"),
											  mw->generatorAccent(120, 0.15));
		after.layers[parksLayer].opType = laserapp::LayerOperationType::Engrave;
		after.layers[parksLayer].engraveMode = laserapp::EngraveMode::Fill;
	}

	QVector<int> newIndices;

	// Position and add shapes from result.
	for (auto shape : result->shapes) {
		shape.translate += QPointF(x0, y0);

		// Assign appropriate layer.
		const QString id = shape.id.toLower();
		if (id.contains(QStringLiteral("road")) || id.contains(QStringLiteral("highway"))) {
			if (roadsLayer >= 0) shape.layerIndex = roadsLayer;
		} else if (id.contains(QStringLiteral("water_fill"))) {
			if (waterFillLayer >= 0) shape.layerIndex = waterFillLayer;
		} else if (id.contains(QStringLiteral("water_line")) || id.contains(QStringLiteral("waterway"))) {
			if (waterLineLayer >= 0) shape.layerIndex = waterLineLayer;
		} else if (id.contains(QStringLiteral("park"))) {
			if (parksLayer >= 0) shape.layerIndex = parksLayer;
		} else {
			shape.layerIndex = baseLayer;
		}

		shape.style.stroke = after.layers[shape.layerIndex].color;
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(std::move(shape));
	}

	// Border rectangle.
	if (mp.addBorderCut) {
		laserapp::SvgShape b;
		b.type = laserapp::SvgShapeType::Rect;
		b.layerIndex = baseLayer;
		b.rect = QRectF(x0, y0, w, ht);
		b.style.stroke = after.layers[baseLayer].color;
		b.style.strokeWidth = 0.2;
		b.style.fillNone = true;
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(b);
	}

	// Attribution.
	if (attribCheck_->isChecked() && !result->attribution.isEmpty()) {
		int labelLayer = h->ensureTraceLayerInDoc(after, baseLayer, QStringLiteral("Map Attribution"),
												  mw->generatorNeutral(0.55));
		after.layers[labelLayer].opType = laserapp::LayerOperationType::Label;
		laserapp::SvgShape t;
		t.type = laserapp::SvgShapeType::Text;
		t.layerIndex = labelLayer;
		t.p1 = QPointF(x0, y0 + ht + 3.0 + mp.attributionFontMm);
		t.text = result->attribution;
		t.fontSize = mp.attributionFontMm;
		t.style.stroke = after.layers[labelLayer].color;
		t.style.fillNone = true;
		after.shapes.push_back(t);
	}

	if (newIndices.isEmpty()) {
		h->showStatusMessage(QStringLiteral("Map sign produced no shapes."), 3000);
		return;
	}

	h->pushGeneratorCommand(QStringLiteral("Generate Map Sign"), before, after, newIndices);
	h->showStatusMessage(QString("Generated map sign (%1 shapes).").arg(newIndices.size()), 3500);
}

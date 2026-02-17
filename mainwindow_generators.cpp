#include "mainwindow.h"
#include "material_test_generator.h"
#include "cardboard_box_generator.h"
#include "map_sign_generator.h"
#include "map_helpers.h"
#include "tool_button_helpers.h"
#include "generator_ui_helpers.h"
#include "third_party/qrcodegen/qrcodegen.hpp"

// External libraries
#include <clipper2/clipper.h>

// Project headers for mesh slicing
#include "mesh_slicer.h"
#include "svg_structured.h"
#include "gl_3d_preview_window.h"
#include "helical_gears.h"
#include "gear_animator_dialog.h"
#include "gear_accessories.h"
#include "living_hinge.h"

// Zint barcode library includes
#ifdef LASERAPP_USE_ZINT
#include "zint_bridge.h"
#include <zint.h>
#endif

#include <QDialog>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QScrollArea>
#include <QDialogButtonBox>
#include <QLineEdit>
#include <QLabel>
#include <QGroupBox>
#include <QComboBox>
#include <QSpinBox>
#include <QDoubleSpinbox>
#include <QCheckBox>
#include <QPushButton>
#include <QTimer>
#include <QMessageBox>
#include <QSettings>
#include <QIcon>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QHeaderView>
#include <QScreen>
#include <QGuiApplication>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QUrlQuery>
#include <QJsonArray>
#include <QJsonObject>
#include <QCache>
#include <QHash>
#include <QSet>
#include <QPainter>
#include <QPixmap>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QGridLayout>
#include <QDir>
#include <QFileDialog>
#include <cmath>
#include <algorithm>
#include <random>
#include <QApplication>

// Static helper functions for generator color theming
static QColor blendColors(const QColor &a, const QColor &b, double aWeight) {
	if (!a.isValid()) return b;
	if (!b.isValid()) return a;
	if (aWeight < 0.0) aWeight = 0.0;
	if (aWeight > 1.0) aWeight = 1.0;
	const double bWeight = 1.0 - aWeight;
	QColor out = QColor::fromRgbF(
		a.redF() * aWeight + b.redF() * bWeight,
		a.greenF() * aWeight + b.greenF() * bWeight,
		a.blueF() * aWeight + b.blueF() * bWeight,
		a.alphaF() * aWeight + b.alphaF() * bWeight);
	out.setAlpha(255);
	return out;
}

static QColor hueShifted(const QColor &c, int hueOffsetDeg) {
	if (!c.isValid() || hueOffsetDeg == 0) return c;
	QColor hsl = c.toHsl();
	int h = hsl.hslHue();
	if (h < 0) return c; // Gray / no hue
	h = (h + hueOffsetDeg) % 360;
	if (h < 0) h += 360;
	hsl.setHsl(h, hsl.hslSaturation(), hsl.lightness(), c.alpha());
	hsl.setAlpha(255);
	return hsl;
}

QColor MainWindow::generatorNeutral(double textWeight) const {
	const QPalette pal = qApp ? qApp->palette() : palette();
	const QColor text = pal.color(QPalette::Text);
	const QColor win = pal.color(QPalette::Window);
	return blendColors(text, win, textWeight);
}

QColor MainWindow::generatorAccent(int hueOffsetDeg, double neutralMix) const {
	const QPalette pal = qApp ? qApp->palette() : palette();
	QColor accent = pal.color(QPalette::Highlight);
	if (!accent.isValid()) accent = QColor(70, 130, 255);
	accent = hueShifted(accent, hueOffsetDeg);
	const QColor neutral = generatorNeutral(0.85);
	// neutralMix: 0 -> accent, 1 -> neutral
	return blendColors(accent, neutral, 1.0 - neutralMix);
}

bool MainWindow::ensureStructuredForGenerator(const QString &label) {
	if (!structuredDoc_.has_value() || !preview_ || !preview_->isStructuredMode()) {
		statusBar()->showMessage(QString("%1 requires structured edit (simple SVG).").arg(label), 2500);
		return false;
	}
	return true;
}

void MainWindow::ensureStructuredForGenerator() {
	ensureStructuredForGenerator(QString());
}


// MapTileView class for map sign generator
	class MapTileView : public QWidget {

	public:

		explicit MapTileView(QWidget *parent )

			: QWidget(parent), nam_(new QNetworkAccessManager(this)) {

			setMinimumHeight(220);

			setMouseTracking(true);

		}



		void setOnViewChanged(std::function<void(double, double, double, double)> cb) {

			onViewChanged_ = std::move(cb);

		}



		void setLinkBBox(bool enabled) {

			linkBBox_ = enabled;

		}



		void setBBox(double south, double west, double north, double east) {

			if (internalUpdate_) return;

			const double cLat = 0.5 * (south + north);

			const double cLon = 0.5 * (west + east);

			centerLat_ = clampLat(cLat);

			centerLon_ = wrapLon(cLon);

			// Approximate zoom to fit the bbox height.

			const double spanLat = std::max(1e-9, north - south);

			const int z = estimateZoom(spanLat, height());

			zoom_ = std::clamp(z, minZoom_, maxZoom_);

			update();

		}



		void setCenterZoom(double lat, double lon, int zoom) {

			centerLat_ = clampLat(lat);

			centerLon_ = wrapLon(lon);

			zoom_ = std::clamp(zoom, minZoom_, maxZoom_);

			update();

			emitViewChanged();

		}



	protected:

		void paintEvent(QPaintEvent *) override {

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

						requestTile(wrappedX, ty, key);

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



			// Crosshair at center

			p.setPen(QPen(QColor(220, 220, 220, 180), 1));

			p.drawLine(width() / 2 - 8, height() / 2, width() / 2 + 8, height() / 2);

			p.drawLine(width() / 2, height() / 2 - 8, width() / 2, height() / 2 + 8);

		}



		void wheelEvent(QWheelEvent *e) override {

			const int delta = e->angleDelta().y();

			if (delta == 0) return;

			const int newZoom = std::clamp(zoom_ + (delta > 0 ? 1 : -1), minZoom_, maxZoom_);

			if (newZoom == zoom_) return;



			const QPointF before = screenToLatLon(e->position(), zoom_);

			zoom_ = newZoom;

			const QPointF after = screenToLatLon(e->position(), zoom_);

			centerLat_ = clampLat(centerLat_ + (before.y() - after.y()));

			centerLon_ = wrapLon(centerLon_ + (before.x() - after.x()));

			update();

			emitViewChanged();

			e->accept();

		}



		void mousePressEvent(QMouseEvent *e) override {

			if (e->button() == Qt::LeftButton) {

				panning_ = true;

				lastPos_ = e->pos();

				setCursor(Qt::ClosedHandCursor);

			}

		}



		void mouseMoveEvent(QMouseEvent *e) override {

			if (!panning_) return;

			const QPoint delta = e->pos() - lastPos_;

			lastPos_ = e->pos();

			const QPointF centerPx = latLonToPixel(centerLat_, centerLon_, zoom_);

			const QPointF newCenterPx = centerPx - QPointF(delta.x(), delta.y());

			const QPointF ll = pixelToLatLon(newCenterPx, zoom_);

			centerLat_ = clampLat(ll.y());

			centerLon_ = wrapLon(ll.x());

			update();

			emitViewChanged();

		}



		void mouseReleaseEvent(QMouseEvent *e) override {

			if (e->button() == Qt::LeftButton) {

				panning_ = false;

				unsetCursor();

			}

		}



		private:

		QPointF screenToLatLon(const QPointF &screenPos, int zoom) const {

			const QPointF centerPx = latLonToPixel(centerLat_, centerLon_, zoom);

			const QPointF topLeft = centerPx - QPointF(width() * 0.5, height() * 0.5);

			const QPointF p = topLeft + screenPos;

			return pixelToLatLon(p, zoom);

		}

		int estimateZoom(double spanLat, int viewH) const {

			// Rough fit based on latitude span and view height.

			if (viewH <= 0) return 12;

			const double latRad = clampLat(0.5 * spanLat) * M_PI / 180.0;

			const double m = std::log(std::tan(M_PI / 4.0 + latRad / 2.0));

			const double worldPx = 256.0 * std::pow(2.0, maxZoom_);

			const double spanPxAtMax = (std::abs(m) * worldPx / M_PI) * 2.0;

			const double scale = double(viewH) / std::max(1.0, spanPxAtMax);

			const double z = std::log2(scale) + maxZoom_;

			return int(std::round(z));

		}

		void requestTile(int x, int y, const QString &key) {

			pending_.insert(key);

			const QUrl url(QStringLiteral("https://tile.openstreetmap.org/%1/%2/%3.png").arg(zoom_).arg(x).arg(y));

			QNetworkRequest req(url);

			req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("AxisGlam/1.0"));

			QNetworkReply *reply = nam_->get(req);

			QObject::connect(reply, &QNetworkReply::finished, this, [this, reply, key]() {

				pending_.remove(key);

				QPixmap pm;

				if (reply->error() == QNetworkReply::NoError) {

					pm.loadFromData(reply->readAll());

				}

				if (!pm.isNull()) {

					tileCache_.insert(key, pm);

				}

				reply->deleteLater();

				update();

			});

		}

		void emitViewChanged() {

			if (!linkBBox_ || !onViewChanged_) return;

			internalUpdate_ = true;

			const QPointF centerPx = latLonToPixel(centerLat_, centerLon_, zoom_);

			const QPointF topLeft = centerPx - QPointF(width() * 0.5, height() * 0.5);

			const QPointF bottomRight = centerPx + QPointF(width() * 0.5, height() * 0.5);

			const QPointF llTL = pixelToLatLon(topLeft, zoom_);

			const QPointF llBR = pixelToLatLon(bottomRight, zoom_);

			const double north = clampLat(llTL.y());

			const double south = clampLat(llBR.y());

			const double west = wrapLon(llTL.x());

			const double east = wrapLon(llBR.x());

			onViewChanged_(south, west, north, east);

			internalUpdate_ = false;

		}



		QNetworkAccessManager *nam_ = nullptr;

		QHash<QString, QPixmap> tileCache_;

		QSet<QString> pending_;

		bool panning_ = false;

		QPoint lastPos_;

		double centerLat_ = 0.0;

		double centerLon_ = 0.0;

		int zoom_ = 12;

		bool linkBBox_ = true;

		bool internalUpdate_ = false;

		std::function<void(double, double, double, double)> onViewChanged_;

		const int minZoom_ = 4;

		const int maxZoom_ = 18;

	};

// Generator UI helpers

// Helper functions for generators

QFormLayout *MainWindow::createScrollableGeneratorForm(QDialog &dlg, QVBoxLayout **outOuterLayout) {

		auto *outer = new QVBoxLayout(&dlg);

		auto *scroll = new QScrollArea(&dlg);

		scroll->setWidgetResizable(true);

		scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

		auto *content = new QWidget(scroll);

		content->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Minimum);

		scroll->setWidget(content);

		outer->addWidget(scroll);

		auto *form = new QFormLayout(content);

		form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

		if (outOuterLayout) {

			*outOuterLayout = outer;

		}

		return form;

	}

QString MainWindow::uniqueLayerName(const QVector<laserapp::SvgLayer> &layers, const QString &baseName) {

		QString name = baseName.trimmed();

		if (name.isEmpty()) {

			name = "Imported";

		}

		auto exists = [&](const QString &n) {

			for (const auto &l : layers) {

				if (l.name.trimmed().compare(n.trimmed(), Qt::CaseInsensitive) == 0) {

					return true;

				}

			}

			return false;

		};

		if (!exists(name)) {

			return name;

		}

		for (int i = 2; i < 1000; ++i) {

			const QString candidate = QString("%1 (%2)").arg(name).arg(i);

			if (!exists(candidate)) {

				return candidate;

			}

		}

		return name;

	}

QVector<int> MainWindow::ensureGeneratorLayers(laserapp::SvgDocument &doc, int count, const QString &baseName) {

		QVector<int> layerIndices;

		layerIndices.reserve(std::max(1, count));

		if (doc.layers.isEmpty()) {

			laserapp::SvgLayer l;

			l.name = QStringLiteral("Layer 1");

			l.color = nextLayerColor(0);

			doc.layers.push_back(l);

		}

		int base = activeLayerIndex_;

		if (base < 0 || base >= doc.layers.size()) base = 0;

		

		// Ensure the base layer has a visible color (not white)

		if (!doc.layers[base].color.isValid() || doc.layers[base].color == Qt::white || 

		    (doc.layers[base].color.red() > 240 && doc.layers[base].color.green() > 240 && doc.layers[base].color.blue() > 240)) {

			doc.layers[base].color = nextLayerColor(0);

		}

		layerIndices.push_back(base);



		const int extra = std::max(0, count - 1);

		for (int i = 0; i < extra; ++i) {

			laserapp::SvgLayer nl = doc.layers[base];

			nl.name = uniqueLayerName(doc.layers, QString("%1 %2").arg(baseName).arg(i + 2));

			nl.color = nextLayerColor(doc.layers.size());

			const int idx = doc.layers.size();

			doc.layers.push_back(std::move(nl));

			layerIndices.push_back(idx);

		}

		return layerIndices;

	}

laserapp::SvgDocument MainWindow::makeGeneratorBaseDocument() const {

		laserapp::SvgDocument d = *structuredDoc_;

		if (isDefaultSvgTemplatePlaceholderDoc(d)) {

			d.shapes.clear();

		}

		return d;

	}

QPainterPath MainWindow::makeTabbedRectPath(double w, double h, double thickness, double fingerSizeOverride,

							 bool tabTop, bool tabRight, bool tabBottom, bool tabLeft) {

		QPainterPath path;

		QPointF cur(0.0, 0.0);

		path.moveTo(cur);



		auto addEdge = [&](QPointF dir, QPointF outward, double len, bool tabsEnabled) {

			const int n = tabsEnabled ? fingerCountForEdge(len, thickness, fingerSizeOverride) : 1;

			const double seg = len / double(n);

			for (int i = 0; i < n; ++i) {

				// Start with a solid segment at corners; tabs are on odd segments.

				const bool tab = tabsEnabled && ((i % 2) == 1);

				if (tab) {

					path.lineTo(cur + outward * thickness);

					cur += outward * thickness;

					path.lineTo(cur + dir * seg);

					cur += dir * seg;

					path.lineTo(cur - outward * thickness);

					cur -= outward * thickness;

				} else {

					path.lineTo(cur + dir * seg);

					cur += dir * seg;

				}

			}

		};



		addEdge(QPointF(1, 0), QPointF(0, -1), w, tabTop);

		addEdge(QPointF(0, 1), QPointF(1, 0), h, tabRight);

		addEdge(QPointF(-1, 0), QPointF(0, 1), w, tabBottom);

		addEdge(QPointF(0, -1), QPointF(-1, 0), h, tabLeft);

		path.closeSubpath();

		return path;

	}

int MainWindow::fingerCountForEdge(double edgeLen, double thickness, double fingerSizeOverride) {

		if (!(edgeLen > 1e-6) || !(thickness > 1e-6)) {

			return 1;

		}

		double target = std::max(3.0 * thickness, 1.0);

		if (fingerSizeOverride > 1e-6) {

			target = std::max(0.5, fingerSizeOverride);

		}

		int n = int(std::lround(edgeLen / target));

		n = std::clamp(n, 3, 41);

		if ((n % 2) == 0) {

			n += 1;

		}

		return n;

	}

QVector<QRectF> MainWindow::makeSlotRects(double w, double h, double thickness, double fingerSizeOverride, double kerfMm,

						 bool slotTop, bool slotRight, bool slotBottom, bool slotLeft) {

		QVector<QRectF> rects;

		kerfMm = std::clamp(kerfMm, 0.0, 5.0);

		auto insetRect = [&](QRectF r) -> QRectF {

			if (!(kerfMm > 1e-9)) return r;

			const double maxInset = 0.45 * std::min(r.width(), r.height());

			const double d = std::clamp(0.5 * kerfMm, 0.0, maxInset);

			return r.adjusted(d, d, -d, -d);

		};

		auto addSlotsOnEdge = [&](double len, bool enabled, const std::function<QRectF(double, double)> &rectFor) {

			if (!enabled) return;

			const int n = fingerCountForEdge(len, thickness, fingerSizeOverride);

			const double seg = len / double(n);

			for (int i = 0; i < n; ++i) {

				const bool slot = ((i % 2) == 1);

				if (!slot) continue;

				rects.push_back(insetRect(rectFor(double(i) * seg, seg)));

			}

		};



		addSlotsOnEdge(w, slotTop, [&](double start, double seg) {

			return QRectF(start, 0.0, seg, thickness);

		});

		addSlotsOnEdge(h, slotRight, [&](double start, double seg) {

			return QRectF(w - thickness, start, thickness, seg);

		});

		addSlotsOnEdge(w, slotBottom, [&](double start, double seg) {

			return QRectF(start, h - thickness, seg, thickness);

		});

		addSlotsOnEdge(h, slotLeft, [&](double start, double seg) {

			return QRectF(0.0, start, thickness, seg);

		});

		return rects;

	}

QPainterPath MainWindow::makePuzzleEdge(double length, bool hasTab, bool tabOut, double tabSize, double tabNeck) {

		QPainterPath path;

		const double halfLen = length / 2.0;

		const double neckStart = halfLen - tabNeck;

		const double neckEnd = halfLen + tabNeck;

		const double tabHeight = tabOut ? tabSize : -tabSize;



		if (!hasTab) {

			// Flat edge (border)

			path.moveTo(0, 0);

			path.lineTo(length, 0);

		} else {

			// Edge with tab/blank

			path.moveTo(0, 0);

			path.lineTo(neckStart, 0);

			// Curve into the tab

			const double ctrlOffset = tabNeck * 0.6;

			path.cubicTo(

				neckStart + ctrlOffset * 0.3, 0,

				neckStart, tabHeight * 0.5,

				halfLen - tabNeck * 0.8, tabHeight * 0.85

			);

			path.cubicTo(

				halfLen - tabNeck * 0.3, tabHeight,

				halfLen + tabNeck * 0.3, tabHeight,

				halfLen + tabNeck * 0.8, tabHeight * 0.85

			);

			path.cubicTo(

				neckEnd, tabHeight * 0.5,

				neckEnd - ctrlOffset * 0.3, 0,

				neckEnd, 0

			);

			path.lineTo(length, 0);

		}

		return path;

	}

QPainterPath MainWindow::makePuzzleGrid(int cols, int rows, double pieceW, double pieceH,

		double tabSize, double tabNeck, unsigned int seed) {

		QPainterPath path;

		std::mt19937 rng(seed);

		std::uniform_int_distribution<int> coinFlip(0, 1);



		const double totalW = cols * pieceW;

		const double totalH = rows * pieceH;



		// Outer border rectangle

		path.addRect(0, 0, totalW, totalH);



		// Vertical internal lines (between columns)

		for (int c = 1; c < cols; ++c) {

			const double x = c * pieceW;

			for (int r = 0; r < rows; ++r) {

				const double y = r * pieceH;

				const bool tabOut = coinFlip(rng) == 1;

				QPainterPath edge = makePuzzleEdge(pieceH, true, tabOut, tabSize, tabNeck);

				// Rotate 90 degrees and position

				QTransform t;

				t.translate(x, y);

				t.rotate(90);

				path.addPath(t.map(edge));

			}

		}



		// Horizontal internal lines (between rows)

		for (int r = 1; r < rows; ++r) {

			const double y = r * pieceH;

			for (int c = 0; c < cols; ++c) {

				const double x = c * pieceW;

				const bool tabOut = coinFlip(rng) == 1;

				QPainterPath edge = makePuzzleEdge(pieceW, true, tabOut, tabSize, tabNeck);

				QTransform t;

				t.translate(x, y);

				path.addPath(t.map(edge));

			}

		}



		return path;

	}

QVector<laserapp::SvgShape> MainWindow::makeBoxPanelShapes(double w, double h, double d, double thickness, double fingerSizeOverride, double kerfMm, BoxJointMode mode, bool includeTopBottom) const {

		QVector<laserapp::SvgShape> out;

		const double gap = 5.0;

		w = std::max(1.0, w);

		h = std::max(1.0, h);

		d = std::max(1.0, d);

		thickness = std::clamp(thickness, 0.1, 50.0);

		fingerSizeOverride = std::clamp(fingerSizeOverride, 0.0, 500.0);

		kerfMm = std::clamp(kerfMm, 0.0, 5.0);



		const bool wantTabs = (mode == BoxJointMode::TabsOnly) || (mode == BoxJointMode::TabsAndSlots);

		const bool wantSlots = (mode == BoxJointMode::SlotsOnly) || (mode == BoxJointMode::TabsAndSlots);



		struct PanelSpec {

			QString name;

			double pw;

			double ph;

			QPointF pos;

			// Which edges are male tabs (protrusions) vs female slots (cutouts).

			bool tabTop = false;

			bool tabRight = false;

			bool tabBottom = false;

			bool tabLeft = false;

			bool slotTop = false;

			bool slotRight = false;

			bool slotBottom = false;

			bool slotLeft = false;

		};



		// Joint convention:

		// - Front/Back are male (tabs) on all edges.

		// - Left/Right are female (slots) on all edges.

		// - Top/Bottom are female on edges mating Front/Back (top/bottom edges), male on edges mating Left/Right (left/right edges).

		QVector<PanelSpec> panels;

		panels.reserve(includeTopBottom ? 6 : 4);



		if (includeTopBottom) {

			PanelSpec bottom;

			bottom.name = QStringLiteral("Bottom");

			bottom.pw = w;

			bottom.ph = d;

			bottom.pos = QPointF(0, 0);

			bottom.tabLeft = true;

			bottom.tabRight = true;

			bottom.slotTop = true;

			bottom.slotBottom = true;

			panels.push_back(bottom);



			PanelSpec top = bottom;

			top.name = QStringLiteral("Top");

			top.pos = QPointF(w + gap, 0);

			panels.push_back(top);

		}



		PanelSpec front;

		front.name = QStringLiteral("Front");

		front.pw = w;

		front.ph = h;

		front.pos = QPointF(0, d + gap);

		front.tabTop = true;

		front.tabRight = true;

		front.tabBottom = true;

		front.tabLeft = true;

		panels.push_back(front);



		PanelSpec back = front;

		back.name = QStringLiteral("Back");

		back.pos = QPointF(w + gap, d + gap);

		panels.push_back(back);



		PanelSpec left;

		left.name = QStringLiteral("Left");

		left.pw = d;

		left.ph = h;

		left.pos = QPointF(0, d + h + 2 * gap);

		left.slotTop = true;

		left.slotRight = true;

		left.slotBottom = true;

		left.slotLeft = true;

		panels.push_back(left);



		PanelSpec right = left;

		right.name = QStringLiteral("Right");

		right.pos = QPointF(w + gap, d + h + 2 * gap);

		panels.push_back(right);



		QRectF bounds;

		for (const auto &p : panels) {

			const QRectF pr = QRectF(0.0, 0.0, p.pw, p.ph).translated(p.pos);

			bounds = bounds.isNull() ? pr : bounds.united(pr);

		}

		const QRectF wa = workAreaRect();

		const QPointF offset(wa.center().x() - bounds.center().x(), wa.center().y() - bounds.center().y());



		for (const auto &p : panels) {

			const bool tTop = wantTabs && p.tabTop;

			const bool tRight = wantTabs && p.tabRight;

			const bool tBottom = wantTabs && p.tabBottom;

			const bool tLeft = wantTabs && p.tabLeft;



			laserapp::SvgShape outline;

			outline.type = laserapp::SvgShapeType::Path;

			outline.path = makeTabbedRectPath(p.pw, p.ph, thickness, fingerSizeOverride, tTop, tRight, tBottom, tLeft);

			outline.translate = p.pos + offset;

			outline.style.fillNone = true;

			outline.style.fill = Qt::transparent;

			outline.style.strokeWidth = 0.2;

			out.push_back(std::move(outline));



			if (wantSlots) {

				const QVector<QRectF> slotRects = makeSlotRects(

					p.pw, p.ph, thickness, fingerSizeOverride, kerfMm,

					p.slotTop, p.slotRight, p.slotBottom, p.slotLeft);

				for (const auto &r : slotRects) {

					laserapp::SvgShape s;

					s.type = laserapp::SvgShapeType::Rect;

					s.rect = r;

					s.translate = p.pos + offset;

					s.style.fillNone = true;

					s.style.fill = Qt::transparent;

					s.style.strokeWidth = 0.2;

					out.push_back(std::move(s));

				}

			}



			// Label (engrave): place near top-left inside the panel.

			{

				laserapp::SvgShape t;

				t.type = laserapp::SvgShapeType::Text;

				t.text = p.name;

				const double margin = std::max(2.0, thickness + 1.0);

				t.p1 = QPointF(margin, std::min(p.ph - margin, margin + 6.0));

				t.fontSize = std::clamp(std::min(p.pw, p.ph) * 0.12, 4.5, 9.0);

				t.translate = p.pos + offset;

				// Styling is finalized per-layer in generateBox().

				out.push_back(std::move(t));

			}

		}



		return out;

	}

void MainWindow::generateBox() {

		if (!ensureStructuredForGenerator(QStringLiteral("Generate Box"))) {

			return;

		}



		QSettings settings;

		auto readD = [&](const QString &k, double def) -> double { return settings.value(k, def).toDouble(); };

		auto readI = [&](const QString &k, int def) -> int { return settings.value(k, def).toInt(); };

		auto readB = [&](const QString &k, bool def) -> bool { return settings.value(k, def).toBool(); };



		QDialog dlg(this);

		dlg.setWindowTitle(QStringLiteral("📦 Generate Box"));

		dlg.setMinimumWidth(450);

		QVBoxLayout *outer = nullptr;

		auto *form = createScrollableGeneratorForm(dlg, &outer);



		// Header with icon and description

		auto *headerLayout = new QHBoxLayout();

		auto *iconLabel = new QLabel("📦", &dlg);

		iconLabel->setStyleSheet("font-size: 24px; margin-right: 10px;");

		headerLayout->addWidget(iconLabel);



		auto *headerText = new QLabel("Create box panels with finger joints for easy assembly", &dlg);

		headerText->setStyleSheet("font-size: 14px; color: #cccccc; font-weight: normal;");

		headerText->setWordWrap(true);

		headerLayout->addWidget(headerText, 1);

		headerLayout->addStretch();

		outer->insertLayout(0, headerLayout);

		const QString keyBase = QStringLiteral("Generators/Box/");



		auto *wSpin = new QDoubleSpinBox(&dlg);

		wSpin->setRange(1.0, 2000.0);

		wSpin->setDecimals(2);

		wSpin->setValue(readD(keyBase + QStringLiteral("widthMm"), 100.0));

		wSpin->setSuffix(" mm");

		form->addRow(QStringLiteral("Width:"), wSpin);



		auto *hSpin = new QDoubleSpinBox(&dlg);

		hSpin->setRange(1.0, 2000.0);

		hSpin->setDecimals(2);

		hSpin->setValue(readD(keyBase + QStringLiteral("heightMm"), 60.0));

		hSpin->setSuffix(" mm");

		form->addRow(QStringLiteral("Height:"), hSpin);



		auto *dSpin = new QDoubleSpinBox(&dlg);

		dSpin->setRange(1.0, 2000.0);

		dSpin->setDecimals(2);

		dSpin->setValue(readD(keyBase + QStringLiteral("depthMm"), 80.0));

		dSpin->setSuffix(" mm");

		form->addRow(QStringLiteral("Depth:"), dSpin);



		auto *thicknessSpin = new QDoubleSpinBox(&dlg);

		thicknessSpin->setRange(0.1, 50.0);

		thicknessSpin->setDecimals(2);

		thicknessSpin->setValue(readD(keyBase + QStringLiteral("thicknessMm"), 3.0));

		thicknessSpin->setSuffix(" mm");

		form->addRow(QStringLiteral("Material thickness:"), thicknessSpin);



		auto *fingerSizeSpin = new QDoubleSpinBox(&dlg);

		fingerSizeSpin->setRange(0.0, 200.0);

		fingerSizeSpin->setDecimals(2);

		fingerSizeSpin->setValue(readD(keyBase + QStringLiteral("fingerSizeMm"), 0.0));

		fingerSizeSpin->setSuffix(" mm");

		fingerSizeSpin->setToolTip(QStringLiteral("0 = auto"));

		form->addRow(QStringLiteral("Finger size (0=auto):"), fingerSizeSpin);



		auto *kerfSpin = new QDoubleSpinBox(&dlg);

		kerfSpin->setRange(0.0, 5.0);

		kerfSpin->setDecimals(3);

		kerfSpin->setSingleStep(0.01);

		kerfSpin->setValue(readD(keyBase + QStringLiteral("kerfMm"), 0.10));

		kerfSpin->setSuffix(" mm");

		kerfSpin->setToolTip(QStringLiteral("Measured cut kerf. 0 disables kerf compensation."));

		form->addRow(QStringLiteral("Kerf:"), kerfSpin);



		auto *jointModeCombo = new QComboBox(&dlg);

		jointModeCombo->addItem(QStringLiteral("Tabs"), int(BoxJointMode::TabsOnly));

		jointModeCombo->addItem(QStringLiteral("Slots"), int(BoxJointMode::SlotsOnly));

		jointModeCombo->addItem(QStringLiteral("Tabs + Slots"), int(BoxJointMode::TabsAndSlots));

		jointModeCombo->setCurrentIndex(std::clamp(readI(keyBase + QStringLiteral("jointModeIndex"), 2), 0, 2));

		form->addRow(QStringLiteral("Joints:"), jointModeCombo);



		auto *includeTopBottom = new QCheckBox(QStringLiteral("Include top + bottom panels"), &dlg);

		includeTopBottom->setChecked(readB(keyBase + QStringLiteral("includeTopBottom"), true));

		form->addRow(includeTopBottom);



		auto *layersSpin = new QSpinBox(&dlg);

		layersSpin->setRange(1, 64);

		layersSpin->setValue(std::clamp(readI(keyBase + QStringLiteral("layers"), 1), 1, 64));

		form->addRow(QStringLiteral("Layers:"), layersSpin);



		auto shapesToPreviewPath = [&](const QVector<laserapp::SvgShape> &shapes) -> QPainterPath {

			QPainterPath pp;

			QRectF bounds;

			for (const auto &s : shapes) {

				if (s.type == laserapp::SvgShapeType::Text) {

					continue;

				}

				if (s.type == laserapp::SvgShapeType::Path) {

					QPainterPath p = QTransform::fromTranslate(s.translate.x(), s.translate.y()).map(s.path);

					bounds = bounds.isNull() ? p.boundingRect() : bounds.united(p.boundingRect());

					pp.addPath(p);

				} else if (s.type == laserapp::SvgShapeType::Polygon) {

					if (s.points.isEmpty()) continue;

					QPainterPath p;

					p.moveTo(s.points[0] + s.translate);

					for (int i = 1; i < s.points.size(); ++i) p.lineTo(s.points[i] + s.translate);

					p.closeSubpath();

					bounds = bounds.isNull() ? p.boundingRect() : bounds.united(p.boundingRect());

					pp.addPath(p);

				} else if (s.type == laserapp::SvgShapeType::Rect) {

					QRectF r = s.rect.translated(s.translate);

					bounds = bounds.isNull() ? r : bounds.united(r);

					pp.addRect(r);

				} else if (s.type == laserapp::SvgShapeType::Circle) {

					const double r = s.rect.width();

					QPainterPath c;

					c.addEllipse(s.p1 + s.translate, r, r);

					bounds = bounds.isNull() ? c.boundingRect() : bounds.united(c.boundingRect());

					pp.addPath(c);

				}

			}

			if (bounds.isNull()) return pp;

			const QRectF wa = workAreaRect();

			const QPointF delta(wa.center().x() - bounds.center().x(), wa.center().y() - bounds.center().y());

			return QTransform::fromTranslate(delta.x(), delta.y()).map(pp);

		};



		auto updatePreview = [&]() {

			if (!preview_) return;

			const BoxJointMode jm = BoxJointMode(jointModeCombo->currentData().toInt());

			QVector<laserapp::SvgShape> shapes = makeBoxPanelShapes(

				wSpin->value(), hSpin->value(), dSpin->value(),

				thicknessSpin->value(),

				fingerSizeSpin->value(),

				kerfSpin->value(),

				jm,

				includeTopBottom->isChecked());

			if (shapes.isEmpty()) {

				preview_->clearExternalPreview(&dlg, "box");

				return;

			}

			preview_->setExternalPreview(&dlg, QStringLiteral("box"), QVector<QPainterPath>{ shapesToPreviewPath(shapes) }, QVector<QColor>{ QColor(255, 220, 0, 220) }, true);

		};



		updatePreview();

		connect(wSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), &dlg, [=](double) { updatePreview(); });

		connect(hSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), &dlg, [=](double) { updatePreview(); });

		connect(dSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), &dlg, [=](double) { updatePreview(); });

		connect(thicknessSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), &dlg, [=](double) { updatePreview(); });

		connect(fingerSizeSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), &dlg, [=](double) { updatePreview(); });

		connect(kerfSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), &dlg, [=](double) { updatePreview(); });

		connect(jointModeCombo, qOverload<int>(&QComboBox::currentIndexChanged), &dlg, [=](int) { updatePreview(); });

		connect(includeTopBottom, &QCheckBox::toggled, &dlg, [=](bool) { updatePreview(); });



		auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);

		outer->addWidget(buttons);

		connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);

		connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

		positionGeneratorDialog(&dlg);

		if (dlg.exec() != QDialog::Accepted) {

			if (preview_) preview_->clearExternalPreview(&dlg, "box");

			return;

		}

		if (preview_) preview_->clearExternalPreview(&dlg, "box");

		settings.setValue(keyBase + QStringLiteral("widthMm"), wSpin->value());

		settings.setValue(keyBase + QStringLiteral("heightMm"), hSpin->value());

		settings.setValue(keyBase + QStringLiteral("depthMm"), dSpin->value());

		settings.setValue(keyBase + QStringLiteral("thicknessMm"), thicknessSpin->value());

		settings.setValue(keyBase + QStringLiteral("fingerSizeMm"), fingerSizeSpin->value());

		settings.setValue(keyBase + QStringLiteral("kerfMm"), kerfSpin->value());

		settings.setValue(keyBase + QStringLiteral("jointModeIndex"), jointModeCombo->currentIndex());

		settings.setValue(keyBase + QStringLiteral("includeTopBottom"), includeTopBottom->isChecked());

		settings.setValue(keyBase + QStringLiteral("layers"), layersSpin->value());



		laserapp::SvgDocument before = *structuredDoc_;

		laserapp::SvgDocument after = makeGeneratorBaseDocument();

		const QVector<int> layers = ensureGeneratorLayers(after, layersSpin->value(), QStringLiteral("Box"));

		const BoxJointMode jm = BoxJointMode(jointModeCombo->currentData().toInt());



		QVector<int> newIndices;

		for (int layerIdx : layers) {

			const QColor c = after.layers[layerIdx].color;

			QVector<laserapp::SvgShape> shapes = makeBoxPanelShapes(

				wSpin->value(), hSpin->value(), dSpin->value(),

				thicknessSpin->value(),

				fingerSizeSpin->value(),

				kerfSpin->value(),

				jm,

				includeTopBottom->isChecked());

			for (auto &s : shapes) {

				s.layerIndex = layerIdx;

				if (s.type == laserapp::SvgShapeType::Text) {

					s.style.fillNone = false;

					s.style.fill = c;

					s.style.stroke = Qt::transparent;

					s.style.strokeWidth = 0.0;

				} else {

					s.style.stroke = c;

					s.style.fillNone = true;

					s.style.fill = Qt::transparent;

				}

				newIndices.push_back(after.shapes.size());

				after.shapes.push_back(std::move(s));

			}

		}



		pendingReselectIndices_ = newIndices;

		undoStack_.push(new ReplaceDocumentCommand(this, "Generate Box Panels", before, after));

	}

void MainWindow::generateKerfTest() {

		if (!ensureStructuredForGenerator(QStringLiteral("Generate Kerf Test"))) {

			return;

		}



		QSettings settings;

		auto readD = [&](const QString &k, double def) -> double { return settings.value(k, def).toDouble(); };

		auto readI = [&](const QString &k, int def) -> int { return settings.value(k, def).toInt(); };



		QDialog dlg(this);

		dlg.setWindowTitle(QStringLiteral("Generate Kerf Test"));

		auto *outer = new QVBoxLayout(&dlg);

		auto *scroll = new QScrollArea(&dlg);

		scroll->setWidgetResizable(true);

		scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

		auto *content = new QWidget(scroll);

		content->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Minimum);

		scroll->setWidget(content);

		outer->addWidget(scroll);

		auto *contentLayout = new QVBoxLayout(content);

		contentLayout->setContentsMargins(0, 0, 0, 0);

		auto *note = new QLabel(

			QStringLiteral("Cut a square from scrap, then measure the hole and the plug.\nKerf ~= (hole - plug) / 2"),

			content);

		note->setWordWrap(true);

		contentLayout->addWidget(note);

		auto *form = new QFormLayout();

		form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

		contentLayout->addLayout(form);

		const QString keyBase = QStringLiteral("Generators/KerfTest/");



		auto *sizeSpin = new QDoubleSpinBox(&dlg);

		sizeSpin->setRange(1.0, 500.0);

		sizeSpin->setDecimals(2);

		sizeSpin->setValue(readD(keyBase + QStringLiteral("sizeMm"), 20.0));

		sizeSpin->setSuffix(" mm");

		form->addRow(QStringLiteral("Square size:"), sizeSpin);



		auto *colsSpin = new QSpinBox(&dlg);

		colsSpin->setRange(1, 50);

		colsSpin->setValue(std::clamp(readI(keyBase + QStringLiteral("cols"), 3), 1, 50));

		form->addRow(QStringLiteral("Columns:"), colsSpin);



		auto *rowsSpin = new QSpinBox(&dlg);

		rowsSpin->setRange(1, 50);

		rowsSpin->setValue(std::clamp(readI(keyBase + QStringLiteral("rows"), 1), 1, 50));

		form->addRow(QStringLiteral("Rows:"), rowsSpin);



		auto *gapSpin = new QDoubleSpinBox(&dlg);

		gapSpin->setRange(0.0, 500.0);

		gapSpin->setDecimals(2);

		gapSpin->setValue(readD(keyBase + QStringLiteral("gapMm"), 6.0));

		gapSpin->setSuffix(" mm");

		form->addRow(QStringLiteral("Gap:"), gapSpin);



		auto *layersSpin = new QSpinBox(&dlg);

		layersSpin->setRange(1, 64);

		layersSpin->setValue(std::clamp(readI(keyBase + QStringLiteral("layers"), 1), 1, 64));

		form->addRow(QStringLiteral("Layers:"), layersSpin);



		struct KerfTestCell {

			QRectF frameOuter;

			QRectF frameInner;

			QRectF plug;

			QPointF labelPos;

			QString label;

			double fontSize = 6.0;

		};



		auto makeCellsLocal = [&]() -> QVector<KerfTestCell> {

			const double s = sizeSpin->value();

			const double g = gapSpin->value();

			const int cols = colsSpin->value();

			const int rows = rowsSpin->value();

			const double border = std::clamp(s * 0.25, 3.0, 10.0);

			const double outerSize = s + 2.0 * border;

			const double innerGap = std::clamp(g * 0.30, 2.0, 10.0);

			const double labelH = std::clamp(border, 4.0, 8.0);

			const double cellW = outerSize + innerGap + s;

			const double cellH = outerSize + labelH + 2.0;

			QVector<KerfTestCell> out;

			out.reserve(std::max(0, cols) * std::max(0, rows));

			for (int yy = 0; yy < rows; ++yy) {

				for (int xx = 0; xx < cols; ++xx) {

					const double x0 = xx * (cellW + g);

					const double y0 = yy * (cellH + g);

					KerfTestCell cell;

					cell.frameOuter = QRectF(x0, y0 + labelH, outerSize, outerSize);

					cell.frameInner = QRectF(x0 + border, y0 + labelH + border, s, s);

					cell.plug = QRectF(x0 + outerSize + innerGap, y0 + labelH + border, s, s);

					cell.labelPos = QPointF(x0, y0 + labelH - 0.5);

					cell.label = QString::number(s, 'f', 2) + QStringLiteral(" mm");

					cell.fontSize = labelH;

					out.push_back(cell);

				}

			}

			return out;

		};



		auto computeDelta = [&]() -> QPointF {

			const QVector<KerfTestCell> cells = makeCellsLocal();

			QRectF b;

			for (const auto &cell : cells) {

				b = b.isNull() ? cell.frameOuter : b.united(cell.frameOuter);

				b = b.united(cell.frameInner);

				b = b.united(cell.plug);

			}

			if (b.isNull()) {

				return QPointF(0.0, 0.0);

			}

			const QRectF wa = workAreaRect();

			return QPointF(wa.center().x() - b.center().x(), wa.center().y() - b.center().y());

		};



		auto updatePreview = [&]() {

			if (!preview_) return;

			const QVector<KerfTestCell> cells = makeCellsLocal();

			if (cells.isEmpty()) {

				preview_->clearExternalPreview(&dlg, "kerf-test");

				return;

			}

			const QPointF delta = computeDelta();

			QPainterPath pp;

			for (const auto &cell : cells) {

				pp.addRect(cell.frameOuter.translated(delta));

				pp.addRect(cell.frameInner.translated(delta));

				pp.addRect(cell.plug.translated(delta));

			}

			preview_->setExternalPreview(&dlg, QStringLiteral("kerf-test"), QVector<QPainterPath>{ pp }, QVector<QColor>{ QColor(255, 220, 0, 220) }, true);

		};



		updatePreview();

		connect(sizeSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), &dlg, [=](double) { updatePreview(); });

		connect(colsSpin, qOverload<int>(&QSpinBox::valueChanged), &dlg, [=](int) { updatePreview(); });

		connect(rowsSpin, qOverload<int>(&QSpinBox::valueChanged), &dlg, [=](int) { updatePreview(); });

		connect(gapSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), &dlg, [=](double) { updatePreview(); });



		auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);

		outer->addWidget(buttons);

		connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);

		connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

		positionGeneratorDialog(&dlg);

		if (dlg.exec() != QDialog::Accepted) {

			if (preview_) preview_->clearExternalPreview(&dlg, "kerf-test");

			return;

		}

		if (preview_) preview_->clearExternalPreview(&dlg, "kerf-test");



		settings.setValue(keyBase + QStringLiteral("sizeMm"), sizeSpin->value());

		settings.setValue(keyBase + QStringLiteral("cols"), colsSpin->value());

		settings.setValue(keyBase + QStringLiteral("rows"), rowsSpin->value());

		settings.setValue(keyBase + QStringLiteral("gapMm"), gapSpin->value());

		settings.setValue(keyBase + QStringLiteral("layers"), layersSpin->value());



		laserapp::SvgDocument before = *structuredDoc_;

		laserapp::SvgDocument after = makeGeneratorBaseDocument();

		const QVector<int> layers = ensureGeneratorLayers(after, layersSpin->value(), QStringLiteral("Kerf Test"));

		const QVector<KerfTestCell> cells = makeCellsLocal();

		const QPointF delta = computeDelta();



		QVector<int> newIndices;

		for (int layerIdx : layers) {

			const QColor c = after.layers[layerIdx].color;

			for (const auto &cell : cells) {

				for (const QRectF &r : {cell.frameOuter, cell.frameInner, cell.plug}) {

					laserapp::SvgShape s;

					s.type = laserapp::SvgShapeType::Rect;

					s.layerIndex = layerIdx;

					s.rect = r;

					s.translate = delta;

					s.style.stroke = c;

					s.style.fillNone = true;

					s.style.fill = Qt::transparent;

					newIndices.push_back(after.shapes.size());

					after.shapes.push_back(std::move(s));

				}



				laserapp::SvgShape t;

				t.type = laserapp::SvgShapeType::Text;

				t.layerIndex = layerIdx;

				t.p1 = cell.labelPos;

				t.translate = delta;

				t.text = cell.label;

				t.fontSize = cell.fontSize;

				t.style.fillNone = false;

				t.style.fill = c;

				t.style.stroke = Qt::transparent;

				t.style.strokeWidth = 0.0;

				newIndices.push_back(after.shapes.size());

				after.shapes.push_back(std::move(t));

			}

		}



		pendingReselectIndices_ = newIndices;

		undoStack_.push(new ReplaceDocumentCommand(this, "Generate Kerf Test", before, after));

	}

void MainWindow::generatePuzzle() {

		if (!ensureStructuredForGenerator(QStringLiteral("Generate Puzzle"))) {

			return;

		}



		QSettings settings;

		const QString keyBase = QStringLiteral("Generators/Puzzle/");

		auto readD = [&](const QString &k, double def) -> double { return settings.value(k, def).toDouble(); };

		auto readI = [&](const QString &k, int def) -> int { return settings.value(k, def).toInt(); };



		QDialog dlg(this);

		dlg.setWindowTitle(QStringLiteral("🧩 Generate Puzzle"));

		dlg.setMinimumWidth(450);

		QVBoxLayout *outer = nullptr;

		auto *form = createScrollableGeneratorForm(dlg, &outer);



		// Header with icon and description

		auto *headerLayout = new QHBoxLayout();

		auto *iconLabel = new QLabel("🧩", &dlg);

		iconLabel->setStyleSheet("font-size: 24px; margin-right: 10px;");

		headerLayout->addWidget(iconLabel);



		auto *headerText = new QLabel("Create jigsaw puzzles from images or generate blank puzzle templates", &dlg);

		headerText->setStyleSheet("font-size: 14px; color: #cccccc; font-weight: normal;");

		headerText->setWordWrap(true);

		headerLayout->addWidget(headerText, 1);

		headerLayout->addStretch();

		outer->insertLayout(0, headerLayout);



		auto *note = new QLabel(

			QStringLiteral("Create a jigsaw puzzle grid. Import an image first for photo puzzles,\n"

			               "or use the blank puzzle as a template."),

			&dlg);

		note->setWordWrap(true);

		note->setStyleSheet("color: #cccccc; font-style: italic; padding: 10px; background-color: #3a3a3a; border-radius: 4px; border: 1px solid #666666;");

		outer->insertWidget(1, note);



		auto *widthSpin = new QDoubleSpinBox(&dlg);

		widthSpin->setRange(10.0, 2000.0);

		widthSpin->setDecimals(1);

		widthSpin->setValue(readD(keyBase + QStringLiteral("widthMm"), 150.0));

		widthSpin->setSuffix(" mm");

		form->addRow(QStringLiteral("Total width:"), widthSpin);



		auto *heightSpin = new QDoubleSpinBox(&dlg);

		heightSpin->setRange(10.0, 2000.0);

		heightSpin->setDecimals(1);

		heightSpin->setValue(readD(keyBase + QStringLiteral("heightMm"), 100.0));

		heightSpin->setSuffix(" mm");

		form->addRow(QStringLiteral("Total height:"), heightSpin);



		auto *colsSpin = new QSpinBox(&dlg);

		colsSpin->setRange(2, 50);

		colsSpin->setValue(std::clamp(readI(keyBase + QStringLiteral("cols"), 5), 2, 50));

		form->addRow(QStringLiteral("Columns (pieces):"), colsSpin);



		auto *rowsSpin = new QSpinBox(&dlg);

		rowsSpin->setRange(2, 50);

		rowsSpin->setValue(std::clamp(readI(keyBase + QStringLiteral("rows"), 4), 2, 50));

		form->addRow(QStringLiteral("Rows (pieces):"), rowsSpin);



		auto *tabSizeSpin = new QDoubleSpinBox(&dlg);

		tabSizeSpin->setRange(1.0, 50.0);

		tabSizeSpin->setDecimals(1);

		tabSizeSpin->setValue(readD(keyBase + QStringLiteral("tabSizeMm"), 5.0));

		tabSizeSpin->setSuffix(" mm");

		tabSizeSpin->setToolTip(QStringLiteral("How far the puzzle tabs stick out"));

		form->addRow(QStringLiteral("Tab size:"), tabSizeSpin);



		auto *tabNeckSpin = new QDoubleSpinBox(&dlg);

		tabNeckSpin->setRange(1.0, 30.0);

		tabNeckSpin->setDecimals(1);

		tabNeckSpin->setValue(readD(keyBase + QStringLiteral("tabNeckMm"), 4.0));

		tabNeckSpin->setSuffix(" mm");

		tabNeckSpin->setToolTip(QStringLiteral("Width of the tab neck (connector)"));

		form->addRow(QStringLiteral("Tab neck:"), tabNeckSpin);



		auto *seedSpin = new QSpinBox(&dlg);

		seedSpin->setRange(0, 99999);

		seedSpin->setValue(std::clamp(readI(keyBase + QStringLiteral("seed"), 12345), 0, 99999));

		seedSpin->setToolTip(QStringLiteral("Random seed for tab directions. Change for different patterns."));

		form->addRow(QStringLiteral("Pattern seed:"), seedSpin);



		auto *piecesLabel = new QLabel(&dlg);

		auto updatePiecesLabel = [&]() {

			const int total = colsSpin->value() * rowsSpin->value();

			const double pieceW = widthSpin->value() / colsSpin->value();

			const double pieceH = heightSpin->value() / rowsSpin->value();

			piecesLabel->setText(QStringLiteral("%1 pieces (%2 × %3 mm each)")

				.arg(total)

				.arg(pieceW, 0, 'f', 1)

				.arg(pieceH, 0, 'f', 1));

		};

		updatePiecesLabel();

		form->addRow(QStringLiteral("Result:"), piecesLabel);



		auto updatePreview = [&]() {

			if (!preview_) return;

			const double w = widthSpin->value();

			const double h = heightSpin->value();

			const int cols = colsSpin->value();

			const int rows = rowsSpin->value();

			const double pieceW = w / cols;

			const double pieceH = h / rows;

			const double tabSize = tabSizeSpin->value();

			const double tabNeck = tabNeckSpin->value();



			QPainterPath pp = makePuzzleGrid(cols, rows, pieceW, pieceH, tabSize, tabNeck, seedSpin->value());

			const QRectF wa = workAreaRect();

			const QRectF b = pp.boundingRect();

			const QPointF delta(wa.center().x() - b.center().x(), wa.center().y() - b.center().y());

			preview_->setExternalPreview(&dlg, QStringLiteral("puzzle"), QVector<QPainterPath>{ QTransform::fromTranslate(delta.x(), delta.y()).map(pp) }, QVector<QColor>{ QColor(100, 180, 255, 200) }, true);

			updatePiecesLabel();

		};



		updatePreview();

		connect(widthSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), &dlg, [=](double) { updatePreview(); });

		connect(heightSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), &dlg, [=](double) { updatePreview(); });

		connect(colsSpin, qOverload<int>(&QSpinBox::valueChanged), &dlg, [=](int) { updatePreview(); });

		connect(rowsSpin, qOverload<int>(&QSpinBox::valueChanged), &dlg, [=](int) { updatePreview(); });

		connect(tabSizeSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), &dlg, [=](double) { updatePreview(); });

		connect(tabNeckSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), &dlg, [=](double) { updatePreview(); });

		connect(seedSpin, qOverload<int>(&QSpinBox::valueChanged), &dlg, [=](int) { updatePreview(); });



		auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);

		outer->addWidget(buttons);

		connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);

		connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);



		positionGeneratorDialog(&dlg);



		if (dlg.exec() != QDialog::Accepted) {

			if (preview_) preview_->clearExternalPreview(&dlg, QStringLiteral("puzzle"));

			return;

		}

		if (preview_) preview_->clearExternalPreview(&dlg, QStringLiteral("puzzle"));



		// Save settings

		settings.setValue(keyBase + QStringLiteral("widthMm"), widthSpin->value());

		settings.setValue(keyBase + QStringLiteral("heightMm"), heightSpin->value());

		settings.setValue(keyBase + QStringLiteral("cols"), colsSpin->value());

		settings.setValue(keyBase + QStringLiteral("rows"), rowsSpin->value());

		settings.setValue(keyBase + QStringLiteral("tabSizeMm"), tabSizeSpin->value());

		settings.setValue(keyBase + QStringLiteral("tabNeckMm"), tabNeckSpin->value());

		settings.setValue(keyBase + QStringLiteral("seed"), seedSpin->value());



		// Generate document

		const double w = widthSpin->value();

		const double h = heightSpin->value();

		const int cols = colsSpin->value();

		const int rows = rowsSpin->value();

		const double pieceW = w / cols;

		const double pieceH = h / rows;

		const double tabSize = tabSizeSpin->value();

		const double tabNeck = tabNeckSpin->value();



		laserapp::SvgDocument before = *structuredDoc_;

		laserapp::SvgDocument after = makeGeneratorBaseDocument();

		const QVector<int> layers = ensureGeneratorLayers(after, 1, QStringLiteral("Puzzle"));

		const int layerIdx = layers.isEmpty() ? 0 : layers[0];

		const QColor c = after.layers[layerIdx].color;

		const QRectF wa = workAreaRect();



		QPainterPath pp = makePuzzleGrid(cols, rows, pieceW, pieceH, tabSize, tabNeck, seedSpin->value());

		const QRectF b = pp.boundingRect();

		const QPointF delta(wa.center().x() - b.center().x(), wa.center().y() - b.center().y());



		laserapp::SvgShape shape;

		shape.type = laserapp::SvgShapeType::Path;

		shape.path = pp;

		shape.translate = delta;

		shape.layerIndex = layerIdx;

		shape.style.stroke = c;

		shape.style.strokeWidth = 1.0;

		shape.style.fillNone = true;

		shape.outputEnabled = true;



		QVector<int> newIndices;

		newIndices.push_back(after.shapes.size());

		after.shapes.push_back(std::move(shape));



		pendingReselectIndices_ = newIndices;

		undoStack_.push(new ReplaceDocumentCommand(this, "Generate Puzzle", before, after));

		statusBar()->showMessage(QStringLiteral("Puzzle created: %1 pieces (%2×%3)")

			.arg(cols * rows).arg(cols).arg(rows), 3000);

	}

void MainWindow::generateMaterialTest() {
		if (!ensureStructuredForGenerator(QStringLiteral("Generate Material Test Grid"))) {
			return;
		}

		QSettings settings;
		const QString keyBase = QStringLiteral("Generators/MaterialTest/");

		QDialog dlg(this);
		dlg.setWindowTitle(QStringLiteral("Generate Material Test Grid"));
		dlg.setMinimumWidth(440);
		auto *outer = new QVBoxLayout(&dlg);
		auto *note = new QLabel(QStringLiteral(
			"Create a power × speed test grid to find optimal settings for your material.\n"
			"Each cell is cut/engraved at a different combination of power and speed."), &dlg);
		note->setWordWrap(true);
		outer->addWidget(note);
		auto *form = new QFormLayout();
		outer->addLayout(form);

		auto *powerMinSpin = new QDoubleSpinBox(&dlg);
		powerMinSpin->setRange(1.0, 100.0); powerMinSpin->setDecimals(1);
		powerMinSpin->setValue(settings.value(keyBase + "powerMin", 10.0).toDouble());
		powerMinSpin->setSuffix(" %");
		form->addRow("Min power:", powerMinSpin);

		auto *powerMaxSpin = new QDoubleSpinBox(&dlg);
		powerMaxSpin->setRange(1.0, 100.0); powerMaxSpin->setDecimals(1);
		powerMaxSpin->setValue(settings.value(keyBase + "powerMax", 100.0).toDouble());
		powerMaxSpin->setSuffix(" %");
		form->addRow("Max power:", powerMaxSpin);

		auto *speedMinSpin = new QDoubleSpinBox(&dlg);
		speedMinSpin->setRange(1.0, 10000.0); speedMinSpin->setDecimals(0);
		speedMinSpin->setValue(settings.value(keyBase + "speedMin", 100.0).toDouble());
		speedMinSpin->setSuffix(" mm/min");
		form->addRow("Min speed:", speedMinSpin);

		auto *speedMaxSpin = new QDoubleSpinBox(&dlg);
		speedMaxSpin->setRange(1.0, 10000.0); speedMaxSpin->setDecimals(0);
		speedMaxSpin->setValue(settings.value(keyBase + "speedMax", 1500.0).toDouble());
		speedMaxSpin->setSuffix(" mm/min");
		form->addRow("Max speed:", speedMaxSpin);

		auto *colsSpin = new QSpinBox(&dlg);
		colsSpin->setRange(2, 20);
		colsSpin->setValue(settings.value(keyBase + "cols", 5).toInt());
		form->addRow("Power steps:", colsSpin);

		auto *rowsSpin = new QSpinBox(&dlg);
		rowsSpin->setRange(2, 20);
		rowsSpin->setValue(settings.value(keyBase + "rows", 5).toInt());
		form->addRow("Speed steps:", rowsSpin);

		auto *cellSizeSpin = new QDoubleSpinBox(&dlg);
		cellSizeSpin->setRange(2.0, 50.0); cellSizeSpin->setDecimals(1);
		cellSizeSpin->setValue(settings.value(keyBase + "cellSize", 10.0).toDouble());
		cellSizeSpin->setSuffix(" mm");
		form->addRow("Cell size:", cellSizeSpin);

		auto *shapeCombo = new QComboBox(&dlg);
		shapeCombo->addItem("Square", 0);
		shapeCombo->addItem("Circle", 1);
		shapeCombo->addItem("Line", 2);
		shapeCombo->addItem("Diagonal", 3);
		shapeCombo->setCurrentIndex(settings.value(keyBase + "shape", 0).toInt());
		form->addRow("Shape:", shapeCombo);

		auto *labelCheck = new QCheckBox("Add labels (power % / speed mm/min)", &dlg);
		labelCheck->setChecked(settings.value(keyBase + "labels", true).toBool());
		form->addRow(QString(), labelCheck);

		auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
		outer->addWidget(buttons);
		connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
		connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
		positionGeneratorDialog(&dlg);

		if (dlg.exec() != QDialog::Accepted) return;

		// Save settings
		settings.setValue(keyBase + "powerMin", powerMinSpin->value());
		settings.setValue(keyBase + "powerMax", powerMaxSpin->value());
		settings.setValue(keyBase + "speedMin", speedMinSpin->value());
		settings.setValue(keyBase + "speedMax", speedMaxSpin->value());
		settings.setValue(keyBase + "cols", colsSpin->value());
		settings.setValue(keyBase + "rows", rowsSpin->value());
		settings.setValue(keyBase + "cellSize", cellSizeSpin->value());
		settings.setValue(keyBase + "shape", shapeCombo->currentIndex());
		settings.setValue(keyBase + "labels", labelCheck->isChecked());

		// Build config
		laserapp::MaterialTestConfig cfg;
		cfg.powerMinPct = powerMinSpin->value();
		cfg.powerMaxPct = powerMaxSpin->value();
		cfg.speedMinMmMin = speedMinSpin->value();
		cfg.speedMaxMmMin = speedMaxSpin->value();
		cfg.powerSteps = colsSpin->value();
		cfg.speedSteps = rowsSpin->value();
		cfg.cellWidthMm = cellSizeSpin->value();
		cfg.cellHeightMm = cellSizeSpin->value();
		cfg.shape = static_cast<laserapp::TestGridShape>(shapeCombo->currentIndex());
		cfg.showLabels = labelCheck->isChecked();

		laserapp::MaterialTestResult result = laserapp::generateMaterialTest(cfg);

		// Insert cells as shapes on separate layers (one per power level)
		laserapp::SvgDocument before = *structuredDoc_;
		laserapp::SvgDocument after = makeGeneratorBaseDocument();
		const QVector<int> layers = ensureGeneratorLayers(after, colsSpin->value(), QStringLiteral("Test"));
		QVector<int> newIndices;

		const QPointF delta = [&]() {
			const QRectF wa = workAreaRect();
			return QPointF(wa.center().x() - result.totalBounds.center().x(),
						   wa.center().y() - result.totalBounds.center().y());
		}();

		for (const auto &cell : result.cells) {
			const int layerIdx = layers[std::clamp(static_cast<int>(cell.col), 0, static_cast<int>(layers.size()) - 1)];
			const QColor c = after.layers[layerIdx].color;
			// Set the layer's speed and power to match this cell
			after.layers[layerIdx].feedRateMmPerMin = cell.speedMmMin;
			after.layers[layerIdx].powerS = cell.powerS;

			laserapp::SvgShape s;
			s.type = laserapp::SvgShapeType::Rect;
			s.layerIndex = layerIdx;
			s.rect = cell.bounds;
			s.translate = delta;
			s.style.stroke = c;
			s.style.fillNone = true;
			newIndices.push_back(after.shapes.size());
			after.shapes.push_back(std::move(s));

			// Add label
			if (cfg.showLabels) {
				const QString lbl = QString("%1%/%2").arg(cell.powerPct, 0, 'f', 0).arg(cell.speedMmMin, 0, 'f', 0);
				laserapp::SvgShape t;
				t.type = laserapp::SvgShapeType::Text;
				t.layerIndex = layerIdx;
				t.p1 = QPointF(cell.bounds.left(), cell.bounds.top() - 1.0);
				t.translate = delta;
				t.text = lbl;
				t.fontSize = std::max(2.0, cellSizeSpin->value() * 0.25);
				t.style.fillNone = false;
				t.style.fill = c;
				t.style.stroke = Qt::transparent;
				newIndices.push_back(after.shapes.size());
				after.shapes.push_back(std::move(t));
			}
		}

		pendingReselectIndices_ = newIndices;
		undoStack_.push(new ReplaceDocumentCommand(this, "Generate Material Test Grid", before, after));
		statusBar()->showMessage(QString("Generated %1×%2 material test grid (%3 cells).")
			.arg(colsSpin->value()).arg(rowsSpin->value()).arg(result.cells.size()), 4000);
	}





void MainWindow::generateCardboardBox() {

		if (!ensureStructuredForGenerator(QStringLiteral("Generate Cardboard Box"))) {

			return;

		}



		QSettings settings;

		const QString keyBase = QStringLiteral("Generators/CardboardBox/");

		auto readD = [&](const QString &k, double def) -> double { return settings.value(k, def).toDouble(); };

		auto readI = [&](const QString &k, int def) -> int { return settings.value(k, def).toInt(); };

		auto readB = [&](const QString &k, bool def) -> bool { return settings.value(k, def).toBool(); };



		QDialog dlg(this);

		dlg.setWindowTitle(QStringLiteral("📦 Generate Cardboard Box"));

		dlg.setMinimumWidth(520);

		QVBoxLayout *outer = nullptr;

		auto *form = createScrollableGeneratorForm(dlg, &outer);



		const double unitToMm = mmPerDocumentUnit();

		const bool useInches = (documentUnits_ == DocumentUnits::Inches);

		const QString unitSuffix = useInches ? QStringLiteral(" in") : QStringLiteral(" mm");



		// Header

		{

			auto *headerLayout = new QHBoxLayout();

			auto *iconLabel = new QLabel(QStringLiteral("📦"), &dlg);

			iconLabel->setStyleSheet("font-size: 24px; margin-right: 10px;");

			headerLayout->addWidget(iconLabel);

			auto *headerText = new QLabel(QStringLiteral("Generates CUT paths + SCORE fold lines for corrugated cardboard (multiple styles)"), &dlg);

			headerText->setStyleSheet("font-size: 13px; color: #cccccc; font-weight: normal;");

			headerText->setWordWrap(true);

			headerLayout->addWidget(headerText, 1);

			headerLayout->addStretch();

			outer->insertLayout(0, headerLayout);

		}



		auto *styleCombo = new QComboBox(&dlg);

		styleCombo->addItem(QStringLiteral("RSC (FEFCO 0201)"), int(cardboard::BoxStyle::Rsc0201));

		styleCombo->addItem(QStringLiteral("Half Slotted (FEFCO 0200)"), int(cardboard::BoxStyle::HalfSlotted0200));

		styleCombo->addItem(QStringLiteral("Full Overlap (FEFCO 0203)"), int(cardboard::BoxStyle::FullOverlap0203));

		styleCombo->addItem(QStringLiteral("Mailer (Tuck Top)"), int(cardboard::BoxStyle::MailerTuckTop));

		styleCombo->addItem(QStringLiteral("Tray"), int(cardboard::BoxStyle::Tray));

		styleCombo->addItem(QStringLiteral("Two-Piece (Lid + Base)"), int(cardboard::BoxStyle::TwoPieceLidAndBase));

		styleCombo->addItem(QStringLiteral("Pizza Folder"), int(cardboard::BoxStyle::PizzaFolder));

		styleCombo->addItem(QStringLiteral("Custom Slotted (02xx)"), int(cardboard::BoxStyle::CustomSlotted02xx));

		styleCombo->addItem(QStringLiteral("Custom Folder (04xx)"), int(cardboard::BoxStyle::CustomFolder04xx));

		styleCombo->setCurrentIndex(std::clamp(readI(keyBase + QStringLiteral("style"), 0), 0, styleCombo->count() - 1));

		form->addRow(QStringLiteral("Style:"), styleCombo);



		auto *dimModeCombo = new QComboBox(&dlg);

		dimModeCombo->addItem(QStringLiteral("Internal dimensions"), int(cardboard::DimensionMode::Internal));

		dimModeCombo->addItem(QStringLiteral("External dimensions"), int(cardboard::DimensionMode::External));

		dimModeCombo->setCurrentIndex(std::clamp(readI(keyBase + QStringLiteral("dimMode"), 0), 0, 1));

		form->addRow(QStringLiteral("Dimension mode:"), dimModeCombo);



		auto *lenSpin = new QDoubleSpinBox(&dlg);

		lenSpin->setDecimals(useInches ? 3 : 2);

		lenSpin->setRange(useInches ? 0.1 : 1.0, useInches ? 200.0 : 5000.0);

		lenSpin->setValue(readD(keyBase + QStringLiteral("length"), useInches ? 8.0 : 200.0));

		lenSpin->setSuffix(unitSuffix);

		form->addRow(QStringLiteral("Length:"), lenSpin);



		auto *widSpin = new QDoubleSpinBox(&dlg);

		widSpin->setDecimals(useInches ? 3 : 2);

		widSpin->setRange(useInches ? 0.1 : 1.0, useInches ? 200.0 : 5000.0);

		widSpin->setValue(readD(keyBase + QStringLiteral("width"), useInches ? 6.0 : 150.0));

		widSpin->setSuffix(unitSuffix);

		form->addRow(QStringLiteral("Width:"), widSpin);



		auto *hSpin = new QDoubleSpinBox(&dlg);

		hSpin->setDecimals(useInches ? 3 : 2);

		hSpin->setRange(useInches ? 0.1 : 1.0, useInches ? 200.0 : 5000.0);

		hSpin->setValue(readD(keyBase + QStringLiteral("height"), useInches ? 5.0 : 120.0));

		hSpin->setSuffix(unitSuffix);

		form->addRow(QStringLiteral("Height:"), hSpin);



		auto *thicknessSpin = new QDoubleSpinBox(&dlg);

		thicknessSpin->setDecimals(useInches ? 3 : 2);

		thicknessSpin->setRange(useInches ? 0.01 : 0.1, useInches ? 1.0 : 25.0);

		thicknessSpin->setValue(readD(keyBase + QStringLiteral("thickness"), useInches ? 0.125 : 3.0));

		thicknessSpin->setSuffix(unitSuffix);

		thicknessSpin->setToolTip(QStringLiteral("Cardboard thickness (caliper). Used for fold allowance heuristics."));

		form->addRow(QStringLiteral("Material thickness:"), thicknessSpin);



		auto *foldAllowanceSpin = new QDoubleSpinBox(&dlg);

		foldAllowanceSpin->setDecimals(useInches ? 3 : 2);

		foldAllowanceSpin->setRange(0.0, useInches ? 1.0 : 25.0);

		foldAllowanceSpin->setValue(readD(keyBase + QStringLiteral("foldAllowance"), 0.0));

		foldAllowanceSpin->setSuffix(unitSuffix);

		foldAllowanceSpin->setToolTip(QStringLiteral("0 = auto (use material thickness). Tune if your scored folds are too tight/loose."));

		form->addRow(QStringLiteral("Fold allowance (0=auto):"), foldAllowanceSpin);



		auto *glueSpin = new QDoubleSpinBox(&dlg);

		glueSpin->setDecimals(useInches ? 3 : 2);

		glueSpin->setRange(useInches ? 0.1 : 1.0, useInches ? 20.0 : 500.0);

		glueSpin->setValue(readD(keyBase + QStringLiteral("glueFlap"), useInches ? 1.0 : 25.0));

		glueSpin->setSuffix(unitSuffix);

		form->addRow(QStringLiteral("Glue flap width:"), glueSpin);



		auto *topFlapsCheck = new QCheckBox(QStringLiteral("Include top flaps"), &dlg);

		topFlapsCheck->setChecked(readB(keyBase + QStringLiteral("includeTopFlaps"), true));

		form->addRow(topFlapsCheck);



		auto *bottomFlapsCheck = new QCheckBox(QStringLiteral("Include bottom flaps"), &dlg);

		bottomFlapsCheck->setChecked(readB(keyBase + QStringLiteral("includeBottomFlaps"), true));

		form->addRow(bottomFlapsCheck);



		auto *autoFlapsCheck = new QCheckBox(QStringLiteral("Auto flap sizes (RSC defaults)"), &dlg);

		autoFlapsCheck->setChecked(readB(keyBase + QStringLiteral("autoFlaps"), true));

		form->addRow(autoFlapsCheck);



		auto *separateEndFlapsCheck = new QCheckBox(QStringLiteral("Separate top/bottom flap sizes"), &dlg);

		separateEndFlapsCheck->setChecked(readB(keyBase + QStringLiteral("separateEndFlaps"), false));

		form->addRow(separateEndFlapsCheck);



		auto *majorFlapSpin = new QDoubleSpinBox(&dlg);

		majorFlapSpin->setDecimals(useInches ? 3 : 2);

		majorFlapSpin->setRange(0.0, useInches ? 200.0 : 5000.0);

		majorFlapSpin->setValue(readD(keyBase + QStringLiteral("majorFlap"), 0.0));

		majorFlapSpin->setSuffix(unitSuffix);

		majorFlapSpin->setEnabled(!autoFlapsCheck->isChecked());

		majorFlapSpin->setToolTip(QStringLiteral("Major flaps are attached to the Length panels."));

		form->addRow(QStringLiteral("Major flap length:"), majorFlapSpin);



		auto *minorFlapSpin = new QDoubleSpinBox(&dlg);

		minorFlapSpin->setDecimals(useInches ? 3 : 2);

		minorFlapSpin->setRange(0.0, useInches ? 200.0 : 5000.0);

		minorFlapSpin->setValue(readD(keyBase + QStringLiteral("minorFlap"), 0.0));

		minorFlapSpin->setSuffix(unitSuffix);

		minorFlapSpin->setEnabled(!autoFlapsCheck->isChecked());

		minorFlapSpin->setToolTip(QStringLiteral("Minor flaps are attached to the Width panels."));

		form->addRow(QStringLiteral("Minor flap length:"), minorFlapSpin);



		auto *flapGapSpin = new QDoubleSpinBox(&dlg);

		flapGapSpin->setDecimals(useInches ? 3 : 2);

		flapGapSpin->setRange(0.0, useInches ? 1.0 : 25.0);

		flapGapSpin->setValue(readD(keyBase + QStringLiteral("flapGap"), useInches ? 0.12 : 3.0));

		flapGapSpin->setSuffix(unitSuffix);

		flapGapSpin->setToolTip(QStringLiteral("Gap between opposing flaps when closed. Implemented by shortening each flap by gap/2."));

		form->addRow(QStringLiteral("Flap gap:"), flapGapSpin);



		auto *bottomAutoFlapsCheck = new QCheckBox(QStringLiteral("Bottom: auto flap sizes"), &dlg);

		bottomAutoFlapsCheck->setChecked(readB(keyBase + QStringLiteral("bottom/autoFlaps"), true));

		form->addRow(bottomAutoFlapsCheck);



		auto *bottomMajorFlapSpin = new QDoubleSpinBox(&dlg);

		bottomMajorFlapSpin->setDecimals(useInches ? 3 : 2);

		bottomMajorFlapSpin->setRange(0.0, useInches ? 200.0 : 5000.0);

		bottomMajorFlapSpin->setValue(readD(keyBase + QStringLiteral("bottom/majorFlap"), 0.0));

		bottomMajorFlapSpin->setSuffix(unitSuffix);

		bottomMajorFlapSpin->setToolTip(QStringLiteral("Bottom major flaps (Length panels)."));

		form->addRow(QStringLiteral("Bottom major flap length:"), bottomMajorFlapSpin);



		auto *bottomMinorFlapSpin = new QDoubleSpinBox(&dlg);

		bottomMinorFlapSpin->setDecimals(useInches ? 3 : 2);

		bottomMinorFlapSpin->setRange(0.0, useInches ? 200.0 : 5000.0);

		bottomMinorFlapSpin->setValue(readD(keyBase + QStringLiteral("bottom/minorFlap"), 0.0));

		bottomMinorFlapSpin->setSuffix(unitSuffix);

		bottomMinorFlapSpin->setToolTip(QStringLiteral("Bottom minor flaps (Width panels)."));

		form->addRow(QStringLiteral("Bottom minor flap length:"), bottomMinorFlapSpin);



		auto *bottomFlapGapSpin = new QDoubleSpinBox(&dlg);

		bottomFlapGapSpin->setDecimals(useInches ? 3 : 2);

		bottomFlapGapSpin->setRange(0.0, useInches ? 1.0 : 25.0);

		bottomFlapGapSpin->setValue(readD(keyBase + QStringLiteral("bottom/flapGap"), useInches ? 0.12 : 3.0));

		bottomFlapGapSpin->setSuffix(unitSuffix);

		bottomFlapGapSpin->setToolTip(QStringLiteral("Bottom flap gap (shortens bottom flaps by gap/2)."));

		form->addRow(QStringLiteral("Bottom flap gap:"), bottomFlapGapSpin);



		auto *includeLabelsCheck = new QCheckBox(QStringLiteral("Include labels"), &dlg);

		includeLabelsCheck->setChecked(readB(keyBase + QStringLiteral("labels"), true));

		form->addRow(includeLabelsCheck);



		auto *includeFluteCheck = new QCheckBox(QStringLiteral("Include flute direction arrow"), &dlg);

		includeFluteCheck->setChecked(readB(keyBase + QStringLiteral("fluteArrow"), true));

		form->addRow(includeFluteCheck);



		auto *fluteCombo = new QComboBox(&dlg);

		fluteCombo->addItem(QStringLiteral("Flute along height"), int(cardboard::FluteDirection::AlongHeight));

		fluteCombo->addItem(QStringLiteral("Flute around box"), int(cardboard::FluteDirection::AroundBox));

		fluteCombo->setCurrentIndex(std::clamp(readI(keyBase + QStringLiteral("fluteDir"), 0), 0, 1));

		form->addRow(QStringLiteral("Flute direction:"), fluteCombo);



		// Mailer options

		auto *mailerGroup = new QGroupBox(QStringLiteral("Mailer options"), &dlg);

		auto *mailerForm = new QFormLayout(mailerGroup);

		mailerForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);



		auto *lidClearSpin = new QDoubleSpinBox(&dlg);

		lidClearSpin->setDecimals(useInches ? 3 : 2);

		lidClearSpin->setRange(0.0, useInches ? 1.0 : 25.0);

		lidClearSpin->setValue(readD(keyBase + QStringLiteral("mailer/lidClearance"), 0.0));

		lidClearSpin->setSuffix(unitSuffix);

		lidClearSpin->setToolTip(QStringLiteral("Extra clearance added to lid panel. 0 = auto (material thickness)."));

		mailerForm->addRow(QStringLiteral("Lid clearance (0=auto):"), lidClearSpin);



		auto *tuckSpin = new QDoubleSpinBox(&dlg);

		tuckSpin->setDecimals(useInches ? 3 : 2);

		tuckSpin->setRange(0.0, useInches ? 20.0 : 5000.0);

		tuckSpin->setValue(readD(keyBase + QStringLiteral("mailer/tuckFlap"), 0.0));

		tuckSpin->setSuffix(unitSuffix);

		tuckSpin->setToolTip(QStringLiteral("Tuck flap length. 0 = auto (~0.6 * height)."));

		mailerForm->addRow(QStringLiteral("Tuck flap (0=auto):"), tuckSpin);



		auto *dustSpin = new QDoubleSpinBox(&dlg);

		dustSpin->setDecimals(useInches ? 3 : 2);

		dustSpin->setRange(0.0, useInches ? 20.0 : 5000.0);

		dustSpin->setValue(readD(keyBase + QStringLiteral("mailer/dustFlap"), 0.0));

		dustSpin->setSuffix(unitSuffix);

		dustSpin->setToolTip(QStringLiteral("Side dust flaps length. 0 = auto (~0.6 * height)."));

		mailerForm->addRow(QStringLiteral("Dust flaps (0=auto):"), dustSpin);



		auto *thumbNotchesCheck = new QCheckBox(QStringLiteral("Include thumb notches"), &dlg);

		thumbNotchesCheck->setChecked(readB(keyBase + QStringLiteral("mailer/thumbNotches"), true));

		mailerForm->addRow(QString(), thumbNotchesCheck);



		auto *thumbRadiusSpin = new QDoubleSpinBox(&dlg);

		thumbRadiusSpin->setDecimals(useInches ? 3 : 1);

		thumbRadiusSpin->setRange(useInches ? 0.05 : 1.0, useInches ? 2.0 : 50.0);

		thumbRadiusSpin->setValue(readD(keyBase + QStringLiteral("mailer/thumbRadius"), useInches ? 0.25 : 6.0));

		thumbRadiusSpin->setSuffix(unitSuffix);

		mailerForm->addRow(QStringLiteral("Notch radius:"), thumbRadiusSpin);



		auto *folderAdvancedCheck = new QCheckBox(QStringLiteral("Advanced folder controls"), &dlg);

		folderAdvancedCheck->setChecked(readB(keyBase + QStringLiteral("mailer/advanced"), false));

		mailerForm->addRow(QString(), folderAdvancedCheck);



		auto *includeSideWallsCheck = new QCheckBox(QStringLiteral("Include side walls"), &dlg);

		includeSideWallsCheck->setChecked(readB(keyBase + QStringLiteral("mailer/includeSideWalls"), true));

		mailerForm->addRow(QString(), includeSideWallsCheck);



		auto *includeFrontWallCheck = new QCheckBox(QStringLiteral("Include front wall"), &dlg);

		includeFrontWallCheck->setChecked(readB(keyBase + QStringLiteral("mailer/includeFrontWall"), true));

		mailerForm->addRow(QString(), includeFrontWallCheck);



		auto *includeLidCheck = new QCheckBox(QStringLiteral("Include lid"), &dlg);

		includeLidCheck->setChecked(readB(keyBase + QStringLiteral("mailer/includeLid"), true));

		mailerForm->addRow(QString(), includeLidCheck);



		auto *sideWallSpin = new QDoubleSpinBox(&dlg);

		sideWallSpin->setDecimals(useInches ? 3 : 2);

		sideWallSpin->setRange(0.0, useInches ? 20.0 : 5000.0);

		sideWallSpin->setValue(readD(keyBase + QStringLiteral("mailer/sideWall"), 0.0));

		sideWallSpin->setSuffix(unitSuffix);

		mailerForm->addRow(QStringLiteral("Side wall (0=auto):"), sideWallSpin);



		auto *frontWallSpin = new QDoubleSpinBox(&dlg);

		frontWallSpin->setDecimals(useInches ? 3 : 2);

		frontWallSpin->setRange(0.0, useInches ? 20.0 : 5000.0);

		frontWallSpin->setValue(readD(keyBase + QStringLiteral("mailer/frontWall"), 0.0));

		frontWallSpin->setSuffix(unitSuffix);

		mailerForm->addRow(QStringLiteral("Front wall (0=auto):"), frontWallSpin);



		auto *backWallSpin = new QDoubleSpinBox(&dlg);

		backWallSpin->setDecimals(useInches ? 3 : 2);

		backWallSpin->setRange(0.0, useInches ? 20.0 : 5000.0);

		backWallSpin->setValue(readD(keyBase + QStringLiteral("mailer/backWall"), 0.0));

		backWallSpin->setSuffix(unitSuffix);

		mailerForm->addRow(QStringLiteral("Back wall (0=auto):"), backWallSpin);



		form->addRow(mailerGroup);



		auto *twoPieceGroup = new QGroupBox(QStringLiteral("Two-piece options"), &dlg);

		auto *twoPieceForm = new QFormLayout(twoPieceGroup);

		twoPieceForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

		auto *twoPieceClearSpin = new QDoubleSpinBox(&dlg);

		twoPieceClearSpin->setDecimals(useInches ? 3 : 2);

		twoPieceClearSpin->setRange(0.0, useInches ? 1.0 : 25.0);

		twoPieceClearSpin->setValue(readD(keyBase + QStringLiteral("twoPiece/lidClearance"), 0.0));

		twoPieceClearSpin->setSuffix(unitSuffix);

		twoPieceForm->addRow(QStringLiteral("Lid clearance (0=auto):"), twoPieceClearSpin);

		auto *twoPieceGapSpin = new QDoubleSpinBox(&dlg);

		twoPieceGapSpin->setDecimals(useInches ? 3 : 2);

		twoPieceGapSpin->setRange(0.0, useInches ? 5.0 : 200.0);

		twoPieceGapSpin->setValue(readD(keyBase + QStringLiteral("twoPiece/layoutGap"), useInches ? 0.4 : 10.0));

		twoPieceGapSpin->setSuffix(unitSuffix);

		twoPieceForm->addRow(QStringLiteral("Layout gap:"), twoPieceGapSpin);

		form->addRow(twoPieceGroup);



		auto *trayGroup = new QGroupBox(QStringLiteral("Tray options"), &dlg);

		auto *trayForm = new QFormLayout(trayGroup);

		trayForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

		auto *trayReliefSpin = new QDoubleSpinBox(&dlg);

		trayReliefSpin->setDecimals(useInches ? 3 : 2);

		trayReliefSpin->setRange(0.0, useInches ? 1.0 : 25.0);

		trayReliefSpin->setValue(readD(keyBase + QStringLiteral("tray/cornerRelief"), 0.0));

		trayReliefSpin->setSuffix(unitSuffix);

		trayReliefSpin->setToolTip(QStringLiteral("Corner relief at tray corners. 0 = auto (material thickness)."));

		trayForm->addRow(QStringLiteral("Corner relief (0=auto):"), trayReliefSpin);

		form->addRow(trayGroup);



		// Preview helper: map generated shapes to a QPainterPath in document coordinates.

		auto shapesToPreviewPath = [&](const QVector<laserapp::SvgShape> &shapes, const QPointF &extraTranslate) -> QPainterPath {

			QPainterPath pp;

			for (const auto &s : shapes) {

				if (s.type == laserapp::SvgShapeType::Text) continue;

				const QTransform tr = s.transform * QTransform::fromTranslate(s.translate.x() + extraTranslate.x(), s.translate.y() + extraTranslate.y());

				if (s.type == laserapp::SvgShapeType::Path) {

					pp.addPath(tr.map(s.path));

				} else if (s.type == laserapp::SvgShapeType::Rect) {

					pp.addRect(tr.mapRect(s.rect));

				} else if (s.type == laserapp::SvgShapeType::Polygon) {

					QPainterPath poly;

					if (!s.points.isEmpty()) {

						poly.moveTo(s.points[0]);

						for (int i = 1; i < s.points.size(); ++i) poly.lineTo(s.points[i]);

						poly.closeSubpath();

						pp.addPath(tr.map(poly));

					}

				}

			}

			return pp;

		};



		auto buildParams = [&]() -> cardboard::Params {

			cardboard::Params p;

			p.style = cardboard::BoxStyle(styleCombo->currentData().toInt());

			p.dimMode = cardboard::DimensionMode(dimModeCombo->currentData().toInt());

			p.lengthMm = lenSpin->value() * unitToMm;

			p.widthMm = widSpin->value() * unitToMm;

			p.heightMm = hSpin->value() * unitToMm;

			p.materialThicknessMm = thicknessSpin->value() * unitToMm;

			p.foldAllowanceMm = foldAllowanceSpin->value() * unitToMm;

			p.glueFlapMm = glueSpin->value() * unitToMm;

			p.includeTopFlaps = topFlapsCheck->isChecked();

			p.includeBottomFlaps = bottomFlapsCheck->isChecked();

			p.includeLabels = includeLabelsCheck->isChecked();

			p.includeFluteArrow = includeFluteCheck->isChecked();

			p.fluteDirection = cardboard::FluteDirection(fluteCombo->currentData().toInt());

			p.flaps.autoSize = autoFlapsCheck->isChecked();

			p.flaps.majorLenMm = majorFlapSpin->value() * unitToMm;

			p.flaps.minorLenMm = minorFlapSpin->value() * unitToMm;

			p.flaps.gapMm = flapGapSpin->value() * unitToMm;

			p.separateEndFlaps = separateEndFlapsCheck->isChecked();

			p.topFlaps = p.flaps;

			p.bottomFlaps.autoSize = bottomAutoFlapsCheck->isChecked();

			p.bottomFlaps.majorLenMm = bottomMajorFlapSpin->value() * unitToMm;

			p.bottomFlaps.minorLenMm = bottomMinorFlapSpin->value() * unitToMm;

			p.bottomFlaps.gapMm = bottomFlapGapSpin->value() * unitToMm;

			p.mailer.lidClearanceMm = lidClearSpin->value() * unitToMm;

			p.mailer.tuckFlapMm = tuckSpin->value() * unitToMm;

			p.mailer.dustFlapMm = dustSpin->value() * unitToMm;

			p.mailer.includeThumbNotches = thumbNotchesCheck->isChecked();

			p.mailer.thumbNotchRadiusMm = thumbRadiusSpin->value() * unitToMm;

			p.mailer.includeSideWalls = includeSideWallsCheck->isChecked();

			p.mailer.includeFrontWall = includeFrontWallCheck->isChecked();

			p.mailer.includeLid = includeLidCheck->isChecked();

			p.mailer.sideWallMm = sideWallSpin->value() * unitToMm;

			p.mailer.frontWallMm = frontWallSpin->value() * unitToMm;

			p.mailer.backWallMm = backWallSpin->value() * unitToMm;

			p.twoPiece.lidClearanceMm = twoPieceClearSpin->value() * unitToMm;

			p.twoPiece.layoutGapMm = twoPieceGapSpin->value() * unitToMm;

			p.tray.cornerReliefMm = trayReliefSpin->value() * unitToMm;

			// Keep stroke widths small but visible.

			p.cutStrokeWidthMm = 0.2;

			p.scoreStrokeWidthMm = 0.2;

			return p;

		};



		auto updatePreview = [&]() {

			if (!preview_) return;

			const auto p = buildParams();

			const auto r = cardboard::makeBoxNet(p);

			if (r.cutShapes.isEmpty() && r.scoreShapes.isEmpty()) {

				preview_->clearExternalPreview(&dlg, "cardboardBox");

				return;

			}

			const QRectF wa = workAreaRect();

			const QPointF delta(wa.center().x() - r.bounds.center().x(), wa.center().y() - r.bounds.center().y());

			QPainterPath cutP = shapesToPreviewPath(r.cutShapes, delta);

			QPainterPath scoreP = shapesToPreviewPath(r.scoreShapes, delta);

			QPainterPath annoP = shapesToPreviewPath(r.labelShapes, delta);

			preview_->setExternalPreview(

				&dlg,

				QStringLiteral("cardboardBox"),

				QVector<QPainterPath>{ cutP, scoreP, annoP },

				QVector<QColor>{ QColor(255, 90, 90, 220), QColor(90, 220, 255, 220), QColor(200, 200, 200, 160) },

				true);

		};



		updatePreview();

		auto hookPreviewD = [&](QDoubleSpinBox *spin) {

			connect(spin, qOverload<double>(&QDoubleSpinBox::valueChanged), &dlg, [=](double) { updatePreview(); });

		};

		hookPreviewD(lenSpin);

		hookPreviewD(widSpin);

		hookPreviewD(hSpin);

		hookPreviewD(thicknessSpin);

		hookPreviewD(foldAllowanceSpin);

		hookPreviewD(glueSpin);

		hookPreviewD(majorFlapSpin);

		hookPreviewD(minorFlapSpin);

		hookPreviewD(flapGapSpin);

		hookPreviewD(bottomMajorFlapSpin);

		hookPreviewD(bottomMinorFlapSpin);

		hookPreviewD(bottomFlapGapSpin);

		hookPreviewD(lidClearSpin);

		hookPreviewD(tuckSpin);

		hookPreviewD(dustSpin);

		hookPreviewD(thumbRadiusSpin);

		hookPreviewD(sideWallSpin);

		hookPreviewD(frontWallSpin);

		hookPreviewD(backWallSpin);

		hookPreviewD(twoPieceClearSpin);

		hookPreviewD(twoPieceGapSpin);

		hookPreviewD(trayReliefSpin);

		connect(dimModeCombo, qOverload<int>(&QComboBox::currentIndexChanged), &dlg, [=](int) { updatePreview(); });

		connect(styleCombo, qOverload<int>(&QComboBox::currentIndexChanged), &dlg, [=](int) {

			const auto style = cardboard::BoxStyle(styleCombo->currentData().toInt());

			const bool mailer = (style == cardboard::BoxStyle::MailerTuckTop || style == cardboard::BoxStyle::PizzaFolder);

			const bool tray = (style == cardboard::BoxStyle::Tray);

			const bool twoPiece = (style == cardboard::BoxStyle::TwoPieceLidAndBase);

			mailerGroup->setVisible(mailer);

			trayGroup->setVisible(tray);

			twoPieceGroup->setVisible(twoPiece);

			const bool rscLike = !(mailer || tray || twoPiece);

			glueSpin->setEnabled(rscLike);

			topFlapsCheck->setEnabled(rscLike);

			bottomFlapsCheck->setEnabled(rscLike);

			autoFlapsCheck->setEnabled(rscLike);

			majorFlapSpin->setEnabled(rscLike && !autoFlapsCheck->isChecked());

			minorFlapSpin->setEnabled(rscLike && !autoFlapsCheck->isChecked());

			flapGapSpin->setEnabled(rscLike);

			updatePreview();

		});

		connect(includeLabelsCheck, &QCheckBox::toggled, &dlg, [=](bool) { updatePreview(); });

		connect(includeFluteCheck, &QCheckBox::toggled, &dlg, [=](bool) { updatePreview(); });

		connect(fluteCombo, qOverload<int>(&QComboBox::currentIndexChanged), &dlg, [=](int) { updatePreview(); });

		connect(autoFlapsCheck, &QCheckBox::toggled, &dlg, [=](bool on) {

			majorFlapSpin->setEnabled(!on);

			minorFlapSpin->setEnabled(!on);

			updatePreview();

		});

		connect(separateEndFlapsCheck, &QCheckBox::toggled, &dlg, [=](bool) { updatePreview(); });

		connect(bottomAutoFlapsCheck, &QCheckBox::toggled, &dlg, [=](bool) { updatePreview(); });

		connect(folderAdvancedCheck, &QCheckBox::toggled, &dlg, [=](bool) { updatePreview(); });

		connect(includeSideWallsCheck, &QCheckBox::toggled, &dlg, [=](bool) { updatePreview(); });

		connect(includeFrontWallCheck, &QCheckBox::toggled, &dlg, [=](bool) { updatePreview(); });

		connect(includeLidCheck, &QCheckBox::toggled, &dlg, [=](bool) { updatePreview(); });

		connect(topFlapsCheck, &QCheckBox::toggled, &dlg, [=](bool) { updatePreview(); });

		connect(bottomFlapsCheck, &QCheckBox::toggled, &dlg, [=](bool) { updatePreview(); });

		connect(thumbNotchesCheck, &QCheckBox::toggled, &dlg, [=](bool) { updatePreview(); });



		// Initial visibility state.

		{

			const auto style = cardboard::BoxStyle(styleCombo->currentData().toInt());

			const bool mailer = (style == cardboard::BoxStyle::MailerTuckTop || style == cardboard::BoxStyle::PizzaFolder);

			const bool tray = (style == cardboard::BoxStyle::Tray);

			const bool twoPiece = (style == cardboard::BoxStyle::TwoPieceLidAndBase);

			mailerGroup->setVisible(mailer);

			trayGroup->setVisible(tray);

			twoPieceGroup->setVisible(twoPiece);

			const bool rscLike = !(mailer || tray || twoPiece);

			glueSpin->setEnabled(rscLike);

			topFlapsCheck->setEnabled(rscLike);

			bottomFlapsCheck->setEnabled(rscLike);

			autoFlapsCheck->setEnabled(rscLike);

			majorFlapSpin->setEnabled(rscLike && !autoFlapsCheck->isChecked());

			minorFlapSpin->setEnabled(rscLike && !autoFlapsCheck->isChecked());

			flapGapSpin->setEnabled(rscLike);

		}



		auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);

		outer->addWidget(buttons);

		connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);

		connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

		positionGeneratorDialog(&dlg);



		if (dlg.exec() != QDialog::Accepted) {

			if (preview_) preview_->clearExternalPreview(&dlg, "cardboardBox");

			return;

		}

		if (preview_) preview_->clearExternalPreview(&dlg, "cardboardBox");



		// Persist settings (store in document units for consistency with UI)

		settings.setValue(keyBase + QStringLiteral("style"), styleCombo->currentIndex());

		settings.setValue(keyBase + QStringLiteral("dimMode"), dimModeCombo->currentIndex());

		settings.setValue(keyBase + QStringLiteral("length"), lenSpin->value());

		settings.setValue(keyBase + QStringLiteral("width"), widSpin->value());

		settings.setValue(keyBase + QStringLiteral("height"), hSpin->value());

		settings.setValue(keyBase + QStringLiteral("thickness"), thicknessSpin->value());

		settings.setValue(keyBase + QStringLiteral("foldAllowance"), foldAllowanceSpin->value());

		settings.setValue(keyBase + QStringLiteral("glueFlap"), glueSpin->value());

		settings.setValue(keyBase + QStringLiteral("includeTopFlaps"), topFlapsCheck->isChecked());

		settings.setValue(keyBase + QStringLiteral("includeBottomFlaps"), bottomFlapsCheck->isChecked());

		settings.setValue(keyBase + QStringLiteral("autoFlaps"), autoFlapsCheck->isChecked());

		settings.setValue(keyBase + QStringLiteral("majorFlap"), majorFlapSpin->value());

		settings.setValue(keyBase + QStringLiteral("minorFlap"), minorFlapSpin->value());

		settings.setValue(keyBase + QStringLiteral("flapGap"), flapGapSpin->value());

		settings.setValue(keyBase + QStringLiteral("separateEndFlaps"), separateEndFlapsCheck->isChecked());

		settings.setValue(keyBase + QStringLiteral("bottom/autoFlaps"), bottomAutoFlapsCheck->isChecked());

		settings.setValue(keyBase + QStringLiteral("bottom/majorFlap"), bottomMajorFlapSpin->value());

		settings.setValue(keyBase + QStringLiteral("bottom/minorFlap"), bottomMinorFlapSpin->value());

		settings.setValue(keyBase + QStringLiteral("bottom/flapGap"), bottomFlapGapSpin->value());

		settings.setValue(keyBase + QStringLiteral("labels"), includeLabelsCheck->isChecked());

		settings.setValue(keyBase + QStringLiteral("fluteArrow"), includeFluteCheck->isChecked());

		settings.setValue(keyBase + QStringLiteral("fluteDir"), fluteCombo->currentIndex());

		settings.setValue(keyBase + QStringLiteral("mailer/lidClearance"), lidClearSpin->value());

		settings.setValue(keyBase + QStringLiteral("mailer/tuckFlap"), tuckSpin->value());

		settings.setValue(keyBase + QStringLiteral("mailer/dustFlap"), dustSpin->value());

		settings.setValue(keyBase + QStringLiteral("mailer/thumbNotches"), thumbNotchesCheck->isChecked());

		settings.setValue(keyBase + QStringLiteral("mailer/thumbRadius"), thumbRadiusSpin->value());

		settings.setValue(keyBase + QStringLiteral("mailer/advanced"), folderAdvancedCheck->isChecked());

		settings.setValue(keyBase + QStringLiteral("mailer/includeSideWalls"), includeSideWallsCheck->isChecked());

		settings.setValue(keyBase + QStringLiteral("mailer/includeFrontWall"), includeFrontWallCheck->isChecked());

		settings.setValue(keyBase + QStringLiteral("mailer/includeLid"), includeLidCheck->isChecked());

		settings.setValue(keyBase + QStringLiteral("mailer/sideWall"), sideWallSpin->value());

		settings.setValue(keyBase + QStringLiteral("mailer/frontWall"), frontWallSpin->value());

		settings.setValue(keyBase + QStringLiteral("mailer/backWall"), backWallSpin->value());

		settings.setValue(keyBase + QStringLiteral("twoPiece/lidClearance"), twoPieceClearSpin->value());

		settings.setValue(keyBase + QStringLiteral("twoPiece/layoutGap"), twoPieceGapSpin->value());

		settings.setValue(keyBase + QStringLiteral("tray/cornerRelief"), trayReliefSpin->value());



		const auto p = buildParams();

		const auto r = cardboard::makeBoxNet(p);

		if (r.cutShapes.isEmpty() && r.scoreShapes.isEmpty()) {

			QMessageBox::warning(this, "Generate Cardboard Box", "Invalid parameters (empty geometry)." );

			return;

		}



		laserapp::SvgDocument before = *structuredDoc_;

		laserapp::SvgDocument after = makeGeneratorBaseDocument();

		if (after.layers.isEmpty()) {

			laserapp::SvgLayer l;

			l.name = QStringLiteral("Layer 1");

			l.color = nextLayerColor(0);

			after.layers.push_back(l);

		}

		int cutLayerIdx = activeLayerIndex_;

		if (cutLayerIdx < 0 || cutLayerIdx >= after.layers.size()) cutLayerIdx = 0;



		// Add dedicated SCORE + LABEL layers.

		laserapp::SvgLayer scoreLayer = after.layers[cutLayerIdx];

		scoreLayer.name = uniqueLayerName(after.layers, QStringLiteral("Cardboard Score"));

		// Theme-friendly accent (slightly cyan-shifted highlight).

		scoreLayer.color = generatorAccent(-25, 0.08);

		scoreLayer.opType = laserapp::LayerOperationType::Engrave;

		scoreLayer.engraveMode = laserapp::EngraveMode::Line;

		const int scoreLayerIdx = after.layers.size();

		after.layers.push_back(std::move(scoreLayer));



		laserapp::SvgLayer labelLayer = after.layers[cutLayerIdx];

		labelLayer.name = uniqueLayerName(after.layers, QStringLiteral("Cardboard Labels"));

		labelLayer.color = generatorNeutral(0.75);

		labelLayer.opType = laserapp::LayerOperationType::Label;

		labelLayer.engraveMode = laserapp::EngraveMode::Line;

		labelLayer.locked = false;

		const int labelLayerIdx = after.layers.size();

		after.layers.push_back(std::move(labelLayer));



		const QRectF wa = workAreaRect();

		const QPointF delta(wa.center().x() - r.bounds.center().x(), wa.center().y() - r.bounds.center().y());



		QVector<int> newIndices;

		// CUT

		for (auto s : r.cutShapes) {

			s.layerIndex = cutLayerIdx;

			s.style.stroke = after.layers[cutLayerIdx].color;

			s.style.fillNone = true;

			s.style.fill = Qt::transparent;

			s.translate += delta;

			newIndices.push_back(after.shapes.size());

			after.shapes.push_back(std::move(s));

		}

		// SCORE

		for (auto s : r.scoreShapes) {

			s.layerIndex = scoreLayerIdx;

			s.style.stroke = after.layers[scoreLayerIdx].color;

			s.style.fillNone = true;

			s.style.fill = Qt::transparent;

			s.translate += delta;

			newIndices.push_back(after.shapes.size());

			after.shapes.push_back(std::move(s));

		}

		// LABELS

		for (auto s : r.labelShapes) {

			s.layerIndex = labelLayerIdx;

			if (s.type == laserapp::SvgShapeType::Text) {

				s.style.fillNone = false;

				s.style.fill = after.layers[labelLayerIdx].color;

				s.style.stroke = Qt::transparent;

				s.style.strokeWidth = 0.0;

			} else {

				s.style.stroke = after.layers[labelLayerIdx].color;

				s.style.fillNone = true;

				s.style.fill = Qt::transparent;

			}

			s.translate += delta;

			newIndices.push_back(after.shapes.size());

			after.shapes.push_back(std::move(s));

		}



		pendingReselectIndices_ = newIndices;

		undoStack_.push(new ReplaceDocumentCommand(this, "Generate Cardboard Box", before, after));

	}

void MainWindow::generateMapSign() {

		if (!ensureStructuredForGenerator(QStringLiteral("Generate Map Sign"))) {

			return;

		}



		QSettings settings;

		const QString keyBase = QStringLiteral("Generators/MapSign/");

		auto readD = [&](const QString &k, double def) -> double { return settings.value(k, def).toDouble(); };

		auto readI = [&](const QString &k, int def) -> int { return settings.value(k, def).toInt(); };

		auto readB = [&](const QString &k, bool def) -> bool { return settings.value(k, def).toBool(); };

		auto readS = [&](const QString &k, const QString &def) -> QString { return settings.value(k, def).toString(); };



		QDialog dlg(this);

		dlg.setWindowTitle(QStringLiteral("🗺️ Generate Map Sign"));

		dlg.setMinimumWidth(720);

		dlg.setSizeGripEnabled(true);

		{

			QScreen *screen = this->screen();

			if (!screen) {

				screen = QGuiApplication::primaryScreen();

			}

			const QRect avail = screen ? screen->availableGeometry() : QRect(0, 0, 1920, 1080);

			const int targetW = std::min(avail.width() - 80, 980);

			const int targetH = std::min(avail.height() - 80, 760);

			dlg.setMinimumHeight(std::min(640, targetH));

			dlg.resize(targetW, targetH);

		}

		QVBoxLayout *outer = nullptr;

		auto *form = createScrollableGeneratorForm(dlg, &outer);



		// Header

		{

			auto *headerLayout = new QHBoxLayout();

			auto *iconLabel = new QLabel(QStringLiteral("🗺️"), &dlg);

			iconLabel->setStyleSheet("font-size: 24px; margin-right: 10px;");

			headerLayout->addWidget(iconLabel);

			auto *headerText = new QLabel(QStringLiteral("Fetch OpenStreetMap vectors (roads/water/parks) and place them as native LaserApp shapes + layers."), &dlg);

			headerText->setStyleSheet("font-size: 13px; color: #cccccc; font-weight: normal;");

			headerText->setWordWrap(true);

			headerLayout->addWidget(headerText, 1);

			headerLayout->addStretch();

			outer->insertLayout(0, headerLayout);

		}



		// Style preset

		auto *stylePresetCombo = new QComboBox(&dlg);

		stylePresetCombo->addItem(QStringLiteral("Simple map (engrave)"), 0);

		stylePresetCombo->addItem(QStringLiteral("Layered wall map (raised roads)"), 1);

		const int presetDefault = settings.contains(keyBase + QStringLiteral("stylePreset"))

			? std::clamp(readI(keyBase + QStringLiteral("stylePreset"), 0), 0, 1)

			: 1;

		stylePresetCombo->setCurrentIndex(presetDefault);

		stylePresetCombo->setToolTip(QStringLiteral("Applies a set of defaults so entering an address produces a good-looking layered result quickly."));

		form->addRow(QStringLiteral("Style preset:"), stylePresetCombo);



		// Providers

		const QVector<QPair<QString, QUrl>> overpassProviders = {

			{QStringLiteral("Overpass.de"), QUrl(QStringLiteral("https://overpass-api.de/api/interpreter"))},

			{QStringLiteral("Kumi"), QUrl(QStringLiteral("https://overpass.kumi.systems/api/interpreter"))},

			{QStringLiteral("NCHC"), QUrl(QStringLiteral("https://overpass.nchc.org.tw/api/interpreter"))},

		};

		const QVector<QPair<QString, QUrl>> geocodeProviders = {

			{QStringLiteral("Nominatim (OSM)"), QUrl(QStringLiteral("https://nominatim.openstreetmap.org/search"))},

		};



		auto *overpassProviderCombo = new QComboBox(&dlg);

		overpassProviderCombo->addItem(QStringLiteral("Auto (fallback)"), QStringLiteral("auto"));

		for (const auto &p : overpassProviders) {

			overpassProviderCombo->addItem(p.first, p.second.toString());

		}

		const QString savedOverpass = settings.value(keyBase + QStringLiteral("providers/overpass"), QStringLiteral("auto")).toString();

		{

			int idx = 0;

			for (int i = 0; i < overpassProviderCombo->count(); ++i) {

			}

			overpassProviderCombo->setCurrentIndex(idx);

		}

		overpassProviderCombo->setToolTip(QStringLiteral("Which Overpass endpoint to use. Auto will try multiple endpoints on failure/rate limiting."));

		form->addRow(QStringLiteral("Overpass provider:"), overpassProviderCombo);



		auto *geocodeProviderCombo = new QComboBox(&dlg);

		geocodeProviderCombo->addItem(QStringLiteral("Auto (fallback)"), QStringLiteral("auto"));

		for (const auto &p : geocodeProviders) {

			geocodeProviderCombo->addItem(p.first, p.second.toString());

		}

		const QString savedGeocode = settings.value(keyBase + QStringLiteral("providers/geocode"), QStringLiteral("auto")).toString();

		{

			int idx = 0;

			for (int i = 0; i < geocodeProviderCombo->count(); ++i) {

				if (geocodeProviderCombo->itemData(i).toString() == savedGeocode) { idx = i; break; }

			}

			geocodeProviderCombo->setCurrentIndex(idx);

		}

		geocodeProviderCombo->setToolTip(QStringLiteral("Which geocoding provider to use for address lookup. Auto will try fallbacks."));

		form->addRow(QStringLiteral("Geocoding provider:"), geocodeProviderCombo);



		// Location search

		auto *queryEdit = new QLineEdit(&dlg);

		queryEdit->setPlaceholderText(QStringLiteral("Search location (e.g. 'Paris, France' or '1600 Amphitheatre Parkway')"));

		queryEdit->setText(readS(keyBase + QStringLiteral("query"), QString()));

		queryEdit->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);

		queryEdit->setMinimumWidth(0);

		auto *geocodeBtn = new QPushButton(QStringLiteral("Lookup"), &dlg);

		geocodeBtn->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);

		geocodeBtn->setMinimumWidth(90);

		form->addRow(QStringLiteral("Location:"), queryEdit);

		// Place Lookup on its own row so it is always visible without resizing.

		form->addRow(QString(), geocodeBtn);



		// Bounding box inputs (south, west, north, east)

		auto makeCoord = [&](double minV, double maxV, int dec, double def) {

			auto *s = new QDoubleSpinBox(&dlg);

			s->setRange(minV, maxV);

			s->setDecimals(dec);

			s->setSingleStep(0.0005);

			s->setValue(def);

			return s;

		};

		auto *southSpin = makeCoord(-90.0, 90.0, 7, readD(keyBase + QStringLiteral("bbox/south"), 48.8530));

		auto *westSpin = makeCoord(-180.0, 180.0, 7, readD(keyBase + QStringLiteral("bbox/west"), 2.3300));

		auto *northSpin = makeCoord(-90.0, 90.0, 7, readD(keyBase + QStringLiteral("bbox/north"), 48.8710));

		auto *eastSpin = makeCoord(-180.0, 180.0, 7, readD(keyBase + QStringLiteral("bbox/east"), 2.3600));

		auto *bboxRow = new QHBoxLayout();

		bboxRow->addWidget(new QLabel(QStringLiteral("S:"), &dlg));

		bboxRow->addWidget(southSpin);

		bboxRow->addWidget(new QLabel(QStringLiteral("W:"), &dlg));

		bboxRow->addWidget(westSpin);

		bboxRow->addWidget(new QLabel(QStringLiteral("N:"), &dlg));

		bboxRow->addWidget(northSpin);

		bboxRow->addWidget(new QLabel(QStringLiteral("E:"), &dlg));

		bboxRow->addWidget(eastSpin);

		form->addRow(QStringLiteral("BBox:"), bboxRow);



		// Zoom helper: adjusts bbox around its center (useful for detail).

		auto *zoomCombo = new QComboBox(&dlg);

		zoomCombo->addItem(QStringLiteral("0.5× (zoom out)"), 0.5);

		zoomCombo->addItem(QStringLiteral("1×"), 1.0);

		zoomCombo->addItem(QStringLiteral("2× (zoom in)"), 2.0);

		zoomCombo->addItem(QStringLiteral("4× (zoom in)"), 4.0);

		const double savedZoom = readD(keyBase + QStringLiteral("bbox/zoom"), 1.0);

		int zoomIndex = 1;

		for (int i = 0; i < zoomCombo->count(); ++i) {

			if (std::abs(zoomCombo->itemData(i).toDouble() - savedZoom) < 1e-9) {

				zoomIndex = i;

				break;

			}

		}

		zoomCombo->setCurrentIndex(zoomIndex);

		zoomCombo->setToolTip(QStringLiteral("Zoom changes the bbox size around its center. Smaller bbox = more detail.\nTip: after you manually edit bbox numbers, zoom resets to 1×."));

		form->addRow(QStringLiteral("Zoom:"), zoomCombo);



		double baseSouth = southSpin->value();

		double baseWest = westSpin->value();

		double baseNorth = northSpin->value();

		double baseEast = eastSpin->value();

		auto refreshBaseBBox = [&]() {

			baseSouth = southSpin->value();

			baseWest = westSpin->value();

			baseNorth = northSpin->value();

			baseEast = eastSpin->value();

			QSignalBlocker b(*zoomCombo);

			zoomCombo->setCurrentIndex(1); // 1×

		};

		auto applyZoomToBBox = [&](double zoomFactor) {

			if (!(zoomFactor > 0.0) || !std::isfinite(zoomFactor)) return;

			const double cLat = 0.5 * (baseSouth + baseNorth);

			const double cLon = 0.5 * (baseWest + baseEast);

			const double halfLat = 0.5 * (baseNorth - baseSouth) / zoomFactor;

			const double halfLon = 0.5 * (baseEast - baseWest) / zoomFactor;

			auto clamp = [](double v, double lo, double hi) {

				return std::min(hi, std::max(lo, v));

			};

			double s = clamp(cLat - halfLat, -90.0, 90.0);

			double n = clamp(cLat + halfLat, -90.0, 90.0);

			double w = clamp(cLon - halfLon, -180.0, 180.0);

			double e = clamp(cLon + halfLon, -180.0, 180.0);

			// Keep ordering valid even if clamped.

			if (!(s < n)) {

				const double mid = 0.5 * (s + n);

				s = mid - 1e-7;

				n = mid + 1e-7;

			}

			if (!(w < e)) {

				const double mid = 0.5 * (w + e);

				w = mid - 1e-7;

				e = mid + 1e-7;

			}

			{

				QSignalBlocker bs(*southSpin);

				QSignalBlocker bw(*westSpin);

				QSignalBlocker bn(*northSpin);

				QSignalBlocker be(*eastSpin);

				southSpin->setValue(s);

				westSpin->setValue(w);

				northSpin->setValue(n);

				eastSpin->setValue(e);

			}

		};

		QObject::connect(southSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), &dlg, [&](double) { if (southSpin->hasFocus()) refreshBaseBBox(); });

		QObject::connect(westSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), &dlg, [&](double) { if (westSpin->hasFocus()) refreshBaseBBox(); });

		QObject::connect(northSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), &dlg, [&](double) { if (northSpin->hasFocus()) refreshBaseBBox(); });

		QObject::connect(eastSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), &dlg, [&](double) { if (eastSpin->hasFocus()) refreshBaseBBox(); });

		QObject::connect(zoomCombo, qOverload<int>(&QComboBox::currentIndexChanged), &dlg, [&](int) {

			applyZoomToBBox(zoomCombo->currentData().toDouble());

		});

		// Apply saved zoom once at startup.

		applyZoomToBBox(zoomCombo->currentData().toDouble());



		// Interactive map preview

		auto *mapGroup = new QGroupBox(QStringLiteral("Map Preview (interactive)"), &dlg);

		auto *mapLayout = new QVBoxLayout(mapGroup);

		mapLayout->setContentsMargins(8, 8, 8, 8);

		mapLayout->setSpacing(6);

		auto *mapView = new MapTileView(mapGroup);

		mapView->setMinimumHeight(240);

		mapView->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

		auto *linkMapCheck = new QCheckBox(QStringLiteral("Sync bbox to map view"), &dlg);

		linkMapCheck->setChecked(true);

		linkMapCheck->setToolTip(QStringLiteral("When enabled, panning/zooming the map updates the bbox fields."));

		mapLayout->addWidget(mapView, 1);

		mapLayout->addWidget(linkMapCheck);

		form->addRow(mapGroup);



		bool updatingFromMap = false;

		auto updateMapFromBBox = [&]() {

			if (updatingFromMap) return;

			mapView->setBBox(southSpin->value(), westSpin->value(), northSpin->value(), eastSpin->value());

		};

		mapView->setOnViewChanged([&](double s, double w, double n, double e) {

			if (!linkMapCheck->isChecked()) return;

			updatingFromMap = true;

			{

				QSignalBlocker bs(*southSpin);

				QSignalBlocker bw(*westSpin);

				QSignalBlocker bn(*northSpin);

				QSignalBlocker be(*eastSpin);

				southSpin->setValue(s);

				westSpin->setValue(w);

				northSpin->setValue(n);

				eastSpin->setValue(e);

			}

			refreshBaseBBox();

			updatingFromMap = false;

		});

		QObject::connect(linkMapCheck, &QCheckBox::toggled, &dlg, [&](bool on) {

			mapView->setLinkBBox(on);

			if (on) updateMapFromBBox();

		});

		QObject::connect(southSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), &dlg, [&](double) { updateMapFromBBox(); });

		QObject::connect(westSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), &dlg, [&](double) { updateMapFromBBox(); });

		QObject::connect(northSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), &dlg, [&](double) { updateMapFromBBox(); });

		QObject::connect(eastSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), &dlg, [&](double) { updateMapFromBBox(); });

		QObject::connect(zoomCombo, qOverload<int>(&QComboBox::currentIndexChanged), &dlg, [&](int) { updateMapFromBBox(); });

		updateMapFromBBox();



		// Pan controls (move bbox center by a percentage of its current span).

		auto *panStepSpin = new QDoubleSpinBox(&dlg);

		panStepSpin->setRange(1.0, 50.0);

		panStepSpin->setDecimals(1);

		panStepSpin->setSuffix(QStringLiteral("%"));

		panStepSpin->setValue(readD(keyBase + QStringLiteral("bbox/panStepPct"), 10.0));

		panStepSpin->setToolTip(QStringLiteral("Move the bbox center by this percent of its current width/height."));

		form->addRow(QStringLiteral("Pan step:"), panStepSpin);



		auto *panWidget = new QWidget(&dlg);

		auto *panGrid = new QGridLayout(panWidget);

		panGrid->setContentsMargins(0, 0, 0, 0);

		panGrid->setHorizontalSpacing(6);

		panGrid->setVerticalSpacing(4);

		auto *panUp = makeTextToolButton(&dlg, QStringLiteral("↑"), QStringLiteral("Pan north"));

		auto *panDown = makeTextToolButton(&dlg, QStringLiteral("↓"), QStringLiteral("Pan south"));

		auto *panLeft = makeTextToolButton(&dlg, QStringLiteral("←"), QStringLiteral("Pan west"));

		auto *panRight = makeTextToolButton(&dlg, QStringLiteral("→"), QStringLiteral("Pan east"));

		panGrid->addWidget(panUp, 0, 1);

		panGrid->addWidget(panLeft, 1, 0);

		panGrid->addWidget(panRight, 1, 2);

		panGrid->addWidget(panDown, 2, 1);

		form->addRow(QStringLiteral("Pan:"), panWidget);



		auto panBBox = [&](double dLonFrac, double dLatFrac) {

			const double z = zoomCombo->currentData().toDouble();

			double s = southSpin->value();

			double n = northSpin->value();

			double w = westSpin->value();

			double e = eastSpin->value();

			const double spanLat = std::max(1e-9, n - s);

			const double spanLon = std::max(1e-9, e - w);

			const double dy = spanLat * dLatFrac;

			const double dx = spanLon * dLonFrac;

			s += dy; n += dy; w += dx; e += dx;

			// Clamp to world bounds while preserving span.

			if (s < -90.0) { n += (-90.0 - s); s = -90.0; }

			if (n > 90.0) { s -= (n - 90.0); n = 90.0; }

			if (w < -180.0) { e += (-180.0 - w); w = -180.0; }

			if (e > 180.0) { w -= (e - 180.0); e = 180.0; }

			// Update base bbox so zoom changes remain centered.

			const double cLat = 0.5 * (s + n);

			const double cLon = 0.5 * (w + e);

			const double halfLatBase = 0.5 * (n - s) * std::max(1.0, z);

			const double halfLonBase = 0.5 * (e - w) * std::max(1.0, z);

			baseSouth = cLat - halfLatBase;

			baseNorth = cLat + halfLatBase;

			baseWest = cLon - halfLonBase;

			baseEast = cLon + halfLonBase;

			applyZoomToBBox(std::max(1.0, z));

		};



		auto stepFrac = [&]() { return panStepSpin->value() / 100.0; };

		QObject::connect(panUp, &QToolButton::clicked, &dlg, [&]() { panBBox(0.0, stepFrac()); });

		QObject::connect(panDown, &QToolButton::clicked, &dlg, [&]() { panBBox(0.0, -stepFrac()); });

		QObject::connect(panLeft, &QToolButton::clicked, &dlg, [&]() { panBBox(-stepFrac(), 0.0); });

		QObject::connect(panRight, &QToolButton::clicked, &dlg, [&]() { panBBox(stepFrac(), 0.0); });



		// Output size

		auto *wSpin = new QDoubleSpinBox(&dlg);

		wSpin->setRange(10.0, 5000.0);

		wSpin->setDecimals(2);

		wSpin->setSuffix(QStringLiteral(" mm"));

		wSpin->setValue(readD(keyBase + QStringLiteral("widthMm"), 300.0));

		form->addRow(QStringLiteral("Sign width:"), wSpin);

		auto *hSpin = new QDoubleSpinBox(&dlg);

		hSpin->setRange(10.0, 5000.0);

		hSpin->setDecimals(2);

		hSpin->setSuffix(QStringLiteral(" mm"));

		hSpin->setValue(readD(keyBase + QStringLiteral("heightMm"), 200.0));

		form->addRow(QStringLiteral("Sign height:"), hSpin);

		auto *marginSpin = new QDoubleSpinBox(&dlg);

		marginSpin->setRange(0.0, 500.0);

		marginSpin->setDecimals(2);

		marginSpin->setSuffix(QStringLiteral(" mm"));

		marginSpin->setValue(readD(keyBase + QStringLiteral("marginMm"), 8.0));

		form->addRow(QStringLiteral("Margin:"), marginSpin);



		// Feature toggles

		auto *roadsCheck = new QCheckBox(QStringLiteral("Roads (highways)"), &dlg);

		roadsCheck->setChecked(readB(keyBase + QStringLiteral("roads"), true));

		auto *roadsPiecesCheck = new QCheckBox(QStringLiteral("Roads as raised pieces (CUT)"), &dlg);

		roadsPiecesCheck->setChecked(readB(keyBase + QStringLiteral("roadsPieces"), false));

		bool roadsPiecesTouched = false;

		QObject::connect(roadsPiecesCheck, &QCheckBox::toggled, &dlg, [&](bool) { roadsPiecesTouched = true; });

		auto *waterCheck = new QCheckBox(QStringLiteral("Water (lakes/rivers)"), &dlg);

		waterCheck->setChecked(readB(keyBase + QStringLiteral("water"), true));

		auto *parksCheck = new QCheckBox(QStringLiteral("Parks"), &dlg);

		parksCheck->setChecked(readB(keyBase + QStringLiteral("parks"), false));

		form->addRow(QString(), roadsCheck);

		form->addRow(QString(), roadsPiecesCheck);

		form->addRow(QString(), waterCheck);

		form->addRow(QString(), parksCheck);



		// Panelization

		auto *panelColsSpin = new QSpinBox(&dlg);

		panelColsSpin->setRange(1, 32);

		panelColsSpin->setValue(std::clamp(settings.value(keyBase + QStringLiteral("panels/cols"), 1).toInt(), 1, 32));

		form->addRow(QStringLiteral("Panels (columns):"), panelColsSpin);

		auto *panelRowsSpin = new QSpinBox(&dlg);

		panelRowsSpin->setRange(1, 32);

		panelRowsSpin->setValue(std::clamp(settings.value(keyBase + QStringLiteral("panels/rows"), 1).toInt(), 1, 32));

		form->addRow(QStringLiteral("Panels (rows):"), panelRowsSpin);

		auto *panelGapSpin = new QDoubleSpinBox(&dlg);

		panelGapSpin->setRange(0.0, 200.0);

		panelGapSpin->setDecimals(2);

		panelGapSpin->setSuffix(QStringLiteral(" mm"));

		panelGapSpin->setValue(readD(keyBase + QStringLiteral("panels/gapMm"), 8.0));

		panelGapSpin->setToolTip(QStringLiteral("Spacing between panels on the canvas for cutting/layout. This does not create a gap in the assembled sign."));

		form->addRow(QStringLiteral("Panel spacing (layout):"), panelGapSpin);



		// Output add-ons

		auto *basePlateCheck = new QCheckBox(QStringLiteral("Add base plate (ENGRAVE FILL)"), &dlg);

		basePlateCheck->setChecked(readB(keyBase + QStringLiteral("basePlate"), false));

		bool basePlateTouched = false;

		QObject::connect(basePlateCheck, &QCheckBox::toggled, &dlg, [&](bool) { basePlateTouched = true; });

		form->addRow(QString(), basePlateCheck);



		auto *alignHolesCheck = new QCheckBox(QStringLiteral("Add alignment/mount holes (CUT)"), &dlg);

		alignHolesCheck->setChecked(readB(keyBase + QStringLiteral("alignHoles"), false));

		form->addRow(QString(), alignHolesCheck);

		auto *alignHoleDiaSpin = new QDoubleSpinBox(&dlg);

		alignHoleDiaSpin->setRange(0.5, 50.0);

		alignHoleDiaSpin->setDecimals(2);

		alignHoleDiaSpin->setSuffix(QStringLiteral(" mm"));

		alignHoleDiaSpin->setValue(readD(keyBase + QStringLiteral("alignHoleDiaMm"), 3.0));

		form->addRow(QStringLiteral("Hole diameter:"), alignHoleDiaSpin);

		auto *alignHoleInsetSpin = new QDoubleSpinBox(&dlg);

		alignHoleInsetSpin->setRange(0.0, 200.0);

		alignHoleInsetSpin->setDecimals(2);

		alignHoleInsetSpin->setSuffix(QStringLiteral(" mm"));

		alignHoleInsetSpin->setValue(readD(keyBase + QStringLiteral("alignHoleInsetMm"), 8.0));

		form->addRow(QStringLiteral("Hole inset:"), alignHoleInsetSpin);

		auto syncAlignEnabled = [&]() {

			const bool en = alignHolesCheck->isChecked();

			alignHoleDiaSpin->setEnabled(en);

			alignHoleInsetSpin->setEnabled(en);

		};

		syncAlignEnabled();

		QObject::connect(alignHolesCheck, &QCheckBox::toggled, &dlg, [&](bool) { syncAlignEnabled(); });



		auto maybeAutoStyleForPanels = [&]() {

			const int totalPanels = std::max(1, panelColsSpin->value()) * std::max(1, panelRowsSpin->value());

			if (totalPanels > 1) {

				if (!roadsPiecesTouched && !roadsPiecesCheck->isChecked()) {

					roadsPiecesCheck->setChecked(true);

				}

				if (!basePlateTouched && !basePlateCheck->isChecked()) {

					basePlateCheck->setChecked(true);

				}

			}

		};

		QObject::connect(panelColsSpin, qOverload<int>(&QSpinBox::valueChanged), &dlg, [&](int) { maybeAutoStyleForPanels(); });

		QObject::connect(panelRowsSpin, qOverload<int>(&QSpinBox::valueChanged), &dlg, [&](int) { maybeAutoStyleForPanels(); });

		maybeAutoStyleForPanels();



		// Styling

		auto *roadDetailCombo = new QComboBox(&dlg);

		roadDetailCombo->addItem(QStringLiteral("Major roads only"), 0);

		roadDetailCombo->addItem(QStringLiteral("City roads"), 1);

		roadDetailCombo->addItem(QStringLiteral("Neighborhood (denser)"), 2);

		roadDetailCombo->addItem(QStringLiteral("All ways (very dense)"), 3);

		roadDetailCombo->setCurrentIndex(std::clamp(readI(keyBase + QStringLiteral("roadDetail"), 1), 0, 3));

		roadDetailCombo->setToolTip(QStringLiteral("Controls which highway classes are fetched from OSM. For more detail, either zoom in (smaller bbox) or pick a denser road preset."));

		form->addRow(QStringLiteral("Road detail:"), roadDetailCombo);



		auto *roadStrokeSpin = new QDoubleSpinBox(&dlg);

		roadStrokeSpin->setRange(0.05, 5.0);

		roadStrokeSpin->setDecimals(3);

		roadStrokeSpin->setSingleStep(0.05);

		roadStrokeSpin->setSuffix(QStringLiteral(" mm"));

		roadStrokeSpin->setValue(readD(keyBase + QStringLiteral("roadStrokeMm"), 0.25));

		roadStrokeSpin->setToolTip(QStringLiteral("Linework stroke width (or, if 'raised pieces' is enabled, the road piece width)."));

		form->addRow(QStringLiteral("Road width:"), roadStrokeSpin);

		auto *waterStrokeSpin = new QDoubleSpinBox(&dlg);

		waterStrokeSpin->setRange(0.05, 5.0);

		waterStrokeSpin->setDecimals(3);

		waterStrokeSpin->setSingleStep(0.05);

		waterStrokeSpin->setSuffix(QStringLiteral(" mm"));

		waterStrokeSpin->setValue(readD(keyBase + QStringLiteral("waterStrokeMm"), 0.35));

		form->addRow(QStringLiteral("Water stroke:"), waterStrokeSpin);



		auto *borderCheck = new QCheckBox(QStringLiteral("Add border cut rectangle"), &dlg);

		borderCheck->setChecked(readB(keyBase + QStringLiteral("border"), true));

		form->addRow(QString(), borderCheck);



		auto *attribCheck = new QCheckBox(QStringLiteral("Add OSM attribution label"), &dlg);

		attribCheck->setChecked(readB(keyBase + QStringLiteral("attrib"), true));

		form->addRow(QString(), attribCheck);



		// Apply style preset defaults

		bool applyingPreset = false;

		auto setZoomFactor = [&](double factor) {

			for (int i = 0; i < zoomCombo->count(); ++i) {

				if (std::abs(zoomCombo->itemData(i).toDouble() - factor) < 1e-9) {

					zoomCombo->setCurrentIndex(i);

					return;

				}

			}

		};

		auto applyPreset = [&]() {

			if (applyingPreset) return;

			applyingPreset = true;

			const int preset = stylePresetCombo->currentData().toInt();

			if (preset == 0) {

				// Simple engrave map

				panelColsSpin->setValue(1);

				panelRowsSpin->setValue(1);

				panelGapSpin->setValue(8.0);

				roadsPiecesCheck->setChecked(false);

				basePlateCheck->setChecked(false);

				alignHolesCheck->setChecked(false);

				roadDetailCombo->setCurrentIndex(1);

				setZoomFactor(1.0);

				roadStrokeSpin->setValue(0.25);

				waterStrokeSpin->setValue(0.35);

				borderCheck->setChecked(true);

				waterCheck->setChecked(true);

				parksCheck->setChecked(false);

			} else {

				// Layered wall map (raised roads)

				panelColsSpin->setValue(3);

				panelRowsSpin->setValue(2);

				panelGapSpin->setValue(10.0);

				roadsPiecesCheck->setChecked(true);

				basePlateCheck->setChecked(true);

				alignHolesCheck->setChecked(true);

				alignHoleDiaSpin->setValue(3.0);

				alignHoleInsetSpin->setValue(8.0);

				roadDetailCombo->setCurrentIndex(2);

				setZoomFactor(2.0);

				roadStrokeSpin->setValue(1.25);

				waterStrokeSpin->setValue(0.35);

				borderCheck->setChecked(true);

				waterCheck->setChecked(true);

				parksCheck->setChecked(false);

			}

			syncAlignEnabled();

			maybeAutoStyleForPanels();

			applyingPreset = false;

		};

		QObject::connect(stylePresetCombo, qOverload<int>(&QComboBox::currentIndexChanged), &dlg, [&](int) { applyPreset(); });

		applyPreset();



		auto *statusLabel = new QLabel(&dlg);

		statusLabel->setStyleSheet("color: #aaaaaa;");

		statusLabel->setWordWrap(true);

		statusLabel->setText(QStringLiteral("Tip: expand the bbox for more streets, or shrink it for simpler art."));

		form->addRow(QStringLiteral("Status:"), statusLabel);



		auto buildParams = [&]() -> laserapp::mapsign::Params {

			laserapp::mapsign::Params mp;

			mp.bbox.south = southSpin->value();

			mp.bbox.west = westSpin->value();

			mp.bbox.north = northSpin->value();

			mp.bbox.east = eastSpin->value();

			mp.widthMm = wSpin->value();

			mp.heightMm = hSpin->value();

			mp.marginMm = marginSpin->value();

			mp.panelCols = panelColsSpin->value();

			mp.panelRows = panelRowsSpin->value();

			mp.panelGapMm = panelGapSpin->value();

			mp.includeRoads = roadsCheck->isChecked();

			mp.roadDetailPreset = roadDetailCombo->currentData().toInt();

			// Simplification presets in mm. Lower = more detail.

			switch (std::clamp(mp.roadDetailPreset, 0, 3)) {

				case 0: mp.simplifyEpsMm = 0.30; break;

				case 1: mp.simplifyEpsMm = 0.15; break;

				case 2: mp.simplifyEpsMm = 0.07; break;

				case 3: mp.simplifyEpsMm = 0.03; break;

			}

			mp.includeWater = waterCheck->isChecked();

			mp.includeParks = parksCheck->isChecked();

			mp.roadsAsRaisedPieces = roadsPiecesCheck->isChecked();

			mp.addBorderCut = borderCheck->isChecked();

			mp.roadStrokeMm = roadStrokeSpin->value();

			mp.waterStrokeMm = waterStrokeSpin->value();

			return mp;

		};



		auto httpGet = [&](const QUrl &url, int timeoutMs, QString *errOut) -> QByteArray {

			QNetworkAccessManager nam;

			QNetworkRequest req(url);

			req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("AxisGlam/1.0"));

			req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);

			QNetworkReply *reply = nam.get(req);

			QEventLoop loop;

			QTimer timer;

			timer.setSingleShot(true);

			QObject::connect(&timer, &QTimer::timeout, reply, &QNetworkReply::abort);

			QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);

			timer.start(timeoutMs);

			loop.exec();

			const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();

			if (reply->error() != QNetworkReply::NoError || status >= 400) {

				if (errOut) {

					const QString msg = (status > 0)

						? QStringLiteral("HTTP %1: %2").arg(status).arg(reply->errorString())

						: reply->errorString();

					*errOut = msg;

				}

				reply->deleteLater();

				return {};

			}

			const QByteArray body = reply->readAll();

			reply->deleteLater();

			return body;

		};



		auto httpPostPlain = [&](const QUrl &url, const QByteArray &payload, int timeoutMs, QString *errOut) -> QByteArray {

			QNetworkAccessManager nam;

			QNetworkRequest req(url);

			req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("AxisGlam/1.0"));

			req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("text/plain"));

			req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);

			QNetworkReply *reply = nam.post(req, payload);

			QEventLoop loop;

			QTimer timer;

			timer.setSingleShot(true);

			QObject::connect(&timer, &QTimer::timeout, reply, &QNetworkReply::abort);

			QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);

			timer.start(timeoutMs);

			loop.exec();

			const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();

			if (reply->error() != QNetworkReply::NoError || status >= 400) {

				if (errOut) {

					const QString msg = (status > 0)

						? QStringLiteral("HTTP %1: %2").arg(status).arg(reply->errorString())

						: reply->errorString();

					*errOut = msg;

				}

				reply->deleteLater();

				return {};

			}

			const QByteArray body = reply->readAll();

			reply->deleteLater();

			return body;

		};



		const QString overpassLastGoodKey = keyBase + QStringLiteral("providers/overpassLastGood");

		const QString geocodeLastGoodKey = keyBase + QStringLiteral("providers/geocodeLastGood");



		auto buildProviderOrder = [&](QComboBox *combo, const QVector<QPair<QString, QUrl>> &providers, const QString &lastGoodKey) -> QVector<QPair<QString, QUrl>> {

			QVector<QPair<QString, QUrl>> out;

			const QString sel = combo->currentData().toString();

			if (sel != QStringLiteral("auto")) {

				const QUrl first(sel);

				// Try selected first, then fall back to the remainder.

				out.push_back({combo->currentText(), first});

				for (const auto &p : providers) {

					if (p.second == first) continue;

					out.push_back(p);

				}

				return out;

			}

			// Auto mode: prefer the last-good endpoint (helps repeatability across runs)

			// then fall back to the other providers.

			const QString last = settings.value(lastGoodKey, QString()).toString().trimmed();

			if (!last.isEmpty()) {

				const QUrl lastUrl(last);

				if (lastUrl.isValid()) {

					for (const auto &p : providers) {

						if (p.second == lastUrl) {

							out.push_back(p);

							break;

						}

					}

					for (const auto &p : providers) {

						if (p.second == lastUrl) continue;

						out.push_back(p);

					}

					if (!out.isEmpty()) {

						return out;

					}

				}

			}

			return providers;

		};



		auto httpPostPlainWithFallback = [&](QComboBox *combo, const QVector<QPair<QString, QUrl>> &providers, const QString &lastGoodKey, const QByteArray &payload, int timeoutMs, QString *errOut) -> QByteArray {

			const auto order = buildProviderOrder(combo, providers, lastGoodKey);

			QStringList errs;

			for (const auto &p : order) {

				statusLabel->setText(QStringLiteral("Overpass: trying %1…").arg(p.first));

				QApplication::processEvents();

				QString e;

				const QByteArray body = httpPostPlain(p.second, payload, timeoutMs, &e);

				if (!body.isEmpty()) {

					if (combo && combo->currentData().toString() == QStringLiteral("auto")) {

						settings.setValue(lastGoodKey, p.second.toString());

					}

					if (errOut) errOut->clear();

					return body;

				}

				errs << QStringLiteral("%1 (%2)").arg(p.first, e);

			}

			if (errOut) *errOut = errs.join(QStringLiteral(" | "));

			return {};

		};



		auto httpGetWithFallback = [&](QComboBox *combo, const QVector<QPair<QString, QUrl>> &providers, const QString &lastGoodKey, const std::function<QUrl(const QUrl&)> &buildUrl, int timeoutMs, QString *errOut) -> QByteArray {

			const auto order = buildProviderOrder(combo, providers, lastGoodKey);

			QStringList errs;

			for (const auto &p : order) {

				statusLabel->setText(QStringLiteral("Geocoding: trying %1…").arg(p.first));

				QApplication::processEvents();

				QString e;

				const QUrl url = buildUrl(p.second);

				const QByteArray body = httpGet(url, timeoutMs, &e);

				if (!body.isEmpty()) {

					if (combo && combo->currentData().toString() == QStringLiteral("auto")) {

						settings.setValue(lastGoodKey, p.second.toString());

					}

					if (errOut) errOut->clear();

					return body;

				}

				errs << QStringLiteral("%1 (%2)").arg(p.first, e);

			}

			if (errOut) *errOut = errs.join(QStringLiteral(" | "));

			return {};

		};



		auto previewShapesToPath = [&](const QVector<laserapp::SvgShape> &shapes, const QPointF &extraTranslate) -> QPainterPath {

			QPainterPath pp;

			for (const auto &s : shapes) {

				if (s.type == laserapp::SvgShapeType::Text || s.type == laserapp::SvgShapeType::Image) continue;

				const QTransform tr = s.transform * QTransform::fromTranslate(s.translate.x() + extraTranslate.x(), s.translate.y() + extraTranslate.y());

				switch (s.type) {

					case laserapp::SvgShapeType::Path:

						pp.addPath(tr.map(s.path));

						break;

					case laserapp::SvgShapeType::Rect:

						pp.addRect(tr.mapRect(s.rect));

						break;

					case laserapp::SvgShapeType::Polygon:

					case laserapp::SvgShapeType::Polyline: {

						if (s.points.isEmpty()) break;

						QPainterPath poly;

						poly.moveTo(s.points[0]);

						for (int i = 1; i < s.points.size(); ++i) poly.lineTo(s.points[i]);

						if (s.type == laserapp::SvgShapeType::Polygon) poly.closeSubpath();

						pp.addPath(tr.map(poly));

						break;

					}

					default:

						break;

				}

			}

			return pp;

		};



		std::optional<laserapp::mapsign::Result> cached;

		QByteArray cachedJson;

		laserapp::mapsign::Params cachedParams;



		auto doFetchAndPreview = [&]() -> bool {

			if (!preview_) return false;

			const auto mp = buildParams();

			QString bboxErr;

			if (!mp.bbox.isValid(&bboxErr)) {

				statusLabel->setText(bboxErr);

				return false;

			}

			statusLabel->setText(QStringLiteral("Fetching map data…"));

			QApplication::setOverrideCursor(Qt::WaitCursor);

			QString err;

			const QByteArray body = laserapp::mapsign::buildOverpassQuery(mp).toUtf8();

				QByteArray json = httpPostPlainWithFallback(overpassProviderCombo, overpassProviders, overpassLastGoodKey, body, 45000, &err);

			QApplication::restoreOverrideCursor();

			if (json.isEmpty()) {

				statusLabel->setText(QStringLiteral("Overpass request failed: %1").arg(err));

				return false;

			}

			QString parseErr;

			auto r = laserapp::mapsign::generateFromOverpassJson(json, mp, &parseErr);

			if (!r.has_value()) {

				statusLabel->setText(QStringLiteral("Parse failed: %1").arg(parseErr));

				preview_->clearExternalPreview(&dlg, "mapsign");

				return false;

			}



			cached = r;

			cachedJson = json;

			cachedParams = mp;



			// Preview with panel layout + clipping.

			const QRectF wa = workAreaRect();

			const QRectF signRect = r->signRectMm;

			const int pCols = std::max(1, mp.panelCols);

			const int pRows = std::max(1, mp.panelRows);

			const double gap = std::max(0.0, mp.panelGapMm);

			const double panelW = signRect.width() / double(pCols);

			const double panelH = signRect.height() / double(pRows);

			QVector<QRectF> designPanels;

			QVector<QRectF> placementPanels;

			if (panelW > 1e-6 && panelH > 1e-6) {

				designPanels.reserve(pCols * pRows);

				placementPanels.reserve(pCols * pRows);

				for (int ry = 0; ry < pRows; ++ry) {

					for (int cx = 0; cx < pCols; ++cx) {

						const QRectF d(signRect.left() + cx * panelW, signRect.top() + ry * panelH, panelW, panelH);

						designPanels.push_back(d);

						placementPanels.push_back(d.translated(double(cx) * gap, double(ry) * gap));

					}

				}

			}

			if (designPanels.isEmpty() || placementPanels.isEmpty()) {

				designPanels = {signRect};

				placementPanels = {signRect};

			}

			QRectF placementBounds = placementPanels.first();

			for (int i = 1; i < placementPanels.size(); ++i) placementBounds = placementBounds.united(placementPanels[i]);

			const QPointF delta(wa.center().x() - placementBounds.center().x(), wa.center().y() - placementBounds.center().y());



			auto clipPathToRect = [&](const QPainterPath &in, const QRectF &rect) -> QPainterPath {

				QPainterPath clip;

				clip.addRect(rect);

				QPainterPath a = in;

				a.setFillRule(Qt::WindingFill);

				clip.setFillRule(Qt::WindingFill);

				return a.intersected(clip);

			};

			auto clipPolylinePathToRect = [&](const QPainterPath &in, const QRectF &rect) -> QPainterPath {

				auto outCode = [&](double x, double y) -> int {

					int code = 0;

					if (x < rect.left()) code |= 1;

					else if (x > rect.right()) code |= 2;

					if (y < rect.top()) code |= 4;

					else if (y > rect.bottom()) code |= 8;

					return code;

				};

				auto clipSegment = [&](QPointF p0, QPointF p1, QPointF *o0, QPointF *o1) -> bool {

					double x0 = p0.x(), y0 = p0.y();

					double x1 = p1.x(), y1 = p1.y();

					int c0 = outCode(x0, y0);

					int c1 = outCode(x1, y1);

					while (true) {

						if ((c0 | c1) == 0) {

							*o0 = QPointF(x0, y0);

							*o1 = QPointF(x1, y1);

							return true;

						}

						if ((c0 & c1) != 0) return false;

						int out = c0 ? c0 : c1;

						double x = 0.0, y = 0.0;

						if (out & 8) {

							x = x0 + (x1 - x0) * (rect.bottom() - y0) / (y1 - y0);

							y = rect.bottom();

						} else if (out & 4) {

							x = x0 + (x1 - x0) * (rect.top() - y0) / (y1 - y0);

							y = rect.top();

						} else if (out & 2) {

							y = y0 + (y1 - y0) * (rect.right() - x0) / (x1 - x0);

							x = rect.right();

						} else if (out & 1) {

							y = y0 + (y1 - y0) * (rect.left() - x0) / (x1 - x0);

							x = rect.left();

						}

						if (out == c0) {

							x0 = x; y0 = y; c0 = outCode(x0, y0);

						} else {

							x1 = x; y1 = y; c1 = outCode(x1, y1);

						}

					}

				};



				QPainterPath out;

				const QList<QPolygonF> subpaths = in.toSubpathPolygons();

				for (const QPolygonF &poly : subpaths) {

					if (poly.size() < 2) continue;

					bool hasOpen = false;

					QPointF lastOut;

					for (int i = 1; i < poly.size(); ++i) {

						QPointF a = poly[i - 1];

						QPointF b = poly[i];

						QPointF ca, cb;

						if (!clipSegment(a, b, &ca, &cb)) {

							hasOpen = false;

							continue;

						}

						if (!hasOpen || QLineF(lastOut, ca).length() > 1e-6) {

							out.moveTo(ca);

							hasOpen = true;

						}

						out.lineTo(cb);

						lastOut = cb;

					}

				}

				return out;

			};



			QPainterPath pAll;

			for (const auto &s : r->shapes) {

				if (s.type != laserapp::SvgShapeType::Path || s.path.isEmpty()) continue;

				for (int pi = 0; pi < designPanels.size(); ++pi) {

					QPainterPath clipped;

					if (s.id == QStringLiteral("roads") || s.id == QStringLiteral("water_lines")) {

						clipped = clipPolylinePathToRect(s.path, designPanels[pi]);

					} else {

						clipped = clipPathToRect(s.path, designPanels[pi]);

					}

					if (clipped.isEmpty()) continue;

					const QPointF panelOffset = placementPanels[pi].topLeft() - designPanels[pi].topLeft();

					QTransform tr;

					tr.translate(delta.x() + panelOffset.x(), delta.y() + panelOffset.y());

					pAll.addPath(tr.map(clipped));

				}

			}

			if (mp.addBorderCut) {

				for (const QRectF &pr : placementPanels) {

					QPainterPath border;

					border.addRect(pr.translated(delta));

					pAll.addPath(border);

				}

			}

			QColor c = QColor(255, 220, 0, 220);

			preview_->setExternalPreview(&dlg, QStringLiteral("mapsign"), QVector<QPainterPath>{pAll}, QVector<QColor>{c}, true);

			statusLabel->setText(QStringLiteral("Preview ready. Click OK to insert into the canvas."));

			return true;

		};



		QObject::connect(geocodeBtn, &QPushButton::clicked, &dlg, [&]() {

			const QString q = queryEdit->text().trimmed();

			if (q.isEmpty()) {

				statusLabel->setText(QStringLiteral("Enter a location to lookup."));

				return;

			}

			statusLabel->setText(QStringLiteral("Looking up location…"));

			QApplication::setOverrideCursor(Qt::WaitCursor);

			QString err;

			QUrlQuery uq;

			uq.addQueryItem(QStringLiteral("format"), QStringLiteral("json"));

			uq.addQueryItem(QStringLiteral("limit"), QStringLiteral("1"));

			uq.addQueryItem(QStringLiteral("q"), q);

			auto buildUrl = [&](const QUrl &base) {

				QUrl url = base;

				url.setQuery(uq);

				return url;

			};

			const QByteArray body = httpGetWithFallback(geocodeProviderCombo, geocodeProviders, geocodeLastGoodKey, buildUrl, 20000, &err);

			QApplication::restoreOverrideCursor();

			if (body.isEmpty()) {

				statusLabel->setText(QStringLiteral("Lookup failed: %1").arg(err));

				return;

			}

			QJsonParseError jerr;

			const QJsonDocument jd = QJsonDocument::fromJson(body, &jerr);

			if (!jd.isArray()) {

				statusLabel->setText(QStringLiteral("Lookup parse failed: %1").arg(jerr.errorString()));

				return;

			}

			const QJsonArray arr = jd.array();

			if (arr.isEmpty() || !arr[0].isObject()) {

				statusLabel->setText(QStringLiteral("No results."));

				return;

			}

			const QJsonObject o = arr[0].toObject();

			const QJsonArray bb = o.value(QStringLiteral("boundingbox")).toArray();

			if (bb.size() != 4) {

				statusLabel->setText(QStringLiteral("No bbox found for this result."));

				return;

			}

			bool ok0=false, ok1=false, ok2=false, ok3=false;

			const double s = bb[0].toString().toDouble(&ok0);

			const double n = bb[1].toString().toDouble(&ok1);

			const double w = bb[2].toString().toDouble(&ok2);

			const double e = bb[3].toString().toDouble(&ok3);

			if (!(ok0 && ok1 && ok2 && ok3)) {

				statusLabel->setText(QStringLiteral("BBox parse failed."));

				return;

			}

			southSpin->setValue(s);

			northSpin->setValue(n);

			westSpin->setValue(w);

			eastSpin->setValue(e);

			// Update zoom base bbox after programmatic bbox changes.

			baseSouth = southSpin->value();

			baseWest = westSpin->value();

			baseNorth = northSpin->value();

			baseEast = eastSpin->value();

			applyZoomToBBox(zoomCombo->currentData().toDouble());

			statusLabel->setText(QStringLiteral("BBox filled from lookup. Click 'Preview' to fetch map data."));

		});



		// Buttons: Preview + Ok/Cancel

		auto *previewBtn = new QPushButton(QStringLiteral("Preview"), &dlg);

		auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);

		buttons->button(QDialogButtonBox::Ok)->setEnabled(false);

		auto *btnRow = new QHBoxLayout();

		btnRow->addWidget(previewBtn);

		btnRow->addStretch(1);

		btnRow->addWidget(buttons);

		outer->addLayout(btnRow);

		QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);

		QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

		QObject::connect(previewBtn, &QPushButton::clicked, &dlg, [&]() {

			const bool ok = doFetchAndPreview();

			buttons->button(QDialogButtonBox::Ok)->setEnabled(ok);

		});



		positionGeneratorDialog(&dlg);

		if (dlg.exec() != QDialog::Accepted) {

			if (preview_) preview_->clearExternalPreview(&dlg, "mapsign");

			return;

		}

		if (preview_) preview_->clearExternalPreview(&dlg, "mapsign");



		// Persist settings

		settings.setValue(keyBase + QStringLiteral("query"), queryEdit->text().trimmed());

		settings.setValue(keyBase + QStringLiteral("bbox/south"), southSpin->value());

		settings.setValue(keyBase + QStringLiteral("bbox/west"), westSpin->value());

		settings.setValue(keyBase + QStringLiteral("bbox/north"), northSpin->value());

		settings.setValue(keyBase + QStringLiteral("bbox/east"), eastSpin->value());

		settings.setValue(keyBase + QStringLiteral("bbox/zoom"), zoomCombo->currentData().toDouble());

		settings.setValue(keyBase + QStringLiteral("stylePreset"), stylePresetCombo->currentData().toInt());

		settings.setValue(keyBase + QStringLiteral("providers/overpass"), overpassProviderCombo->currentData().toString());

		settings.setValue(keyBase + QStringLiteral("providers/geocode"), geocodeProviderCombo->currentData().toString());

		settings.setValue(keyBase + QStringLiteral("widthMm"), wSpin->value());

		settings.setValue(keyBase + QStringLiteral("heightMm"), hSpin->value());

		settings.setValue(keyBase + QStringLiteral("marginMm"), marginSpin->value());

		settings.setValue(keyBase + QStringLiteral("roads"), roadsCheck->isChecked());

		settings.setValue(keyBase + QStringLiteral("roadsPieces"), roadsPiecesCheck->isChecked());

		settings.setValue(keyBase + QStringLiteral("roadDetail"), roadDetailCombo->currentData().toInt());

		settings.setValue(keyBase + QStringLiteral("water"), waterCheck->isChecked());

		settings.setValue(keyBase + QStringLiteral("parks"), parksCheck->isChecked());

		settings.setValue(keyBase + QStringLiteral("panels/cols"), panelColsSpin->value());

		settings.setValue(keyBase + QStringLiteral("panels/rows"), panelRowsSpin->value());

		settings.setValue(keyBase + QStringLiteral("panels/gapMm"), panelGapSpin->value());

		settings.setValue(keyBase + QStringLiteral("basePlate"), basePlateCheck->isChecked());

		settings.setValue(keyBase + QStringLiteral("alignHoles"), alignHolesCheck->isChecked());

		settings.setValue(keyBase + QStringLiteral("alignHoleDiaMm"), alignHoleDiaSpin->value());

		settings.setValue(keyBase + QStringLiteral("alignHoleInsetMm"), alignHoleInsetSpin->value());

		settings.setValue(keyBase + QStringLiteral("roadStrokeMm"), roadStrokeSpin->value());

		settings.setValue(keyBase + QStringLiteral("waterStrokeMm"), waterStrokeSpin->value());

		settings.setValue(keyBase + QStringLiteral("border"), borderCheck->isChecked());

		settings.setValue(keyBase + QStringLiteral("attrib"), attribCheck->isChecked());



		// Ensure we have fetched/parsed data.

		laserapp::mapsign::Params mp = buildParams();

		const bool needFetch =

			cachedJson.isEmpty() ||

			cachedParams.bbox.south != mp.bbox.south || cachedParams.bbox.west != mp.bbox.west || cachedParams.bbox.north != mp.bbox.north || cachedParams.bbox.east != mp.bbox.east ||

			cachedParams.includeRoads != mp.includeRoads || cachedParams.includeWater != mp.includeWater || cachedParams.includeParks != mp.includeParks ||

			cachedParams.roadDetailPreset != mp.roadDetailPreset;

		const bool needParse =

			!cached.has_value() ||

			cachedParams.widthMm != mp.widthMm || cachedParams.heightMm != mp.heightMm || cachedParams.marginMm != mp.marginMm ||

			cachedParams.simplifyEpsMm != mp.simplifyEpsMm ||

			cachedParams.roadsAsRaisedPieces != mp.roadsAsRaisedPieces;



		if (needFetch) {

			QString err;

			const QByteArray body = laserapp::mapsign::buildOverpassQuery(mp).toUtf8();

			QApplication::setOverrideCursor(Qt::WaitCursor);

			cachedJson = httpPostPlainWithFallback(overpassProviderCombo, overpassProviders, overpassLastGoodKey, body, 45000, &err);

			QApplication::restoreOverrideCursor();

			if (cachedJson.isEmpty()) {

				QMessageBox::warning(this, "Generate Map Sign", QStringLiteral("Overpass request failed: %1").arg(err));

				return;

			}

		}

		if (needFetch || needParse) {

			QString parseErr;

			cached = laserapp::mapsign::generateFromOverpassJson(cachedJson, mp, &parseErr);

			if (!cached.has_value()) {

				QMessageBox::warning(this, "Generate Map Sign", QStringLiteral("Parse failed: %1").arg(parseErr));

				return;

			}

			cachedParams = mp;

		}

		if (!cached.has_value()) {

			QMessageBox::warning(this, "Generate Map Sign", QStringLiteral("No shapes generated."));

			return;

		}



		laserapp::SvgDocument before = *structuredDoc_;

		laserapp::SvgDocument after = makeGeneratorBaseDocument();

		if (after.layers.isEmpty()) {

			laserapp::SvgLayer l;

			l.name = QStringLiteral("Layer 1");

			l.color = nextLayerColor(0);

			after.layers.push_back(l);

		}

		int cutLayerIdx = activeLayerIndex_;

		if (cutLayerIdx < 0 || cutLayerIdx >= after.layers.size()) cutLayerIdx = 0;



		// Base panels: panel outline cuts.

		laserapp::SvgLayer baseLayer = after.layers[cutLayerIdx];

		baseLayer.name = uniqueLayerName(after.layers, QStringLiteral("Map Panels"));

		baseLayer.color = after.layers[cutLayerIdx].color;

		baseLayer.opType = laserapp::LayerOperationType::Cut;

		baseLayer.engraveMode = laserapp::EngraveMode::Line;

		const int baseLayerIdx = after.layers.size();

		after.layers.push_back(std::move(baseLayer));



		int baseFillLayerIdx = -1;

		if (basePlateCheck->isChecked()) {

			laserapp::SvgLayer baseFillLayer = after.layers[cutLayerIdx];

			baseFillLayer.name = uniqueLayerName(after.layers, QStringLiteral("Map Base"));

			baseFillLayer.color = generatorNeutral(0.65);

			baseFillLayer.opType = laserapp::LayerOperationType::Engrave;

			baseFillLayer.engraveMode = laserapp::EngraveMode::Fill;

			baseFillLayerIdx = after.layers.size();

			after.layers.push_back(std::move(baseFillLayer));

		}



		int alignLayerIdx = -1;

		if (alignHolesCheck->isChecked()) {

			laserapp::SvgLayer alignLayer = after.layers[cutLayerIdx];

			alignLayer.name = uniqueLayerName(after.layers, QStringLiteral("Map Alignment"));

			alignLayer.color = after.layers[cutLayerIdx].color;

			alignLayer.opType = laserapp::LayerOperationType::Cut;

			alignLayer.engraveMode = laserapp::EngraveMode::Line;

			alignLayerIdx = after.layers.size();

			after.layers.push_back(std::move(alignLayer));

		}



		laserapp::SvgLayer roadsLayer = after.layers[cutLayerIdx];

		roadsLayer.name = uniqueLayerName(after.layers, roadsPiecesCheck->isChecked() ? QStringLiteral("Map Roads Pieces") : QStringLiteral("Map Roads"));

		roadsLayer.color = generatorNeutral(0.88);

		roadsLayer.opType = roadsPiecesCheck->isChecked() ? laserapp::LayerOperationType::Cut : laserapp::LayerOperationType::Engrave;

		roadsLayer.engraveMode = laserapp::EngraveMode::Line;

		const int roadsLayerIdx = after.layers.size();

		after.layers.push_back(std::move(roadsLayer));



		laserapp::SvgLayer waterFillLayer = after.layers[cutLayerIdx];

		waterFillLayer.name = uniqueLayerName(after.layers, QStringLiteral("Map Water"));

		waterFillLayer.color = generatorAccent(0, 0.10);

		waterFillLayer.opType = laserapp::LayerOperationType::Engrave;

		waterFillLayer.engraveMode = laserapp::EngraveMode::Fill;

		const int waterFillLayerIdx = after.layers.size();

		after.layers.push_back(std::move(waterFillLayer));



		laserapp::SvgLayer waterLineLayer = after.layers[cutLayerIdx];

		waterLineLayer.name = uniqueLayerName(after.layers, QStringLiteral("Map Water Lines"));

		waterLineLayer.color = generatorAccent(0, 0.0);

		waterLineLayer.opType = laserapp::LayerOperationType::Engrave;

		waterLineLayer.engraveMode = laserapp::EngraveMode::Line;

		const int waterLineLayerIdx = after.layers.size();

		after.layers.push_back(std::move(waterLineLayer));



		int parksLayerIdx = -1;

		if (mp.includeParks) {

			laserapp::SvgLayer parksLayer = after.layers[cutLayerIdx];

			parksLayer.name = uniqueLayerName(after.layers, QStringLiteral("Map Parks"));

			// Derive a "green-ish" accent from the theme highlight.

			parksLayer.color = generatorAccent(110, 0.18);

			parksLayer.opType = laserapp::LayerOperationType::Engrave;

			parksLayer.engraveMode = laserapp::EngraveMode::Fill;

			parksLayerIdx = after.layers.size();

			after.layers.push_back(std::move(parksLayer));

		}



		int labelLayerIdx = -1;

		if (attribCheck->isChecked()) {

			laserapp::SvgLayer labelLayer = after.layers[cutLayerIdx];

			labelLayer.name = uniqueLayerName(after.layers, QStringLiteral("Map Attribution"));

			labelLayer.color = generatorNeutral(0.75);

			labelLayer.opType = laserapp::LayerOperationType::Label;

			labelLayer.engraveMode = laserapp::EngraveMode::Line;

			labelLayerIdx = after.layers.size();

			after.layers.push_back(std::move(labelLayer));

		}



		const QRectF wa = workAreaRect();

		const QRectF signRect = cached->signRectMm;



		// Compute design panels (tile signRect with no gaps), and placement panels (spread them apart on canvas using panelGapMm).

		const int pCols = std::max(1, mp.panelCols);

		const int pRows = std::max(1, mp.panelRows);

		const double gap = std::max(0.0, mp.panelGapMm);

		const double panelW = signRect.width() / double(pCols);

		const double panelH = signRect.height() / double(pRows);

		QVector<QRectF> designPanels;

		QVector<QRectF> placementPanels;

		designPanels.reserve(pCols * pRows);

		placementPanels.reserve(pCols * pRows);

		if (panelW > 1e-6 && panelH > 1e-6) {

			for (int ry = 0; ry < pRows; ++ry) {

				for (int cx = 0; cx < pCols; ++cx) {

					const double x = signRect.left() + cx * panelW;

					const double y = signRect.top() + ry * panelH;

					const QRectF d = QRectF(x, y, panelW, panelH);

					designPanels.push_back(d);

					placementPanels.push_back(d.translated(double(cx) * gap, double(ry) * gap));

				}

			}

		}

		if (designPanels.isEmpty() || placementPanels.isEmpty()) {

			designPanels = {signRect};

			placementPanels = {signRect};

		}

		QRectF placementBounds = placementPanels.first();

		for (int i = 1; i < placementPanels.size(); ++i) {

			placementBounds = placementBounds.united(placementPanels[i]);

		}

		const QPointF delta(wa.center().x() - placementBounds.center().x(), wa.center().y() - placementBounds.center().y());



		QVector<int> newIndices;

		// Panel rectangles (CUT). If user asked for border cut, we interpret that as generating panel outlines.

		if (mp.addBorderCut) {

			for (const QRectF &pr : placementPanels) {

				laserapp::SvgShape border;

				border.type = laserapp::SvgShapeType::Rect;

				border.layerIndex = baseLayerIdx;

				border.rect = pr;

				border.translate = delta;

				border.style.stroke = after.layers[baseLayerIdx].color;

				border.style.strokeWidth = 0.2;

				border.style.fillNone = true;

				border.style.fill = Qt::transparent;

				newIndices.push_back(after.shapes.size());

				after.shapes.push_back(std::move(border));

			}

		}



		// Base plate engrave rectangles

		if (baseFillLayerIdx >= 0) {

			for (const QRectF &pr : placementPanels) {

				laserapp::SvgShape plate;

				plate.type = laserapp::SvgShapeType::Rect;

				plate.layerIndex = baseFillLayerIdx;

				plate.rect = pr;

				plate.translate = delta;

				plate.style.fillNone = false;

				plate.style.fill = after.layers[baseFillLayerIdx].color;

				plate.style.stroke = Qt::transparent;

				plate.style.strokeWidth = 0.0;

				newIndices.push_back(after.shapes.size());

				after.shapes.push_back(std::move(plate));

			}

		}



		// Optional alignment/mount holes (two per panel)

		if (alignLayerIdx >= 0) {

			const double dia = std::max(0.1, alignHoleDiaSpin->value());

			const double r = 0.5 * dia;

			const double inset = std::max(0.0, alignHoleInsetSpin->value());

			for (const QRectF &pr : placementPanels) {

				const double leftX = std::min(pr.left() + inset, pr.right() - inset);

				const double rightX = std::max(pr.left() + inset, pr.right() - inset);

				const double topY = std::min(pr.top() + inset, pr.bottom() - inset);

				const double bottomY = std::max(pr.top() + inset, pr.bottom() - inset);



				const QVector<QPointF> centers = {QPointF(leftX, topY), QPointF(rightX, bottomY)};

				for (const QPointF &c : centers) {

					laserapp::SvgShape hole;

					hole.type = laserapp::SvgShapeType::Circle;

					hole.layerIndex = alignLayerIdx;

					hole.p1 = c;

					hole.rect = QRectF(0.0, 0.0, r, 0.0);

					hole.translate = delta;

					hole.style.fillNone = true;

					hole.style.fill = Qt::transparent;

					hole.style.stroke = after.layers[alignLayerIdx].color;

					hole.style.strokeWidth = 0.2;

					newIndices.push_back(after.shapes.size());

					after.shapes.push_back(std::move(hole));

				}

			}

		}



		// Feature shapes (clip per panel if needed)

		auto clipPathToRect = [&](const QPainterPath &in, const QRectF &rect) -> QPainterPath {

			QPainterPath clip;

			clip.addRect(rect);

			QPainterPath a = in;

			a.setFillRule(Qt::WindingFill);

			clip.setFillRule(Qt::WindingFill);

			return a.intersected(clip);

		};

		auto clipPolylinePathToRect = [&](const QPainterPath &in, const QRectF &rect) -> QPainterPath {

			// Clips a polyline-only path to rect, preserving centerlines.

			auto outCode = [&](double x, double y) -> int {

				int code = 0;

				if (x < rect.left()) code |= 1;

				else if (x > rect.right()) code |= 2;

				if (y < rect.top()) code |= 4;

				else if (y > rect.bottom()) code |= 8;

				return code;

			};

			auto clipSegment = [&](QPointF p0, QPointF p1, QPointF *o0, QPointF *o1) -> bool {

				// Cohen–Sutherland

				double x0 = p0.x(), y0 = p0.y();

				double x1 = p1.x(), y1 = p1.y();

				int c0 = outCode(x0, y0);

				int c1 = outCode(x1, y1);

				while (true) {

					if ((c0 | c1) == 0) {

						*o0 = QPointF(x0, y0);

						*o1 = QPointF(x1, y1);

						return true;

					}

					if ((c0 & c1) != 0) return false;

					int out = c0 ? c0 : c1;

					double x = 0.0, y = 0.0;

					if (out & 8) { // bottom

						x = x0 + (x1 - x0) * (rect.bottom() - y0) / (y1 - y0);

						y = rect.bottom();

					} else if (out & 4) { // top

						x = x0 + (x1 - x0) * (rect.top() - y0) / (y1 - y0);

						y = rect.top();

					} else if (out & 2) { // right

						y = y0 + (y1 - y0) * (rect.right() - x0) / (x1 - x0);

						x = rect.right();

					} else if (out & 1) { // left

						y = y0 + (y1 - y0) * (rect.left() - x0) / (x1 - x0);

						x = rect.left();

					}

					if (out == c0) {

						x0 = x; y0 = y; c0 = outCode(x0, y0);

					} else {

						x1 = x; y1 = y; c1 = outCode(x1, y1);

					}

				}

			};



			QPainterPath out;

			const QList<QPolygonF> subpaths = in.toSubpathPolygons();

			for (const QPolygonF &poly : subpaths) {

				if (poly.size() < 2) continue;

				bool hasOpen = false;

				QPointF lastOut;

				for (int i = 1; i < poly.size(); ++i) {

					QPointF a = poly[i - 1];

					QPointF b = poly[i];

					QPointF ca, cb;

					if (!clipSegment(a, b, &ca, &cb)) {

						hasOpen = false;

						continue;

					}

					if (!hasOpen || QLineF(lastOut, ca).length() > 1e-6) {

						out.moveTo(ca);

						hasOpen = true;

					} else {

						// continue the open path

					}

					out.lineTo(cb);

					lastOut = cb;

				}

			}

			return out;

		};



		for (const auto &src : cached->shapes) {

			int layerIdx = roadsLayerIdx;

			laserapp::SvgShape styled = src;

			if (src.id == QStringLiteral("roads")) {

				layerIdx = roadsLayerIdx;

				styled.style.fillNone = true;

				styled.style.fill = Qt::transparent;

				styled.style.stroke = after.layers[layerIdx].color;

				styled.style.strokeWidth = mp.roadStrokeMm;

			} else if (src.id == QStringLiteral("roads_pieces")) {

				layerIdx = roadsLayerIdx;

				styled.style.fillNone = true;

				styled.style.fill = Qt::transparent;

				styled.style.stroke = after.layers[layerIdx].color;

				styled.style.strokeWidth = 0.2;

			} else if (src.id == QStringLiteral("water_fill")) {

				layerIdx = waterFillLayerIdx;

				styled.style.fillNone = false;

				styled.style.fill = after.layers[layerIdx].color;

				styled.style.stroke = Qt::transparent;

				styled.style.strokeWidth = 0.0;

			} else if (src.id == QStringLiteral("water_lines")) {

				layerIdx = waterLineLayerIdx;

				styled.style.fillNone = true;

				styled.style.fill = Qt::transparent;

				styled.style.stroke = after.layers[layerIdx].color;

				styled.style.strokeWidth = mp.waterStrokeMm;

			} else if (src.id == QStringLiteral("parks") && parksLayerIdx >= 0) {

				layerIdx = parksLayerIdx;

				styled.style.fillNone = false;

				styled.style.fill = after.layers[layerIdx].color;

				styled.style.stroke = Qt::transparent;

				styled.style.strokeWidth = 0.0;

			} else {

				continue;

			}

			styled.layerIndex = layerIdx;

			// Clip + add once per panel.

			for (int pi = 0; pi < designPanels.size(); ++pi) {

				laserapp::SvgShape s = styled;

				if (s.type == laserapp::SvgShapeType::Path && !s.path.isEmpty()) {

					QPainterPath clipped;

					if (s.id == QStringLiteral("roads") || s.id == QStringLiteral("water_lines")) {

						clipped = clipPolylinePathToRect(s.path, designPanels[pi]);

					} else {

						clipped = clipPathToRect(s.path, designPanels[pi]);

					}

					if (clipped.isEmpty()) continue;

					s.path = clipped;

				}

				const QPointF panelOffset = placementPanels[pi].topLeft() - designPanels[pi].topLeft();

				s.translate += (delta + panelOffset);

				newIndices.push_back(after.shapes.size());

				after.shapes.push_back(std::move(s));

			}

		}



		// Attribution label (place in bottom-left of the first panel)

		if (attribCheck->isChecked() && labelLayerIdx >= 0 && !placementPanels.isEmpty()) {

			laserapp::SvgShape t;

			t.type = laserapp::SvgShapeType::Text;

			t.layerIndex = labelLayerIdx;

			t.text = cached->attribution;

			t.fontSize = 3.0;

			const QRectF pr = placementPanels.first();

			t.p1 = QPointF(delta.x() + pr.left() + 2.0, delta.y() + pr.bottom() - 2.0);

			t.style.fillNone = false;

			t.style.fill = after.layers[labelLayerIdx].color;

			t.style.stroke = Qt::transparent;

			t.style.strokeWidth = 0.0;

			newIndices.push_back(after.shapes.size());

			after.shapes.push_back(std::move(t));

		}



		pendingReselectIndices_ = newIndices;

		undoStack_.push(new ReplaceDocumentCommand(this, "Generate Map Sign", before, after));

		statusBar()->showMessage(QStringLiteral("Generated map sign (%1 shape(s)).").arg(newIndices.size()), 3500);

	}

void MainWindow::generateOrnament() {

		if (!ensureStructuredForGenerator(QStringLiteral("Generate Ornament"))) {

			return;

		}



		QSettings settings;

		auto readD = [&](const QString &k, double def) -> double { return settings.value(k, def).toDouble(); };

		auto readI = [&](const QString &k, int def) -> int { return settings.value(k, def).toInt(); };

		auto readB = [&](const QString &k, bool def) -> bool { return settings.value(k, def).toBool(); };



		QDialog dlg(this);

		dlg.setWindowTitle(QStringLiteral("🎄 Generate Ornament"));

		dlg.setMinimumWidth(1000);

		dlg.setMinimumHeight(700);



		// Main layout with preview on left, controls on right

		auto *mainLayout = new QHBoxLayout(&dlg);

		mainLayout->setContentsMargins(20, 20, 20, 20);

		mainLayout->setSpacing(20);



		// Left side: Preview panel

		auto *previewGroup = new QGroupBox(QStringLiteral("Live Preview"), &dlg);

		auto *previewLayout = new QVBoxLayout(previewGroup);

		auto *previewCanvas = new QLabel(&dlg);

		previewCanvas->setMinimumSize(400, 600);

		previewCanvas->setAlignment(Qt::AlignCenter);

		previewCanvas->setStyleSheet("background-color: #4a4a4a; border: 1px solid #666666; border-radius: 4px; color: #999999;");

		previewCanvas->setText("Click 'Refresh Preview' to see a preview");

		previewLayout->addWidget(previewCanvas);

		mainLayout->addWidget(previewGroup);



		// Right side: Controls

		auto *rightLayout = new QVBoxLayout();

		rightLayout->setSpacing(15);



		// Header with icon and description

		auto *headerLayout = new QHBoxLayout();

		auto *iconLabel = new QLabel("🎄", &dlg);

		iconLabel->setStyleSheet("font-size: 24px; margin-right: 10px;");

		headerLayout->addWidget(iconLabel);



		auto *headerText = new QLabel("Create beautiful Christmas ornaments with multiple layers and custom shapes", &dlg);

		headerText->setStyleSheet("font-size: 14px; color: #cccccc; font-weight: normal;");

		headerText->setWordWrap(true);

		headerLayout->addWidget(headerText, 1);

		headerLayout->addStretch();

		rightLayout->addLayout(headerLayout);



		// Scroll area for controls

		auto *scroll = new QScrollArea(&dlg);

		scroll->setWidgetResizable(true);

		scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

		scroll->setFrameShape(QFrame::NoFrame);

		auto *scrollContent = new QWidget(scroll);

		scrollContent->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Minimum);

		scroll->setWidget(scrollContent);

		auto *form = new QFormLayout(scrollContent);

		form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

		form->setContentsMargins(10, 10, 10, 10);

		form->setSpacing(12);

		rightLayout->addWidget(scroll);



		// Buttons at bottom

		auto *previewBtn = new QPushButton(QStringLiteral("Refresh Preview"), &dlg);

		auto *sendToMachineBtn = new QPushButton(QStringLiteral("Send to Machine"), &dlg);

		auto *editFurtherBtn = new QPushButton(QStringLiteral("Edit Further"), &dlg);

		sendToMachineBtn->setEnabled(false);

		editFurtherBtn->setEnabled(false);



		auto *buttonLayout = new QHBoxLayout();

		buttonLayout->addWidget(previewBtn);

		buttonLayout->addWidget(sendToMachineBtn);

		buttonLayout->addWidget(editFurtherBtn);

		rightLayout->addLayout(buttonLayout);



		mainLayout->addLayout(rightLayout);



		const QString keyBase = QStringLiteral("Generators/Ornament/");



		// Basic ornament settings

		auto *typeCombo = new QComboBox(&dlg);

		typeCombo->addItem(QStringLiteral("Christmas tree"), 0);

		typeCombo->addItem(QStringLiteral("Round"), 1);

		typeCombo->addItem(QStringLiteral("Snow globe"), 2);

		typeCombo->addItem(QStringLiteral("Bulb"), 3);

		typeCombo->setCurrentIndex(std::clamp(readI(keyBase + QStringLiteral("type"), 0), 0, 3));

		form->addRow(QStringLiteral("Ornament type:"), typeCombo);



		auto *wSpin = new QDoubleSpinBox(&dlg);

		wSpin->setRange(5.0, 1000.0);

		wSpin->setDecimals(2);

		wSpin->setValue(readD(keyBase + QStringLiteral("widthMm"), 60.0));

		wSpin->setSuffix(" mm");

		form->addRow(QStringLiteral("Width:"), wSpin);



		auto *hSpin = new QDoubleSpinBox(&dlg);

		hSpin->setRange(5.0, 1000.0);

		hSpin->setDecimals(2);

		hSpin->setValue(readD(keyBase + QStringLiteral("heightMm"), 80.0));

		hSpin->setSuffix(" mm");

		form->addRow(QStringLiteral("Height:"), hSpin);



		auto *holeSpin = new QDoubleSpinBox(&dlg);

		holeSpin->setRange(0.0, 100.0);

		holeSpin->setDecimals(2);

		holeSpin->setValue(readD(keyBase + QStringLiteral("holeMm"), 4.0));

		holeSpin->setSuffix(" mm");

		form->addRow(QStringLiteral("Hanging hole diameter:"), holeSpin);



		auto *holeInsetSpin = new QDoubleSpinBox(&dlg);

		holeInsetSpin->setRange(0.0, 200.0);

		holeInsetSpin->setDecimals(2);

		const QString insetKey = keyBase + QStringLiteral("holeInsetFromTopMm");

		const double insetDefault = std::clamp(std::max(3.0, 0.04 * hSpin->value()), 3.0, 8.0);

		holeInsetSpin->setValue(settings.contains(insetKey) ? readD(insetKey, insetDefault) : insetDefault);

		holeInsetSpin->setSuffix(" mm");

		holeInsetSpin->setToolTip(QStringLiteral("Clearance from the ornament's top tip/edge to the top edge of the hanging hole."));

		form->addRow(QStringLiteral("Hole clearance from top tip:"), holeInsetSpin);



		auto *kerfSpin = new QDoubleSpinBox(&dlg);

		kerfSpin->setRange(0.0, 5.0);

		kerfSpin->setDecimals(3);

		kerfSpin->setSingleStep(0.01);

		kerfSpin->setValue(readD(keyBase + QStringLiteral("kerfMm"), 0.10));

		kerfSpin->setSuffix(" mm");

		kerfSpin->setToolTip(QStringLiteral("Measured cut kerf. 0 disables kerf compensation."));

		form->addRow(QStringLiteral("Kerf:"), kerfSpin);



		// Layer management section

		form->addRow(new QLabel(QStringLiteral("<b>Layer Configuration:</b>"), &dlg));



		auto *layersSpin = new QSpinBox(&dlg);

		layersSpin->setRange(1, 64);

		layersSpin->setValue(std::clamp(readI(keyBase + QStringLiteral("layers"), 1), 1, 64));

		form->addRow(QStringLiteral("Number of layers:"), layersSpin);



		// Layer properties table

		auto *layerTable = new QTableWidget(&dlg);

		layerTable->setColumnCount(4);

		layerTable->setHorizontalHeaderLabels({QStringLiteral("Layer"), QStringLiteral("Type"), QStringLiteral("Border Width"), QStringLiteral("Add Shapes")});

		layerTable->horizontalHeader()->setStretchLastSection(true);

		layerTable->setSelectionBehavior(QAbstractItemView::SelectRows);



		auto updateLayerTable = [&]() {

			const int layerCount = layersSpin->value();

			layerTable->setRowCount(layerCount);



			for (int i = 0; i < layerCount; ++i) {

				// Layer number

				auto *layerItem = new QTableWidgetItem(QString::number(i + 1));

				layerItem->setFlags(layerItem->flags() & ~Qt::ItemIsEditable);

				layerTable->setItem(i, 0, layerItem);



				// Layer type combo

				auto *typeCombo = new QComboBox(layerTable);

				typeCombo->addItem(QStringLiteral("Border Only"), 1);

				typeCombo->addItem(QStringLiteral("Filled"), 0);

				typeCombo->setCurrentIndex(0); // Default to Border Only (index 0)

				int savedType = readI(keyBase + QStringLiteral("layer") + QString::number(i) + QStringLiteral("type"), 1);

				for (int j = 0; j < typeCombo->count(); ++j) {

					if (typeCombo->itemData(j).toInt() == savedType) {

						typeCombo->setCurrentIndex(j);

						break;

					}

				}

				layerTable->setCellWidget(i, 1, typeCombo);



				// Border width spin

				auto *borderSpin = new QDoubleSpinBox(layerTable);

				borderSpin->setRange(0.1, 10.0);

				borderSpin->setDecimals(2);

				borderSpin->setValue(readD(keyBase + QStringLiteral("layer") + QString::number(i) + QStringLiteral("borderWidth"), 4.0));

				borderSpin->setSuffix(" mm");

				borderSpin->setEnabled(true);

				layerTable->setCellWidget(i, 2, borderSpin);



				// Add shapes button

				auto *addShapesBtn = new QPushButton(QStringLiteral("Add Shapes..."), layerTable);

				connect(addShapesBtn, &QPushButton::clicked, &dlg, [=]() {

					showLayerShapeDialog(i);

				});

				layerTable->setCellWidget(i, 3, addShapesBtn);

			}

			layerTable->resizeColumnsToContents();

			for (int row = 0; row < layerCount; ++row) {

				layerTable->setRowHeight(row, 50);

			}

		};



		connect(layersSpin, qOverload<int>(&QSpinBox::valueChanged), &dlg, updateLayerTable);

		updateLayerTable();

		layerTable->setMaximumHeight(350);

		form->addRow(layerTable);



		auto updatePreview = [&]() {

			const double holeAdj = std::max(0.0, holeSpin->value() - kerfSpin->value());

			const int numLayers = layersSpin->value();

			

			// Build all layers into a single path for preview

			QPainterPath allShapes;

			QVector<QColor> layerColors = {QColor(255, 100, 100), QColor(100, 255, 100), QColor(100, 100, 255), QColor(255, 255, 100)};

			

			for (int layerIdx = 0; layerIdx < numLayers; ++layerIdx) {

				QVector<laserapp::SvgShape> shapes = makeOrnamentShapes(typeCombo->currentData().toInt(), wSpin->value(), hSpin->value(), holeAdj, holeInsetSpin->value());



				// Get layer styling

				auto *layerTypeCombo = qobject_cast<QComboBox*>(layerTable->cellWidget(layerIdx, 1));

				auto *borderSpin = qobject_cast<QDoubleSpinBox*>(layerTable->cellWidget(layerIdx, 2));

				

				int layerType = 0;

				double borderWidth = 1.0;

				if (layerTypeCombo) layerType = layerTypeCombo->currentIndex();

				if (borderSpin) borderWidth = borderSpin->value();



				// Build shape path

				QPainterPath pp;

				for (const auto &s : shapes) {

					if (s.type == laserapp::SvgShapeType::Polygon) {

						if (s.points.isEmpty()) continue;

						QPainterPath p;

						p.moveTo(s.points[0]);

						for (int i = 1; i < s.points.size(); ++i) p.lineTo(s.points[i]);

						p.closeSubpath();

						pp.addPath(p);

					} else if (s.type == laserapp::SvgShapeType::Circle) {

						const double r = s.rect.width() / 2.0;

						pp.addEllipse(s.p1, r, r);

					} else if (s.type == laserapp::SvgShapeType::Path) {

						pp.addPath(s.path);

					}

				}



				// Calculate offset for this layer

				const QRectF b = pp.boundingRect();

				const double ornamentWidth = wSpin->value();

				const double spacing = ornamentWidth + 10.0; // width + 10mm gap

				const double offsetX = (layerIdx - (numLayers - 1) / 2.0) * spacing;

				QPointF delta(offsetX - b.center().x(), -b.center().y());

				

				// Add to combined path

				allShapes.addPath(pp.translated(delta));

			}



			const QRectF bounds = allShapes.boundingRect();

			if (bounds.isEmpty()) {

				previewCanvas->clear();

				previewCanvas->setText("Shape is too small to preview");

				return;

			}



			// Create pixmap for preview

			const int canvasW = 400, canvasH = 600;

			double scale = std::min(double(canvasW) / (bounds.width() + 40), double(canvasH) / (bounds.height() + 40));

			

			QPixmap pixmap(canvasW, canvasH);

			pixmap.fill(QColor(74, 74, 74));

			QPainter painter(&pixmap);

			painter.setRenderHint(QPainter::Antialiasing);

			

			// Center and scale all layers

			QTransform transform;

			transform.translate(canvasW / 2.0, canvasH / 2.0);

			transform.scale(scale, scale);

			transform.translate(-bounds.center().x(), -bounds.center().y());

			painter.setTransform(transform);

			

			// Draw each layer with different colors

			for (int layerIdx = 0; layerIdx < numLayers; ++layerIdx) {

				QVector<laserapp::SvgShape> shapes = makeOrnamentShapes(typeCombo->currentData().toInt(), wSpin->value(), hSpin->value(), holeAdj, holeInsetSpin->value());



				auto *layerTypeCombo = qobject_cast<QComboBox*>(layerTable->cellWidget(layerIdx, 1));

				auto *borderSpin = qobject_cast<QDoubleSpinBox*>(layerTable->cellWidget(layerIdx, 2));

				

				int layerType = 1; // Default border-only

				double borderWidth = 4.0;

				if (layerTypeCombo) layerType = layerTypeCombo->currentData().toInt();

				if (borderSpin) borderWidth = borderSpin->value();

				

				// Process shapes identically to generation logic

				QVector<laserapp::SvgShape> processedShapes;

				if (layerType == 0) {

					// Filled: Keep tree + hole

					processedShapes = shapes;

				} else {

					// Border Only: Skip holes, use only tree outline

					for (const auto &s : shapes) {

						if (s.type != laserapp::SvgShapeType::Circle) {

							processedShapes.push_back(s);

						}

					}

				}



				QPainterPath pp;

				for (const auto &s : processedShapes) {

					if (s.type == laserapp::SvgShapeType::Polygon) {

						if (s.points.isEmpty()) continue;

						QPainterPath p;

						p.moveTo(s.points[0]);

						for (int i = 1; i < s.points.size(); ++i) p.lineTo(s.points[i]);

						p.closeSubpath();

						pp.addPath(p);

					} else if (s.type == laserapp::SvgShapeType::Circle) {

						const double r = s.rect.width();

						pp.addEllipse(s.p1 + s.translate, r, r);

					} else if (s.type == laserapp::SvgShapeType::Path) {

						pp.addPath(s.path);

					}

				}



				const QRectF b = pp.boundingRect();

				const double ornamentWidth = wSpin->value();

				const double spacing = ornamentWidth + 10.0; // width + 10mm gap

				const double offsetX = (layerIdx - (numLayers - 1) / 2.0) * spacing;

				QPointF delta(offsetX - b.center().x(), -b.center().y());

				

				QColor layerColor = layerColors[layerIdx % layerColors.size()];

				// Always draw as outline, never filled

				painter.setPen(QPen(layerColor, 1.0 / scale, Qt::SolidLine));

				painter.setBrush(Qt::NoBrush);

				painter.drawPath(pp.translated(delta));

			}

			

			const bool ended = painter.end();

			Q_UNUSED(ended);

			previewCanvas->setPixmap(pixmap);

		};



		connect(previewBtn, &QPushButton::clicked, &dlg, updatePreview);

		connect(typeCombo, qOverload<int>(&QComboBox::currentIndexChanged), &dlg, [=](int) { updatePreview(); });

		connect(wSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), &dlg, [=](double) { updatePreview(); });

		connect(hSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), &dlg, [=](double) { updatePreview(); });

		connect(holeSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), &dlg, [=](double) { updatePreview(); });

		connect(holeInsetSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), &dlg, [=](double) { updatePreview(); });

		connect(kerfSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), &dlg, [=](double) { updatePreview(); });



		// Connect layer table changes to preview update

		connect(layerTable, &QTableWidget::cellChanged, &dlg, updatePreview);



		auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);

		rightLayout->addWidget(buttons);



		connect(sendToMachineBtn, &QPushButton::clicked, &dlg, [&]() {

			// Save settings before generating

			settings.setValue(keyBase + QStringLiteral("widthMm"), wSpin->value());

			settings.setValue(keyBase + QStringLiteral("heightMm"), hSpin->value());

			settings.setValue(keyBase + QStringLiteral("holeMm"), holeSpin->value());

			settings.setValue(insetKey, holeInsetSpin->value());

			settings.setValue(keyBase + QStringLiteral("kerfMm"), kerfSpin->value());

			settings.setValue(keyBase + QStringLiteral("layers"), layersSpin->value());

			settings.setValue(keyBase + QStringLiteral("type"), typeCombo->currentData().toInt());

			

			for (int i = 0; i < layerTable->rowCount(); ++i) {

				auto *layerTypeCombo = qobject_cast<QComboBox*>(layerTable->cellWidget(i, 1));

				auto *borderSpin = qobject_cast<QDoubleSpinBox*>(layerTable->cellWidget(i, 2));

				if (layerTypeCombo) {

					settings.setValue(keyBase + QStringLiteral("layer") + QString::number(i) + QStringLiteral("type"), layerTypeCombo->currentIndex());

				}

				if (borderSpin) {

					settings.setValue(keyBase + QStringLiteral("layer") + QString::number(i) + QStringLiteral("borderWidth"), borderSpin->value());

				}

			}

			settings.sync(); // Force write to disk

			

			// Generate and send directly to machine

			generateOrnamentShapes(true);

			sendToMachineBtn->setEnabled(false);

		});



		connect(editFurtherBtn, &QPushButton::clicked, &dlg, [&]() {

			// Save settings

			settings.setValue(keyBase + QStringLiteral("widthMm"), wSpin->value());

			settings.setValue(keyBase + QStringLiteral("heightMm"), hSpin->value());

			settings.setValue(keyBase + QStringLiteral("holeMm"), holeSpin->value());

			settings.setValue(insetKey, holeInsetSpin->value());

			settings.setValue(keyBase + QStringLiteral("kerfMm"), kerfSpin->value());

			settings.setValue(keyBase + QStringLiteral("layers"), layersSpin->value());

			settings.setValue(keyBase + QStringLiteral("type"), typeCombo->currentData().toInt());

			

			for (int i = 0; i < layerTable->rowCount(); ++i) {

				auto *layerTypeCombo = qobject_cast<QComboBox*>(layerTable->cellWidget(i, 1));

				auto *borderSpin = qobject_cast<QDoubleSpinBox*>(layerTable->cellWidget(i, 2));

				if (layerTypeCombo) {

					settings.setValue(keyBase + QStringLiteral("layer") + QString::number(i) + QStringLiteral("type"), layerTypeCombo->currentIndex());

				}

				if (borderSpin) {

					settings.setValue(keyBase + QStringLiteral("layer") + QString::number(i) + QStringLiteral("borderWidth"), borderSpin->value());

				}

			}

			

			// Generate directly with current values instead of reading from settings

			const int typeIndex = typeCombo->currentData().toInt();

			const double width = wSpin->value();

			const double height = hSpin->value();

			const double holeDiameter = holeSpin->value();

			const double holeInset = holeInsetSpin->value();

			const double kerf = kerfSpin->value();

			const int layerCount = layersSpin->value();

			

			laserapp::SvgDocument before = *structuredDoc_;

			laserapp::SvgDocument after = makeGeneratorBaseDocument();

			const QVector<int> layers = ensureGeneratorLayers(after, layerCount, QStringLiteral("Ornament"));

			const QRectF wa = workAreaRect();

			

			QVector<int> newIndices;

			

			for (int layerIdx = 0; layerIdx < layers.size(); ++layerIdx) {

				const int actualLayerIdx = layers[layerIdx];

				const QColor c = after.layers[actualLayerIdx].color;

				const double holeAdj = std::max(0.0, holeDiameter - kerf);

				

				QVector<laserapp::SvgShape> shapes = makeOrnamentShapes(typeIndex, width, height, holeAdj, holeInset);

				

				// Get layer type from table

				auto *layerTypeCombo = qobject_cast<QComboBox*>(layerTable->cellWidget(layerIdx, 1));

				auto *borderSpin = qobject_cast<QDoubleSpinBox*>(layerTable->cellWidget(layerIdx, 2));

				

				int layerType = 1; // Default to border-only

				double borderWidth = 4.0; // Default 4mm

				if (layerTypeCombo) layerType = layerTypeCombo->currentData().toInt();

				if (borderSpin) borderWidth = borderSpin->value();

				

				// Process shapes based on layer type

				QVector<laserapp::SvgShape> processedShapes;

				

				if (layerType == 0) {

					// Filled: Keep original shapes (tree outline + hole) as-is

					processedShapes = shapes;

				} else if (layerType == 1 && borderWidth > 0.01) {

					// Border Only: Create offset border rings, skip holes

					using namespace Clipper2Lib;

					static constexpr double kScale = 1000.0;

					auto mmToI = [&](double v) -> int64_t { return (int64_t)std::llround(v * kScale); };

					auto iToMm = [&](int64_t v) -> double { return double(v) / kScale; };

					

					for (const auto &shape : shapes) {

						// Skip holes for border-only ornaments

						if (shape.type == laserapp::SvgShapeType::Circle) {

							continue;

						}

						

						Paths64 paths;

						if (shape.type == laserapp::SvgShapeType::Polygon && !shape.points.isEmpty()) {

							Path64 path;

							for (const auto &pt : shape.points) {

								QPointF transformed = pt + shape.translate;

								path.push_back(Point64(mmToI(transformed.x()), mmToI(transformed.y())));

							}

							paths.push_back(path);

						}

						

						if (!paths.empty()) {

							// Create outer and inner offsets

							const double halfBorder = borderWidth * 0.5;

							Paths64 outer = InflatePaths(paths, mmToI(halfBorder), JoinType::Round, EndType::Polygon);

							Paths64 inner = InflatePaths(paths, -mmToI(halfBorder), JoinType::Round, EndType::Polygon);

							

							// Union the outers and difference with inners to create border ring

							Paths64 outerUnion = Union(outer, FillRule::NonZero);

							Paths64 borderPaths = Difference(outerUnion, inner, FillRule::NonZero);

							

							// Convert back to shapes

							for (const auto &borderPath : borderPaths) {

								if (borderPath.size() < 3) continue;

								QVector<QPointF> pts;

								pts.reserve(int(borderPath.size()));

								for (const auto &pt : borderPath) {

									pts.push_back(QPointF(iToMm(pt.x), iToMm(pt.y)));

								}

								laserapp::SvgShape borderShape;

								borderShape.type = laserapp::SvgShapeType::Polygon;

								borderShape.points = pts;

								borderShape.style = shape.style;

								processedShapes.push_back(borderShape);

							}

						}

					}

				}

				shapes = processedShapes;

				

				QPainterPath pp;

				for (const auto &s : shapes) {

					if (s.type == laserapp::SvgShapeType::Polygon) {

						if (s.points.isEmpty()) continue;

						QPainterPath p;

						p.moveTo(s.points[0]);

						for (int i = 1; i < s.points.size(); ++i) p.lineTo(s.points[i]);

						p.closeSubpath();

						pp.addPath(p.translated(s.translate));

					} else if (s.type == laserapp::SvgShapeType::Circle) {

						const double r = s.rect.width();

						pp.addEllipse(s.p1 + s.translate, r, r);

					} else if (s.type == laserapp::SvgShapeType::Path) {

						pp.addPath(QTransform::fromTranslate(s.translate.x(), s.translate.y()).map(s.path));

					}

				}

				

				const QRectF b = pp.boundingRect();

				const double ornamentWidth = wSpin->value();

				const double spacing = ornamentWidth + 10.0; // width + 10mm gap

				const double offsetX = (layerIdx - (layers.size() - 1) / 2.0) * spacing;

				const QPointF layerCenter(wa.center().x() + offsetX, wa.center().y());

				const QPointF delta = b.isNull() ? layerCenter : QPointF(layerCenter.x() - b.center().x(), layerCenter.y() - b.center().y());

				

				for (auto &s : shapes) {

					s.layerIndex = actualLayerIdx;

					// Simple outline style for all shapes

					s.style.fill = Qt::transparent;

					s.style.fillNone = true;

					s.style.stroke = c;

					s.style.strokeWidth = 0.1; // Thin line for visibility

					s.translate += delta;

					newIndices.push_back(after.shapes.size());

					after.shapes.push_back(std::move(s));

				}

			}

			

			pendingReselectIndices_.clear(); // Don't auto-select generated shapes

			undoStack_.push(new ReplaceDocumentCommand(this, "Generate Ornament", before, after));

			

			editFurtherBtn->setEnabled(false);

		});



		connect(previewBtn, &QPushButton::clicked, &dlg, [&]() {

			updatePreview();

			sendToMachineBtn->setEnabled(true);

			editFurtherBtn->setEnabled(true);

		});



		connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);

		connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);



		positionGeneratorDialog(&dlg);



		if (dlg.exec() != QDialog::Accepted) {

			if (preview_) preview_->clearExternalPreview();

			return;

		}



		// Save settings

		if (preview_) preview_->clearExternalPreview();

		settings.setValue(keyBase + QStringLiteral("widthMm"), wSpin->value());

		settings.setValue(keyBase + QStringLiteral("heightMm"), hSpin->value());

		settings.setValue(keyBase + QStringLiteral("holeMm"), holeSpin->value());

		settings.setValue(insetKey, holeInsetSpin->value());

		settings.setValue(keyBase + QStringLiteral("kerfMm"), kerfSpin->value());

		settings.setValue(keyBase + QStringLiteral("layers"), layersSpin->value());

		settings.setValue(keyBase + QStringLiteral("type"), typeCombo->currentData().toInt());



		// Save layer settings

		for (int i = 0; i < layerTable->rowCount(); ++i) {

			auto *layerTypeCombo = qobject_cast<QComboBox*>(layerTable->cellWidget(i, 1));

			auto *borderSpin = qobject_cast<QDoubleSpinBox*>(layerTable->cellWidget(i, 2));

			if (layerTypeCombo) {

				settings.setValue(keyBase + QStringLiteral("layer") + QString::number(i) + QStringLiteral("type"), layerTypeCombo->currentData().toInt());

			}

			if (borderSpin) {

				settings.setValue(keyBase + QStringLiteral("layer") + QString::number(i) + QStringLiteral("borderWidth"), borderSpin->value());

			}

		}



		// Only generate if not already generated via Edit Further button

		if (editFurtherBtn->isEnabled()) {

			generateOrnamentShapes(false);

		}

	}

void MainWindow::generate3dSlices() {

		if (!structuredDoc_.has_value() || !preview_ || !preview_->isStructuredMode()) {

			const auto r = QMessageBox::question(

				this,

				QStringLiteral("Slice Mesh"),

				QStringLiteral("Mesh slicing requires a structured document.\n\nStart a new blank document now?"),

				QMessageBox::Yes | QMessageBox::No,

				QMessageBox::Yes);

			if (r != QMessageBox::Yes) {

				return;

			}

			if (!newDocumentFromTemplate()) {

				return;

			}

			QTimer::singleShot(0, this, [this] {

				if (zoomFitAction_) {

					zoomFitAction_->trigger();

				}

			});

			if (!structuredDoc_.has_value() || !preview_ || !preview_->isStructuredMode()) {

				statusBar()->showMessage(QStringLiteral("Mesh slicing requires structured edit mode."), 2500);

				return;

			}

		}



		using namespace Clipper2Lib;



		QSettings settings;

		const QString keyBase = QStringLiteral("Generators/3DSlices/");



		QDialog dlg(this);

		dlg.setWindowTitle(QStringLiteral("Slice Mesh (STL/OBJ)"));

		auto *outer = new QVBoxLayout(&dlg);

		auto *row = new QHBoxLayout();

		outer->addLayout(row, 1);



		// Left: scrollable settings

		auto *scroll = new QScrollArea(&dlg);

		scroll->setWidgetResizable(true);

		scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

		auto *content = new QWidget(scroll);

		content->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Minimum);

		scroll->setWidget(content);

		auto *form = new QFormLayout(content);

		form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

		row->addWidget(scroll, 1);



		// Right: 3D preview panel

		auto *previewPanel = new QWidget(&dlg);

		auto *previewLayout = new QVBoxLayout(previewPanel);

		previewLayout->setContentsMargins(0, 0, 0, 0);

		auto *previewWin = new laserapp::Gl3DPreviewWindow();

		auto *previewContainer = QWidget::createWindowContainer(previewWin, previewPanel);

		previewContainer->setMinimumWidth(360);

		previewContainer->setMinimumHeight(280);

		previewLayout->addWidget(previewContainer, 1);



		auto *previewControls = new QWidget(previewPanel);

		auto *pc = new QFormLayout(previewControls);

		pc->setContentsMargins(0, 0, 0, 0);

		pc->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);



		auto *previewModeCombo = new QComboBox(previewControls);

		previewModeCombo->addItem(QStringLiteral("Assembled"), int(laserapp::Gl3DPreviewWindow::ViewMode::Assembled));

		previewModeCombo->addItem(QStringLiteral("Mesh + slice plane"), int(laserapp::Gl3DPreviewWindow::ViewMode::MeshSlicePlane));

		pc->addRow(QStringLiteral("Preview:"), previewModeCombo);



		auto *showMeshCheck = new QCheckBox(QStringLiteral("Show mesh"), previewControls);

		showMeshCheck->setChecked(true);

		pc->addRow(showMeshCheck);



		auto *sliceSlider = new QSlider(Qt::Horizontal, previewControls);

		sliceSlider->setRange(0, 0);

		sliceSlider->setSingleStep(1);

		sliceSlider->setPageStep(1);

		pc->addRow(QStringLiteral("Slice:"), sliceSlider);



		auto *sliceInfo = new QLabel(previewControls);

		sliceInfo->setText(QString());

		sliceInfo->setWordWrap(true);

		pc->addRow(QStringLiteral("Info:"), sliceInfo);



		previewLayout->addWidget(previewControls, 0);

		row->addWidget(previewPanel, 1);



		connect(previewModeCombo, qOverload<int>(&QComboBox::currentIndexChanged), &dlg, [=](int) {

			previewWin->setViewMode(laserapp::Gl3DPreviewWindow::ViewMode(previewModeCombo->currentData().toInt()));

		});

		connect(showMeshCheck, &QCheckBox::toggled, &dlg, [=](bool on) { previewWin->setShowMesh(on); });

		connect(sliceSlider, &QSlider::valueChanged, &dlg, [=](int v) { previewWin->setCurrentSliceIndex(v); });

		connect(previewWin, &laserapp::Gl3DPreviewWindow::sliceCountChanged, &dlg, [=](int n) {

			if (n <= 0) {

				sliceSlider->setRange(0, 0);

				sliceSlider->setValue(0);

				return;

			}

			sliceSlider->setRange(0, n - 1);

			sliceSlider->setValue(std::clamp(sliceSlider->value(), 0, n - 1));

		});

		connect(previewWin, &laserapp::Gl3DPreviewWindow::currentSliceInfoChanged, &dlg, [=](const QString &t) {

			sliceInfo->setText(t);

		});



		// Live preview is wired up after all controls are created.



		// File picker row

		auto *fileRow = new QWidget(&dlg);

		auto *fileLayout = new QHBoxLayout(fileRow);

		fileLayout->setContentsMargins(0, 0, 0, 0);

		auto *fileEdit = new QLineEdit(fileRow);

		fileEdit->setPlaceholderText(QStringLiteral("Choose STL or OBJ…"));

		fileEdit->setText(settings.value(keyBase + QStringLiteral("path"), QString()).toString());

		auto *browseBtn = new QPushButton(QStringLiteral("Browse…"), fileRow);

		fileLayout->addWidget(fileEdit, 1);

		fileLayout->addWidget(browseBtn);

		form->addRow(QStringLiteral("Mesh file:"), fileRow);

		connect(browseBtn, &QPushButton::clicked, &dlg, [this, fileEdit] {

			const QString path = QFileDialog::getOpenFileName(

				this,

				QStringLiteral("Open Mesh"),

				QString(),

				QStringLiteral("Mesh Files (*.stl *.obj);;All Files (*.*)"));

			if (!path.isEmpty()) {

				fileEdit->setText(QDir::fromNativeSeparators(path));

			}

		});



		auto *modeCombo = new QComboBox(&dlg);

		modeCombo->addItem(QStringLiteral("Stacked slices (glue)"), 0);

		modeCombo->addItem(QStringLiteral("Ribs (interlocking)"), 1);

		modeCombo->setCurrentIndex(std::clamp(settings.value(keyBase + QStringLiteral("mode"), 0).toInt(), 0, 1));

		form->addRow(QStringLiteral("Mode:"), modeCombo);



		auto *axisCombo = new QComboBox(&dlg);

		axisCombo->addItem(QStringLiteral("Z (XY slices)"), int(laserapp::SliceAxis::Z));

		axisCombo->addItem(QStringLiteral("Y (XZ slices)"), int(laserapp::SliceAxis::Y));

		axisCombo->addItem(QStringLiteral("X (YZ slices)"), int(laserapp::SliceAxis::X));

		axisCombo->setCurrentIndex(std::clamp(settings.value(keyBase + QStringLiteral("axis"), 0).toInt(), 0, 2));

		form->addRow(QStringLiteral("Slice axis:"), axisCombo);



		auto *thicknessSpin = new QDoubleSpinBox(&dlg);

		thicknessSpin->setRange(0.1, 200.0);

		thicknessSpin->setDecimals(3);

		thicknessSpin->setValue(settings.value(keyBase + QStringLiteral("sliceThicknessMm"), 3.0).toDouble());

		thicknessSpin->setSuffix(QStringLiteral(" mm"));

		auto *thicknessLabel = new QLabel(QStringLiteral("Slice thickness:"), &dlg);

		form->addRow(thicknessLabel, thicknessSpin);



		auto *unitsCombo = new QComboBox(&dlg);

		unitsCombo->addItem(QStringLiteral("Millimeters"), 1);

		unitsCombo->addItem(QStringLiteral("Inches"), 25.4);

		const int unitIdx = std::clamp(settings.value(keyBase + QStringLiteral("modelUnitsIndex"), 0).toInt(), 0, 1);

		unitsCombo->setCurrentIndex(unitIdx);

		form->addRow(QStringLiteral("Model units:"), unitsCombo);



		// Scale

		enum class ScaleMode {

			ScaleFactor = 0,

			TargetHeight = 1,

			TargetMaxDimension = 2,

		};

		auto *scaleModeCombo = new QComboBox(&dlg);

		scaleModeCombo->addItem(QStringLiteral("Scale factor"), int(ScaleMode::ScaleFactor));

		scaleModeCombo->addItem(QStringLiteral("Target height"), int(ScaleMode::TargetHeight));

		scaleModeCombo->addItem(QStringLiteral("Target max dimension"), int(ScaleMode::TargetMaxDimension));

		scaleModeCombo->setCurrentIndex(std::clamp(settings.value(keyBase + QStringLiteral("scaleModeIndex"), 0).toInt(), 0, 2));

		form->addRow(QStringLiteral("Scale:"), scaleModeCombo);



		auto *scaleFactorSpin = new QDoubleSpinBox(&dlg);

		scaleFactorSpin->setRange(0.001, 1000.0);

		scaleFactorSpin->setDecimals(6);

		scaleFactorSpin->setValue(settings.value(keyBase + QStringLiteral("scaleFactor"), 1.0).toDouble());

		auto *scaleFactorLabel = new QLabel(QStringLiteral("Scale factor:"), &dlg);

		form->addRow(scaleFactorLabel, scaleFactorSpin);



		auto *targetHeightSpin = new QDoubleSpinBox(&dlg);

		targetHeightSpin->setRange(0.1, 100000.0);

		targetHeightSpin->setDecimals(3);

		targetHeightSpin->setValue(settings.value(keyBase + QStringLiteral("targetHeightMm"), 50.0).toDouble());

		targetHeightSpin->setSuffix(QStringLiteral(" mm"));

		auto *targetHeightLabel = new QLabel(QStringLiteral("Target height:"), &dlg);

		form->addRow(targetHeightLabel, targetHeightSpin);



		auto *targetMaxSpin = new QDoubleSpinBox(&dlg);

		targetMaxSpin->setRange(0.1, 100000.0);

		targetMaxSpin->setDecimals(3);

		targetMaxSpin->setValue(settings.value(keyBase + QStringLiteral("targetMaxDimMm"), 100.0).toDouble());

		targetMaxSpin->setSuffix(QStringLiteral(" mm"));

		auto *targetMaxLabel = new QLabel(QStringLiteral("Target max dimension:"), &dlg);

		form->addRow(targetMaxLabel, targetMaxSpin);



		auto updateScaleUi = [&]() {

			const ScaleMode sm = ScaleMode(std::clamp(scaleModeCombo->currentData().toInt(), 0, 2));

			const bool isFactor = (sm == ScaleMode::ScaleFactor);

			const bool isHeight = (sm == ScaleMode::TargetHeight);

			const bool isMax = (sm == ScaleMode::TargetMaxDimension);

			scaleFactorLabel->setVisible(isFactor);

			scaleFactorSpin->setVisible(isFactor);

			targetHeightLabel->setVisible(isHeight);

			targetHeightSpin->setVisible(isHeight);

			targetMaxLabel->setVisible(isMax);

			targetMaxSpin->setVisible(isMax);

		};

		updateScaleUi();

		connect(scaleModeCombo, qOverload<int>(&QComboBox::currentIndexChanged), &dlg, [=](int) { updateScaleUi(); });



	// Hollow

		auto *hollowCheck = new QCheckBox(QStringLiteral("Hollow (ring shell)"), &dlg);

		hollowCheck->setChecked(settings.value(keyBase + QStringLiteral("hollowEnabled"), false).toBool());

		form->addRow(hollowCheck);

		auto *shellSpin = new QDoubleSpinBox(&dlg);

		shellSpin->setRange(0.1, 200.0);

		shellSpin->setDecimals(3);

		shellSpin->setValue(settings.value(keyBase + QStringLiteral("shellThicknessMm"), 2.0).toDouble());

		shellSpin->setSuffix(QStringLiteral(" mm"));

		shellSpin->setEnabled(hollowCheck->isChecked());

		form->addRow(QStringLiteral("Shell thickness:"), shellSpin);

		connect(hollowCheck, &QCheckBox::toggled, &dlg, [=](bool on) { shellSpin->setEnabled(on); });



		// Infill

		auto *infillCheck = new QCheckBox(QStringLiteral("Rectilinear infill"), &dlg);

		infillCheck->setChecked(settings.value(keyBase + QStringLiteral("infillEnabled"), false).toBool());

		form->addRow(infillCheck);

		auto *infillSpacingSpin = new QDoubleSpinBox(&dlg);

		infillSpacingSpin->setRange(0.2, 500.0);

		infillSpacingSpin->setDecimals(3);

		infillSpacingSpin->setValue(settings.value(keyBase + QStringLiteral("infillSpacingMm"), 8.0).toDouble());

		infillSpacingSpin->setSuffix(QStringLiteral(" mm"));

		infillSpacingSpin->setEnabled(infillCheck->isChecked());

		form->addRow(QStringLiteral("Infill spacing:"), infillSpacingSpin);

		auto *infillAngleSpin = new QDoubleSpinBox(&dlg);

		infillAngleSpin->setRange(-180.0, 180.0);

		infillAngleSpin->setDecimals(1);

		infillAngleSpin->setValue(settings.value(keyBase + QStringLiteral("infillAngleDeg"), 0.0).toDouble());

		infillAngleSpin->setSuffix(QStringLiteral("°"));

		infillAngleSpin->setEnabled(infillCheck->isChecked());

		form->addRow(QStringLiteral("Infill angle:"), infillAngleSpin);

		connect(infillCheck, &QCheckBox::toggled, &dlg, [=](bool on) {

			infillSpacingSpin->setEnabled(on);

			infillAngleSpin->setEnabled(on);

		});



		// Labels

		auto *labelsCheck = new QCheckBox(QStringLiteral("Add labels"), &dlg);

		labelsCheck->setChecked(settings.value(keyBase + QStringLiteral("labelsEnabled"), false).toBool());

		form->addRow(labelsCheck);



		// Work area (packing bounds)

		const QRectF defaultWorkArea = workAreaRect();

		auto *workAreaWSpin = new QDoubleSpinBox(&dlg);

		workAreaWSpin->setRange(10.0, 100000.0);

		workAreaWSpin->setDecimals(1);

		workAreaWSpin->setSuffix(QStringLiteral(" mm"));

		workAreaWSpin->setValue(settings.value(keyBase + QStringLiteral("workAreaWidthMm"), defaultWorkArea.width()).toDouble());

		form->addRow(QStringLiteral("Work area width:"), workAreaWSpin);



		auto *workAreaHSpin = new QDoubleSpinBox(&dlg);

		workAreaHSpin->setRange(10.0, 100000.0);

		workAreaHSpin->setDecimals(1);

		workAreaHSpin->setSuffix(QStringLiteral(" mm"));

		workAreaHSpin->setValue(settings.value(keyBase + QStringLiteral("workAreaHeightMm"), defaultWorkArea.height()).toDouble());

		form->addRow(QStringLiteral("Work area height:"), workAreaHSpin);



		// Ribs-only fields

		auto *materialThickSpin = new QDoubleSpinBox(&dlg);

		materialThickSpin->setRange(0.1, 50.0);

		materialThickSpin->setDecimals(3);

		materialThickSpin->setValue(settings.value(keyBase + QStringLiteral("materialThicknessMm"), 3.0).toDouble());

		materialThickSpin->setSuffix(QStringLiteral(" mm"));

		auto *materialThickLabel = new QLabel(QStringLiteral("Material thickness:"), &dlg);

		form->addRow(materialThickLabel, materialThickSpin);



		auto *slotKerfSpin = new QDoubleSpinBox(&dlg);

		slotKerfSpin->setRange(0.0, 2.0);

		slotKerfSpin->setDecimals(3);

		slotKerfSpin->setSingleStep(0.01);

		slotKerfSpin->setValue(settings.value(keyBase + QStringLiteral("slotKerfMm"), 0.10).toDouble());

		slotKerfSpin->setSuffix(QStringLiteral(" mm"));

		slotKerfSpin->setToolTip(QStringLiteral("Kerf used to widen slots for fit (slot width = thickness + kerf)."));

		auto *slotKerfLabel = new QLabel(QStringLiteral("Slot kerf:"), &dlg);

		form->addRow(slotKerfLabel, slotKerfSpin);



		auto setModeUi = [&]() {

			const bool ribs = (modeCombo->currentIndex() == 1);

			thicknessLabel->setText(ribs ? QStringLiteral("Rib spacing:") : QStringLiteral("Slice thickness:"));

			// Hollow/infill only make sense in stacked-slices mode.

			hollowCheck->setEnabled(!ribs);

			shellSpin->setEnabled(!ribs && hollowCheck->isChecked());

			infillCheck->setEnabled(!ribs);

			infillSpacingSpin->setEnabled(!ribs && infillCheck->isChecked());

			infillAngleSpin->setEnabled(!ribs && infillCheck->isChecked());



			materialThickLabel->setVisible(ribs);

			materialThickSpin->setVisible(ribs);

			slotKerfLabel->setVisible(ribs);

			slotKerfSpin->setVisible(ribs);

		};

		setModeUi();

		connect(modeCombo, qOverload<int>(&QComboBox::currentIndexChanged), &dlg, [=](int) { setModeUi(); });



		// Live preview (debounced)

		QTimer previewTimer(&dlg);

		previewTimer.setSingleShot(true);

		previewTimer.setInterval(250);

		laserapp::MeshImportResult cachedImp;

		QString cachedPath;

		auto schedulePreview = [&]() {

			previewTimer.start();

		};

		auto recomputePreview = [&]() {

			const QString meshPathLocal = fileEdit->text().trimmed();

			if (meshPathLocal.isEmpty()) {

				previewWin->clearAll();

				sliceInfo->setText(QString());

				return;

			}



			if (cachedPath != meshPathLocal) {

				cachedPath = meshPathLocal;

				cachedImp = laserapp::loadMeshFromFile(meshPathLocal);

			}

			if (!cachedImp.ok()) {

				previewWin->clearAll();

				sliceInfo->setText(QStringLiteral("Mesh import failed."));

				return;

			}



			// Compute scale multiplier from mesh bounds (in model units).

			QVector3D mn(std::numeric_limits<float>::infinity(), std::numeric_limits<float>::infinity(), std::numeric_limits<float>::infinity());

			QVector3D mx(-std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity());

			for (const auto &v : cachedImp.mesh.vertices) {

				mn.setX(std::min(mn.x(), v.x()));

				mn.setY(std::min(mn.y(), v.y()));

				mn.setZ(std::min(mn.z(), v.z()));

				mx.setX(std::max(mx.x(), v.x()));

				mx.setY(std::max(mx.y(), v.y()));

				mx.setZ(std::max(mx.z(), v.z()));

			}

			const QVector3D ext(mx.x() - mn.x(), mx.y() - mn.y(), mx.z() - mn.z());

			const double baseUnitsToMmLocal = unitsCombo->currentData().toDouble();

			double extraScaleLocal = 1.0;

			const ScaleMode smLocal = ScaleMode(std::clamp(scaleModeCombo->currentData().toInt(), 0, 2));

			if (smLocal == ScaleMode::ScaleFactor) {

				extraScaleLocal = std::max(0.000001, scaleFactorSpin->value());

			} else if (smLocal == ScaleMode::TargetHeight) {

				const laserapp::SliceAxis sa = laserapp::SliceAxis(axisCombo->currentData().toInt());

				double axisExtent = 0.0;

				switch (sa) {

					case laserapp::SliceAxis::X: axisExtent = ext.x(); break;

					case laserapp::SliceAxis::Y: axisExtent = ext.y(); break;

					case laserapp::SliceAxis::Z: axisExtent = ext.z(); break;

				}

				const double curHeightMm = double(axisExtent) * baseUnitsToMmLocal;

				const double targetMm = std::max(0.1, targetHeightSpin->value());

				if (!(curHeightMm > 1e-9)) {

					previewWin->clearAll();

					sliceInfo->setText(QStringLiteral("Model height is ~0 along axis."));

					return;

				}

				extraScaleLocal = targetMm / curHeightMm;

			} else {

				const double curMaxMm = double(std::max({ext.x(), ext.y(), ext.z()})) * baseUnitsToMmLocal;

				const double targetMm = std::max(0.1, targetMaxSpin->value());

				if (!(curMaxMm > 1e-9)) {

					previewWin->clearAll();

					sliceInfo->setText(QStringLiteral("Model size is ~0."));

					return;

				}

				extraScaleLocal = targetMm / curMaxMm;

			}



			laserapp::SliceSettings ssLocal;

			ssLocal.axis = laserapp::SliceAxis(axisCombo->currentData().toInt());

			ssLocal.sliceThicknessMm = thicknessSpin->value();

			ssLocal.modelUnitsToMm = baseUnitsToMmLocal * extraScaleLocal;

			const bool ribsLocal = (modeCombo->currentIndex() == 1);

			ssLocal.hollowEnabled = !ribsLocal && hollowCheck->isChecked();

			ssLocal.shellThicknessMm = shellSpin->value();

			ssLocal.infillEnabled = !ribsLocal && infillCheck->isChecked();

			ssLocal.infillSpacingMm = infillSpacingSpin->value();

			ssLocal.infillAngleDeg = infillAngleSpin->value();



			laserapp::TriangleMesh meshMm = cachedImp.mesh;

			for (auto &v : meshMm.vertices) {

				v *= float(ssLocal.modelUnitsToMm);

			}

			previewWin->setMeshMm(meshMm);

			previewWin->setSlabThicknessMm(ribsLocal ? materialThickSpin->value() : thicknessSpin->value());



			if (!ribsLocal) {

				const laserapp::SlicesResult slicedLocal = laserapp::sliceMeshTo2D(cachedImp.mesh, ssLocal);

				if (!slicedLocal.ok()) {

					previewWin->clearAll();

					previewWin->setMeshMm(meshMm);

					sliceInfo->setText(QStringLiteral("Slicing failed."));

					return;

				}

				previewWin->setSlices(slicedLocal, ssLocal.axis);

			} else {

				// Ribs: create two orthogonal rib sets in planes containing the selected axis.

				enum class Axis3 { X = 0, Y = 1, Z = 2 };

				auto axis3FromSliceAxisLocal = [&](laserapp::SliceAxis a) -> Axis3 {

					switch (a) {

						case laserapp::SliceAxis::X: return Axis3::X;

						case laserapp::SliceAxis::Y: return Axis3::Y;

						case laserapp::SliceAxis::Z: return Axis3::Z;

					}

					return Axis3::Z;

				};

				laserapp::SliceAxis ribsAxisALocal = laserapp::SliceAxis::X;

				laserapp::SliceAxis ribsAxisBLocal = laserapp::SliceAxis::Y;

				const Axis3 buildAxis = axis3FromSliceAxisLocal(ssLocal.axis);

				switch (buildAxis) {

					case Axis3::Z: ribsAxisALocal = laserapp::SliceAxis::X; ribsAxisBLocal = laserapp::SliceAxis::Y; break;

					case Axis3::Y: ribsAxisALocal = laserapp::SliceAxis::X; ribsAxisBLocal = laserapp::SliceAxis::Z; break;

					case Axis3::X: ribsAxisALocal = laserapp::SliceAxis::Y; ribsAxisBLocal = laserapp::SliceAxis::Z; break;

				}

				laserapp::SliceSettings sa = ssLocal;

				laserapp::SliceSettings sb = ssLocal;

				sa.axis = ribsAxisALocal;

				sb.axis = ribsAxisBLocal;

				sa.hollowEnabled = false;

				sb.hollowEnabled = false;

				sa.infillEnabled = false;

				sb.infillEnabled = false;

				const laserapp::SlicesResult ribsA2 = laserapp::sliceMeshTo2D(cachedImp.mesh, sa);

				const laserapp::SlicesResult ribsB2 = laserapp::sliceMeshTo2D(cachedImp.mesh, sb);

				if (!ribsA2.ok() || !ribsB2.ok()) {

					previewWin->clearAll();

					previewWin->setMeshMm(meshMm);

					sliceInfo->setText(QStringLiteral("Ribs slicing failed."));

					return;

				}

				previewWin->setRibs(ribsA2, ribsAxisALocal, ribsB2, ribsAxisBLocal);

			}

		};

		connect(&previewTimer, &QTimer::timeout, &dlg, [=]() { recomputePreview(); });



		// Trigger preview refresh on relevant input changes.

		connect(fileEdit, &QLineEdit::textChanged, &dlg, [=](const QString &) { schedulePreview(); });

		connect(modeCombo, qOverload<int>(&QComboBox::currentIndexChanged), &dlg, [=](int) { schedulePreview(); });

		connect(axisCombo, qOverload<int>(&QComboBox::currentIndexChanged), &dlg, [=](int) { schedulePreview(); });

		connect(thicknessSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), &dlg, [=](double) { schedulePreview(); });

		connect(unitsCombo, qOverload<int>(&QComboBox::currentIndexChanged), &dlg, [=](int) { schedulePreview(); });

		connect(scaleModeCombo, qOverload<int>(&QComboBox::currentIndexChanged), &dlg, [=](int) { schedulePreview(); });

		connect(scaleFactorSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), &dlg, [=](double) { schedulePreview(); });

		connect(targetHeightSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), &dlg, [=](double) { schedulePreview(); });

		connect(targetMaxSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), &dlg, [=](double) { schedulePreview(); });

		connect(hollowCheck, &QCheckBox::toggled, &dlg, [=](bool) { schedulePreview(); });

		connect(shellSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), &dlg, [=](double) { schedulePreview(); });

		connect(infillCheck, &QCheckBox::toggled, &dlg, [=](bool) { schedulePreview(); });

		connect(infillSpacingSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), &dlg, [=](double) { schedulePreview(); });

		connect(infillAngleSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), &dlg, [=](double) { schedulePreview(); });



		// Initial preview.

		schedulePreview();



		auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);

		outer->addWidget(buttons);

		connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);

		connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

		positionGeneratorDialog(&dlg);

		if (dlg.exec() != QDialog::Accepted) {

			return;

		}



		// Capture UI values and run generation after the dialog is destroyed.

		// This prevents QOpenGLWidget native surface stacking issues that can black out the main window.

		const QString meshPath = fileEdit->text().trimmed();

		const int modeIndex = modeCombo->currentIndex();

		const int axisIndex = axisCombo->currentIndex();

		const int axisData = axisCombo->currentData().toInt();

		const double sliceThicknessMm = thicknessSpin->value();

		const int modelUnitsIndex = unitsCombo->currentIndex();

		const double baseUnitsToMm = unitsCombo->currentData().toDouble();

		const int scaleModeIndex = scaleModeCombo->currentIndex();

		const int scaleModeData = std::clamp(scaleModeCombo->currentData().toInt(), 0, 2);

		const double scaleFactor = scaleFactorSpin->value();

		const double targetHeightMm = targetHeightSpin->value();

		const double targetMaxDimMm = targetMaxSpin->value();

		const bool hollowEnabled = hollowCheck->isChecked();

		const double shellThicknessMm = shellSpin->value();

		const bool infillEnabled = infillCheck->isChecked();

		const double infillSpacingMm = infillSpacingSpin->value();

		const double infillAngleDeg = infillAngleSpin->value();

		const bool labelsEnabled = labelsCheck->isChecked();

		const double materialThicknessMm = materialThickSpin->value();

		const double slotKerfMm = slotKerfSpin->value();

		const double packAreaWidthMm = workAreaWSpin->value();

		const double packAreaHeightMm = workAreaHSpin->value();



		settings.setValue(keyBase + QStringLiteral("path"), meshPath);

		settings.setValue(keyBase + QStringLiteral("mode"), modeIndex);

		settings.setValue(keyBase + QStringLiteral("axis"), axisIndex);

		settings.setValue(keyBase + QStringLiteral("sliceThicknessMm"), sliceThicknessMm);

		settings.setValue(keyBase + QStringLiteral("modelUnitsIndex"), modelUnitsIndex);

		settings.setValue(keyBase + QStringLiteral("scaleModeIndex"), scaleModeIndex);

		settings.setValue(keyBase + QStringLiteral("scaleFactor"), scaleFactor);

		settings.setValue(keyBase + QStringLiteral("targetHeightMm"), targetHeightMm);

		settings.setValue(keyBase + QStringLiteral("targetMaxDimMm"), targetMaxDimMm);

		settings.setValue(keyBase + QStringLiteral("hollowEnabled"), hollowEnabled);

		settings.setValue(keyBase + QStringLiteral("shellThicknessMm"), shellThicknessMm);

		settings.setValue(keyBase + QStringLiteral("infillEnabled"), infillEnabled);

		settings.setValue(keyBase + QStringLiteral("infillSpacingMm"), infillSpacingMm);

		settings.setValue(keyBase + QStringLiteral("infillAngleDeg"), infillAngleDeg);

		settings.setValue(keyBase + QStringLiteral("labelsEnabled"), labelsEnabled);

		settings.setValue(keyBase + QStringLiteral("materialThicknessMm"), materialThicknessMm);

		settings.setValue(keyBase + QStringLiteral("slotKerfMm"), slotKerfMm);

		settings.setValue(keyBase + QStringLiteral("workAreaWidthMm"), packAreaWidthMm);

		settings.setValue(keyBase + QStringLiteral("workAreaHeightMm"), packAreaHeightMm);



		previewTimer.stop();

		dlg.hide();



	QTimer::singleShot(0, this, [=]() {

		using namespace Clipper2Lib;

		if (meshPath.isEmpty()) {

			QMessageBox::warning(this, "Generate 3D Slices", "Please choose a mesh file (STL or OBJ)." );

			return;

		}



		laserapp::MeshImportResult imp = laserapp::loadMeshFromFile(meshPath);

		if (!imp.ok()) {

			QMessageBox::warning(this, "Generate 3D Slices", "Failed to load mesh file.");

			return;

		}



		// Compute scale multiplier from mesh bounds (in model units).

		QVector3D mn(std::numeric_limits<float>::infinity(), std::numeric_limits<float>::infinity(), std::numeric_limits<float>::infinity());

		QVector3D mx(-std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity());

		for (const auto &v : imp.mesh.vertices) {

			mn.setX(std::min(mn.x(), v.x()));

			mn.setY(std::min(mn.y(), v.y()));

			mn.setZ(std::min(mn.z(), v.z()));

			mx.setX(std::max(mx.x(), v.x()));

			mx.setY(std::max(mx.y(), v.y()));

			mx.setZ(std::max(mx.z(), v.z()));

		}

		const QVector3D ext(mx.x() - mn.x(), mx.y() - mn.y(), mx.z() - mn.z());

		double extraScale = 1.0;

		const ScaleMode sm = ScaleMode(scaleModeData);

		if (sm == ScaleMode::ScaleFactor) {

			extraScale = std::max(0.000001, scaleFactor);

		} else if (sm == ScaleMode::TargetHeight) {

			const laserapp::SliceAxis sa = laserapp::SliceAxis(axisData);

			double axisExtent = 0.0;

			switch (sa) {

				case laserapp::SliceAxis::X: axisExtent = ext.x(); break;

				case laserapp::SliceAxis::Y: axisExtent = ext.y(); break;

				case laserapp::SliceAxis::Z: axisExtent = ext.z(); break;

			}

			const double curHeightMm = double(axisExtent) * baseUnitsToMm;

			const double targetMm = std::max(0.1, targetHeightMm);

			if (!(curHeightMm > 1e-9)) {

				QMessageBox::warning(this, "Generate 3D Slices", "Model height is ~0 along the selected slice axis; can't scale to target height.");

				return;

			}

			extraScale = targetMm / curHeightMm;

		} else {

			const double curMaxMm = double(std::max({ext.x(), ext.y(), ext.z()})) * baseUnitsToMm;

			const double targetMm = std::max(0.1, targetMaxDimMm);

			if (!(curMaxMm > 1e-9)) {

				QMessageBox::warning(this, "Generate 3D Slices", "Model size is ~0; can't scale to target max dimension.");

				return;

			}

			extraScale = targetMm / curMaxMm;

		}



		laserapp::SliceSettings ss;

		ss.axis = laserapp::SliceAxis(axisData);

		ss.sliceThicknessMm = sliceThicknessMm;

		ss.modelUnitsToMm = baseUnitsToMm * extraScale;

		const bool ribsMode = (modeIndex == 1);

		ss.hollowEnabled = !ribsMode && hollowEnabled;

		ss.shellThicknessMm = shellThicknessMm;

		ss.infillEnabled = !ribsMode && infillEnabled;

		ss.infillSpacingMm = infillSpacingMm;

		ss.infillAngleDeg = infillAngleDeg;



		auto mmToI = [&](double mm) -> int64_t {

			return (int64_t)llround(mm * double(laserapp::kSliceClipperScale));

		};



		enum class Axis3 { X = 0, Y = 1, Z = 2 };

		auto axis3FromSliceAxis = [&](laserapp::SliceAxis a) -> Axis3 {

			switch (a) {

				case laserapp::SliceAxis::X: return Axis3::X;

				case laserapp::SliceAxis::Y: return Axis3::Y;

				case laserapp::SliceAxis::Z: return Axis3::Z;

			}

			return Axis3::Z;

		};



		auto planeAxes = [&](laserapp::SliceAxis sliceAxis, Axis3 &outU, Axis3 &outV) {

			// Matches laserapp::project2D in mesh_slicer.cpp

			switch (sliceAxis) {

				case laserapp::SliceAxis::Z: outU = Axis3::X; outV = Axis3::Y; break;

				case laserapp::SliceAxis::Y: outU = Axis3::X; outV = Axis3::Z; break;

				case laserapp::SliceAxis::X: outU = Axis3::Y; outV = Axis3::Z; break;

			}

		};



		auto intervalsForUConst = [&](const Paths64 &polys, int64_t uConst) {

			QVector<int64_t> inter;

			for (const auto &p : polys) {

				const int n = (int)p.size();

				if (n < 3) continue;

				for (int i = 0; i < n; ++i) {

					const Point64 a = p[i];

					const Point64 b = p[(i + 1) % n];

					const int64_t x1 = a.x, y1 = a.y;

					const int64_t x2 = b.x, y2 = b.y;

					if (x1 == x2) continue;

					// half-open edge crossing to avoid double counting vertices

					const bool cond = ((x1 <= uConst) && (x2 > uConst)) || ((x2 <= uConst) && (x1 > uConst));

					if (!cond) continue;

					const double t = double(uConst - x1) / double(x2 - x1);

					const double yy = double(y1) + t * double(y2 - y1);

					inter.push_back((int64_t)llround(yy));

				}

			}

			std::sort(inter.begin(), inter.end());

			QVector<QPair<int64_t, int64_t>> intervals;

			for (int i = 0; i + 1 < inter.size(); i += 2) {

				int64_t a = inter[i];

				int64_t b = inter[i + 1];

				if (b < a) std::swap(a, b);

				if (b > a) intervals.push_back({a, b});

			}

			return intervals;

		};



		auto intervalsForVConst = [&](const Paths64 &polys, int64_t vConst) {

			// Swap roles: treat (u,v) as (x,y) by swapping x/y.

			Paths64 swapped;

			swapped.reserve(polys.size());

			for (const auto &p : polys) {

				Path64 q;

				q.reserve(p.size());

				for (const auto &pt : p) q.push_back(Point64(pt.y, pt.x));

				swapped.push_back(std::move(q));

			}

			// intervals in u become returned as pairs in swapped-v (which is original-u)

			return intervalsForUConst(swapped, vConst);

		};



		auto overlaps = [&](const QVector<QPair<int64_t, int64_t>> &a, const QVector<QPair<int64_t, int64_t>> &b) {

			QVector<QPair<int64_t, int64_t>> out;

			int i = 0, j = 0;

			while (i < a.size() && j < b.size()) {

				const int64_t lo = std::max(a[i].first, b[j].first);

				const int64_t hi = std::min(a[i].second, b[j].second);

				if (hi > lo) out.push_back({lo, hi});

				if (a[i].second < b[j].second) ++i; else ++j;

			}

			return out;

		};



		laserapp::SlicesResult sliced;

		laserapp::SlicesResult ribsA;

		laserapp::SlicesResult ribsB;

		laserapp::SliceAxis ribsAxisA = laserapp::SliceAxis::X;

		laserapp::SliceAxis ribsAxisB = laserapp::SliceAxis::Y;

		if (!ribsMode) {

			sliced = laserapp::sliceMeshTo2D(imp.mesh, ss);

			if (!sliced.ok()) {

				QMessageBox::warning(this, "Generate 3D Slices", QString("Slicing failed:\n%1").arg(sliced.error));

				return;

			}

		} else {

			// Ribs: create two orthogonal rib sets in planes containing the selected axis.

			const Axis3 buildAxis = axis3FromSliceAxis(ss.axis);

			switch (buildAxis) {

				case Axis3::Z: ribsAxisA = laserapp::SliceAxis::X; ribsAxisB = laserapp::SliceAxis::Y; break;

				case Axis3::Y: ribsAxisA = laserapp::SliceAxis::X; ribsAxisB = laserapp::SliceAxis::Z; break;

				case Axis3::X: ribsAxisA = laserapp::SliceAxis::Y; ribsAxisB = laserapp::SliceAxis::Z; break;

			}

			laserapp::SliceSettings sa = ss;

			laserapp::SliceSettings sb = ss;

			sa.axis = ribsAxisA;

			sb.axis = ribsAxisB;

			sa.hollowEnabled = false;

			sb.hollowEnabled = false;

			sa.infillEnabled = false;

			sb.infillEnabled = false;

			ribsA = laserapp::sliceMeshTo2D(imp.mesh, sa);

			ribsB = laserapp::sliceMeshTo2D(imp.mesh, sb);

			if (!ribsA.ok() || !ribsB.ok()) {

				QMessageBox::warning(this, "Generate 3D Slices", QString("Ribs slicing failed.\n\nSet A: %1\nSet B: %2")

					.arg(ribsA.error.isEmpty() ? QStringLiteral("OK") : ribsA.error)

					.arg(ribsB.error.isEmpty() ? QStringLiteral("OK") : ribsB.error));

				return;

			}

		}



		// Update the main OpenGL 3D view with the assembled result.

		if (glMainWindow_) {

			laserapp::TriangleMesh meshMm = imp.mesh;

			for (auto &v : meshMm.vertices) {

				v *= float(ss.modelUnitsToMm);

			}

			glMainWindow_->setMeshMm(meshMm);

			glMainWindow_->setViewMode(laserapp::Gl3DPreviewWindow::ViewMode::Assembled);

			glMainWindow_->setShowMesh(true);

			glMainWindow_->setSlabThicknessMm(ribsMode ? materialThicknessMm : sliceThicknessMm);

			if (!ribsMode) {

				glMainWindow_->setSlices(sliced, ss.axis);

			} else {

				glMainWindow_->setRibs(ribsA, ribsAxisA, ribsB, ribsAxisB);

			}

			main3dMode_ = Main3DContentMode::MeshSlices;

		}



		laserapp::SvgDocument before = *structuredDoc_;

		laserapp::SvgDocument after = makeGeneratorBaseDocument();

		const QVector<int> baseLayer = ensureGeneratorLayers(after, 1, ribsMode ? QStringLiteral("3D Ribs") : QStringLiteral("3D Slices"));

		const int cutLayerIdx = baseLayer.isEmpty() ? 0 : baseLayer[0];

		const QColor cutColor = after.layers[cutLayerIdx].color;



		// Allocate group ids so each slice/rib (cut+infill+label) stays together.

		int maxGid = 0;

		for (const auto &s : after.shapes) {

			maxGid = qMax(maxGid, s.groupId);

		}

		auto allocGroupId = [&]() -> int {

			return ++maxGid;

		};



		int infillLayerIdx = cutLayerIdx;

		QColor infillColor = cutColor;

		if (!ribsMode && ss.infillEnabled) {

			laserapp::SvgLayer nl = after.layers[cutLayerIdx];

			nl.name = uniqueLayerName(after.layers, QStringLiteral("3D Slices Infill"));

			nl.color = nextLayerColor(after.layers.size());

			nl.opType = laserapp::LayerOperationType::Engrave;

			nl.engraveMode = laserapp::EngraveMode::Line;

			infillLayerIdx = after.layers.size();

			infillColor = nl.color;

			after.layers.push_back(std::move(nl));

		}



		int labelLayerIdx = cutLayerIdx;

		QColor labelColor = cutColor;

		if (labelsEnabled) {

			laserapp::SvgLayer nl = after.layers[cutLayerIdx];

			nl.name = uniqueLayerName(after.layers, ribsMode ? QStringLiteral("3D Ribs Labels") : QStringLiteral("3D Slices Labels"));

			nl.color = nextLayerColor(after.layers.size());

			nl.opType = laserapp::LayerOperationType::Engrave;

			nl.engraveMode = laserapp::EngraveMode::Line;

			labelLayerIdx = after.layers.size();

			labelColor = nl.color;

			after.layers.push_back(std::move(nl));

		}



		auto axisLetter = [&](laserapp::SliceAxis a) -> QChar {

			switch (a) {

				case laserapp::SliceAxis::X: return QChar('X');

				case laserapp::SliceAxis::Y: return QChar('Y');

				case laserapp::SliceAxis::Z: return QChar('Z');

			}

			return QChar('Z');

		};



		auto pathBoundsMm = [&](const Clipper2Lib::Path64 &p) -> QRectF {

			if (p.empty()) return {};

			double minX = laserapp::sliceClipperToMm(p[0].x);

			double maxX = minX;

			double minY = laserapp::sliceClipperToMm(p[0].y);

			double maxY = minY;

			for (const auto &pt : p) {

				const double x = laserapp::sliceClipperToMm(pt.x);

				const double y = laserapp::sliceClipperToMm(pt.y);

				if (!qIsFinite(x) || !qIsFinite(y)) continue;

				minX = std::min(minX, x);

				maxX = std::max(maxX, x);

				minY = std::min(minY, y);

				maxY = std::max(maxY, y);

			}

			return QRectF(QPointF(minX, minY), QPointF(maxX, maxY)).normalized();

		};



		auto isRingLike = [&](const laserapp::SliceResult &sr, double partBw, double partBh, QRectF &outOuterB, QRectF &outInnerB) -> bool {

			if ((int)sr.cutClosed.size() < 2) return false;

			const double aspect = (partBh > 1e-9) ? (partBw / partBh) : 0.0;

			if (!(aspect > 0.75 && aspect < 1.33)) return false;

			struct Item { QRectF b; double area = 0.0; };

			QVector<Item> items;

			items.reserve(int(sr.cutClosed.size()));

			for (const auto &p : sr.cutClosed) {

				const QRectF b = pathBoundsMm(p);

				if (!b.isValid() || b.isEmpty()) continue;

				const double a = std::abs(b.width() * b.height());

				items.push_back({b, a});

			}

			if (items.size() < 2) return false;

			std::sort(items.begin(), items.end(), [](const Item &a, const Item &b) { return a.area > b.area; });

			const QRectF outerB = items[0].b;

			const QRectF innerB = items[1].b;

			if (!outerB.contains(innerB)) return false;

			const double ratio = (items[0].area > 1e-9) ? (items[1].area / items[0].area) : 0.0;

			if (!(ratio > 0.02 && ratio < 0.95)) return false;

			outOuterB = outerB;

			outInnerB = innerB;

			return true;

		};



		const QRectF wa(0.0, 0.0, std::max(10.0, packAreaWidthMm), std::max(10.0, packAreaHeightMm));

		const double spacing = 5.0;

		double cursorX = spacing;

		double cursorY = spacing;

		double rowH = 0.0;

		bool overflow = false;

		int packedSlicesSeen = 0;

		int packedSkippedEmpty = 0;

		int packedSkippedInvalidBounds = 0;

		int packedNonFinitePoints = 0;

		int packedNoFinitePoints = 0;



		QVector<int> newIndices;



		auto addPackedSlice = [&](const laserapp::SliceResult &sr, bool allowInfill, const QString &labelText, laserapp::SliceAxis labelAxis) {

			++packedSlicesSeen;

			if (sr.cutClosed.empty() && sr.infillOpen.empty()) {

				++packedSkippedEmpty;

				return;

			}



			bool any = false;

			double minX = 0.0, maxX = 0.0, minY = 0.0, maxY = 0.0;

			auto grow = [&](double x, double y) {

				if (!qIsFinite(x) || !qIsFinite(y)) {

					++packedNonFinitePoints;

					return;

				}

				if (!any) {

					minX = maxX = x;

					minY = maxY = y;

					any = true;

				} else {

					minX = std::min(minX, x);

					maxX = std::max(maxX, x);

					minY = std::min(minY, y);

					maxY = std::max(maxY, y);

				}

			};

			for (const auto &p : sr.cutClosed) {

				for (const auto &pt : p) grow(laserapp::sliceClipperToMm(pt.x), laserapp::sliceClipperToMm(pt.y));

			}

			for (const auto &p : sr.infillOpen) {

				for (const auto &pt : p) grow(laserapp::sliceClipperToMm(pt.x), laserapp::sliceClipperToMm(pt.y));

			}

			if (!any) {

				++packedNoFinitePoints;

				++packedSkippedInvalidBounds;

				return;

			}

			const double bw = std::max(0.0, maxX - minX);

			const double bh = std::max(0.0, maxY - minY);



			if (cursorX > spacing && (cursorX + bw) > wa.width()) {

				cursorX = spacing;

				cursorY += rowH + spacing;

				rowH = 0.0;

			}

			if ((cursorY + bh) > wa.height()) {

				overflow = true;

			}



			const QPointF placeDelta(cursorX - minX, cursorY - minY);

			const int gid = allocGroupId();



			// Closed cut paths

			for (const auto &pp : sr.cutClosed) {

				if (pp.size() < 3) continue;

				QVector<QPointF> pts;

				pts.reserve(int(pp.size()));

				for (const auto &pt : pp) {

					pts.push_back(QPointF(laserapp::sliceClipperToMm(pt.x), laserapp::sliceClipperToMm(pt.y)));

				}

				laserapp::SvgShape s = makePolygonShape(pts);

				s.layerIndex = cutLayerIdx;

				s.style.stroke = cutColor;

				s.groupId = gid;

				s.translate += placeDelta;

				newIndices.push_back(after.shapes.size());

				after.shapes.push_back(std::move(s));

			}



			// Open infill paths (polyline)

			if (allowInfill) {

				for (const auto &pp : sr.infillOpen) {

					if (pp.size() < 2) continue;

					QVector<QPointF> pts;

					pts.reserve(int(pp.size()));

					for (const auto &pt : pp) {

						pts.push_back(QPointF(laserapp::sliceClipperToMm(pt.x), laserapp::sliceClipperToMm(pt.y)));

					}

					laserapp::SvgShape s;

					s.type = laserapp::SvgShapeType::Polyline;

					s.points = std::move(pts);

					s.layerIndex = infillLayerIdx;

					s.style.fillNone = true;

					s.style.fill = Qt::transparent;

					s.style.stroke = infillColor;

					s.style.strokeWidth = 0.2;

					s.groupId = gid;

					s.translate += placeDelta;

					newIndices.push_back(after.shapes.size());

					after.shapes.push_back(std::move(s));

				}

			}



			// Label (engrave): helps assembly.

			if (labelsEnabled && !labelText.trimmed().isEmpty()) {

				const QString txt = labelText.trimmed();

				const int nChars = txt.size();

				const double margin = 0.8;

				const double availW = std::max(0.0, bw - 2.0 * margin);

				const double availH = std::max(0.0, bh - 2.0 * margin);



				auto estWidth = [&](double fontMm) -> double {

					// Heuristic: average glyph advance ~0.6×font size.

					return (nChars > 0) ? (0.60 * fontMm * double(nChars)) : 0.0;

				};



				auto fitFontInRect = [&](double maxFontMm) -> double {

					double fs = std::max(1.0, maxFontMm);

					for (int iter = 0; iter < 24; ++iter) {

						if (fs <= 1.0) break;

						if (estWidth(fs) <= availW + 1e-6 && fs <= availH + 1e-6) break;

						fs *= 0.85;

					}

					return std::max(1.0, fs);

				};



				auto fitFontOnArc = [&](double maxFontMm, double R) -> double {

					// Keep label to ~75% of circumference for readability.

					const double arcAvail = std::max(0.0, 2.0 * M_PI * std::abs(R) * 0.75);

					double fs = std::max(1.0, maxFontMm);

					for (int iter = 0; iter < 24; ++iter) {

						if (fs <= 1.0) break;

						if (estWidth(fs) <= arcAvail + 1e-6 && fs <= std::abs(R) * 0.5 + 1e-6) break;

						fs *= 0.85;

					}

					return std::max(1.0, fs);

				};



				QRectF outerB, innerB;

				const bool ringLike = isRingLike(sr, bw, bh, outerB, innerB);

				const QPointF center(minX + bw * 0.5, minY + bh * 0.5);



				double fontSizeMm = 0.0;

				double arcR = 0.0;

				if (ringLike) {

					const double outerR = 0.5 * std::min(outerB.width(), outerB.height());

					const double innerR = 0.5 * std::min(innerB.width(), innerB.height());

					const double midR = std::max(1.0, (outerR + innerR) * 0.5);

					fontSizeMm = fitFontOnArc(std::min(3.5, 0.22 * std::min(bw, bh)), midR);

					arcR = std::max(1.0, midR - 0.2 * fontSizeMm);

				} else {

					fontSizeMm = fitFontInRect(std::min(4.0, 0.22 * std::min(bw, bh)));

				}



				laserapp::SvgShape t;

				t.type = laserapp::SvgShapeType::Text;

				t.layerIndex = labelLayerIdx;

				t.groupId = gid;

				t.fontSize = fontSizeMm;

				t.text = txt;

				if (ringLike) {

					t.textArcRadius = arcR;

					t.hasTextArcCenter = true;

					t.textArcCenter = center;

					// p1 is only used as a fallback if arc center isn't set.

					t.p1 = QPointF(center.x(), center.y() - arcR);

				} else {

					const double wEst = estWidth(fontSizeMm);

					double x0 = center.x() - wEst * 0.5;

					double y0 = center.y() + fontSizeMm * 0.35;

					x0 = std::clamp(x0, minX + margin, (minX + bw) - margin - wEst);

					y0 = std::clamp(y0, minY + margin + fontSizeMm, (minY + bh) - margin);

					t.p1 = QPointF(x0, y0);

				}

				t.style.stroke = labelColor;

				t.style.strokeWidth = 0.2;

				t.style.fillNone = true;

				t.style.fill = Qt::transparent;

				t.translate += placeDelta;

				newIndices.push_back(after.shapes.size());

				after.shapes.push_back(std::move(t));

			}



			cursorX += bw + spacing;

			rowH = std::max(rowH, bh);

		};



		if (!ribsMode) {

			for (int si = 0; si < sliced.slices.size(); ++si) {

				const auto &sr = sliced.slices[si];

				const QString label = QString("S%1 %2=%3")

									 .arg(si + 1)

									 .arg(axisLetter(ss.axis))

									 .arg(sr.planePosMm, 0, 'f', 1);

				addPackedSlice(sr, ss.infillEnabled, label, ss.axis);

			}

		} else {

			// Ribs mode: compute and subtract interlocking slots.

			const double tMm = std::max(0.1, materialThicknessMm);

			const double kerfMm = std::max(0.0, slotKerfMm);

			const int64_t slotW = mmToI(tMm + kerfMm);

			const int64_t slotHalfW = std::max<int64_t>(1, slotW / 2);



			Axis3 aU, aV, bU, bV;

			planeAxes(ribsAxisA, aU, aV);

			planeAxes(ribsAxisB, bU, bV);

			const Axis3 buildAxis = axis3FromSliceAxis(ss.axis);



			// Build slot rectangles (in the rib's local (u,v) coords) for an A/B rib intersection.

			auto slotRectsForIntersection = [&](

				const Paths64 &rib,

				Axis3 ribU,

				Axis3 ribV,

				Axis3 otherAxisConst,

				int64_t otherPos,

				const Paths64 &otherRib,

				Axis3 otherU,

				Axis3 otherV,

				Axis3 selfAxisConst,

				int64_t selfPos,

				bool slotsFromTop) -> Paths64 {

				if (rib.empty() || otherRib.empty()) return {};



				// Determine which coordinate is constant in this rib's plane.

				const bool constIsU = (ribU == otherAxisConst);

				const bool constIsV = (ribV == otherAxisConst);

				if (!constIsU && !constIsV) return {};



				QVector<QPair<int64_t, int64_t>> ribIntervals;

				if (constIsU) {

					ribIntervals = intervalsForUConst(rib, otherPos);

				} else {

					ribIntervals = intervalsForVConst(rib, otherPos);

				}

				if (ribIntervals.isEmpty()) return {};



				// Intervals along the (otherRib) build axis at this rib's plane position.

				const bool otherConstIsU = (otherU == selfAxisConst);

				const bool otherConstIsV = (otherV == selfAxisConst);

				QVector<QPair<int64_t, int64_t>> otherIntervals;

				if (otherConstIsU) {

					otherIntervals = intervalsForUConst(otherRib, selfPos);

				} else if (otherConstIsV) {

					otherIntervals = intervalsForVConst(otherRib, selfPos);

				} else {

					return {};

				}

				if (otherIntervals.isEmpty()) return {};



				const QVector<QPair<int64_t, int64_t>> ov = overlaps(ribIntervals, otherIntervals);

				if (ov.isEmpty()) return {};



				Paths64 slotRects;

				slotRects.reserve(ov.size());

				for (const auto &rng : ov) {

					const int64_t lo = rng.first;

					const int64_t hi = rng.second;

					const int64_t mid = (lo + hi) / 2;

					const int64_t d0 = slotsFromTop ? mid : lo;

					const int64_t d1 = slotsFromTop ? hi : mid;

					if (d1 <= d0) continue;



					int64_t u0, u1, v0, v1;

					if (constIsU) {

						u0 = otherPos - slotHalfW;

						u1 = otherPos + slotHalfW;

						v0 = d0;

						v1 = d1;

					} else {

						v0 = otherPos - slotHalfW;

						v1 = otherPos + slotHalfW;

						u0 = d0;

						u1 = d1;

					}



					Path64 r;

					r.push_back(Point64(u0, v0));

					r.push_back(Point64(u1, v0));

					r.push_back(Point64(u1, v1));

					r.push_back(Point64(u0, v1));

					slotRects.push_back(std::move(r));

				}

				return slotRects;

			};



			// Prepare rib lists as regions.

			struct RibItem { laserapp::SliceResult sr; Paths64 region; int64_t posI; Axis3 u; Axis3 v; };

			QVector<RibItem> aItems;

			QVector<RibItem> bItems;

			aItems.reserve(ribsA.slices.size());

			bItems.reserve(ribsB.slices.size());

			for (const auto &sr : ribsA.slices) {

				if (sr.cutClosed.empty()) continue;

				RibItem it;

				it.sr = sr;

				it.region = sr.cutClosed;

				it.posI = mmToI(sr.planePosMm);

				planeAxes(ribsAxisA, it.u, it.v);

				aItems.push_back(std::move(it));

			}

			for (const auto &sr : ribsB.slices) {

				if (sr.cutClosed.empty()) continue;

				RibItem it;

				it.sr = sr;

				it.region = sr.cutClosed;

				it.posI = mmToI(sr.planePosMm);

				planeAxes(ribsAxisB, it.u, it.v);

				bItems.push_back(std::move(it));

			}

			if (aItems.isEmpty() || bItems.isEmpty()) {

				QMessageBox::warning(this, "Generate 3D Slices", "Ribs mode produced no ribs (try smaller rib spacing)." );

				return;

			}



			// Slotting: compute from base geometry (order-independent).

			const Axis3 aAxis3 = axis3FromSliceAxis(ribsAxisA);

			const Axis3 bAxis3 = axis3FromSliceAxis(ribsAxisB);

			QVector<Paths64> aSlots;

			QVector<Paths64> bSlots;

			aSlots.resize(aItems.size());

			bSlots.resize(bItems.size());

			for (int ai = 0; ai < aItems.size(); ++ai) {

				for (int bi = 0; bi < bItems.size(); ++bi) {

					const int64_t aPos = aItems[ai].posI;

					const int64_t bPos = bItems[bi].posI;



					// Set A slots from top.

					Paths64 slotsA = slotRectsForIntersection(

						aItems[ai].region,

						aItems[ai].u,

						aItems[ai].v,

						bAxis3,

						bPos,

						bItems[bi].region,

						bItems[bi].u,

						bItems[bi].v,

						aAxis3,

						aPos,

						true);

					if (!slotsA.empty()) aSlots[ai].insert(aSlots[ai].end(), slotsA.begin(), slotsA.end());



					// Set B slots from bottom.

					Paths64 slotsB = slotRectsForIntersection(

						bItems[bi].region,

						bItems[bi].u,

						bItems[bi].v,

						aAxis3,

						aPos,

						aItems[ai].region,

						aItems[ai].u,

						aItems[ai].v,

						bAxis3,

						bPos,

						false);

					if (!slotsB.empty()) bSlots[bi].insert(bSlots[bi].end(), slotsB.begin(), slotsB.end());

				}

			}



			for (int ai = 0; ai < aItems.size(); ++ai) {

				if (!aSlots[ai].empty()) {

					aItems[ai].region = Difference(aItems[ai].region, aSlots[ai], FillRule::EvenOdd);

				}

			}

			for (int bi = 0; bi < bItems.size(); ++bi) {

				if (!bSlots[bi].empty()) {

					bItems[bi].region = Difference(bItems[bi].region, bSlots[bi], FillRule::EvenOdd);

				}

			}



			// Emit ribs: both sets packed.

			for (int ai = 0; ai < aItems.size(); ++ai) {

				const auto &it = aItems[ai];

				laserapp::SliceResult sr = it.sr;

				sr.cutClosed = it.region;

				sr.infillOpen.clear();

				const QString label = QString("A%1 %2=%3")

									 .arg(ai + 1)

									 .arg(axisLetter(ribsAxisA))

									 .arg(sr.planePosMm, 0, 'f', 1);

				addPackedSlice(sr, false, label, ribsAxisA);

			}

			for (int bi = 0; bi < bItems.size(); ++bi) {

				const auto &it = bItems[bi];

				laserapp::SliceResult sr = it.sr;

				sr.cutClosed = it.region;

				sr.infillOpen.clear();

				const QString label = QString("B%1 %2=%3")

									 .arg(bi + 1)

									 .arg(axisLetter(ribsAxisB))

									 .arg(sr.planePosMm, 0, 'f', 1);

				addPackedSlice(sr, false, label, ribsAxisB);

			}

		}



		pendingReselectIndices_ = newIndices;

		if (newIndices.isEmpty()) {

			int slicesTotal = 0;

			int slicesWithContours = 0;

			int pathsTotal = 0;

			int polysValid = 0;

			if (!ribsMode) {

				slicesTotal = sliced.slices.size();

				for (const auto &sr : sliced.slices) {

					if (!sr.cutClosed.empty() || !sr.infillOpen.empty()) {

						++slicesWithContours;

					}

					pathsTotal += int(sr.cutClosed.size());

					for (const auto &p : sr.cutClosed) if (p.size() >= 3) ++polysValid;

				}

			} else {

				slicesTotal = ribsA.slices.size() + ribsB.slices.size();

				for (const auto &sr : ribsA.slices) {

					if (!sr.cutClosed.empty()) ++slicesWithContours;

					pathsTotal += int(sr.cutClosed.size());

					for (const auto &p : sr.cutClosed) if (p.size() >= 3) ++polysValid;

				}

				for (const auto &sr : ribsB.slices) {

					if (!sr.cutClosed.empty()) ++slicesWithContours;

					pathsTotal += int(sr.cutClosed.size());

					for (const auto &p : sr.cutClosed) if (p.size() >= 3) ++polysValid;

				}

			}



			QMessageBox::warning(

				this,

				"Generate 3D Slices",

				QString("No shapes were generated.\n\n"

						"Try a smaller slice thickness, a different axis, or verify the model scale (units).\n\n"

						"Debug: slices=%1 slicesWithContours=%2 paths=%3 validPolys=%4\n"

						"Debug(packing): seen=%5 skippedEmpty=%6 skippedInvalidBounds=%7 nonFinitePts=%8 noFiniteSlices=%9")

					.arg(slicesTotal)

					.arg(slicesWithContours)

					.arg(pathsTotal)

					.arg(polysValid)

					.arg(packedSlicesSeen)

					.arg(packedSkippedEmpty)

					.arg(packedSkippedInvalidBounds)

					.arg(packedNonFinitePoints)

					.arg(packedNoFinitePoints));

			return;

		}

		fitSelectionOnNextStructuredShow_ = true;

		undoStack_.push(new ReplaceDocumentCommand(this, ribsMode ? "Generate 3D Ribs" : "Generate 3D Slices", before, after));

		statusBar()->showMessage(QString("Generated %1 shape(s).").arg(newIndices.size()), 3500);

		if (overflow) {

			statusBar()->showMessage("3D slices exceed the specified work area (some parts may be off-canvas).", 5000);

		}

		});



		return;

	}

void MainWindow::generateLivingHingePattern() {
		if (!ensureStructuredForGenerator(QStringLiteral("Generate Living Hinge"))) {
			return;
		}

		QSettings settings;
		const QString keyBase = QStringLiteral("Generators/LivingHinge/");

		QDialog dlg(this);
		dlg.setWindowTitle(QStringLiteral("Generate Living Hinge Pattern"));
		dlg.setMinimumWidth(440);
		auto *outer = new QVBoxLayout(&dlg);
		auto *note = new QLabel(QStringLiteral(
			"Create a living hinge — a cut pattern that makes rigid materials (wood, acrylic) bendable.\n"
			"Adjust cell size, cut length, and gap to control flexibility."), &dlg);
		note->setWordWrap(true);
		outer->addWidget(note);
		auto *form = new QFormLayout();
		outer->addLayout(form);

		auto *patternCombo = new QComboBox(&dlg);
		patternCombo->addItem("Straight (parallel slits)", 0);
		patternCombo->addItem("Lattice (X pattern)", 1);
		patternCombo->addItem("Wavy (sinusoidal)", 2);
		patternCombo->addItem("Honeycomb (hex cells)", 3);
		patternCombo->addItem("Diamond", 4);
		patternCombo->addItem("Cross (+)", 5);
		patternCombo->setCurrentIndex(settings.value(keyBase + "pattern", 0).toInt());
		form->addRow("Pattern:", patternCombo);

		auto *widthSpin = new QDoubleSpinBox(&dlg);
		widthSpin->setRange(5.0, 1000.0); widthSpin->setDecimals(1);
		widthSpin->setValue(settings.value(keyBase + "width", 100.0).toDouble());
		widthSpin->setSuffix(" mm");
		form->addRow("Width:", widthSpin);

		auto *heightSpin = new QDoubleSpinBox(&dlg);
		heightSpin->setRange(5.0, 1000.0); heightSpin->setDecimals(1);
		heightSpin->setValue(settings.value(keyBase + "height", 30.0).toDouble());
		heightSpin->setSuffix(" mm");
		form->addRow("Height:", heightSpin);

		auto *cellWSpin = new QDoubleSpinBox(&dlg);
		cellWSpin->setRange(0.5, 50.0); cellWSpin->setDecimals(1);
		cellWSpin->setValue(settings.value(keyBase + "cellW", 4.0).toDouble());
		cellWSpin->setSuffix(" mm");
		form->addRow("Cell width:", cellWSpin);

		auto *cellHSpin = new QDoubleSpinBox(&dlg);
		cellHSpin->setRange(0.5, 50.0); cellHSpin->setDecimals(1);
		cellHSpin->setValue(settings.value(keyBase + "cellH", 4.0).toDouble());
		cellHSpin->setSuffix(" mm");
		form->addRow("Cell height:", cellHSpin);

		auto *cutLenSpin = new QDoubleSpinBox(&dlg);
		cutLenSpin->setRange(0.5, 50.0); cutLenSpin->setDecimals(1);
		cutLenSpin->setValue(settings.value(keyBase + "cutLen", 3.0).toDouble());
		cutLenSpin->setSuffix(" mm");
		form->addRow("Cut length:", cutLenSpin);

		auto *cutGapSpin = new QDoubleSpinBox(&dlg);
		cutGapSpin->setRange(0.1, 20.0); cutGapSpin->setDecimals(1);
		cutGapSpin->setValue(settings.value(keyBase + "cutGap", 1.0).toDouble());
		cutGapSpin->setSuffix(" mm");
		form->addRow("Cut gap:", cutGapSpin);

		auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
		outer->addWidget(buttons);
		connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
		connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
		positionGeneratorDialog(&dlg);

		if (dlg.exec() != QDialog::Accepted) return;

		// Save settings
		settings.setValue(keyBase + "pattern", patternCombo->currentIndex());
		settings.setValue(keyBase + "width", widthSpin->value());
		settings.setValue(keyBase + "height", heightSpin->value());
		settings.setValue(keyBase + "cellW", cellWSpin->value());
		settings.setValue(keyBase + "cellH", cellHSpin->value());
		settings.setValue(keyBase + "cutLen", cutLenSpin->value());
		settings.setValue(keyBase + "cutGap", cutGapSpin->value());

		// Build params
		laserapp::LivingHingeParams params;
		params.pattern = static_cast<laserapp::LivingHingePattern>(patternCombo->currentIndex());
		params.width = widthSpin->value();
		params.height = heightSpin->value();
		params.cellWidth = cellWSpin->value();
		params.cellHeight = cellHSpin->value();
		params.cutLength = cutLenSpin->value();
		params.cutGap = cutGapSpin->value();

		QPainterPath hingePath = laserapp::generateLivingHinge(params);
		if (hingePath.isEmpty()) {
			statusBar()->showMessage("Living hinge pattern produced no paths.", 3000);
			return;
		}

		laserapp::SvgDocument before = *structuredDoc_;
		laserapp::SvgDocument after = makeGeneratorBaseDocument();
		const QVector<int> layers = ensureGeneratorLayers(after, 1, QStringLiteral("Hinge"));
		const int layerIdx = layers.first();

		const QRectF wa = workAreaRect();
		const QRectF hb = hingePath.boundingRect();
		const QPointF delta(wa.center().x() - hb.center().x(), wa.center().y() - hb.center().y());

		laserapp::SvgShape s;
		s.type = laserapp::SvgShapeType::Path;
		s.layerIndex = layerIdx;
		s.path = hingePath;
		s.translate = delta;
		s.style.stroke = after.layers[layerIdx].color;
		s.style.fillNone = true;
		QVector<int> newIndices;
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(std::move(s));

		pendingReselectIndices_ = newIndices;
		undoStack_.push(new ReplaceDocumentCommand(this, "Generate Living Hinge", before, after));
		statusBar()->showMessage(QString("Generated %1 living hinge pattern (%2×%3 mm).")
			.arg(patternCombo->currentText())
			.arg(widthSpin->value()).arg(heightSpin->value()), 4000);
	}

void MainWindow::generateBearing() {
		if (!ensureStructuredForGenerator(QStringLiteral("Generate Bearing"))) return;

		QSettings settings;
		const QString kb = QStringLiteral("Generators/Bearing/");

		QDialog dlg(this);
		dlg.setWindowTitle("Generate Bearing");
		dlg.setMinimumWidth(400);
		auto *outer = new QVBoxLayout(&dlg);
		auto *form = new QFormLayout();
		outer->addLayout(form);

		auto *typeCombo = new QComboBox(&dlg);
		typeCombo->addItem("Plain (bushing)");
		typeCombo->addItem("Ball bearing");
		typeCombo->addItem("Needle bearing");
		typeCombo->addItem("Thrust bearing");
		typeCombo->setCurrentIndex(settings.value(kb + "type", 1).toInt());
		form->addRow("Type:", typeCombo);

		auto *boreSpin = new QDoubleSpinBox(&dlg);
		boreSpin->setRange(0.5, 200); boreSpin->setDecimals(2);
		boreSpin->setValue(settings.value(kb + "bore", 8.0).toDouble());
		boreSpin->setSuffix(" mm");
		form->addRow("Bore (ID):", boreSpin);

		auto *outerSpin = new QDoubleSpinBox(&dlg);
		outerSpin->setRange(1.0, 500); outerSpin->setDecimals(2);
		outerSpin->setValue(settings.value(kb + "outer", 22.0).toDouble());
		outerSpin->setSuffix(" mm");
		form->addRow("Outer (OD):", outerSpin);

		auto *ballsSpin = new QSpinBox(&dlg);
		ballsSpin->setRange(3, 30);
		ballsSpin->setValue(settings.value(kb + "balls", 8).toInt());
		form->addRow("Ball count:", ballsSpin);

		auto *centerCheck = new QCheckBox("Add center mark", &dlg);
		centerCheck->setChecked(true);
		form->addRow(QString(), centerCheck);

		auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
		outer->addWidget(buttons);
		connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
		connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
		positionGeneratorDialog(&dlg);
		if (dlg.exec() != QDialog::Accepted) return;

		settings.setValue(kb + "type", typeCombo->currentIndex());
		settings.setValue(kb + "bore", boreSpin->value());
		settings.setValue(kb + "outer", outerSpin->value());
		settings.setValue(kb + "balls", ballsSpin->value());

		geargen::BearingParams bp;
		bp.type = static_cast<geargen::BearingType>(typeCombo->currentIndex());
		bp.boreDiameter = boreSpin->value();
		bp.outerDiameter = outerSpin->value();
		bp.numBalls = ballsSpin->value();
		bp.addCenterMark = centerCheck->isChecked();

		auto result = geargen::generateBearing(bp);

		laserapp::SvgDocument before = *structuredDoc_;
		laserapp::SvgDocument after = makeGeneratorBaseDocument();
		auto layers = ensureGeneratorLayers(after, 2, QStringLiteral("Bearing"));
		const QRectF wa = workAreaRect();
		QPointF delta(wa.center());
		QVector<int> newIndices;

		// Cut layer
		{
			laserapp::SvgShape s;
			s.type = laserapp::SvgShapeType::Path;
			s.layerIndex = layers[0];
			s.path = result.cutPath;
			s.translate = delta;
			s.style.stroke = after.layers[layers[0]].color;
			s.style.fillNone = true;
			newIndices.push_back(after.shapes.size());
			after.shapes.push_back(std::move(s));
		}
		// Engrave layer
		if (!result.engravePath.isEmpty()) {
			laserapp::SvgShape s;
			s.type = laserapp::SvgShapeType::Path;
			s.layerIndex = layers[1];
			s.path = result.engravePath;
			s.translate = delta;
			s.style.stroke = after.layers[layers[1]].color;
			s.style.fillNone = true;
			newIndices.push_back(after.shapes.size());
			after.shapes.push_back(std::move(s));
		}

		pendingReselectIndices_ = newIndices;
		undoStack_.push(new ReplaceDocumentCommand(this, "Generate Bearing", before, after));
		statusBar()->showMessage(QString("Generated %1 bearing (ID %2, OD %3 mm).")
			.arg(typeCombo->currentText()).arg(boreSpin->value()).arg(outerSpin->value()), 4000);
	}

void MainWindow::generateShaftCrossSection() {
		if (!ensureStructuredForGenerator(QStringLiteral("Generate Shaft"))) return;

		QSettings settings;
		const QString kb = QStringLiteral("Generators/Shaft/");

		QDialog dlg(this);
		dlg.setWindowTitle("Generate Shaft");
		dlg.setMinimumWidth(400);
		auto *outer = new QVBoxLayout(&dlg);
		auto *form = new QFormLayout();
		outer->addLayout(form);

		auto *diamSpin = new QDoubleSpinBox(&dlg);
		diamSpin->setRange(0.5, 200); diamSpin->setDecimals(2);
		diamSpin->setValue(settings.value(kb + "diam", 8.0).toDouble());
		diamSpin->setSuffix(" mm");
		form->addRow("Diameter:", diamSpin);

		auto *featureCombo = new QComboBox(&dlg);
		featureCombo->addItem("None");
		featureCombo->addItem("Keyway");
		featureCombo->addItem("D-Flat");
		featureCombo->addItem("Hex");
		featureCombo->addItem("Spline");
		featureCombo->setCurrentIndex(settings.value(kb + "feature", 0).toInt());
		form->addRow("Feature:", featureCombo);

		auto *keywayWBox = new QDoubleSpinBox(&dlg);
		keywayWBox->setRange(0.1, 50); keywayWBox->setDecimals(2);
		keywayWBox->setValue(settings.value(kb + "keyW", 3.0).toDouble());
		keywayWBox->setSuffix(" mm");
		form->addRow("Keyway width:", keywayWBox);

		auto *keywayDBox = new QDoubleSpinBox(&dlg);
		keywayDBox->setRange(0.1, 50); keywayDBox->setDecimals(2);
		keywayDBox->setValue(settings.value(kb + "keyD", 1.5).toDouble());
		keywayDBox->setSuffix(" mm");
		form->addRow("Keyway depth:", keywayDBox);

		auto *splineCountSpin = new QSpinBox(&dlg);
		splineCountSpin->setRange(4, 24);
		splineCountSpin->setValue(settings.value(kb + "splines", 6).toInt());
		form->addRow("Spline count:", splineCountSpin);

		auto *viewCombo = new QComboBox(&dlg);
		viewCombo->addItem("Cross-section (top)");
		viewCombo->addItem("Side view");
		viewCombo->setCurrentIndex(0);
		form->addRow("View:", viewCombo);

		auto *lengthSpin = new QDoubleSpinBox(&dlg);
		lengthSpin->setRange(1, 500); lengthSpin->setDecimals(1);
		lengthSpin->setValue(settings.value(kb + "length", 50.0).toDouble());
		lengthSpin->setSuffix(" mm");
		form->addRow("Length (side view):", lengthSpin);

		auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
		outer->addWidget(buttons);
		connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
		connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
		positionGeneratorDialog(&dlg);
		if (dlg.exec() != QDialog::Accepted) return;

		settings.setValue(kb + "diam", diamSpin->value());
		settings.setValue(kb + "feature", featureCombo->currentIndex());
		settings.setValue(kb + "keyW", keywayWBox->value());
		settings.setValue(kb + "keyD", keywayDBox->value());
		settings.setValue(kb + "splines", splineCountSpin->value());
		settings.setValue(kb + "length", lengthSpin->value());

		geargen::ShaftParams sp;
		sp.diameter = diamSpin->value();
		sp.feature = static_cast<geargen::ShaftFeature>(featureCombo->currentIndex());
		sp.keywayWidth = keywayWBox->value();
		sp.keywayDepth = keywayDBox->value();
		sp.splineCount = splineCountSpin->value();
		sp.topView = (viewCombo->currentIndex() == 0);
		sp.length = lengthSpin->value();

		auto result = geargen::generateShaft(sp);

		laserapp::SvgDocument before = *structuredDoc_;
		laserapp::SvgDocument after = makeGeneratorBaseDocument();
		auto layers = ensureGeneratorLayers(after, 2, QStringLiteral("Shaft"));
		const QRectF wa = workAreaRect();
		QPointF delta(wa.center());
		QVector<int> newIndices;

		{
			laserapp::SvgShape s;
			s.type = laserapp::SvgShapeType::Path;
			s.layerIndex = layers[0];
			s.path = result.cutPath;
			s.translate = delta;
			s.style.stroke = after.layers[layers[0]].color;
			s.style.fillNone = true;
			newIndices.push_back(after.shapes.size());
			after.shapes.push_back(std::move(s));
		}
		if (!result.engravePath.isEmpty()) {
			laserapp::SvgShape s;
			s.type = laserapp::SvgShapeType::Path;
			s.layerIndex = layers[1];
			s.path = result.engravePath;
			s.translate = delta;
			s.style.stroke = after.layers[layers[1]].color;
			s.style.fillNone = true;
			newIndices.push_back(after.shapes.size());
			after.shapes.push_back(std::move(s));
		}

		pendingReselectIndices_ = newIndices;
		undoStack_.push(new ReplaceDocumentCommand(this, "Generate Shaft", before, after));
		statusBar()->showMessage(QString("Generated shaft (ø%1 mm, %2).")
			.arg(diamSpin->value()).arg(featureCombo->currentText()), 4000);
	}

void MainWindow::generateMountingPlate() {
		if (!ensureStructuredForGenerator(QStringLiteral("Generate Mounting Plate"))) return;

		QSettings settings;
		const QString kb = QStringLiteral("Generators/MountingPlate/");

		QDialog dlg(this);
		dlg.setWindowTitle("Generate Mounting Plate");
		dlg.setMinimumWidth(420);
		auto *outer = new QVBoxLayout(&dlg);
		auto *form = new QFormLayout();
		outer->addLayout(form);

		auto *shapeCombo = new QComboBox(&dlg);
		shapeCombo->addItem("Square");
		shapeCombo->addItem("Round");
		shapeCombo->addItem("L-Bracket");
		shapeCombo->addItem("T-Bracket");
		shapeCombo->setCurrentIndex(settings.value(kb + "shape", 0).toInt());
		form->addRow("Shape:", shapeCombo);

		auto *widthSpin = new QDoubleSpinBox(&dlg);
		widthSpin->setRange(5, 500); widthSpin->setDecimals(1);
		widthSpin->setValue(settings.value(kb + "width", 40.0).toDouble());
		widthSpin->setSuffix(" mm");
		form->addRow("Width:", widthSpin);

		auto *heightSpin = new QDoubleSpinBox(&dlg);
		heightSpin->setRange(5, 500); heightSpin->setDecimals(1);
		heightSpin->setValue(settings.value(kb + "height", 40.0).toDouble());
		heightSpin->setSuffix(" mm");
		form->addRow("Height:", heightSpin);

		auto *boreSpin = new QDoubleSpinBox(&dlg);
		boreSpin->setRange(0, 200); boreSpin->setDecimals(2);
		boreSpin->setValue(settings.value(kb + "bore", 22.0).toDouble());
		boreSpin->setSuffix(" mm");
		form->addRow("Center bore:", boreSpin);

		auto *boltDSpin = new QDoubleSpinBox(&dlg);
		boltDSpin->setRange(0.5, 30); boltDSpin->setDecimals(2);
		boltDSpin->setValue(settings.value(kb + "boltD", 4.0).toDouble());
		boltDSpin->setSuffix(" mm");
		form->addRow("Bolt hole diameter:", boltDSpin);

		auto *boltCountSpin = new QSpinBox(&dlg);
		boltCountSpin->setRange(1, 12);
		boltCountSpin->setValue(settings.value(kb + "boltCount", 4).toInt());
		form->addRow("Bolt holes:", boltCountSpin);

		auto *pcdSpin = new QDoubleSpinBox(&dlg);
		pcdSpin->setRange(5, 400); pcdSpin->setDecimals(1);
		pcdSpin->setValue(settings.value(kb + "pcd", 30.0).toDouble());
		pcdSpin->setSuffix(" mm");
		form->addRow("Bolt circle (PCD):", pcdSpin);

		auto *cornerSpin = new QDoubleSpinBox(&dlg);
		cornerSpin->setRange(0, 50); cornerSpin->setDecimals(1);
		cornerSpin->setValue(settings.value(kb + "corner", 3.0).toDouble());
		cornerSpin->setSuffix(" mm");
		form->addRow("Corner radius:", cornerSpin);

		auto *slotCheck = new QCheckBox("Use slotted holes", &dlg);
		slotCheck->setChecked(settings.value(kb + "slots", false).toBool());
		form->addRow(QString(), slotCheck);

		auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
		outer->addWidget(buttons);
		connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
		connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
		positionGeneratorDialog(&dlg);
		if (dlg.exec() != QDialog::Accepted) return;

		settings.setValue(kb + "shape", shapeCombo->currentIndex());
		settings.setValue(kb + "width", widthSpin->value());
		settings.setValue(kb + "height", heightSpin->value());
		settings.setValue(kb + "bore",  boreSpin->value());
		settings.setValue(kb + "boltD", boltDSpin->value());
		settings.setValue(kb + "boltCount", boltCountSpin->value());
		settings.setValue(kb + "pcd",   pcdSpin->value());
		settings.setValue(kb + "corner", cornerSpin->value());
		settings.setValue(kb + "slots", slotCheck->isChecked());

		geargen::MountingParams mp;
		mp.shape = static_cast<geargen::MountingShape>(shapeCombo->currentIndex());
		mp.width = widthSpin->value();
		mp.height = heightSpin->value();
		mp.centerBore = boreSpin->value();
		mp.boltHoleDiameter = boltDSpin->value();
		mp.boltHoleCount = boltCountSpin->value();
		mp.boltCircleDiameter = pcdSpin->value();
		mp.cornerRadius = cornerSpin->value();
		mp.addSlottedHoles = slotCheck->isChecked();

		auto result = geargen::generateMountingPlate(mp);

		laserapp::SvgDocument before = *structuredDoc_;
		laserapp::SvgDocument after = makeGeneratorBaseDocument();
		auto layers = ensureGeneratorLayers(after, 2, QStringLiteral("Mount"));
		const QRectF wa = workAreaRect();
		QPointF delta(wa.center());
		QVector<int> newIndices;

		{
			laserapp::SvgShape s;
			s.type = laserapp::SvgShapeType::Path;
			s.layerIndex = layers[0];
			s.path = result.cutPath;
			s.translate = delta;
			s.style.stroke = after.layers[layers[0]].color;
			s.style.fillNone = true;
			newIndices.push_back(after.shapes.size());
			after.shapes.push_back(std::move(s));
		}
		if (!result.engravePath.isEmpty()) {
			laserapp::SvgShape s;
			s.type = laserapp::SvgShapeType::Path;
			s.layerIndex = layers[1];
			s.path = result.engravePath;
			s.translate = delta;
			s.style.stroke = after.layers[layers[1]].color;
			s.style.fillNone = true;
			newIndices.push_back(after.shapes.size());
			after.shapes.push_back(std::move(s));
		}

		pendingReselectIndices_ = newIndices;
		undoStack_.push(new ReplaceDocumentCommand(this, "Generate Mounting Plate", before, after));
		statusBar()->showMessage(QString("Generated %1 mounting plate (%2×%3 mm).")
			.arg(shapeCombo->currentText()).arg(widthSpin->value()).arg(heightSpin->value()), 4000);
	}

void MainWindow::showGearAnimator() {

		auto *animator = new GearAnimatorDialog(this);

		connect(animator, &GearAnimatorDialog::requestApplyToCanvas, this,

				[this](GearAnimatorDialog::GeneratorTarget target, const QVariantMap &payload) {

					applyGearAnimatorToCanvas(target, payload);

				});

		connect(animator, &GearAnimatorDialog::requestOpenGearTrainSolver, this, [this]() {

			generateGearTrainSolver();

		});

		animator->setAttribute(Qt::WA_DeleteOnClose);

		animator->show();

	}

void MainWindow::generatePlanetaryGears() {

		if (!ensureStructuredForGenerator(QStringLiteral("Generate Planetary Gears"))) {

			return;

		}



		QDialog dlg(this);

		dlg.setWindowTitle(QStringLiteral("Generate Planetary Gear Set"));

		QVBoxLayout *outer = nullptr;

		auto *form = createScrollableGeneratorForm(dlg, &outer);



		const double unitToMm = mmPerDocumentUnit();

		const bool useInches = (documentUnits_ == DocumentUnits::Inches);



		auto *sunTeethSpin = new QSpinBox(&dlg);

		sunTeethSpin->setRange(6, 200);

		sunTeethSpin->setValue(18);

		form->addRow(QStringLiteral("Sun teeth:"), sunTeethSpin);



		auto *planetTeethSpin = new QSpinBox(&dlg);

		planetTeethSpin->setRange(6, 200);

		planetTeethSpin->setValue(18);

		form->addRow(QStringLiteral("Planet teeth:"), planetTeethSpin);



		auto *planetCountSpin = new QSpinBox(&dlg);

		planetCountSpin->setRange(2, 10);

		planetCountSpin->setValue(3);

		form->addRow(QStringLiteral("Planet count:"), planetCountSpin);



		auto *moduleOrDpSpin = new QDoubleSpinBox(&dlg);

		moduleOrDpSpin->setDecimals(4);

		if (useInches) {

			moduleOrDpSpin->setRange(0.5, 200.0);

			moduleOrDpSpin->setValue(16.0);

			form->addRow(QStringLiteral("Diametral pitch (DP):"), moduleOrDpSpin);

		} else {

			moduleOrDpSpin->setRange(0.05, 50.0);

			moduleOrDpSpin->setValue(2.0);

			moduleOrDpSpin->setSuffix(" mm");

			form->addRow(QStringLiteral("Module:"), moduleOrDpSpin);

		}



		auto *pressureSpin = new QDoubleSpinBox(&dlg);

		pressureSpin->setRange(5.0, 35.0);

		pressureSpin->setDecimals(1);

		pressureSpin->setValue(20.0);

		pressureSpin->setSuffix(QStringLiteral("°"));

		form->addRow(QStringLiteral("Pressure angle:"), pressureSpin);



		auto *sunBoreSpin = new QDoubleSpinBox(&dlg);

		sunBoreSpin->setRange(0.0, useInches ? 20.0 : 500.0);

		sunBoreSpin->setDecimals(3);

		sunBoreSpin->setValue(useInches ? 0.25 : 5.0);

		sunBoreSpin->setSuffix(useInches ? " in" : " mm");

		form->addRow(QStringLiteral("Sun bore diameter:"), sunBoreSpin);



		auto *planetBoreSpin = new QDoubleSpinBox(&dlg);

		planetBoreSpin->setRange(0.0, useInches ? 20.0 : 500.0);

		planetBoreSpin->setDecimals(3);

		planetBoreSpin->setValue(useInches ? 0.20 : 4.0);

		planetBoreSpin->setSuffix(useInches ? " in" : " mm");

		form->addRow(QStringLiteral("Planet bore diameter:"), planetBoreSpin);



		auto *rimSpin = new QDoubleSpinBox(&dlg);

		rimSpin->setRange(0.1, useInches ? 10.0 : 200.0);

		rimSpin->setDecimals(3);

		rimSpin->setValue(useInches ? 0.25 : 6.0);

		rimSpin->setSuffix(useInches ? " in" : " mm");

		form->addRow(QStringLiteral("Ring rim thickness:"), rimSpin);



		auto *backlashSpin = new QDoubleSpinBox(&dlg);

		backlashSpin->setRange(0.0, useInches ? 0.100 : 5.0);

		backlashSpin->setDecimals(3);

		backlashSpin->setValue(0.0);

		backlashSpin->setSuffix(useInches ? " in" : " mm");

		form->addRow(QStringLiteral("Backlash:"), backlashSpin);



		auto *clearanceSpin = new QDoubleSpinBox(&dlg);

		clearanceSpin->setRange(0.0, useInches ? 0.200 : 10.0);

		clearanceSpin->setDecimals(3);

		clearanceSpin->setValue(0.0);

		clearanceSpin->setSuffix(useInches ? " in" : " mm");

		form->addRow(QStringLiteral("Root clearance:"), clearanceSpin);



		auto *kerfSpin = new QDoubleSpinBox(&dlg);

		kerfSpin->setRange(0.0, useInches ? 0.100 : 5.0);

		kerfSpin->setDecimals(3);

		kerfSpin->setValue(useInches ? 0.004 : 0.10);

		kerfSpin->setSuffix(useInches ? " in" : " mm");

		kerfSpin->setToolTip(QStringLiteral("Measured cut kerf. 0 disables kerf compensation."));

		form->addRow(QStringLiteral("Kerf:"), kerfSpin);



		auto *infoLabel = new QLabel(&dlg);

		infoLabel->setText(QString());

		form->addRow(QStringLiteral("Computed:"), infoLabel);



		auto *layersSpin = new QSpinBox(&dlg);

		layersSpin->setRange(1, 64);

		layersSpin->setValue(1);

		form->addRow(QStringLiteral("Layers:"), layersSpin);



		auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);

		outer->addWidget(buttons);

		connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);

		connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);



		auto computeModuleMm = [&]() -> double {

			if (useInches) {

				const double dp = std::max(0.001, moduleOrDpSpin->value());

				return 25.4 / dp;

			}

			return moduleOrDpSpin->value();

		};



		auto updatePreview = [&]() {

			if (!preview_) return;

			const int zSun = sunTeethSpin->value();

			const int zPlanet = planetTeethSpin->value();

			const int planetCount = planetCountSpin->value();

			const double m = computeModuleMm();

			const double pa = pressureSpin->value();

			const double kerfMm = kerfSpin->value() * unitToMm;

			const double sunBoreMm = std::max(0.0, (sunBoreSpin->value() * unitToMm) - kerfMm);

			const double planetBoreMm = std::max(0.0, (planetBoreSpin->value() * unitToMm) - kerfMm);

			const double backlashMm = (backlashSpin->value() * unitToMm) - kerfMm;

			const double clearanceMm = clearanceSpin->value() * unitToMm;

			const double rimMm = rimSpin->value() * unitToMm;

			const int zRing = zSun + 2 * zPlanet;

			const double rpSun = 0.5 * m * double(zSun);

			const double rpPlanet = 0.5 * m * double(zPlanet);

			const double planetOrbit = rpSun + rpPlanet;

			const double rpRing = 0.5 * m * double(zRing);

			const double planetOuter = rpPlanet + m;

			const double spacing = 2.0 * planetOrbit * std::sin(M_PI / double(planetCount));

			const bool overlap = spacing < (2.0 * planetOuter + 0.5 * m);

			const bool phaseOk = ((zRing - zSun) % planetCount) == 0;

			infoLabel->setText(QString("Ring teeth %1  Orbit %2%3%4%5")

							 .arg(zRing)

							 .arg(QString::number(planetOrbit / unitToMm, 'f', useInches ? 4 : 2))

							 .arg(useInches ? " in" : " mm")

							 .arg(overlap ? "   (planet overlap)" : "")

							 .arg(phaseOk ? "" : "   (phase mismatch)"));



			QVector<laserapp::SvgShape> sun = makeGearShapes(zSun, m, pa, sunBoreMm, backlashMm, clearanceMm);

			QVector<laserapp::SvgShape> planet = makeGearShapes(zPlanet, m, pa, planetBoreMm, backlashMm, clearanceMm);

			QVector<laserapp::SvgShape> ring = makeInternalGearRingShapes(zRing, m, pa, backlashMm, clearanceMm, rimMm);

			if (sun.isEmpty() || planet.isEmpty() || ring.isEmpty()) {

				preview_->clearExternalPreview(&dlg, "planetary");

				infoLabel->setText(infoLabel->text() + QStringLiteral("   (invalid)"));

				return;

			}



			// Align phases: set space center at 0° for sun and ring

			rotateShapes(sun, -halfPitchDeg(zSun));

			rotateShapes(ring, -halfPitchDeg(zRing));

			if (!sun.isEmpty()) sun = QVector<laserapp::SvgShape>{ combineContoursIntoSinglePath(sun) };

			if (!planet.isEmpty()) planet = QVector<laserapp::SvgShape>{ combineContoursIntoSinglePath(planet) };



			QPainterPath pp;

			QRectF bounds;

			auto addShapes = [&](const QVector<laserapp::SvgShape> &shapes, const QPointF &t) {

				const QTransform tr = QTransform::fromTranslate(t.x(), t.y());

				for (const auto &s : shapes) {

					if (s.type == laserapp::SvgShapeType::Path) {

						QPainterPath p = tr.map(s.path);

						bounds = bounds.isNull() ? p.boundingRect() : bounds.united(p.boundingRect());

						pp.addPath(p);

					} else if (s.type == laserapp::SvgShapeType::Circle) {

						const double r = s.rect.width();

						QPainterPath c;

						c.addEllipse(t + s.p1, r, r);

						bounds = bounds.isNull() ? c.boundingRect() : bounds.united(c.boundingRect());

						pp.addPath(c);

					}

				}

			};



			addShapes(ring, QPointF(0.0, 0.0));

			addShapes(sun, QPointF(0.0, 0.0));

			for (int i = 0; i < planetCount; ++i) {

				const double a = (2.0 * M_PI) * (double(i) / double(planetCount));

				const QPointF c(planetOrbit * std::cos(a), planetOrbit * std::sin(a));

				QVector<laserapp::SvgShape> planetCopy = planet;

				const double aDeg = a * (180.0 / M_PI);

				// Planet orientation: tooth center faces sun (and ring space) along line of centers

				const double planetRot = aDeg + 180.0;

				rotateShapes(planetCopy, planetRot);

				addShapes(planetCopy, c);

			}



			const QRectF wa = workAreaRect();

			const QPointF delta(wa.center().x() - bounds.center().x(), wa.center().y() - bounds.center().y());

			preview_->setExternalPreview(&dlg, QStringLiteral("planetary"), QVector<QPainterPath>{ QTransform::fromTranslate(delta.x(), delta.y()).map(pp) }, QVector<QColor>{ QColor(255, 220, 0, 220) }, true);

		};



		updatePreview();

		connect(sunTeethSpin, qOverload<int>(&QSpinBox::valueChanged), &dlg, [=](int) { updatePreview(); });

		connect(planetTeethSpin, qOverload<int>(&QSpinBox::valueChanged), &dlg, [=](int) { updatePreview(); });

		connect(planetCountSpin, qOverload<int>(&QSpinBox::valueChanged), &dlg, [=](int) { updatePreview(); });

		connect(moduleOrDpSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), &dlg, [=](double) { updatePreview(); });

		connect(pressureSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), &dlg, [=](double) { updatePreview(); });

		connect(sunBoreSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), &dlg, [=](double) { updatePreview(); });

		connect(planetBoreSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), &dlg, [=](double) { updatePreview(); });

		connect(rimSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), &dlg, [=](double) { updatePreview(); });

		connect(backlashSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), &dlg, [=](double) { updatePreview(); });

		connect(clearanceSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), &dlg, [=](double) { updatePreview(); });

		connect(kerfSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), &dlg, [=](double) { updatePreview(); });



		if (dlg.exec() != QDialog::Accepted) {

			if (preview_) preview_->clearExternalPreview(&dlg, "planetary");

			return;

		}

		if (preview_) preview_->clearExternalPreview(&dlg, "planetary");



		const int zSun = sunTeethSpin->value();

		const int zPlanet = planetTeethSpin->value();

		const int planetCount = planetCountSpin->value();

		const double m = computeModuleMm();

		const double pa = pressureSpin->value();

		const double kerfMm = kerfSpin->value() * unitToMm;

		const double sunBoreMm = std::max(0.0, (sunBoreSpin->value() * unitToMm) - kerfMm);

		const double planetBoreMm = std::max(0.0, (planetBoreSpin->value() * unitToMm) - kerfMm);

		const double backlashMm = (backlashSpin->value() * unitToMm) - kerfMm;

		const double clearanceMm = clearanceSpin->value() * unitToMm;

		const double rimMm = rimSpin->value() * unitToMm;

		const int zRing = zSun + 2 * zPlanet;

		const double rpSun = 0.5 * m * double(zSun);

		const double rpPlanet = 0.5 * m * double(zPlanet);

		const double planetOrbit = rpSun + rpPlanet;



		laserapp::SvgDocument before = *structuredDoc_;

		laserapp::SvgDocument after = makeGeneratorBaseDocument();

		const QVector<int> layers = ensureGeneratorLayers(after, layersSpin->value(), QStringLiteral("Planetary Gears"));

		const QRectF wa = workAreaRect();

		const QPointF center(wa.center().x(), wa.center().y());



		QVector<laserapp::SvgShape> sun = makeGearShapes(zSun, m, pa, sunBoreMm, backlashMm, clearanceMm);

		QVector<laserapp::SvgShape> planet = makeGearShapes(zPlanet, m, pa, planetBoreMm, backlashMm, clearanceMm);

		QVector<laserapp::SvgShape> ring = makeInternalGearRingShapes(zRing, m, pa, backlashMm, clearanceMm, rimMm);

		if (sun.isEmpty() || planet.isEmpty() || ring.isEmpty()) {

			QMessageBox::warning(this, "Generate Planetary Gears", "Invalid parameters (check teeth/module/backlash)." );

			return;

		}

		// Align phases: set space center at 0° for sun and ring

		rotateShapes(sun, -halfPitchDeg(zSun));

		rotateShapes(ring, -halfPitchDeg(zRing));



		if (!sun.isEmpty()) sun = QVector<laserapp::SvgShape>{ combineContoursIntoSinglePath(sun) };

		if (!planet.isEmpty()) planet = QVector<laserapp::SvgShape>{ combineContoursIntoSinglePath(planet) };



		QVector<int> newIndices;

		for (int layerIdx : layers) {

			const QColor c = after.layers[layerIdx].color;

			// Ring

			for (auto s : ring) {

				s.layerIndex = layerIdx;

				s.style.stroke = c;

				s.translate += center;

				newIndices.push_back(after.shapes.size());

				after.shapes.push_back(std::move(s));

			}

			// Sun

			for (auto s : sun) {

				s.layerIndex = layerIdx;

				s.style.stroke = c;

				s.translate += center;

				newIndices.push_back(after.shapes.size());

				after.shapes.push_back(std::move(s));

			}

			// Planets

			for (int i = 0; i < planetCount; ++i) {

				const double a = (2.0 * M_PI) * (double(i) / double(planetCount));

				const QPointF pc(center.x() + planetOrbit * std::cos(a), center.y() + planetOrbit * std::sin(a));

				QVector<laserapp::SvgShape> planetCopy = planet;

				const double aDeg = a * (180.0 / M_PI);

				// Planet orientation: tooth center faces sun (and ring space) along line of centers

				const double planetRot = aDeg + 180.0;

				rotateShapes(planetCopy, planetRot);

				for (auto s : planetCopy) {

					s.layerIndex = layerIdx;

					s.style.stroke = c;

					s.translate += pc;

					newIndices.push_back(after.shapes.size());

					after.shapes.push_back(std::move(s));

				}

			}

		}



		pendingReselectIndices_ = newIndices;

		undoStack_.push(new ReplaceDocumentCommand(this, "Generate Planetary Gears", before, after));

	}

void MainWindow::generateGearTrainSolver() {

		if (!ensureStructuredForGenerator(QStringLiteral("Generate Gear Train Solver"))) {

			return;

		}



		QDialog dlg(this);

		dlg.setWindowTitle(QStringLiteral("Generate Gear Train Solver"));

		QVBoxLayout *outer = nullptr;

		auto *form = createScrollableGeneratorForm(dlg, &outer);



		const double unitToMm = mmPerDocumentUnit();

		const bool useInches = (documentUnits_ == DocumentUnits::Inches);



		auto *ratioSpin = new QDoubleSpinBox(&dlg);

		ratioSpin->setDecimals(6);

		ratioSpin->setRange(0.05, 100.0);

		ratioSpin->setValue(5.0);

		form->addRow(QStringLiteral("Target ratio:"), ratioSpin);



		auto *minTeethSpin = new QSpinBox(&dlg);

		minTeethSpin->setRange(6, 200);

		minTeethSpin->setValue(12);

		form->addRow(QStringLiteral("Min teeth:"), minTeethSpin);



		auto *maxTeethSpin = new QSpinBox(&dlg);

		maxTeethSpin->setRange(6, 400);

		maxTeethSpin->setValue(80);

		form->addRow(QStringLiteral("Max teeth:"), maxTeethSpin);



		auto *stagesCombo = new QComboBox(&dlg);

		stagesCombo->addItem(QStringLiteral("1 stage"), 1);

		stagesCombo->addItem(QStringLiteral("2 stages"), 2);

		form->addRow(QStringLiteral("Stages:"), stagesCombo);



		auto *moduleOrDpSpin = new QDoubleSpinBox(&dlg);

		moduleOrDpSpin->setDecimals(4);

		if (useInches) {

			moduleOrDpSpin->setRange(0.5, 200.0);

			moduleOrDpSpin->setValue(16.0);

			form->addRow(QStringLiteral("Diametral pitch (DP):"), moduleOrDpSpin);

		} else {

			moduleOrDpSpin->setRange(0.05, 50.0);

			moduleOrDpSpin->setValue(2.0);

			moduleOrDpSpin->setSuffix(" mm");

			form->addRow(QStringLiteral("Module:"), moduleOrDpSpin);

		}



		auto *pressureSpin = new QDoubleSpinBox(&dlg);

		pressureSpin->setRange(5.0, 35.0);

		pressureSpin->setDecimals(1);

		pressureSpin->setValue(20.0);

		pressureSpin->setSuffix(QStringLiteral("°"));

		form->addRow(QStringLiteral("Pressure angle:"), pressureSpin);



		auto *backlashSpin = new QDoubleSpinBox(&dlg);

		backlashSpin->setRange(0.0, useInches ? 0.100 : 5.0);

		backlashSpin->setDecimals(3);

		backlashSpin->setValue(0.0);

		backlashSpin->setSuffix(useInches ? " in" : " mm");

		form->addRow(QStringLiteral("Backlash:"), backlashSpin);



		auto *clearanceSpin = new QDoubleSpinBox(&dlg);

		clearanceSpin->setRange(0.0, useInches ? 0.200 : 10.0);

		clearanceSpin->setDecimals(3);

		clearanceSpin->setValue(0.0);

		clearanceSpin->setSuffix(useInches ? " in" : " mm");

		form->addRow(QStringLiteral("Root clearance:"), clearanceSpin);



		auto *kerfSpin = new QDoubleSpinBox(&dlg);

		kerfSpin->setRange(0.0, useInches ? 0.100 : 5.0);

		kerfSpin->setDecimals(3);

		kerfSpin->setValue(useInches ? 0.004 : 0.10);

		kerfSpin->setSuffix(useInches ? " in" : " mm");

		kerfSpin->setToolTip(QStringLiteral("Measured cut kerf. 0 disables kerf compensation."));

		form->addRow(QStringLiteral("Kerf:"), kerfSpin);



		auto *solutionsTable = new QTableWidget(&dlg);

		solutionsTable->setColumnCount(4);

		solutionsTable->setHorizontalHeaderLabels({"Stage 1", "Stage 2", "Ratio", "Error"});

		solutionsTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);

		solutionsTable->setSelectionBehavior(QAbstractItemView::SelectRows);

		solutionsTable->setSelectionMode(QAbstractItemView::SingleSelection);

		solutionsTable->setEditTriggers(QAbstractItemView::NoEditTriggers);

		form->addRow(QStringLiteral("Solutions:"), solutionsTable);



		auto *infoLabel = new QLabel(&dlg);

		infoLabel->setText(QString());

		form->addRow(QStringLiteral("Selected:"), infoLabel);



		auto *layersSpin = new QSpinBox(&dlg);

		layersSpin->setRange(1, 64);

		layersSpin->setValue(1);

		form->addRow(QStringLiteral("Layers:"), layersSpin);



		auto *splitStageLayersCheck = new QCheckBox(QStringLiteral("Split stages across layers (compound axle)"), &dlg);

		splitStageLayersCheck->setChecked(true);

		splitStageLayersCheck->setToolTip(QStringLiteral("Stage 1 (G1/G2) uses layer 1 and stage 2 (G3/G4) uses layer 2 when available."));

		form->addRow(splitStageLayersCheck);



		auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);

		outer->addWidget(buttons);

		connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);

		connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);



		auto computeModuleMm = [&]() -> double {

			if (useInches) {

				const double dp = std::max(0.001, moduleOrDpSpin->value());

				return 25.4 / dp;

			}

			return moduleOrDpSpin->value();

		};



		QVector<helical_gears::GearTrainSolution> solutions;



		auto updatePreviewForRow = [&](int row) {

			if (row < 0 || row >= solutions.size()) {

				if (preview_) preview_->clearExternalPreview(&dlg, QStringLiteral("gear"));

				infoLabel->setText(QStringLiteral("No solution selected"));

				return;

			}

			const auto &sol = solutions[row];

			const double m = computeModuleMm();

			const double pa = pressureSpin->value();

			const double kerfMm = kerfSpin->value() * unitToMm;

			const double backlashMm = (backlashSpin->value() * unitToMm) - kerfMm;

			const double clearanceMm = clearanceSpin->value() * unitToMm;

			const double cd1 = 0.5 * m * (sol.gear1Teeth + sol.gear2Teeth);

			const bool twoStage = (sol.gear3Teeth > 0 && sol.gear4Teeth > 0);

			const double cd2 = twoStage ? 0.5 * m * (sol.gear3Teeth + sol.gear4Teeth) : 0.0;

			const bool splitStages = splitStageLayersCheck && splitStageLayersCheck->isChecked();

			infoLabel->setText(twoStage

				? QString("%1→%2 × %3→%4  (ratio %5)")

						.arg(sol.gear1Teeth)

						.arg(sol.gear2Teeth)

						.arg(sol.gear3Teeth)

						.arg(sol.gear4Teeth)

						.arg(QString::number(sol.actualRatio, 'f', 4))

				: QString("%1→%2  (ratio %3)")

						.arg(sol.gear1Teeth)

						.arg(sol.gear2Teeth)

						.arg(QString::number(sol.actualRatio, 'f', 4)));



			if (!preview_) return;

			QVector<laserapp::SvgShape> g1 = makeGearShapes(sol.gear1Teeth, m, pa, 0.0, backlashMm, clearanceMm);

			QVector<laserapp::SvgShape> g2 = makeGearShapes(sol.gear2Teeth, m, pa, 0.0, backlashMm, clearanceMm);

			rotateShapes(g1, 0.0);

			rotateShapes(g2, 180.0 - halfPitchDeg(sol.gear2Teeth));

			QVector<laserapp::SvgShape> g3;

			QVector<laserapp::SvgShape> g4;

			if (twoStage) {

				g3 = makeGearShapes(sol.gear3Teeth, m, pa, 0.0, backlashMm, clearanceMm);

				g4 = makeGearShapes(sol.gear4Teeth, m, pa, 0.0, backlashMm, clearanceMm);

				rotateShapes(g3, 0.0);

				rotateShapes(g4, 180.0 - halfPitchDeg(sol.gear4Teeth));

			}

			if (!g1.isEmpty()) g1 = QVector<laserapp::SvgShape>{ combineContoursIntoSinglePath(g1) };

			if (!g2.isEmpty()) g2 = QVector<laserapp::SvgShape>{ combineContoursIntoSinglePath(g2) };

			if (twoStage) {

				if (!g3.isEmpty()) g3 = QVector<laserapp::SvgShape>{ combineContoursIntoSinglePath(g3) };

				if (!g4.isEmpty()) g4 = QVector<laserapp::SvgShape>{ combineContoursIntoSinglePath(g4) };

			}

			if (g1.isEmpty() || g2.isEmpty() || (twoStage && (g3.isEmpty() || g4.isEmpty()))) {

				preview_->clearExternalPreview(&dlg, QStringLiteral("gear"));

				return;

			}



			const QRectF wa = workAreaRect();

			const QPointF center(wa.center().x(), wa.center().y());

			const QPointF c2 = center;

			const QPointF c1 = center + QPointF(-cd1, 0.0);

			const QPointF c3 = center;

			const QPointF c4 = center + QPointF(cd2, 0.0);



			QPainterPath stage1;

			QPainterPath stage2;

			auto addGear = [&](QPainterPath &pp, const QVector<laserapp::SvgShape> &shapes, const QPointF &c) {

				const QTransform t = QTransform::fromTranslate(c.x(), c.y());

				for (const auto &s : shapes) {

					if (s.type == laserapp::SvgShapeType::Path) pp.addPath(t.map(s.path));

				}

			};

			addGear(stage1, g1, c1);

			addGear(stage1, g2, c2);

			if (twoStage) {

				addGear(stage2, g3, c3);

				addGear(stage2, g4, c4);

			}

			if (twoStage && splitStages) {

				preview_->setExternalPreview(&dlg, QStringLiteral("gear"),

					QVector<QPainterPath>{ stage1, stage2 },

					QVector<QColor>{ QColor(255, 220, 0, 220), QColor(120, 200, 255, 220) }, true);

			} else {

				QPainterPath pp = stage1;

				pp.addPath(stage2);

				preview_->setExternalPreview(&dlg, QStringLiteral("gear"), QVector<QPainterPath>{ pp }, QVector<QColor>{ QColor(255, 220, 0, 220) }, true);

			}

		};



		auto updateSolutions = [&]() {

			const double ratio = ratioSpin->value();

			const int minT = minTeethSpin->value();

			const int maxT = std::max(minT, maxTeethSpin->value());

			const int stages = stagesCombo->currentData().toInt();

			solutions = helical_gears::solveGearTrain(ratio, minT, maxT, stages);

			solutionsTable->setRowCount(solutions.size());

			for (int r = 0; r < solutions.size(); ++r) {

				const auto &sol = solutions[r];

				const QString s1 = QString("%1→%2").arg(sol.gear1Teeth).arg(sol.gear2Teeth);

				const QString s2 = (sol.gear3Teeth > 0) ? QString("%1→%2").arg(sol.gear3Teeth).arg(sol.gear4Teeth) : QString("-");

				solutionsTable->setItem(r, 0, new QTableWidgetItem(s1));

				solutionsTable->setItem(r, 1, new QTableWidgetItem(s2));

				solutionsTable->setItem(r, 2, new QTableWidgetItem(QString::number(sol.actualRatio, 'f', 4)));

				solutionsTable->setItem(r, 3, new QTableWidgetItem(QString::number(sol.error * 100.0, 'f', 3) + "%"));

			}

			if (solutions.isEmpty()) {

				if (preview_) preview_->clearExternalPreview(&dlg, QStringLiteral("gear"));

				infoLabel->setText(QStringLiteral("No solutions"));

				return;

			}

			solutionsTable->selectRow(0);

			updatePreviewForRow(0);

		};



		updateSolutions();

		connect(ratioSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), &dlg, [=](double) { updateSolutions(); });

		connect(minTeethSpin, qOverload<int>(&QSpinBox::valueChanged), &dlg, [=](int) { updateSolutions(); });

		connect(maxTeethSpin, qOverload<int>(&QSpinBox::valueChanged), &dlg, [=](int) { updateSolutions(); });

		connect(stagesCombo, qOverload<int>(&QComboBox::currentIndexChanged), &dlg, [=](int) { updateSolutions(); });

		connect(moduleOrDpSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), &dlg, [=](double) { updatePreviewForRow(solutionsTable->currentRow()); });

		connect(pressureSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), &dlg, [=](double) { updatePreviewForRow(solutionsTable->currentRow()); });

		connect(backlashSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), &dlg, [=](double) { updatePreviewForRow(solutionsTable->currentRow()); });

		connect(clearanceSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), &dlg, [=](double) { updatePreviewForRow(solutionsTable->currentRow()); });

		connect(kerfSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), &dlg, [=](double) { updatePreviewForRow(solutionsTable->currentRow()); });

		connect(solutionsTable, &QTableWidget::currentCellChanged, &dlg, [=](int row, int, int, int) { updatePreviewForRow(row); });



		if (dlg.exec() != QDialog::Accepted) {

			if (preview_) preview_->clearExternalPreview(&dlg, QStringLiteral("gear"));

			return;

		}

		if (preview_) preview_->clearExternalPreview(&dlg, QStringLiteral("gear"));

		if (solutions.isEmpty()) {

			QMessageBox::warning(this, "Generate Gear Train Solver", "No solutions found." );

			return;

		}

		const int sel = std::max(0, solutionsTable->currentRow());

		if (sel >= solutions.size()) {

			QMessageBox::warning(this, "Generate Gear Train Solver", "No solution selected." );

			return;

		}

		const auto &sol = solutions[sel];

		const double m = computeModuleMm();

		const double pa = pressureSpin->value();

		const double kerfMm = kerfSpin->value() * unitToMm;

		const double backlashMm = (backlashSpin->value() * unitToMm) - kerfMm;

		const double clearanceMm = clearanceSpin->value() * unitToMm;

		const double cd1 = 0.5 * m * (sol.gear1Teeth + sol.gear2Teeth);

		const bool twoStage = (sol.gear3Teeth > 0 && sol.gear4Teeth > 0);

		const double cd2 = twoStage ? 0.5 * m * (sol.gear3Teeth + sol.gear4Teeth) : 0.0;



		laserapp::SvgDocument before = *structuredDoc_;

		laserapp::SvgDocument after = makeGeneratorBaseDocument();

		const QVector<int> layers = ensureGeneratorLayers(after, layersSpin->value(), QStringLiteral("Gear Train"));

		const QRectF wa = workAreaRect();

		const QPointF center(wa.center().x(), wa.center().y());

		const QPointF c2 = center;

		const QPointF c1 = center + QPointF(-cd1, 0.0);

		const QPointF c3 = center;

		const QPointF c4 = center + QPointF(cd2, 0.0);

		const bool splitStages = splitStageLayersCheck && splitStageLayersCheck->isChecked() && layers.size() >= 2 && twoStage;



		QVector<int> newIndices;

		QVector<laserapp::SvgShape> g1 = makeGearShapes(sol.gear1Teeth, m, pa, 0.0, backlashMm, clearanceMm);

		QVector<laserapp::SvgShape> g2 = makeGearShapes(sol.gear2Teeth, m, pa, 0.0, backlashMm, clearanceMm);

		rotateShapes(g1, 0.0);

		rotateShapes(g2, 180.0 - halfPitchDeg(sol.gear2Teeth));

		QVector<laserapp::SvgShape> g3;

		QVector<laserapp::SvgShape> g4;

		if (twoStage) {

			g3 = makeGearShapes(sol.gear3Teeth, m, pa, 0.0, backlashMm, clearanceMm);

			g4 = makeGearShapes(sol.gear4Teeth, m, pa, 0.0, backlashMm, clearanceMm);

			rotateShapes(g3, 0.0);

			rotateShapes(g4, 180.0 - halfPitchDeg(sol.gear4Teeth));

		}

		if (!g1.isEmpty()) g1 = QVector<laserapp::SvgShape>{ combineContoursIntoSinglePath(g1) };

		if (!g2.isEmpty()) g2 = QVector<laserapp::SvgShape>{ combineContoursIntoSinglePath(g2) };

		if (twoStage) {

			if (!g3.isEmpty()) g3 = QVector<laserapp::SvgShape>{ combineContoursIntoSinglePath(g3) };

			if (!g4.isEmpty()) g4 = QVector<laserapp::SvgShape>{ combineContoursIntoSinglePath(g4) };

		}

		if (g1.isEmpty() || g2.isEmpty() || (twoStage && (g3.isEmpty() || g4.isEmpty()))) {

			QMessageBox::warning(this, "Generate Gear Train Solver", "Invalid geometry from selected solution." );

			return;

		}



		auto appendStage = [&](int layerIdx, const QColor &c, const QVector<laserapp::SvgShape> &shapes, const QPointF &centerPt) {

			for (auto s : shapes) {

				s.layerIndex = layerIdx;

				s.style.stroke = c;

				s.translate += centerPt;

				newIndices.push_back(after.shapes.size());

				after.shapes.push_back(std::move(s));

			}

		};



		if (splitStages) {

			const int stage1Layer = layers[0];

			const int stage2Layer = layers[1];

			appendStage(stage1Layer, after.layers[stage1Layer].color, g1, c1);

			appendStage(stage1Layer, after.layers[stage1Layer].color, g2, c2);

			appendStage(stage2Layer, after.layers[stage2Layer].color, g3, c3);

			appendStage(stage2Layer, after.layers[stage2Layer].color, g4, c4);

		} else {

			for (int layerIdx : layers) {

				const QColor c = after.layers[layerIdx].color;

				appendStage(layerIdx, c, g1, c1);

				appendStage(layerIdx, c, g2, c2);

				if (twoStage) {

					appendStage(layerIdx, c, g3, c3);

					appendStage(layerIdx, c, g4, c4);

				}

			}

		}



		pendingReselectIndices_ = newIndices;

		undoStack_.push(new ReplaceDocumentCommand(this, "Generate Gear Train Solver", before, after));

	}

QVector<laserapp::SvgShape> MainWindow::makeOrnamentShapes(int typeIndex, double widthMm, double heightMm, double holeDiameterMm, double holeInsetFromTopMm) const {

		switch (typeIndex) {

			case 1: return makeRoundOrnamentShapes(widthMm, heightMm, holeDiameterMm, holeInsetFromTopMm);

			case 2: return makeSnowGlobeOrnamentShapes(widthMm, heightMm, holeDiameterMm, holeInsetFromTopMm);

			case 3: return makeBulbOrnamentShapes(widthMm, heightMm, holeDiameterMm, holeInsetFromTopMm);

			case 0:

			default:

				return makeTreeOrnamentShapes(widthMm, heightMm, holeDiameterMm, holeInsetFromTopMm);

		}

	}

	static double halfPitchDeg(int teeth) {

		teeth = std::max(1, teeth);

		return 180.0 / double(teeth);

	}

void MainWindow::rotateShapes(QVector<laserapp::SvgShape> &shapes, double deg) {

		if (std::abs(deg) < 1e-9) return;

		QTransform tr;

		tr.rotate(deg);

		for (auto &s : shapes) {

			switch (s.type) {

				case laserapp::SvgShapeType::Path:

					s.path = tr.map(s.path);

					break;

				case laserapp::SvgShapeType::Polygon:

					for (auto &p : s.points) p = tr.map(p);

					break;

				case laserapp::SvgShapeType::Circle:

					s.p1 = tr.map(s.p1);

					break;

				default:

					break;

			}

		}

	}

	QVector<laserapp::SvgShape> MainWindow::makeGearShapes(

			int teeth,

			double moduleMm,

			double pressureAngleDeg,

			double boreDiameterMm,

			double backlashMm,

			double clearanceMm) const {

		QVector<laserapp::SvgShape> out;

		double rf = 0.0;

		double ra = 0.0;

		QVector<QPointF> outlinePts = makeInvoluteGearOutlinePoints(

			teeth, moduleMm, pressureAngleDeg, backlashMm, clearanceMm, &rf, &ra);

		if (outlinePts.isEmpty()) {

			return out;

		}



		laserapp::SvgShape outline;

		outline.type = laserapp::SvgShapeType::Path;

		QPainterPath p;

		p.setFillRule(Qt::WindingFill);

		p.moveTo(outlinePts[0]);

		for (int i = 1; i < outlinePts.size(); ++i) {

			p.lineTo(outlinePts[i]);

		}

		p.closeSubpath();



		// Reinforce the tooth/body connection.

		// Some path polygonization/toolpath steps can treat marginal connections as separate islands.

		// Union with a slightly-overlapping disk at the involute start radius so teeth are always one solid.

		{

			teeth = std::clamp(teeth, 6, 600);

			moduleMm = std::max(0.01, moduleMm);

			const double alpha = std::clamp(pressureAngleDeg, 5.0, 35.0) * (M_PI / 180.0);

			const double rp = 0.5 * moduleMm * double(teeth);

			const double rb = rp * std::cos(alpha);

			const double rStart = std::max(rb, rf);

			const double connectMm = std::max(0.15, 0.05 * moduleMm);

			QPainterPath disk;

			disk.setFillRule(Qt::WindingFill);

			disk.addEllipse(QPointF(0.0, 0.0), rStart + connectMm, rStart + connectMm);

			QPainterPath u = p.united(disk);

			if (!u.isEmpty()) {

				p = u.simplified();

				p.setFillRule(Qt::WindingFill);

			}

		}

		outline.path = p;

		outline.style.fillNone = true;

		outline.style.fill = Qt::transparent;

		outline.style.strokeWidth = 0.2;

		out.push_back(std::move(outline));



		const double boreR = std::max(0.0, boreDiameterMm * 0.5);

		if (boreR > 0.0) {

			laserapp::SvgShape bore = makeCircleShape(boreR);

			out.push_back(std::move(bore));

		}

		return out;

	}

laserapp::SvgShape MainWindow::makeCircleShape(double radiusMm) {

		laserapp::SvgShape s;

		s.type = laserapp::SvgShapeType::Circle;

		s.p1 = QPointF(0.0, 0.0);

		s.rect = QRectF(0.0, 0.0, radiusMm, 0.0);

		s.style.fillNone = true;

		s.style.fill = Qt::transparent;

		s.style.strokeWidth = 0.2;

		return s;

	}


laserapp::SvgShape MainWindow::combineContoursIntoSinglePath(const QVector<laserapp::SvgShape> &shapes) {

		laserapp::SvgShape out;

		out.type = laserapp::SvgShapeType::Path;

		out.style.fillNone = true;

		out.style.fill = Qt::transparent;

		out.style.strokeWidth = 0.2;



		auto shapeToPath = [](const laserapp::SvgShape &s) -> QPainterPath {

			QPainterPath p;

			switch (s.type) {

				case laserapp::SvgShapeType::Path:

					p = s.path;

					break;

				case laserapp::SvgShapeType::Circle: {

					const double r = s.rect.width();

					if (r > 0.0) {

						p.addEllipse(s.p1, r, r);

					}

					break;

				}

				case laserapp::SvgShapeType::Rect:

					p.addRect(s.rect);

					break;

				case laserapp::SvgShapeType::Polygon: {

					if (!s.points.isEmpty()) {

						p.moveTo(s.points[0]);

						for (int i = 1; i < s.points.size(); ++i) p.lineTo(s.points[i]);

						p.closeSubpath();

					}

					break;

				}

				case laserapp::SvgShapeType::Polyline: {

					if (!s.points.isEmpty()) {

						p.moveTo(s.points[0]);

						for (int i = 1; i < s.points.size(); ++i) p.lineTo(s.points[i]);

					}

					break;

				}

				default:

					break;

			}

			if (p.isEmpty()) return p;

			QTransform t = s.transform;

			if (!s.translate.isNull()) {

				QTransform tr;

				tr.translate(s.translate.x(), s.translate.y());

				t = tr * t;

			}

			return t.map(p);

		};



		QPainterPath combined;

		combined.setFillRule(Qt::WindingFill);

		bool haveAny = false;

		for (const auto &s : shapes) {

			const QPainterPath p = shapeToPath(s);

			if (p.isEmpty()) continue;

			if (!haveAny) {

				out.style = s.style;

				haveAny = true;

			}

			combined.addPath(p);

		}

		out.path = combined;

		return out;

	}

QVector<laserapp::SvgShape> MainWindow::makeTreeOrnamentShapes(double widthMm, double heightMm, double holeDiameterMm, double holeInsetFromTopMm) const {

		QVector<laserapp::SvgShape> out;

		widthMm = std::max(5.0, widthMm);

		heightMm = std::max(5.0, heightMm);

		const double holeR = std::max(0.0, holeDiameterMm * 0.5);

		holeInsetFromTopMm = std::max(0.0, holeInsetFromTopMm);



		// Local coordinates: origin at the ornament's visual center (0,0).

		// Note: Qt's coordinate system is Y-down, so "top" is negative Y.

		const double w = widthMm;

		const double h = heightMm;

		const double trunkH = 0.20 * h;

		const double trunkW = 0.22 * w;

		auto yMap = [&](double yFromBottom) -> double { return (h * 0.5) - yFromBottom; };



		QVector<QPointF> pts;

		pts.reserve(15);

		pts.push_back(QPointF(-trunkW * 0.5, yMap(0.0)));

		pts.push_back(QPointF(-trunkW * 0.5, yMap(trunkH)));

		pts.push_back(QPointF(-0.50 * w, yMap(trunkH)));

		pts.push_back(QPointF(-0.22 * w, yMap(0.46 * h)));

		pts.push_back(QPointF(-0.40 * w, yMap(0.46 * h)));

		pts.push_back(QPointF(-0.16 * w, yMap(0.72 * h)));

		pts.push_back(QPointF(-0.28 * w, yMap(0.72 * h)));

		pts.push_back(QPointF(0.0, yMap(h)));

		pts.push_back(QPointF(0.28 * w, yMap(0.72 * h)));

		pts.push_back(QPointF(0.16 * w, yMap(0.72 * h)));

		pts.push_back(QPointF(0.40 * w, yMap(0.46 * h)));

		pts.push_back(QPointF(0.22 * w, yMap(0.46 * h)));

		pts.push_back(QPointF(0.50 * w, yMap(trunkH)));

		pts.push_back(QPointF(trunkW * 0.5, yMap(trunkH)));

		pts.push_back(QPointF(trunkW * 0.5, yMap(0.0)));

		out.push_back(makePolygonShape(pts));



		if (holeR > 0.0) {

			// holeInsetFromTopMm is the clearance from the top tip to the center of the hole.

			// Place the hole center at the appropriate distance from the tip

			double yFromBottom = h - holeInsetFromTopMm;

			// Avoid pathological tiny ornaments / huge holes.

			if (h > (2.0 * holeR + 6.0)) {

				yFromBottom = std::clamp(yFromBottom, holeR + 3.0, h - holeR - 3.0);

			}

			laserapp::SvgShape hole = makeCircleShape(holeR);

			hole.translate = QPointF(0.0, yMap(yFromBottom));

			out.push_back(std::move(hole));

		}

		return out;

	}

QVector<laserapp::SvgShape> MainWindow::makeRoundOrnamentShapes(double widthMm, double heightMm, double holeDiameterMm, double holeInsetFromTopMm) const {

		QVector<laserapp::SvgShape> out;

		widthMm = std::max(5.0, widthMm);

		heightMm = std::max(5.0, heightMm);

		const double holeR = std::max(0.0, holeDiameterMm * 0.5);

		holeInsetFromTopMm = std::max(0.0, holeInsetFromTopMm);



		const double r = std::max(2.5, std::min(widthMm, heightMm) * 0.5);

		laserapp::SvgShape circle = makeCircleShape(r);

		circle.translate = QPointF(0.0, 0.0);

		out.push_back(std::move(circle));



		if (holeR > 0.0) {

			laserapp::SvgShape hole = makeCircleShape(holeR);

			hole.translate = QPointF(0.0, -r + holeR + holeInsetFromTopMm);

			out.push_back(std::move(hole));

		}

		return out;

	}

QVector<laserapp::SvgShape> MainWindow::makeBulbOrnamentShapes(double widthMm, double heightMm, double holeDiameterMm, double holeInsetFromTopMm) const {

		QVector<laserapp::SvgShape> out;

		widthMm = std::max(5.0, widthMm);

		heightMm = std::max(5.0, heightMm);

		const double holeR = std::max(0.0, holeDiameterMm * 0.5);

		holeInsetFromTopMm = std::max(0.0, holeInsetFromTopMm);



		const double w = widthMm;

		const double h = heightMm;

		const double topY = -0.5 * h;

		const double bottomY = 0.5 * h;

		const double capH = std::clamp(h * 0.18, 4.0, h * 0.30);

		const double capW = std::clamp(w * 0.42, 6.0, w * 0.70);

		const double neckW = std::clamp(w * 0.28, 4.0, capW);

		const double neckH = std::clamp(h * 0.08, 2.0, h * 0.18);

		const double capBottomY = topY + capH;

		const double bulbTopY = capBottomY + neckH;

		const double bulbH = std::max(1.0, bottomY - bulbTopY);

		const double bulbRx = 0.5 * w;



		QPainterPath outline;

		outline.moveTo(QPointF(-0.5 * capW, topY));

		outline.lineTo(QPointF(0.5 * capW, topY));

		outline.lineTo(QPointF(0.5 * capW, capBottomY));

		outline.lineTo(QPointF(0.5 * neckW, capBottomY));

		outline.lineTo(QPointF(0.5 * neckW, bulbTopY));



		const QPointF pBottom(0.0, bottomY);

		const QPointF pNeckL(-0.5 * neckW, bulbTopY);

		const double c1y = bulbTopY + bulbH * 0.25;

		const double c2y = bulbTopY + bulbH * 0.88;

		outline.cubicTo(QPointF(bulbRx, c1y), QPointF(bulbRx, c2y), pBottom);

		outline.cubicTo(QPointF(-bulbRx, c2y), QPointF(-bulbRx, c1y), pNeckL);



		outline.lineTo(QPointF(-0.5 * neckW, capBottomY));

		outline.lineTo(QPointF(-0.5 * capW, capBottomY));

		outline.closeSubpath();



		laserapp::SvgShape s;

		s.type = laserapp::SvgShapeType::Path;

		s.path = outline;

		s.style.fillNone = true;

		s.style.fill = Qt::transparent;

		s.style.strokeWidth = 0.2;

		out.push_back(std::move(s));



		if (holeR > 0.0) {

			laserapp::SvgShape hole = makeCircleShape(holeR);

			double y = topY + holeR + holeInsetFromTopMm;

			y = std::clamp(y, topY + holeR + 1.0, capBottomY - holeR - 1.0);

			hole.translate = QPointF(0.0, y);

			out.push_back(std::move(hole));

		}

		return out;

	}

QVector<laserapp::SvgShape> MainWindow::makeSnowGlobeOrnamentShapes(double widthMm, double heightMm, double holeDiameterMm, double holeInsetFromTopMm) const {

		QVector<laserapp::SvgShape> out;

		widthMm = std::max(5.0, widthMm);

		heightMm = std::max(5.0, heightMm);

		const double holeR = std::max(0.0, holeDiameterMm * 0.5);

		holeInsetFromTopMm = std::max(0.0, holeInsetFromTopMm);



		const double w = widthMm;

		const double h = heightMm;

		const double baseH = std::clamp(h * 0.22, 6.0, h * 0.35);

		const double globeR = std::max(4.0, std::min(w * 0.45, (h - baseH) * 0.50));

		const QPointF c(0.0, -(baseH * 0.30));

		const double flatY = c.y() + globeR * 0.65;

		const double dy = flatY - c.y();

		const double clampedDy = std::clamp(dy, -globeR + 1e-6, globeR - 1e-6);

		const double x = std::sqrt(std::max(0.0, globeR * globeR - clampedDy * clampedDy));

		const double leftAngle = std::atan2(clampedDy, -x);

		double rightAngle = std::atan2(clampedDy, x);

		if (rightAngle <= leftAngle) {

			rightAngle += 2.0 * M_PI;

		}



		const double baseW = std::clamp(w * 0.70, globeR * 1.2, w);

		const double halfBaseW = baseW * 0.5;

		const double baseBottomY = flatY + baseH;



		QPainterPath outline;

		// Start at left flat intersection, go around the top of the globe to the right flat intersection.

		const int steps = 64;

		for (int i = 0; i <= steps; ++i) {

			const double t = double(i) / double(steps);

			const double a = leftAngle + (rightAngle - leftAngle) * t;

			const QPointF pt(c.x() + globeR * std::cos(a), c.y() + globeR * std::sin(a));

			if (i == 0) outline.moveTo(pt);

			else outline.lineTo(pt);

		}

		// Down into base and back to start.

		outline.lineTo(QPointF(halfBaseW, flatY));

		outline.lineTo(QPointF(halfBaseW, baseBottomY));

		outline.lineTo(QPointF(-halfBaseW, baseBottomY));

		outline.lineTo(QPointF(-halfBaseW, flatY));

		outline.closeSubpath();



		laserapp::SvgShape s;

		s.type = laserapp::SvgShapeType::Path;

		s.path = outline;

		s.style.fillNone = true;

		s.style.fill = Qt::transparent;

		s.style.strokeWidth = 0.2;

		out.push_back(std::move(s));



		if (holeR > 0.0) {

			laserapp::SvgShape hole = makeCircleShape(holeR);

			hole.translate = QPointF(0.0, c.y() - globeR + holeR + holeInsetFromTopMm);

			out.push_back(std::move(hole));

		}

		return out;

	}

	QVector<QPointF> MainWindow::makeInvoluteGearOutlinePoints(

			int teeth,

			double moduleMm,

			double pressureAngleDeg,

			double backlashMm,

			double clearanceMm,

			double *outRootRadius ,

			double *outOuterRadius ) const {

		QVector<QPointF> pts;

		teeth = std::clamp(teeth, 6, 600);

		moduleMm = std::max(0.01, moduleMm);

		backlashMm = std::clamp(backlashMm, -2.0 * moduleMm, 2.0 * moduleMm);

		clearanceMm = std::clamp(clearanceMm, 0.0, 5.0 * moduleMm);

		const double alpha = std::clamp(pressureAngleDeg, 5.0, 35.0) * (M_PI / 180.0);



		const double rp = 0.5 * moduleMm * double(teeth);

		const double rb = rp * std::cos(alpha);

		const double ra = rp + moduleMm;

		const double rf = std::max(0.1, rp - (1.25 * moduleMm + clearanceMm));

		if (outRootRadius) *outRootRadius = rf;

		if (outOuterRadius) *outOuterRadius = ra;



		const double invAtPitch = involuteInv(alpha);

		// Half tooth thickness angle at pitch circle.

		double thetaPitchHalf = (M_PI / double(2 * teeth)) - (backlashMm / (2.0 * std::max(rp, 1e-6)));

		thetaPitchHalf = std::max(0.001, thetaPitchHalf);



		const double rStart = std::max(rb, rf);

		const double thetaStart = thetaAtRadius(rStart, rb, thetaPitchHalf, invAtPitch);

		const double thetaTip = thetaAtRadius(ra, rb, thetaPitchHalf, invAtPitch);

		const double halfPitch = M_PI / double(teeth);

		if (!(thetaTip > 0.0) || thetaTip >= halfPitch - 1e-4) {

			// Invalid geometry (usually backlash too big / too few teeth / huge pressure angle).

			return {};

		}

		if (thetaStart >= halfPitch - 1e-4) {

			return {};

		}



		const int flankSteps = 14;

		const int tipArcSteps = 6;

		const int rootArcSteps = 6;

		pts.reserve(teeth * (2 * flankSteps + tipArcSteps + rootArcSteps + 4));



		const double step = 2.0 * M_PI / double(teeth);

		for (int ti = 0; ti < teeth; ++ti) {

			const double baseAng = step * double(ti);



			// Right flank (root -> tip)

			for (int i = 0; i <= flankSteps; ++i) {

				const double u = double(i) / double(flankSteps);

				const double r = rStart + (ra - rStart) * u;

				const double th = thetaAtRadius(r, rb, thetaPitchHalf, invAtPitch);

				pts.push_back(polarPoint(r, baseAng + th));

			}



			// Tip arc (right tip -> left tip) along outer circle

			for (int i = 1; i < tipArcSteps; ++i) {

				const double u = double(i) / double(tipArcSteps);

				const double ang = (baseAng + thetaTip) + ((baseAng - thetaTip) - (baseAng + thetaTip)) * u;

				pts.push_back(polarPoint(ra, ang));

			}



			// Left flank (tip -> root)

			for (int i = flankSteps; i >= 0; --i) {

				const double u = double(i) / double(flankSteps);

				const double r = rStart + (ra - rStart) * u;

				const double th = thetaAtRadius(r, rb, thetaPitchHalf, invAtPitch);

				pts.push_back(polarPoint(r, baseAng - th));

			}



			// Root arc (this tooth left root -> next tooth right root) along root circle

			if (rf > 0.11) {

				const double a0 = baseAng - thetaStart;

				const double a1 = (baseAng + step) + thetaStart;

				// Ensure a solid connection down to the root circle, even when rf < rb.

				if (rf + 1e-6 < rStart) {

					pts.push_back(polarPoint(rf, a0));

				}

				for (int i = 1; i < rootArcSteps; ++i) {

					const double u = double(i) / double(rootArcSteps);

					const double ang = a0 + (a1 - a0) * u;

					pts.push_back(polarPoint(rf, ang));

				}

				pts.push_back(polarPoint(rf, a1));

			}

		}



		return pts;

	}




QPointF MainWindow::polarPoint(double r, double aRad) {

		return QPointF(r * std::cos(aRad), r * std::sin(aRad));

	}

double MainWindow::involuteInv(double aRad) {

		return std::tan(aRad) - aRad;

	}

double MainWindow::thetaAtRadius(double r, double rb, double thetaPitchHalf, double invAtPitch) {

		if (r <= rb + 1e-9) {

			return thetaPitchHalf + invAtPitch;

		}

		const double c = std::clamp(rb / r, 0.0, 1.0);

		const double ar = std::acos(c);

		const double invr = involuteInv(ar);

		return thetaPitchHalf + (invAtPitch - invr);

	}


laserapp::SvgShape MainWindow::makePolygonShape(const QVector<QPointF> &pts) {

	laserapp::SvgShape s;

	s.type = laserapp::SvgShapeType::Polygon;

	s.points = pts;

	s.style.fillNone = true;

	s.style.fill = Qt::transparent;

	s.style.strokeWidth = 0.2;

	return s;

}


QVector<QPointF> MainWindow::makeInternalGearInnerOutlinePoints(

		int teeth,

		double moduleMm,

		double pressureAngleDeg,

		double backlashMm,

		double clearanceMm,

		double *outTipRadius,

		double *outRootRadius) const {

	QVector<QPointF> pts;

	teeth = std::clamp(teeth, 12, 800);

	moduleMm = std::max(0.01, moduleMm);

	backlashMm = std::clamp(backlashMm, -2.0 * moduleMm, 2.0 * moduleMm);

	clearanceMm = std::clamp(clearanceMm, 0.0, 5.0 * moduleMm);

	const double alpha = std::clamp(pressureAngleDeg, 5.0, 35.0) * (M_PI / 180.0);



	const double rp = 0.5 * moduleMm * double(teeth);  // Pitch radius

	const double rb = rp * std::cos(alpha);            // Base radius

	// Internal gear: tip is INWARD (smaller radius), root is OUTWARD (larger radius)

	const double rt = std::max(0.1, rp - moduleMm);                    // Tip radius (inner, where tooth points)

	const double rr = rp + (1.25 * moduleMm + clearanceMm);            // Root radius (outer, base of tooth)

	if (outTipRadius) *outTipRadius = rt;

	if (outRootRadius) *outRootRadius = rr;



	const double invAtPitch = involuteInv(alpha);

	// For internal gears, the SPACE (where external gear tooth fits) is what we're defining

	// The tooth thickness at pitch = half pitch - backlash adjustment  

	// Space width at pitch = half pitch + backlash adjustment

	double spaceHalfAngle = (M_PI / double(2 * teeth)) + (backlashMm / (2.0 * std::max(rp, 1e-6)));

	spaceHalfAngle = std::max(0.001, spaceHalfAngle);



	// Internal gear involute helper - returns angle at given radius

	// For internal gears, larger radius = larger angle (same as external, 

	// but the shape is traced in opposite direction since teeth point inward)

	auto internalThetaAtRadius = [&](double r) -> double {

		if (r <= rb) return spaceHalfAngle;

		const double c = std::clamp(rb / r, 0.0, 1.0);

		const double ar = std::acos(c);

		const double invr = involuteInv(ar);

		// For internal gears: as r increases, involute angle increases

		// At pitch circle: angle = spaceHalfAngle

		// The internal gear tooth space widens as we go outward

		return spaceHalfAngle + (invr - invAtPitch);

	};



	const double rStart = std::max(rb, rt);  // Start of involute profile

	const double thetaStart = internalThetaAtRadius(rStart);

	const double thetaRoot = internalThetaAtRadius(rr);

	const double pitchAngle = 2.0 * M_PI / double(teeth);

	const double halfPitch = M_PI / double(teeth);



	// Validate geometry - for internal gear, thetaRoot should be larger than thetaStart

	if (!(thetaRoot > 0.0) || thetaRoot >= halfPitch - 1e-4) {

		return {};

	}



	const int flankSteps = 14;

	const int tipArcSteps = 6;

	const int rootArcSteps = 6;

	pts.reserve(teeth * (2 * flankSteps + tipArcSteps + rootArcSteps + 4));



	// For internal gear, we trace the INNER contour of the ring

	// Each "tooth" of the internal gear is solid material with involute flanks

	// The spaces between teeth are where external pinion teeth mesh

	for (int ti = 0; ti < teeth; ++ti) {

		const double baseAng = pitchAngle * double(ti);



		// Right flank of tooth space: trace from tip (inner) to root (outer)

		// This is the LEFT side of the solid tooth material

		for (int i = 0; i <= flankSteps; ++i) {

			const double u = double(i) / double(flankSteps);

			const double r = rStart + (rr - rStart) * u;

			const double th = internalThetaAtRadius(r);

			pts.push_back(polarPoint(r, baseAng + th));

		}



		// Root arc: along outer circle from right side to left side of the SPACE

		// This traces the bottom of the space (top of the solid tooth)

		{

			const double a0 = baseAng + thetaRoot;

			const double a1 = baseAng + pitchAngle - thetaRoot;

			for (int i = 1; i < rootArcSteps; ++i) {

				const double u = double(i) / double(rootArcSteps);

				pts.push_back(polarPoint(rr, a0 + (a1 - a0) * u));

			}

		}



		// Left flank of tooth space: trace from root (outer) to tip (inner)

		// This is the RIGHT side of the solid tooth material

		for (int i = flankSteps; i >= 0; --i) {

			const double u = double(i) / double(flankSteps);

			const double r = rStart + (rr - rStart) * u;

			const double th = internalThetaAtRadius(r);

			pts.push_back(polarPoint(r, baseAng + pitchAngle - th));

		}



		// Tip arc: along inner circle, this is the TOP of the solid tooth

		// Connects left flank of this space to right flank of next space

		{

			const double a0 = baseAng + pitchAngle - thetaStart;

			double a1 = baseAng + pitchAngle + thetaStart;

			if (ti == teeth - 1) {

				a1 = thetaStart;  // Wrap to first tooth

			}

			for (int i = 1; i < tipArcSteps; ++i) {

				const double u = double(i) / double(tipArcSteps);

				double ang;

				if (ti == teeth - 1) {

					// Last tooth wraps around

					ang = a0 + (2.0 * M_PI + thetaStart - a0) * u;

					if (ang >= 2.0 * M_PI) ang -= 2.0 * M_PI;

				} else {

					ang = a0 + (a1 - a0) * u;

				}

				pts.push_back(polarPoint(rt, ang));

			}

		}

	}

	return pts;

}


QVector<laserapp::SvgShape> MainWindow::makeInternalGearRingShapes(

		int teeth,

		double moduleMm,

		double pressureAngleDeg,

		double backlashMm,

		double clearanceMm,

		double rimMm) const {

	QVector<laserapp::SvgShape> out;

	double tipR = 0.0;

	double rootR = 0.0;

	QVector<QPointF> innerPts = makeInternalGearInnerOutlinePoints(

		teeth, moduleMm, pressureAngleDeg, backlashMm, clearanceMm, &tipR, &rootR);

	if (innerPts.isEmpty()) {

		return out;

	}

	if (innerPts.size() > 1 && innerPts.front() == innerPts.back()) {

		innerPts.pop_back();

	}

	const double rp = 0.5 * moduleMm * double(std::clamp(teeth, 12, 800));

	const double rr = rp + (1.25 * moduleMm + clearanceMm);

	const double outerR = std::max(rr + rimMm, rr + 0.5 * moduleMm);

	if (outerR > 1e-6) {

		out.push_back(makeCircleShape(outerR));

	}

	if (innerPts.size() >= 3) {

		out.push_back(makePolygonShape(innerPts));

	}

	return out;

}


void MainWindow::applyGearAnimatorToCanvas(GearAnimatorDialog::GeneratorTarget target, const QVariantMap &payload) {

	if (!ensureStructuredForGenerator(QStringLiteral("Apply Gear Animator"))) {

		return;

	}

	if (!structuredDoc_.has_value()) {

		return;

	}



	auto getInt = [&](const QString &key, int def = 0) -> int {

		return payload.value(key, def).toInt();

	};

	auto getDouble = [&](const QString &key, double def = 0.0) -> double {

		return payload.value(key, def).toDouble();

	};

	auto getBool = [&](const QString &key, bool def = false) -> bool {

		return payload.value(key, def).toBool();

	};



	const int z1 = std::max(1, getInt(QStringLiteral("teeth1"), 20));

	const int z2 = std::max(1, getInt(QStringLiteral("teeth2"), 20));

	const int planetCount = std::clamp(getInt(QStringLiteral("planetCount"), 3), 1, 12);

	const double m = std::max(0.01, getDouble(QStringLiteral("moduleMm"), 2.0));

	const double pa = std::clamp(getDouble(QStringLiteral("pressureAngleDeg"), 20.0), 5.0, 35.0);

	const double kerfMm = std::max(0.0, getDouble(QStringLiteral("kerfMm"), 0.0));

	const double backlashMm = getDouble(QStringLiteral("backlashMm"), 0.0) - kerfMm;

	const double clearanceMm = std::max(0.0, getDouble(QStringLiteral("clearanceMm"), 0.0));

	const bool groupOutput = getBool(QStringLiteral("groupOutput"), true);



	laserapp::SvgDocument before = *structuredDoc_;

	laserapp::SvgDocument after = *structuredDoc_;

	const QVector<int> layers = ensureGeneratorLayers(after, 1, QStringLiteral("Gear Animator"));

	const int layerIdx = layers.isEmpty() ? 0 : layers.front();

	const QColor layerColor = after.layers[layerIdx].color;

	const QRectF wa = workAreaRect();

	const QPointF center(wa.center().x(), wa.center().y());



	int groupId = 0;

	if (groupOutput) {

		int maxGid = 0;

		for (const auto &s : after.shapes) {

			maxGid = qMax(maxGid, s.groupId);

		}

		groupId = maxGid + 1;

	}



	auto applyGearOptions = [&](QVector<laserapp::SvgShape> &shapes, int teeth, double boreMm, const QString &prefix) {

		const int boreShapeIdx = std::clamp(getInt(prefix + QStringLiteral("boreShape"), 0), 0, 1);

		const BoreShape boreShape = BoreShape(boreShapeIdx);

		const double flatOffsetMm = std::max(0.0, getDouble(prefix + QStringLiteral("dFlatOffsetMm"), 0.0));

		applyBoreShapeToGear(shapes, boreMm, boreShape, flatOffsetMm);



		if (getBool(prefix + QStringLiteral("keywayEnabled"), false)) {

			const double keyW = std::max(0.0, getDouble(prefix + QStringLiteral("keyWidthMm"), 0.0));

			const double keyD = std::max(0.0, getDouble(prefix + QStringLiteral("keyDepthMm"), 0.0));

			const double keyA = getDouble(prefix + QStringLiteral("keyAngleDeg"), 0.0);

			appendGearKeyway(shapes, teeth, m, boreMm, clearanceMm, keyW, keyD, keyA);

		}



		const bool hubEnabled = getBool(prefix + QStringLiteral("hubEnabled"), false);

		const double hubOuter = std::max(0.0, getDouble(prefix + QStringLiteral("hubOuterMm"), 0.0));

		if (hubEnabled) {

			appendGearHubCircle(shapes, teeth, m, boreMm, clearanceMm, hubOuter);

		}



		if (getBool(prefix + QStringLiteral("holesEnabled"), false)) {

			const int count = std::clamp(getInt(prefix + QStringLiteral("holesCount"), 6), 1, 64);

			const double bcdMm = std::max(0.0, getDouble(prefix + QStringLiteral("holesBcdMm"), 0.0));

			const double diaMm = std::max(0.0, getDouble(prefix + QStringLiteral("holesDiaMm"), 0.0));

			appendGearLighteningHoles(shapes, teeth, m, boreMm, clearanceMm, count, bcdMm, diaMm);

		}



		const bool slotsEnabled = getBool(prefix + QStringLiteral("slotsEnabled"), false)

			|| getBool(prefix + QStringLiteral("spokesEnabled"), false);

		if (slotsEnabled) {

			const int count = std::clamp(getInt(prefix + QStringLiteral("slotsCount"),

					getInt(prefix + QStringLiteral("spokesCount"), 4)), 2, 24);

			const double w = std::max(0.5, getDouble(prefix + QStringLiteral("slotsWidthMm"),

					getDouble(prefix + QStringLiteral("spokesWidthMm"), 3.0)));

			const double rp = 0.5 * m * double(std::max(1, teeth));

			const double rf = std::max(0.1, rp - (1.25 * m + clearanceMm));

			const double margin = std::max(0.5, 0.1 * m);

			double innerR = std::max(0.0, 0.5 * boreMm) + std::max(1.0, 1.5 * m);

			if (hubEnabled && hubOuter > 1e-6) {

				innerR = std::max(innerR, 0.5 * hubOuter + margin);

			}

			const double outerR = std::max(innerR + margin, rf - margin);

			if (outerR > innerR + 1e-6) {

				QPainterPath slot;

				slot.addRoundedRect(QRectF(innerR, -0.5 * w, outerR - innerR, w), 0.5 * w, 0.5 * w);

				for (int i = 0; i < count; ++i) {

					QTransform r;

					r.rotate(double(i) * (360.0 / double(count)));

					laserapp::SvgShape s;

					s.type = laserapp::SvgShapeType::Path;

					s.path = r.map(slot);

					s.style.fillNone = true;

					s.style.fill = Qt::transparent;

					s.style.strokeWidth = 0.2;

					shapes.push_back(std::move(s));

				}

			}

		}

	};



	auto appendShapes = [&](const QVector<laserapp::SvgShape> &shapes, const QPointF &t, QVector<int> &newIndices) {

		for (auto s : shapes) {

			s.layerIndex = layerIdx;

			s.style.stroke = layerColor;

			s.translate += t;

			if (groupId > 0) {

				s.groupId = groupId;

			}

			newIndices.push_back(after.shapes.size());

			after.shapes.push_back(std::move(s));

		}

	};



	QVector<int> newIndices;



	if (target == GearAnimatorDialog::GeneratorTarget::GearPair ||

		target == GearAnimatorDialog::GeneratorTarget::HelicalPair ||

		target == GearAnimatorDialog::GeneratorTarget::BevelPair) {

		const double boreAMm = std::max(0.0, getDouble(QStringLiteral("gearA.boreMm"), 0.0) - kerfMm);

		const double boreBMm = std::max(0.0, getDouble(QStringLiteral("gearB.boreMm"), 0.0) - kerfMm);

		QVector<laserapp::SvgShape> g1 = makeGearShapes(z1, m, pa, boreAMm, backlashMm, clearanceMm);

		QVector<laserapp::SvgShape> g2 = makeGearShapes(z2, m, pa, boreBMm, backlashMm, clearanceMm);

		rotateShapes(g2, 180.0 - halfPitchDeg(z2));

		applyGearOptions(g1, z1, boreAMm, QStringLiteral("gearA."));

		applyGearOptions(g2, z2, boreBMm, QStringLiteral("gearB."));

		if (!g1.isEmpty()) g1 = QVector<laserapp::SvgShape>{ combineContoursIntoSinglePath(g1) };

		if (!g2.isEmpty()) g2 = QVector<laserapp::SvgShape>{ combineContoursIntoSinglePath(g2) };

		if (g1.isEmpty() || g2.isEmpty()) {

			QMessageBox::warning(this, "Apply Gear Animator", "Invalid gear parameters (check teeth/module/backlash)." );

			return;

		}

		const double cdMm = 0.5 * m * double(z1 + z2);

		const QPointF aCenter = center + QPointF(-0.5 * cdMm, 0.0);

		const QPointF bCenter = center + QPointF(0.5 * cdMm, 0.0);

		appendShapes(g1, aCenter, newIndices);

		appendShapes(g2, bCenter, newIndices);

	} else if (target == GearAnimatorDialog::GeneratorTarget::GearTrain) {

		const int tz1 = std::max(1, getInt(QStringLiteral("train.z1"), z1));

		const int tz2 = std::max(1, getInt(QStringLiteral("train.z2"), z2));

		const int tz3 = std::max(0, getInt(QStringLiteral("train.z3"), 0));

		const int tz4 = std::max(0, getInt(QStringLiteral("train.z4"), 0));

		const bool twoStage = (tz3 > 0 && tz4 > 0);

		const double stage2OffsetY = getDouble(QStringLiteral("train.stage2OffsetYmm"), 0.0);

		const int branchCount = std::max(0, getInt(QStringLiteral("train.branchCount"), 0));



		const double boreAMm = std::max(0.0, getDouble(QStringLiteral("gearA.boreMm"), 0.0) - kerfMm);

		const double boreBMm = std::max(0.0, getDouble(QStringLiteral("gearB.boreMm"), 0.0) - kerfMm);

		const double boreCMm = std::max(0.0, getDouble(QStringLiteral("gearC.boreMm"), 0.0) - kerfMm);



		QVector<laserapp::SvgShape> g1 = makeGearShapes(tz1, m, pa, boreAMm, backlashMm, clearanceMm);

		QVector<laserapp::SvgShape> g2 = makeGearShapes(tz2, m, pa, boreBMm, backlashMm, clearanceMm);

		QVector<laserapp::SvgShape> g3;

		QVector<laserapp::SvgShape> g4;

		if (twoStage) {

			g3 = makeGearShapes(tz3, m, pa, boreCMm, backlashMm, clearanceMm);

			g4 = makeGearShapes(tz4, m, pa, boreCMm, backlashMm, clearanceMm);

		}



		// Phase alignment like the gear-pair generator.

		rotateShapes(g2, 180.0 - halfPitchDeg(tz2));

		if (twoStage) {

			rotateShapes(g4, 180.0 - halfPitchDeg(tz4));

		}



		applyGearOptions(g1, tz1, boreAMm, QStringLiteral("gearA."));

		applyGearOptions(g2, tz2, boreBMm, QStringLiteral("gearB."));

		if (twoStage) {

			applyGearOptions(g3, tz3, boreCMm, QStringLiteral("gearC."));

			applyGearOptions(g4, tz4, boreCMm, QStringLiteral("gearC."));

		}



		if (!g1.isEmpty()) g1 = QVector<laserapp::SvgShape>{ combineContoursIntoSinglePath(g1) };

		if (!g2.isEmpty()) g2 = QVector<laserapp::SvgShape>{ combineContoursIntoSinglePath(g2) };

		if (twoStage) {

			if (!g3.isEmpty()) g3 = QVector<laserapp::SvgShape>{ combineContoursIntoSinglePath(g3) };

			if (!g4.isEmpty()) g4 = QVector<laserapp::SvgShape>{ combineContoursIntoSinglePath(g4) };

		}

		if (g1.isEmpty() || g2.isEmpty() || (twoStage && (g3.isEmpty() || g4.isEmpty()))) {

			QMessageBox::warning(this, "Apply Gear Animator", "Invalid gear train parameters (check teeth/module/backlash)." );

			return;

		}



		const double cd12Mm = 0.5 * m * double(tz1 + tz2);

		const QPointF c2 = center;

		const QPointF c1 = center + QPointF(-cd12Mm, 0.0);

		appendShapes(g1, c1, newIndices);

		appendShapes(g2, c2, newIndices);



		if (twoStage) {

			const double cd34Mm = 0.5 * m * double(tz3 + tz4);

			const QPointF c3 = center + QPointF(0.0, stage2OffsetY);

			const QPointF c4 = center + QPointF(cd34Mm, stage2OffsetY);

			appendShapes(g3, c3, newIndices);

			appendShapes(g4, c4, newIndices);

		}



		auto gearCenterForSource = [&](int source) -> QPointF {

			switch (source) {

				case 1: return c1;

				case 2: return c2;

				case 3: return twoStage ? (center + QPointF(0.0, stage2OffsetY)) : QPointF(std::numeric_limits<double>::quiet_NaN(), 0.0);

				case 4: return twoStage ? (center + QPointF(0.5 * m * double(tz3 + tz4), stage2OffsetY)) : QPointF(std::numeric_limits<double>::quiet_NaN(), 0.0);

				default: return c2;

			}

		};

		auto teethForSource = [&](int source) -> int {

			switch (source) {

				case 1: return tz1;

				case 2: return tz2;

				case 3: return tz3;

				case 4: return tz4;

				default: return 0;

			}

		};



		for (int i = 0; i < branchCount; ++i) {

			const int source = getInt(QString("train.branch%1.source").arg(i), 2);

			const int drivenTeeth = std::max(0, getInt(QString("train.branch%1.drivenTeeth").arg(i), 0));

			const double angleDeg = getDouble(QString("train.branch%1.angleDeg").arg(i), 0.0);

			if (drivenTeeth <= 0) continue;

			const int sourceTeeth = teethForSource(source);

			if (sourceTeeth <= 0) continue;

			const QPointF src = gearCenterForSource(source);

			if (!std::isfinite(src.x())) continue;



			QVector<laserapp::SvgShape> gb = makeGearShapes(drivenTeeth, m, pa, boreCMm, backlashMm, clearanceMm);

			rotateShapes(gb, angleDeg + 180.0 - halfPitchDeg(drivenTeeth));

			applyGearOptions(gb, drivenTeeth, boreCMm, QStringLiteral("gearC."));

			if (!gb.isEmpty()) gb = QVector<laserapp::SvgShape>{ combineContoursIntoSinglePath(gb) };

			if (gb.isEmpty()) continue;



			const double cd = 0.5 * m * double(sourceTeeth + drivenTeeth);

			const double a = (M_PI / 180.0) * angleDeg;

			const QPointF c = src + QPointF(cd * std::cos(a), cd * std::sin(a));

			appendShapes(gb, c, newIndices);

		}

	} else if (target == GearAnimatorDialog::GeneratorTarget::InternalGearPinion) {

		const double borePm = std::max(0.0, getDouble(QStringLiteral("gearB.boreMm"), 0.0) - kerfMm);

		const double rimMm = std::max(2.5 * m, 0.0);

		QVector<laserapp::SvgShape> pinion = makeGearShapes(z2, m, pa, borePm, backlashMm, clearanceMm);

		applyGearOptions(pinion, z2, borePm, QStringLiteral("gearB."));

		QVector<laserapp::SvgShape> ring = makeInternalGearRingShapes(z1, m, pa, backlashMm, clearanceMm, rimMm);

		if (pinion.isEmpty() || ring.isEmpty()) {

			QMessageBox::warning(this, "Apply Gear Animator", "Invalid internal gear parameters." );

			return;

		}

		// Align ring and pinion like the generator preview.

		rotateShapes(ring, 90.0 - halfPitchDeg(z1));

		rotateShapes(pinion, -90.0);



		if (getBool(QStringLiteral("gearA.holesEnabled"), false)) {

			const int count = std::clamp(getInt(QStringLiteral("gearA.holesCount"), 6), 1, 64);

			const double bcdMm = std::max(0.0, getDouble(QStringLiteral("gearA.holesBcdMm"), 0.0));

			const double diaMm = std::max(0.0, getDouble(QStringLiteral("gearA.holesDiaMm"), 0.0));

			const double rp = 0.5 * m * double(z1);

			const double innerR = std::max(0.1, rp - m);

			const double outerR = rp + (1.25 * m + clearanceMm) + rimMm;

			double boltR = 0.5 * bcdMm;

			if (!(boltR > 1e-6)) {

				boltR = 0.5 * (innerR + outerR);

			}

			double holeR = 0.5 * diaMm;

			if (!(holeR > 1e-6)) {

				holeR = 0.25 * std::max(0.0, outerR - innerR);

			}

			for (int i = 0; i < count; ++i) {

				const double a = (2.0 * M_PI) * (double(i) / double(count));

				laserapp::SvgShape h = makeCircleShape(holeR);

				h.p1 = polarPoint(boltR, a);

				ring.push_back(std::move(h));

			}

		}



		const double rpR = 0.5 * m * double(z1);

		const double rpP = 0.5 * m * double(z2);

		const double cdMm = std::max(0.0, rpR - rpP);

		appendShapes(ring, center, newIndices);

		appendShapes(pinion, center + QPointF(0.0, cdMm), newIndices);

	} else if (target == GearAnimatorDialog::GeneratorTarget::RackPinion ||

			   target == GearAnimatorDialog::GeneratorTarget::WormGear) {

		const int rackPitches = std::max(2, z2);

		const double borePm = std::max(0.0, getDouble(QStringLiteral("gearA.boreMm"), 0.0) - kerfMm);

		QVector<laserapp::SvgShape> pinion = makeGearShapes(z1, m, pa, borePm, backlashMm, clearanceMm);

		rotateShapes(pinion, -halfPitchDeg(z1));

		applyGearOptions(pinion, z1, borePm, QStringLiteral("gearA."));

		if (!pinion.isEmpty()) pinion = QVector<laserapp::SvgShape>{ combineContoursIntoSinglePath(pinion) };



		const double pitch = M_PI * m;

		const double rackLenMm = double(rackPitches) * pitch;

		const double rackHeightMm = std::max(1.0, getDouble(QStringLiteral("rack.heightMm"), 20.0));

		QVector<laserapp::SvgShape> rack = makeRackShapes(rackLenMm, m, pa, backlashMm, clearanceMm, rackHeightMm);

		if (pinion.isEmpty() || rack.isEmpty()) {

			QMessageBox::warning(this, "Apply Gear Animator", "Invalid rack/pinion parameters." );

			return;

		}



		if (getBool(QStringLiteral("rack.holesEnabled"), false)) {

			const int count = std::clamp(getInt(QStringLiteral("rack.holesCount"), 4), 1, 64);

			const double holeDiaMm = std::max(0.0, getDouble(QStringLiteral("rack.holeDiaMm"), 0.0));

			const double edgeMm = std::max(0.0, getDouble(QStringLiteral("rack.edgeOffsetMm"), 0.0));

			const double ded = 1.25 * m + clearanceMm;

			const double baseY = -std::max(ded + 0.1, rackHeightMm);

			const double holeY = baseY + 0.5 * rackHeightMm;

			double xStart = -0.5 * rackLenMm + edgeMm;

			double xEnd = 0.5 * rackLenMm - edgeMm;

			if (count == 1) {

				xStart = 0.0;

				xEnd = 0.0;

			}

			const double step = (count > 1) ? ((xEnd - xStart) / double(count - 1)) : 0.0;

			const double holeR = 0.5 * holeDiaMm;

			for (int i = 0; i < count; ++i) {

				const double x = xStart + double(i) * step;

				laserapp::SvgShape h = makeCircleShape(holeR);

				h.p1 = QPointF(x, holeY);

				rack.push_back(std::move(h));

			}

		}



		const double rp = 0.5 * m * double(z1);

		appendShapes(pinion, center, newIndices);

		appendShapes(rack, center + QPointF(0.0, -rp), newIndices);

	} else if (target == GearAnimatorDialog::GeneratorTarget::Planetary) {

		const int zRing = std::max(12, z1);

		const int zSun = std::clamp(z2, 6, zRing - 6);

		const int zPlanet = std::max(6, (zRing - zSun) / 2);

		const double boreSunMm = std::max(0.0, getDouble(QStringLiteral("gearC.boreMm"), 0.0) - kerfMm);

		const double borePlanetMm = std::max(0.0, getDouble(QStringLiteral("gearB.boreMm"), 0.0) - kerfMm);

		const double rimMm = std::max(2.5 * m, 0.0);



		QVector<laserapp::SvgShape> sun = makeGearShapes(zSun, m, pa, boreSunMm, backlashMm, clearanceMm);

		QVector<laserapp::SvgShape> planet = makeGearShapes(zPlanet, m, pa, borePlanetMm, backlashMm, clearanceMm);

		QVector<laserapp::SvgShape> ring = makeInternalGearRingShapes(zRing, m, pa, backlashMm, clearanceMm, rimMm);

		if (sun.isEmpty() || planet.isEmpty() || ring.isEmpty()) {

			QMessageBox::warning(this, "Apply Gear Animator", "Invalid planetary parameters." );

			return;

		}



		applyGearOptions(sun, zSun, boreSunMm, QStringLiteral("gearC."));

		applyGearOptions(planet, zPlanet, borePlanetMm, QStringLiteral("gearB."));

		// Ring mounting holes use gearA hole settings.

		if (getBool(QStringLiteral("gearA.holesEnabled"), false)) {

			const int count = std::clamp(getInt(QStringLiteral("gearA.holesCount"), 6), 1, 64);

			const double bcdMm = std::max(0.0, getDouble(QStringLiteral("gearA.holesBcdMm"), 0.0));

			const double diaMm = std::max(0.0, getDouble(QStringLiteral("gearA.holesDiaMm"), 0.0));

			const double rp = 0.5 * m * double(zRing);

			const double innerR = std::max(0.1, rp - m);

			const double outerR = rp + (1.25 * m + clearanceMm) + rimMm;

			double boltR = 0.5 * bcdMm;

			if (!(boltR > 1e-6)) {

				boltR = 0.5 * (innerR + outerR);

			}

			double holeR = 0.5 * diaMm;

			if (!(holeR > 1e-6)) {

				holeR = 0.25 * std::max(0.0, outerR - innerR);

			}

			for (int i = 0; i < count; ++i) {

				const double a = (2.0 * M_PI) * (double(i) / double(count));

				laserapp::SvgShape h = makeCircleShape(holeR);

				h.p1 = polarPoint(boltR, a);

				ring.push_back(std::move(h));

			}

		}



		// Align phases and positions like the generator.

		rotateShapes(sun, -halfPitchDeg(zSun));

		rotateShapes(ring, -halfPitchDeg(zRing));

		if (!sun.isEmpty()) sun = QVector<laserapp::SvgShape>{ combineContoursIntoSinglePath(sun) };

		if (!planet.isEmpty()) planet = QVector<laserapp::SvgShape>{ combineContoursIntoSinglePath(planet) };



		const double rpSun = 0.5 * m * double(zSun);

		const double rpPlanet = 0.5 * m * double(zPlanet);

		const double planetOrbit = rpSun + rpPlanet;



		appendShapes(ring, center, newIndices);

		appendShapes(sun, center, newIndices);

		for (int i = 0; i < planetCount; ++i) {

			const double a = (2.0 * M_PI) * (double(i) / double(planetCount));

			const QPointF pc(center.x() + planetOrbit * std::cos(a), center.y() + planetOrbit * std::sin(a));

			QVector<laserapp::SvgShape> planetCopy = planet;

			const double aDeg = a * (180.0 / M_PI);

			const double planetRot = aDeg + 180.0;

			rotateShapes(planetCopy, planetRot);

			appendShapes(planetCopy, pc, newIndices);

		}

	} else if (target == GearAnimatorDialog::GeneratorTarget::Mechanism) {

		const QString kind = payload.value(QStringLiteral("mechanism.kind")).toString();

		if (kind == QStringLiteral("pulleyBelt")) {

			const int pz1 = std::max(4, z1);

			const int pz2 = std::max(4, z2);

			const double bore1Mm = std::max(0.0, getDouble(QStringLiteral("gearA.boreMm"), 0.0) - kerfMm);

			const double bore2Mm = std::max(0.0, getDouble(QStringLiteral("gearB.boreMm"), 0.0) - kerfMm);

			const double rp1 = 0.5 * m * double(pz1);

			const double rp2 = 0.5 * m * double(pz2);

			const double r1 = rp1 + 0.9 * m;

			const double r2 = rp2 + 0.9 * m;

			const double spacingMm = std::max(2.0, 0.5 * m);

			const double cdMm = rp1 + rp2 + spacingMm;

			const QPointF c1 = center + QPointF(-0.5 * cdMm, 0.0);

			const QPointF c2 = center + QPointF(0.5 * cdMm, 0.0);



			QVector<laserapp::SvgShape> pulley1;

			pulley1.push_back(makeCircleShape(r1));

			if (bore1Mm > 1e-6) {

				pulley1.push_back(makeCircleShape(0.5 * bore1Mm));

			}

			QVector<laserapp::SvgShape> pulley2;

			pulley2.push_back(makeCircleShape(r2));

			if (bore2Mm > 1e-6) {

				pulley2.push_back(makeCircleShape(0.5 * bore2Mm));

			}

			appendShapes(pulley1, c1, newIndices);

			appendShapes(pulley2, c2, newIndices);



			// Belt visualization as the two external tangents.

			const QPointF d = c2 - c1;

			const double dist = std::hypot(d.x(), d.y());

			if (dist > std::abs(r1 - r2) + 1e-6) {

				const double phi = std::atan2(d.y(), d.x());

				double arg = (r1 - r2) / dist;

				arg = std::clamp(arg, -1.0, 1.0);

				const double alpha = std::acos(arg);

				const QPointF p1a(c1.x() + r1 * std::cos(phi + alpha), c1.y() + r1 * std::sin(phi + alpha));

				const QPointF p1b(c1.x() + r1 * std::cos(phi - alpha), c1.y() + r1 * std::sin(phi - alpha));

				const QPointF p2a(c2.x() + r2 * std::cos(phi + alpha), c2.y() + r2 * std::sin(phi + alpha));

				const QPointF p2b(c2.x() + r2 * std::cos(phi - alpha), c2.y() + r2 * std::sin(phi - alpha));



				laserapp::SvgShape belt;

				belt.type = laserapp::SvgShapeType::Path;

				belt.style.fillNone = true;

				belt.style.fill = Qt::transparent;

				belt.style.strokeWidth = 0.2;

				belt.path.moveTo(p1a);

				belt.path.lineTo(p2a);

				belt.path.moveTo(p1b);

				belt.path.lineTo(p2b);

				appendShapes(QVector<laserapp::SvgShape>{ belt }, QPointF(0.0, 0.0), newIndices);

			}

		} else if (kind == QStringLiteral("ratchet")) {

			const int driverZ = std::max(6, z1);

			const int ratchetZ = std::max(6, z2);

			const double boreDriverMm = std::max(0.0, getDouble(QStringLiteral("gearA.boreMm"), 0.0) - kerfMm);

			const double boreRatchetMm = std::max(0.0, getDouble(QStringLiteral("gearB.boreMm"), 0.0) - kerfMm);



			QVector<laserapp::SvgShape> driver = makeGearShapes(driverZ, m, pa, boreDriverMm, backlashMm, clearanceMm);

			applyGearOptions(driver, driverZ, boreDriverMm, QStringLiteral("gearA."));

			if (!driver.isEmpty()) driver = QVector<laserapp::SvgShape>{ combineContoursIntoSinglePath(driver) };

			if (!driver.isEmpty()) {

				appendShapes(driver, center, newIndices);

			}



			// Simple ratchet outline (preview-style sawtooth).

			const double rp = 0.5 * m * double(ratchetZ);

			const double ra = rp + 0.9 * m;

			const double rf = std::max(0.1, rp - 1.2 * m);

			QVector<QPointF> pts;

			pts.reserve(ratchetZ * 3);

			const double step = (2.0 * M_PI) / double(ratchetZ);

			for (int i = 0; i < ratchetZ; ++i) {

				const double a0 = step * double(i);

				const double a1 = a0 + 0.55 * step;

				const double a2 = a0 + step;

				pts.push_back(QPointF(ra * std::cos(a0), ra * std::sin(a0)));

				pts.push_back(QPointF(rf * std::cos(a1), rf * std::sin(a1)));

				pts.push_back(QPointF(ra * std::cos(a2), ra * std::sin(a2)));

			}

			QVector<laserapp::SvgShape> ratchet;

			ratchet.push_back(makePolygonShape(pts));

			if (boreRatchetMm > 1e-6) {

				ratchet.push_back(makeCircleShape(0.5 * boreRatchetMm));

			}

			appendShapes(ratchet, center, newIndices);

		} else {

			QMessageBox::warning(this, "Apply Gear Animator", "Unsupported mechanism export (unknown kind)." );

			return;

		}

	}



	if (newIndices.isEmpty()) {

		return;

	}

	pendingReselectIndices_ = newIndices;

	undoStack_.push(new ReplaceDocumentCommand(this, "Apply Gear Animator", before, after));

}


static QPainterPath makeDBorePath(double boreDiameterMm, double flatOffsetMm) {
	QPainterPath p;
	const double r = std::max(0.0, 0.5 * boreDiameterMm);
	if (r <= 1e-6) {
		return p;
	}
	double d = flatOffsetMm;
	if (d <= 1e-9) {
		// Default: small-ish flat. 0 means auto.
		d = 0.85 * r;
	}
	d = std::clamp(d, 0.0, r - 1e-6);
	const double y = std::sqrt(std::max(0.0, r * r - d * d));
	const double theta = std::acos(std::clamp(d / std::max(r, 1e-9), 0.0, 1.0));
	const double startDeg = theta * (180.0 / M_PI);
	const double sweepDeg = 360.0 - 2.0 * startDeg;
	const QRectF rect(-r, -r, 2.0 * r, 2.0 * r);
	p.setFillRule(Qt::WindingFill);
	p.moveTo(d, y);
	p.arcTo(rect, startDeg, sweepDeg);
	p.closeSubpath();
	return p;
}

void MainWindow::applyBoreShapeToGear(

		QVector<laserapp::SvgShape> &shapes,

		double boreDiameterMm,

		BoreShape boreShape,

		double flatOffsetMm) {

	if (boreShape != BoreShape::DFlat) {

		return;

	}

	if (boreDiameterMm <= 1e-6) {

		return;

	}

	for (auto &s : shapes) {

		if (s.type != laserapp::SvgShapeType::Circle) {

			continue;

		}

		if (std::abs(s.p1.x()) > 1e-6 || std::abs(s.p1.y()) > 1e-6) {

			continue;

		}

		laserapp::SvgShape bore;

		bore.type = laserapp::SvgShapeType::Path;

		bore.path = makeDBorePath(boreDiameterMm, flatOffsetMm);

		bore.style.fillNone = true;

		bore.style.fill = Qt::transparent;

		bore.style.strokeWidth = 0.2;

		s = std::move(bore);

		break;

	}

}

void MainWindow::appendGearKeyway(

		QVector<laserapp::SvgShape> &shapes,

		int teeth,

		double moduleMm,

		double boreDiameterMm,

		double clearanceMm,

		double keyWidthMm,

		double keyDepthMm,

		double angleDeg) {

	const double boreR = std::max(0.0, 0.5 * boreDiameterMm);

	if (boreR <= 1e-6) {

		return;

	}

	if (keyWidthMm <= 1e-6 || keyDepthMm <= 1e-6) {

		return;

	}

	teeth = std::clamp(teeth, 6, 2000);

	moduleMm = std::max(0.01, moduleMm);

	clearanceMm = std::clamp(clearanceMm, 0.0, 5.0 * moduleMm);

	const double rp = 0.5 * moduleMm * double(teeth);

	const double rf = std::max(0.1, rp - (1.25 * moduleMm + clearanceMm));

	const double margin = std::max(0.20, 0.10 * moduleMm);

	if (boreR + keyDepthMm > rf - margin) {

		return;

	}

	const double w = std::min(keyWidthMm, 1.999 * boreDiameterMm);

	const double halfW = 0.5 * w;



	QPainterPath p;

	p.setFillRule(Qt::WindingFill);

	p.moveTo(boreR, -halfW);

	p.lineTo(boreR + keyDepthMm, -halfW);

	p.lineTo(boreR + keyDepthMm, halfW);

	p.lineTo(boreR, halfW);

	// Intentionally left open; bore cut completes the notch.



	if (std::abs(angleDeg) > 1e-9) {

		QTransform r;

		r.rotate(angleDeg);

		p = r.map(p);

	}



	laserapp::SvgShape key;

	key.type = laserapp::SvgShapeType::Path;

	key.path = p;

	key.style.fillNone = true;

	key.style.fill = Qt::transparent;

	key.style.strokeWidth = 0.2;

	shapes.push_back(std::move(key));

}

void MainWindow::appendGearHubCircle(

		QVector<laserapp::SvgShape> &shapes,

		int teeth,

		double moduleMm,

		double boreDiameterMm,

		double clearanceMm,

		double hubOuterDiameterMm) {

	teeth = std::clamp(teeth, 6, 2000);

	moduleMm = std::max(0.01, moduleMm);

	clearanceMm = std::clamp(clearanceMm, 0.0, 5.0 * moduleMm);

	const double rp = 0.5 * moduleMm * double(teeth);

	const double rf = std::max(0.1, rp - (1.25 * moduleMm + clearanceMm));

	const double boreR = std::max(0.0, 0.5 * boreDiameterMm);

	const double margin = std::max(0.20, 0.10 * moduleMm);

	double hubR = 0.5 * hubOuterDiameterMm;

	if (hubOuterDiameterMm <= 1e-9) {

		// Auto: a modest hub circle between bore and root.

		hubR = boreR + 2.5 * moduleMm;

	}

	hubR = std::clamp(hubR, boreR + margin, rf - margin);

	if (!(hubR > boreR + margin) || !(hubR < rf - margin)) {

		return;

	}

	shapes.push_back(makeCircleShape(hubR));

}

void MainWindow::appendGearLighteningHoles(

		QVector<laserapp::SvgShape> &shapes,

		int teeth,

		double moduleMm,

		double boreDiameterMm,

		double clearanceMm,

		int holeCount,

		double boltCircleDiameterMm,

		double holeDiameterMm) {

	if (holeCount <= 0) {

		return;

	}

	teeth = std::clamp(teeth, 6, 2000);

	moduleMm = std::max(0.01, moduleMm);

	clearanceMm = std::clamp(clearanceMm, 0.0, 5.0 * moduleMm);

	holeCount = std::clamp(holeCount, 1, 64);



	const double rp = 0.5 * moduleMm * double(teeth);

	const double rf = std::max(0.1, rp - (1.25 * moduleMm + clearanceMm));

	const double boreR = std::max(0.0, 0.5 * boreDiameterMm);



	// Simple autos when caller passes 0.

	double boltR = 0.5 * boltCircleDiameterMm;

	if (!(boltR > 1e-9)) {

		boltR = 0.5 * (boreR + rf);

	}

	double holeR = 0.5 * holeDiameterMm;

	if (!(holeR > 1e-9)) {

		holeR = 0.25 * std::max(0.0, rf - boreR);

	}

	holeR = std::max(0.05, holeR);



	const double margin = 0.25;

	if (rf <= boreR + 2.0 * margin) {

		return;

	}

	if (boltR - holeR <= boreR + margin) {

		return;

	}

	if (boltR + holeR >= rf - margin) {

		return;

	}

	// Hole-to-hole spacing check.

	if (holeCount >= 2) {

		const double chord = 2.0 * boltR * std::sin(M_PI / double(holeCount));

		if (chord <= 2.0 * holeR + margin) {

			return;

		}

	}



	for (int i = 0; i < holeCount; ++i) {

		const double a = (2.0 * M_PI) * (double(i) / double(holeCount));

		laserapp::SvgShape h = makeCircleShape(holeR);

		h.p1 = polarPoint(boltR, a);

		shapes.push_back(std::move(h));

	}

}

QVector<laserapp::SvgShape> MainWindow::makeRackShapes(

		double lengthMm,

		double moduleMm,

		double pressureAngleDeg,

		double backlashMm,

		double clearanceMm,

		double rackHeightMm) const {

	QVector<laserapp::SvgShape> out;

	lengthMm = std::max(1.0, lengthMm);

	moduleMm = std::max(0.01, moduleMm);

	backlashMm = std::clamp(backlashMm, -2.0 * moduleMm, 2.0 * moduleMm);

	clearanceMm = std::clamp(clearanceMm, 0.0, 5.0 * moduleMm);

	rackHeightMm = std::max(1.0, rackHeightMm);

	const double alpha = std::clamp(pressureAngleDeg, 5.0, 35.0) * (M_PI / 180.0);



	const double pitch = M_PI * moduleMm;

	const double add = moduleMm;

	const double ded = 1.25 * moduleMm + clearanceMm;

	const double baseY = -std::max(ded + 0.1, rackHeightMm);



	// Tooth thickness at pitch line (linearized). Reduce by backlash.

	const double toothThickPitch = std::clamp((0.5 * pitch) - backlashMm, 0.01, pitch - 0.01);

	const double halfPitch = 0.5 * pitch;

	const double halfToothPitch = 0.5 * toothThickPitch;

	const double flankDxAdd = add * std::tan(alpha);

	const double flankDxDed = ded * std::tan(alpha);

	// Rack tooth is narrower at the tip and wider at the root.

	const double halfToothTip = std::max(0.01, halfToothPitch - flankDxAdd);

	const double halfToothRoot = halfToothPitch + flankDxDed;



	// Snap the rack to an integer number of pitches for clean geometry.

	const int teeth = std::clamp(int(std::ceil(lengthMm / pitch)), 2, 2000);

	const double totalLen = double(teeth) * pitch;

	const double x0 = -0.5 * totalLen;



	QPainterPath path;

	path.setFillRule(Qt::WindingFill);

	path.moveTo(QPointF(x0, baseY));

	path.lineTo(QPointF(x0, -ded));



	for (int i = 0; i < teeth; ++i) {

		const double cx = x0 + (double(i) + 0.5) * pitch;

		// Root plateau to left root flank start.

		path.lineTo(QPointF(cx - halfToothRoot, -ded));

		// Left flank up to tip.

		path.lineTo(QPointF(cx - halfToothTip, add));

		// Across tip.

		path.lineTo(QPointF(cx + halfToothTip, add));

		// Right flank down to root.

		path.lineTo(QPointF(cx + halfToothRoot, -ded));

		// Root valley to next tooth (tooth gap occupies remaining pitch width).

		path.lineTo(QPointF(cx + halfPitch, -ded));

	}



	const double x1 = x0 + totalLen;

	path.lineTo(QPointF(x1, -ded));

	path.lineTo(QPointF(x1, baseY));

	path.closeSubpath();



	laserapp::SvgShape s;

	s.type = laserapp::SvgShapeType::Path;

	s.path = path;

	s.style.fillNone = true;

	s.style.fill = Qt::transparent;

	s.style.strokeWidth = 0.2;

	out.push_back(std::move(s));

	return out;

}

void MainWindow::showLayerShapeDialog(int layerIndex) {

	QDialog dlg(this);

	dlg.setWindowTitle(QStringLiteral("Add Shapes to Layer %1").arg(layerIndex + 1));

	QVBoxLayout *layout = new QVBoxLayout(&dlg);



	auto *shapeTypeCombo = new QComboBox(&dlg);

	shapeTypeCombo->addItem(QStringLiteral("Star"), 0);

	shapeTypeCombo->addItem(QStringLiteral("Heart"), 1);

	shapeTypeCombo->addItem(QStringLiteral("Circle"), 2);

	shapeTypeCombo->addItem(QStringLiteral("Square"), 3);

	shapeTypeCombo->addItem(QStringLiteral("Triangle"), 4);

	layout->addWidget(new QLabel(QStringLiteral("Shape type:"), &dlg));

	layout->addWidget(shapeTypeCombo);



	auto *sizeSpin = new QDoubleSpinBox(&dlg);

	sizeSpin->setRange(1.0, 50.0);

	sizeSpin->setDecimals(2);

	sizeSpin->setValue(10.0);

	sizeSpin->setSuffix(" mm");

	layout->addWidget(new QLabel(QStringLiteral("Size:"), &dlg));

	layout->addWidget(sizeSpin);



	auto *countSpin = new QSpinBox(&dlg);

	countSpin->setRange(1, 20);

	countSpin->setValue(1);

	layout->addWidget(new QLabel(QStringLiteral("Count:"), &dlg));

	layout->addWidget(countSpin);



	auto *positionCombo = new QComboBox(&dlg);

	positionCombo->addItem(QStringLiteral("Random"), 0);

	positionCombo->addItem(QStringLiteral("Grid"), 1);

	positionCombo->addItem(QStringLiteral("Circle"), 2);

	layout->addWidget(new QLabel(QStringLiteral("Position:"), &dlg));

	layout->addWidget(positionCombo);



	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);

	layout->addWidget(buttons);



	connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);

	connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);



	if (dlg.exec() == QDialog::Accepted) {

		// Store shape information for this layer

		QSettings settings;

		const QString keyBase = QStringLiteral("Generators/Ornament/Layer") + QString::number(layerIndex) + QStringLiteral("/");



		settings.setValue(keyBase + QStringLiteral("shapeType"), shapeTypeCombo->currentIndex());

		settings.setValue(keyBase + QStringLiteral("shapeSize"), sizeSpin->value());

		settings.setValue(keyBase + QStringLiteral("shapeCount"), countSpin->value());

		settings.setValue(keyBase + QStringLiteral("shapePosition"), positionCombo->currentIndex());



		QMessageBox::information(this, QStringLiteral("Shapes Added"),

			QStringLiteral("Shapes have been added to layer %1. They will be included when you generate the ornament.").arg(layerIndex + 1));

	}

}


void MainWindow::positionGeneratorDialog(QWidget *w) {

	if (!w) {

		return;

	}

	// Place generator dialogs beside the main window so the canvas/preview remains visible.

	w->ensurePolished();

	w->adjustSize();



	QRect mw = frameGeometry();

	QScreen *screen = this->screen();

	if (!screen) {

		screen = QGuiApplication::primaryScreen();

	}

	const QRect avail = screen ? screen->availableGeometry() : QRect(0, 0, 1920, 1080);



	const int margin = 12;

	const int yOffset = 48;

	QPoint pos(mw.right() + margin, mw.top() + yOffset);

	// Prefer right side; if not enough room, try left side.

	if (pos.x() + w->width() > avail.right() - margin) {

		pos.setX(mw.left() - margin - w->width());

	}

	// Clamp into the available screen region.

	auto clampInt = [&](int v, int lo, int hi) -> int {

		if (hi < lo) return lo;

		return std::clamp(v, lo, hi);

	};

	pos.setX(clampInt(pos.x(), avail.left() + margin, avail.right() - w->width() - margin));

	pos.setY(clampInt(pos.y(), avail.top() + margin, avail.bottom() - w->height() - margin));

	w->move(pos);

}

double MainWindow::mmPerDocumentUnit() const {

	return (documentUnits_ == DocumentUnits::Inches) ? 25.4 : 1.0;

}

double MainWindow::halfPitchDeg(int teeth) {
	teeth = std::max(1, teeth);
	return 180.0 / double(teeth);
}

void MainWindow::generateOrnamentShapes(bool sendToMachine) {

	QSettings settings;

	const QString keyBase = QStringLiteral("Generators/Ornament/");



	const int typeIndex = settings.value(keyBase + QStringLiteral("type"), 0).toInt();

	const double width = settings.value(keyBase + QStringLiteral("widthMm"), 60.0).toDouble();

	const double height = settings.value(keyBase + QStringLiteral("heightMm"), 80.0).toDouble();

	const double holeDiameter = settings.value(keyBase + QStringLiteral("holeMm"), 4.0).toDouble();

	const double holeInset = settings.value(keyBase + QStringLiteral("holeInsetFromTopMm"), 5.0).toDouble();

	const double kerf = settings.value(keyBase + QStringLiteral("kerfMm"), 0.10).toDouble();

	const int layerCount = settings.value(keyBase + QStringLiteral("layers"), 1).toInt();



	laserapp::SvgDocument before = *structuredDoc_;

	laserapp::SvgDocument after = makeGeneratorBaseDocument();

	const QVector<int> layers = ensureGeneratorLayers(after, layerCount, QStringLiteral("Ornament"));

	const QRectF wa = workAreaRect();



	QVector<int> newIndices;



	for (int layerIdx = 0; layerIdx < layers.size(); ++layerIdx) {

		const int actualLayerIdx = layers[layerIdx];

		const QColor c = after.layers[actualLayerIdx].color;

		const double holeAdj = std::max(0.0, holeDiameter - kerf);



		// Generate base ornament shape

		QVector<laserapp::SvgShape> shapes = makeOrnamentShapes(typeIndex, width, height, holeAdj, holeInset);



		// Apply layer-specific modifications

		const int layerType = settings.value(keyBase + QStringLiteral("layer") + QString::number(layerIdx) + QStringLiteral("type"), 1).toInt();

		const double borderWidth = settings.value(keyBase + QStringLiteral("layer") + QString::number(layerIdx) + QStringLiteral("borderWidth"), 4.0).toDouble();



		// Process shapes based on layer type

		QVector<laserapp::SvgShape> processedShapes;

		

		if (layerType == 0) {

			// Filled: Keep original shapes (tree outline + hole) as-is

			processedShapes = shapes;

		} else if (layerType == 1 && borderWidth > 0.01) {

			// Border Only: Create offset border rings, skip holes

			using namespace Clipper2Lib;

			static constexpr double kScale = 1000.0;

			auto mmToI = [&](double v) -> int64_t { return (int64_t)std::llround(v * kScale); };

			auto iToMm = [&](int64_t v) -> double { return double(v) / kScale; };

			

			for (const auto &shape : shapes) {

				// Skip holes for border-only ornaments

				if (shape.type == laserapp::SvgShapeType::Circle) {

					continue;

				}

				

				Paths64 paths;

				if (shape.type == laserapp::SvgShapeType::Polygon && !shape.points.isEmpty()) {

					Path64 path;

					for (const auto &pt : shape.points) {

						QPointF transformed = pt + shape.translate;

						path.push_back(Point64(mmToI(transformed.x()), mmToI(transformed.y())));

					}

					paths.push_back(path);

				}

				

				if (!paths.empty()) {

					// Create outer and inner offsets

					const double halfBorder = borderWidth * 0.5;

					Paths64 outer = InflatePaths(paths, mmToI(halfBorder), JoinType::Round, EndType::Polygon);

					Paths64 inner = InflatePaths(paths, -mmToI(halfBorder), JoinType::Round, EndType::Polygon);

					

					// Union the outers and difference with inners to create border ring

					Paths64 outerUnion = Union(outer, FillRule::NonZero);

					Paths64 borderPaths = Difference(outerUnion, inner, FillRule::NonZero);

					

					// Convert back to shapes

					for (const auto &borderPath : borderPaths) {

						if (borderPath.size() < 3) continue;

						QVector<QPointF> pts;

						pts.reserve(int(borderPath.size()));

						for (const auto &pt : borderPath) {

							pts.push_back(QPointF(iToMm(pt.x), iToMm(pt.y)));

						}

						laserapp::SvgShape borderShape;

						borderShape.type = laserapp::SvgShapeType::Polygon;

						borderShape.points = pts;

						borderShape.style = shape.style;

						processedShapes.push_back(borderShape);

					}

				}

			}

		}

		shapes = processedShapes;



		// Center the shapes

		QPainterPath pp;

		for (const auto &s : shapes) {

			if (s.type == laserapp::SvgShapeType::Polygon) {

				if (s.points.isEmpty()) continue;

				QPainterPath p;

				p.moveTo(s.points[0]);

				for (int i = 1; i < s.points.size(); ++i) p.lineTo(s.points[i]);

				p.closeSubpath();

				pp.addPath(p.translated(s.translate));

			} else if (s.type == laserapp::SvgShapeType::Circle) {

				const double r = s.rect.width();

				pp.addEllipse(s.p1 + s.translate, r, r);

			} else if (s.type == laserapp::SvgShapeType::Path) {

				pp.addPath(QTransform::fromTranslate(s.translate.x(), s.translate.y()).map(s.path));

			}

		}



		const QRectF b = pp.boundingRect();

		

		// Calculate offset position for each layer - spread them horizontally

		const double spacing = width + 10.0; // width + 10mm gap between layers

		const double offsetX = (layerIdx - (layers.size() - 1) / 2.0) * spacing;

		const QPointF layerCenter(wa.center().x() + offsetX, wa.center().y());

		const QPointF delta = b.isNull() ? layerCenter : QPointF(layerCenter.x() - b.center().x(), layerCenter.y() - b.center().y());



		for (auto &s : shapes) {

			s.layerIndex = actualLayerIdx;

			// Simple outline style for all shapes

			s.style.fill = Qt::transparent;

			s.style.fillNone = true;

			s.style.stroke = c;

			s.style.strokeWidth = 0.1; // Thin line for visibility

			s.translate += delta;

			newIndices.push_back(after.shapes.size());

			after.shapes.push_back(std::move(s));

		}

	}



	pendingReselectIndices_.clear(); // Don't auto-select generated shapes

	undoStack_.push(new ReplaceDocumentCommand(this, "Generate Ornament", before, after));



	if (sendToMachine) {

		// Send directly to machine

		enqueueCurrentDocumentAsGrblJob(true);

	}

}

// ============================================================
// QR Code & Barcode helper functions (extracted from main.cpp)
// ============================================================

static double srgbToLinear(double c) {

	if (c <= 0.04045) return c / 12.92;

	return std::pow((c + 0.055) / 1.055, 2.4);

}

static double relativeLuminance(const QColor &c) {

	const double r = srgbToLinear(c.redF());

	const double g = srgbToLinear(c.greenF());

	const double b = srgbToLinear(c.blueF());

	return 0.2126 * r + 0.7152 * g + 0.0722 * b;

}

static double contrastRatio(const QColor &a, const QColor &b) {

	const double la = relativeLuminance(a);

	const double lb = relativeLuminance(b);

	const double l1 = std::max(la, lb);

	const double l2 = std::min(la, lb);

	return (l1 + 0.05) / (l2 + 0.05);

}

QColor MainWindow::generatorBestInkOnWindow(std::initializer_list<QColor> options) const {

	const QPalette pal = qApp ? qApp->palette() : palette();

	const QColor bg = pal.color(QPalette::Window);

	QColor best;

	double bestScore = -1.0;

	for (const QColor &c0 : options) {

		if (!c0.isValid()) continue;

		QColor c = c0;

		c.setAlpha(255);

		const double score = contrastRatio(c, bg);

		if (score > bestScore) {

			bestScore = score;

			best = c;

		}

	}

	if (best.isValid()) return best;

	return generatorNeutral(0.88);

}

static QVector<int> qrAlignmentPatternPositions(int version) {

	if (version <= 1) return {};

	const int size = version * 4 + 17;

	const int numAlign = version / 7 + 2;

	const int step = (version * 8 + numAlign * 3 + 5) / (numAlign * 4 - 4) * 2;

	QVector<int> result;

	result.reserve(numAlign);

	for (int i = 0, pos = size - 7; i < numAlign - 1; ++i, pos -= step) {

		result.prepend(pos);

	}

	result.prepend(6);

	return result;

}

static QVector<QVector<bool>> qrBuildFunctionMask(int version) {

	const int size = version * 4 + 17;

	QVector<QVector<bool>> isFunction(size, QVector<bool>(size, false));



	auto setFunc = [&](int x, int y) {

		if (x < 0 || y < 0 || x >= size || y >= size) return;

		isFunction[y][x] = true;

	};



	// Timing patterns.

	for (int i = 0; i < size; ++i) {

		setFunc(6, i);

		setFunc(i, 6);

	}



	// Finder patterns (with separators), centers at (3,3), (size-4,3), (3,size-4).

	auto addFinder = [&](int cx, int cy) {

		for (int dy = -4; dy <= 4; ++dy) {

			for (int dx = -4; dx <= 4; ++dx) {

				setFunc(cx + dx, cy + dy);

			}

		}

	};

	addFinder(3, 3);

	addFinder(size - 4, 3);

	addFinder(3, size - 4);



	// Alignment patterns.

	const QVector<int> alignPos = qrAlignmentPatternPositions(version);

	for (int i = 0; i < alignPos.size(); ++i) {

		for (int j = 0; j < alignPos.size(); ++j) {

			if ((i == 0 && j == 0) || (i == 0 && j == alignPos.size() - 1) || (i == alignPos.size() - 1 && j == 0)) {

				continue; // skip finder corners

			}

			const int cx = alignPos[i];

			const int cy = alignPos[j];

			for (int dy = -2; dy <= 2; ++dy) {

				for (int dx = -2; dx <= 2; ++dx) {

					setFunc(cx + dx, cy + dy);

				}

			}

		}

	}



	// Format bits areas (both copies) + dark module.

	for (int i = 0; i <= 5; ++i) setFunc(8, i);

	setFunc(8, 7);

	setFunc(8, 8);

	setFunc(7, 8);

	for (int i = 9; i < 15; ++i) setFunc(14 - i, 8);

	for (int i = 0; i < 8; ++i) setFunc(size - 1 - i, 8);

	for (int i = 8; i < 15; ++i) setFunc(8, size - 15 + i);

	setFunc(8, size - 8); // always dark



	// Version info areas.

	if (version >= 7) {

		for (int i = 0; i < 18; ++i) {

			const int a = size - 11 + (i % 3);

			const int b = i / 3;

			setFunc(a, b);

			setFunc(b, a);

		}

	}



	return isFunction;

}

bool MainWindow::generateQrMatrix(const QString &text, QrEccLevel ecc, int minVersion, int maxVersion, bool boostEcl, QVector<QVector<bool>> &outMatrix, QVector<QVector<bool>> *outFunctionMask, int *outVersion, int *outMask, QString *outEccUsed, QString &outError) {

	using qrcodegen::QrCode;

	using qrcodegen::QrSegment;



	QrCode::Ecc ecl = QrCode::Ecc::MEDIUM;

	switch (ecc) {

		case QrEccLevel::L: ecl = QrCode::Ecc::LOW; break;

		case QrEccLevel::M: ecl = QrCode::Ecc::MEDIUM; break;

		case QrEccLevel::Q: ecl = QrCode::Ecc::QUARTILE; break;

		case QrEccLevel::H: ecl = QrCode::Ecc::HIGH; break;

	}



	auto eccToStr = [&](QrCode::Ecc e) -> QString {

		switch (e) {

			case QrCode::Ecc::LOW: return QStringLiteral("L");

			case QrCode::Ecc::MEDIUM: return QStringLiteral("M");

			case QrCode::Ecc::QUARTILE: return QStringLiteral("Q");

			case QrCode::Ecc::HIGH: return QStringLiteral("H");

		}

		return QStringLiteral("M");

	};



	try {

		QByteArray utf8 = text.toUtf8();

		std::vector<QrSegment> segs;

		segs.reserve(2);

		if (!utf8.isEmpty()) {

			std::vector<std::uint8_t> bytes;

			bytes.reserve(static_cast<size_t>(utf8.size()));

			for (int i = 0; i < utf8.size(); ++i) bytes.push_back(static_cast<std::uint8_t>(utf8[i]));

			segs.push_back(QrSegment::makeEci(26)); // UTF-8

			segs.push_back(QrSegment::makeBytes(bytes));

		}



		const int minV = qBound(QrCode::MIN_VERSION, minVersion, QrCode::MAX_VERSION);

		const int maxV = qBound(QrCode::MIN_VERSION, maxVersion, QrCode::MAX_VERSION);

		const QrCode qr = QrCode::encodeSegments(segs, ecl, qMin(minV, maxV), qMax(minV, maxV), -1, boostEcl);

		const int size = qr.getSize();

		outMatrix = QVector<QVector<bool>>(size, QVector<bool>(size, false));

		for (int y = 0; y < size; ++y) {

			for (int x = 0; x < size; ++x) {

				outMatrix[y][x] = qr.getModule(x, y);

			}

		}



		if (outFunctionMask) {

			*outFunctionMask = qrBuildFunctionMask(qr.getVersion());

		}

		if (outVersion) *outVersion = qr.getVersion();

		if (outMask) *outMask = qr.getMask();

		if (outEccUsed) *outEccUsed = eccToStr(qr.getErrorCorrectionLevel());

		return true;

	} catch (const qrcodegen::data_too_long &e) {

		outError = QString("QR: content too long (%1). Try shorter content or lower error correction.").arg(QString::fromUtf8(e.what()));

		return false;

	} catch (const std::exception &e) {

		outError = QString("QR: generation failed (%1)." ).arg(QString::fromUtf8(e.what()));

		return false;

	}

}

static int barcodeChecksumMod10(const QVector<int> &digits, bool upcA) {

	// digits excludes the check digit.

	int sum = 0;

	const int n = digits.size();

	for (int i = 0; i < n; ++i) {

		int d = digits[i];

		// For EAN-13 and UPC-A, weighting is 3 for even positions from the right (excluding check).

		// Implementation: walk from left; compute parity based on distance from right.

		int posFromRight = (n - 1 - i);

		bool times3 = (posFromRight % 2) == 0; // rightmost payload digit is *3

		if (upcA) {

			// UPC-A uses same weighting pattern.

		}

		sum += d * (times3 ? 3 : 1);

	}

	int mod = sum % 10;

	return (10 - mod) % 10;

}

static bool encodeEanUpcBits(int typeIndex, const QString &raw, QString &outBits, QString &outHuman, QString &outErr) {

	// typeIndex: 2=EAN-13, 3=UPC-A (matches UI).

	QString digitsOnly;

	for (QChar ch : raw) {

		if (ch.isDigit()) digitsOnly.push_back(ch);

		else if (!ch.isSpace()) {

			outErr = QStringLiteral("Barcode: only digits are supported for EAN/UPC.");

			return false;

		}

	}



	const bool upc = (typeIndex == 3);

	const int need = upc ? 12 : 13;

	const int payload = need - 1;

	if (digitsOnly.size() != payload && digitsOnly.size() != need) {

		outErr = QString("Barcode: expected %1 digits (or %2 without check digit).").arg(need).arg(payload);

		return false;

	}



	QVector<int> digits;

	digits.reserve(need);

	for (QChar ch : digitsOnly) digits.push_back(ch.digitValue());



	if (digitsOnly.size() == payload) {

		int check = barcodeChecksumMod10(digits, upc);

		digits.push_back(check);

	} else {

		QVector<int> payloadDigits = digits;

		payloadDigits.removeLast();

		int expected = barcodeChecksumMod10(payloadDigits, upc);

		if (expected != digits.last()) {

			outErr = QString("Barcode: invalid check digit (expected %1)." ).arg(expected);

			return false;

		}

	}



	// Tables from the QR/Barcode specs; values are standardized.

	static const char *L[10] = {

		"0001101","0011001","0010011","0111101","0100011","0110001","0101111","0111011","0110111","0001011"

	};

	static const char *G[10] = {

		"0100111","0110011","0011011","0100001","0011101","0111001","0000101","0010001","0001001","0010111"

	};

	static const char *R[10] = {

		"1110010","1100110","1101100","1000010","1011100","1001110","1010000","1000100","1001000","1110100"

	};

	static const char *parity[10] = {

		"LLLLLL","LLGLGG","LLGGLG","LLGGGL","LGLLGG","LGGLLG","LGGGLL","LGLGLG","LGLGGL","LGGLGL"

	};



	outBits.clear();

	outBits.reserve(128);

	outBits += "101"; // start guard



	if (upc) {

		// UPC-A: digits[0..11], left uses L, right uses R.

		for (int i = 0; i < 6; ++i) outBits += L[digits[i]];

		outBits += "01010";

		for (int i = 6; i < 12; ++i) outBits += R[digits[i]];

		outBits += "101";

		outHuman = QString();

		for (int d : digits) outHuman += QChar('0' + d);

		return true;

	}



	// EAN-13: first digit controls parity of digits[1..6].

	const int first = digits[0];

	const char *p = parity[first];

	for (int i = 0; i < 6; ++i) {

		int d = digits[i + 1];

		outBits += (p[i] == 'G') ? G[d] : L[d];

	}

	outBits += "01010";

	for (int i = 7; i < 13; ++i) outBits += R[digits[i]];

	outBits += "101";

	outHuman = QString();

	for (int d : digits) outHuman += QChar('0' + d);

	return true;

}

static bool encodeCode39Bits(const QString &raw, QString &outBits, QString &outHuman, QString &outErr) {

	// Code 39 (a.k.a. Code 3 of 9). Encodes a limited charset in variable length.

	// Implementation uses narrow=1 module and wide=3 modules with an inter-character gap of 1 module.

	QString text = raw.trimmed().toUpper();

	if (text.isEmpty()) {

		outErr = QStringLiteral("Code 39: content is empty.");

		return false;

	}

	if (text.contains('*')) {

		outErr = QStringLiteral("Code 39: '*' is reserved for start/stop and cannot appear in content.");

		return false;

	}



	struct Pattern { QChar ch; const char *pat; };

	// Pattern is 9 elements starting with bar; each char is 'n' or 'w'.

	static const Pattern patterns[] = {

		{'0', "nnnwwnwnn"},

		{'1', "wnnwnnnnw"},

		{'2', "nnwwnnnnw"},

		{'3', "wnwwnnnnn"},

		{'4', "nnnwwnnnw"},

		{'5', "wnnwwnnnn"},

		{'6', "nnwwwnnnn"},

		{'7', "nnnwnnwnw"},

		{'8', "wnnwnnwnn"},

		{'9', "nnwwnnwnn"},

		{'A', "wnnnnwnnw"},

		{'B', "nnwnnwnnw"},

		{'C', "wnwnnwnnn"},

		{'D', "nnnnwwnnw"},

		{'E', "wnnnwwnnn"},

		{'F', "nnwnwwnnn"},

		{'G', "nnnnnwwnw"},

		{'H', "wnnnnwwnn"},

		{'I', "nnwnnwwnn"},

		{'J', "nnnnwwwnn"},

		{'K', "wnnnnnnww"},

		{'L', "nnwnnnnww"},

		{'M', "wnwnnnnwn"},

		{'N', "nnnnwnnww"},

		{'O', "wnnnwnnwn"},

		{'P', "nnwnwnnwn"},

		{'Q', "nnnnnnwww"},

		{'R', "wnnnnnwwn"},

		{'S', "nnwnnnwwn"},

		{'T', "nnnnwnwwn"},

		{'U', "wwnnnnnnw"},

		{'V', "nwwnnnnnw"},

		{'W', "wwwnnnnnn"},

		{'X', "nwnnwnnnw"},

		{'Y', "wwnnwnnnn"},

		{'Z', "nwwnwnnnn"},

		{'-', "nwnnnnwnw"},

		{'.', "wwnnnnwnn"},

		{' ', "nwwnnnwnn"},

		{'$', "nwnwnwnnn"},

		{'/', "nwnwnnnwn"},

		{'+', "nwnnnwnwn"},

		{'%', "nnnwnwnwn"},

		{'*', "nwnnwnwnn"},

	};



	auto findPat = [&](QChar ch) -> const char* {

		for (const auto &p : patterns) {

			if (p.ch == ch) return p.pat;

		}

		return nullptr;

	};



	QString payload = QStringLiteral("*") + text + QStringLiteral("*");



	outBits.clear();

	outBits.reserve(payload.size() * 16);

	auto appendRun = [&](bool bar, int w) {

		outBits.append(QString(w, bar ? QLatin1Char('1') : QLatin1Char('0')));

	};



	for (int idx = 0; idx < payload.size(); ++idx) {

		const QChar ch = payload[idx];

		const char *pat = findPat(ch);

		if (!pat) {

			outErr = QString("Code 39: unsupported character '%1'.").arg(ch);

			return false;

		}

		for (int i = 0; i < 9; ++i) {

			const bool isBar = (i % 2) == 0;

			const int w = (pat[i] == 'w') ? 3 : 1;

			appendRun(isBar, w);

		}

		if (idx + 1 < payload.size()) {

			appendRun(false, 1); // inter-character gap (narrow space)

		}

	}



	outHuman = text;

	return true;

}

bool MainWindow::encodeBarcodeBits(int typeIndex, const QString &raw, QString &outBits, QString &outHuman, QString &outErr) {

	// typeIndex matches UI: 0=Code128 (placeholder), 1=Code39, 2=EAN-13, 3=UPC-A

	if (typeIndex == 1) {

		return encodeCode39Bits(raw, outBits, outHuman, outErr);

	}

	if (typeIndex == 2 || typeIndex == 3) {

		return encodeEanUpcBits(typeIndex, raw, outBits, outHuman, outErr);

	}

	outErr = QStringLiteral("This barcode type is not implemented yet in this build.");

	return false;

}

void MainWindow::generateQrCode() {

	if (!ensureStructuredForGenerator(QStringLiteral("Generate QR Code"))) {

		return;

	}



	QSettings settings;

	const QString keyBase = QStringLiteral("Generators/QRCode/");



	QDialog dlg(this);

	dlg.setWindowTitle(QStringLiteral("≡ƒÄ» Generate QR Code"));

	dlg.setMinimumWidth(450);

	QVBoxLayout *outer = nullptr;

	auto *form = createEnhancedGeneratorForm(dlg, &outer);



	// Live preview (on-canvas): debounce updates while the dialog is open.

	auto *previewTimer = new QTimer(&dlg);

	previewTimer->setSingleShot(true);



	// Header with icon and description

	auto *headerLayout = new QHBoxLayout();

	auto *iconLabel = new QLabel("≡ƒô▒", &dlg);

	iconLabel->setStyleSheet("font-size: 24px; margin-right: 10px;");

	headerLayout->addWidget(iconLabel);



	auto *headerText = new QLabel("Create QR codes for URLs, text, or contact information", &dlg);

	headerText->setStyleSheet("font-size: 14px; color: #cccccc; font-weight: normal;");

	headerText->setWordWrap(true);

	headerLayout->addWidget(headerText, 1);

	headerLayout->addStretch();

	outer->insertLayout(0, headerLayout);



	// Content section

	auto *contentGroup = new QGroupBox("QR Code Content", &dlg);

	auto *contentLayout = new QVBoxLayout(contentGroup);



	auto *textEdit = new QLineEdit(&dlg);

	textEdit->setText(settings.value(keyBase + "text", "https://example.com").toString());

	textEdit->setPlaceholderText("Enter text, URL, or contact information");

	contentLayout->addWidget(new QLabel("Content:"));

	contentLayout->addWidget(textEdit);



	form->addRow(contentGroup);



	// Size section with slider

	auto *sizeGroup = new QGroupBox("Size Settings", &dlg);

	auto *sizeLayout = new QVBoxLayout(sizeGroup);



	auto *sizeSpin = new QDoubleSpinBox(&dlg);

	sizeSpin->setRange(5.0, 500.0);

	sizeSpin->setDecimals(1);

	sizeSpin->setSuffix(" mm");

	sizeSpin->setValue(settings.value(keyBase + "sizeMm", 30.0).toDouble());



	auto *sizeWidget = createSliderSpinBox(sizeSpin, 5.0, 500.0, 5.0);

	sizeLayout->addWidget(new QLabel("QR Code Size (excluding quiet zone):"));

	sizeLayout->addWidget(sizeWidget);



	form->addRow(sizeGroup);



	// Error correction

	auto *errorGroup = new QGroupBox("Error Correction", &dlg);

	auto *errorLayout = new QVBoxLayout(errorGroup);



	auto *errorCombo = new QComboBox(&dlg);

	errorCombo->addItem("Low (7%)", 0);

	errorCombo->addItem("Medium (15%)", 1);

	errorCombo->addItem("Quartile (25%)", 2);

	errorCombo->addItem("High (30%)", 3);

	errorCombo->setCurrentIndex(settings.value(keyBase + "errorCorrection", 1).toInt());

	errorCombo->setToolTip("Higher error correction allows the QR code to be scanned even if partially damaged");

	errorLayout->addWidget(new QLabel("Error Correction Level:"));

	errorLayout->addWidget(errorCombo);



	form->addRow(errorGroup);



	// Options

	auto *optionsGroup = new QGroupBox("Options", &dlg);

	auto *optionsLayout = new QVBoxLayout(optionsGroup);



	auto *verModeCombo = new QComboBox(&dlg);

	verModeCombo->addItem(QStringLiteral("Auto version (smallest that fits)"), 0);

	verModeCombo->addItem(QStringLiteral("Fixed version (consistent symbol size)"), 1);

	verModeCombo->setCurrentIndex(qMax(0, verModeCombo->findData(settings.value(keyBase + "versionMode", 0).toInt())));

	verModeCombo->setToolTip(QStringLiteral("Auto chooses the smallest version that fits. Fixed forces an exact version and errors if the content doesn't fit."));

	optionsLayout->addWidget(new QLabel(QStringLiteral("Version mode:")));

	optionsLayout->addWidget(verModeCombo);



	auto *fixedVerSpin = new QSpinBox(&dlg);

	fixedVerSpin->setRange(1, 40);

	fixedVerSpin->setValue(qBound(1, settings.value(keyBase + "fixedVersion", 5).toInt(), 40));

	fixedVerSpin->setToolTip(QStringLiteral("QR Version (1..40). Larger versions hold more data but produce a denser symbol."));

	optionsLayout->addWidget(new QLabel(QStringLiteral("Fixed version:")));

	optionsLayout->addWidget(fixedVerSpin);



	auto *quietSpin = new QSpinBox(&dlg);

	quietSpin->setRange(0, 10);

	quietSpin->setSuffix(QStringLiteral(" modules"));

	quietSpin->setValue(settings.value(keyBase + "quietModules", 4).toInt());

	quietSpin->setToolTip("Quiet zone width. The QR spec recommends 4 modules.");

	optionsLayout->addWidget(new QLabel("Quiet zone:"));

	optionsLayout->addWidget(quietSpin);



	auto *invertCheck = new QCheckBox("Invert (draw light modules)", &dlg);

	invertCheck->setChecked(settings.value(keyBase + "invert", false).toBool());

	invertCheck->setToolTip("When enabled, the generator draws the inverse of the QR matrix. Useful for negative engraves.");

	optionsLayout->addWidget(invertCheck);



	auto *outlineCheck = new QCheckBox("Add quiet-zone outline (non-output)", &dlg);

	outlineCheck->setChecked(settings.value(keyBase + "outline", true).toBool());

	outlineCheck->setToolTip("Adds a thin outline around the full symbol including quiet zone to help alignment.");

	optionsLayout->addWidget(outlineCheck);



	auto *shapeLabel = new QLabel("Module shape:", &dlg);

	optionsLayout->addWidget(shapeLabel);

	auto *shapeCombo = new QComboBox(&dlg);

	shapeCombo->addItem("Square (best scanning)", 0);

	shapeCombo->addItem("Rounded square", 3);

	shapeCombo->addItem("Circle", 1);

	shapeCombo->addItem("Star", 2);

	shapeCombo->setCurrentIndex(qMax(0, shapeCombo->findData(settings.value(keyBase + "moduleShape", 0).toInt())));

	shapeCombo->setToolTip("Stylized modules can reduce scan reliability; square/rounded square are recommended.");

	optionsLayout->addWidget(shapeCombo);



	auto *padSpin = new QDoubleSpinBox(&dlg);

	padSpin->setRange(0.0, 25.0);

	padSpin->setDecimals(0);

	padSpin->setSuffix("%");

	padSpin->setValue(settings.value(keyBase + "modulePadPct", 0.0).toDouble());

	padSpin->setToolTip("Adds spacing by shrinking each module. Can improve aesthetics; too much may hurt scanning.");

	auto *padLabel = new QLabel("Module spacing:", &dlg);

	auto *padWidget = createSliderSpinBox(padSpin, 0.0, 25.0, 5.0);

	optionsLayout->addWidget(padLabel);

	optionsLayout->addWidget(padWidget);



	auto *stylizeDataOnlyCheck = new QCheckBox("Stylize data modules only (keep finder patterns square)", &dlg);

	stylizeDataOnlyCheck->setChecked(settings.value(keyBase + "stylizeDataOnly", true).toBool());

	stylizeDataOnlyCheck->setToolTip("Improves scan reliability when using circles/stars/rounded modules or spacing.");

	optionsLayout->addWidget(stylizeDataOnlyCheck);



	auto *qrInfoLabel = new QLabel(&dlg);

	qrInfoLabel->setStyleSheet("color: #aaaaaa; font-size: 12px;");

	qrInfoLabel->setText(QStringLiteral("Version: -"));

	optionsLayout->addWidget(qrInfoLabel);



	auto *roundSpin = new QDoubleSpinBox(&dlg);

	roundSpin->setRange(0.0, 45.0);

	roundSpin->setDecimals(0);

	roundSpin->setSuffix("%");

	roundSpin->setValue(settings.value(keyBase + "cornerRadiusPct", 20.0).toDouble());

	roundSpin->setToolTip("Corner radius as a percentage of module size. Higher values add more rounding.");

	auto *roundLabel = new QLabel("Corner roundness:", &dlg);

	auto *roundWidget = createSliderSpinBox(roundSpin, 0.0, 45.0, 5.0);

	optionsLayout->addWidget(roundLabel);

	optionsLayout->addWidget(roundWidget);



	auto updateRoundedUi = [&]() {

		const int ms = shapeCombo->currentData().toInt();

		const bool show = (ms == 3);

		roundLabel->setVisible(show);

		roundWidget->setVisible(show);

		const bool stylizeHasEffect = (ms != 0) || (padSpin->value() > 0.0);

		stylizeDataOnlyCheck->setEnabled(stylizeHasEffect);

	};



	auto updateVersionUi = [&]() {

		const bool fixed = (verModeCombo->currentData().toInt() == 1);

		fixedVerSpin->setEnabled(fixed);

	};

	QObject::connect(verModeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), &dlg, [&](int) { updateVersionUi(); });

	QObject::connect(shapeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), &dlg, [&](int) { updateRoundedUi(); });

	QObject::connect(padSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, [&](double) { updateRoundedUi(); });

	updateRoundedUi();

	updateVersionUi();



	const QString previewIdFill = QStringLiteral("qrcode_fill");

	const QString previewIdOutline = QStringLiteral("qrcode_outline");



	auto clearQrCanvasPreview = [&]() {

		if (!preview_) return;

		preview_->clearExternalPreview(&dlg, previewIdFill);

		preview_->clearExternalPreview(&dlg, previewIdOutline);

	};



	auto renderQrCanvasPreview = [&]() {

		if (!preview_) return;



		QVector<QVector<bool>> matrix;

		QVector<QVector<bool>> functionMask;

		QString err;

		int qrVersion = 0;

		int qrMask = 0;

		QString eccUsed;

			const int verMode = verModeCombo->currentData().toInt();

			const int minV = (verMode == 1) ? fixedVerSpin->value() : 1;

			const int maxV = (verMode == 1) ? fixedVerSpin->value() : 40;

		QrEccLevel ecc = QrEccLevel::M;

		switch (errorCombo->currentIndex()) {

			case 0: ecc = QrEccLevel::L; break;

			case 1: ecc = QrEccLevel::M; break;

			case 2: ecc = QrEccLevel::Q; break;

			case 3: ecc = QrEccLevel::H; break;

			default: ecc = QrEccLevel::M; break;

		}

			if (!generateQrMatrix(textEdit->text(), ecc, minV, maxV, true, matrix, &functionMask, &qrVersion, &qrMask, &eccUsed, err)) {

			clearQrCanvasPreview();

			qrInfoLabel->setText(QStringLiteral("Version: -"));

			return;

		}

		qrInfoLabel->setText(QString("Version %1 (%2├ù%2), mask %3, ECC %4").arg(qrVersion).arg(matrix.size()).arg(qrMask).arg(eccUsed));



		const int n = matrix.size();

		const int quiet = qMax(0, quietSpin->value());

		const double codeSizeMm = sizeSpin->value();

		const double moduleMm = codeSizeMm / std::max(1, n);

		const double totalSizeMm = (n + 2 * quiet) * moduleMm;

		const QRectF wa = preview_ ? preview_->workAreaRect() : workAreaRect();

		double x0 = wa.left() + (wa.width() - totalSizeMm) * 0.5;

		double y0 = wa.top() + (wa.height() - totalSizeMm) * 0.5;

		if (x0 < wa.left()) x0 = wa.left();

		if (y0 < wa.top()) y0 = wa.top();



		const bool invert = invertCheck->isChecked();

		const bool stylizeDataOnly = stylizeDataOnlyCheck->isChecked();

		auto cell = [&](int rr, int cc) -> bool {

			const bool v = matrix[rr][cc];

			return invert ? !v : v;

		};



		const int moduleShape = shapeCombo->currentData().toInt();

		const double cornerRadiusPct = qBound(0.0, roundSpin->value(), 45.0);

		const double cornerRadiusMm = (moduleShape == 3) ? (moduleMm * (cornerRadiusPct / 100.0)) : 0.0;

		const double padPct = qBound(0.0, padSpin->value(), 25.0);

		const double padMm = moduleMm * (padPct / 100.0);



		QPainterPath acc;

		for (int r = 0; r < n; ++r) {

			for (int c = 0; c < n; ++c) {

				if (!cell(r, c)) continue;

				const bool isFunc = (r >= 0 && c >= 0 && r < functionMask.size() && c < functionMask[r].size()) ? functionMask[r][c] : false;

				const int shapeHere = (stylizeDataOnly && isFunc) ? 0 : moduleShape;

				const double padHere = (stylizeDataOnly && isFunc) ? 0.0 : padMm;

				const double w = qMax(0.0, moduleMm - 2.0 * padHere);

				const double x = x0 + (c + quiet) * moduleMm + padHere;

				const double y = y0 + (r + quiet) * moduleMm + padHere;

				if (w <= 1e-9) continue;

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

						poly.push_back(QPointF(center.x() + rr2 * std::cos(ang), center.y() + rr2 * std::sin(ang)));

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



		preview_->setExternalPreview(&dlg, previewIdFill, QVector<QPainterPath>{acc}, QVector<QColor>{QColor(0, 200, 220)}, true);



		if (outlineCheck->isChecked()) {

			QPainterPath out;

			out.addRect(QRectF(x0, y0, totalSizeMm, totalSizeMm));

			preview_->setExternalPreview(&dlg, previewIdOutline, QVector<QPainterPath>{out}, QVector<QColor>{QColor(180, 180, 180)}, false);

		} else {

			preview_->clearExternalPreview(&dlg, previewIdOutline);

		}

	};



	auto schedulePreview = [&]() {

		previewTimer->start(120);

	};

	QObject::connect(previewTimer, &QTimer::timeout, &dlg, [&]() { renderQrCanvasPreview(); });

	QObject::connect(textEdit, &QLineEdit::textChanged, &dlg, [&](const QString &) { schedulePreview(); });

	QObject::connect(errorCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), &dlg, [&](int) { schedulePreview(); });

	QObject::connect(invertCheck, &QCheckBox::toggled, &dlg, [&](bool) { schedulePreview(); });

	QObject::connect(outlineCheck, &QCheckBox::toggled, &dlg, [&](bool) { schedulePreview(); });

	QObject::connect(shapeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), &dlg, [&](int) { schedulePreview(); });

	QObject::connect(roundSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, [&](double) { schedulePreview(); });

	QObject::connect(sizeSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, [&](double) { schedulePreview(); });

	QObject::connect(quietSpin, QOverload<int>::of(&QSpinBox::valueChanged), &dlg, [&](int) { schedulePreview(); });

	QObject::connect(padSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, [&](double) { schedulePreview(); });

	QObject::connect(stylizeDataOnlyCheck, &QCheckBox::toggled, &dlg, [&](bool) { schedulePreview(); });

	QObject::connect(verModeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), &dlg, [&](int) { schedulePreview(); });

	QObject::connect(fixedVerSpin, QOverload<int>::of(&QSpinBox::valueChanged), &dlg, [&](int) { schedulePreview(); });

	QObject::connect(&dlg, &QDialog::finished, &dlg, [&](int) { clearQrCanvasPreview(); });



	// Initial on-canvas preview

	schedulePreview();



	form->addRow(optionsGroup);



	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);

	buttons->button(QDialogButtonBox::Ok)->setText("Generate QR Code");

	buttons->button(QDialogButtonBox::Ok)->setIcon(QIcon(":/icons/qr-code.png"));

	outer->addWidget(buttons);



	QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);

	QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);



	positionGeneratorDialog(&dlg);



	if (dlg.exec() == QDialog::Accepted) {

		// Ensure the overlay doesn't linger when committing the real shapes.

		clearQrCanvasPreview();

		settings.setValue(keyBase + "quietModules", quietSpin->value());

		settings.setValue(keyBase + "text", textEdit->text());

		settings.setValue(keyBase + "sizeMm", sizeSpin->value());

		settings.setValue(keyBase + "errorCorrection", errorCombo->currentIndex());

		settings.setValue(keyBase + "versionMode", verModeCombo->currentData().toInt());

		settings.setValue(keyBase + "fixedVersion", fixedVerSpin->value());

		settings.setValue(keyBase + "invert", invertCheck->isChecked());

		settings.setValue(keyBase + "outline", outlineCheck->isChecked());

		settings.setValue(keyBase + "moduleShape", shapeCombo->currentData().toInt());

		settings.setValue(keyBase + "modulePadPct", padSpin->value());

		settings.setValue(keyBase + "stylizeDataOnly", stylizeDataOnlyCheck->isChecked());

		settings.setValue(keyBase + "cornerRadiusPct", roundSpin->value());



		QVector<QVector<bool>> matrix;

		QVector<QVector<bool>> functionMask;

		QString err;

		int qrVersion = 0;

		int qrMask = 0;

		QString eccUsed;

		const int verMode = verModeCombo->currentData().toInt();

		const int minV = (verMode == 1) ? fixedVerSpin->value() : 1;

		const int maxV = (verMode == 1) ? fixedVerSpin->value() : 40;

		QrEccLevel ecc = QrEccLevel::M;

		switch (errorCombo->currentIndex()) {

			case 0: ecc = QrEccLevel::L; break;

			case 1: ecc = QrEccLevel::M; break;

			case 2: ecc = QrEccLevel::Q; break;

			case 3: ecc = QrEccLevel::H; break;

			default: ecc = QrEccLevel::M; break;

		}

		if (!generateQrMatrix(textEdit->text(), ecc, minV, maxV, true, matrix, &functionMask, &qrVersion, &qrMask, &eccUsed, err)) {

			QMessageBox::warning(this, "QR Code Generation", err);

			return;

		}



		laserapp::SvgDocument before = *structuredDoc_;

		laserapp::SvgDocument after = *structuredDoc_;

		const int baseLayer = (activeLayerIndex_ >= 0 && activeLayerIndex_ < after.layers.size()) ? activeLayerIndex_ : 0;

		const QColor qrInk = generatorBestInkOnWindow({

			generatorAccent(0, 0.0),

			(qApp ? qApp->palette().color(QPalette::Text) : palette().color(QPalette::Text)),

			generatorNeutral(0.92)

		});

		const int layerIdx = ensureTraceLayerInDoc(after, baseLayer, QStringLiteral("QR Code"), qrInk);

		after.layers[layerIdx].opType = laserapp::LayerOperationType::Engrave;

		// IMPORTANT: Engrave Fill can be extremely expensive for many small rectangles

		// (it hatches each closed shape). Default to Line so the app stays responsive.

		after.layers[layerIdx].engraveMode = laserapp::EngraveMode::Line;

		// Keep the palette-derived layer color from `ensureTraceLayerInDoc()`.



		const int n = matrix.size();

		const int quiet = qMax(0, quietSpin->value());

		// Interpret the UI size as the code size (excluding quiet zone) so the

		// generated QR matches the requested dimensions.

		const double codeSizeMm = sizeSpin->value();

		const double moduleMm = codeSizeMm / std::max(1, n);

		const double totalSizeMm = (n + 2 * quiet) * moduleMm;

		const QRectF wa = preview_ ? preview_->workAreaRect() : workAreaRect();

		double x0 = wa.left() + (wa.width() - totalSizeMm) * 0.5;

		double y0 = wa.top() + (wa.height() - totalSizeMm) * 0.5;

		if (x0 < wa.left()) x0 = wa.left();

		if (y0 < wa.top()) y0 = wa.top();



		const bool invert = invertCheck->isChecked();

		const bool stylizeDataOnly = stylizeDataOnlyCheck->isChecked();

		auto cell = [&](int rr, int cc) -> bool {

			const bool v = matrix[rr][cc];

			return invert ? !v : v;

		};



		const int moduleShape = shapeCombo->currentData().toInt();

		const double cornerRadiusPct = qBound(0.0, roundSpin->value(), 45.0);

		const double cornerRadiusMm = (moduleShape == 3) ? (moduleMm * (cornerRadiusPct / 100.0)) : 0.0;

		const double padPct = qBound(0.0, padSpin->value(), 25.0);

		const double padMm = moduleMm * (padPct / 100.0);

		int added = 0;

		if (moduleShape == 0 && padMm <= 1e-9) {

			// Square: use run-length encoding for fewer shapes.

			for (int r = 0; r < n; ++r) {

				int c = 0;

				while (c < n) {

					while (c < n && !cell(r, c)) {

						c++;

					}

					if (c >= n) break;

					const int c0 = c;

					while (c < n && cell(r, c)) {

						c++;

					}

					const int run = c - c0;

					laserapp::SvgShape s;

					s.type = laserapp::SvgShapeType::Rect;

					s.layerIndex = layerIdx;

					s.rect = QRectF(

						x0 + (c0 + quiet) * moduleMm,

						y0 + (r + quiet) * moduleMm,

						run * moduleMm,

						moduleMm);

					s.style.stroke = after.layers[layerIdx].color;

					s.style.strokeWidth = 0.0;

					s.style.fillNone = false;

					s.style.fill = after.layers[layerIdx].color;

					after.shapes.push_back(s);

					added++;

				}

			}

		} else {

			// Per-module shapes (modern styles + spacing + safe "stylize data only").

			for (int r = 0; r < n; ++r) {

				for (int c = 0; c < n; ++c) {

					if (!cell(r, c)) continue;

					const bool isFunc = (r >= 0 && c >= 0 && r < functionMask.size() && c < functionMask[r].size()) ? functionMask[r][c] : false;

					const int shapeHere = (stylizeDataOnly && isFunc) ? 0 : moduleShape;

					const double padHere = (stylizeDataOnly && isFunc) ? 0.0 : padMm;

					const double w = qMax(0.0, moduleMm - 2.0 * padHere);

					if (w <= 1e-9) continue;

					const double x = x0 + (c + quiet) * moduleMm + padHere;

					const double y = y0 + (r + quiet) * moduleMm + padHere;

					const QPointF center(x + w * 0.5, y + w * 0.5);



					laserapp::SvgShape s;

					s.layerIndex = layerIdx;

					s.style.stroke = after.layers[layerIdx].color;

					s.style.strokeWidth = 0.0;

					s.style.fillNone = false;

					s.style.fill = after.layers[layerIdx].color;



					if (shapeHere == 1) {

						s.type = laserapp::SvgShapeType::Circle;

						s.p1 = center;

						s.rect = QRectF(0, 0, w * 0.5, 0.0); // circle radius stored in rect.width()

					} else if (shapeHere == 2) {

						// Star (5-point).

						s.type = laserapp::SvgShapeType::Polygon;

						const double outerR = w * 0.5;

						const double innerR = outerR * 0.45;

						QVector<QPointF> pts;

						pts.reserve(10);

						for (int i = 0; i < 10; ++i) {

							const double ang = -M_PI_2 + (double(i) * M_PI / 5.0);

							const double rr = (i % 2 == 0) ? outerR : innerR;

							pts.push_back(QPointF(center.x() + rr * std::cos(ang), center.y() + rr * std::sin(ang)));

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



					after.shapes.push_back(s);

					added++;

				}

			}

		}



		if (outlineCheck->isChecked()) {

			laserapp::SvgShape o;

			o.type = laserapp::SvgShapeType::Rect;

			o.layerIndex = layerIdx;

			o.outputEnabled = false;

			o.rect = QRectF(x0, y0, totalSizeMm, totalSizeMm);

			o.style.fillNone = true;

			o.style.stroke = generatorNeutral(0.65);

			o.style.strokeWidth = 0.2;

			o.style.strokeStyle = Qt::DashLine;

			after.shapes.push_back(o);

		}



		if (added == 0) {

			QMessageBox::warning(this, "QR Code Generation", "QR code produced no modules.");

			return;

		}



		undoStack_.push(new ReplaceDocumentCommand(this, "Generate QR Code", before, after));

		statusBar()->showMessage(QString("Generated QR code (%1 modules).")

						 .arg(matrix.size()), 2500);

	}

}

void MainWindow::generateBarcode(int presetTypeIndex) {

	// Barcode type indices used by this dialog (keep stable for presets)

	constexpr int kBarcodeType_Code128 = 0;

	constexpr int kBarcodeType_Code39 = 1;

	constexpr int kBarcodeType_Ean13 = 2;

	constexpr int kBarcodeType_UpcA = 3;

	constexpr int kBarcodeType_DataMatrix = 4;

	constexpr int kBarcodeType_Aztec = 5;

	constexpr int kBarcodeType_MicroQr = 6;



	if (!ensureStructuredForGenerator(QStringLiteral("Generate Barcode"))) {

		return;

	}



	QSettings settings;

	const QString keyBase = QStringLiteral("Generators/Barcode/");



	QDialog dlg(this);

	dlg.setWindowTitle(QStringLiteral("≡ƒôè Generate Barcode"));

	dlg.setMinimumWidth(450);

	QVBoxLayout *outer = nullptr;

	auto *form = createEnhancedGeneratorForm(dlg, &outer);



	// Live preview (on-canvas): debounce updates while the dialog is open.

	auto *previewTimer = new QTimer(&dlg);

	previewTimer->setSingleShot(true);



	// Header with icon and description

	auto *headerLayout = new QHBoxLayout();

	auto *iconLabel = new QLabel("≡ƒÅ╖∩╕Å", &dlg);

	iconLabel->setStyleSheet("font-size: 24px; margin-right: 10px;");

	headerLayout->addWidget(iconLabel);



	auto *headerText = new QLabel("Create barcodes for product codes, inventory, or identification", &dlg);

	headerText->setStyleSheet("font-size: 14px; color: #cccccc; font-weight: normal;");

	headerText->setWordWrap(true);

	headerLayout->addWidget(headerText, 1);

	headerLayout->addStretch();

	outer->insertLayout(0, headerLayout);



	// Content section

	auto *contentGroup = new QGroupBox("Barcode Content", &dlg);

	auto *contentLayout = new QVBoxLayout(contentGroup);



	auto *textEdit = new QLineEdit(&dlg);

	textEdit->setText(settings.value(keyBase + "text", "12345").toString());

	textEdit->setPlaceholderText("Enter numbers or text for barcode");

	contentLayout->addWidget(new QLabel("Content:"));

	contentLayout->addWidget(textEdit);



	form->addRow(contentGroup);



	// Type section

	auto *typeGroup = new QGroupBox("Barcode Type", &dlg);

	auto *typeLayout = new QVBoxLayout(typeGroup);



	auto *typeCombo = new QComboBox(&dlg);

	typeCombo->addItem("Code 128 (alphanumeric)", 0);

	typeCombo->addItem("Code 39 (alphanumeric)", 1);

	typeCombo->addItem("EAN-13 (13 digits)", 2);

	typeCombo->addItem("UPC-A (12 digits)", 3);

	typeCombo->addItem("Data Matrix (ECC200)", 4);

	typeCombo->addItem("Aztec", 5);

	typeCombo->addItem("Micro QR", 6);

	{

		int initialType = settings.value(keyBase + "type", 0).toInt();

		if (presetTypeIndex >= 0) {

			initialType = presetTypeIndex;

		}

		if (initialType < 0 || initialType >= typeCombo->count()) {

			initialType = 0;

		}

		typeCombo->setCurrentIndex(initialType);

	}

	typeCombo->setToolTip("Different barcode types support different character sets and lengths");

	typeLayout->addWidget(new QLabel("Barcode Type:"));

	typeLayout->addWidget(typeCombo);



	form->addRow(typeGroup);



	// Size section with slider

	auto *sizeGroup = new QGroupBox("Size Settings", &dlg);

	auto *sizeLayout = new QVBoxLayout(sizeGroup);



	auto *widthSpin = new QDoubleSpinBox(&dlg);

	widthSpin->setRange(10.0, 500.0);

	widthSpin->setDecimals(1);

	widthSpin->setSuffix(" mm");

	widthSpin->setValue(settings.value(keyBase + "widthMm", 50.0).toDouble());



	auto *widthWidget = createSliderSpinBox(widthSpin, 10.0, 500.0, 10.0);

	sizeLayout->addWidget(new QLabel("Barcode Width (bars only):"));

	sizeLayout->addWidget(widthWidget);



	auto *heightSpin = new QDoubleSpinBox(&dlg);

	heightSpin->setRange(5.0, 200.0);

	heightSpin->setDecimals(1);

	heightSpin->setSuffix(" mm");

	heightSpin->setValue(settings.value(keyBase + "heightMm", 25.0).toDouble());



	auto *heightWidget = createSliderSpinBox(heightSpin, 5.0, 200.0, 5.0);

	sizeLayout->addWidget(new QLabel("Barcode Height:"));

	sizeLayout->addWidget(heightWidget);



	form->addRow(sizeGroup);



	// Options section

	auto *optionsGroup = new QGroupBox("Display Options", &dlg);

	auto *optionsLayout = new QVBoxLayout(optionsGroup);



	auto *showTextCheck = new QCheckBox("Show human-readable text below barcode", &dlg);

	showTextCheck->setChecked(settings.value(keyBase + "showText", true).toBool());

	optionsLayout->addWidget(showTextCheck);



	auto *addQuietCheck = new QCheckBox("Add quiet zones (recommended for scanning)", &dlg);

	addQuietCheck->setChecked(settings.value(keyBase + "addQuiet", true).toBool());

	optionsLayout->addWidget(addQuietCheck);



	const QString previewIdBars = QStringLiteral("barcode_bars");

	const QString previewIdOutline = QStringLiteral("barcode_outline");



	auto clearBarcodeCanvasPreview = [&]() {

		if (!preview_) return;

		preview_->clearExternalPreview(&dlg, previewIdBars);

		preview_->clearExternalPreview(&dlg, previewIdOutline);

	};



	auto renderBarcodeCanvasPreview = [&]() {

		if (!preview_) return;



		const bool addQuiet = addQuietCheck->isChecked();

		const int quietModules = addQuiet ? 10 : 0;

		const double reqWidthMm = widthSpin->value();

		const double reqHeightMm = heightSpin->value();

		const int type = typeCombo->currentIndex();



		QPainterPath barsLocal;

		double totalWidthMm = 0.0;

		double totalHeightMm = 0.0;

		double quietXmm = 0.0;

		double quietYmm = 0.0;

		double unitXmm = 0.0;

		double unitYmm = 0.0;



		if (type == kBarcodeType_Code39 || type == kBarcodeType_Ean13 || type == kBarcodeType_UpcA) {

			QString bits, human, err;

			if (!encodeBarcodeBits(type, textEdit->text(), bits, human, err) || bits.isEmpty()) {

				clearBarcodeCanvasPreview();

				return;

			}



			unitXmm = reqWidthMm / std::max(1, static_cast<int>(bits.size()));

			unitYmm = 1.0;

			quietXmm = quietModules * unitXmm;

			quietYmm = 0.0;

			totalWidthMm = reqWidthMm + 2.0 * quietXmm;

			totalHeightMm = reqHeightMm;



			int i = 0;

			while (i < bits.size()) {

				if (bits[i] != '1') {

					i++;

					continue;

				}

				int j = i;

				while (j < bits.size() && bits[j] == '1') j++;

				const int run = j - i;

				barsLocal.addRect(QRectF(quietXmm + i * unitXmm, 0.0, run * unitXmm, reqHeightMm));

				i = j;

			}

		} else {

#ifdef LASERAPP_USE_ZINT

			int symbology = 0;

			bool isMatrix = false;

			switch (type) {

				case kBarcodeType_Code128: symbology = BARCODE_CODE128; isMatrix = false; break;

				case kBarcodeType_DataMatrix: symbology = BARCODE_DATAMATRIX; isMatrix = true; break;

				case kBarcodeType_Aztec: symbology = BARCODE_AZTEC; isMatrix = true; break;

				case kBarcodeType_MicroQr: symbology = BARCODE_MICROQR; isMatrix = true; break;

				default:

					clearBarcodeCanvasPreview();

					return;

			}



			ZintVectorResult zv;

			QString err;

			if (!zintEncodeToVectorRects(symbology, textEdit->text(), false, zv, err)) {

				clearBarcodeCanvasPreview();

				return;

			}



			if (zv.rects.isEmpty() || zv.logicalSize.width() <= 0.0 || zv.logicalSize.height() <= 0.0) {

				clearBarcodeCanvasPreview();

				return;

			}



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

				barsLocal.addRect(QRectF(

					quietXmm + r.x() * unitXmm,

					quietYmm + r.y() * unitYmm,

					r.width() * unitXmm,

					r.height() * unitYmm));

			}

#else

			clearBarcodeCanvasPreview();

			return;

#endif

		}



		if (barsLocal.isEmpty() || totalWidthMm <= 0.0 || totalHeightMm <= 0.0) {

			clearBarcodeCanvasPreview();

			return;

		}

		const QRectF wa = preview_ ? preview_->workAreaRect() : workAreaRect();

		double x0 = wa.left() + (wa.width() - totalWidthMm) * 0.5;

		double y0 = wa.top() + (wa.height() - totalHeightMm) * 0.5;

		if (x0 < wa.left()) x0 = wa.left();

		if (y0 < wa.top()) y0 = wa.top();



		QPainterPath bars = barsLocal;

		bars.translate(x0, y0);

		preview_->setExternalPreview(&dlg, previewIdBars, QVector<QPainterPath>{bars}, QVector<QColor>{QColor(0, 200, 220)}, true);



		QPainterPath out;

		out.addRect(QRectF(x0, y0, totalWidthMm, totalHeightMm));

		preview_->setExternalPreview(&dlg, previewIdOutline, QVector<QPainterPath>{out}, QVector<QColor>{QColor(180, 180, 180)}, false);

	};



	auto schedulePreview = [&]() {

		previewTimer->start(120);

	};

	QObject::connect(previewTimer, &QTimer::timeout, &dlg, [&]() { renderBarcodeCanvasPreview(); });

	QObject::connect(textEdit, &QLineEdit::textChanged, &dlg, [&](const QString &) { schedulePreview(); });

	QObject::connect(typeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), &dlg, [&](int) { schedulePreview(); });

	QObject::connect(widthSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, [&](double) { schedulePreview(); });

	QObject::connect(heightSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, [&](double) { schedulePreview(); });

	QObject::connect(addQuietCheck, &QCheckBox::toggled, &dlg, [&](bool) { schedulePreview(); });

	QObject::connect(&dlg, &QDialog::finished, &dlg, [&](int) { clearBarcodeCanvasPreview(); });



	// Initial on-canvas preview

	schedulePreview();



	form->addRow(optionsGroup);



	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);

	buttons->button(QDialogButtonBox::Ok)->setText("Generate Barcode");

	buttons->button(QDialogButtonBox::Ok)->setIcon(QIcon(":/icons/barcode.png"));

	outer->addWidget(buttons);



	QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);

	QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);



	positionGeneratorDialog(&dlg);



	if (dlg.exec() == QDialog::Accepted) {

		// Ensure the overlay doesn't linger when committing the real shapes.

		clearBarcodeCanvasPreview();

		settings.setValue(keyBase + "text", textEdit->text());

		settings.setValue(keyBase + "type", typeCombo->currentIndex());

		settings.setValue(keyBase + "widthMm", widthSpin->value());

		settings.setValue(keyBase + "heightMm", heightSpin->value());

		settings.setValue(keyBase + "showText", showTextCheck->isChecked());

		settings.setValue(keyBase + "addQuiet", addQuietCheck->isChecked());



		const int type = typeCombo->currentIndex();

		QString bits, human, err;

#ifdef LASERAPP_USE_ZINT

		ZintVectorResult zv;

#endif

		bool useZint = false;

		bool isMatrix = false;

		int symbology = 0;

#ifdef LASERAPP_USE_ZINT

		if (type == kBarcodeType_Code128) {

			useZint = true;

			isMatrix = false;

			symbology = BARCODE_CODE128;

		} else if (type == kBarcodeType_DataMatrix) {

			useZint = true;

			isMatrix = true;

			symbology = BARCODE_DATAMATRIX;

		} else if (type == kBarcodeType_Aztec) {

			useZint = true;

			isMatrix = true;

			symbology = BARCODE_AZTEC;

		} else if (type == kBarcodeType_MicroQr) {

			useZint = true;

			isMatrix = true;

			symbology = BARCODE_MICROQR;

		}

#endif



		if (useZint) {

#ifdef LASERAPP_USE_ZINT

			if (!zintEncodeToVectorRects(symbology, textEdit->text(), false, zv, err)) {

				QMessageBox::warning(this, "Barcode Generation", err);

				return;

			}

			human = textEdit->text().trimmed();

#endif

		} else {

			if (!encodeBarcodeBits(type, textEdit->text(), bits, human, err)) {

				QMessageBox::warning(this, "Barcode Generation", err);

				return;

			}

			if ((type == kBarcodeType_Ean13 || type == kBarcodeType_UpcA) && bits.size() != 95) {

				QMessageBox::warning(this, "Barcode Generation", "Internal error: EAN/UPC bitstream length is not 95.");

				return;

			}

		}



		laserapp::SvgDocument before = *structuredDoc_;

		laserapp::SvgDocument after = *structuredDoc_;

		const int baseLayer = (activeLayerIndex_ >= 0 && activeLayerIndex_ < after.layers.size()) ? activeLayerIndex_ : 0;

		const QColor barsInk = generatorBestInkOnWindow({

			generatorAccent(0, 0.0),

			(qApp ? qApp->palette().color(QPalette::Text) : palette().color(QPalette::Text)),

			generatorNeutral(0.92)

		});

		const int barsLayer = ensureTraceLayerInDoc(after, baseLayer, QStringLiteral("Barcode"), barsInk);

		after.layers[barsLayer].opType = laserapp::LayerOperationType::Engrave;

		// Same rationale as QR: avoid hatch fill over many rectangles.

		after.layers[barsLayer].engraveMode = laserapp::EngraveMode::Line;

		// Keep the palette-derived layer color from `ensureTraceLayerInDoc()`.



		int textLayer = -1;

		if (showTextCheck->isChecked()) {

			textLayer = ensureTraceLayerInDoc(after, baseLayer, QStringLiteral("Barcode Text"), generatorNeutral(0.68));

			after.layers[textLayer].opType = laserapp::LayerOperationType::Label;

			after.layers[textLayer].engraveMode = laserapp::EngraveMode::Line;

			// Keep the palette-derived layer color from `ensureTraceLayerInDoc()`.

		}



		const int quietModules = addQuietCheck->isChecked() ? 10 : 0;

		const double reqWidthMm = widthSpin->value();

		const double reqHeightMm = heightSpin->value();



		double unitXmm = 0.0;

		double unitYmm = 0.0;

		double quietXmm = 0.0;

		double quietYmm = 0.0;

		double totalWidthMm = 0.0;

		double totalHeightMm = 0.0;



		if (useZint) {

#ifdef LASERAPP_USE_ZINT

			if (zv.logicalSize.width() <= 0.0 || zv.logicalSize.height() <= 0.0) {

				QMessageBox::warning(this, "Barcode Generation", "Internal error: invalid symbol geometry.");

				return;

			}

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

#endif

		} else {

			unitXmm = reqWidthMm / std::max(1, static_cast<int>(bits.size()));

			unitYmm = 1.0;

			quietXmm = quietModules * unitXmm;

			quietYmm = 0.0;

			totalWidthMm = reqWidthMm + 2.0 * quietXmm;

			totalHeightMm = reqHeightMm;

		}



		const double textMarginMm = (showTextCheck->isChecked() ? 3.0 : 0.0);

		const double textHeightMm = (showTextCheck->isChecked() ? 6.0 : 0.0);

		const double totalHeightWithTextMm = totalHeightMm + textMarginMm + textHeightMm;

		const QRectF wa = preview_ ? preview_->workAreaRect() : workAreaRect();

		double x0 = wa.left() + (wa.width() - totalWidthMm) * 0.5;

		double y0 = wa.top() + (wa.height() - totalHeightWithTextMm) * 0.5;

		if (x0 < wa.left()) x0 = wa.left();

		if (y0 < wa.top()) y0 = wa.top();



		int addedBars = 0;

		if (useZint) {

#ifdef LASERAPP_USE_ZINT

			for (const QRectF &r : zv.rects) {

				laserapp::SvgShape s;

				s.type = laserapp::SvgShapeType::Rect;

				s.layerIndex = barsLayer;

				s.rect = QRectF(

					x0 + quietXmm + r.x() * unitXmm,

					y0 + quietYmm + r.y() * unitYmm,

					r.width() * unitXmm,

					r.height() * unitYmm);

				s.style.stroke = after.layers[barsLayer].color;

				s.style.strokeWidth = 0.0;

				s.style.fillNone = false;

				s.style.fill = after.layers[barsLayer].color;

				after.shapes.push_back(s);

				addedBars++;

			}

#endif

		} else {

			int i = 0;

			while (i < bits.size()) {

				if (bits[i] != '1') {

					i++;

					continue;

				}

				int j = i;

				while (j < bits.size() && bits[j] == '1') j++;

				const int run = j - i;

				laserapp::SvgShape s;

				s.type = laserapp::SvgShapeType::Rect;

				s.layerIndex = barsLayer;

				s.rect = QRectF(

					x0 + quietXmm + i * unitXmm,

					y0,

					run * unitXmm,

					reqHeightMm);

				s.style.stroke = after.layers[barsLayer].color;

				s.style.strokeWidth = 0.0;

				s.style.fillNone = false;

				s.style.fill = after.layers[barsLayer].color;

				after.shapes.push_back(s);

				addedBars++;

				i = j;

			}

		}



		if (showTextCheck->isChecked() && textLayer >= 0) {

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

			QMessageBox::warning(this, "Barcode Generation", "Barcode produced no bars.");

			return;

		}



		undoStack_.push(new ReplaceDocumentCommand(this, "Generate Barcode", before, after));

		statusBar()->showMessage(QString("Generated %1 (%2)")

						 .arg(typeCombo->currentText())

						 .arg(human), 2500);

	}

}

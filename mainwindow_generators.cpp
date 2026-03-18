// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "mainwindow.h"
#include "svg_structured.h"
#include "main_helpers.h"
#include "gear_animator_dialog.h"
#include "gear_accessories.h"
#include "blueprint_types.h"
#include "generator_panel_widget.h"
#include "third_party/qrcodegen/qrcodegen.hpp"
#ifdef LASERAPP_USE_QT_QML
#  include "js_generator_dialog.h"
#endif

#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QStandardPaths>
#include <cmath>
#include <algorithm>
#include <random>

// ─────────────────────────────────────────────────────────────────────────────
//  JS Script Generator
// ─────────────────────────────────────────────────────────────────────────────
#ifdef LASERAPP_USE_QT_QML
void MainWindow::onJsGenerator()
{
    auto *dlg = new laserapp::JsGeneratorDialog(this);
    connect(dlg, &laserapp::JsGeneratorDialog::shapesGenerated,
            this, [this](const QVector<laserapp::SvgShape> &shapes) {
        if (shapes.isEmpty()) return;
        ensureStructuredForGenerator();
        laserapp::SvgDocument before = *structuredDoc_;
        laserapp::SvgDocument newDoc = before;
        const int layerIdx = qBound(0, activeLayerIndex_, int(newDoc.layers.size()) - 1);
        for (auto s : shapes) {
            s.layerIndex = layerIdx;
            newDoc.shapes.push_back(s);
        }
        undoStack_.push(new ReplaceDocumentCommand(this, tr("Script Generator"), before, newDoc));
    });
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->show();
}
#endif

// ─────────────────────────────────────────────────────────────────────────────
//  Blueprint marketplace — installed generator discovery
// ─────────────────────────────────────────────────────────────────────────────

void MainWindow::loadInstalledBlueprints()
{
	if (!generatorPanel_) return;

	// Installed blueprints live in AppDataLocation/generators/
	const QString genDir = QStandardPaths::writableLocation(
		QStandardPaths::AppDataLocation) + QStringLiteral("/generators/");

	QDir dir(genDir);
	if (!dir.exists()) {
		dir.mkpath(genDir); // create on first run so users can drop files here
		return;
	}

	const QStringList files = dir.entryList(
		{QStringLiteral("*.axblueprint")}, QDir::Files | QDir::Readable);

	for (const QString &file : files) {
		const QString path = dir.absoluteFilePath(file);
		auto bp = blueprint::Blueprint::loadFromFile(path);
		if (!bp.has_value())
			continue;

		const QString label = bp->name.isEmpty()
			? QFileInfo(file).completeBaseName()
			: bp->name;
		const QString category = bp->category.isEmpty()
			? QStringLiteral("Community")
			: bp->category;

		// Generator ID encodes the file path so the overlay loader can find it
		const QString genId = QStringLiteral("blueprint:") + path;

		auto *action = new QAction(label, this);
		connect(action, &QAction::triggered, this, [this, genId]() {
			showGeneratorOverlay(genId);
		});

		generatorPanel_->addGenerator(category, label, action);
	}
}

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
		statusBar()->showMessage(QString("%1 requires structured edit (simple SVG).").arg(label), 5000);
		return false;
	}
	return true;
}

void MainWindow::ensureStructuredForGenerator() {
	ensureStructuredForGenerator(QString());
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

void MainWindow::showGearAnimator() {

		auto *animator = new GearAnimatorDialog(this);

		connect(animator, &GearAnimatorDialog::requestApplyToCanvas, this,

				[this](GearAnimatorDialog::GeneratorTarget target, const QVariantMap &payload) {

					applyGearAnimatorToCanvas(target, payload);

				});

		connect(animator, &GearAnimatorDialog::requestOpenGearTrainSolver, this, [this]() {

			showGeneratorOverlay(QStringLiteral("gear-train"));

		});

		animator->setAttribute(Qt::WA_DeleteOnClose);

		animator->show();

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

		// Union with a disk so teeth are always one solid, but cap the disk radius

		// at rp - module so it never fills the tooth space where mating gear tips must reach.

		{

			teeth = std::clamp(teeth, 6, 600);

			moduleMm = std::max(0.01, moduleMm);

			const double alpha = std::clamp(pressureAngleDeg, 5.0, 35.0) * (M_PI / 180.0);

			const double rp = 0.5 * moduleMm * double(teeth);

			const double rb = rp * std::cos(alpha);

			const double rStart = std::max(rb, rf);

			const double connectMm = std::max(0.15, 0.05 * moduleMm);

			// Don't let the disk extend beyond where the mating gear's tips need to

			// reach (rp - module at standard center distance).  Without this cap, gears

			// with fewer than ~34 teeth at 20deg PA have their tooth spaces filled in,

			// causing mesh interference.

			const double safeR = rp - moduleMm;

			const double diskR = std::min(rStart + connectMm, std::max(rf, safeR));

			if (diskR > rf + 0.01) {

				QPainterPath disk;

				disk.setFillRule(Qt::WindingFill);

				disk.addEllipse(QPointF(0.0, 0.0), diskR, diskR);

				QPainterPath u = main_helpers::safeUnite(p, disk);

				if (!u.isEmpty()) {

					p = u;

					p.setFillRule(Qt::WindingFill);

				}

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
	// kerf compensation for tooth profile is NOT applied here — kerf naturally
	// adds backlash during laser cutting. kerfMm is still used for bore reduction.
	const double backlashMm = getDouble(QStringLiteral("backlashMm"), 0.0);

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

double MainWindow::mmPerDocumentUnit() const {

	return (documentUnits_ == DocumentUnits::Inches) ? 25.4 : 1.0;

}

double MainWindow::halfPitchDeg(int teeth) {
	teeth = std::max(1, teeth);
	return 180.0 / double(teeth);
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


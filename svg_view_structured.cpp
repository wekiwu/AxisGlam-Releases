// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "svg_view.h"
#include "svg_view_internal.h"
#include "gcode_export.h"
#include "image_item.h"
#include "svg_image_utils.h"
#include "cairo_renderer.h"
#include "raster_toolchain.h"
#include "data_uri_utils.h"
#include <QGraphicsScene>
#include <QGraphicsItem>
#include <QPainter>
#include <QTransform>
#include <cmath>

void SvgView::showStructured(const laserapp::SvgDocument &doc,
							  const std::function<void(int, QPointF, QPointF)> &onMoved,
							  bool snapEnabled,
							  const QByteArray &svgBytes) {
	QElapsedTimer _t_showStructured; _t_showStructured.start();
#ifdef QT_DEBUG
    qDebug() << "SvgView::showStructured: start shapes:" << doc.shapes.size();
#endif
	const QByteArray callerSvgBytes = svgBytes;
	clearStructured();
	snapEnabled_ = snapEnabled;
	structuredDocCache_ = doc;
	hasStructuredDocCache_ = true;
	// Pre-rasterize full document to PNG crops for image shapes when possible.
	// This helps preserve masks/filters/ancestor-applied effects for image previews
	// when element-level isolation is impossible (no element id).
	if (!callerSvgBytes.isEmpty()) {
		std::unique_ptr<QSvgRenderer> tempFullR;
		QImage fullImg;
		QSize fullTarget;
		// Try to create a temporary renderer to obtain viewBox/default size
		tempFullR = std::make_unique<QSvgRenderer>(callerSvgBytes);
		if (tempFullR->isValid()) {
			fullTarget = tempFullR->defaultSize();
		}
		if (fullTarget.isEmpty()) fullTarget = QSize(2048, 2048);
		fullTarget = svg_image_utils::clampRasterSize(fullTarget.width(), fullTarget.height());
		bool cairoOk = laserapp::renderSvgBytesWithCairo(callerSvgBytes, fullImg, fullTarget);
		if (!cairoOk || fullImg.isNull()) {
			// fallback to QSvgRenderer render
			if (tempFullR && tempFullR->isValid()) {
				fullImg = QImage(fullTarget, QImage::Format_ARGB32);
				fullImg.fill(Qt::transparent);
				QPainter p(&fullImg);
				p.setRenderHint(QPainter::Antialiasing, true);
				p.setRenderHint(QPainter::SmoothPixmapTransform, true);
				tempFullR->render(&p);
			}
		}
		if (!fullImg.isNull()) {
			const QRectF vb = (tempFullR && tempFullR->isValid()) ? tempFullR->viewBoxF() : QRectF();
			QDir dtmp(QStandardPaths::writableLocation(QStandardPaths::TempLocation));
			dtmp.cdUp(); dtmp.mkpath("AxisGlamDiagnostics");
			for (int si = 0; si < structuredDocCache_.shapes.size(); ++si) {
				auto &s = structuredDocCache_.shapes[si];
				if (s.type != laserapp::SvgShapeType::Image) continue;
				// Skip pre-rasterization for images with data URIs - they already contain
				// the actual image data and should be loaded directly. This is especially
				// important for AI-processed images where the data URI contains the result.
				if (s.href.startsWith(QLatin1String("data:"), Qt::CaseInsensitive)) continue;
				// Skip pre-rasterization for file:// URLs - these are external images
				// that should be loaded directly from the file, not from a document crop.
				// Pre-rasterizing these would capture other shapes underneath the image area.
				if (s.href.startsWith(QLatin1String("file://"), Qt::CaseInsensitive)) continue;
				QRect pixelRect;
				if (vb.isValid() && vb.width() > 0 && vb.height() > 0) {
					const double sx = double(fullImg.width()) / vb.width();
					const double sy = double(fullImg.height()) / vb.height();
					int lx = qBound(0, int(std::floor((s.rect.left() - vb.left()) * sx)), fullImg.width()-1);
					int ty = qBound(0, int(std::floor((s.rect.top() - vb.top()) * sy)), fullImg.height()-1);
					int rx = qBound(0, int(std::ceil((s.rect.right() - vb.left()) * sx)), fullImg.width());
					int by = qBound(0, int(std::ceil((s.rect.bottom() - vb.top()) * sy)), fullImg.height());
					if (rx > lx && by > ty) pixelRect = QRect(lx, ty, rx - lx, by - ty);
				} else {
					int lx = qBound(0, int(std::floor(s.rect.left())), fullImg.width()-1);
					int ty = qBound(0, int(std::floor(s.rect.top())), fullImg.height()-1);
					int rx = qBound(0, int(std::ceil(s.rect.right())), fullImg.width());
					int by = qBound(0, int(std::ceil(s.rect.bottom())), fullImg.height());
					if (rx > lx && by > ty) pixelRect = QRect(lx, ty, rx - lx, by - ty);
				}
				if (pixelRect.isValid() && !pixelRect.isEmpty()) {
					const int margin = qMax(16, int(std::min(fullImg.width(), fullImg.height()) * 0.02));
					pixelRect.adjust(-margin, -margin, margin, margin);
					pixelRect = pixelRect.intersected(fullImg.rect());
					if (!pixelRect.isNull() && pixelRect.isValid()) {
						QImage crop = fullImg.copy(pixelRect).convertToFormat(QImage::Format_ARGB32);
						// if crop contains any non-transparent pixels, write it to temp and replace href
						bool found = false;
						for (int yy = 0; yy < crop.height() && !found; ++yy) {
							const QRgb *row = reinterpret_cast<const QRgb*>(crop.constScanLine(yy));
							for (int xx = 0; xx < crop.width(); ++xx) { if (qAlpha(row[xx]) != 0) { found = true; break; } }
						}
						if (found) {
							const QString outPath = dtmp.filePath(QStringLiteral("AxisGlamDiagnostics/full_shape_%1.png").arg(si));
							crop.save(outPath, "PNG");
#ifdef QT_DEBUG
							qDebug() << "Wrote full-document crop for shape" << si << "->" << outPath << "pixelRect" << pixelRect;
#endif
							// Replace shape href with local file path so loader will load the pre-rasterized PNG.
							s.href = outPath;
						}
					}
				}
			}
		}
	}
	structuredTypes_.clear();
	structuredMode_ = true;
	cancelDrawing();
	svgItem_.setVisible(false);

	auto rasterizeSvgToPixmap = [](const QByteArray &svgBytes, const QSize &targetPx) -> QPixmap {
		if (svgBytes.isEmpty()) return QPixmap();
		QSvgRenderer r(svgBytes);
		if (!r.isValid()) return QPixmap();
		QSize sz = targetPx;
		if (sz.isEmpty()) sz = r.defaultSize();
		if (sz.isEmpty()) sz = QSize(512, 512);
		sz = svg_image_utils::clampRasterSize(sz.width(), sz.height());
		QImage img(sz, QImage::Format_ARGB32_Premultiplied);
		img.fill(Qt::transparent);
		{
			QPainter p(&img);
			p.setRenderHint(QPainter::Antialiasing, true);
			p.setRenderHint(QPainter::SmoothPixmapTransform, true);
			r.render(&p, QRectF(QPointF(0, 0), QSizeF(sz)));
		}
		return QPixmap::fromImage(img.convertToFormat(QImage::Format_ARGB32_Premultiplied));
	};

	auto loadPixmapFromHref = [this, &rasterizeSvgToPixmap](const QString &hrefRaw, const QSizeF &sizeHintSceneUnits) -> QPixmap {
		QString href = hrefRaw.trimmed();
		if (href.isEmpty()) {
			return QPixmap();
		}
		QSize targetPx;
		if (sizeHintSceneUnits.isValid() && sizeHintSceneUnits.width() > 0.0 && sizeHintSceneUnits.height() > 0.0) {
			// Scene/document units are mm. Rasterize using dpi -> px for crisp display.
			const double pxPerMm = static_cast<double>(qMax(1, rasterDpi_)) / 25.4;
			const int wPx = qCeil(sizeHintSceneUnits.width() * pxPerMm);
			const int hPx = qCeil(sizeHintSceneUnits.height() * pxPerMm);
			targetPx = svg_image_utils::clampRasterSize(wPx, hPx);
		}
		if (href.startsWith("data:", Qt::CaseInsensitive)) {
			const int comma = href.indexOf(',');
			if (comma > 0) {
				const QString meta = href.left(comma);
				QString payload = href.mid(comma + 1);
				payload = QUrl::fromPercentEncoding(payload.toUtf8());
				static const QRegularExpression reWhitespace(QStringLiteral("\\s+"));
				payload.remove(reWhitespace);
				QByteArray bytes;
				if (meta.contains("base64", Qt::CaseInsensitive)) {
					bytes = QByteArray::fromBase64(payload.toUtf8());
				} else {
					bytes = payload.toUtf8();
				}

				// If the data URL contains embedded SVG, rasterize it to a pixmap.
				if (meta.contains("image/svg", Qt::CaseInsensitive) || bytes.startsWith("<svg") || bytes.contains("<svg")) {
					const QPixmap pm = rasterizeSvgToPixmap(bytes, targetPx);
					if (!pm.isNull()) {
						return pm;
					}
				}

				// Decode raster image bytes using the utility which guarantees ARGB32 output.
			QImage img = svg_image_utils::decodeImageFromDataBytes(bytes);
			if (!img.isNull()) {
				img = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
				return QPixmap::fromImage(img);
				}

				// Fallback to QPixmap::loadFromData if needed.
				QPixmap pm;
				pm.loadFromData(bytes);
				return pm;
			}
			return QPixmap();
		}

		// Decode %xx for local paths.
		href = QUrl::fromPercentEncoding(href.toUtf8());

		QUrl url(href);
		const QString scheme = url.scheme().toLower();
		if (scheme == "http" || scheme == "https") {
			const QString cached = svg_image_utils::downloadRemoteToCache(url);
			if (!cached.isEmpty()) {
				if (QFileInfo(cached).suffix().compare("svg", Qt::CaseInsensitive) == 0) {
					QFile f(cached);
					if (f.open(QIODevice::ReadOnly)) {
						const QPixmap pm = rasterizeSvgToPixmap(f.readAll(), targetPx);
						if (!pm.isNull()) {
							return pm;
						}
					}
				}
				QImageReader reader(cached);
				reader.setAutoTransform(true);
				const QSize imgSize = reader.size();
				const int kMaxPreviewDim = 2048;
				if (imgSize.isValid()) {
					const int maxDim = std::max(imgSize.width(), imgSize.height());
					if (maxDim > kMaxPreviewDim) {
						return QPixmap();
					}
				}
				if (targetPx.isValid() && targetPx.width() > 0 && targetPx.height() > 0) {
					reader.setScaledSize(targetPx);
				}
				QImage img = reader.read();
				if (!img.isNull()) {
					img = img.convertToFormat(QImage::Format_ARGB32);
					return QPixmap::fromImage(img);
				}
				return QPixmap(cached);
			}
			return QPixmap();
		}
		QString localPath;
		if (url.isValid() && url.isLocalFile()) {
			localPath = url.toLocalFile();
		} else {
			localPath = href;
		}
		if (!localPath.isEmpty() && QDir::isRelativePath(localPath) && !resourceBaseDir_.isEmpty()) {
			localPath = QDir(resourceBaseDir_).filePath(localPath);
		}
		if (!localPath.isEmpty() && QFileInfo::exists(localPath)) {
			if (QFileInfo(localPath).suffix().compare("svg", Qt::CaseInsensitive) == 0) {
				QFile f(localPath);
				if (f.open(QIODevice::ReadOnly)) {
					const QPixmap pm = rasterizeSvgToPixmap(f.readAll(), targetPx);
					if (!pm.isNull()) {
						return pm;
					}
				}
			}
			const QString ext = QFileInfo(localPath).suffix().trimmed().toLower();
			const bool isRaster = (ext == "png" || ext == "jpg" || ext == "jpeg" || ext == "bmp");
			// Always allow raster preview - safe-mode was causing blank canvas issues
#ifdef QT_DEBUG
			qDebug() << "loadPixmapFromHref: loading raster" << localPath;
#endif
			QImageReader reader(localPath);
			reader.setAutoTransform(true);
			const QSize imgSize = reader.size();
			const int kMaxPreviewDim = 2048;
			if (imgSize.isValid()) {
				const int maxDim = std::max(imgSize.width(), imgSize.height());
				if (maxDim > kMaxPreviewDim) {
					return QPixmap();
				}
			}
			if (targetPx.isValid() && targetPx.width() > 0 && targetPx.height() > 0) {
				reader.setScaledSize(targetPx);
			}
			QElapsedTimer _t_img; _t_img.start();
			QImage img = reader.read();
#ifdef QT_DEBUG
			qDebug() << "loadPixmapFromHref: read image ms:" << _t_img.elapsed() << "path:" << localPath << "null?" << img.isNull();
#endif
			if (!img.isNull()) {
				img = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
				return QPixmap::fromImage(img);
			}
			return QPixmap(localPath);
		}
		return QPixmap();
	};

	structuredItems_.reserve(doc.shapes.size());
	structuredTypes_.reserve(doc.shapes.size());

#ifdef QT_DEBUG
	qDebug() << "SvgView::showStructured: after reserve, about to build items";
#endif

	// If structured import produced no shapes (preview-only SVG), rasterize
	// the full document and create a single ImageItem positioned using the
	// tight non-transparent bbox. This helps match full-SVG previews (e.g.
	// VSCode) when structured parsing yields nothing useful.
	if (doc.shapes.empty()) {
#ifdef QT_DEBUG
		qDebug() << "SvgView::showStructured: shapes empty — attempting full-document raster fallback";
#endif
		// Prefer the shared renderer if available, otherwise rasterize from
		// the structured document's serialized SVG text.
		bool usedRenderer = false;
		QSize target;
		std::unique_ptr<QSvgRenderer> tempR;
		QSvgRenderer *useR = nullptr;
		if (renderer_ && renderer_->isValid()) {
			useR = renderer_.get();
			usedRenderer = true;
		} else {
			// Prefer using svgBytes passed from the caller (original input bytes).
			if (!svgBytes.isEmpty()) {
				tempR = std::make_unique<QSvgRenderer>(svgBytes);
				if (tempR->isValid()) {
					useR = tempR.get();
#ifdef QT_DEBUG
					qDebug() << "SvgView::showStructured: created temporary QSvgRenderer from caller-provided svgBytes";
#endif
				} else {
#ifdef QT_DEBUG
					qDebug() << "SvgView::showStructured: temporary QSvgRenderer from svgBytes invalid";
#endif
				}
			} else {
				// Fall back to serializing the structured document if caller didn't provide bytes.
				const QString svgText = laserapp::documentToSvg(doc);
				const QByteArray serialized = svgText.toUtf8();
				if (!serialized.isEmpty()) {
					tempR = std::make_unique<QSvgRenderer>(serialized);
					if (tempR->isValid()) {
						useR = tempR.get();
#ifdef QT_DEBUG
						qDebug() << "SvgView::showStructured: created temporary QSvgRenderer from structured doc";
#endif
					} else {
#ifdef QT_DEBUG
						qDebug() << "SvgView::showStructured: temporary QSvgRenderer invalid";
#endif
					}
				} else {
#ifdef QT_DEBUG
					qDebug() << "SvgView::showStructured: documentToSvg returned empty text and no svgBytes provided";
#endif
				}
			}
		}
		if (!useR || !useR->isValid()) {
#ifdef QT_DEBUG
			qDebug() << "SvgView::showStructured: no valid renderer available for fallback";
#endif
		} else {
			target = useR->defaultSize();
			if (target.isEmpty()) target = QSize(2048, 2048);
			target = svg_image_utils::clampRasterSize(target.width(), target.height());
			QImage fullImg(target, QImage::Format_ARGB32);
			fullImg.fill(Qt::transparent);
			bool renderedOk = false;
			// Prefer Cairo/librsvg rasterization when available (more accurate for filters/masks).
			if (!callerSvgBytes.isEmpty()) {
				renderedOk = laserapp::renderSvgBytesWithCairo(callerSvgBytes, fullImg, target);
			}
			if (!renderedOk) {
				QPainter p(&fullImg);
				p.setRenderHint(QPainter::Antialiasing, true);
				p.setRenderHint(QPainter::SmoothPixmapTransform, true);
				useR->render(&p);
			}
			int minx = fullImg.width(), miny = fullImg.height(), maxx = -1, maxy = -1;
			for (int y = 0; y < fullImg.height(); ++y) {
				const QRgb *row = reinterpret_cast<const QRgb*>(fullImg.constScanLine(y));
				for (int x = 0; x < fullImg.width(); ++x) {
					if (qAlpha(row[x]) != 0) {
						minx = std::min(minx, x);
						miny = std::min(miny, y);
						maxx = std::max(maxx, x);
						maxy = std::max(maxy, y);
					}
				}
			}
			if (maxx >= 0 && maxy >= 0) {
				const QRect pixelRect(minx, miny, maxx - minx + 1, maxy - miny + 1);
				QRectF docRect;
				const QRectF vb = useR->viewBoxF();
				if (vb.isValid() && vb.width() > 0 && vb.height() > 0) {
					const double sx = vb.width() / double(fullImg.width());
					const double sy = vb.height() / double(fullImg.height());
					docRect = QRectF(vb.left() + pixelRect.left() * sx,
									 vb.top() + pixelRect.top() * sy,
									 pixelRect.width() * sx,
									 pixelRect.height() * sy);
				} else {
					docRect = QRectF(pixelRect.left(), pixelRect.top(), pixelRect.width(), pixelRect.height());
				}

					// Convert docRect from SVG user units to scene millimeters when possible.
					// Many exporters emit coordinates in px; convert using root width/height and viewBox heuristics.
					auto parseLengthWithUnitsLocal = [&](const QString &s) -> std::optional<std::pair<double,double>> {
						QString t = s.trimmed();
						if (t.isEmpty()) return std::nullopt;
						static const QRegularExpression re("^\\s*([-+]?(?:\\d*\\.\\d+|\\d+)(?:[eE][-+]?\\d+)?)([a-zA-Z%]*)\\s*$");
						auto m = re.match(t);
						if (!m.hasMatch()) return std::nullopt;
						bool ok = false;
						const double val = m.captured(1).toDouble(&ok);
						if (!ok) return std::nullopt;
						QString unit = m.captured(2).toLower();
						if (unit.isEmpty()) unit = "px";
						double mm = 0.0;
						if (unit == "mm") mm = val;
						else if (unit == "cm") mm = val * 10.0;
						else if (unit == "in") mm = val * 25.4;
						else if (unit == "pt") mm = val * 25.4 / 72.0;
						else if (unit == "pc") mm = val * 25.4 / 6.0;
						else if (unit == "px") mm = val * 25.4 / 96.0;
						else return std::nullopt;
						return std::make_pair(val, mm);
					};

					double userUnitToMmLocal = 25.4 / 96.0;
					// Try to parse caller SVG header for width/height
					QString rootWidth, rootHeight, rootViewBox;
					if (!callerSvgBytes.isEmpty()) {
						const QString s = QString::fromUtf8(callerSvgBytes);
						// crude extraction of attributes from <svg ...>
						QRegularExpression reSvg("<svg[^>]*>", QRegularExpression::CaseInsensitiveOption);
						auto m = reSvg.match(s);
						QString svgTag = m.hasMatch() ? m.captured(0) : QString();
						if (!svgTag.isEmpty()) {
							QRegularExpression reW("\\bwidth=[\"']?([^\"'\\s>]+)", QRegularExpression::CaseInsensitiveOption);
							QRegularExpression reH("\\bheight=[\"']?([^\"'\\s>]+)", QRegularExpression::CaseInsensitiveOption);
							QRegularExpression reVB("\\bviewBox=[\"']?([^\"'\\s>]+)", QRegularExpression::CaseInsensitiveOption);
							auto mw = reW.match(svgTag);
							if (mw.hasMatch()) rootWidth = mw.captured(1);
							auto mh = reH.match(svgTag);
							if (mh.hasMatch()) rootHeight = mh.captured(1);
							auto mv = reVB.match(svgTag);
							if (mv.hasMatch()) rootViewBox = mv.captured(1);
						}
					}
					// parse viewBox numbers (e.g. "minx miny width height")
					static const QRegularExpression reVbSep(QStringLiteral("[,\\s]+"));
					QStringList vbParts = rootViewBox.split(reVbSep, Qt::SkipEmptyParts);
					QVector<double> vbnumsLocal;
					for (const QString &p : vbParts) {
						bool ok = false; double v = p.toDouble(&ok); if (ok) vbnumsLocal.push_back(v);
					}
					const bool vbValidLocal = (vbnumsLocal.size() >= 4 && vbnumsLocal[2] > 0.0 && vbnumsLocal[3] > 0.0);
					std::optional<std::pair<double,double>> wParsedLocal, hParsedLocal;
					if (!rootWidth.isEmpty()) wParsedLocal = parseLengthWithUnitsLocal(rootWidth);
					if (!rootHeight.isEmpty()) hParsedLocal = parseLengthWithUnitsLocal(rootHeight);
					if (wParsedLocal.has_value() && vbValidLocal) {
						userUnitToMmLocal = wParsedLocal->second / vbnumsLocal[2];
					} else if (hParsedLocal.has_value() && vbValidLocal) {
						userUnitToMmLocal = hParsedLocal->second / vbnumsLocal[3];
					} else if (wParsedLocal.has_value()) {
						userUnitToMmLocal = wParsedLocal->second / wParsedLocal->first;
					} else if (hParsedLocal.has_value()) {
						userUnitToMmLocal = hParsedLocal->second / hParsedLocal->first;
					}

					if (userUnitToMmLocal > 0.0 && !qFuzzyCompare(userUnitToMmLocal, 25.4/96.0)) {
						docRect = QRectF(docRect.left() * userUnitToMmLocal, docRect.top() * userUnitToMmLocal,
										 docRect.width() * userUnitToMmLocal, docRect.height() * userUnitToMmLocal);
#ifdef QT_DEBUG
						qDebug() << "Applied SVG->mm scale to full-doc fallback:" << userUnitToMmLocal;
#endif
					}

				QImage cropped = fullImg.copy(pixelRect).convertToFormat(QImage::Format_ARGB32_Premultiplied);
				QPixmap pm = QPixmap::fromImage(cropped);

				QPointF initialTranslate(docRect.left(), docRect.top());
				QRectF rectForItem(0.0, 0.0, docRect.width(), docRect.height());
				auto *imgItem = new laserapp::ImageItem(0, pm, rectForItem, initialTranslate, false, QPainterPath());
				scene_.addItem(imgItem);
				structuredItems_.push_back(imgItem);
			structuredTypes_.push_back(laserapp::SvgShapeType::Image);
#ifdef QT_DEBUG
				qDebug() << "SvgView::showStructured: created full-document raster fallback item" << docRect << "pixelRect" << pixelRect << "usedRenderer" << usedRenderer;
#endif
			} else {
#ifdef QT_DEBUG
				qDebug() << "SvgView::showStructured: full-document raster had no non-transparent pixels; skipping fallback";
#endif
			}
		}
	}

	// Note: hueInRange and circularDistanceDeg are now static lambdas to avoid capture issues
	static auto hueInRange = [](int h, int start, int end) -> bool {
		start = (start % 360 + 360) % 360;
		end = (end % 360 + 360) % 360;
		h = (h % 360 + 360) % 360;
		if (start <= end) {
			return h >= start && h <= end;
		}
		// Wrapping range (e.g. 330..20)
		return h >= start || h <= end;
	};

	static auto circularDistanceDeg = [](int a, int b) -> int {
		a = (a % 360 + 360) % 360;
		b = (b % 360 + 360) % 360;
		const int d = std::abs(a - b);
		return std::min(d, 360 - d);
	};

	// Use value capture [=] so the lambda can be safely used in async callbacks
	auto applyHueBandFilter = [=](const QPixmap &pm, const laserapp::SvgShape &shape) -> QPixmap {
		if (pm.isNull() || shape.type != laserapp::SvgShapeType::Image || !shape.hueBandEnabled) {
			return pm;
		}
		QImage img = pm.toImage().convertToFormat(QImage::Format_ARGB32);
		const int w = img.width();
		const int h = img.height();
		if (w <= 0 || h <= 0) {
			return pm;
		}
		const int start = std::clamp(shape.hueStartDeg, 0, 359);
		const int end = std::clamp(shape.hueEndDeg, 0, 359);
		const int overlap = std::clamp(shape.hueOverlapDeg, 0, 180);
		const double neutralW = std::clamp(shape.hueNeutralAlpha, 0, 255) / 255.0;

		for (int y = 0; y < h; ++y) {
			QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
			for (int x = 0; x < w; ++x) {
				const QRgb px = line[x];
				const int a = qAlpha(px);
				if (a == 0) continue;
				QColor c = QColor::fromRgba(px);
				int hh = -1, ss = 0, vv = 0, aa = 0;
				c.getHsv(&hh, &ss, &vv, &aa);
				double wgt = 0.0;
				// Treat very low saturation as "neutral" (no defined hue).
				if (hh < 0 || ss < 16) {
					wgt = neutralW;
				} else if (hueInRange(hh, start, end)) {
					wgt = 1.0;
				} else if (overlap > 0) {
					const int d = std::min(circularDistanceDeg(hh, start), circularDistanceDeg(hh, end));
					if (d <= overlap) {
						wgt = 1.0 - (double(d) / double(overlap));
					}
				}
				const int na = int(std::round(a * std::clamp(wgt, 0.0, 1.0)));
				line[x] = qRgba(qRed(px), qGreen(px), qBlue(px), na);
			}
		}
		return QPixmap::fromImage(img);
	};

		// Use value capture [=] so the lambda can be safely used in async callbacks
		auto applyRasterOverridesLivePreview = [=](QImage img, const laserapp::SvgShape &shape) -> QImage {
			if (img.isNull() || img.width() <= 0 || img.height() <= 0) {
				return img;
			}
			if (shape.type != laserapp::SvgShapeType::Image) {
				return img;
			}
			// Always apply raster mode if one is set (no longer require rasterOverridesEnabled flag)
			if (shape.rasterModeOverride < 0) {
				return img; // Mode negative means "None" - no processing
			}
			if (img.format() != QImage::Format_ARGB32 && img.format() != QImage::Format_ARGB32_Premultiplied && img.format() != QImage::Format_RGB32) {
				img = img.convertToFormat(QImage::Format_ARGB32);
			}

			// Preprocess (brightness/sharpen/tone/levels + autolevel/contrast/despeckle), then optional threshold.
			laserapp::RasterToneSettings tone;
			tone.enabled = shape.rasterToneEnabled;
			tone.black = std::clamp(shape.rasterToneBlack, 0, 255);
			tone.white = std::clamp(shape.rasterToneWhite, 0, 255);
			tone.gamma100 = std::clamp(shape.rasterToneGamma100, 10, 500);
			img = laserapp::applyRasterPreprocess(std::move(img),
											shape.rasterAutoLevelOverride,
											shape.rasterBrightnessOverride,
											shape.rasterContrastOverride,
											shape.rasterSharpenOverride,
											shape.rasterDespeckleOverride,
											tone);
			if (shape.rasterThresholdEnabled) {
				laserapp::RasterThresholdSettings ts;
				ts.enabled = true;
				ts.autoThreshold = shape.rasterThresholdAuto;
				ts.threshold = std::clamp(shape.rasterThresholdValue, 0, 255);
				img = laserapp::applyBinaryThreshold(std::move(img), ts, /*invertForDecision=*/shape.rasterInvertOverride, nullptr);
			}

			const laserapp::RasterMode mode = laserapp::RasterMode(shape.rasterModeOverride);
			const bool invertFlag = (mode == laserapp::RasterMode::InvertDither) ? !shape.rasterInvertOverride : shape.rasterInvertOverride;
			// Map into a display grayscale where darker means "more burn".
			auto displayGrayFromPixel = [&](QRgb px, bool invert) -> int {
				const int g = qGray(px);
				const int burn = invert ? g : (255 - g);
				return std::clamp(255 - burn, 0, 255);
			};

			if (mode == laserapp::RasterMode::GrayscalePower) {
				for (int y = 0; y < img.height(); ++y) {
					QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
					for (int x = 0; x < img.width(); ++x) {
						const QRgb px = row[x];
						const int a = qAlpha(px);
						if (a <= 0) continue;
						const int out = displayGrayFromPixel(px, invertFlag);
						row[x] = qRgba(out, out, out, a);
					}
				}
				return img;
			}

			if (mode == laserapp::RasterMode::GrayscaleFixedPower) {
				const int thr = shape.rasterThresholdEnabled ? std::clamp(shape.rasterThresholdValue, 0, 255) : 128;
				for (int y = 0; y < img.height(); ++y) {
					QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
					for (int x = 0; x < img.width(); ++x) {
						const QRgb px = row[x];
						const int a = qAlpha(px);
						if (a <= 0) continue;
						const int lum = displayGrayFromPixel(px, invertFlag);
						const int out = (lum >= thr) ? 255 : 0;
						row[x] = qRgba(out, out, out, a);
					}
				}
				return img;
			}

			if (mode == laserapp::RasterMode::Bayer4x4Halftone || mode == laserapp::RasterMode::Bayer8x8Halftone || mode == laserapp::RasterMode::DotScreenHalftone) {
				static const int bayer4[4][4] = {
					{0, 8, 2, 10},
					{12, 4, 14, 6},
					{3, 11, 1, 9},
					{15, 7, 13, 5},
				};
				static const int bayer8[8][8] = {
					{0, 48, 12, 60, 3, 51, 15, 63},
					{32, 16, 44, 28, 35, 19, 47, 31},
					{8, 56, 4, 52, 11, 59, 7, 55},
					{40, 24, 36, 20, 43, 27, 39, 23},
					{2, 50, 14, 62, 1, 49, 13, 61},
					{34, 18, 46, 30, 33, 17, 45, 29},
					{10, 58, 6, 54, 9, 57, 5, 53},
					{42, 26, 38, 22, 41, 25, 37, 21},
				};
				const double dotMax = std::sqrt(2.0) * 3.5;
				for (int y = 0; y < img.height(); ++y) {
					QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
					for (int x = 0; x < img.width(); ++x) {
						const QRgb px = row[x];
						const int a = qAlpha(px);
						if (a <= 0) continue;
						const double lum = double(displayGrayFromPixel(px, invertFlag)) / 255.0;
						double t = 0.0;
						if (mode == laserapp::RasterMode::Bayer8x8Halftone) {
							t = (double(bayer8[y & 7][x & 7]) + 0.5) / 64.0;
						} else if (mode == laserapp::RasterMode::DotScreenHalftone) {
							const double dx = double((x & 7)) - 3.5;
							const double dy = double((y & 7)) - 3.5;
							const double dist = std::sqrt(dx * dx + dy * dy);
							t = std::clamp(dist / dotMax, 0.0, 1.0);
						} else {
							t = (double(bayer4[y & 3][x & 3]) + 0.5) / 16.0;
						}
						const int out = (lum >= t) ? 255 : 0;
						row[x] = qRgba(out, out, out, a);
					}
				}
				return img;
			}

			if (mode == laserapp::RasterMode::HeightMapRelief) {
				// True bas-relief effect: simulate directional lighting on a height map
				// Grayscale values represent height, we compute surface normals and apply lighting
				const int w = img.width();
				const int h = img.height();
				if (w < 2 || h < 2) return img;
				
				// Build height map from grayscale
				QVector<double> heightMap(w * h);
				for (int y = 0; y < h; ++y) {
					const auto *row = reinterpret_cast<const QRgb *>(img.constScanLine(y));
					for (int x = 0; x < w; ++x) {
						const QRgb px = row[x];
						const double g = double(qGray(px)) / 255.0;
						// Treat lighter pixels as higher (raised) in the relief
						heightMap[y * w + x] = shape.rasterInvertOverride ? (1.0 - g) : g;
					}
				}
				
				// Light direction (normalized) - from upper-left at 45 degrees
				const double lightX = -0.707; // light coming from left
				const double lightY = -0.707; // light coming from top
				const double lightZ = 0.5;    // light angle above surface
				const double lightLen = std::sqrt(lightX*lightX + lightY*lightY + lightZ*lightZ);
				const double lx = lightX / lightLen;
				const double ly = lightY / lightLen;
				const double lz = lightZ / lightLen;
				
				// Relief strength (how much the height differences affect lighting)
				const double reliefStrength = 2.0;
				
				// Apply emboss effect using Sobel-like gradient computation
				for (int y = 0; y < h; ++y) {
					QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
					for (int x = 0; x < w; ++x) {
						const QRgb px = row[x];
						const int a = qAlpha(px);
						if (a <= 0) continue;
						
						// Compute gradient using Sobel operators
						double gx = 0.0, gy = 0.0;
						
						// Get neighboring heights with boundary handling
						auto getHeight = [&](int px, int py) -> double {
							px = std::clamp(px, 0, w - 1);
							py = std::clamp(py, 0, h - 1);
							return heightMap[py * w + px];
						};
						
						// Sobel X gradient (horizontal edges)
						gx = -getHeight(x-1, y-1) - 2.0*getHeight(x-1, y) - getHeight(x-1, y+1)
						   + getHeight(x+1, y-1) + 2.0*getHeight(x+1, y) + getHeight(x+1, y+1);
						
						// Sobel Y gradient (vertical edges)  
						gy = -getHeight(x-1, y-1) - 2.0*getHeight(x, y-1) - getHeight(x+1, y-1)
						   + getHeight(x-1, y+1) + 2.0*getHeight(x, y+1) + getHeight(x+1, y+1);
						
						// Scale gradients for relief effect
						gx *= reliefStrength;
						gy *= reliefStrength;
						
						// Compute surface normal (unnormalized is fine for dot product direction)
						// Normal = (-dz/dx, -dz/dy, 1) for a height field
						const double nx = -gx;
						const double ny = -gy;
						const double nz = 1.0;
						const double nLen = std::sqrt(nx*nx + ny*ny + nz*nz);
						
						// Compute lighting (dot product of normal and light direction)
						double lighting = (nx*lx + ny*ly + nz*lz) / nLen;
						
						// Add ambient light and clamp
						const double ambient = 0.3;
						lighting = ambient + (1.0 - ambient) * std::max(0.0, lighting);
						lighting = std::clamp(lighting, 0.0, 1.0);
						
						// Apply lighting to create embossed appearance
						const int out = int(std::lround(lighting * 255.0));
						row[x] = qRgba(out, out, out, a);
					}
				}
				return img;
			}

			if (mode == laserapp::RasterMode::AdaptiveThreshold) {
				const int w = img.width();
				const int h = img.height();
				QVector<int> lum(w * h, 255);
				for (int y = 0; y < h; ++y) {
					const auto *row = reinterpret_cast<const QRgb *>(img.constScanLine(y));
					for (int x = 0; x < w; ++x) {
						lum[y * w + x] = displayGrayFromPixel(row[x], invertFlag);
					}
				}
				QVector<qint64> integral((w + 1) * (h + 1), 0);
				for (int y = 1; y <= h; ++y) {
					qint64 rowSum = 0;
					for (int x = 1; x <= w; ++x) {
						rowSum += lum[(y - 1) * w + (x - 1)];
						integral[y * (w + 1) + x] = integral[(y - 1) * (w + 1) + x] + rowSum;
					}
				}
				const int radius = 7;
				const double bias = (double(std::clamp(shape.rasterThresholdValue, 0, 255)) - 128.0) / 2.0;
				for (int y = 0; y < h; ++y) {
					QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
					for (int x = 0; x < w; ++x) {
						const int x0 = std::max(0, x - radius);
						const int y0 = std::max(0, y - radius);
						const int x1 = std::min(w - 1, x + radius);
						const int y1 = std::min(h - 1, y + radius);
						const int ia = (y0) * (w + 1) + (x0);
						const int ib = (y0) * (w + 1) + (x1 + 1);
						const int ic = (y1 + 1) * (w + 1) + (x0);
						const int id = (y1 + 1) * (w + 1) + (x1 + 1);
						const qint64 sum = integral[id] - integral[ib] - integral[ic] + integral[ia];
						const int area = (x1 - x0 + 1) * (y1 - y0 + 1);
						const double mean = (area > 0) ? double(sum) / double(area) : 255.0;
						const double thr = std::clamp(mean + bias, 0.0, 255.0);
						const int out = (double(lum[y * w + x]) >= thr) ? 255 : 0;
						const int a = qAlpha(row[x]);
						row[x] = qRgba(out, out, out, a);
					}
				}
				return img;
			}

			if (mode == laserapp::RasterMode::EdgeDetect) {
				const int w = img.width();
				const int h = img.height();
				QVector<int> lum(w * h, 255);
				for (int y = 0; y < h; ++y) {
					const auto *row = reinterpret_cast<const QRgb *>(img.constScanLine(y));
					for (int x = 0; x < w; ++x) {
						lum[y * w + x] = displayGrayFromPixel(row[x], invertFlag);
					}
				}
				const int thr = std::clamp(shape.rasterThresholdValue, 0, 255);
				for (int y = 0; y < h; ++y) {
					QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
					for (int x = 0; x < w; ++x) {
						if (x == 0 || y == 0 || x == w - 1 || y == h - 1) {
							row[x] = qRgba(255, 255, 255, qAlpha(row[x]));
							continue;
						}
						const int p00 = lum[(y - 1) * w + (x - 1)];
						const int p10 = lum[(y - 1) * w + x];
						const int p20 = lum[(y - 1) * w + (x + 1)];
						const int p01 = lum[y * w + (x - 1)];
						const int p21 = lum[y * w + (x + 1)];
						const int p02 = lum[(y + 1) * w + (x - 1)];
						const int p12 = lum[(y + 1) * w + x];
						const int p22 = lum[(y + 1) * w + (x + 1)];
						const int gx = (p20 + 2 * p21 + p22) - (p00 + 2 * p01 + p02);
						const int gy = (p02 + 2 * p12 + p22) - (p00 + 2 * p10 + p20);
						const int mag = std::clamp(int(std::hypot(double(gx), double(gy)) / 4.0), 0, 255);
						const int out = (mag >= thr) ? 0 : 255;
						row[x] = qRgba(out, out, out, qAlpha(row[x]));
					}
				}
				return img;
			}

			// Error diffusion dithering (1-bit)
			struct DitherTap { int dx; int dy; double w; };
			auto runErrorDiffusion = [&](const QVector<DitherTap> &taps, double div) {
				int maxDy = 0;
				for (const auto &t : taps) maxDy = std::max(maxDy, t.dy);
				QVector<QVector<double>> err(maxDy + 1, QVector<double>(img.width(), 0.0));
				auto addErr = [&](int dy, int x, double e, double w) {
					if (dy < 0 || dy >= err.size()) return;
					if (x < 0 || x >= err[dy].size()) return;
					err[dy][x] += e * w;
				};
				for (int y = 0; y < img.height(); ++y) {
					auto *rowOut = reinterpret_cast<QRgb *>(img.scanLine(y));
					for (int x = 0; x < img.width(); ++x) {
						const QRgb px = rowOut[x];
						const int a = qAlpha(px);
						if (a <= 0) continue;
						double lum = double(displayGrayFromPixel(px, invertFlag)) + err[0][x];
						lum = std::clamp(lum, 0.0, 255.0);
						const int outGray = (lum >= 128.0) ? 255 : 0;
						rowOut[x] = qRgba(outGray, outGray, outGray, a);
						const double e = lum - double(outGray);
						for (const auto &t : taps) {
							addErr(t.dy, x + t.dx, e, t.w / div);
						}
					}
					if (!err.isEmpty()) {
						err[0].fill(0.0);
						for (int i = 0; i + 1 < err.size(); ++i) {
							err[i].swap(err[i + 1]);
						}
						if (!err.isEmpty()) err.last().fill(0.0);
					}
				}
			};

			if (mode == laserapp::RasterMode::JarvisDither) {
				const QVector<DitherTap> taps = {
					{1, 0, 7}, {2, 0, 5},
					{-2, 1, 3}, {-1, 1, 5}, {0, 1, 7}, {1, 1, 5}, {2, 1, 3},
					{-2, 2, 1}, {-1, 2, 3}, {0, 2, 5}, {1, 2, 3}, {2, 2, 1},
				};
				runErrorDiffusion(taps, 48.0);
				return img;
			}
			if (mode == laserapp::RasterMode::FloydSteinbergDither || mode == laserapp::RasterMode::InvertDither) {
				const QVector<DitherTap> taps = {
					{1, 0, 7},
					{-1, 1, 3}, {0, 1, 5}, {1, 1, 1},
				};
				runErrorDiffusion(taps, 16.0);
				return img;
			}
			if (mode == laserapp::RasterMode::AtkinsonDither) {
				const QVector<DitherTap> taps = {
					{1, 0, 1}, {2, 0, 1},
					{-1, 1, 1}, {0, 1, 1}, {1, 1, 1},
					{0, 2, 1},
				};
				runErrorDiffusion(taps, 8.0);
				return img;
			}
			if (mode == laserapp::RasterMode::SierraDither) {
				const QVector<DitherTap> taps = {
					{1, 0, 5}, {2, 0, 3},
					{-2, 1, 2}, {-1, 1, 4}, {0, 1, 5}, {1, 1, 4}, {2, 1, 2},
					{-1, 2, 2}, {0, 2, 3}, {1, 2, 2},
				};
				runErrorDiffusion(taps, 32.0);
				return img;
			}
			if (mode == laserapp::RasterMode::StuckiDither) {
				const QVector<DitherTap> taps = {
					{1, 0, 8}, {2, 0, 4},
					{-2, 1, 2}, {-1, 1, 4}, {0, 1, 8}, {1, 1, 4}, {2, 1, 2},
					{-2, 2, 1}, {-1, 2, 2}, {0, 2, 4}, {1, 2, 2}, {2, 2, 1},
				};
				runErrorDiffusion(taps, 42.0);
				return img;
			}
			if (mode == laserapp::RasterMode::BurkesDither) {
				const QVector<DitherTap> taps = {
					{1, 0, 8}, {2, 0, 4},
					{-2, 1, 2}, {-1, 1, 4}, {0, 1, 8}, {1, 1, 4}, {2, 1, 2},
				};
				runErrorDiffusion(taps, 32.0);
				return img;
			}

			// Newsprint halftone - circular dot pattern
			if (mode == laserapp::RasterMode::NewsprintHalftone) {
				const int cellSize = 6; // dot cell size
				for (int y = 0; y < img.height(); ++y) {
					QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
					for (int x = 0; x < img.width(); ++x) {
						const QRgb px = row[x];
						const int a = qAlpha(px);
						if (a <= 0) continue;
						const double lum = double(displayGrayFromPixel(px, invertFlag)) / 255.0;
						// Calculate position within cell
						const int cx = x % cellSize;
						const int cy = y % cellSize;
						const double dx = double(cx) - double(cellSize - 1) / 2.0;
						const double dy = double(cy) - double(cellSize - 1) / 2.0;
						const double dist = std::sqrt(dx * dx + dy * dy);
						const double maxDist = double(cellSize) / 2.0 * std::sqrt(2.0);
						// Dot radius based on intensity
						const double dotRadius = (1.0 - lum) * maxDist;
						const int out = (dist <= dotRadius) ? 0 : 255;
						row[x] = qRgba(out, out, out, a);
					}
				}
				return img;
			}

			// Cross-hatch pattern
			if (mode == laserapp::RasterMode::CrossHatch) {
				const int w = img.width();
				const int h = img.height();
				QVector<int> lum(w * h, 255);
				for (int y = 0; y < h; ++y) {
					const auto *row = reinterpret_cast<const QRgb *>(img.constScanLine(y));
					for (int x = 0; x < w; ++x) {
						lum[y * w + x] = displayGrayFromPixel(row[x], invertFlag);
					}
				}
				for (int y = 0; y < h; ++y) {
					QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
					for (int x = 0; x < w; ++x) {
						const int gray = lum[y * w + x];
						const int a = qAlpha(row[x]);
						// Multiple hatch densities based on darkness
						bool hatch = false;
						// Primary diagonal (darkest areas)
						if (gray < 64 && ((x + y) % 3 == 0)) hatch = true;
						// Secondary diagonal
						if (gray < 128 && ((x - y + 1000) % 4 == 0)) hatch = true;
						// Horizontal lines for mid-tones
						if (gray < 192 && (y % 5 == 0)) hatch = true;
						// Vertical lines for lighter areas
						if (gray < 224 && (x % 6 == 0)) hatch = true;
						row[x] = qRgba(hatch ? 0 : 255, hatch ? 0 : 255, hatch ? 0 : 255, a);
					}
				}
				return img;
			}

			// Posterize - reduce to N discrete levels
			if (mode == laserapp::RasterMode::Posterize) {
				const int levels = std::clamp(shape.rasterPowerLevelsOverride, 2, 16);
				const double step = 255.0 / double(levels - 1);
				for (int y = 0; y < img.height(); ++y) {
					QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
					for (int x = 0; x < img.width(); ++x) {
						const QRgb px = row[x];
						const int a = qAlpha(px);
						if (a <= 0) continue;
						const int gray = displayGrayFromPixel(px, invertFlag);
						const int level = int(std::round(double(gray) / 255.0 * double(levels - 1)));
						const int out = std::clamp(int(std::round(double(level) * step)), 0, 255);
						row[x] = qRgba(out, out, out, a);
					}
				}
				return img;
			}

			// Sketch / Pencil effect - classic Photoshop technique
			if (mode == laserapp::RasterMode::Sketch) {
				const int w = img.width();
				const int h = img.height();
				if (w < 3 || h < 3) return img;
				
				// Step 1: Convert to grayscale
				QVector<int> gray(w * h);
				for (int y = 0; y < h; ++y) {
					const auto *row = reinterpret_cast<const QRgb *>(img.constScanLine(y));
					for (int x = 0; x < w; ++x) {
						gray[y * w + x] = qGray(row[x]);
					}
				}
				
				// Step 2: Create inverted copy
				QVector<int> inverted(w * h);
				for (int i = 0; i < w * h; ++i) {
					inverted[i] = 255 - gray[i];
				}
				
				// Step 3: Apply strong Gaussian blur to inverted image
				QVector<int> blurred = inverted;
				const int blurRadius = std::max(3, std::min(w, h) / 40);
				for (int pass = 0; pass < 2; ++pass) {
					QVector<int> temp(w * h, 0);
					// Horizontal pass
					for (int y = 0; y < h; ++y) {
						for (int x = 0; x < w; ++x) {
							int sum = 0, count = 0;
							for (int dx = -blurRadius; dx <= blurRadius; ++dx) {
								const int nx = std::clamp(x + dx, 0, w - 1);
								sum += blurred[y * w + nx];
								++count;
							}
							temp[y * w + x] = sum / count;
						}
					}
					// Vertical pass
					for (int y = 0; y < h; ++y) {
						for (int x = 0; x < w; ++x) {
							int sum = 0, count = 0;
							for (int dy = -blurRadius; dy <= blurRadius; ++dy) {
								const int ny = std::clamp(y + dy, 0, h - 1);
								sum += temp[ny * w + x];
								++count;
							}
							blurred[y * w + x] = sum / count;
						}
					}
				}
				
				// Step 4: Color Dodge blend: result = base * 255 / (255 - blend)
				for (int y = 0; y < h; ++y) {
					QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
					for (int x = 0; x < w; ++x) {
						const int a = qAlpha(row[x]);
						if (a <= 0) continue;
						
						const int g = gray[y * w + x];
						const int b = blurred[y * w + x];
						
						int result;
						if (b >= 255) {
							result = 255;
						} else {
							result = std::clamp((g * 255) / (255 - b + 1), 0, 255);
						}
						
						// Increase contrast for more pencil-like strokes
						result = std::clamp((result - 128) * 2 + 128, 0, 255);
						
						// Invert if needed for proper laser engraving (dark = burn)
						if (invertFlag) {
							result = 255 - result;
						}
						
						row[x] = qRgba(result, result, result, a);
					}
				}
				return img;
			}

			// Line Art - pure black outlines on white (coloring book style)
			if (mode == laserapp::RasterMode::LineArt) {
				const int w = img.width();
				const int h = img.height();
				if (w < 3 || h < 3) return img;
				QVector<int> lum(w * h, 255);
				for (int y = 0; y < h; ++y) {
					const auto *row = reinterpret_cast<const QRgb *>(img.constScanLine(y));
					for (int x = 0; x < w; ++x) {
						lum[y * w + x] = displayGrayFromPixel(row[x], invertFlag);
					}
				}
				// Use Canny-like edge detection with hysteresis
				const int lowThreshold = 20;
				const int highThreshold = 50;
				for (int y = 0; y < h; ++y) {
					QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
					for (int x = 0; x < w; ++x) {
						const int a = qAlpha(row[x]);
						if (x == 0 || y == 0 || x == w - 1 || y == h - 1) {
							row[x] = qRgba(255, 255, 255, a);
							continue;
						}
						// Sobel edge detection
						const int p00 = lum[(y - 1) * w + (x - 1)];
						const int p10 = lum[(y - 1) * w + x];
						const int p20 = lum[(y - 1) * w + (x + 1)];
						const int p01 = lum[y * w + (x - 1)];
						const int p21 = lum[y * w + (x + 1)];
						const int p02 = lum[(y + 1) * w + (x - 1)];
						const int p12 = lum[(y + 1) * w + x];
						const int p22 = lum[(y + 1) * w + (x + 1)];
						const int gx = (p20 + 2 * p21 + p22) - (p00 + 2 * p01 + p02);
						const int gy = (p02 + 2 * p12 + p22) - (p00 + 2 * p10 + p20);
						const int mag = int(std::hypot(double(gx), double(gy)) / 4.0);
						// Strong edges are black, everything else is white
						const int out = (mag >= highThreshold) ? 0 : 
						               ((mag >= lowThreshold) ? 128 : 255);
						// Final binary decision
						const int finalGray = (out < 192) ? 0 : 255;
						row[x] = qRgba(finalGray, finalGray, finalGray, a);
					}
				}
				return img;
			}

			// Cartoon - bold outlines with flat posterized fills
			if (mode == laserapp::RasterMode::Cartoon) {
				const int w = img.width();
				const int h = img.height();
				if (w < 3 || h < 3) return img;
				QVector<int> lum(w * h, 255);
				for (int y = 0; y < h; ++y) {
					const auto *row = reinterpret_cast<const QRgb *>(img.constScanLine(y));
					for (int x = 0; x < w; ++x) {
						lum[y * w + x] = displayGrayFromPixel(row[x], invertFlag);
					}
				}
				// Posterize to 4 levels for flat cartoon fills
				const int levels = 4;
				const double step = 255.0 / double(levels - 1);
				QVector<int> poster(w * h, 255);
				for (int i = 0; i < w * h; ++i) {
					const int level = int(std::round(double(lum[i]) / 255.0 * double(levels - 1)));
					poster[i] = std::clamp(int(std::round(double(level) * step)), 0, 255);
				}
				// Edge detection for bold outlines
				const int edgeThreshold = 30;
				for (int y = 0; y < h; ++y) {
					QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
					for (int x = 0; x < w; ++x) {
						const int a = qAlpha(row[x]);
						if (x == 0 || y == 0 || x == w - 1 || y == h - 1) {
							row[x] = qRgba(poster[y * w + x], poster[y * w + x], poster[y * w + x], a);
							continue;
						}
						// Sobel for edge detection
						const int p00 = lum[(y - 1) * w + (x - 1)];
						const int p10 = lum[(y - 1) * w + x];
						const int p20 = lum[(y - 1) * w + (x + 1)];
						const int p01 = lum[y * w + (x - 1)];
						const int p21 = lum[y * w + (x + 1)];
						const int p02 = lum[(y + 1) * w + (x - 1)];
						const int p12 = lum[(y + 1) * w + x];
						const int p22 = lum[(y + 1) * w + (x + 1)];
						const int gx = (p20 + 2 * p21 + p22) - (p00 + 2 * p01 + p02);
						const int gy = (p02 + 2 * p12 + p22) - (p00 + 2 * p10 + p20);
						const int mag = int(std::hypot(double(gx), double(gy)) / 4.0);
						// Bold black outline where edges are strong
						const int out = (mag >= edgeThreshold) ? 0 : poster[y * w + x];
						row[x] = qRgba(out, out, out, a);
					}
				}
				return img;
			}

			return img;
		};

	// Layer/stacking order: higher zValue draws on top.
	// We map layerIndex such that layer 0 (top row in UI) is on top.
	// Within each layer, later shapes (in layer-local order) draw on top.
	//
	// Note: we must NOT sort shapes here because indices are stable IDs.
	// zValue gives us correct stacking while preserving shapeIndex mapping.
	constexpr double kMinZStride = 1024.0;
	const int zLayerCount = doc.layers.size();
	const double zStride = std::max(kMinZStride, double(doc.shapes.size()) + 1.0);
	QVector<int> zLayerCounters(zLayerCount, 0);

	for (int i = 0; i < structuredDocCache_.shapes.size(); ++i) {
		const auto &shape = structuredDocCache_.shapes[i];
		structuredTypes_.push_back(shape.type);
		QPainterPath path;
		switch (shape.type) {
			case laserapp::SvgShapeType::Rect:
				path.addRect(shape.rect);
				break;
			case laserapp::SvgShapeType::Circle: {
				const qreal r = shape.rect.width();
				path.addEllipse(shape.p1, r, r);
				break;
			}
			case laserapp::SvgShapeType::Ellipse:
				path.addEllipse(shape.p1, shape.rect.width(), shape.rect.height());
				break;
			case laserapp::SvgShapeType::Line:
				path.moveTo(shape.p1);
				path.lineTo(shape.p2);
				break;
			case laserapp::SvgShapeType::Polyline:
			case laserapp::SvgShapeType::Polygon: {
				if (!shape.points.isEmpty()) {
					path.moveTo(shape.points[0]);
					for (int p = 1; p < shape.points.size(); ++p) {
						path.lineTo(shape.points[p]);
					}
					if (shape.type == laserapp::SvgShapeType::Polygon) {
						path.closeSubpath();
					}
				}
				break;
			}
			case laserapp::SvgShapeType::Path:
				path = shape.path;
				break;
			case laserapp::SvgShapeType::Text:
			case laserapp::SvgShapeType::Image:
				break;
		}

		laserapp::IndexedItemBase *item = nullptr;
		if (shape.type == laserapp::SvgShapeType::Image) {
			// Create item with an empty pixmap first to avoid blocking the UI while loading.
			QPixmap pmEmpty;
			// If this image corresponds to an SVG element that the renderer knows about,
			// prefer to position it using the renderer's bounds (better match to full-SVG preview).
			QPointF initialTranslate = shape.translate;
			QRectF rectForItem = shape.rect;
			const bool hasTranslate = !(qFuzzyIsNull(shape.translate.x()) && qFuzzyIsNull(shape.translate.y()));
			const bool hasLocalOffset = !(qFuzzyIsNull(shape.rect.x()) && qFuzzyIsNull(shape.rect.y()));
			const bool allowRendererBounds = !hasTranslate && !hasLocalOffset;
			if (allowRendererBounds && !shape.id.isEmpty() && renderer_ && renderer_->isValid()) {
				QRectF b = renderer_->boundsOnElement(shape.id);
				if (b.isValid()) {
					// Try to rasterize the element and compute a tight non-transparent
					// bounding box to better match full-SVG rendering (avoids
					// placement differences due to strokes, masks, or filters).
					const double pxPerMm = static_cast<double>(qMax(1, rasterDpi_)) / 25.4;
					int wPx = qCeil(std::max(1.0, b.width()) * pxPerMm);
					int hPx = qCeil(std::max(1.0, b.height()) * pxPerMm);
					QSize targetPx = svg_image_utils::clampRasterSize(wPx, hPx);
					// Prefer rendering using the original loaded SVG bytes so that
					// element-level rendering sees original <defs> (masks/filters).
					QSvgRenderer *elementR = nullptr;
					QSvgRenderer localFromRaw(callerSvgBytes);
					if (!callerSvgBytes.isEmpty() && localFromRaw.isValid()) {
						elementR = &localFromRaw;
					}
					if (!elementR && renderer_ && renderer_->isValid()) elementR = renderer_.get();
					if (targetPx.isEmpty() && elementR) targetPx = elementR->defaultSize();
					if (targetPx.isEmpty()) targetPx = QSize(512, 512);
					QImage bootImg(targetPx, QImage::Format_ARGB32);
					bootImg.fill(Qt::transparent);
					if (elementR) {
						QPainter p(&bootImg);
						p.setRenderHint(QPainter::Antialiasing, true);
						p.setRenderHint(QPainter::SmoothPixmapTransform, true);
						p.translate(-b.left(), -b.top());
						double sx = double(targetPx.width()) / b.width();
						double sy = double(targetPx.height()) / b.height();
						p.scale(sx, sy);
						elementR->render(&p, shape.id);
					}
					// compute non-transparent bbox in pixel coords
					int minx = targetPx.width(), miny = targetPx.height(), maxx = -1, maxy = -1;
					for (int yy = 0; yy < bootImg.height(); ++yy) {
						const QRgb *row = reinterpret_cast<const QRgb*>(bootImg.constScanLine(yy));
						for (int xx = 0; xx < bootImg.width(); ++xx) {
							if (qAlpha(row[xx]) != 0) {
								minx = std::min(minx, xx);
								miny = std::min(miny, yy);
								maxx = std::max(maxx, xx);
								maxy = std::max(maxy, yy);
							}
						}
					}
					if (maxx >= 0 && maxy >= 0) {
						double sx = double(targetPx.width()) / b.width();
						double sy = double(targetPx.height()) / b.height();
						QRectF docRect(
							b.left() + double(minx) / sx,
							b.top() + double(miny) / sy,
							double(maxx - minx + 1) / sx,
							double(maxy - miny + 1) / sy);
						initialTranslate = QPointF(docRect.left(), docRect.top());
						rectForItem = QRectF(0.0, 0.0, docRect.width(), docRect.height());
					} else {
						initialTranslate = QPointF(b.left(), b.top());
						rectForItem = QRectF(0.0, 0.0, b.width(), b.height());
					}
				}
			}
			auto *img = new laserapp::ImageItem(i, pmEmpty, rectForItem, initialTranslate, shape.hasClipPath, shape.clipPath);
			// If a non-identity transform was preserved on the shape (rotation/scale), apply it to the
			// QGraphicsItem so the visual placement matches the original SVG transform semantics.
			// Strip any translation component before applying the transform to avoid double-applying
			// position (translation is handled via `shape.translate` / setPos).
			if (!shape.transform.isIdentity()) {
				QTransform affine = shape.transform;
				affine.setMatrix(affine.m11(), affine.m12(), affine.m13(),
							affine.m21(), affine.m22(), affine.m23(),
							0.0, 0.0, affine.m33());
				img->setTransform(affine);
			}
			// Start background load of the real image (QImage) to avoid creating QPixmap on worker thread.
			// Implement a worker-friendly image loader that returns QImage (no QPixmap creation on worker thread).
			auto loaderImage = [this](const QString &hrefRaw, const QSizeF &sizeHint, const QString &elementId) -> QImage {
				QString href = hrefRaw.trimmed();
				if (href.isEmpty()) return QImage();

				// If this image corresponds to an element in the currently-loaded SVG, rasterize
				// the element via the shared renderer so masks/clip-paths/filters are honored.
				if (!elementId.isEmpty() && renderer_ && renderer_->isValid()) {
					QSize targetPx;
					if (sizeHint.isValid() && sizeHint.width() > 0 && sizeHint.height() > 0) {
						const double pxPerMm = static_cast<double>(qMax(1, rasterDpi_)) / 25.4;
						const int wPx = qCeil(sizeHint.width() * pxPerMm);
						const int hPx = qCeil(sizeHint.height() * pxPerMm);
						targetPx = svg_image_utils::clampRasterSize(wPx, hPx);
					}
					if (targetPx.isEmpty()) targetPx = renderer_->defaultSize();
					if (targetPx.isEmpty()) targetPx = QSize(512, 512);
					QImage img(targetPx, QImage::Format_ARGB32);
					img.fill(Qt::transparent);
					QPainter p(&img);
					p.setRenderHint(QPainter::Antialiasing, true);
					p.setRenderHint(QPainter::SmoothPixmapTransform, true);
					QRectF bounds = renderer_->boundsOnElement(elementId);
					if (bounds.isValid() && bounds.width() > 0 && bounds.height() > 0) {
						p.translate(-bounds.left(), -bounds.top());
						double sx = double(targetPx.width()) / bounds.width();
						double sy = double(targetPx.height()) / bounds.height();
						p.scale(sx, sy);
					}
					// Render element in-place (fallback):
					renderer_->render(&p, elementId);
					// NOTE: consider using full-document render-and-crop if masks/clipPaths are expected here.
					return img;
				}

				// data: URI
				if (href.startsWith("data:", Qt::CaseInsensitive)) {
					const int comma = href.indexOf(',');
					if (comma > 0) {
						const QString meta = href.left(comma);
						QString payload = href.mid(comma + 1);
						payload = QUrl::fromPercentEncoding(payload.toUtf8());
						static const QRegularExpression reWhitespace2(QStringLiteral("\\s+"));
						payload.remove(reWhitespace2);
						QByteArray bytes;
						if (meta.contains("base64", Qt::CaseInsensitive)) bytes = QByteArray::fromBase64(payload.toUtf8());
						else bytes = payload.toUtf8();
						QBuffer buf(&bytes);
						buf.open(QIODevice::ReadOnly);
						QImageReader r;
						r.setDevice(&buf);
						r.setAutoTransform(true);
						QImage img = r.read();
						if (!img.isNull()) return img.convertToFormat(QImage::Format_ARGB32);
						return QImage();
					}
					return QImage();
				}

				QUrl url(href);
				QString localPath;
				const QString scheme = url.scheme().toLower();
				if (scheme == "http" || scheme == "https") {
					const QString cached = svg_image_utils::downloadRemoteToCache(url);
					if (!cached.isEmpty()) localPath = cached;
					else return QImage();
				} else if (url.isValid() && url.isLocalFile()) {
					localPath = url.toLocalFile();
				} else {
					localPath = href;
				}

				if (!localPath.isEmpty() && QDir::isRelativePath(localPath) && !resourceBaseDir_.isEmpty()) {
					localPath = QDir(resourceBaseDir_).filePath(localPath);
				}

				if (localPath.isEmpty() || !QFileInfo::exists(localPath)) return QImage();

				// If SVG, rasterize
				if (QFileInfo(localPath).suffix().compare("svg", Qt::CaseInsensitive) == 0) {
					QFile f(localPath);
					if (!f.open(QIODevice::ReadOnly)) return QImage();
					const QByteArray bytes = f.readAll();
					QSvgRenderer r(bytes);
					if (!r.isValid()) return QImage();
					QSize targetPx;
					if (sizeHint.isValid() && sizeHint.width() > 0 && sizeHint.height() > 0) {
						const double pxPerMm = static_cast<double>(qMax(1, rasterDpi_)) / 25.4;
						const int wPx = qCeil(sizeHint.width() * pxPerMm);
						const int hPx = qCeil(sizeHint.height() * pxPerMm);
						targetPx = svg_image_utils::clampRasterSize(wPx, hPx);
					}
					if (targetPx.isEmpty()) targetPx = QSize(512, 512);
					QImage img(targetPx, QImage::Format_ARGB32);
					img.fill(Qt::transparent);
					QPainter p(&img);
					p.setRenderHint(QPainter::Antialiasing, true);
					p.setRenderHint(QPainter::SmoothPixmapTransform, true);
					r.render(&p, QRectF(QPointF(0, 0), QSizeF(targetPx)));
					return img;
				}

				// Regular raster image
				QImageReader reader(localPath);
				reader.setAutoTransform(true);
				QImage img = reader.read();
				if (!img.isNull()) return img.convertToFormat(QImage::Format_ARGB32);
				return QImage();
			};
			img->onHrefEdited = [this](int shapeIndex, const QString &newHref) {
				if (!structuredMode_ || !hasStructuredDocCache_) return;
				if (shapeIndex < 0 || shapeIndex >= structuredDocCache_.shapes.size()) return;
				laserapp::SvgShape s = structuredDocCache_.shapes[shapeIndex];
				if (s.type != laserapp::SvgShapeType::Image) return;
				s.href = newHref;
				// Keep cache consistent until main window rebuilds structured view.
				structuredDocCache_.shapes[shapeIndex] = s;
				auto cb = onShapeEdited;
				QTimer::singleShot(0, [cb, shapeIndex, s]() {
					if (cb) cb(shapeIndex, s, QStringLiteral("Image href updated"));
				});
			};



			const QString hrefCopy = shape.href;
			const QSizeF sizeHint = shape.rect.size();
			const QString hrefPath = QUrl::fromPercentEncoding(hrefCopy.toUtf8());
			const QString hrefExt = QFileInfo(hrefPath).suffix().trimmed().toLower();
			const bool isRaster = (hrefExt == "png" || hrefExt == "jpg" || hrefExt == "jpeg" || hrefExt == "bmp");
			
			// Always allow raster preview — a previous safe-mode for very
			// large external images was causing blank canvas issues.
			constexpr bool allowRasterPreview = true;
#ifdef QT_DEBUG
			qDebug() << "Image shape" << i << "href:" << hrefCopy << "isRaster:" << isRaster << "allowPreview:" << allowRasterPreview;
#endif
			if (isRaster && !allowRasterPreview) {
				const int kPlaceholder = 256;
				QPixmap pm(kPlaceholder, kPlaceholder);
				pm.fill(QColor(20, 22, 28, 255));
				QPainter p(&pm);
				p.setRenderHint(QPainter::Antialiasing, true);
				p.setPen(QColor(0, 200, 220, 180));
				p.drawRect(QRectF(8, 8, kPlaceholder - 16, kPlaceholder - 16));
				p.setPen(QColor(220, 220, 220, 200));
				p.drawText(QRectF(16, 16, kPlaceholder - 32, kPlaceholder - 32), Qt::AlignCenter | Qt::TextWordWrap,
					QStringLiteral("Image preview disabled\n(safe mode)"));
				img->setPreviewAndFullImage(pm, QImage());
				item = img;
				continue;
			}
			if (isRaster && allowRasterPreview) {
				// Safe path: load cached preview synchronously (allowed for cached files)
				QImage syncImg;
				QUrl hrefUrl(hrefCopy);
				QString localPath;
				if (hrefUrl.isValid() && hrefUrl.isLocalFile()) {
					localPath = hrefUrl.toLocalFile();
				} else {
					localPath = hrefCopy;
				}
				if (!localPath.isEmpty() && QDir::isRelativePath(localPath) && !resourceBaseDir_.isEmpty()) {
					localPath = QDir(resourceBaseDir_).filePath(localPath);
				}
				if (!localPath.isEmpty() && QFileInfo::exists(localPath)) {
					QImageReader reader(localPath);
					reader.setAutoTransform(true);
					const int kMaxPreviewDim = 2048;
					QSize targetPx;
					if (sizeHint.isValid() && sizeHint.width() > 0 && sizeHint.height() > 0) {
						const double pxPerMm = static_cast<double>(qMax(1, rasterDpi_)) / 25.4;
						int wPx = qCeil(sizeHint.width() * pxPerMm);
						int hPx = qCeil(sizeHint.height() * pxPerMm);
						const int maxDim = std::max(wPx, hPx);
						if (maxDim > kMaxPreviewDim) {
							const double s = double(kMaxPreviewDim) / double(maxDim);
							wPx = std::max(1, int(std::lround(wPx * s)));
							hPx = std::max(1, int(std::lround(hPx * s)));
						}
						targetPx = QSize(qBound(1, wPx, kMaxPreviewDim), qBound(1, hPx, kMaxPreviewDim));
					} else {
						const QSize imgSize = reader.size();
						if (imgSize.isValid()) {
							const int maxDim = std::max(imgSize.width(), imgSize.height());
							if (maxDim > kMaxPreviewDim) {
								const double s = double(kMaxPreviewDim) / double(maxDim);
								targetPx = QSize(std::max(1, int(std::lround(imgSize.width() * s))),
											std::max(1, int(std::lround(imgSize.height() * s))));
							}
						}
					}
					if (targetPx.isValid()) reader.setScaledSize(targetPx);
					syncImg = reader.read();
#ifdef QT_DEBUG
					qDebug() << "Sync loaded cached preview:" << localPath << "size:" << syncImg.size() << "null?" << syncImg.isNull();
#endif
				}
				if (!syncImg.isNull()) {
					QImage preview = syncImg.convertToFormat(QImage::Format_ARGB32);
					// Apply raster overrides (dithering, threshold, etc.) if a mode is set
					preview = applyRasterOverridesLivePreview(std::move(preview), shape);
					QPixmap pm = QPixmap::fromImage(preview.convertToFormat(QImage::Format_ARGB32_Premultiplied));
					// Apply hue-band filtering to the preview if enabled for this shape
					pm = applyHueBandFilter(pm, shape);
#ifdef QT_DEBUG
					qDebug() << "Setting preview pixmap for shape" << i << "size:" << pm.size();
#endif
					// Skip auto-clear for file:// URLs since they're imported photos
					img->setPreviewAndFullImage(pm, syncImg, true /* skipAutoClear */);
					item = img;
					// Don't continue - fall through to add item to scene
				}
			}
			// If we didn't load a sync image, try async loading
			if (item == nullptr) {
			QFuture<QImage> futureImg = QtConcurrent::run(loaderImage, hrefCopy, sizeHint, shape.id);
			QFutureWatcher<QImage> *fwImg = new QFutureWatcher<QImage>(this);
			QPointer<QFutureWatcher<QImage>> fwPtr(fwImg);
			QPointer<laserapp::ImageItem> imgPtr(img);  // Wrap raw pointer for safety
			const uint64_t callbackGeneration = structuredGeneration_;  // Capture current generation
			connect(fwImg, &QFutureWatcher<QImage>::finished, this, [this, fwPtr, imgPtr, shape, i, callerSvgBytes, applyRasterOverridesLivePreview, applyHueBandFilter, callbackGeneration]() mutable {
				if (!fwPtr || !imgPtr) return;  // Check if watcher or image still exists
				// Check if the document has been reloaded since this callback was scheduled
				if (callbackGeneration != structuredGeneration_) {
#ifdef QT_DEBUG
					qDebug() << "Async image callback skipped: generation mismatch (expected" << callbackGeneration << "got" << structuredGeneration_ << ")";
#endif
					return;
				}
				// Safety check: ensure the image item is still in the structured items list and valid
				if (!structuredMode_ || !hasStructuredDocCache_) return;
				if (i < 0 || i >= structuredItems_.size() || structuredItems_[i] != imgPtr.data()) return;
				// Additional safety: check the index is valid in the cache
				if (i >= structuredDocCache_.shapes.size()) return;
				const QImage imgRes = fwPtr->future().result();
			// Determine if this is a user-imported raster source that should skip auto-clear.
			// Imported images are often file:// or data:image/... and should not have implicit
			// background-removal heuristics applied during normal display.
			const bool isFileUrl = shape.href.startsWith("file://", Qt::CaseInsensitive) ||
								   shape.href.startsWith("file:///", Qt::CaseInsensitive);
			const bool isRasterDataUrl = shape.href.startsWith("data:image/", Qt::CaseInsensitive) &&
				!shape.href.startsWith("data:image/svg", Qt::CaseInsensitive);
			const bool skipAutoClearForImport = isFileUrl || isRasterDataUrl;
			QImage work = imgRes.convertToFormat(QImage::Format_ARGB32);
			// Diagnostic: save pre-processed work image to help trace alpha changes
			{
				QString diagDir = QDir::tempPath(); QDir d(diagDir); if (!d.exists("AxisGlamDiagnostics")) d.mkdir("AxisGlamDiagnostics"); d.cd("AxisGlamDiagnostics"); QString out = d.filePath(QStringLiteral("work_before_%1.png").arg(i)); QImage dbg = work.convertToFormat(QImage::Format_ARGB32); int trans=0, tot=0; for (int yy=0; yy<dbg.height(); ++yy){ const QRgb *row=reinterpret_cast<const QRgb*>(dbg.constScanLine(yy)); for (int xx=0; xx<dbg.width(); ++xx){ ++tot; if (qAlpha(row[xx])==0) ++trans; } } dbg.save(out, "PNG");
			}
			int w = work.width();
			int h = work.height();
			QImage imgResProcessed = work;
			// If the parsed shape included a clip-path, apply it to the raster so
			// that document-level clipping/masks are respected (matches browser behavior).
			if (shape.hasClipPath && w > 0 && h > 0) {
				imgResProcessed = laserapp::applyClipPathMask(work, shape.clipPath, shape.rect);
				// Recompute dimensions in case mask changed the bitmap.
				w = imgResProcessed.width(); h = imgResProcessed.height();
			}
			if (w > 0 && h > 0 && !skipAutoClearForImport) {
				const int band = std::max(4, std::min(16, std::min(w,h)/32));
				QHash<uint32_t,int> counts;
				auto addPixel = [&](int x, int y){ QRgb px = reinterpret_cast<const QRgb*>(work.constScanLine(y))[x]; uint32_t key = (qRed(px)<<16) | (qGreen(px)<<8) | (qBlue(px)); counts[key]++; };
				for (int y=0;y<h;++y) {
					if (y < band || y >= h-band) {
						for (int x = 0; x < w; ++x) addPixel(x,y);
					} else {
						for (int x = 0; x < band; ++x) addPixel(x,y);
						for (int x = w-band; x < w; ++x) addPixel(x,y);
					}
				}
				uint32_t bestKey = 0; int bestCount = 0; int total = 0;
				for (auto it = counts.begin(); it != counts.end(); ++it) { total += it.value(); if (it.value() > bestCount) { bestCount = it.value(); bestKey = it.key(); } }
				bool clearedAny = false;
				if (total > 0 && double(bestCount) / double(total) >= 0.30) {
					QColor dominant((bestKey>>16)&0xff, (bestKey>>8)&0xff, bestKey&0xff);
					const int tol = 48;
					QVector<int> stackX; stackX.reserve(w*h/10);
					QVector<int> stackY; stackY.reserve(w*h/10);
					QByteArray visited(w*h, 0);
					for (int x=0;x<w;++x) {
						QRgb pxTop = reinterpret_cast<const QRgb*>(work.constScanLine(0))[x];
						int drTop = std::abs(int(qRed(pxTop)) - dominant.red());
						int dgTop = std::abs(int(qGreen(pxTop)) - dominant.green());
						int dbTop = std::abs(int(qBlue(pxTop)) - dominant.blue());
						if (drTop <= tol && dgTop <= tol && dbTop <= tol) { stackX.push_back(x); stackY.push_back(0); }
						QRgb pxBot = reinterpret_cast<const QRgb*>(work.constScanLine(h-1))[x];
						int drBot = std::abs(int(qRed(pxBot)) - dominant.red());
						int dgBot = std::abs(int(qGreen(pxBot)) - dominant.green());
						int dbBot = std::abs(int(qBlue(pxBot)) - dominant.blue());
						if (drBot <= tol && dgBot <= tol && dbBot <= tol) { stackX.push_back(x); stackY.push_back(h-1); }
					}
					for (int y=0; y<h; ++y) {
						QRgb pxL = reinterpret_cast<const QRgb*>(work.constScanLine(y))[0];
						int drL = std::abs(int(qRed(pxL)) - dominant.red());
						int dgL = std::abs(int(qGreen(pxL)) - dominant.green());
						int dbL = std::abs(int(qBlue(pxL)) - dominant.blue());
						if (drL <= tol && dgL <= tol && dbL <= tol) { stackX.push_back(0); stackY.push_back(y); }
						QRgb pxR = reinterpret_cast<const QRgb*>(work.constScanLine(y))[w-1];
						int drR = std::abs(int(qRed(pxR)) - dominant.red());
						int dgR = std::abs(int(qGreen(pxR)) - dominant.green());
						int dbR = std::abs(int(qBlue(pxR)) - dominant.blue());
						if (drR <= tol && dgR <= tol && dbR <= tol) { stackX.push_back(w-1); stackY.push_back(y); }
					}
					int cleared = 0;
					while (!stackX.isEmpty()) {
						int x = stackX.back(); stackX.pop_back();
						int y = stackY.back(); stackY.pop_back();
						int idx = y*w + x;
						if (visited[idx]) continue;
						visited[idx] = 1;
						QRgb &rw = reinterpret_cast<QRgb*>(work.scanLine(y))[x];
						cleared++;
						rw = qRgba(qRed(rw), qGreen(rw), qBlue(rw), 0);
						if (x+1 < w) {
							QRgb np = reinterpret_cast<const QRgb*>(work.constScanLine(y))[x+1];
							int dr = std::abs(int(qRed(np)) - dominant.red());
							int dg = std::abs(int(qGreen(np)) - dominant.green());
							int db = std::abs(int(qBlue(np)) - dominant.blue());
							if (dr <= tol && dg <= tol && db <= tol) { stackX.push_back(x+1); stackY.push_back(y); }
						}
						if (x-1 >= 0) {
							QRgb np = reinterpret_cast<const QRgb*>(work.constScanLine(y))[x-1];
							int dr = std::abs(int(qRed(np)) - dominant.red());
							int dg = std::abs(int(qGreen(np)) - dominant.green());
							int db = std::abs(int(qBlue(np)) - dominant.blue());
							if (dr <= tol && dg <= tol && db <= tol) { stackX.push_back(x-1); stackY.push_back(y); }
						}
						if (y+1 < h) {
							QRgb np = reinterpret_cast<const QRgb*>(work.constScanLine(y+1))[x];
							int dr = std::abs(int(qRed(np)) - dominant.red());
							int dg = std::abs(int(qGreen(np)) - dominant.green());
							int db = std::abs(int(qBlue(np)) - dominant.blue());
							if (dr <= tol && dg <= tol && db <= tol) { stackX.push_back(x); stackY.push_back(y+1); }
						}
						if (y-1 >= 0) {
							QRgb np = reinterpret_cast<const QRgb*>(work.constScanLine(y-1))[x];
							int dr = std::abs(int(qRed(np)) - dominant.red());
							int dg = std::abs(int(qGreen(np)) - dominant.green());
							int db = std::abs(int(qBlue(np)) - dominant.blue());
							if (dr <= tol && dg <= tol && db <= tol) { stackX.push_back(x); stackY.push_back(y-1); }
						}
					}
					if (cleared > 0) { clearedAny = true;
#ifdef QT_DEBUG
						qDebug() << "Auto-cleared background color" << dominant << "count" << bestCount << "of" << total << "cleared" << cleared;
#endif
					}
				}
				if (!clearedAny) {
					// Try large dark components like before
					QByteArray visited2(w*h, 0);
					int bestCompSize = 0;
					QRect bestRect;
					auto isDarkPixel = [&](int px)->bool{
						int b = (qRed(px) + qGreen(px) + qBlue(px)) / 3;
						return b < 96;
					};
					QVector<int> sx; sx.reserve(1024);
					QVector<int> sy; sy.reserve(1024);
					for (int yy = 0; yy < h; ++yy) {
						const QRgb *row = reinterpret_cast<const QRgb*>(work.constScanLine(yy));
						for (int xx = 0; xx < w; ++xx) {
							int idx = yy*w + xx;
							if (visited2[idx]) continue;
							if (!isDarkPixel(row[xx])) continue;
							sx.clear(); sy.clear(); sx.push_back(xx); sy.push_back(yy);
							int compCount = 0;
							int minx = xx, miny = yy, maxx = xx, maxy = yy;
							while (!sx.isEmpty()) {
								int cx = sx.back(); sx.pop_back();
								int cy = sy.back(); sy.pop_back();
								int cidx = cy*w + cx;
								if (visited2[cidx]) continue;
								visited2[cidx] = 1;
								++compCount;
								minx = std::min(minx, cx); miny = std::min(miny, cy); maxx = std::max(maxx, cx); maxy = std::max(maxy, cy);
								if (cx+1 < w) {
									int nidx = cy*w + (cx+1);
									if (!visited2[nidx]) {
										QRgb np = reinterpret_cast<const QRgb*>(work.constScanLine(cy))[cx+1];
										if (isDarkPixel(np)) { sx.push_back(cx+1); sy.push_back(cy); }
									}
								}
								if (cx-1 >= 0) {
									int nidx = cy*w + (cx-1);
									if (!visited2[nidx]) {
										QRgb np = reinterpret_cast<const QRgb*>(work.constScanLine(cy))[cx-1];
										if (isDarkPixel(np)) { sx.push_back(cx-1); sy.push_back(cy); }
									}
								}
								if (cy+1 < h) {
									int nidx = (cy+1)*w + cx;
									if (!visited2[nidx]) {
										QRgb np = reinterpret_cast<const QRgb*>(work.constScanLine(cy+1))[cx];
										if (isDarkPixel(np)) { sx.push_back(cx); sy.push_back(cy+1); }
									}
								}
								if (cy-1 >= 0) {
									int nidx = (cy-1)*w + cx;
									if (!visited2[nidx]) {
										QRgb np = reinterpret_cast<const QRgb*>(work.constScanLine(cy-1))[cx];
										if (isDarkPixel(np)) { sx.push_back(cx); sy.push_back(cy-1); }
									}
								}
							}
							if (compCount > bestCompSize) {
								bestCompSize = compCount;
								bestRect = QRect(minx, miny, maxx - minx + 1, maxy - miny + 1);
							}
						}
					}
					const int imgArea = w * h;
					if (bestCompSize > 0 && double(bestCompSize) / double(imgArea) >= 0.01) {
						double rectArea = double(bestRect.width()) * double(bestRect.height());
						double fillRatio = double(bestCompSize) / std::max(1.0, rectArea);
						if (fillRatio >= 0.60) {
							int cleared2 = 0;
							for (int ry = bestRect.top(); ry <= bestRect.bottom(); ++ry) {
								QRgb *row = reinterpret_cast<QRgb*>(work.scanLine(ry));
								for (int rx = bestRect.left(); rx <= bestRect.right(); ++rx) {
									int idx = ry*w + rx;
									if (visited2[idx]) {
										row[rx] = qRgba(qRed(row[rx]), qGreen(row[rx]), qBlue(row[rx]), 0);
										++cleared2;
									}
								}
							}
#ifdef QT_DEBUG
							if (cleared2 > 0) qDebug() << "Auto-cleared large dark component" << bestRect << "pixels" << cleared2 << "fillRatio" << fillRatio;
#endif
						}
					}
				}
			}
				if (imgPtr && !imgResProcessed.isNull()) {
					// Create a smaller preview pixmap immediately so the UI can display
					// something quickly without blocking on a large GPU upload.
					const int maxPreviewDim = 1024;
					QImage previewImg = imgResProcessed;
					if (previewImg.width() > maxPreviewDim || previewImg.height() > maxPreviewDim) {
						previewImg = imgResProcessed.scaled(maxPreviewDim, maxPreviewDim, Qt::KeepAspectRatio, Qt::SmoothTransformation);
					}
					// Try to remove opaque uniform background by flood-filling corners (if they agree).
					auto removeBg = [&](QImage &img)->bool {
					if (img.isNull()) return false;
					QImage work = img.convertToFormat(QImage::Format_ARGB32);
					int w = work.width(); int h = work.height(); if (w<=0||h<=0) return false;
					int samp = std::max(1, std::min(16, w/64));
					auto sampleAvg = [&](int sx,int sy,int sw,int sh){ long long r=0,g=0,b=0,c=0; for (int yy=sy; yy<sy+sh && yy<h; ++yy){ const QRgb *row=reinterpret_cast<const QRgb*>(work.constScanLine(yy)); for (int xx=sx; xx<sx+sw && xx<w; ++xx){ QRgb px=row[xx]; r+=qRed(px); g+=qGreen(px); b+=qBlue(px); ++c; } } if (c==0) return QColor(0,0,0); return QColor(int(r/c),int(g/c),int(b/c)); };
					QColor tl = sampleAvg(0,0,samp,samp), tr = sampleAvg(std::max(0,w-samp),0,samp,samp), bl = sampleAvg(0,std::max(0,h-samp),samp,samp), br = sampleAvg(std::max(0,w-samp),std::max(0,h-samp),samp,samp);
					auto similar=[&](const QColor &a,const QColor &b){ return (qAbs(a.red()-b.red())+qAbs(a.green()-b.green())+qAbs(a.blue()-b.blue()))<48; };
					QColor bg = tl; int agree=1; if (similar(tr,bg)) ++agree; if (similar(bl,bg)) ++agree; if (similar(br,bg)) ++agree; if (agree<2) return false;
					// Only attempt flood-fill removal for light backgrounds. Avoid clearing
					// when the corner color is dark: that risks removing legitimate dark content.
					int bgBrightness = (bg.red() + bg.green() + bg.blue()) / 3;
					if (bgBrightness < 200) return false;
					const int tol=48; QVector<int> sxv; sxv.reserve(w*h/8); QVector<int> syv; syv.reserve(w*h/8); auto pushIf=[&](int xx,int yy){ if (xx<0||xx>=w||yy<0||yy>=h) return; QRgb px=reinterpret_cast<const QRgb*>(work.constScanLine(yy))[xx]; int dr=std::abs(int(qRed(px))-bg.red()); int dg=std::abs(int(qGreen(px))-bg.green()); int db=std::abs(int(qBlue(px))-bg.blue()); if (dr<=tol && dg<=tol && db<=tol) { sxv.push_back(xx); syv.push_back(yy); } };
					pushIf(0,0); pushIf(w-1,0); pushIf(0,h-1); pushIf(w-1,h-1);
						QByteArray vis(w*h,0);
						int cleared=0;
						while(!sxv.isEmpty()){
							int x=sxv.back(); sxv.pop_back();
							int y=syv.back(); syv.pop_back();
							int idx=y*w+x; if (vis[idx]) continue; vis[idx]=1;
							QRgb &rw=reinterpret_cast<QRgb*>(work.scanLine(y))[x];
							int dr=std::abs(int(qRed(rw))-bg.red());
							int dg=std::abs(int(qGreen(rw))-bg.green());
							int db=std::abs(int(qBlue(rw))-bg.blue());
							if (dr<=tol && dg<=tol && db<=tol) {
								rw = qRgba(qRed(rw), qGreen(rw), qBlue(rw), 0);
								++cleared;
								if (x+1<w) pushIf(x+1,y);
								if (x-1>=0) pushIf(x-1,y);
								if (y+1<h) pushIf(x,y+1);
								if (y-1>=0) pushIf(x,y-1);
							}
						}
						if (cleared>0) {
							double frac=double(cleared)/(double(w)*double(h));
#ifdef QT_DEBUG
							qDebug() << "Flood cleared" << cleared << "pixels (frac" << frac << ")";
#endif
							// Safety: if we cleared almost everything, revert. This prevents blank canvases.
							if (frac >= 0.98) {
								qWarning() << "Flood clear removed nearly all pixels; reverting";
								return false;
							}
							img = work;
							return true;
						}
					return false;
				};
				// Diagnostic: save preview before background removal
				{
					QString diagDir = QDir::tempPath(); QDir d(diagDir); if (!d.exists("AxisGlamDiagnostics")) d.mkdir("AxisGlamDiagnostics"); d.cd("AxisGlamDiagnostics"); QString out = d.filePath(QStringLiteral("preview_before_removebg_%1.png").arg(i)); QImage dbg = previewImg.convertToFormat(QImage::Format_ARGB32); int trans=0, tot=0; for (int yy=0; yy<dbg.height(); ++yy){ const QRgb *row=reinterpret_cast<const QRgb*>(dbg.constScanLine(yy)); for (int xx=0; xx<dbg.width(); ++xx){ ++tot; if (qAlpha(row[xx])==0) ++trans; } } dbg.save(out, "PNG");
				}
				bool bgRemoved = false;
				if (!skipAutoClearForImport) {
					bgRemoved = removeBg(previewImg);
				}
				// Diagnostic: save preview after background removal
				{
					QString diagDir = QDir::tempPath(); QDir d(diagDir); if (!d.exists("AxisGlamDiagnostics")) d.mkdir("AxisGlamDiagnostics"); d.cd("AxisGlamDiagnostics"); QString out = d.filePath(QStringLiteral("preview_after_removebg_%1.png").arg(i)); QImage dbg = previewImg.convertToFormat(QImage::Format_ARGB32); int trans=0, tot=0; for (int yy=0; yy<dbg.height(); ++yy){ const QRgb *row=reinterpret_cast<const QRgb*>(dbg.constScanLine(yy)); for (int xx=0; xx<dbg.width(); ++xx){ ++tot; if (qAlpha(row[xx])==0) ++trans; } } dbg.save(out, "PNG");
				}
#ifdef QT_DEBUG
				if (bgRemoved) qDebug() << "Preview background removed by flood-fill";
#endif
				QPixmap pmPreview = QPixmap::fromImage(previewImg.convertToFormat(QImage::Format_ARGB32_Premultiplied));
				// Apply hue-band filtering to preview if enabled for this shape
				pmPreview = applyHueBandFilter(pmPreview, shape);
					// Store the preview pixmap and retain the full-resolution QImage
					// inside the item for on-demand conversion to QPixmap.
					// If a renderer is available and this shape had an element id, log renderer bounds to help
				// understand placement differences versus structured translate.
				// Diagnostic: save processed preview to temp and log transparency stats.
				{
					QString diagDir = QDir::tempPath();
					QDir d(diagDir);
					if (!d.exists("AxisGlamDiagnostics")) d.mkdir("AxisGlamDiagnostics");
					d.cd("AxisGlamDiagnostics");
						QString outFile = d.filePath(QStringLiteral("preview_img_%1.png").arg(i));
						QImage diagImg = previewImg.convertToFormat(QImage::Format_ARGB32);
						int trans = 0; int tot = 0;
						for (int yy=0; yy<diagImg.height(); ++yy) { const QRgb *row = reinterpret_cast<const QRgb*>(diagImg.constScanLine(yy)); for (int xx=0; xx<diagImg.width(); ++xx) { ++tot; if (qAlpha(row[xx]) == 0) ++trans; } }
						diagImg.save(outFile, "PNG");
						// If the preview image is fully opaque, try fallbacks to reproduce
						// masks/filters that may make the element transparent when rendered
						// in-document. First prefer element-level rasterization when an
						// element id exists; otherwise fall back to a full-document
						// render-and-crop which can reproduce ancestor-applied effects.
						// Skip this entirely for user-imported raster images (file:// or
						// data:image/) — their directly-decoded pixmap is already correct
						// and re-rendering via QSvgRenderer produces partial/wrong results.
						if (trans == 0 && !skipAutoClearForImport) {
							// Determine element bounds (prefer renderer-calculated bounds when an id exists)
							QRectF bounds = shape.rect;
							QSize targetPx;
							if (!shape.id.isEmpty() && renderer_ && renderer_->isValid()) {
								bounds = renderer_->boundsOnElement(shape.id);
							}
							// Compute a reasonable raster target size when bounds are available
							if (bounds.isValid() && bounds.width() > 0 && bounds.height() > 0) {
								const double pxPerMm = static_cast<double>(qMax(1, rasterDpi_)) / 25.4;
								int wPx = qCeil(std::max(1.0, bounds.width()) * pxPerMm);
								int hPx = qCeil(std::max(1.0, bounds.height()) * pxPerMm);
								targetPx = svg_image_utils::clampRasterSize(wPx, hPx);
							}
							if (targetPx.isEmpty() && renderer_ && renderer_->isValid()) targetPx = renderer_->defaultSize();
							if (targetPx.isEmpty()) targetPx = QSize(512,512);

							// First try rasterizing an isolated element SVG that includes <defs>
							// from the original loaded bytes. This preserves masks/filters
							// that are referenced from defs but applied at ancestor/group level.
							QImage elImg;
								if (!callerSvgBytes.isEmpty()) {
									QByteArray iso = svg_image_utils::buildIsolatedElementSvgBytes(callerSvgBytes, shape.id, bounds);
									if (!iso.isEmpty()) {
										// Save isolated SVG bytes for inspection
										QDir dtmp(QStandardPaths::writableLocation(QStandardPaths::TempLocation));
										dtmp.cdUp(); // ensure base
										dtmp.mkpath("AxisGlamDiagnostics");
										const QString isoPath = dtmp.filePath(QStringLiteral("AxisGlamDiagnostics/iso_%1.svg").arg(shape.id));
										QFile fout(isoPath);
										if (fout.open(QIODevice::WriteOnly)) {
											fout.write(iso);
											fout.close();
										} else {
											qWarning() << "Failed to write isolated SVG" << isoPath;
										}
									} else {
										// Write a diagnostic note indicating isolated builder returned empty.
										QDir dtmp(QStandardPaths::writableLocation(QStandardPaths::TempLocation));
										dtmp.cdUp(); dtmp.mkpath("AxisGlamDiagnostics");
										const QString notePath = dtmp.filePath(QStringLiteral("AxisGlamDiagnostics/iso_failed_%1.txt").arg(shape.id));
										QFile fout2(notePath);
										if (fout2.open(QIODevice::WriteOnly)) {
											QTextStream ts(&fout2);
											ts << "isolated SVG builder returned empty for element id: " << shape.id << "\n";
											if (renderer_ && renderer_->isValid()) {
												QRectF rb = renderer_->boundsOnElement(shape.id);
												ts << "renderer bounds: " << rb.x() << "," << rb.y() << "," << rb.width() << "," << rb.height() << "\n";
											}
											ts << "callerSvgBytes length: " << callerSvgBytes.size() << "\n";
											fout2.close();
										}
									}
								if (!iso.isEmpty()) {
									// Try in-process Cairo/librsvg rasterization first (more accurate for masks/filters).
									QImage cairoImg;
									bool cairoOk = laserapp::renderSvgBytesWithCairo(iso, cairoImg, targetPx);
									if (cairoOk && !cairoImg.isNull()) {
										elImg = cairoImg.convertToFormat(QImage::Format_ARGB32);
									} else {
										QString pngUrl = svg_image_utils::rasterizeSvgBytesToCachedPngUrl(iso, targetPx);
#ifdef QT_DEBUG
										qDebug() << "Cairo failed; fallback cached pngUrl:" << pngUrl;
#endif
										if (!pngUrl.isEmpty()) {
											// pngUrl is file:// or local path; try to load it.
											QUrl u(pngUrl);
											QString path = (u.isLocalFile() ? u.toLocalFile() : pngUrl);
											QImage tmp; tmp.load(path);
											if (!tmp.isNull()) {
												elImg = tmp.convertToFormat(QImage::Format_ARGB32);
											}
										}
									}
								}
							}
							// Fallback: render element using the QSvgRenderer if isolated raster failed.
							if (elImg.isNull() && renderer_ && renderer_->isValid()) {
								elImg = QImage(targetPx, QImage::Format_ARGB32);
								elImg.fill(Qt::transparent);
								QPainter p(&elImg);
								p.setRenderHint(QPainter::Antialiasing, true);
								p.setRenderHint(QPainter::SmoothPixmapTransform, true);
								if (bounds.isValid() && bounds.width() > 0 && bounds.height() > 0) {
									p.translate(-bounds.left(), -bounds.top());
									double sx = double(targetPx.width()) / bounds.width();
									double sy = double(targetPx.height()) / bounds.height();
									p.scale(sx, sy);
								}
								renderer_->render(&p, shape.id);
							}
							// If the isolated/element render produced a fully-opaque image,
							// try a full-document render-and-crop (using original bytes)
							// which can sometimes reproduce mask/filter composition.
							bool hasTransparent = false;
							for (int yy = 0; yy < elImg.height() && !hasTransparent; ++yy) {
								const QRgb *row = reinterpret_cast<const QRgb*>(elImg.constScanLine(yy));
								for (int xx = 0; xx < elImg.width(); ++xx) {
									if (qAlpha(row[xx]) == 0) { hasTransparent = true; break; }
								}
							}
							if (!hasTransparent) {
								// Choose a renderer: prefer raw bytes so defs are preserved.
								std::unique_ptr<QSvgRenderer> tempFullR;
								QSvgRenderer *useR = nullptr;
								if (!callerSvgBytes.isEmpty()) {
									tempFullR = std::make_unique<QSvgRenderer>(callerSvgBytes);
									if (tempFullR->isValid()) useR = tempFullR.get();
								}
								if (!useR && renderer_ && renderer_->isValid()) useR = renderer_.get();
								if (useR && useR->isValid()) {
									QSize fullTarget = useR->defaultSize();
									if (fullTarget.isEmpty()) fullTarget = QSize(2048, 2048);
									fullTarget = svg_image_utils::clampRasterSize(fullTarget.width(), fullTarget.height());
									QImage fullImg(fullTarget, QImage::Format_ARGB32);
									fullImg.fill(Qt::transparent);
									// Prefer a full-document Cairo/librsvg rasterization when available
									// as it often reproduces masks/filters that QSvgRenderer misses.
									bool fullCairoOk = false;
									if (!callerSvgBytes.isEmpty()) {
										QImage cairoFull;
										fullCairoOk = laserapp::renderSvgBytesWithCairo(callerSvgBytes, cairoFull, fullTarget);
										if (fullCairoOk && !cairoFull.isNull()) {
											fullImg = cairoFull.convertToFormat(QImage::Format_ARGB32);
										}
									}
									if (!fullCairoOk) {
										QPainter p(&fullImg);
										p.setRenderHint(QPainter::Antialiasing, true);
										p.setRenderHint(QPainter::SmoothPixmapTransform, true);
										useR->render(&p);
									}
									// Map element bounds (document coords) into pixel rect on fullImg
									const QRectF vb = useR->viewBoxF();
									QRect pixelRect;
									if (vb.isValid() && vb.width() > 0 && vb.height() > 0) {
										const double sx = double(fullImg.width()) / vb.width();
										const double sy = double(fullImg.height()) / vb.height();
										int lx = qBound(0, int(std::floor((bounds.left() - vb.left()) * sx)), fullImg.width()-1);
										int ty = qBound(0, int(std::floor((bounds.top() - vb.top()) * sy)), fullImg.height()-1);
										int rx = qBound(0, int(std::ceil((bounds.right() - vb.left()) * sx)), fullImg.width());
										int by = qBound(0, int(std::ceil((bounds.bottom() - vb.top()) * sy)), fullImg.height());
										if (rx > lx && by > ty) pixelRect = QRect(lx, ty, rx - lx, by - ty);
									} else {
										// No viewBox: assume 1:1 mapping
										int lx = qBound(0, int(std::floor(bounds.left())), fullImg.width()-1);
										int ty = qBound(0, int(std::floor(bounds.top())), fullImg.height()-1);
										int rx = qBound(0, int(std::ceil(bounds.right())), fullImg.width());
										int by = qBound(0, int(std::ceil(bounds.bottom())), fullImg.height());
										if (rx > lx && by > ty) pixelRect = QRect(lx, ty, rx - lx, by - ty);
									}
									if (pixelRect.isValid() && !pixelRect.isEmpty()) {
										QImage crop = fullImg.copy(pixelRect).convertToFormat(QImage::Format_ARGB32);
										// Check if crop contains any non-transparent pixels
										bool found = false;
										for (int yy = 0; yy < crop.height() && !found; ++yy) {
											const QRgb *row = reinterpret_cast<const QRgb*>(crop.constScanLine(yy));
											for (int xx = 0; xx < crop.width(); ++xx) {
												if (qAlpha(row[xx]) != 0) { found = true; break; }
											}
										}
										if (found) {
											// Use this crop as the element image
											elImg = crop;
										}
									}
								}
							}

							// compute non-transparent bbox
							int minx = elImg.width(), miny = elImg.height(), maxx = -1, maxy = -1;
							for (int yy = 0; yy < elImg.height(); ++yy) {
								const QRgb *row = reinterpret_cast<const QRgb*>(elImg.constScanLine(yy));
								for (int xx = 0; xx < elImg.width(); ++xx) {
									if (qAlpha(row[xx]) != 0) {
										minx = std::min(minx, xx);
										miny = std::min(miny, yy);
										maxx = std::max(maxx, xx);
										maxy = std::max(maxy, yy);
									}
								}
							}
							if (maxx >= 0 && maxy >= 0) {
								QRect pixelRect(minx, miny, maxx - minx + 1, maxy - miny + 1);
								QImage cropped = elImg.copy(pixelRect).convertToFormat(QImage::Format_ARGB32_Premultiplied);
								QPixmap pm2 = QPixmap::fromImage(cropped);
#ifdef QT_DEBUG
								qDebug() << "Renderer element fallback: replacing preview for shape" << i << "with element crop pixelRect" << pixelRect;
#endif
								pmPreview = pm2;
								imgResProcessed = elImg; // keep full element raster as full image
							}
						}
				}
				// Always-live raster preview: apply per-image raster overrides to the displayed bitmap.
				// Keep this responsive by capping the processed full image size.
				// Note: rasterModeOverride > 0 means a valid dither/halftone mode is selected
				// rasterModeOverride <= 0 means "None" or GrayscalePower (which should show original)
				if (shape.type == laserapp::SvgShapeType::Image && shape.rasterModeOverride > 0 && !imgResProcessed.isNull()) {
					QImage fullForItem = imgResProcessed.convertToFormat(QImage::Format_ARGB32);
					const int maxFullDim = 2048;
					if (fullForItem.width() > maxFullDim || fullForItem.height() > maxFullDim) {
						fullForItem = fullForItem.scaled(maxFullDim, maxFullDim, Qt::KeepAspectRatio, Qt::SmoothTransformation);
					}
					// Reuse the preview background remover to keep the processed full image consistent.
					if (!skipAutoClearForImport) {
						removeBg(fullForItem);
					}
					fullForItem = applyRasterOverridesLivePreview(std::move(fullForItem), shape);

					QImage previewForItem = fullForItem;
					const int maxPreviewDim2 = 1024;
					if (previewForItem.width() > maxPreviewDim2 || previewForItem.height() > maxPreviewDim2) {
						previewForItem = previewForItem.scaled(maxPreviewDim2, maxPreviewDim2, Qt::KeepAspectRatio, Qt::SmoothTransformation);
					}
					pmPreview = QPixmap::fromImage(previewForItem.convertToFormat(QImage::Format_ARGB32_Premultiplied));
					pmPreview = applyHueBandFilter(pmPreview, shape);
					imgResProcessed = fullForItem;
				}

				// If hue-band is enabled for this shape, apply the same filter to the stored full image
				if (shape.hueBandEnabled && !imgResProcessed.isNull()) {
					QPixmap fullPm = QPixmap::fromImage(imgResProcessed.convertToFormat(QImage::Format_ARGB32));
					QPixmap filteredFullPm = applyHueBandFilter(fullPm, shape);
					imgResProcessed = filteredFullPm.toImage().convertToFormat(QImage::Format_ARGB32);
				}
				// Skip auto-clear for file:// URL imports (photos should keep their backgrounds)
				// Final safety check before accessing the image item
				if (!imgPtr) {
#ifdef QT_DEBUG
					qDebug() << "Image item was deleted during async processing, aborting callback for shape" << i;
#endif
					return;
				}
				imgPtr.data()->setPreviewAndFullImage(pmPreview, imgResProcessed, skipAutoClearForImport);
					// Previously we enqueued deferred conversions here which
					// could race with thread shutdown or event posting internals
					// and cause crashes. To be safe, keep the full QImage stored
					// inside the item and perform conversion only on-demand
					// (double-click / explicit request).
				}
				// Intentionally do NOT delete the watcher here. It is parented to
				// `this` and will be cleaned up when the view is destroyed. Deleting
				// or posting delete events here previously correlated with crashes
				// inside Qt's event-post handling; avoid that surface for now and
				// rely on the parent to free the watcher.
#ifdef QT_DEBUG
				qDebug() << "Image loader finished: fwPtr=" << fwPtr.data() << "(retaining watcher; parented)" << "currentThread=" << QThread::currentThread();
#endif
			});
			fwImg->setFuture(futureImg);
			// For async loading, don't set item = img here - the async callback will handle it
			// item = img;  // removed - async loading is fire-and-forget
			} // close if (item == nullptr) for async loading
			// If we did sync loading, item is already set; otherwise it stays nullptr
			// and the image will appear when the async callback fires
			if (item == nullptr) {
				item = img; // Set item so it gets added to scene
			}
			// Set crop state and callback for BOTH sync and async loaded images
			img->setCrop(shape.cropEnabled, shape.cropRect01);
			img->onCropChanged = [this](int shapeIndex, QRectF crop01) {
#ifdef QT_DEBUG
				qDebug() << "[svg_view onCropChanged] Called with shapeIndex:" << shapeIndex << "crop01:" << crop01;
#endif
				if (!structuredMode_ || !hasStructuredDocCache_) return;
				if (shapeIndex < 0 || shapeIndex >= structuredDocCache_.shapes.size()) return;
				laserapp::SvgShape s = structuredDocCache_.shapes[shapeIndex];
				if (s.type != laserapp::SvgShapeType::Image) return;

				s.cropEnabled = true;
				s.cropPreset = 99;
				s.cropRect01 = crop01.normalized();
				// Note: shape.rect is NOT modified here. It always stores the original
				// uncropped dimensions. The crop is applied visually via cropRect01
				// and for G-code via the processing pipeline.

				structuredDocCache_.shapes[shapeIndex] = s;
				auto cb = onShapeEdited;
				QTimer::singleShot(0, [cb, shapeIndex, s]() {
					if (cb) cb(shapeIndex, s, QStringLiteral("Adjust Crop"));
				});
			};
		} else if (shape.type == laserapp::SvgShapeType::Text) {
			auto resolveTextForDisplay = [&](const laserapp::SvgShape &s) -> QString {
				const QString templ = s.varTextEnabled
					? (s.varTextTemplate.trimmed().isEmpty() ? s.text : s.varTextTemplate)
					: s.text;
				if (!s.varTextEnabled) {
					return templ;
				}
				QString out = templ;
				const QDateTime now = QDateTime::currentDateTime();
				out.replace(QStringLiteral("{date}"), now.date().toString(Qt::ISODate));
				out.replace(QStringLiteral("{time}"), now.time().toString(QStringLiteral("HH:mm")));
				out.replace(QStringLiteral("{datetime}"), now.toString(Qt::ISODate));
				if (s.varTextSerialEnabled) {
					const int n = std::max(0, s.varTextSerialStart);
					QString ns = QString::number(n);
					const int digits = std::clamp(s.varTextSerialDigits, 1, 12);
					if (ns.size() < digits) ns = QString(digits - ns.size(), QChar('0')) + ns;
					out.replace(QStringLiteral("{serial}"), ns);
					out.replace(QStringLiteral("{n}"), ns);
				}
				return out;
			};

			QFont font;
			if (!shape.fontFamily.trimmed().isEmpty()) {
				font.setFamily(shape.fontFamily.trimmed());
			}
			font.setPointSizeF((shape.fontSize > 0.0) ? shape.fontSize : 24.0);
			font.setBold(shape.fontBold);
			font.setItalic(shape.fontItalic);
			if (std::abs(shape.letterSpacing) > 1e-9) {
				font.setLetterSpacing(QFont::AbsoluteSpacing, shape.letterSpacing);
			}
			QColor c;
			if (!shape.style.fillNone && shape.style.fill.isValid()) {
				c = shape.style.fill;
			} else if (shape.style.stroke.isValid()) {
				c = shape.style.stroke;
			} else if (shape.layerIndex >= 0 && shape.layerIndex < doc.layers.size()) {
				c = doc.layers[shape.layerIndex].color;
			}
			auto *txt = new laserapp::TextItem(
				i,
				resolveTextForDisplay(shape),
				font,
				c,
				shape.textAlign,
				shape.lineHeight,
				shape.textVertical,
				shape.textArcRadius,
				shape.hasTextArcCenter,
				shape.textArcCenter,
				shape.p1,
				shape.translate);
			item = txt;
		} else {
			laserapp::SvgStyle displayStyle = shape.style;
			if (shape.layerIndex >= 0 && shape.layerIndex < doc.layers.size()) {
				const auto &layer = doc.layers[shape.layerIndex];
				if (layer.opType == laserapp::LayerOperationType::Engrave && layer.engraveMode == laserapp::EngraveMode::Fill) {
					QColor c = layer.color;
					if (!c.isValid()) {
						// Best-effort fallback if layer color is missing.
						c = displayStyle.fillNone ? displayStyle.stroke : displayStyle.fill;
					}
					if (!c.isValid()) {
						c = Qt::black;
					}
					c.setAlpha(60);
					displayStyle.fill = c;
					displayStyle.fillNone = false;
				}
			}
			auto *sh = new laserapp::ShapeItem(i, path, displayStyle, shape.translate, shape.hasClipPath, shape.clipPath);
			item = sh;
#ifdef QT_DEBUG
			// Debug logging for transform troubleshooting
			qDebug() << "[showStructured] ShapeItem" << i
					 << "path.bounds:" << path.boundingRect()
					 << "shape.translate:" << shape.translate
					 << "shape.transform:" << shape.transform;
#endif
		}

		// Apply the affine part of transform (rotation/scale/shear).
		// Translation is handled via shape.translate / item pos.
		if (!shape.transform.isIdentity()) {
			// Strip any translation from the transform - it goes in pos()
			QTransform affine = shape.transform;
			affine.setMatrix(affine.m11(), affine.m12(), affine.m13(),
						affine.m21(), affine.m22(), affine.m23(),
						0.0, 0.0, affine.m33());
			item->setTransform(affine);
#ifdef QT_DEBUG
			qDebug() << "[showStructured] Affine applied for" << i << ":" << affine;
#endif
		} else {
			item->setTransform(shape.transform);
		}
		// Visually indicate shapes that are excluded from processing/output.
		item->setOpacity(shape.outputEnabled ? 1.0 : 0.35);
		// Hide shapes on invisible layers.
		if (shape.layerIndex >= 0 && shape.layerIndex < zLayerCount
			&& !structuredDocCache_.layers[shape.layerIndex].visible) {
			item->setVisible(false);
		}
		// Apply stacking order now that the item exists.
		{
			int li = shape.layerIndex;
			if (zLayerCount > 0) {
				if (li < 0 || li >= zLayerCount) {
					// Put invalid layer indices at the bottom.
					li = zLayerCount - 1;
				}
				const int orderInLayer = zLayerCounters[li]++;
				const int layerRankFromTop = li;
				const int layerRankFromBottom = (zLayerCount - 1 - layerRankFromTop);
				const double z = double(layerRankFromBottom) * zStride + double(orderInLayer);
				item->setZValue(z);
			} else {
				item->setZValue(0.0);
			}
		}

		item->onMoved = onMoved;
		item->setSnapEnabled(snapEnabled);
		item->setSnapToObjectsEnabled(snapToObjectsEnabled_);
		item->setSnapDistance(snapDistanceMm_);
		item->setSnapDiagnosticsEnabled(snapDiagnosticsEnabled_);
		item->setGridStep((gridStep_ > 0) ? gridStep_ : kDefaultGridStep);
		scene_.addItem(item);
		structuredItems_.push_back(item);
		// Debug: log image item transforms/positions to help diagnose placement issues.
#ifdef QT_DEBUG
		if (shape.type == laserapp::SvgShapeType::Image) {
			qDebug() << "Image debug: index" << item->shapeIndex() <<
				"shape.translate" << shape.translate << "shape.transform" << shape.transform;
			qDebug() << "Image debug: item pos" << item->pos() << "item transform" << item->transform() << "sceneBR" << item->sceneBoundingRect();

				// Append placement comparison CSV to diagnostics for later analysis.
				for (const QString &baseDir : { QDir::tempPath(), QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) }) {
					QDir d(baseDir);
					if (!d.exists("AxisGlamDiagnostics")) d.mkpath("AxisGlamDiagnostics");
					d.cd("AxisGlamDiagnostics");
					const QString csvPath = d.filePath("placement.csv");
					QFile f(csvPath);
					const bool fileExists = f.exists();
					if (f.open(QIODevice::WriteOnly | QIODevice::Append)) {
						QTextStream ts(&f);
						if (!fileExists) {
							ts << "index,id,shape_translate_x,shape_translate_y,shape_rect_x,shape_rect_y,shape_rect_w,shape_rect_h,renderer_bounds_x,renderer_bounds_y,renderer_bounds_w,renderer_bounds_h,item_pos_x,item_pos_y,scene_br_x,scene_br_y,scene_br_w,scene_br_h\n";
						}
						QString id = shape.id;
						QRectF rb;
						if (!id.isEmpty() && renderer_ && renderer_->isValid()) rb = renderer_->boundsOnElement(id);
						QRectF sr = shape.rect;
						QRectF sbr;
						// For ImageItem prefer the content rect (no visual padding)
						if (auto *imgItem = dynamic_cast<laserapp::ImageItem*>(item)) {
							sbr = imgItem->sceneContentBoundingRect();
						} else {
							sbr = item->sceneBoundingRect();
						}
						ts << item->shapeIndex() << "," << id << "," \
						<< shape.translate.x() << "," << shape.translate.y() << "," \
						<< sr.x() << "," << sr.y() << "," << sr.width() << "," << sr.height() << "," \
						<< rb.x() << "," << rb.y() << "," << rb.width() << "," << rb.height() << "," \
						<< item->pos().x() << "," << item->pos().y() << "," \
						<< sbr.x() << "," << sbr.y() << "," << sbr.width() << "," << sbr.height() << "\n";
						f.close();
						qDebug() << "Wrote placement CSV row to" << csvPath;
						// Also emit a compact CSV line to stdout for easy capture/parsing.
						qDebug() << "PLACEMENT_CSV," << item->shapeIndex() << "," << id << "," \
							<< shape.translate.x() << "," << shape.translate.y() << "," \
							<< sr.x() << "," << sr.y() << "," << sr.width() << "," << sr.height() << "," \
							<< rb.x() << "," << rb.y() << "," << rb.width() << "," << rb.height() << "," \
							<< item->pos().x() << "," << item->pos().y() << "," \
							<< sbr.x() << "," << sbr.y() << "," << sbr.width() << "," << sbr.height();
					} else {
						qDebug() << "Failed to open placement CSV" << csvPath;
					}
				}
		}
#endif
	}

#ifdef QT_DEBUG
	qDebug() << "SvgView::showStructured: finished building items ms:" << _t_showStructured.elapsed();
#endif
	if (tool_ == Tool::EditNodes) {
		updateNodeHandles();
	}

	// Re-apply crop edit mode after rebuild so crop tool stays active
	if (tool_ == Tool::Crop) {
		for (auto *item : structuredItems_) {
			if (!item) continue;
			item->setFlag(QGraphicsItem::ItemIsMovable, false);
			if (auto *img = dynamic_cast<laserapp::ImageItem *>(item)) {
				img->setCropEditMode(true);
				double aspect = 0.0;
				if (hasStructuredDocCache_) {
					const int idx = img->shapeIndex();
					if (idx >= 0 && idx < structuredDocCache_.shapes.size()) {
						const int preset = structuredDocCache_.shapes[idx].cropPreset;
						switch (preset) {
							case 1: aspect = 1.0; break;
							case 2: aspect = 4.0 / 3.0; break;
							case 3: aspect = 3.0 / 2.0; break;
							case 4: aspect = 16.0 / 9.0; break;
							default: aspect = 0.0; break;
						}
					}
				}
				img->setCropAspectLock(aspect);
			}
		}
	}
}


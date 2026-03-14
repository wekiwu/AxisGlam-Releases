// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "svg_image_utils.h"
#include "raster_toolchain.h"
#include "thread_safe_delete.h"
#include "data_uri_utils.h"
#include "cairo_renderer.h"
#include <clipper2/clipper.h>

#include <QtCore/QBuffer>
#include <QtCore/QCryptographicHash>
#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QSettings>
#include <QtCore/QEventLoop>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QStandardPaths>
#include <QtCore/QTimer>
#include <QtCore/QUrl>
#include <QtCore/QXmlStreamReader>
#include <QtCore/QXmlStreamWriter>

#include <QtGui/QImageReader>
#include <QtGui/QImageWriter>
#include <QtCore/QElapsedTimer>
#include <QtGui/QPainter>
#include <QtSvg/QSvgRenderer>

#include <QtWidgets/QDialog>
#include <QtWidgets/QDialogButtonBox>
#include <QtWidgets/QDoubleSpinBox>
#include <QtWidgets/QFontComboBox>
#include <QtWidgets/QFormLayout>
#include <QtWidgets/QInputDialog>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QScrollBar>
#include <QtWidgets/QRubberBand>

#include <QtWidgets/QGraphicsSceneMouseEvent>

#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkReply>
#include <QtNetwork/QNetworkRequest>
#include <QtConcurrent/QtConcurrentRun>
#include <QFutureWatcher>

#include <QRegularExpression>

#include <cmath>
#include <limits>

namespace svg_image_utils {

constexpr qreal kDefaultGridStep = 1.0;

void splitToTranslateAndAffine(const QTransform &m, QPointF &outTranslate, QTransform &outAffine) {
	outTranslate = QPointF(m.dx(), m.dy());
	outAffine = m;
	outAffine.setMatrix(
		outAffine.m11(), outAffine.m12(), outAffine.m13(),
		outAffine.m21(), outAffine.m22(), outAffine.m23(),
		0.0, 0.0, outAffine.m33());
}

bool isUniformScaleTranslateOnly(const QTransform &t, qreal *scaleOut) {
	const qreal eps = 1e-9;
	if (std::abs(t.m12()) > eps) return false;
	if (std::abs(t.m21()) > eps) return false;
	if (std::abs(t.m13()) > eps) return false;
	if (std::abs(t.m23()) > eps) return false;
	if (std::abs(t.m31()) > eps) return false;
	if (std::abs(t.m32()) > eps) return false;
	if (std::abs(t.m33() - 1.0) > eps) return false;
	if (std::abs(t.m11() - t.m22()) > eps) return false;
	if (t.m11() <= eps) return false;
	if (scaleOut) *scaleOut = t.m11();
	return true;
}

// Offset a closed polygon using Clipper2 InflatePaths with miter joins.
QPolygonF offsetClosedPolygonMiter(const QPolygonF &inPolyClosed, double offsetMm) {
	QPolygonF poly = inPolyClosed;
	if (poly.size() >= 2 && poly.first() == poly.last()) poly.removeLast();
	if (poly.size() < 3 || std::abs(offsetMm) < 1e-12) return poly;

	using namespace Clipper2Lib;
	constexpr double kScale = 10000.0; // scale to preserve precision
	PathD subject;
	subject.reserve(poly.size());
	for (const QPointF &pt : poly) subject.push_back(PointD(pt.x() * kScale, pt.y() * kScale));

	PathsD solution = InflatePaths({subject}, offsetMm * kScale, JoinType::Miter, EndType::Polygon, 4.0);
	if (solution.empty() || solution[0].empty()) return poly;

	QPolygonF result;
	result.reserve(solution[0].size());
	for (const PointD &pt : solution[0]) result << QPointF(pt.x / kScale, pt.y / kScale);
	return result;
}

QString ensureCacheDir() {
	QString base = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
	if (base.trimmed().isEmpty()) {
		base = QDir::tempPath();
	}
	QDir d(base);
	if (!d.exists("AxisGlam")) {
		d.mkdir("AxisGlam");
	}
	d.cd("AxisGlam");
	if (!d.exists("remote_images")) {
		d.mkdir("remote_images");
	}
	d.cd("remote_images");
	return d.absolutePath();
}

QString cacheBytesToFile(const QByteArray &bytes, const QString &extHint) {
	if (bytes.isEmpty()) {
		return QString();
	}
	const QByteArray key = QCryptographicHash::hash(bytes, QCryptographicHash::Sha1).toHex();
	const QString cacheDir = ensureCacheDir();
	const QString basePath = QDir(cacheDir).filePath(QString::fromLatin1(key));
	QString ext = extHint.trimmed().toLower();
	if (ext.startsWith('.')) {
		ext.remove(0, 1);
	}
	if (ext.isEmpty()) {
		ext = "bin";
	}
	const QString outPath = basePath + "." + ext;
	if (QFileInfo::exists(outPath) && QFileInfo(outPath).size() > 0) {
		return outPath;
	}
	QFile f(outPath);
	if (!f.open(QIODevice::WriteOnly)) {
		qWarning() << "Failed to write cached bytes:" << outPath;
		return QString();
	}
	if (f.write(bytes) != bytes.size()) {
		qWarning() << "Failed to fully write cached bytes:" << outPath;
		return QString();
	}
	f.close();
	return outPath;
}

QString cacheDataImageToFileUrl(const QString &hrefRaw) {
	const QString href = hrefRaw.trimmed();
	if (!href.startsWith("data:", Qt::CaseInsensitive)) {
		return QString();
	}
	const int comma = href.indexOf(',');
	if (comma <= 0) {
		return QString();
	}
	const QString meta = href.left(comma);
	QString payload = href.mid(comma + 1);
	// data: payload may be percent-encoded; decode then strip whitespace.
	payload = QUrl::fromPercentEncoding(payload.toUtf8());
	static const QRegularExpression reWhitespace(QStringLiteral("\\s+"));
	payload.remove(reWhitespace);

	QString ext;
	if (meta.contains("image/png", Qt::CaseInsensitive)) ext = "png";
	else if (meta.contains("image/jpeg", Qt::CaseInsensitive) || meta.contains("image/jpg", Qt::CaseInsensitive)) ext = "jpg";
	else if (meta.contains("image/gif", Qt::CaseInsensitive)) ext = "gif";
	else if (meta.contains("image/bmp", Qt::CaseInsensitive)) ext = "bmp";
	else if (meta.contains("image/webp", Qt::CaseInsensitive)) ext = "webp";
	else if (meta.contains("image/svg", Qt::CaseInsensitive)) ext = "svg";

	QByteArray bytes;
	if (meta.contains("base64", Qt::CaseInsensitive)) {
		bytes = QByteArray::fromBase64(payload.toUtf8());
	} else {
		// Non-base64 data URLs aren't expected for images here; best-effort.
		bytes = payload.toUtf8();
	}
	if (bytes.isEmpty()) {
		return QString();
	}
	const QString cachedPath = cacheBytesToFile(bytes, ext);
	if (cachedPath.isEmpty()) {
		return QString();
	}
	return QUrl::fromLocalFile(QFileInfo(cachedPath).absoluteFilePath()).toString();
}

QString guessFileExtensionFromContentType(const QByteArray &contentType) {
	const QByteArray ct = contentType.toLower();
	if (ct.contains("image/png")) return "png";
	if (ct.contains("image/jpeg") || ct.contains("image/jpg")) return "jpg";
	if (ct.contains("image/gif")) return "gif";
	if (ct.contains("image/bmp")) return "bmp";
	if (ct.contains("image/webp")) return "webp";
	if (ct.contains("image/svg")) return "svg";
	return QString();
}

QString downloadRemoteToCache(const QUrl &url, int timeoutMs) {
	if (!url.isValid()) {
		return QString();
	}
	const QString scheme = url.scheme().toLower();
	if (scheme != "http" && scheme != "https") {
		return QString();
	}

	const QByteArray key = QCryptographicHash::hash(url.toString(QUrl::FullyEncoded).toUtf8(), QCryptographicHash::Sha1).toHex();
	const QString cacheDir = ensureCacheDir();
	const QString basePath = QDir(cacheDir).filePath(QString::fromLatin1(key));

	// If already downloaded (any extension), reuse.
	const QStringList candidates = {
		basePath + ".png",
		basePath + ".jpg",
		basePath + ".jpeg",
		basePath + ".gif",
		basePath + ".bmp",
		basePath + ".webp",
		basePath + ".svg",
		basePath + ".bin",
	};
	for (const auto &c : candidates) {
		if (QFileInfo::exists(c) && QFileInfo(c).size() > 0) {
			return c;
		}
	}

	QNetworkAccessManager nam;
	QNetworkRequest req(url);
	req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
	QNetworkReply *reply = nam.get(req);
	QEventLoop loop;
	QTimer timer;
	timer.setSingleShot(true);
	QObject::connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
	QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
	timer.start(timeoutMs);
	loop.exec();

	if (!timer.isActive()) {
		reply->abort();
		threadSafeDeleteLater(reply);
		qWarning() << "Remote image download timed out:" << url;
		return QString();
	}

	if (reply->error() != QNetworkReply::NoError) {
		qWarning() << "Remote image download failed:" << url << reply->errorString();
		threadSafeDeleteLater(reply);
		return QString();
	}

	const QByteArray bytes = reply->readAll();
	const QByteArray contentType = reply->header(QNetworkRequest::ContentTypeHeader).toByteArray();
	threadSafeDeleteLater(reply);
	if (bytes.isEmpty()) {
		return QString();
	}

	QString ext = guessFileExtensionFromContentType(contentType);
	if (ext.isEmpty()) {
		// Try to infer from URL path.
		const QString path = url.path().toLower();
		if (path.endsWith(".png")) ext = "png";
		else if (path.endsWith(".jpg") || path.endsWith(".jpeg")) ext = "jpg";
		else if (path.endsWith(".gif")) ext = "gif";
		else if (path.endsWith(".bmp")) ext = "bmp";
		else if (path.endsWith(".webp")) ext = "webp";
		else if (path.endsWith(".svg")) ext = "svg";
	}
	if (ext.isEmpty()) {
		ext = "bin";
	}

	const QString outPath = basePath + "." + ext;
	QFile f(outPath);
	if (!f.open(QIODevice::WriteOnly)) {
		qWarning() << "Failed to write cached remote image:" << outPath;
		return QString();
	}
	if (f.write(bytes) != bytes.size()) {
		qWarning() << "Failed to fully write cached remote image:" << outPath;
		return QString();
	}
	f.close();
	return outPath;
}

QString resolvedImageHrefToFileUrl(const QString &hrefRaw, const QString &baseDir) {
	QString href = hrefRaw.trimmed();
	if (href.isEmpty()) {
		return href;
	}
	if (href.startsWith("data:", Qt::CaseInsensitive)) {
		const QString cached = cacheDataImageToFileUrl(hrefRaw);
		return cached.isEmpty() ? hrefRaw : cached;
	}

    

	// Decode %xx for local paths (common in SVG exports).
	href = QUrl::fromPercentEncoding(href.toUtf8());

	QUrl url(href);
	const QString scheme = url.scheme().toLower();
	if (scheme == "http" || scheme == "https") {
		const QString cached = downloadRemoteToCache(url);
		if (!cached.isEmpty()) {
			return QUrl::fromLocalFile(QFileInfo(cached).absoluteFilePath()).toString();
		}
		// Leave remote URL untouched if download failed.
		return hrefRaw;
	}
	QString localPath;
	if (url.isValid() && url.isLocalFile()) {
		localPath = url.toLocalFile();
	} else {
		// If it's clearly a URL (non-file and non-http/https), leave it untouched.
		if (url.isValid() && !url.scheme().isEmpty()) {
			return hrefRaw;
		}
		localPath = href;
	}
	if (!localPath.isEmpty() && QDir::isRelativePath(localPath) && !baseDir.isEmpty()) {
		localPath = QDir(baseDir).filePath(localPath);
	}
	if (localPath.isEmpty()) {
		return hrefRaw;
	}
	if (!QFileInfo::exists(localPath)) {
		return hrefRaw;
	}
	return QUrl::fromLocalFile(QFileInfo(localPath).absoluteFilePath()).toString();
}

std::optional<double> parseLenNumber(QStringView s) {
	const QString t = s.toString().trimmed();
	if (t.isEmpty()) {
		return std::nullopt;
	}
	bool ok = false;
	const double v = t.toDouble(&ok);
	if (ok) {
		return v;
	}
	static const QRegularExpression re(
		"([-+]?(?:\\d*\\.\\d+|\\d+)(?:[eE][-+]?\\d+)?)");
	auto m = re.match(t);
	if (!m.hasMatch()) {
		return std::nullopt;
	}
	const double v2 = m.captured(1).toDouble(&ok);
	if (!ok) {
		return std::nullopt;
	}
	return v2;
}

QSize clampRasterSize(int w, int h) {
	// Keep preview rasterization bounded.
	const int maxDim = 2048;
	w = qBound(1, w, maxDim);
	h = qBound(1, h, maxDim);
	return QSize(w, h);
}

QImage autoClearBackground(QImage img) {
	if (img.isNull()) return img;
	QImage work = img.convertToFormat(QImage::Format_ARGB32);
	const int w = work.width();
	const int h = work.height();
	if (w <= 0 || h <= 0) return work;
	const int band = std::max(4, std::min(16, std::min(w,h)/32));
	QHash<uint32_t, int> counts;
	auto addPixel = [&](int x, int y){
		QRgb px = reinterpret_cast<const QRgb*>(work.constScanLine(y))[x];
		uint32_t key = (qRed(px)<<16) | (qGreen(px)<<8) | (qBlue(px));
		counts[key]++;
	};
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
	if (total > 0 && double(bestCount) / double(total) >= 0.30) {
		QColor dominant((bestKey>>16)&0xff, (bestKey>>8)&0xff, bestKey&0xff);
		int brightness = (dominant.red()+dominant.green()+dominant.blue())/3;
		if (brightness < 220 && brightness > 30) {
			const int tol = 48;
			QVector<int> stackX; stackX.reserve(w*h/10);
			QVector<int> stackY; stackY.reserve(w*h/10);
			auto pushIfMatch = [&](int sx, int sy){
				if (sx < 0 || sx >= w || sy < 0 || sy >= h) return;
				QRgb px = reinterpret_cast<const QRgb*>(work.constScanLine(sy))[sx];
				int dr = std::abs(int(qRed(px)) - dominant.red());
				int dg = std::abs(int(qGreen(px)) - dominant.green());
				int db = std::abs(int(qBlue(px)) - dominant.blue());
				if (dr <= tol && dg <= tol && db <= tol) { stackX.push_back(sx); stackY.push_back(sy); }
			};
			// Seed flood-fill from all border pixels that match the dominant color (more robust than corners)
			QByteArray visited(w*h, 0);
			for (int x=0; x<w; ++x) {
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
				// neighbors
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
#ifdef QT_DEBUG
			qDebug() << "Auto-cleared background color" << dominant << "count" << bestCount << "of" << total << "cleared" << cleared;
#endif

			// If border seed cleared nothing, try to find large dark connected components
			// anywhere in the image (covers cases where a dark rectangle is embedded
			// inside the raster rather than touching the outer border).
			if (cleared == 0) {
				QByteArray visited2(w*h, 0);
				int bestCompSize = 0;
				QRect bestRect;
				auto isDarkPixel = [&](int px)->bool{
					int b = (qRed(px) + qGreen(px) + qBlue(px)) / 3;
					// Relax threshold to account for anti-aliased edges / near-black fills.
					return b < 96; // dark threshold (was 48)
				};
				QVector<int> sx; sx.reserve(1024);
				QVector<int> sy; sy.reserve(1024);
				for (int yy = 0; yy < h; ++yy) {
					const QRgb *row = reinterpret_cast<const QRgb*>(work.constScanLine(yy));
					for (int xx = 0; xx < w; ++xx) {
						int idx = yy*w + xx;
						if (visited2[idx]) continue;
						if (!isDarkPixel(row[xx])) continue;
						// BFS this component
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
							minx = std::min(minx, cx); miny = std::min(miny, cy);
							maxx = std::max(maxx, cx); maxy = std::max(maxy, cy);
							// neighbors 4-connected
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
						// Update best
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
					// Accept components that are reasonably filled (allow anti-aliased borders)
					if (fillRatio >= 0.60) {
						// Clear component pixels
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
	}
	return work;
}

QString rasterizeSvgBytesToCachedPngUrl(const QByteArray &svgBytes, const QSize &targetPx) {
	if (svgBytes.isEmpty()) {
		return QString();
	}
	// If user prefers Cairo/librsvg, try that first (faster/more accurate for many SVGs).
	QSettings s("AxisGlam", "AxisGlam");
	const bool useCairo = s.value("Renderer/UseCairo", false).toBool();
	QSize sz = targetPx;
	QImage img;
	if (useCairo) {
		// Ask Cairo renderer to produce the raster image.
		if (laserapp::renderSvgBytesWithCairo(svgBytes, img, targetPx)) {
			if (img.format() != QImage::Format_ARGB32 && img.format() != QImage::Format_ARGB32_Premultiplied) {
				img = img.convertToFormat(QImage::Format_ARGB32);
			}
			sz = img.size();
		} else {
			img = QImage();
		}
	}

	if (img.isNull()) {
		QSvgRenderer r(svgBytes);
		if (!r.isValid()) {
			return QString();
		}
		if (sz.isEmpty()) {
			sz = r.defaultSize();
		}
		if (sz.isEmpty()) {
			sz = QSize(512, 512);
		}
		sz = clampRasterSize(sz.width(), sz.height());
		img = QImage(sz, QImage::Format_ARGB32);
		img.fill(Qt::transparent);
		QPainter p(&img);
		p.setRenderHint(QPainter::Antialiasing, true);
		p.setRenderHint(QPainter::SmoothPixmapTransform, true);
		r.render(&p, QRectF(QPointF(0, 0), QSizeF(sz)));
	}
	QByteArray png;
	QBuffer buf(&png);
	buf.open(QIODevice::WriteOnly);
	QImageWriter w(&buf, "png");
	if (!w.write(img)) {
		return QString();
	}
	const QString cachedPath = cacheBytesToFile(png, "png");
	if (cachedPath.isEmpty()) {
		return QString();
	}
	return QUrl::fromLocalFile(QFileInfo(cachedPath).absoluteFilePath()).toString();
}

// Build a minimal standalone SVG that includes any <defs> present in the
// original document and a single <use> referencing the element by id. The
// returned bytes are suitable for rasterization which will correctly apply
// masks/filters/clipPaths defined in defs.
QByteArray buildIsolatedElementSvgBytes(const QByteArray &fullSvg, const QString &elementId, const QRectF &elementDocRect) {
	if (fullSvg.isEmpty() || elementId.isEmpty()) return QByteArray();

	const QString fullStr = QString::fromUtf8(fullSvg);
	// Placeholder for legacy fallback: keep an empty defs snapshot so the
	// simple <use>-based fallback can still insert defs if needed.
	QByteArray defs;
	// Build a map of id -> serialized element subtree for all id-bearing
	// elements in the document. This lets us include any referenced node
	// (masks/filters/clipPaths, gradients, patterns) into the isolated
	// SVG. We'll then walk url(#id) references recursively.
	QHash<QString, QByteArray> idElementMap;
	{
		QXmlStreamReader scan(fullStr);
		while (!scan.atEnd()) {
			const auto tok = scan.readNext();
			if (tok == QXmlStreamReader::StartElement) {
				// Extract id attribute (including qualified variants)
				QString idVal;
				if (scan.attributes().hasAttribute("id")) idVal = scan.attributes().value("id").toString().trimmed();
				else {
					for (const auto &aa : scan.attributes()) {
						const QString qn = aa.qualifiedName().toString();
						if (qn.compare("id", Qt::CaseInsensitive) == 0) { idVal = aa.value().toString().trimmed(); break; }
					}
				}
				if (!idVal.isEmpty()) {
					QByteArray buf;
					QXmlStreamWriter tmp(&buf);
					tmp.setAutoFormatting(false);
					const QString nm = scan.name().toString();
					const QString ns = scan.namespaceUri().toString();
					if (!ns.isEmpty()) tmp.writeStartElement(ns, nm);
					else tmp.writeStartElement(nm);
					for (const auto &attr : scan.attributes()) {
						QString ans = attr.namespaceUri().toString();
						if (!ans.isEmpty()) tmp.writeAttribute(ans, attr.name().toString(), attr.value().toString());
						else tmp.writeAttribute(attr.name().toString(), attr.value().toString());
					}
					int depth = 0;
					while (!scan.atEnd()) {
						auto t = scan.readNext();
						if (t == QXmlStreamReader::StartElement) {
							++depth;
							const QString nm2 = scan.name().toString();
							const QString ns2 = scan.namespaceUri().toString();
							if (!ns2.isEmpty()) tmp.writeStartElement(ns2, nm2);
							else tmp.writeStartElement(nm2);
							for (const auto &attr : scan.attributes()) {
								QString ans = attr.namespaceUri().toString();
								if (!ans.isEmpty()) tmp.writeAttribute(ans, attr.name().toString(), attr.value().toString());
								else tmp.writeAttribute(attr.name().toString(), attr.value().toString());
							}
						} else if (t == QXmlStreamReader::EndElement) {
							if (depth == 0) {
								// end of this element
								break;
							} else {
								tmp.writeEndElement();
								--depth;
							}
						} else if (t == QXmlStreamReader::Characters) {
							if (scan.isCDATA()) tmp.writeCDATA(scan.text().toString());
							else tmp.writeCharacters(scan.text().toString());
						} else if (t == QXmlStreamReader::Comment) {
							tmp.writeComment(scan.text().toString());
						} else if (t == QXmlStreamReader::ProcessingInstruction) {
							tmp.writeProcessingInstruction(scan.processingInstructionTarget().toString(), scan.processingInstructionData().toString());
						}
					}
					// close the element
					tmp.writeEndElement();
					idElementMap.insert(idVal, buf);
				}
			}
		}
	}

	// Try to capture original root SVG viewBox/width/height, then extract defs.
	QString origViewBox;
	QString origWidth;
	QString origHeight;
	QXmlStreamReader probe(fullStr);
	while (!probe.atEnd()) {
		auto tok = probe.readNext();
		if (tok == QXmlStreamReader::StartElement && probe.name().toString().compare("svg", Qt::CaseInsensitive) == 0) {
			const auto &a = probe.attributes();
			if (a.hasAttribute("viewBox")) origViewBox = a.value("viewBox").toString();
			if (a.hasAttribute("width")) origWidth = a.value("width").toString();
			if (a.hasAttribute("height")) origHeight = a.value("height").toString();
			break;
		}
	}

	// We'll copy all <defs> blocks from the original document when writing
	// the isolated SVG below. Do not eagerly slice by string search; instead
	// re-parse and copy <defs> tokens into the output writer so we preserve
	// namespace-qualified attributes and nested content.

	// Parse the document and record the ancestry stack for the element with the given id.
	QXmlStreamReader in(fullStr);
	struct Ancestor { QString name; QString ns; QXmlStreamAttributes attrs; };
	QVector<Ancestor> stack;
	bool found = false;
	// When found, `foundDepth` will equal stack.size() at the StartElement for the target.
	int foundDepth = -1;
	while (!in.atEnd()) {
		const auto token = in.readNext();
		if (token == QXmlStreamReader::StartElement) {
			Ancestor a;
			a.name = in.name().toString();
			a.ns = in.namespaceUri().toString();
			a.attrs = in.attributes();
			stack.push_back(a);
			// Check id attribute variants
			QString idVal;
			if (a.attrs.hasAttribute("id")) idVal = a.attrs.value("id").toString().trimmed();
			else {
				for (const auto &aa : a.attrs) {
					const QString qn = aa.qualifiedName().toString();
					if (qn.compare("id", Qt::CaseInsensitive) == 0) { idVal = aa.value().toString().trimmed(); break; }
				}
			}
			if (!idVal.isEmpty() && idVal == elementId) {
				found = true;
				foundDepth = stack.size();
				break;
			}
		} else if (token == QXmlStreamReader::EndElement) {
			if (!stack.isEmpty()) stack.pop_back();
		}
	}

	if (!found) {
		// Fallback: produce simple <use>-based SVG as before.
		const QString out = QString(
			"<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
			"<svg xmlns=\"http://www.w3.org/2000/svg\" xmlns:xlink=\"http://www.w3.org/1999/xlink\" viewBox=\"%1 %2 %3 %4\">\n"
			"%5\n"
			"<g transform=\"translate(%6,%7)\">\n"
			"  <use xlink:href=\"#%8\" href=\"#%8\" />\n"
			"</g>\n"
			"</svg>\n")
			.arg(QString::number(elementDocRect.left(), 'f', 6))
			.arg(QString::number(elementDocRect.top(), 'f', 6))
			.arg(QString::number(elementDocRect.width(), 'f', 6))
			.arg(QString::number(elementDocRect.height(), 'f', 6))
			.arg(QString::fromUtf8(defs))
			.arg(QString::number(-elementDocRect.left(), 'f', 6))
			.arg(QString::number(-elementDocRect.top(), 'f', 6))
			.arg(elementId);
		return out.toUtf8();
	}

	// Re-parse and copy only the ancestor chain and the target element subtree.
	in.clear();
	in.addData(fullStr);
	QByteArray outBytes;
	QXmlStreamWriter out(&outBytes);
	out.setAutoFormatting(false);
	out.writeStartDocument();
	out.writeStartElement(QStringLiteral("http://www.w3.org/2000/svg"), QStringLiteral("svg"));
	out.writeDefaultNamespace(QStringLiteral("http://www.w3.org/2000/svg"));
	out.writeNamespace(QStringLiteral("http://www.w3.org/1999/xlink"), QStringLiteral("xlink"));
	if (!origViewBox.isEmpty()) out.writeAttribute(QStringLiteral("viewBox"), origViewBox);
	if (!origWidth.isEmpty()) out.writeAttribute(QStringLiteral("width"), origWidth);
	if (!origHeight.isEmpty()) out.writeAttribute(QStringLiteral("height"), origHeight);

	// Copy all <defs> from the original document.
	QXmlStreamReader defsReader(fullStr);
	while (!defsReader.atEnd()) {
		auto tok = defsReader.readNext();
		if (tok == QXmlStreamReader::StartElement && defsReader.name().toString().compare("defs", Qt::CaseInsensitive) == 0) {
			out.writeStartElement(QStringLiteral("defs"));
			int defsDepth = 0;
			while (!defsReader.atEnd()) {
				auto t = defsReader.readNext();
				if (t == QXmlStreamReader::StartElement) {
					++defsDepth;
					const QString nm = defsReader.name().toString();
					const QString ns = defsReader.namespaceUri().toString();
					if (!ns.isEmpty()) out.writeStartElement(ns, nm);
					else out.writeStartElement(nm);
					for (const auto &attr : defsReader.attributes()) {
						QString ans = attr.namespaceUri().toString();
						if (!ans.isEmpty()) out.writeAttribute(ans, attr.name().toString(), attr.value().toString());
						else out.writeAttribute(attr.name().toString(), attr.value().toString());
					}
				} else if (t == QXmlStreamReader::EndElement) {
					if (defsDepth == 0) {
						out.writeEndElement();
						break;
					} else {
						out.writeEndElement();
						--defsDepth;
					}
				} else if (t == QXmlStreamReader::Characters) {
					if (defsReader.isCDATA()) out.writeCDATA(defsReader.text().toString());
					else out.writeCharacters(defsReader.text().toString());
				} else if (t == QXmlStreamReader::Comment) {
					out.writeComment(defsReader.text().toString());
				} else if (t == QXmlStreamReader::ProcessingInstruction) {
					out.writeProcessingInstruction(defsReader.processingInstructionTarget().toString(), defsReader.processingInstructionData().toString());
				}
			}
		}
	}

	// Now copy the ancestor chain and target element.
	in.clear();
	in.addData(fullStr);
	int currentDepth = 0;
	bool copying = false;
	while (!in.atEnd()) {
		const auto token = in.readNext();
		if (token == QXmlStreamReader::StartElement) {
			++currentDepth;
			if (copying) {
				const QString nm = in.name().toString();
				const QString ns = in.namespaceUri().toString();
				if (!ns.isEmpty()) out.writeStartElement(ns, nm);
				else out.writeStartElement(nm);
				for (const auto &attr : in.attributes()) {
					QString ans = attr.namespaceUri().toString();
					if (!ans.isEmpty()) out.writeAttribute(ans, attr.name().toString(), attr.value().toString());
					else out.writeAttribute(attr.name().toString(), attr.value().toString());
				}
			} else {
				// Check if this is the start of the target element.
				QString idVal;
				if (in.attributes().hasAttribute("id")) idVal = in.attributes().value("id").toString().trimmed();
				else {
					for (const auto &aa : in.attributes()) {
						const QString qn = aa.qualifiedName().toString();
						if (qn.compare("id", Qt::CaseInsensitive) == 0) { idVal = aa.value().toString().trimmed(); break; }
					}
				}
				if (!idVal.isEmpty() && idVal == elementId) {
					copying = true;
					const QString nm = in.name().toString();
					const QString ns = in.namespaceUri().toString();
					if (!ns.isEmpty()) out.writeStartElement(ns, nm);
					else out.writeStartElement(nm);
					for (const auto &attr : in.attributes()) {
						QString ans = attr.namespaceUri().toString();
						if (!ans.isEmpty()) out.writeAttribute(ans, attr.name().toString(), attr.value().toString());
						else out.writeAttribute(attr.name().toString(), attr.value().toString());
					}
				}
			}
		} else if (token == QXmlStreamReader::EndElement) {
			if (copying) {
				out.writeEndElement();
				if (currentDepth == foundDepth) {
					copying = false;
				}
			}
			--currentDepth;
		} else if (token == QXmlStreamReader::Characters) {
			if (copying) {
				if (in.isCDATA()) out.writeCDATA(in.text().toString());
				else out.writeCharacters(in.text().toString());
			}
		} else if (token == QXmlStreamReader::Comment) {
			if (copying) out.writeComment(in.text().toString());
		} else if (token == QXmlStreamReader::ProcessingInstruction) {
			if (copying) out.writeProcessingInstruction(in.processingInstructionTarget().toString(), in.processingInstructionData().toString());
		}
	}
	out.writeEndElement(); // svg
	out.writeEndDocument();
	return outBytes;
}

QImage decodeImageFromDataBytes(const QByteArray &bytes) {
	return QImage::fromData(bytes);
}

} // namespace svg_image_utils
// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "image_item.h"
#include "raster_toolchain.h"
#include "image_split_preview.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QElapsedTimer>
#include <QtCore/QThread>
#include <QtWidgets/QApplication>
#include <QtWidgets/QGraphicsScene>
#include <QtWidgets/QGraphicsView>
#include <QtWidgets/QMenu>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QGraphicsPathItem>

#include <algorithm>
#include <cmath>

namespace laserapp {

// ---------------------------------------------------------------------------
// Constructor
// ---------------------------------------------------------------------------

ImageItem::ImageItem(int shapeIndex,
					 const QPixmap &pixmap,
					 const QRectF &rect,
					 const QPointF &initialTranslate,
					 bool hasClipPath,
					 const QPainterPath &clipPath)
	: IndexedItemBase(shapeIndex), pixmap_(pixmap), rect_(rect.normalized()), hasClipPath_(hasClipPath), clipPath_(clipPath)
{
	setCacheMode(QGraphicsItem::NoCache);
	setPos(initialTranslate);
	setAcceptHoverEvents(true);
	cropCommitTimer_.setSingleShot(true);
	QObject::connect(&cropCommitTimer_, &QTimer::timeout, this, [this]() {
		commitCropIfDirty();
	});

	badgeFlashTimer_.setInterval(80);
	QObject::connect(&badgeFlashTimer_, &QTimer::timeout, this, [this]() {
		badgeFlashStep_++;
		if (badgeFlashStep_ <= 6) {
			badgeAlpha_ = (badgeFlashStep_ % 2 == 0) ? 1.0 : 0.35;
			update();
		} else {
			badgeFlashTimer_.stop();
			badgeAlpha_ = 1.0;
			badgeFlashStep_ = 0;
			update();
		}
	});
}

// ---------------------------------------------------------------------------
// setPixmap
// ---------------------------------------------------------------------------

void ImageItem::setPixmap(const QPixmap &pm) {
	pixmap_ = pm;
	firstPaintPending_ = true;
	update();
	setFlag(QGraphicsItem::ItemIsMovable, true);
}

// ---------------------------------------------------------------------------
// setPreviewAndFullImage
// ---------------------------------------------------------------------------

void ImageItem::setPreviewAndFullImage(const QPixmap &preview, const QImage &fullImage, bool skipAutoClear) {
	const int kMaxPreviewDim = 1024;
	QPixmap pm = preview;
	if (!pm.isNull()) {
		QImage img = pm.toImage().convertToFormat(QImage::Format_ARGB32);
		if (img.width() > kMaxPreviewDim || img.height() > kMaxPreviewDim) {
			img = img.scaled(kMaxPreviewDim, kMaxPreviewDim, Qt::KeepAspectRatio, Qt::SmoothTransformation);
			pm = QPixmap::fromImage(img.convertToFormat(QImage::Format_ARGB32_Premultiplied));
		}
		if (!skipAutoClear && !img.hasAlphaChannel()) {
			const int w = img.width();
			const int h = img.height();
			if (w > 0 && h > 0) {
				auto sampleAvg = [&](int sx, int sy, int sw, int sh) {
					long long r=0,g=0,b=0,c=0;
					for (int yy=sy; yy<sy+sh && yy<h; ++yy) {
						const QRgb *row = reinterpret_cast<const QRgb *>(img.constScanLine(yy));
						for (int xx=sx; xx<sx+sw && xx<w; ++xx) {
							const QRgb px = row[xx]; r += qRed(px); g += qGreen(px); b += qBlue(px); ++c;
						}
					}
					if (c == 0) return QColor(0,0,0);
					return QColor(int(r/c), int(g/c), int(b/c));
				};
				const int samp = std::max(1, std::min(8, w/32));
				QColor c1 = sampleAvg(0,0,samp,samp);
				int brightness = (c1.red()+c1.green()+c1.blue())/3;
				if (brightness > 208) {
					QColor bg = c1; const int tol = 32;
					for (int yy=0; yy<h; ++yy) {
						QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(yy));
						for (int xx=0; xx<w; ++xx) {
							QColor px(row[xx]);
							int dr = std::abs(px.red() - bg.red());
							int dg = std::abs(px.green() - bg.green());
							int db = std::abs(px.blue() - bg.blue());
							if (dr <= tol && dg <= tol && db <= tol) {
								row[xx] = qRgba(px.red(), px.green(), px.blue(), 0);
							}
						}
					}
					pm = QPixmap::fromImage(img.convertToFormat(QImage::Format_ARGB32_Premultiplied).convertToFormat(QImage::Format_ARGB32_Premultiplied));
				}
			}
		}
	}
	pixmap_ = pm;

	const int kKeepFullDim = 2048;
	if (!fullImage.isNull() && (fullImage.width() > kKeepFullDim || fullImage.height() > kKeepFullDim)) {
		const double scale = double(kKeepFullDim) / double(std::max(fullImage.width(), fullImage.height()));
		QImage scaled = fullImage.scaled(static_cast<int>(fullImage.width()*scale), static_cast<int>(fullImage.height()*scale), Qt::KeepAspectRatio, Qt::SmoothTransformation);
		fullImage_ = scaled.convertToFormat(QImage::Format_ARGB32);
		hasFullImage_ = !fullImage_.isNull();
	} else {
		fullImage_ = fullImage.convertToFormat(QImage::Format_ARGB32);
		hasFullImage_ = !fullImage_.isNull();
	}

	firstPaintPending_ = true;
	update();
	if (hasFullImage_) {
		badgeFlashStep_ = 0;
		badgeAlpha_ = 1.0;
		badgeFlashTimer_.start();
	}
	setFlag(QGraphicsItem::ItemIsMovable, true);
}

// ---------------------------------------------------------------------------
// requestFullPixmap
// ---------------------------------------------------------------------------

void ImageItem::requestFullPixmap() {
	if (!hasFullImage_ || fullImage_.isNull()) return;
	bool expected = false;
	if (!convertingFullPixmap_.compare_exchange_strong(expected, true)) {
		return;
	}
	QImage img = std::move(fullImage_);
	fullImage_ = QImage();
	hasFullImage_ = false;

	QPointer<ImageItem> self(this);
	if (QThread::currentThread() == qApp->thread()) {
		const int kMaxPixmapDim = 4096;
		int w = img.width();
		int h = img.height();
		if (w > kMaxPixmapDim || h > kMaxPixmapDim) {
			double scale = double(kMaxPixmapDim) / double(std::max(w, h));
			img = img.scaled(int(w*scale), int(h*scale), Qt::KeepAspectRatio, Qt::SmoothTransformation);
		}
		QPixmap pm;
		try {
			pm = QPixmap::fromImage(img.convertToFormat(QImage::Format_ARGB32_Premultiplied).convertToFormat(QImage::Format_ARGB32_Premultiplied));
		} catch (...) {
			qWarning() << "ImageItem::requestFullPixmap: QPixmap::fromImage threw an exception (captured)";
			convertingFullPixmap_.store(false);
			return;
		}
		if (pm.isNull()) {
			qWarning() << "ImageItem::requestFullPixmap: resulting QPixmap is null, aborting";
			convertingFullPixmap_.store(false);
			return;
		}
		setPixmap(pm);
		convertingFullPixmap_.store(false);
	} else {
		QObject *app = QCoreApplication::instance();
		if (app) {
			QPointer<ImageItem> s(self);
			QMetaObject::invokeMethod(app, [s, img = std::move(img)]() mutable {
				if (!s) return;
				const int kMaxPixmapDim = 4096;
				int w = img.width();
				int h = img.height();
				if (w > kMaxPixmapDim || h > kMaxPixmapDim) {
					double scale = double(kMaxPixmapDim) / double(std::max(w, h));
					img = img.scaled(int(w*scale), int(h*scale), Qt::KeepAspectRatio, Qt::SmoothTransformation);
				}
				QPixmap pm = QPixmap::fromImage(img.convertToFormat(QImage::Format_ARGB32_Premultiplied));
				if (s && !pm.isNull()) {
					s->setPixmap(pm);
				}
				if (s) s->convertingFullPixmap_.store(false);
			}, Qt::QueuedConnection);
		} else {
			const int kMaxPixmapDim = 4096;
			int w = img.width();
			int h = img.height();
			if (w > kMaxPixmapDim || h > kMaxPixmapDim) {
				double scale = double(kMaxPixmapDim) / double(std::max(w, h));
				img = img.scaled(int(w*scale), int(h*scale), Qt::KeepAspectRatio, Qt::SmoothTransformation);
			}
			QPixmap pm = QPixmap::fromImage(img.convertToFormat(QImage::Format_ARGB32_Premultiplied));
			if (self && !pm.isNull()) self->setPixmap(pm);
			if (self) self->convertingFullPixmap_.store(false);
		}
	}
}

// ---------------------------------------------------------------------------
// contextMenuEvent
// ---------------------------------------------------------------------------

void ImageItem::contextMenuEvent(QGraphicsSceneContextMenuEvent *event) {
	if (!event) return;
	QMenu menu;
	if (hasFullImage_) {
		QAction *loadAct = menu.addAction(QStringLiteral("Load full image"));
		if (convertingFullPixmap_.load()) {
			loadAct->setEnabled(false);
		}
		QPointer<ImageItem> self(this);
		QObject::connect(loadAct, &QAction::triggered, this, [self]() {
			if (self) self->requestFullPixmap();
		});
	}

	QAction *clearBgSafeAct = menu.addAction(QStringLiteral("Auto-clear image background (safe)"));
	QAction *clearBgForceAct = menu.addAction(QStringLiteral("Auto-clear image background (allow dark)"));
	QAction *inspectAct = menu.addAction(QStringLiteral("Inspect image..."));
	QAction *clearBlackExactAct = menu.addAction(QStringLiteral("Clear exact color (black)"));

	auto doAutoClear = [&](const QImage &inImg, bool allowDark) -> std::pair<QImage,int> {
		QImage work = inImg.convertToFormat(QImage::Format_ARGB32);
		int w = work.width();
		int h = work.height();
		if (w <= 0 || h <= 0) return {QImage(), 0};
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
		int clearedTotal = 0;
		bool clearedAny = false;
		if (total > 0 && double(bestCount) / double(total) >= 0.30) {
			QColor dominant((bestKey>>16)&0xff, (bestKey>>8)&0xff, bestKey&0xff);
			int brightness = (dominant.red()+dominant.green()+dominant.blue())/3;
			const int tol = 48;
			if (allowDark || (brightness < 220 && brightness > 30)) {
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
				Q_UNUSED(pushIfMatch);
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
				if (cleared > 0) { clearedAny = true; clearedTotal += cleared;
#ifdef QT_DEBUG
				qDebug() << "Auto-cleared background color" << dominant << "count" << bestCount << "of" << total << "cleared" << cleared;
#endif
				}
			}
		}
		if (!clearedAny && allowDark) {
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
					if (cleared2 > 0) { clearedTotal += cleared2;
#ifdef QT_DEBUG
					qDebug() << "Auto-cleared large dark component" << bestRect << "pixels" << cleared2 << "fillRatio" << fillRatio;
#endif
					}
				}
			}
		}
		return {work, clearedTotal};
	};

	QPointer<ImageItem> self(this);
	auto runClear = [self, doAutoClear](bool allowDark) {
		if (!self) return;
		QImage img;
		if (self->hasFullImage_ && !self->fullImage_.isNull()) img = self->fullImage_;
		else if (!self->pixmap_.isNull()) img = self->pixmap_.toImage();
		else return;
		auto res = doAutoClear(img, allowDark);
		QImage cleared = res.first; int clearedCount = res.second;
		if (clearedCount <= 0) {
			QMessageBox::information(nullptr, QStringLiteral("Auto-clear"), QStringLiteral("No background pixels were cleared."));
			return;
		}
		if (!self->hasFullImage_) {
			self->setPixmap(QPixmap::fromImage(cleared));
		} else {
			QPixmap pmPreview = QPixmap::fromImage(cleared);
			self->setPreviewAndFullImage(pmPreview, cleared);
		}
		{
			QString cached = cacheImageToFileUrl(cleared);
			if (!cached.isEmpty() && self->onHrefEdited) self->onHrefEdited(self->shapeIndex(), cached);
		}
		QMessageBox::information(nullptr, QStringLiteral("Auto-clear"), QString("Cleared %1 pixels.").arg(clearedCount));
	};

	QObject::connect(clearBgSafeAct, &QAction::triggered, this, [=]() { runClear(false); });
	QObject::connect(clearBgForceAct, &QAction::triggered, this, [=]() { runClear(true); });

	QObject::connect(inspectAct, &QAction::triggered, this, [this]() {
		QImage img;
		if (hasFullImage_ && !fullImage_.isNull()) img = fullImage_;
		else if (!pixmap_.isNull()) img = pixmap_.toImage();
		else { QMessageBox::information(nullptr, QStringLiteral("Inspect image"), QStringLiteral("No image available.")); return; }
		QImage work = img.convertToFormat(QImage::Format_ARGB32);
		int w = work.width();
		int h = work.height();
		if (w <= 0 || h <= 0) { QMessageBox::information(nullptr, QStringLiteral("Inspect image"), QStringLiteral("Invalid image size.")); return; }
		long long total = (long long)w * (long long)h;
		long long fullyTransparent = 0, fullyOpaque = 0, partial = 0;
		for (int y=0;y<h;++y) {
			const QRgb *row = reinterpret_cast<const QRgb*>(work.constScanLine(y));
			for (int x=0;x<w;++x) {
				int a = qAlpha(row[x]);
				if (a == 0) ++fullyTransparent;
				else if (a == 255) ++fullyOpaque;
				else ++partial;
			}
		}
		auto fmt = [&](const QRgb &px){ return QString("rgba(%1,%2,%3,%4)").arg(qRed(px)).arg(qGreen(px)).arg(qBlue(px)).arg(qAlpha(px)); };
		QRgb tl = reinterpret_cast<const QRgb*>(work.constScanLine(0))[0];
		QRgb tr = reinterpret_cast<const QRgb*>(work.constScanLine(0))[w-1];
		QRgb bl = reinterpret_cast<const QRgb*>(work.constScanLine(h-1))[0];
		QRgb br = reinterpret_cast<const QRgb*>(work.constScanLine(h-1))[w-1];
		QString out;
		out += QString("Size: %1 x %2\n").arg(w).arg(h);
		out += QString("Has alpha channel: %1\n").arg(img.hasAlphaChannel() ? "yes" : "no");
		out += QString("Pixels total: %1\nFully transparent: %2\nPartial alpha: %3\nFully opaque: %4\n").arg(total).arg(fullyTransparent).arg(partial).arg(fullyOpaque);
		out += QString("Corners: TL %1, TR %2, BL %3, BR %4\n").arg(fmt(tl)).arg(fmt(tr)).arg(fmt(bl)).arg(fmt(br));
		QMessageBox::information(nullptr, QStringLiteral("Inspect image"), out);
	});

	QObject::connect(clearBlackExactAct, &QAction::triggered, this, [this]() {
		QImage img;
		if (hasFullImage_ && !fullImage_.isNull()) img = fullImage_;
		else if (!pixmap_.isNull()) img = pixmap_.toImage();
		else return;
		img = img.convertToFormat(QImage::Format_ARGB32);
		int w = img.width(); int h = img.height();
		if (w <= 0 || h <= 0) return;
		long long cleared = 0;
		for (int y=0;y<h;++y) {
			QRgb *row = reinterpret_cast<QRgb*>(img.scanLine(y));
			for (int x=0;x<w;++x) {
				QRgb px = row[x];
				if (qRed(px) == 0 && qGreen(px) == 0 && qBlue(px) == 0) { row[x] = qRgba(0,0,0,0); ++cleared; }
			}
		}
		if (!hasFullImage_) {
			setPixmap(QPixmap::fromImage(img));
		} else {
			const int maxPreviewDim = 1024;
			QImage previewImg = img;
			if (previewImg.width() > maxPreviewDim || previewImg.height() > maxPreviewDim) {
				previewImg = img.scaled(maxPreviewDim, maxPreviewDim, Qt::KeepAspectRatio, Qt::SmoothTransformation);
			}
			QPixmap pmPreview = QPixmap::fromImage(previewImg);
			setPreviewAndFullImage(pmPreview, img);
		}
		{
			QString cached = cacheImageToFileUrl(img);
			if (!cached.isEmpty() && onHrefEdited) onHrefEdited(shapeIndex(), cached);
		}
	});

	QAction *autoSplitAct = menu.addAction(QStringLiteral("Auto-split image (preview)"));
	QObject::connect(autoSplitAct, &QAction::triggered, this, [this]() {
		QImage img;
		if (hasFullImage_ && !fullImage_.isNull()) img = fullImage_;
		else if (!pixmap_.isNull()) img = pixmap_.toImage();
		else { QMessageBox::information(nullptr, QStringLiteral("Auto-split"), QStringLiteral("No image available.")); return; }
		QVector<SplitComponent> comps = autoSplitImage(img, 64, 24);
		if (comps.isEmpty()) { QMessageBox::information(nullptr, QStringLiteral("Auto-split"), QStringLiteral("No components found.")); return; }
		ImageSplitPreviewDialog dlg(comps, nullptr);
		if (dlg.exec() != QDialog::Accepted) return;
		QVector<int> sel = dlg.selectedIndices();
		if (sel.isEmpty()) { QMessageBox::information(nullptr, QStringLiteral("Auto-split"), QStringLiteral("No components selected.")); return; }

		int w = img.width(); int h = img.height();
		QByteArray keep(w*h, 0);
		for (int idx : sel) {
			if (idx < 0 || idx >= comps.size()) continue;
			const SplitComponent &c = comps[idx];
			for (int yy=0; yy<c.mask.height(); ++yy) {
				const QRgb *mrow = reinterpret_cast<const QRgb*>(c.mask.constScanLine(yy));
				for (int xx=0; xx<c.mask.width(); ++xx) {
					if (mrow[xx] != 0) {
						int gx = c.bbox.left() + xx;
						int gy = c.bbox.top() + yy;
						if (gx>=0 && gy>=0 && gx<w && gy<h) keep[gy*w + gx] = 1;
					}
				}
			}
		}

		QImage newImg = img.convertToFormat(QImage::Format_ARGB32);
		long long clearedPixels = 0;
		for (int y=0;y<h;++y) {
			QRgb *row = reinterpret_cast<QRgb*>(newImg.scanLine(y));
			for (int x=0;x<w;++x) {
				if (!keep[y*w + x]) { row[x] = qRgba(qRed(row[x]), qGreen(row[x]), qBlue(row[x]), 0); ++clearedPixels; }
			}
		}

		const int maxPreviewDim = 1024;
		QImage previewImg = newImg;
		if (previewImg.width() > maxPreviewDim || previewImg.height() > maxPreviewDim) previewImg = newImg.scaled(maxPreviewDim, maxPreviewDim, Qt::KeepAspectRatio, Qt::SmoothTransformation);
		QPixmap pmPreview = QPixmap::fromImage(previewImg.convertToFormat(QImage::Format_ARGB32_Premultiplied));
		setPreviewAndFullImage(pmPreview, newImg);
		QMessageBox::information(nullptr, QStringLiteral("Auto-split"), QString("Created %1 components; cleared %2 pixels").arg(sel.size()).arg(clearedPixels));

		QGraphicsScene *sc = scene();
		if (sc) {
			const QRectF srcRect = pixmap_.rect();
			const double pw = srcRect.width(); const double ph = srcRect.height();
			const double rw = rect_.width(); const double rh = rect_.height();
			double scale = 1.0; if (pw>0 && ph>0) scale = std::min(rw/pw, rh/ph);
			const double dw = pw*scale; const double dh = ph*scale;
			const double dx = rect_.left() + (rw - dw) * 0.5; const double dy = rect_.top() + (rh - dh) * 0.5;
			for (int idx : sel) {
				if (idx < 0 || idx >= comps.size()) continue;
				QPainterPath p = comps[idx].path;
				QTransform t; t.translate(dx, dy); t.scale(scale, scale);
				p = t.map(p);
				QGraphicsPathItem *pi = new QGraphicsPathItem(p);
				QPen pen(QColor(200,0,80,200)); pen.setWidthF(1.0); pen.setCosmetic(true);
				pi->setPen(pen); pi->setBrush(Qt::NoBrush);
				pi->setData(0, QStringLiteral("auto-split"));
				sc->addItem(pi);
			}
		}
	});

	if (!menu.actions().isEmpty()) {
		menu.exec(event->screenPos());
	}
}

// ---------------------------------------------------------------------------
// paint
// ---------------------------------------------------------------------------

void ImageItem::paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *) {
	painter->save();
	if (hasClipPath_) {
		painter->setClipPath(clipPath_, Qt::IntersectClip);
	}
	painter->setRenderHint(QPainter::SmoothPixmapTransform, true);
	static thread_local QElapsedTimer paintTimer;
	if (!pixmap_.isNull()) {
		if (firstPaintPending_) {
			paintTimer.start();
		}
		const bool showCropUi = cropEditMode_ && isSelected();
		const QRectF cropBox = cropBoxRectLocal();

		if (showCropUi) {
			const QRectF srcRect = pixmap_.rect();
			const double pw = srcRect.width();
			const double ph = srcRect.height();
			const double rw = rect_.width();
			const double rh = rect_.height();
			double scale = 1.0;
			if (pw > 0 && ph > 0) scale = std::min(rw / pw, rh / ph);
			const double dw = pw * scale;
			const double dh = ph * scale;
			const QRectF fitDest(rect_.left() + (rw - dw) * 0.5, rect_.top() + (rh - dh) * 0.5, dw, dh);

			painter->save();
			painter->setOpacity(0.25);
			painter->drawPixmap(fitDest, pixmap_, srcRect);
			painter->restore();

			painter->save();
			painter->setClipRect(cropBox, Qt::IntersectClip);
			painter->setOpacity(1.0);
			painter->drawPixmap(fitDest, pixmap_, srcRect);
			painter->restore();
		} else if (cropEnabled_) {
			const QRectF fullSrc = pixmap_.rect();
			const QRectF cropSrc(
				fullSrc.x() + cropRect01_.x() * fullSrc.width(),
				fullSrc.y() + cropRect01_.y() * fullSrc.height(),
				cropRect01_.width() * fullSrc.width(),
				cropRect01_.height() * fullSrc.height());
			painter->drawPixmap(cropBox, pixmap_, cropSrc);
		} else {
			const QRectF srcRect = pixmap_.rect();
			const double pw = srcRect.width();
			const double ph = srcRect.height();
			const double rw = rect_.width();
			const double rh = rect_.height();
			double scale = 1.0;
			if (pw > 0 && ph > 0) scale = std::min(rw / pw, rh / ph);
			const double dw = pw * scale;
			const double dh = ph * scale;
			const QRectF fitDest(rect_.left() + (rw - dw) * 0.5, rect_.top() + (rh - dh) * 0.5, dw, dh);
			painter->drawPixmap(fitDest, pixmap_, srcRect);
		}

		if (isSelected() && cropEditMode_) {
			QPen grid(QColor(255, 255, 255, 120));
			grid.setCosmetic(true);
			grid.setWidthF(1.0);
			painter->setPen(grid);
			painter->setBrush(Qt::NoBrush);
			const QRectF cb = cropBoxRectLocal();
			const qreal x0 = cb.left();
			const qreal x1 = cb.right();
			const qreal y0 = cb.top();
			const qreal y1 = cb.bottom();
			const qreal w = cb.width();
			const qreal h = cb.height();
			painter->drawLine(QLineF(x0 + w / 3.0, y0, x0 + w / 3.0, y1));
			painter->drawLine(QLineF(x0 + 2.0 * w / 3.0, y0, x0 + 2.0 * w / 3.0, y1));
			painter->drawLine(QLineF(x0, y0 + h / 3.0, x1, y0 + h / 3.0));
			painter->drawLine(QLineF(x0, y0 + 2.0 * h / 3.0, x1, y0 + 2.0 * h / 3.0));
			painter->drawRect(cb);

			const qreal minDim = std::max<qreal>(1e-6, std::min(cb.width(), cb.height()));
			const qreal hs = std::clamp(minDim * 0.05, 0.8, 6.0);
			QBrush hb(QColor(0, 0, 0, 140));
			QPen hp(QColor(255, 255, 255, 200));
			hp.setCosmetic(true);
			hp.setWidthF(1.0);
			painter->setPen(hp);
			painter->setBrush(hb);
			auto drawHandle = [&](const QPointF &c) {
				painter->drawRect(QRectF(c.x() - hs * 0.5, c.y() - hs * 0.5, hs, hs));
			};
			drawHandle(cb.topLeft());
			drawHandle(cb.topRight());
			drawHandle(cb.bottomLeft());
			drawHandle(cb.bottomRight());
			drawHandle(QPointF(cb.center().x(), cb.top()));
			drawHandle(QPointF(cb.center().x(), cb.bottom()));
			drawHandle(QPointF(cb.left(), cb.center().y()));
			drawHandle(QPointF(cb.right(), cb.center().y()));

			if (hasFullImage_) {
				painter->save();
				const qreal badgeSize = std::clamp(std::min(rect_.width(), rect_.height()) * 0.08, 10.0, 24.0);
				const QRectF badgeRect(rect_.right() - badgeSize - 6.0, rect_.top() + 6.0, badgeSize, badgeSize);
				QBrush bkg(QColor(0, 0, 0, 180));
				painter->setBrush(bkg);
				painter->setOpacity(badgeAlpha_);
				painter->setPen(Qt::NoPen);
				painter->drawRoundedRect(badgeRect, 3.0, 3.0);
				QFont f = painter->font();
				f.setPointSizeF(std::max<qreal>(8.0, badgeSize * 0.4));
				f.setBold(true);
				painter->setFont(f);
				painter->setPen(QColor(255,255,255,220));
				painter->drawText(badgeRect, Qt::AlignCenter, QStringLiteral("HD"));
				painter->restore();
			}
		}
	} else {
		QPen pen(QColor(0, 200, 220, 160));
		pen.setCosmetic(true);
		pen.setWidthF(1.0);
		painter->setPen(pen);
		painter->setBrush(Qt::NoBrush);
		painter->drawRect(rect_);
		painter->drawLine(rect_.topLeft(), rect_.bottomRight());
		painter->drawLine(rect_.bottomLeft(), rect_.topRight());
	}

	painter->restore();
	if (!pixmap_.isNull() && firstPaintPending_) {
		firstPaintPending_ = false;
	}
}

// ---------------------------------------------------------------------------
// Mouse events
// ---------------------------------------------------------------------------

void ImageItem::mousePressEvent(QGraphicsSceneMouseEvent *event) {
	cropDragging_ = false;
	cropResizing_ = false;
	activeHandle_ = Handle::None;
	cropStartLocal_ = QPointF();
	cropStartRect01_ = QRectF();
	cropDirty_ = false;
	if (event && cropEditMode_ && !pixmap_.isNull() && event->button() == Qt::LeftButton) {
		const QPointF lp = event->pos();
		const QRectF cb = cropBoxRectLocal();
		const qreal minDim = std::max<qreal>(1e-6, std::min(cb.width(), cb.height()));
		const qreal hs = std::clamp(minDim * 0.05, 0.8, 6.0);
		auto hit = [&](const QPointF &c) -> bool {
			return QRectF(c.x() - hs * 0.7, c.y() - hs * 0.7, hs * 1.4, hs * 1.4).contains(lp);
		};
		if (hit(cb.topLeft())) activeHandle_ = Handle::TopLeft;
		else if (hit(cb.topRight())) activeHandle_ = Handle::TopRight;
		else if (hit(cb.bottomLeft())) activeHandle_ = Handle::BottomLeft;
		else if (hit(cb.bottomRight())) activeHandle_ = Handle::BottomRight;
		else if (hit(QPointF(cb.center().x(), cb.top()))) activeHandle_ = Handle::Top;
		else if (hit(QPointF(cb.center().x(), cb.bottom()))) activeHandle_ = Handle::Bottom;
		else if (hit(QPointF(cb.left(), cb.center().y()))) activeHandle_ = Handle::Left;
		else if (hit(QPointF(cb.right(), cb.center().y()))) activeHandle_ = Handle::Right;

		if (scene()) {
			if (!(event->modifiers().testFlag(Qt::ControlModifier))) {
				scene()->clearSelection();
				setSelected(true);
			} else {
				setSelected(!isSelected());
			}
		} else {
			setSelected(true);
		}

		cropStartLocal_ = lp;
		cropStartRect01_ = cropRect01_;
		if (activeHandle_ != Handle::None) {
			cropEnabled_ = true;
			cropResizing_ = true;
			event->accept();
			return;
		}
		if (cb.contains(lp) || rect_.contains(lp)) {
			cropEnabled_ = true;
			cropDragging_ = true;
			event->accept();
			return;
		}
	}
	IndexedItemBase::mousePressEvent(event);
}

void ImageItem::mouseMoveEvent(QGraphicsSceneMouseEvent *event) {
	if ((cropDragging_ || cropResizing_) && event) {
		if (rect_.width() > 1e-9 && rect_.height() > 1e-9) {
			QRectF start = cropStartRect01_.normalized();
			start.setWidth(std::clamp(start.width(), 1e-6, 1.0));
			start.setHeight(std::clamp(start.height(), 1e-6, 1.0));
			start.setX(std::clamp(start.x(), 0.0, 1.0 - start.width()));
			start.setY(std::clamp(start.y(), 0.0, 1.0 - start.height()));

			const QPointF lp = event->pos();
			const double u = std::clamp(double((lp.x() - rect_.left()) / rect_.width()), 0.0, 1.0);
			const double v = std::clamp(double((lp.y() - rect_.top()) / rect_.height()), 0.0, 1.0);

			double x0 = start.x();
			double y0 = start.y();
			double x1 = start.x() + start.width();
			double y1 = start.y() + start.height();
			const double minW = 1e-4;
			const double minH = 1e-4;

			if (cropDragging_) {
				const QPointF d = lp - cropStartLocal_;
				QRectF r = start;
				r.setX(r.x() + (d.x() / rect_.width()));
				r.setY(r.y() + (d.y() / rect_.height()));
				r.setX(std::clamp(r.x(), 0.0, 1.0 - r.width()));
				r.setY(std::clamp(r.y(), 0.0, 1.0 - r.height()));
				if (r != cropRect01_) {
					cropRect01_ = r;
					cropDirty_ = true;
					update();
				}
				event->accept();
				return;
			}

			auto clampRect = [&](double &ax0, double &ay0, double &ax1, double &ay1) {
				ax0 = std::clamp(ax0, 0.0, 1.0 - minW);
				ay0 = std::clamp(ay0, 0.0, 1.0 - minH);
				ax1 = std::clamp(ax1, minW, 1.0);
				ay1 = std::clamp(ay1, minH, 1.0);
				if (ax1 < ax0 + minW) ax1 = ax0 + minW;
				if (ay1 < ay0 + minH) ay1 = ay0 + minH;
				ax0 = std::clamp(ax0, 0.0, 1.0 - (ax1 - ax0));
				ay0 = std::clamp(ay0, 0.0, 1.0 - (ay1 - ay0));
			};

			const bool lockAspect = (cropAspect_ > 1e-9);

			switch (activeHandle_) {
				case Handle::Left:
					x0 = std::clamp(u, 0.0, x1 - minW);
					break;
				case Handle::Right:
					x1 = std::clamp(u, x0 + minW, 1.0);
					break;
				case Handle::Top:
					y0 = std::clamp(v, 0.0, y1 - minH);
					break;
				case Handle::Bottom:
					y1 = std::clamp(v, y0 + minH, 1.0);
					break;
				case Handle::TopLeft:
					x0 = std::clamp(u, 0.0, x1 - minW);
					y0 = std::clamp(v, 0.0, y1 - minH);
					break;
				case Handle::TopRight:
					x1 = std::clamp(u, x0 + minW, 1.0);
					y0 = std::clamp(v, 0.0, y1 - minH);
					break;
				case Handle::BottomLeft:
					x0 = std::clamp(u, 0.0, x1 - minW);
					y1 = std::clamp(v, y0 + minH, 1.0);
					break;
				case Handle::BottomRight:
					x1 = std::clamp(u, x0 + minW, 1.0);
					y1 = std::clamp(v, y0 + minH, 1.0);
					break;
				default:
					break;
			}

			if (lockAspect) {
				const double cx = (x0 + x1) * 0.5;
				const double cy = (y0 + y1) * 0.5;
				double w = std::max(minW, x1 - x0);
				double h = std::max(minH, y1 - y0);
				if (activeHandle_ == Handle::Left || activeHandle_ == Handle::Right) {
					h = w / cropAspect_;
					y0 = cy - h * 0.5;
					y1 = cy + h * 0.5;
				} else if (activeHandle_ == Handle::Top || activeHandle_ == Handle::Bottom) {
					w = h * cropAspect_;
					x0 = cx - w * 0.5;
					x1 = cx + w * 0.5;
				} else {
					switch (activeHandle_) {
						case Handle::TopLeft: {
							const double fx = x1;
							const double fy = y1;
							w = std::max(minW, fx - x0);
							h = w / cropAspect_;
							y0 = fy - h;
							break;
						}
						case Handle::TopRight: {
							const double fx = x0;
							const double fy = y1;
							w = std::max(minW, x1 - fx);
							h = w / cropAspect_;
							y0 = fy - h;
							break;
						}
						case Handle::BottomLeft: {
							const double fx = x1;
							const double fy = y0;
							w = std::max(minW, fx - x0);
							h = w / cropAspect_;
							y1 = fy + h;
							break;
						}
						case Handle::BottomRight: {
							const double fx = x0;
							const double fy = y0;
							w = std::max(minW, x1 - fx);
							h = w / cropAspect_;
							y1 = fy + h;
							break;
						}
						default:
							break;
					}
				}
			}

			clampRect(x0, y0, x1, y1);
			QRectF r(x0, y0, x1 - x0, y1 - y0);
			if (r != cropRect01_) {
				cropRect01_ = r;
				cropDirty_ = true;
				update();
			}
		}
		event->accept();
		return;
	}
	IndexedItemBase::mouseMoveEvent(event);
}

void ImageItem::mouseReleaseEvent(QGraphicsSceneMouseEvent *event) {
	if (cropDragging_ || cropResizing_) {
		cropDragging_ = false;
		cropResizing_ = false;
		activeHandle_ = Handle::None;
		if (event) event->accept();
		scheduleCropCommit(0);
		return;
	}
	IndexedItemBase::mouseReleaseEvent(event);
}

void ImageItem::wheelEvent(QGraphicsSceneWheelEvent *event) {
	if (event && cropEditMode_ && rect_.isValid() && rect_.width() > 1e-9 && rect_.height() > 1e-9) {
		const int delta = event->delta();
		if (delta != 0) {
			cropEnabled_ = true;
			const double steps = double(delta) / 120.0;
			const double factor = std::pow(1.12, steps);
			const QPointF lp = event->pos();
			const double xr = std::clamp(double((lp.x() - rect_.left()) / rect_.width()), 0.0, 1.0);
			const double yr = std::clamp(double((lp.y() - rect_.top()) / rect_.height()), 0.0, 1.0);
			QRectF r = cropRect01_.normalized();
			r.setWidth(std::clamp(r.width(), 1e-6, 1.0));
			r.setHeight(std::clamp(r.height(), 1e-6, 1.0));
			const double cx = xr;
			const double cy = yr;
			double newW = std::clamp(r.width() / factor, 1e-4, 1.0);
			double newH = std::clamp(r.height() / factor, 1e-4, 1.0);
			if (cropAspect_ > 1e-9) {
				newH = std::clamp(newW / cropAspect_, 1e-4, 1.0);
			}
			double nx = cx - 0.5 * newW;
			double ny = cy - 0.5 * newH;
			nx = std::clamp(nx, 0.0, 1.0 - newW);
			ny = std::clamp(ny, 0.0, 1.0 - newH);
			QRectF nr(nx, ny, newW, newH);
			if (nr != cropRect01_) {
				cropRect01_ = nr;
				cropDirty_ = true;
				update();
				scheduleCropCommit(180);
			}
			event->accept();
			return;
		}
	}
	IndexedItemBase::wheelEvent(event);
}

// ---------------------------------------------------------------------------
// commitCropIfDirty
// ---------------------------------------------------------------------------

void ImageItem::commitCropIfDirty() {
	if (!cropDirty_) return;
	cropDirty_ = false;
	const int idx = shapeIndex();
	const QRectF cr = cropRect01_;
	auto cb = onCropChanged;
	if (!cb) return;
	QTimer::singleShot(0, [cb, idx, cr]() {
		if (cb) cb(idx, cr);
	});
}

} // namespace laserapp

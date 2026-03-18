// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "main_helpers.h"
#include <QStandardPaths>
#include <QDir>
#include <QFile>
#include <QTextStream>
#include <QDateTime>
#include <QImageWriter>
#include <QBuffer>
#include <QImageReader>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QPainter>
#include <QPixmap>
#include <QFont>
#include <QFileInfo>
#include <QUrl>
#include <QtGlobal>
#include <cmath>

#ifdef Q_OS_WIN
#include <windows.h>
#include <dbghelp.h>
#pragma comment(lib, "dbghelp.lib")
#endif

#include "easyset_crypto.h"
#include "clipper2/clipper.h"
#include "clipper2/clipper.engine.h"

namespace main_helpers {

QString getCrashLogPath() {
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/crash_dumps";
}

#ifdef Q_OS_WIN
static LONG WINAPI laserAppCrashHandler(EXCEPTION_POINTERS *ep) {
    const QString crashDir = getCrashLogPath();
    QDir().mkpath(crashDir);
    const QString timestamp = QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss");
    const QString dumpPath = crashDir + "/crash_" + timestamp + ".dmp";

    HANDLE hFile = CreateFileW(
        reinterpret_cast<const wchar_t *>(dumpPath.utf16()),
        GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);

    if (hFile != INVALID_HANDLE_VALUE) {
        MINIDUMP_EXCEPTION_INFORMATION mei;
        mei.ThreadId = GetCurrentThreadId();
        mei.ExceptionPointers = ep;
        mei.ClientPointers = FALSE;

        MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), hFile,
            MiniDumpWithDataSegs, &mei, NULL, NULL);
        CloseHandle(hFile);
    }

    const QString logPath = crashDir + "/crash_" + timestamp + ".txt";
    QFile log(logPath);
    if (log.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QTextStream ts(&log);
        ts << "AxisGlam Crash Report\n";
        ts << "======================\n";
        ts << "Time: " << QDateTime::currentDateTime().toString(Qt::ISODate) << "\n";
        ts << "Exception Code: 0x" << QString::number(ep->ExceptionRecord->ExceptionCode, 16) << "\n";
        ts << "Exception Address: 0x" << QString::number(reinterpret_cast<quintptr>(ep->ExceptionRecord->ExceptionAddress), 16) << "\n";
        log.close();
    }

    return EXCEPTION_EXECUTE_HANDLER;
}

void installCrashHandler() {
    SetUnhandledExceptionFilter(laserAppCrashHandler);
}
#else
void installCrashHandler() {
    (void)0;
}
#endif

QString getAutoSavePath() {
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/autosave.laserapp";
}

QString getAutoSaveBackupPath() {
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/autosave_backup.laserapp";
}

void logAppEvent(const QString &event) {
    const QString logDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(logDir);
    QFile log(logDir + "/app_events.log");
    if (log.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text)) {
        QTextStream ts(&log);
        ts << QDateTime::currentDateTime().toString(Qt::ISODate) << " - " << event << "\n";
        log.close();
    }
}

QList<QPolygonF> pathPolygonsPreferFill(const QPainterPath &p) {
    if (p.fillRule() == Qt::OddEvenFill) return p.toFillPolygons();
    return p.toSubpathPolygons();
}

QRect cropRectPixels01(const QSize &sz, const QRectF &crop01In) {
    const int w = sz.width(); const int h = sz.height(); if (w <= 0 || h <= 0) return QRect();
    QRectF r = crop01In.normalized(); const double x0 = std::clamp(r.x(), 0.0, 1.0);
    const double y0 = std::clamp(r.y(), 0.0, 1.0);
    const double x1 = std::clamp(r.x() + r.width(), 0.0, 1.0);
    const double y1 = std::clamp(r.y() + r.height(), 0.0, 1.0);
    if (x1 <= x0 + 1e-12 || y1 <= y0 + 1e-12) return QRect();
    const int ix0 = std::clamp(int(std::floor(x0 * double(w))), 0, w - 1);
    const int iy0 = std::clamp(int(std::floor(y0 * double(h))), 0, h - 1);
    const int ix1 = std::clamp(int(std::ceil(x1 * double(w))), ix0 + 1, w);
    const int iy1 = std::clamp(int(std::ceil(y1 * double(h))), iy0 + 1, h);
    return QRect(ix0, iy0, ix1 - ix0, iy1 - iy0);
}

QString imageToPngDataUrl(const QImage &img) {
    if (img.isNull() || img.width() <= 0 || img.height() <= 0) return QString();
    QByteArray bytes; QBuffer buf(&bytes); if (!buf.open(QIODevice::WriteOnly)) return QString();
    QImageWriter w(&buf, "PNG"); w.setQuality(100); if (!w.write(img)) return QString();
    const QByteArray b64 = bytes.toBase64(); return QStringLiteral("data:image/png;base64,") + QString::fromLatin1(b64);
}

QIcon toolIconFor(const QString &tool, const QPalette &pal) {
    QPixmap pix(64, 64);
    pix.fill(Qt::transparent);

    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing, true);
    QPen pen(pal.color(QPalette::Highlight));
    pen.setWidthF(3.0);
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);

    const QString t = tool.trimmed().toLower();
    if (t == "rect") {
        p.drawRoundedRect(QRectF(16, 18, 32, 28), 4, 4);
    } else if (t == "circle") {
        p.drawEllipse(QPointF(32, 32), 16, 16);
    } else if (t == "line") {
        p.drawLine(QPointF(16, 46), QPointF(48, 18));
    } else if (t == "pencil") {
        QPainterPath body; body.moveTo(18,44); body.lineTo(42,20); p.drawPath(body);
        QPainterPath tip; tip.moveTo(42,20); tip.lineTo(50,28); tip.lineTo(46,32); tip.closeSubpath();
        p.setBrush(pal.color(QPalette::Highlight)); p.drawPath(tip);
    } else if (t == "pen" || t == "bezier") {
        QPainterPath curve; curve.moveTo(16,40); curve.cubicTo(24,20,40,44,48,24); p.drawPath(curve);
        QPen dotPen = pen; dotPen.setWidthF(1.5); p.setPen(dotPen);
        p.drawLine(QPointF(16,40), QPointF(24,20)); p.drawLine(QPointF(48,24), QPointF(40,44));
        p.setBrush(pal.color(QPalette::Highlight)); p.drawEllipse(QPointF(16,40),4,4); p.drawEllipse(QPointF(48,24),4,4);
        p.setBrush(Qt::white); p.drawEllipse(QPointF(24,20),3,3); p.drawEllipse(QPointF(40,44),3,3);
    } else if (t == "text") {
        QFont font; font.setBold(true); font.setPointSize(28); p.setFont(font); p.drawText(QRectF(0,0,64,64), Qt::AlignCenter, "T");
    } else if (t == "offset") {
        p.drawRoundedRect(QRectF(16,18,30,26),4,4);
        QPen pen2 = pen; pen2.setWidthF(2.0); p.setPen(pen2); p.drawRoundedRect(QRectF(22,24,30,26),4,4);
    } else if (t == "hex" || t == "hexagon" || t == "polygon") {
        QPolygonF poly; poly.reserve(6); const QPointF c(32.0,32.0); const double r = 18.0;
        for (int i=0;i<6;++i){ const double a=(M_PI/3.0)*double(i)-(M_PI/2.0); poly.push_back(QPointF(c.x()+r*std::cos(a),c.y()+r*std::sin(a))); }
        p.drawPolygon(poly);
    } else if (t == "trace") {
        p.drawRoundedRect(QRectF(16,16,32,32),4,4); QPainterPath wave; wave.moveTo(20,38); wave.cubicTo(26,24,34,48,44,26); p.drawPath(wave);
    } else if (t == "nodes" || t == "editnodes") {
        QPainterPath pl; pl.moveTo(16,42); pl.lineTo(28,26); pl.lineTo(40,36); pl.lineTo(48,20); p.drawPath(pl);
        QPen dotPen = pen; dotPen.setWidthF(2.0); p.setPen(dotPen); p.setBrush(Qt::NoBrush);
        p.drawEllipse(QPointF(16,42),4,4); p.drawEllipse(QPointF(28,26),4,4); p.drawEllipse(QPointF(40,36),4,4); p.drawEllipse(QPointF(48,20),4,4);
    } else if (t == "crop") {
        p.drawLine(QPointF(18,26),QPointF(18,18)); p.drawLine(QPointF(18,18),QPointF(26,18)); p.drawLine(QPointF(46,38),QPointF(46,46)); p.drawLine(QPointF(46,46),QPointF(38,46));
        QPen pen2 = pen; pen2.setWidthF(2.0); p.setPen(pen2); p.drawRoundedRect(QRectF(22,22,24,24),3,3);
    } else if (t == "measure" || t == "ruler") {
        p.drawLine(QPointF(16,46),QPointF(48,18)); QPen tickPen = pen; tickPen.setWidthF(2.0); p.setPen(tickPen);
        p.drawLine(QPointF(12,42),QPointF(20,50)); p.drawLine(QPointF(44,14),QPointF(52,22)); p.drawLine(QPointF(28,28),QPointF(24,24)); p.drawLine(QPointF(36,36),QPointF(40,40));
    } else {
        QPainterPath arrow; arrow.moveTo(20,14); arrow.lineTo(20,48); arrow.lineTo(30,40); arrow.lineTo(38,56); p.drawPath(arrow);
    }

    return QIcon(pix);
}

void applyFuturisticTheme(QApplication &app) {
    QApplication::setStyle("Fusion");
    QPalette p;
    // Modern dark theme with richer contrast
    p.setColor(QPalette::Window, QColor(18, 21, 30));
    p.setColor(QPalette::WindowText, QColor(235, 240, 250));
    p.setColor(QPalette::Base, QColor(12, 15, 22));
    p.setColor(QPalette::AlternateBase, QColor(20, 24, 34));
    p.setColor(QPalette::Text, QColor(235, 240, 250));
    p.setColor(QPalette::Button, QColor(24, 28, 40));
    p.setColor(QPalette::ButtonText, QColor(235, 240, 250));
    p.setColor(QPalette::ToolTipBase, QColor(32, 36, 48));
    p.setColor(QPalette::ToolTipText, QColor(235, 240, 250));
    p.setColor(QPalette::Highlight, QColor(16, 185, 210));
    p.setColor(QPalette::HighlightedText, QColor(255, 255, 255));
    p.setColor(QPalette::Link, QColor(32, 200, 225));
    p.setColor(QPalette::BrightText, QColor(255, 105, 150));
    app.setPalette(p);
    const QString qss = QString::fromUtf8(R"QSS(
QMainWindow { background: palette(window); }
QMenuBar { background: transparent; padding: 6px 8px; spacing: 4px; }
QMenuBar::item { padding: 8px 14px; border-radius: 8px; background: transparent; }
QMenuBar::item:selected { background: rgba(16, 185, 210, 35); color: white; }
QMenu { background: #1a1e2b; border: 1px solid rgba(16, 185, 210, 80); border-radius: 10px; padding: 8px; }
QMenu::item { padding: 10px 24px; border-radius: 7px; margin: 2px 4px; }
QMenu::item:selected { background: rgba(16, 185, 210, 45); color: white; }
QToolBar { background: transparent; border: 0px; spacing: 8px; padding: 6px; }
QToolButton { background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 rgba(255,255,255,12), stop:1 rgba(255,255,255,6)); border: 1px solid rgba(16,185,210,50); border-radius: 10px; padding: 8px 12px; }
QToolButton:checked { background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 rgba(16,185,210,45), stop:1 rgba(16,185,210,35)); border: 1px solid rgba(16,185,210,160); }
QToolButton:hover { border: 1px solid rgba(16,185,210,140); }
QPushButton { background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 rgba(255,255,255,12), stop:1 rgba(255,255,255,6)); border: 1px solid rgba(16,185,210,60); border-radius: 10px; padding: 9px 16px; }
QPushButton:hover { border: 1px solid rgba(16,185,210,150); }
QPushButton:pressed { background: rgba(16,185,210,35); }
QPushButton:disabled { background: rgba(255,255,255,4); border: 1px solid rgba(255,255,255,15); color: rgba(235,240,250,100); }
)QSS");
    app.setStyleSheet(qss);
}

QPolygonF rdpSimplify(const QPolygonF &in, double epsilon) {
    if (in.size() <= 2 || epsilon <= 0.0) return in;
    auto pointLineDist2 = [](const QPointF &p, const QPointF &a, const QPointF &b) {
        const QPointF ab = b - a; const double ab2 = ab.x()*ab.x() + ab.y()*ab.y(); if (ab2 < 1e-12) { const QPointF ap = p - a; return ap.x()*ap.x() + ap.y()*ap.y(); }
        const QPointF ap = p - a; double t = (ap.x()*ab.x() + ap.y()*ab.y()) / ab2; t = std::clamp(t, 0.0, 1.0); const QPointF proj = a + ab * t; const QPointF d = p - proj; return d.x()*d.x() + d.y()*d.y();
    };
    const double eps2 = epsilon * epsilon; QVector<int> stack; stack.reserve(in.size()*2); QVector<char> keep(in.size(), 0); keep[0] = 1; keep[in.size()-1] = 1; stack.push_back(0); stack.push_back(in.size()-1);
    while (!stack.isEmpty()) {
        const int end = stack.takeLast(); const int start = stack.takeLast(); int index = -1; double dmax = 0.0;
        for (int i=start+1;i<end;++i) { const double d2 = pointLineDist2(in[i], in[start], in[end]); if (d2 > dmax) { dmax = d2; index = i; } }
        if (index >= 0 && dmax > eps2) { keep[index] = 1; stack.push_back(start); stack.push_back(index); stack.push_back(index); stack.push_back(end); }
    }
    QPolygonF out; out.reserve(in.size()); for (int i=0;i<in.size();++i) if (keep[i]) out.push_back(in[i]); return out;
}

double signedArea(const QPolygonF &poly) {
    if (poly.size() < 3) return 0.0; double a = 0.0;
    for (int i=0;i<poly.size();++i) { const QPointF p0 = poly[i]; const QPointF p1 = poly[(i+1)%poly.size()]; a += (p0.x()*p1.y()) - (p1.x()*p0.y()); }
    return 0.5 * a;
}

QPointF polygonCentroid(const QPolygonF &polyClosed) {
    QPolygonF poly = polyClosed; if (poly.size()>=2 && poly.first()==poly.last()) poly.removeLast();
    if (poly.size() < 3) return poly.isEmpty() ? QPointF() : poly.first();
    double a=0.0,cx=0.0,cy=0.0;
    for (int i=0;i<poly.size();++i) {
        const QPointF p0 = poly[i]; const QPointF p1 = poly[(i+1)%poly.size()]; const double k = (p0.x()*p1.y()) - (p1.x()*p0.y()); a += k; cx += (p0.x()+p1.x())*k; cy += (p0.y()+p1.y())*k;
    }
    if (std::abs(a) < 1e-12) {
        QPointF s(0,0); for (const QPointF &p : poly) s += p; return s / double(poly.size());
    }
    a *= 0.5; cx /= (6.0*a); cy /= (6.0*a); return QPointF(cx, cy);
}

bool pointInPolygon(const QPointF &pt, const QPolygonF &polyClosed) {
    QPolygonF poly = polyClosed; if (poly.size()>=2 && poly.first()==poly.last()) poly.removeLast(); if (poly.size()<3) return false;
    bool inside = false; for (int i=0,j=poly.size()-1;i<poly.size();j=i++) { const QPointF a = poly[i]; const QPointF b = poly[j]; const bool intersect = ((a.y() > pt.y()) != (b.y() > pt.y())) && (pt.x() < (b.x()-a.x()) * (pt.y()-a.y()) / ((b.y()-a.y())==0.0 ? 1e-12 : (b.y()-a.y())) + a.x()); if (intersect) inside = !inside; }
    return inside;
}

QVector<QPolygonF> keepOuterPolygonsOnly(const QVector<QPolygonF> &polys) {
    QVector<QPolygonF> out; out.reserve(polys.size()); QVector<double> areas; areas.reserve(polys.size()); QVector<QPointF> cents; cents.reserve(polys.size());
    for (const auto &p : polys) { areas.push_back(std::abs(signedArea(p))); cents.push_back(polygonCentroid(p)); }
    for (int i=0;i<polys.size();++i) {
        bool contained = false;
        for (int j=0;j<polys.size();++j) {
            if (i==j) continue; if (areas[j] <= areas[i] + 1e-6) continue; if (pointInPolygon(cents[i], polys[j])) { contained = true; break; }
        }
        if (!contained) out.push_back(polys[i]);
    }
    return out;
}

int easySetTryImportMaterialParaIntoLibrary(QWidget *parent, int materialParaId) {
    Q_UNUSED(parent);
    Q_UNUSED(materialParaId);
    return -1;
}

QString easySetPreferredDeviceModeCode() {
    return QStringLiteral("MDP2");
}

// ────────────────────────────────────────────────────────────────────────────
// Safe QPainterPath boolean operations via Clipper2
// ────────────────────────────────────────────────────────────────────────────

static constexpr double kBoolOpScale = 10000.0;

static Clipper2Lib::Paths64 pathToCl2Polys(const QPainterPath &path)
{
    using namespace Clipper2Lib;
    Paths64 result;
    const QList<QPolygonF> polys = path.toSubpathPolygons();
    result.reserve(polys.size());
    for (const QPolygonF &poly : polys) {
        int last = poly.size();
        // Clipper2 paths must NOT have the first point repeated at the end.
        if (last >= 2 &&
            std::abs(poly[0].x() - poly[last - 1].x()) < 1e-9 &&
            std::abs(poly[0].y() - poly[last - 1].y()) < 1e-9)
            --last;
        if (last < 3) continue;
        Path64 p;
        p.reserve(last);
        for (int i = 0; i < last; ++i)
            p.push_back(Point64(static_cast<int64_t>(poly[i].x() * kBoolOpScale),
                                static_cast<int64_t>(poly[i].y() * kBoolOpScale)));
        result.push_back(std::move(p));
    }
    return result;
}

static QPainterPath cl2PolysToPainterPath(const Clipper2Lib::Paths64 &paths)
{
    QPainterPath result;
    for (const Clipper2Lib::Path64 &p : paths) {
        if (p.empty()) continue;
        result.moveTo(p[0].x / kBoolOpScale, p[0].y / kBoolOpScale);
        for (size_t i = 1; i < p.size(); ++i)
            result.lineTo(p[i].x / kBoolOpScale, p[i].y / kBoolOpScale);
        result.closeSubpath();
    }
    return result;
}

QPainterPath main_helpers::safeSimplify(const QPainterPath &path)
{
    using namespace Clipper2Lib;
    return cl2PolysToPainterPath(Union(pathToCl2Polys(path), FillRule::NonZero));
}

QPainterPath main_helpers::safeDiff(const QPainterPath &subject, const QPainterPath &clip)
{
    using namespace Clipper2Lib;
    return cl2PolysToPainterPath(
        Difference(pathToCl2Polys(subject), pathToCl2Polys(clip), FillRule::EvenOdd));
}

QPainterPath main_helpers::safeIntersect(const QPainterPath &subject, const QPainterPath &clip)
{
    using namespace Clipper2Lib;
    return cl2PolysToPainterPath(
        Intersect(pathToCl2Polys(subject), pathToCl2Polys(clip), FillRule::EvenOdd));
}

QPainterPath main_helpers::safeUnite(const QPainterPath &a, const QPainterPath &b)
{
    using namespace Clipper2Lib;
    Paths64 combined = pathToCl2Polys(a);
    const Paths64 bPaths = pathToCl2Polys(b);
    combined.insert(combined.end(), bPaths.begin(), bPaths.end());
    return cl2PolysToPainterPath(Union(combined, FillRule::EvenOdd));
}

QPainterPath main_helpers::safeClipOpenPaths(const QPainterPath &openPaths, const QPainterPath &clip)
{
    using namespace Clipper2Lib;
    // Tessellate the closed clip shape to polygons (handles bezier ellipses, etc.)
    const Paths64 clipPolys = pathToCl2Polys(clip);
    if (clipPolys.empty()) return openPaths;

    // Build open-path segments from openPaths.
    // toSubpathPolygons() gives each moveTo/lineTo run as a polygon — strip close point.
    Paths64 openSegs;
    const QList<QPolygonF> polys = openPaths.toSubpathPolygons();
    openSegs.reserve(polys.size());
    for (const QPolygonF &poly : polys) {
        if (poly.size() < 2) continue;
        Path64 p;
        p.reserve(poly.size());
        for (const QPointF &pt : poly)
            p.push_back(Point64(static_cast<int64_t>(pt.x() * kBoolOpScale),
                                static_cast<int64_t>(pt.y() * kBoolOpScale)));
        openSegs.push_back(std::move(p));
    }
    if (openSegs.empty()) return {};

    // Use Clipper64 with AddOpenSubject to clip line segments by the closed polygon.
    Clipper64 clipper;
    clipper.AddOpenSubject(openSegs);
    clipper.AddClip(clipPolys);

    Paths64 closedSolution;
    Paths64 openSolution;
    clipper.Execute(ClipType::Intersection, FillRule::EvenOdd, closedSolution, openSolution);

    // Convert clipped open segments back to a QPainterPath (as open line subpaths).
    QPainterPath result;
    for (const Path64 &p : openSolution) {
        if (p.size() < 2) continue;
        result.moveTo(p[0].x / kBoolOpScale, p[0].y / kBoolOpScale);
        for (size_t i = 1; i < p.size(); ++i)
            result.lineTo(p[i].x / kBoolOpScale, p[i].y / kBoolOpScale);
    }
    return result;
}

} // namespace main_helpers

// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "ruler_widget.h"
#include <QPainter>
#include <QMouseEvent>
#include <QPalette>
#include <QtMath>

RulerWidget::RulerWidget(Orientation orientation, QWidget* parent)
    : QWidget(parent), orientation_(orientation) {
    setMouseTracking(true);
    setMinimumSize(orientation == Horizontal ? QSize(40, 22) : QSize(22, 40));
}

void RulerWidget::setOrigin(double originPx) { originPx_ = originPx; update(); }
void RulerWidget::setScale(double pxPerUnit) { pxPerUnit_ = pxPerUnit; update(); }
void RulerWidget::setLength(int lengthPx) { lengthPx_ = lengthPx; updateGeometry(); update(); }
void RulerWidget::setShowCursor(bool show, double cursorPosPx) { showCursor_ = show; cursorPosPx_ = cursorPosPx; update(); }

QSize RulerWidget::sizeHint() const {
    return orientation_ == Horizontal ? QSize(lengthPx_, 22) : QSize(22, lengthPx_);
}

void RulerWidget::setTransform(const QTransform& t) {
    viewTransform_ = t;
    update();
}

void RulerWidget::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::TextAntialiasing, true);
    p.setRenderHint(QPainter::Antialiasing, false);

    // Theme-aware ruler colors. Keep light mode soft (not dark, not glaring)
    // and keep dark mode clearly differentiated from light.
    const bool darkUi = palette().color(QPalette::Window).lightness() < 128;
    const QColor bg = darkUi ? QColor(36, 42, 50) : QColor(236, 241, 247);
    const QColor border = darkUi ? QColor(125, 148, 172, 90) : QColor(146, 164, 184, 140);
    const QColor tickMajor = darkUi ? QColor(220, 228, 238) : QColor(72, 86, 102);
    const QColor tickMinor = darkUi ? QColor(150, 164, 180) : QColor(130, 143, 158);
    const QColor textCol = darkUi ? QColor(224, 232, 242) : QColor(70, 84, 100);

    p.fillRect(rect(), bg);
    p.setPen(QPen(border, 1));
    if (orientation_ == Horizontal) {
        p.drawLine(0, height() - 1, width(), height() - 1);
    } else {
        p.drawLine(width() - 1, 0, width() - 1, height());
    }

    const QString unitName = property("unitName").isValid() ? property("unitName").toString() : QStringLiteral("mm");

    // pxPerUnit_ is provided by main.cpp and already accounts for mm/in.
    const double pxPerUnit = (pxPerUnit_ > 0.0) ? pxPerUnit_ : std::abs(orientation_ == Horizontal ? viewTransform_.m11() : viewTransform_.m22());
    if (!(pxPerUnit > 0.0)) {
        return;
    }

    double sceneAtTopLeft = 0.0;
    if (property("sceneAtTopLeft").isValid()) {
        sceneAtTopLeft = property("sceneAtTopLeft").toDouble();
    } else {
        const QTransform inv = viewTransform_.inverted();
        sceneAtTopLeft = (orientation_ == Horizontal) ? inv.map(QPointF(0, 0)).x() : inv.map(QPointF(0, 0)).y();
    }

    double minor = 1.0;
    if (property("gridStep").isValid()) {
        const double v = property("gridStep").toDouble();
        if (v > 0.0) minor = v;
    }
    const double major = 10.0 * minor;

    // Match SvgView::drawBackground start/end computation exactly
    // left = floor(rect.left() / minor) * minor
    const int axisLenPx = (orientation_ == Horizontal) ? width() : height();
    const double viewEndUnit = sceneAtTopLeft + (double(axisLenPx) / pxPerUnit);
    const double startUnit = std::floor(sceneAtTopLeft / minor) * minor;
    const double endUnit = std::ceil(viewEndUnit / minor) * minor;

    // Determine labeling cadence so labels don't overlap
    constexpr int kMinLabelPx = 60;
    int decimals = 0;
    if (unitName == QStringLiteral("mm")) {
        if (major < 1.0) decimals = 2;
        else if (major < 10.0) decimals = 1;
        else decimals = 0;
    } else {
        decimals = (major < 0.1) ? 3 : 2;
    }

    // labelDiv: how many minor steps per label (at least 1)
    qint64 labelDiv = 1;
    while ((minor * double(labelDiv)) * pxPerUnit < kMinLabelPx && labelDiv < 1000000) {
        labelDiv *= 2;
    }

    // Choose displayMinor (a multiple of minor) using a 1-2-5 sequence so ticks
    // thin out naturally: 1,2,5,10,20,50... This avoids dense bars but keeps
    // visually-meaningful spacing.
    double displayMinor = minor;
    constexpr double kMinDisplayMinorPx = 6.0;
    int phase = 0; // 0-> *2, 1-> *2.5, 2-> *2
    auto nextNice = [](double s, int &ph) {
        double mul = (ph == 0) ? 2.0 : (ph == 1 ? 2.5 : 2.0);
        ph = (ph + 1) % 3;
        return s * mul;
    };
    while (displayMinor * pxPerUnit < kMinDisplayMinorPx) {
        displayMinor = nextNice(displayMinor, phase);
        if (displayMinor > 1e9) break;
    }

    // Font: lighter and smaller to reduce "squished" look.
    QFont f = font();
    f.setPointSizeF(8.5);
    f.setBold(false);
    p.setFont(f);

    const qint64 startIndex = (qint64)std::floor(startUnit / minor);
    const qint64 endIndex = (qint64)std::floor(endUnit / minor);

    int lastLabelPx = std::numeric_limits<int>::min() / 2;

    for (qint64 idx = startIndex; idx <= endIndex; ++idx) {
        const double unit = double(idx) * minor;
        const int posPx = int(std::lround((unit - sceneAtTopLeft) * pxPerUnit + originPx_));
        if (posPx < 0 || posPx > axisLenPx) continue;

        const bool isZero = qFuzzyIsNull(unit);
        const bool isMajor = (std::fmod(std::abs(unit), major) < 1e-6);
        const bool isLabel = (idx % labelDiv == 0) || isZero;
        // drawMinorThis if the unit lines up with displayMinor (1-2-5 sequence)
        const bool drawMinorThis = (std::fmod(std::abs(unit), displayMinor) < 1e-6);

        const int longLen = 14;
        const int shortLen = 7;
        const int len = (isMajor || isZero) ? longLen : shortLen;
        if (orientation_ == Horizontal) {
            // Only draw ticks for labeled positions
            if (isLabel) {
                p.setPen((isMajor || isZero) ? tickMajor : tickMinor);
                p.drawLine(posPx, height() - 2, posPx, height() - 2 - len);
            }

            if (isLabel && (posPx - lastLabelPx) >= kMinLabelPx) {
                p.setPen(textCol);
                const QString label = QString::number(unit, 'f', decimals);
                p.drawText(posPx + 3, 14, label);
                lastLabelPx = posPx;
            }
        } else {
            // Only draw ticks for labeled positions
            if (isLabel) {
                p.setPen((isMajor || isZero) ? tickMajor : tickMinor);
                p.drawLine(width() - 2, posPx, width() - 2 - len, posPx);
            }

            if (isLabel && (posPx - lastLabelPx) >= kMinLabelPx) {
                p.save();
                p.setPen(textCol);
                const QString label = QString::number(unit, 'f', decimals);
                p.translate(12, posPx + 12);
                p.rotate(-90);
                p.drawText(0, 0, label);
                p.restore();
                lastLabelPx = posPx;
            }
        }
    }
}

void RulerWidget::mousePressEvent(QMouseEvent* e) {
    if (e->button() == Qt::LeftButton) {
        dragging_ = true;
        double posPx = (orientation_ == Horizontal) ? e->position().x() : e->position().y();
        emit guideDragStarted(posPx, e->button());
    }
    QWidget::mousePressEvent(e);
}

void RulerWidget::mouseMoveEvent(QMouseEvent* e) {
    if (dragging_) {
        double posPx = (orientation_ == Horizontal) ? e->position().x() : e->position().y();
        emit guideDragMoved(posPx);
    }
}

void RulerWidget::mouseReleaseEvent(QMouseEvent* e) {
    if (dragging_ && e->button() == Qt::LeftButton) {
        dragging_ = false;
        double posPx = (orientation_ == Horizontal) ? e->position().x() : e->position().y();
        emit guideDragFinished(posPx);
    }
}

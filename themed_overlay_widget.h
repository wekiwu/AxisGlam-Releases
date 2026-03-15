// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QWidget>
#include <QPainter>
#include <QPainterPath>
#include <QLinearGradient>
#include <functional>

/// Overlay container that paints its own gradient background + border.
/// This bypasses Qt's stylesheet system entirely — paintEvent draws
/// directly, so no amount of stylesheet caching / deferred re-polish
/// can prevent the background from updating on theme toggle.
class ThemedOverlayWidget : public QWidget {
public:
    struct Theme {
        QColor gradStart;
        QColor gradMid;   // ignored when midStop < 0
        QColor gradEnd;
        qreal  midStop = -1.0; // negative → two-stop gradient

        QColor border;
        QColor topBorder; // drawn over the normal border on the top edge
    };

    explicit ThemedOverlayWidget(QWidget *parent = nullptr)
        : QWidget(parent) {}

    /// Call once after construction to supply both palettes.
    void setThemes(const Theme &dark, const Theme &light, int borderRadius = 10) {
        dark_   = dark;
        light_  = light;
        radius_ = borderRadius;
    }

    /// Toggle the visual theme.  Calls update() internally.
    void setDarkTheme(bool dark) {
        isDark_ = dark;
        update();
    }

    bool isDarkTheme() const { return isDark_; }

    /// Fired after the widget is resized (e.g. when a child widget is shown/hidden).
    /// Assign a lambda here to re-anchor the overlay position from the canvas bottom.
    std::function<void()> onResized;

protected:
    void resizeEvent(QResizeEvent *e) override {
        QWidget::resizeEvent(e);
        if (onResized) onResized();
    }

    void paintEvent(QPaintEvent *) override {
        const Theme &t = isDark_ ? dark_ : light_;

        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);

        // --- gradient fill ---
        QLinearGradient grad(0, 0, 0, height());
        grad.setColorAt(0.0, t.gradStart);
        if (t.midStop >= 0.0)
            grad.setColorAt(t.midStop, t.gradMid);
        grad.setColorAt(1.0, t.gradEnd);

        const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        QPainterPath path;
        path.addRoundedRect(r, radius_, radius_);
        p.fillPath(path, grad);

        // --- border ---
        if (t.border.isValid()) {
            p.setPen(QPen(t.border, 1.0));
            p.drawPath(path);
        }

        // --- accent top border (drawn over) ---
        if (t.topBorder.isValid() && t.topBorder != t.border) {
            const qreal half = radius_;
            p.setPen(QPen(t.topBorder, 1.0));
            p.drawLine(QPointF(r.left() + half, r.top()),
                       QPointF(r.right() - half, r.top()));
        }
    }

private:
    Theme dark_;
    Theme light_;
    int   radius_ = 10;
    bool  isDark_ = true;
};

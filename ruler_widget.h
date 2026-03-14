// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QTransform>
#include <QWidget>

class RulerWidget : public QWidget {
    Q_OBJECT
public:
    enum Orientation { Horizontal, Vertical };
    RulerWidget(Orientation orientation, QWidget* parent = nullptr);
    void setOrigin(double originPx);
    void setScale(double pxPerUnit);
    void setLength(int lengthPx);
    void setShowCursor(bool show, double cursorPosPx = 0.0);
    QSize sizeHint() const override;
    Orientation orientation() const { return orientation_; }
    void setTransform(const QTransform& t);

signals:
    void guideDragStarted(double posPx, Qt::MouseButton button);
    void guideDragMoved(double posPx);
    void guideDragFinished(double posPx);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    Orientation orientation_;
    double originPx_ = 0.0;
    double pxPerUnit_ = 1.0;
    int lengthPx_ = 100;
    bool dragging_ = false;
    bool showCursor_ = false;
    double cursorPosPx_ = 0.0;
    QTransform viewTransform_ = QTransform();
};

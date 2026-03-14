// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "primitive_params_dialog.h"


#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QLabel>
#include <QPushButton>
#include <QDialogButtonBox>
#include <QPainter>
#include <QtMath>
#include <QTimer>

namespace laserapp {

static const char *kDialogStyle = R"(
    QDialog {
        background: #1a1d24;
        color: #e2e8f0;
    }
    QLabel {
        color: #94a3b8;
        font-size: 12px;
    }
    QLabel#titleLabel {
        color: #e2e8f0;
        font-size: 14px;
        font-weight: bold;
    }
    QDoubleSpinBox, QSpinBox {
        background: #0f1218;
        color: #e2e8f0;
        border: 1px solid rgba(64, 180, 255, 0.3);
        border-radius: 4px;
        padding: 4px 8px;
        font-size: 13px;
        min-width: 80px;
    }
    QDoubleSpinBox:focus, QSpinBox:focus {
        border-color: rgba(64, 180, 255, 0.7);
    }
    QPushButton {
        background: rgba(64, 180, 255, 0.15);
        color: #38bdf8;
        border: 1px solid rgba(64, 180, 255, 0.3);
        border-radius: 5px;
        padding: 6px 20px;
        font-size: 13px;
        font-weight: bold;
    }
    QPushButton:hover {
        background: rgba(64, 180, 255, 0.25);
    }
    QPushButton:pressed {
        background: rgba(64, 180, 255, 0.35);
    }
    QPushButton#cancelBtn {
        background: transparent;
        color: #64748b;
        border: 1px solid rgba(100, 116, 139, 0.3);
    }
    QPushButton#cancelBtn:hover {
        background: rgba(100, 116, 139, 0.1);
    }
)";

PrimitiveParamsDialog::PrimitiveParamsDialog(Primitive3dKind kind, QWidget *parent)
    : QDialog(parent)
{
    setWindowFlags(Qt::Dialog | Qt::FramelessWindowHint);
    setAttribute(Qt::WA_TranslucentBackground, false);
    setStyleSheet(QString::fromLatin1(kDialogStyle));
    buildUi(kind);
}

// ============================================================================
// Primitive Preview Widget — lightweight 3D wireframe via QPainter
// ============================================================================

PrimitivePreviewWidget::PrimitivePreviewWidget(Primitive3dKind kind, QWidget *parent)
    : QWidget(parent), kind_(kind)
{
    setFixedSize(220, 140);
}

void PrimitivePreviewWidget::setParams(float a, float b, float c, int segments) {
    paramA_ = a; paramB_ = b; paramC_ = c; segments_ = segments;
    update();
}

void PrimitivePreviewWidget::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(), QColor(8, 10, 16));

    // Simple isometric-ish projection
    const float cx = width() / 2.0f;
    const float cy = height() / 2.0f;
    const float scale = qMin(width(), height()) * 0.22f;

    // Isometric: project (x,y,z) → screen
    auto project = [&](float x, float y, float z) -> QPointF {
        // Simple isometric: rotate 30° around Y, 20° around X
        const float cosA = 0.866f, sinA = 0.5f;   // ~30°
        const float cosB = 0.94f, sinB = 0.34f;     // ~20°
        float rx = x * cosA + z * sinA;
        float ry = y * cosB - (z * cosA - x * sinA) * sinB;
        return QPointF(cx + rx * scale, cy - ry * scale);
    };

    QPen wirePen(QColor(64, 180, 255, 200), 1.2);
    p.setPen(wirePen);
    p.setBrush(Qt::NoBrush);

    // Normalize sizes for display (~1 unit space)
    const float maxDim = qMax(1.0f, qMax(paramA_, qMax(paramB_, paramC_)));
    const float norm = 1.8f / maxDim;

    switch (kind_) {
    case Primitive3dKind::Box: {
        float hw = paramA_ * norm * 0.5f, hd = paramB_ * norm * 0.5f, hh = paramC_ * norm * 0.5f;
        QPointF v[8] = {
            project(-hw, -hh, -hd), project(hw, -hh, -hd),
            project(hw, -hh, hd),  project(-hw, -hh, hd),
            project(-hw, hh, -hd), project(hw, hh, -hd),
            project(hw, hh, hd),   project(-hw, hh, hd),
        };
        // Bottom
        p.drawLine(v[0], v[1]); p.drawLine(v[1], v[2]); p.drawLine(v[2], v[3]); p.drawLine(v[3], v[0]);
        // Top
        p.drawLine(v[4], v[5]); p.drawLine(v[5], v[6]); p.drawLine(v[6], v[7]); p.drawLine(v[7], v[4]);
        // Verticals
        p.drawLine(v[0], v[4]); p.drawLine(v[1], v[5]); p.drawLine(v[2], v[6]); p.drawLine(v[3], v[7]);
        break;
    }
    case Primitive3dKind::Cylinder: {
        float h = paramA_ * norm * 0.5f, r = paramB_ * norm;
        int segs = qMax(8, qMin(segments_, 32));
        QVector<QPointF> top(segs), bot(segs);
        for (int i = 0; i < segs; ++i) {
            float angle = 2.0f * float(M_PI) * float(i) / float(segs);
            float x = r * qCos(angle), z = r * qSin(angle);
            top[i] = project(x, h, z);
            bot[i] = project(x, -h, z);
        }
        for (int i = 0; i < segs; ++i) {
            p.drawLine(top[i], top[(i+1) % segs]);
            p.drawLine(bot[i], bot[(i+1) % segs]);
        }
        for (int i = 0; i < segs; i += qMax(1, segs/8))
            p.drawLine(top[i], bot[i]);
        break;
    }
    case Primitive3dKind::Sphere: {
        float r = paramA_ * norm;
        int segs = qMax(8, qMin(segments_, 32));
        // Draw circles in XY, XZ, YZ planes
        auto drawCircle = [&](int axis) {
            QVector<QPointF> pts(segs);
            for (int i = 0; i < segs; ++i) {
                float angle = 2.0f * float(M_PI) * float(i) / float(segs);
                float a = r * qCos(angle), b = r * qSin(angle);
                if (axis == 0) pts[i] = project(a, b, 0);
                else if (axis == 1) pts[i] = project(a, 0, b);
                else pts[i] = project(0, a, b);
            }
            for (int i = 0; i < segs; ++i)
                p.drawLine(pts[i], pts[(i+1) % segs]);
        };
        drawCircle(0); drawCircle(1); drawCircle(2);
        break;
    }
    case Primitive3dKind::Cone: {
        float h = paramA_ * norm * 0.5f, rb = paramB_ * norm, rt = paramC_ * norm;
        int segs = qMax(8, qMin(segments_, 32));
        QVector<QPointF> top(segs), bot(segs);
        for (int i = 0; i < segs; ++i) {
            float angle = 2.0f * float(M_PI) * float(i) / float(segs);
            float cs = qCos(angle), sn = qSin(angle);
            top[i] = project(rt * cs, h, rt * sn);
            bot[i] = project(rb * cs, -h, rb * sn);
        }
        for (int i = 0; i < segs; ++i) {
            p.drawLine(bot[i], bot[(i+1) % segs]);
            if (rt > 0.01f) p.drawLine(top[i], top[(i+1) % segs]);
        }
        for (int i = 0; i < segs; i += qMax(1, segs/8))
            p.drawLine(top[i], bot[i]);
        break;
    }
    case Primitive3dKind::Torus: {
        float R = paramA_ * norm, r = paramB_ * norm;
        int segs = qMax(8, qMin(segments_, 24));
        int tubSegs = qMax(8, segs / 2);
        // Draw rings around the torus
        for (int i = 0; i < segs; i += qMax(1, segs/6)) {
            float theta = 2.0f * float(M_PI) * float(i) / float(segs);
            QVector<QPointF> ring(tubSegs);
            for (int j = 0; j < tubSegs; ++j) {
                float phi = 2.0f * float(M_PI) * float(j) / float(tubSegs);
                float x = (R + r * qCos(phi)) * qCos(theta);
                float z = (R + r * qCos(phi)) * qSin(theta);
                float y = r * qSin(phi);
                ring[j] = project(x, y, z);
            }
            for (int j = 0; j < tubSegs; ++j)
                p.drawLine(ring[j], ring[(j+1) % tubSegs]);
        }
        // Draw path circles
        for (int j = 0; j < tubSegs; j += qMax(1, tubSegs/4)) {
            float phi = 2.0f * float(M_PI) * float(j) / float(tubSegs);
            QVector<QPointF> pathCircle(segs);
            for (int i = 0; i < segs; ++i) {
                float theta = 2.0f * float(M_PI) * float(i) / float(segs);
                float x = (R + r * qCos(phi)) * qCos(theta);
                float z = (R + r * qCos(phi)) * qSin(theta);
                float y = r * qSin(phi);
                pathCircle[i] = project(x, y, z);
            }
            for (int i = 0; i < segs; ++i)
                p.drawLine(pathCircle[i], pathCircle[(i+1) % segs]);
        }
        break;
    }
    case Primitive3dKind::Plane: {
        float hw = paramA_ * norm * 0.5f, hd = paramB_ * norm * 0.5f;
        QPointF v[4] = {
            project(-hw, 0, -hd), project(hw, 0, -hd),
            project(hw, 0, hd),   project(-hw, 0, hd),
        };
        p.drawLine(v[0], v[1]); p.drawLine(v[1], v[2]);
        p.drawLine(v[2], v[3]); p.drawLine(v[3], v[0]);
        p.drawLine(v[0], v[2]); // diagonal
        break;
    }
    }

    // Border
    p.setPen(QPen(QColor(64, 180, 255, 60), 1));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(rect().adjusted(0, 0, -1, -1), 4, 4);
}

void PrimitiveParamsDialog::buildUi(Primitive3dKind kind)
{
    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(16, 12, 16, 12);
    mainLayout->setSpacing(10);

    // Title
    QString title;
    switch (kind) {
    case Primitive3dKind::Box:      title = QStringLiteral("Add Box"); break;
    case Primitive3dKind::Cylinder: title = QStringLiteral("Add Cylinder"); break;
    case Primitive3dKind::Sphere:   title = QStringLiteral("Add Sphere"); break;
    case Primitive3dKind::Cone:     title = QStringLiteral("Add Cone"); break;
    case Primitive3dKind::Torus:    title = QStringLiteral("Add Torus"); break;
    case Primitive3dKind::Plane:    title = QStringLiteral("Add Plane"); break;
    }
    auto *titleLabel = new QLabel(title, this);
    titleLabel->setObjectName(QStringLiteral("titleLabel"));
    mainLayout->addWidget(titleLabel);

    // Form
    auto *form = new QFormLayout;
    form->setSpacing(6);
    form->setContentsMargins(0, 0, 0, 0);
    form->setLabelAlignment(Qt::AlignRight);

    auto makeDoubleSpin = [this](double value, double min, double max, const QString &suffix) {
        auto *spin = new QDoubleSpinBox(this);
        spin->setRange(min, max);
        spin->setValue(value);
        spin->setSuffix(suffix);
        spin->setDecimals(1);
        spin->setSingleStep(1.0);
        return spin;
    };

    auto makeIntSpin = [this](int value, int min, int max) {
        auto *spin = new QSpinBox(this);
        spin->setRange(min, max);
        spin->setValue(value);
        return spin;
    };

    switch (kind) {
    case Primitive3dKind::Box:
        spinA_ = makeDoubleSpin(20.0, 0.1, 1000.0, QStringLiteral(" mm"));
        spinB_ = makeDoubleSpin(20.0, 0.1, 1000.0, QStringLiteral(" mm"));
        spinC_ = makeDoubleSpin(20.0, 0.1, 1000.0, QStringLiteral(" mm"));
        form->addRow(QStringLiteral("Width:"), spinA_);
        form->addRow(QStringLiteral("Depth:"), spinB_);
        form->addRow(QStringLiteral("Height:"), spinC_);
        break;

    case Primitive3dKind::Cylinder:
        spinA_ = makeDoubleSpin(20.0, 0.1, 1000.0, QStringLiteral(" mm"));
        spinB_ = makeDoubleSpin(10.0, 0.1, 500.0, QStringLiteral(" mm"));
        spinSegments_ = makeIntSpin(32, 3, 256);
        form->addRow(QStringLiteral("Height:"), spinA_);
        form->addRow(QStringLiteral("Radius:"), spinB_);
        form->addRow(QStringLiteral("Segments:"), spinSegments_);
        break;

    case Primitive3dKind::Sphere:
        spinA_ = makeDoubleSpin(10.0, 0.1, 500.0, QStringLiteral(" mm"));
        spinSegments_ = makeIntSpin(32, 4, 256);
        form->addRow(QStringLiteral("Radius:"), spinA_);
        form->addRow(QStringLiteral("Segments:"), spinSegments_);
        break;

    case Primitive3dKind::Cone:
        spinA_ = makeDoubleSpin(20.0, 0.1, 1000.0, QStringLiteral(" mm"));
        spinB_ = makeDoubleSpin(10.0, 0.1, 500.0, QStringLiteral(" mm"));
        spinC_ = makeDoubleSpin(0.0, 0.0, 500.0, QStringLiteral(" mm"));
        spinSegments_ = makeIntSpin(32, 3, 256);
        form->addRow(QStringLiteral("Height:"), spinA_);
        form->addRow(QStringLiteral("Bottom Radius:"), spinB_);
        form->addRow(QStringLiteral("Top Radius:"), spinC_);
        form->addRow(QStringLiteral("Segments:"), spinSegments_);
        break;

    case Primitive3dKind::Torus:
        spinA_ = makeDoubleSpin(15.0, 0.1, 500.0, QStringLiteral(" mm"));
        spinB_ = makeDoubleSpin(5.0, 0.1, 200.0, QStringLiteral(" mm"));
        spinSegments_ = makeIntSpin(32, 4, 256);
        form->addRow(QStringLiteral("Major Radius:"), spinA_);
        form->addRow(QStringLiteral("Minor Radius:"), spinB_);
        form->addRow(QStringLiteral("Segments:"), spinSegments_);
        break;

    case Primitive3dKind::Plane:
        spinA_ = makeDoubleSpin(40.0, 0.1, 2000.0, QStringLiteral(" mm"));
        spinB_ = makeDoubleSpin(40.0, 0.1, 2000.0, QStringLiteral(" mm"));
        form->addRow(QStringLiteral("Width:"), spinA_);
        form->addRow(QStringLiteral("Depth:"), spinB_);
        break;
    }

    mainLayout->addLayout(form);

    // Preview widget
    preview_ = new PrimitivePreviewWidget(kind, this);
    mainLayout->addWidget(preview_, 0, Qt::AlignCenter);

    // Connect spinboxes to update preview
    auto updatePreview = [this]() {
        if (preview_)
            preview_->setParams(paramA(), paramB(), paramC(), segments());
    };
    if (spinA_) connect(spinA_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, updatePreview);
    if (spinB_) connect(spinB_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, updatePreview);
    if (spinC_) connect(spinC_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, updatePreview);
    if (spinSegments_) connect(spinSegments_, qOverload<int>(&QSpinBox::valueChanged), this, updatePreview);
    // Initial preview
    QTimer::singleShot(0, this, updatePreview);

    // Buttons
    auto *buttonRow = new QHBoxLayout;
    buttonRow->setSpacing(8);
    auto *cancelBtn = new QPushButton(QStringLiteral("Cancel"), this);
    cancelBtn->setObjectName(QStringLiteral("cancelBtn"));
    auto *createBtn = new QPushButton(QStringLiteral("Create"), this);
    buttonRow->addStretch();
    buttonRow->addWidget(cancelBtn);
    buttonRow->addWidget(createBtn);
    mainLayout->addLayout(buttonRow);

    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
    connect(createBtn, &QPushButton::clicked, this, &QDialog::accept);
    createBtn->setDefault(true);
    createBtn->setFocus();

    setFixedWidth(280);
}

float PrimitiveParamsDialog::paramA() const { return spinA_ ? float(spinA_->value()) : 20.0f; }
float PrimitiveParamsDialog::paramB() const { return spinB_ ? float(spinB_->value()) : 20.0f; }
float PrimitiveParamsDialog::paramC() const { return spinC_ ? float(spinC_->value()) : 20.0f; }
int   PrimitiveParamsDialog::segments() const { return spinSegments_ ? spinSegments_->value() : 32; }

} // namespace laserapp


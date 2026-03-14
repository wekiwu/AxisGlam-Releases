// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "design_3d_timeline_helpers.h"

#include "scene_3d_document.h"
#include "mesh_ops.h"

#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMatrix4x4>
#include <QSpinBox>


namespace laserapp {
namespace {

QJsonObject vecToJson(const QVector3D &v) {
    QJsonObject o;
    o[QStringLiteral("x")] = v.x();
    o[QStringLiteral("y")] = v.y();
    o[QStringLiteral("z")] = v.z();
    return o;
}

QVector3D jsonToVec(const QJsonObject &o, const QVector3D &fallback) {
    if (o.isEmpty()) return fallback;
    return QVector3D(
        float(o[QStringLiteral("x")].toDouble(fallback.x())),
        float(o[QStringLiteral("y")].toDouble(fallback.y())),
        float(o[QStringLiteral("z")].toDouble(fallback.z())));
}

QString toJsonString(const QJsonObject &o) {
    return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));
}

QJsonObject fromJsonString(const QString &s) {
    const auto doc = QJsonDocument::fromJson(s.toUtf8());
    if (!doc.isObject()) return {};
    return doc.object();
}

void applyTransform(SceneObject3d &obj) {
    QMatrix4x4 mat;
    mat.translate(obj.position);
    mat.rotate(obj.rotation.x(), 1, 0, 0);
    mat.rotate(obj.rotation.y(), 0, 1, 0);
    mat.rotate(obj.rotation.z(), 0, 0, 1);
    mat.scale(obj.scaleFactors);

    obj.transformedMesh.vertices.clear();
    obj.transformedMesh.vertices.reserve(obj.originalMesh.vertices.size());
    for (const auto &v : obj.originalMesh.vertices) {
        obj.transformedMesh.vertices.append(mat.map(v));
    }
    obj.transformedMesh.indices = obj.originalMesh.indices;
}

bool regeneratePrimitive(SceneObject3d &obj) {
    if (obj.primitiveType == QStringLiteral("box")) {
        obj.originalMesh = mesh_ops::createBox(QVector3D(obj.paramA, obj.paramB, obj.paramC));
    } else if (obj.primitiveType == QStringLiteral("cylinder")) {
        obj.originalMesh = mesh_ops::createCylinder(obj.paramA, obj.paramB, obj.segments);
    } else if (obj.primitiveType == QStringLiteral("sphere")) {
        obj.originalMesh = mesh_ops::createSphere(obj.paramA, obj.segments);
    } else if (obj.primitiveType == QStringLiteral("cone")) {
        obj.originalMesh = mesh_ops::createCone(obj.paramA, obj.paramB, obj.paramC, obj.segments);
    } else if (obj.primitiveType == QStringLiteral("torus")) {
        obj.originalMesh = mesh_ops::createTorus(obj.paramA, obj.paramB, obj.segments, qMax(3, obj.segments / 2));
    } else {
        return false;
    }
    applyTransform(obj);
    return true;
}

}

namespace design_3d_timeline_helpers {

QString createFeatureDetailJson(const SceneObject3d &obj) {
    QJsonObject o;
    o[QStringLiteral("primitiveType")] = obj.primitiveType;
    o[QStringLiteral("paramA")] = obj.paramA;
    o[QStringLiteral("paramB")] = obj.paramB;
    o[QStringLiteral("paramC")] = obj.paramC;
    o[QStringLiteral("segments")] = obj.segments;
    o[QStringLiteral("position")] = vecToJson(obj.position);
    o[QStringLiteral("rotation")] = vecToJson(obj.rotation);
    o[QStringLiteral("scaleFactors")] = vecToJson(obj.scaleFactors);
    return toJsonString(o);
}

QString transformFeatureDetailJson(const SceneObject3d &obj) {
    QJsonObject o;
    o[QStringLiteral("position")] = vecToJson(obj.position);
    o[QStringLiteral("rotation")] = vecToJson(obj.rotation);
    o[QStringLiteral("scaleFactors")] = vecToJson(obj.scaleFactors);
    return toJsonString(o);
}

bool applyFeatureToObject(const SceneFeature3d &feature, SceneObject3d &obj) {
    if (feature.detailJson.trimmed().isEmpty()) return false;
    const QJsonObject d = fromJsonString(feature.detailJson);
    if (d.isEmpty()) return false;

    if (feature.kind == QStringLiteral("create")) {
        obj.primitiveType = d[QStringLiteral("primitiveType")].toString(obj.primitiveType);
        obj.paramA = d[QStringLiteral("paramA")].toDouble(obj.paramA);
        obj.paramB = d[QStringLiteral("paramB")].toDouble(obj.paramB);
        obj.paramC = d[QStringLiteral("paramC")].toDouble(obj.paramC);
        obj.segments = d[QStringLiteral("segments")].toInt(obj.segments);

        obj.position = jsonToVec(d[QStringLiteral("position")].toObject(), obj.position);
        obj.rotation = jsonToVec(d[QStringLiteral("rotation")].toObject(), obj.rotation);
        obj.scaleFactors = jsonToVec(d[QStringLiteral("scaleFactors")].toObject(), obj.scaleFactors);
        regeneratePrimitive(obj);
        return true;
    }

    if (feature.kind == QStringLiteral("transform")) {
        obj.position = jsonToVec(d[QStringLiteral("position")].toObject(), obj.position);
        obj.rotation = jsonToVec(d[QStringLiteral("rotation")].toObject(), obj.rotation);
        obj.scaleFactors = jsonToVec(d[QStringLiteral("scaleFactors")].toObject(), obj.scaleFactors);
        applyTransform(obj);
        return true;
    }

    return false;
}

bool editFeatureParameters(QWidget *parent, SceneFeature3d &feature, SceneObject3d &obj) {
    if (feature.kind != QStringLiteral("create") && feature.kind != QStringLiteral("transform")) {
        return false;
    }

    QDialog dlg(parent);
    dlg.setWindowTitle(feature.kind == QStringLiteral("create")
        ? QStringLiteral("Edit Create Feature")
        : QStringLiteral("Edit Transform Feature"));

    auto *form = new QFormLayout(&dlg);
    auto makeSpin = [](double minV, double maxV, double value, int decimals = 3) {
        auto *s = new QDoubleSpinBox();
        s->setRange(minV, maxV);
        s->setDecimals(decimals);
        s->setValue(value);
        return s;
    };

    QDoubleSpinBox *paramA = nullptr;
    QDoubleSpinBox *paramB = nullptr;
    QDoubleSpinBox *paramC = nullptr;
    QSpinBox *segments = nullptr;

    if (feature.kind == QStringLiteral("create")) {
        paramA = makeSpin(0.01, 100000.0, obj.paramA);
        paramB = makeSpin(0.01, 100000.0, obj.paramB);
        paramC = makeSpin(0.0, 100000.0, obj.paramC);
        segments = new QSpinBox();
        segments->setRange(3, 512);
        segments->setValue(obj.segments);

        form->addRow(QStringLiteral("Param A"), paramA);
        form->addRow(QStringLiteral("Param B"), paramB);
        form->addRow(QStringLiteral("Param C"), paramC);
        form->addRow(QStringLiteral("Segments"), segments);
    }

    auto *posX = makeSpin(-100000.0, 100000.0, obj.position.x());
    auto *posY = makeSpin(-100000.0, 100000.0, obj.position.y());
    auto *posZ = makeSpin(-100000.0, 100000.0, obj.position.z());
    auto *rotX = makeSpin(-3600.0, 3600.0, obj.rotation.x(), 2);
    auto *rotY = makeSpin(-3600.0, 3600.0, obj.rotation.y(), 2);
    auto *rotZ = makeSpin(-3600.0, 3600.0, obj.rotation.z(), 2);
    auto *sclX = makeSpin(0.001, 1000.0, obj.scaleFactors.x(), 4);
    auto *sclY = makeSpin(0.001, 1000.0, obj.scaleFactors.y(), 4);
    auto *sclZ = makeSpin(0.001, 1000.0, obj.scaleFactors.z(), 4);

    form->addRow(QStringLiteral("Pos X"), posX);
    form->addRow(QStringLiteral("Pos Y"), posY);
    form->addRow(QStringLiteral("Pos Z"), posZ);
    form->addRow(QStringLiteral("Rot X"), rotX);
    form->addRow(QStringLiteral("Rot Y"), rotY);
    form->addRow(QStringLiteral("Rot Z"), rotZ);
    form->addRow(QStringLiteral("Scale X"), sclX);
    form->addRow(QStringLiteral("Scale Y"), sclY);
    form->addRow(QStringLiteral("Scale Z"), sclZ);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    form->addRow(buttons);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

    if (dlg.exec() != QDialog::Accepted) return false;

    if (feature.kind == QStringLiteral("create")) {
        obj.paramA = paramA->value();
        obj.paramB = paramB->value();
        obj.paramC = paramC->value();
        obj.segments = segments->value();
    }

    obj.position = QVector3D(posX->value(), posY->value(), posZ->value());
    obj.rotation = QVector3D(rotX->value(), rotY->value(), rotZ->value());
    obj.scaleFactors = QVector3D(sclX->value(), sclY->value(), sclZ->value());

    if (feature.kind == QStringLiteral("create")) {
        feature.detailJson = createFeatureDetailJson(obj);
        regeneratePrimitive(obj);
    } else {
        feature.detailJson = transformFeatureDetailJson(obj);
        applyTransform(obj);
    }

    return true;
}

} // namespace design_3d_timeline_helpers
} // namespace laserapp


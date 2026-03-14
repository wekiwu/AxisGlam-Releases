// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "easyset_parse.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>

bool easySetParseMaterialJson(const QByteArray &plainJson, QString *materialNameOut, double *thicknessOut, QJsonArray *parasOut, QString *errorOut) {
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(plainJson, &pe);
    if (pe.error != QJsonParseError::NoError || !doc.isObject()) {
        if (errorOut) *errorOut = QStringLiteral("Decrypted data was not valid JSON");
        return false;
    }
    const QJsonObject root = doc.object();
    const QJsonObject materialInfo = root.value(QStringLiteral("materialInfo")).toObject();
    if (materialNameOut) *materialNameOut = materialInfo.value(QStringLiteral("name")).toString();
    if (thicknessOut) *thicknessOut = materialInfo.value(QStringLiteral("thickness")).toDouble(0.0);
    if (parasOut) *parasOut = root.value(QStringLiteral("paras")).toArray();
    return true;
}

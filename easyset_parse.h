// Small parser helper to extract top-level material info and paras array
#ifndef EASYSET_PARSE_H
#define EASYSET_PARSE_H

#include <QByteArray>
#include <QJsonArray>
#include <QString>

bool easySetParseMaterialJson(const QByteArray &plainJson, QString *materialNameOut, double *thicknessOut, QJsonArray *parasOut, QString *errorOut);

#endif // EASYSET_PARSE_H

// Small utility to extract a double parameter from a string like "x 12.3"
#ifndef EXTRACT_DOUBLE_PARAM_H
#define EXTRACT_DOUBLE_PARAM_H

#include <QString>
#include <QChar>

bool extractDoubleParam(const QString &s, QChar key, double &out);

#endif // EXTRACT_DOUBLE_PARAM_H

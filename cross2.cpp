#include "cross2.h"

double cross2(const QPointF &a, const QPointF &b) {
    return a.x() * b.y() - a.y() * b.x();
}

// Helper to load an image from a href which may be a data: URL or a local path
#ifndef LOAD_IMAGE_FROM_HREF_H
#define LOAD_IMAGE_FROM_HREF_H

#include <QImage>
#include <QString>

QImage loadImageFromHref(const QString &hrefRaw);

#endif // LOAD_IMAGE_FROM_HREF_H

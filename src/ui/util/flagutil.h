#ifndef FLAGUTIL_H
#define FLAGUTIL_H

#include <QImage>
#include <QString>

// The countries' flags by their FORT_COUNTRY_CODE(), drawn from the outlines of any size
namespace FlagUtil {

// The icon's path for IconCache, empty without the country's flag
QString iconPath(quint16 code);
// The country's code by the icon's path, 0 for not a flag's one
quint16 iconPathCode(const QString &iconPath);

// The biggest flag's size inside the given one
QSize flagSize(const QSize &size);
QSize flagSizeByHeight(int height);

// The flag stretched to the size in pixels, a null image without the flag or on its bad data
QImage flagImage(quint16 code, const QSize &size);

}

#endif // FLAGUTIL_H

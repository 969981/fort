#include "flagiconengine.h"

#include <QApplication>
#include <QPainter>
#include <QPixmapCache>
#include <QStyle>
#include <QStyleOption>

#include "flagutil.h"

namespace {

QPixmap drawFlagPixmap(quint16 code, const QSize &size, QIcon::Mode mode)
{
    const QPixmap pixmap = QPixmap::fromImage(FlagUtil::flagImage(code, size));
    if (pixmap.isNull() || mode == QIcon::Normal)
        return pixmap;

    // As QIcon does for an image file
    QStyleOption opt(0);
    opt.palette = QGuiApplication::palette();

    return QApplication::style()->generatedIconPixmap(mode, pixmap, &opt);
}

QPixmap flagPixmap(quint16 code, const QSize &size, QIcon::Mode mode)
{
    const quint64 paletteKey = (mode == QIcon::Normal) ? 0 : QGuiApplication::palette().cacheKey();

    const QString key = QString("fort_flag_%1_%2_%3_%4_%5")
                                .arg(code)
                                .arg(size.width())
                                .arg(size.height())
                                .arg(int(mode))
                                .arg(paletteKey);

    QPixmap pixmap;
    if (!QPixmapCache::find(key, &pixmap)) {
        pixmap = drawFlagPixmap(code, size, mode);
        QPixmapCache::insert(key, pixmap);
    }
    return pixmap;
}

}

QSize FlagIconEngine::actualSize(const QSize &size, QIcon::Mode /*mode*/, QIcon::State /*state*/)
{
    return FlagUtil::flagSize(size);
}

QPixmap FlagIconEngine::pixmap(const QSize &size, QIcon::Mode mode, QIcon::State /*state*/)
{
    return flagPixmap(m_code, FlagUtil::flagSize(size), mode);
}

void FlagIconEngine::paint(
        QPainter *painter, const QRect &rect, QIcon::Mode mode, QIcon::State /*state*/)
{
    const qreal dpr = painter->device()->devicePixelRatio();

    // QIcon aligns the rectangle by actualSize()
    painter->drawPixmap(rect, flagPixmap(m_code, rect.size() * dpr, mode));
}

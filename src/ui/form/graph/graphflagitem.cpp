#include "graphflagitem.h"

#include <QFontMetricsF>
#include <QIcon>
#include <QPainter>
#include <QPen>
#include <QTextDocument>
#include <QTextOption>
#include <QtMath>

#include <util/flagiconengine.h>
#include <util/flagutil.h>

namespace {

inline constexpr int flagExtentMin = 16; // of the flag by the text's height
inline constexpr int flagExtentMax = 32;

}

// Painted by the screen's current scale, unlike a ready pixmap
class GraphFlagImage : public QGraphicsItem
{
public:
    explicit GraphFlagImage(QGraphicsItem *parent) : QGraphicsItem(parent) { }

    void setIcon(const QIcon &icon, const QSize &size);

    QRectF boundingRect() const override { return QRectF(QPointF(), m_size); }

    void paint(QPainter *painter, const QStyleOptionGraphicsItem *option,
            QWidget *widget = nullptr) override;

private:
    QSize m_size;
    QIcon m_icon;
};

void GraphFlagImage::setIcon(const QIcon &icon, const QSize &size)
{
    prepareGeometryChange();

    m_icon = icon;
    m_size = size;

    update();
}

void GraphFlagImage::paint(
        QPainter *painter, const QStyleOptionGraphicsItem * /*option*/, QWidget * /*widget*/)
{
    const bool smooth = painter->testRenderHint(QPainter::SmoothPixmapTransform);

    painter->setRenderHint(QPainter::SmoothPixmapTransform);
    m_icon.paint(painter, QRect(QPoint(), m_size));
    painter->setRenderHint(QPainter::SmoothPixmapTransform, smooth);
}

GraphFlagItem::GraphFlagItem(QGraphicsItem *parent) :
    QGraphicsRectItem(parent),
    m_image(new GraphFlagImage(this)),
    m_text(new QGraphicsTextItem(this))
{
    setPen(Qt::NoPen);

    m_text->document()->setDocumentMargin(0);
    m_text->document()->setDefaultTextOption(QTextOption(Qt::AlignHCenter));
}

void GraphFlagItem::setFlag(const GraphFlag &v)
{
    m_flag = v;

    updateImage();
    updateText();
    updateLayout();
}

void GraphFlagItem::setTextFont(const QFont &font)
{
    m_text->setFont(font);

    updateImage();
    updateLayout();
}

void GraphFlagItem::setTextColor(const QColor &color)
{
    m_text->setDefaultTextColor(color);
}

void GraphFlagItem::updateImage()
{
    if (m_flag.country == 0) {
        m_image->setIcon({}, {});
        return;
    }

    // Not by IconCache: a custom flag's image isn't sharp at any size
    m_image->setIcon(QIcon(new FlagIconEngine(m_flag.country)), flagSize());
}

QSize GraphFlagItem::flagSize() const
{
    if (m_flag.height > 0) {
        return FlagUtil::flagSizeByHeight(m_flag.height);
    }

    const int textHeight = qRound(QFontMetricsF(m_text->font()).height());
    const int extent = qBound(flagExtentMin, textHeight, flagExtentMax);

    return FlagUtil::flagSize({ extent, extent });
}

void GraphFlagItem::updateText()
{
    m_text->setPlainText(m_flag.text);
    m_text->setVisible(!m_flag.text.isEmpty());
}

void GraphFlagItem::updateLayout()
{
    const QSizeF imageSize = m_image->boundingRect().size();

    // The empty text has a line's height
    if (m_flag.text.isEmpty()) {
        m_image->setPos(0, 0);
        setRect(QRectF(QPointF(), imageSize));
        return;
    }

    m_text->setTextWidth(-1); // else the lines are wrapped by the previous text's width

    const qreal width = qMax(imageSize.width(), m_text->document()->idealWidth());

    m_image->setPos(qRound((width - imageSize.width()) / 2), 0);

    m_text->setTextWidth(width); // the text is centered in it
    m_text->setPos(0, qCeil(imageSize.height()));

    setRect(0, 0, width, m_text->y() + m_text->boundingRect().height());
}

#ifndef GRAPHFLAGITEM_H
#define GRAPHFLAGITEM_H

#include <QFont>
#include <QGraphicsRectItem>

class QGraphicsTextItem;

class GraphFlagImage;

struct GraphFlag
{
    quint16 country = 0; // 0: no flag

    int height = 0; // px, 0: by the text's height

    QString text; // under the flag

    bool operator==(const GraphFlag &) const = default;
};

// The country's flag with the centered text under it
class GraphFlagItem : public QGraphicsRectItem
{
public:
    explicit GraphFlagItem(QGraphicsItem *parent = nullptr);

    const GraphFlag &flag() const { return m_flag; }
    void setFlag(const GraphFlag &v);

    void setTextFont(const QFont &font);
    void setTextColor(const QColor &color);

private:
    void updateImage();
    QSize flagSize() const;

    void updateText();

    // Sets the item's rectangle by the flag and the text
    void updateLayout();

private:
    GraphFlagImage *m_image = nullptr;
    QGraphicsTextItem *m_text = nullptr;

    GraphFlag m_flag;
};

#endif // GRAPHFLAGITEM_H

#ifndef FLAGICONENGINE_H
#define FLAGICONENGINE_H

#include <QIconEngine>

// A country's flag, sharp at any size
class FlagIconEngine : public QIconEngine
{
public:
    explicit FlagIconEngine(quint16 code) : m_code(code) { }

    QString key() const override { return "FlagIconEngine"; }

    QIconEngine *clone() const override { return new FlagIconEngine(*this); }

    QSize actualSize(const QSize &size, QIcon::Mode mode, QIcon::State state) override;

    // The size is in the device's pixels
    QPixmap pixmap(const QSize &size, QIcon::Mode mode, QIcon::State state) override;

    void paint(QPainter *painter, const QRect &rect, QIcon::Mode mode, QIcon::State state) override;

private:
    const quint16 m_code;
};

#endif // FLAGICONENGINE_H

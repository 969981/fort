#include "flagutil.h"

#include <QHash>
#include <QPainter>
#include <QPainterPath>

#include <util/net/countryrange.h>

#include "fileutil.h"

namespace {

inline constexpr char flagsFilePath[] = ":/flags/flags.bin";

inline constexpr char iconPathPrefix[] = ":/flags/";
inline constexpr char iconPathSuffix[] = ".png";

// The outlines' field and its pixel's steps: as in the converter (docs/agents/flags.md)
inline constexpr QSizeF fieldSize(256, 192);
inline constexpr int gridSteps = 4;

inline constexpr QColor borderColor(0, 0, 0, 56); // shows a white flag's edge

// Stops at the first bad value: the next ones are zeros
class FlagReader
{
public:
    explicit FlagReader(QByteArrayView data) : m_data(data) { }

    bool isOk() const { return m_ok; }

    QByteArrayView readBytes(qsizetype size);
    quint32 readUint();
    QColor readColor();

    // By the difference with the previous point
    QPointF readPoint();
    void resetPoint() { m_point = {}; }

private:
    int readInt();

private:
    bool m_ok = true;

    QPoint m_point;

    QByteArrayView m_data;
};

QByteArrayView FlagReader::readBytes(qsizetype size)
{
    if (size > m_data.size()) {
        m_ok = false;
        m_data = {};
        return {};
    }

    const QByteArrayView bytes = m_data.first(size);
    m_data = m_data.sliced(size);

    return bytes;
}

quint32 FlagReader::readUint()
{
    constexpr int shiftMax = 21; // the values are less than 2^28

    quint32 value = 0;

    for (int shift = 0; shift <= shiftMax; shift += 7) {
        const QByteArrayView bytes = readBytes(1);
        if (bytes.isEmpty())
            return 0;

        const quint8 byte = quint8(bytes[0]);
        value |= quint32(byte & 0x7F) << shift;

        if ((byte & 0x80) == 0)
            return value;
    }

    m_ok = false;
    return 0;
}

int FlagReader::readInt()
{
    const quint32 v = readUint();

    return int(v >> 1) ^ -int(v & 1);
}

QColor FlagReader::readColor()
{
    const QByteArrayView rgba = readBytes(4);
    if (rgba.isEmpty())
        return {};

    return QColor(quint8(rgba[0]), quint8(rgba[1]), quint8(rgba[2]), quint8(rgba[3]));
}

QPointF FlagReader::readPoint()
{
    m_point.rx() += readInt();
    m_point.ry() += readInt();

    return QPointF(m_point) / gridSteps;
}

class FlagStore
{
public:
    FlagStore();

    bool contains(quint16 code) const { return m_flags.contains(code); }
    QByteArrayView flag(quint16 code) const { return m_flags.value(code); }

private:
    bool loadFlags();

private:
    QByteArray m_data;

    QHash<quint16, QByteArrayView> m_flags;
};

FlagStore::FlagStore() : m_data(FileUtil::readFileData(flagsFilePath))
{
    if (!loadFlags()) {
        m_flags.clear();
    }
}

bool FlagStore::loadFlags()
{
    FlagReader reader(m_data);

    for (quint32 count = reader.readUint(); count > 0 && reader.isOk(); --count) {
        const quint16 code = CountryRange::parseCode(reader.readBytes(2));

        m_flags.insert(code, reader.readBytes(reader.readUint()));
    }

    return reader.isOk();
}

const FlagStore &flagStore()
{
    static const FlagStore g_flagStore;

    return g_flagStore;
}

// Lines or cubic curves
void readSegments(FlagReader &reader, QPainterPath &path)
{
    const quint32 header = reader.readUint();
    const bool isCubic = (header & 1) != 0;

    for (quint32 count = header >> 1; count > 0 && reader.isOk(); --count) {
        if (isCubic) {
            const QPointF control1 = reader.readPoint();
            const QPointF control2 = reader.readPoint();
            path.cubicTo(control1, control2, reader.readPoint());
        } else {
            path.lineTo(reader.readPoint());
        }
    }
}

void readOutline(FlagReader &reader, QPainterPath &path)
{
    path.moveTo(reader.readPoint());

    for (quint32 count = reader.readUint(); count > 0 && reader.isOk(); --count) {
        readSegments(reader, path);
    }

    path.closeSubpath();
}

void drawShape(FlagReader &reader, QPainter &painter)
{
    const QColor color = reader.readColor();

    const quint32 header = reader.readUint();
    const bool isWinding = (header & 1) != 0;

    QPainterPath path;
    path.setFillRule(isWinding ? Qt::WindingFill : Qt::OddEvenFill);

    reader.resetPoint();

    for (quint32 count = header >> 1; count > 0 && reader.isOk(); --count) {
        readOutline(reader, path);
    }

    painter.fillPath(path, color);
}

bool drawFlag(QByteArrayView flag, QPainter &painter)
{
    FlagReader reader(flag);

    for (quint32 count = reader.readUint(); count > 0 && reader.isOk(); --count) {
        drawShape(reader, painter);
    }

    return reader.isOk();
}

}

namespace FlagUtil {

QString iconPath(quint16 code)
{
    if (!flagStore().contains(code))
        return {};

    return iconPathPrefix + CountryRange::codeText(code).toLower() + iconPathSuffix;
}

quint16 iconPathCode(const QString &iconPath)
{
    if (!iconPath.startsWith(iconPathPrefix) || !iconPath.endsWith(iconPathSuffix))
        return 0;

    const QString code =
            iconPath.sliced(std::size(iconPathPrefix) - 1).chopped(std::size(iconPathSuffix) - 1);

    return CountryRange::parseCode(code.toLatin1());
}

QSize flagSize(const QSize &size)
{
    return fieldSize.scaled(size, Qt::KeepAspectRatio).toSize();
}

QSize flagSizeByHeight(int height)
{
    return flagSize({ height * 2, height });
}

QImage flagImage(quint16 code, const QSize &size)
{
    const QByteArrayView flag = flagStore().flag(code);
    if (flag.isEmpty() || size.isEmpty())
        return {};

    QImage image(size, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);

    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.scale(size.width() / fieldSize.width(), size.height() / fieldSize.height());

    if (!drawFlag(flag, painter))
        return {};

    painter.resetTransform();
    painter.setRenderHint(QPainter::Antialiasing, false);
    painter.setPen(borderColor);
    painter.drawRect(image.rect().adjusted(0, 0, -1, -1));
    painter.end();

    return image;
}

}

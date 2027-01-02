#pragma once

#include <QSet>

#include <googletest.h>

#include <common/fortcountry.h>
#include <util/flagutil.h>
#include <util/net/countryrange.h>

class FlagUtilTest : public Test
{
    // Test interface
protected:
    void SetUp();
    void TearDown();

    static QVector<quint16> flagCodes();
};

void FlagUtilTest::SetUp()
{
    Q_INIT_RESOURCE(fort_flags);
}

void FlagUtilTest::TearDown() { }

QVector<quint16> FlagUtilTest::flagCodes()
{
    QVector<quint16> codes;

    for (char c1 = 'A'; c1 <= 'Z'; ++c1) {
        for (char c2 = 'A'; c2 <= 'Z'; ++c2) {
            const quint16 code = FORT_COUNTRY_CODE(c1, c2);

            if (!FlagUtil::iconPath(code).isEmpty()) {
                codes.append(code);
            }
        }
    }

    return codes;
}

TEST_F(FlagUtilTest, iconPath)
{
    const quint16 code = FORT_COUNTRY_CODE('D', 'E');

    ASSERT_EQ(FlagUtil::iconPath(code), ":/flags/de.png");
    ASSERT_EQ(FlagUtil::iconPath(FORT_COUNTRY_UNKNOWN), ":/flags/zz.png");

    ASSERT_TRUE(FlagUtil::iconPath(0).isEmpty());
    ASSERT_TRUE(FlagUtil::iconPath(FORT_COUNTRY_CODE('X', 'Y')).isEmpty());
}

TEST_F(FlagUtilTest, iconPathCode)
{
    ASSERT_EQ(FlagUtil::iconPathCode(":/flags/de.png"), FORT_COUNTRY_CODE('D', 'E'));

    for (const char *path : { "", ":/flags/", ":/flags/.png", ":/flags/deu.png", ":/icons/de.png",
                 "./flags/de.png", ":/flags/flags.bin" }) {
        ASSERT_EQ(FlagUtil::iconPathCode(path), 0) << path;
    }
}

TEST_F(FlagUtilTest, flagSize)
{
    ASSERT_EQ(FlagUtil::flagSize({ 16, 16 }), QSize(16, 12));
    ASSERT_EQ(FlagUtil::flagSize({ 20, 20 }), QSize(20, 15));
    ASSERT_EQ(FlagUtil::flagSize({ 32, 12 }), QSize(16, 12));
    ASSERT_TRUE(FlagUtil::flagSize({ 0, 0 }).isEmpty());

    for (int height = 1; height <= 200; ++height) {
        const QSize size = FlagUtil::flagSizeByHeight(height);

        ASSERT_EQ(size.height(), height);
        ASSERT_EQ(FlagUtil::flagSize(size), size);
    }
}

TEST_F(FlagUtilTest, allFlagsDrawn)
{
    const auto codes = flagCodes();
    ASSERT_EQ(codes.size(), 251);

    for (const QSize &size : { QSize(16, 12), QSize(32, 24), QSize(256, 192) }) {
        QSet<QByteArray> images;

        for (const quint16 code : codes) {
            const QImage image = FlagUtil::flagImage(code, size);
            ASSERT_EQ(image.size(), size) << CountryRange::codeText(code).toStdString();

            images.insert(QByteArray(
                    reinterpret_cast<const char *>(image.constBits()), image.sizeInBytes()));
        }

        // Some territories have their country's flag
        ASSERT_GE(images.size(), 240);
    }
}

TEST_F(FlagUtilTest, flagColors)
{
    // Three vertical stripes
    const QImage image = FlagUtil::flagImage(FORT_COUNTRY_CODE('F', 'R'), { 90, 68 });

    const QColor left = image.pixelColor(15, 34);
    const QColor middle = image.pixelColor(45, 34);
    const QColor right = image.pixelColor(75, 34);

    ASSERT_GT(left.blue(), left.red() + 50);
    ASSERT_EQ(middle, QColor(Qt::white));
    ASSERT_GT(right.red(), right.blue() + 50);

    // The darkened edge
    ASSERT_LT(image.pixelColor(45, 0).red(), 255);
    ASSERT_EQ(image.pixelColor(45, 1), QColor(Qt::white));
}

TEST_F(FlagUtilTest, noFlag)
{
    ASSERT_TRUE(FlagUtil::flagImage(0, { 16, 12 }).isNull());
    ASSERT_TRUE(FlagUtil::flagImage(FORT_COUNTRY_CODE('X', 'Y'), { 16, 12 }).isNull());
    ASSERT_TRUE(FlagUtil::flagImage(FORT_COUNTRY_UNKNOWN, { 0, 0 }).isNull());
}

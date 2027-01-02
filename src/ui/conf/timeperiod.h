#ifndef TIMEPERIOD_H
#define TIMEPERIOD_H

#include <QDateTime>
#include <QList>
#include <QObject>

#include <functional>

inline constexpr quint8 TimePeriodAllWeekDays = 0x7F;

class TimePeriodInterval
{
public:
    bool operator==(const TimePeriodInterval &o) const = default;

    bool hasWeekDay(int dayOfWeek) const;

    // The interval is active from the "from" time of its week days till the "to" time,
    // possibly of the next day; the equal times mean the whole 24 hours
    bool isActive(int dayOfWeek, QTime time) const;

    QString weekDaysText() const;
    QString label() const;

    // In the format of TimePeriod::parseIntervals()
    QString code() const;

private:
    bool isActiveFromPrevDay(int dayOfWeek, QTime time) const;

    // The texts of the ranges of consecutive week days
    QStringList weekDaysRanges(
            const std::function<QString(int firstDay, int lastDay)> &rangeText) const;

    int lastWeekDayOfRange(int day) const;

public:
    quint8 weekDays = TimePeriodAllWeekDays; // Monday = 1 << 0, ..., Sunday = 1 << 6

    // In format "hh:mm"
    QString timeFrom;
    QString timeTo;
};

using TimePeriodIntervals = QList<TimePeriodInterval>;

class TimePeriod
{
public:
    bool isOptionsEqual(const TimePeriod &o) const;
    bool isNameEqual(const TimePeriod &o) const;

    // The disabled Time Period is always active, as if it isn't set
    bool isActive(const QDateTime &dateTime) const;

    QString intervalsText() const;
    QString intervalsCode() const;

    static bool isActive(const TimePeriodIntervals &intervals, const QDateTime &dateTime);

    static QString intervalsText(const TimePeriodIntervals &intervals);

    // The intervals by the list of week days, "d" or "d-d" (Monday = 1), each list ending
    // with its time "/hh:mm-hh:mm", e.g. "1-5/09:00-18:00,6,7/10:00-12:00";
    // the last list without time is of the whole days
    static bool parseIntervals(const QString &text, TimePeriodIntervals &intervals);

    // The text of parseIntervals(); an interval without week days is never active and is skipped
    static QString intervalsCode(const TimePeriodIntervals &intervals);

public:
    bool enabled = true;

    quint8 periodId = 0;

    QString name;
    QString notes;

    TimePeriodIntervals intervals;

    QDateTime modTime;
};

#endif // TIMEPERIOD_H

#ifndef TIMEBUDGET_H
#define TIMEBUDGET_H

#include <QElapsedTimer>

// The time of the work that anyone may ask for: the spent one is restored later. The last work may
// exceed it: the next one waits longer.
// The times are in msecs, "now" is of a monotonic clock
class TimeBudget
{
public:
    // Each spent msec is restored in the restoreMsecs
    explicit TimeBudget(qint64 maxMsecs, int restoreMsecs) :
        m_restoreMsecs(restoreMsecs), m_maxRestoreMsecs(maxMsecs * restoreMsecs)
    {
    }

    bool isAvailable(qint64 now) const { return m_restoredTime - now < m_maxRestoreMsecs; }

    void spend(qint64 msecs, qint64 now)
    {
        m_restoredTime = qMax(m_restoredTime, now) + msecs * m_restoreMsecs;
    }

    // Do the work and spend its time; returns false, without the work, when nothing is left
    template<class Work>
    bool run(const Work &work)
    {
        QElapsedTimer timer;
        timer.start();

        const qint64 startTime = timer.msecsSinceReference();

        if (!isAvailable(startTime))
            return false;

        work();

        const qint64 msecs = timer.elapsed() + 1; // rounded up: a short one isn't free

        spend(msecs, startTime + msecs);

        return true;
    }

private:
    const int m_restoreMsecs;
    const qint64 m_maxRestoreMsecs;

    qint64 m_restoredTime = 0; // when it's whole again
};

#endif // TIMEBUDGET_H

#pragma once

#include <QThread>

#include <googletest.h>

#include <util/timebudget.h>

TEST(TimeBudgetTest, restored)
{
    TimeBudget budget(/*maxMsecs=*/1000, /*restoreMsecs=*/10);

    const qint64 now = 1000 * 1000;

    ASSERT_TRUE(budget.isAvailable(0));
    ASSERT_TRUE(budget.isAvailable(now));

    budget.spend(999, now);
    ASSERT_TRUE(budget.isAvailable(now));

    budget.spend(1, now);
    ASSERT_FALSE(budget.isAvailable(now));
    ASSERT_TRUE(budget.isAvailable(now + 1));

    // Not more than the whole one is restored
    const qint64 later = now + 60 * 1000;

    budget.spend(1000, later);
    ASSERT_FALSE(budget.isAvailable(later));
    ASSERT_TRUE(budget.isAvailable(later + 1));
}

// A long work is paid back before the next one
TEST(TimeBudgetTest, exceeded)
{
    TimeBudget budget(/*maxMsecs=*/1000, /*restoreMsecs=*/10);

    const qint64 now = 1000 * 1000;

    budget.spend(3000, now);
    ASSERT_FALSE(budget.isAvailable(now));
    ASSERT_FALSE(budget.isAvailable(now + 20 * 1000));
    ASSERT_TRUE(budget.isAvailable(now + 20 * 1000 + 1));
}

TEST(TimeBudgetTest, run)
{
    TimeBudget budget(/*maxMsecs=*/1, /*restoreMsecs=*/1000);

    int count = 0;

    // The last work may exceed the budget
    ASSERT_TRUE(budget.run([&] {
        ++count;
        QThread::msleep(5);
    }));
    ASSERT_EQ(count, 1);

    // The work isn't done
    ASSERT_FALSE(budget.run([&] { ++count; }));
    ASSERT_EQ(count, 1);
}

// Each of the short works takes a msec
TEST(TimeBudgetTest, runShort)
{
    TimeBudget budget(/*maxMsecs=*/10, /*restoreMsecs=*/1000);

    int count = 0;

    for (int i = 0; i < 100; ++i) {
        budget.run([&] { ++count; });
    }

    ASSERT_GE(count, 1);
    ASSERT_LE(count, 12);
}

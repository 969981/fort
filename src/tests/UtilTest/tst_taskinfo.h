#pragma once

#include <googletest.h>

#include <task/taskinfo.h>
#include <task/taskinfocountrydownloader.h>
#include <task/taskinfoupdatechecker.h>
#include <task/taskinfozonedownloader.h>
#include <task/taskmanager.h>
#include <task/taskworker.h>
#include <util/dateutil.h>

namespace {

constexpr int testRetrySeconds = 10;

class TestTaskWorker : public TaskWorker
{
public:
    using TaskWorker::TaskWorker;

    void run() override { }
    void finish(bool success = false) override { emit finished(success); }
};

// Doesn't call the base's setupTaskWorker(), as TaskInfoAppPurger
class TestTaskInfo : public TaskInfo
{
public:
    explicit TestTaskInfo(TaskManager &taskManager) : TaskInfo(AppPurger, taskManager)
    {
        setMaxRetries(2);
        setRetrySeconds(testRetrySeconds);
    }

    void processResult(bool /*success*/) override { }

    void runAndFinish(bool success)
    {
        run();
        taskWorker()->finish(success);
    }

    void runAndAbort()
    {
        run();
        abortTask();
    }

    bool isRetryPlanned()
    {
        return secondsToRun(DateUtil::now(), /*isFirstRun=*/false) <= testRetrySeconds;
    }

protected:
    void setupTaskWorker() override
    {
        auto worker = new TestTaskWorker(this);
        connect(worker, &TaskWorker::finished, this, &TestTaskInfo::handleFinished);
        setTaskWorker(worker);
    }
};

}

class TaskInfoTest : public Test
{
protected:
    TaskManager m_taskManager;
    TestTaskInfo m_task { m_taskManager };
};

TEST_F(TaskInfoTest, defaults)
{
    ASSERT_TRUE(m_taskManager.taskInfoUpdateChecker()->enabled());
    ASSERT_EQ(m_taskManager.taskInfoUpdateChecker()->maxRetries(), 0);

    ASSERT_FALSE(m_taskManager.taskInfoZoneDownloader()->enabled());
    ASSERT_EQ(m_taskManager.taskInfoZoneDownloader()->maxRetries(), 3);
    ASSERT_EQ(m_taskManager.taskInfoZoneDownloader()->retrySeconds(), 600);

    ASSERT_TRUE(m_taskManager.taskInfoCountryDownloader()->enabled());
    ASSERT_EQ(m_taskManager.taskInfoCountryDownloader()->maxRetries(), 3);
    ASSERT_EQ(m_taskManager.taskInfoCountryDownloader()->intervalMinutes(), 7 * 24 * 60);
}

TEST_F(TaskInfoTest, edit)
{
    TaskEditInfo task = m_task.editInfo();
    ASSERT_EQ(task.maxRetries(), m_task.maxRetries());
    ASSERT_EQ(task.retrySeconds(), m_task.retrySeconds());

    task.setEnabled(true);
    task.setDelayStartup(true);
    task.setIntervalMinutes(15);

    m_task.edit(task);
    ASSERT_EQ(m_task.editInfo().value(), task.value());
    ASSERT_TRUE(m_task.enabled());
    ASSERT_FALSE(m_task.runOnStartup());
    ASSERT_TRUE(m_task.delayStartup());
    ASSERT_EQ(m_task.intervalMinutes(), 15);
}

TEST_F(TaskInfoTest, failedRunIsRetried)
{
    m_task.runAndFinish(false);
    ASSERT_TRUE(m_task.isRetryPlanned());

    m_task.runAndFinish(false);
    ASSERT_TRUE(m_task.isRetryPlanned());

    m_task.runAndFinish(false);
    ASSERT_FALSE(m_task.isRetryPlanned());
}

TEST_F(TaskInfoTest, plannedRetryKeepsItsDelay)
{
    m_task.runAndFinish(false);

    m_task.setRetrySeconds(10 * testRetrySeconds);
    ASSERT_TRUE(m_task.isRetryPlanned());

    m_task.runAndFinish(false);
    ASSERT_FALSE(m_task.isRetryPlanned());
    ASSERT_TRUE(m_task.hasFailedRun());
}

TEST_F(TaskInfoTest, retryDoesNotDelayIntervalRun)
{
    const QDateTime now = DateUtil::now();

    m_task.setRetrySeconds(600);
    m_task.runAndFinish(false);

    m_task.setLastRun(now.addSecs(-m_task.intervalMinutes() * 60 + 300));
    ASSERT_EQ(m_task.secondsToRun(now, /*isFirstRun=*/false), 300);

    // Never run
    m_task.setLastRun({});
    ASSERT_EQ(m_task.secondsToRun(now, /*isFirstRun=*/false), 0);

    // The retry is earlier
    m_task.setLastRun(now);
    ASSERT_GE(m_task.secondsToRun(now, /*isFirstRun=*/false), 600);
    ASSERT_LT(m_task.secondsToRun(now, /*isFirstRun=*/false), 660);
}

TEST_F(TaskInfoTest, delayedStartupDelaysIntervalRun)
{
    const QDateTime now = DateUtil::now();

    m_task.setRunOnStartup(true);
    m_task.setDelayStartup(true);
    m_task.setLastRun(now.addDays(-30));

    ASSERT_EQ(m_task.secondsToRun(now, /*isFirstRun=*/true), testRetrySeconds);
    ASSERT_EQ(m_task.secondsToRun(now, /*isFirstRun=*/false), testRetrySeconds);
}

TEST_F(TaskInfoTest, abortedRunIsNotRetried)
{
    m_task.runAndAbort();
    ASSERT_FALSE(m_task.running());
    ASSERT_FALSE(m_task.isRetryPlanned());

    // The next failure is retried
    m_task.runAndFinish(false);
    ASSERT_TRUE(m_task.isRetryPlanned());

    // An aborted retry too
    m_task.runAndAbort();
    ASSERT_FALSE(m_task.isRetryPlanned());
}

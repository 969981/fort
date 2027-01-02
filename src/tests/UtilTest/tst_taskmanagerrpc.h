#pragma once

#include <QSignalSpy>

#include <fortmanager.h>
#include <task/taskinfocountrydownloader.h>
#include <task/taskinfozonedownloader.h>

#include "testrpcclient.h"

class TaskManagerRpcTest : public RpcClientTest
{
    // Test interface
protected:
    void SetUp() override;

    void sendRunning(const QList<TaskInfo::TaskType> &taskTypes);

    bool countriesRunning() const { return m_taskManager.taskInfoCountryDownloader()->running(); }
    bool zonesRunning() const { return m_taskManager.taskInfoZoneDownloader()->running(); }

protected:
    QSignalSpy m_started { &m_taskManager, &TaskManager::taskStarted };
    QSignalSpy m_finished { &m_taskManager, &TaskManager::taskFinished };
};

void TaskManagerRpcTest::SetUp()
{
    FortManager::setupResources();

    RpcClientTest::SetUp();

    m_confManager.setUp();
}

// The service sends it to the connected client and on each task's start and finish
void TaskManagerRpcTest::sendRunning(const QList<TaskInfo::TaskType> &taskTypes)
{
    quint32 runningMask = 0;
    for (const auto taskType : taskTypes) {
        runningMask |= 1u << taskType;
    }

    send(Control::Rpc_TaskManager_updateState, /*requestId=*/0, { runningMask });
}

TEST_F(TaskManagerRpcTest, disconnected)
{
    sendRunning({ TaskInfo::CountryDownloader });
    ASSERT_TRUE(m_started.wait());
    ASSERT_TRUE(countriesRunning());

    stopServer();

    ASSERT_TRUE(m_finished.wait());
    ASSERT_FALSE(countriesRunning());

    // Only of the running task
    ASSERT_EQ(m_finished.size(), 1);
    ASSERT_EQ(m_finished.at(0).at(0).toInt(), TaskInfo::CountryDownloader);
}

TEST_F(TaskManagerRpcTest, connected)
{
    // Already running on the service
    sendRunning({ TaskInfo::CountryDownloader });
    ASSERT_TRUE(m_started.wait());
    ASSERT_TRUE(countriesRunning());
    ASSERT_FALSE(zonesRunning());

    // Reconnected at once to the restarted service: without the disconnected() signal
    sendRunning({ TaskInfo::ZoneDownloader });
    ASSERT_TRUE(m_finished.wait());
    ASSERT_FALSE(countriesRunning());
    ASSERT_TRUE(zonesRunning());

    ASSERT_EQ(m_started.size(), 2);
    ASSERT_EQ(m_finished.size(), 1);

    sendRunning({});
    ASSERT_TRUE(m_finished.wait());
    ASSERT_FALSE(zonesRunning());
}

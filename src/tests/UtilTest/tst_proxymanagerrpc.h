#pragma once

#include <QSignalSpy>

#include "testrpcclient.h"

class ProxyManagerRpcTest : public RpcClientTest
{
protected:
    void sendStatus(const QString &errorMessage);

    void reconnect();

    QString errorMessage() const { return m_proxyManager.status().errorMessage; }

protected:
    QSignalSpy m_statusChanged { &m_proxyManager, &ProxyManager::statusChanged };
    QSignalSpy m_errorOccurred { &m_proxyManager, &ProxyManager::relayErrorOccurred };
};

void ProxyManagerRpcTest::sendStatus(const QString &errorMessage)
{
    send(Control::Rpc_ProxyManager_updateState, /*requestId=*/0,
            { /*unresolvedMask=*/0u, /*relayPorts=*/qulonglong(0), errorMessage, QVariantList() });
}

void ProxyManagerRpcTest::reconnect()
{
    stopServer();
    ASSERT_TRUE(m_statusChanged.wait());
    ASSERT_TRUE(errorMessage().isEmpty());

    restartServer();
}

TEST_F(ProxyManagerRpcTest, sameErrorAfterReconnection)
{
    sendStatus("Error");
    ASSERT_TRUE(m_statusChanged.wait());
    ASSERT_EQ(errorMessage(), "Error");
    ASSERT_EQ(m_errorOccurred.size(), 1);

    ASSERT_NO_FATAL_FAILURE(reconnect());

    sendStatus("Error");
    ASSERT_TRUE(m_statusChanged.wait());
    ASSERT_EQ(errorMessage(), "Error");
    ASSERT_EQ(m_errorOccurred.size(), 1);

    sendStatus("Other error");
    ASSERT_TRUE(m_statusChanged.wait());
    ASSERT_EQ(m_errorOccurred.size(), 2);
}

TEST_F(ProxyManagerRpcTest, sameErrorAfterStatusWithoutError)
{
    sendStatus("Error");
    ASSERT_TRUE(m_statusChanged.wait());

    ASSERT_NO_FATAL_FAILURE(reconnect());

    // Equal to the reset status
    sendStatus({});
    sendStatus("Error");
    ASSERT_TRUE(m_statusChanged.wait());
    ASSERT_EQ(m_statusChanged.size(), 3);
    ASSERT_EQ(m_errorOccurred.size(), 2);
}

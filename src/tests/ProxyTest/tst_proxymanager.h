#pragma once

#include <QSignalSpy>

#include <googletest.h>

#include <conf/confmanager.h>
#include <conf/confproxymanager.h>
#include <proxy/proxymanager.h>
#include <util/ioc/ioccontainer.h>

namespace {

class TestProxyManager : public ProxyManager
{
public:
    using ProxyManager::setStatus;
};

}

class ProxyManagerTest : public Test
{
protected:
    void SetUp() override;

protected:
    IocContainer m_ioc;

    ConfManager m_confManager { ":memory:" };
    ConfProxyManager m_confProxyManager;
    TestProxyManager m_proxyManager;

    QSignalSpy m_statusChanged { &m_proxyManager, &ProxyManager::statusChanged };
};

void ProxyManagerTest::SetUp()
{
    m_ioc.pinToThread();

    m_ioc.set<ConfManager>(m_confManager);
    m_ioc.set<ConfProxyManager>(m_confProxyManager);

    m_proxyManager.setUp();

    m_proxyManager.setStatus({ .errorMessage = "Error" });
    ASSERT_EQ(m_statusChanged.size(), 1);
}

TEST_F(ProxyManagerTest, stopRelayForgetsError)
{
    m_proxyManager.stopRelay();

    ASSERT_EQ(m_statusChanged.size(), 2);
    ASSERT_TRUE(m_proxyManager.status().errorMessage.isEmpty());

    m_proxyManager.tearDown();
}

// The clients of the stopped service would forget its error and show it again after its restart
TEST_F(ProxyManagerTest, tearDownKeepsStatus)
{
    m_proxyManager.tearDown();

    ASSERT_EQ(m_statusChanged.size(), 1);
    ASSERT_EQ(m_proxyManager.status().errorMessage, "Error");
}

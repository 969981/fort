#pragma once

#include <QDataStream>
#include <QSignalSpy>
#include <QTemporaryDir>

#include <googletest.h>
#include <inifilesettings.h>

#include <conf/app.h>
#include <conf/confappmanager.h>
#include <conf/confmanager.h>
#include <conf/confproxymanager.h>
#include <conf/confpublishermanager.h>
#include <conf/confzonemanager.h>
#include <conf/firewallconf.h>
#include <conf/inioptions.h>
#include <conf/proxy.h>
#include <conf/publisher.h>
#include <conf/zone.h>
#include <driver/drivercommon.h>
#include <form/overview/overviewmodel.h>
#include <fortglobal.h>
#include <rpc/dnsmanagerrpc.h>
#include <rpc/drivermanagerrpc.h>
#include <rpc/proxymanagerrpc.h>
#include <rpc/quotamanagerrpc.h>
#include <rpc/taskmanagerrpc.h>
#include <sqlite/dbquery.h>
#include <stat/statmanager.h>
#include <task/taskinfocountrydownloader.h>
#include <util/dateutil.h>
#include <util/ioc/ioccontainer.h>
#include <util/triggertimer.h>

class OverviewDriverManager : public DriverManagerRpc
{
public:
    // A failed deletion of a Program writes the whole conf
    bool writeApp(QByteArray & /*buf*/, bool /*remove*/) override { return true; }
};

// By the client's managers, which take the service's states
class OverviewModelTest : public Test
{
    // Test interface
protected:
    void SetUp() override;

    void setDriverOpened()
    {
        m_driverManager.updateState(/*errorCode=*/0, /*isDeviceOpened=*/true);
    }

    // The failed writes to the absent driver set its error
    bool waitReset(bool driverOpened = true);

    // The types of the items
    QVector<ProblemItem::Type> types() const;

    qint64 addAlertedApp(const QString &path, quint16 trustedPublisherId = 0);
    int addZone(const QString &name, bool enabled = true);
    void setZoneRun(int zoneId, const QDateTime &lastRun, const QDateTime &lastSuccess);

    // As saved by the service
    void setCountriesRun(CountryDbError::ErrorCode errorCode, const QDateTime &lastSuccess);

    // As written to the DB by the service
    void setTraffic(const char *table, qint32 trafTime, qint64 inBytes);
    void setTrafficDay(qint64 inBytes);
    void setTrafficMonth(qint64 inBytes);

protected:
    QTemporaryDir m_tempDir;
    IniFileSettings m_settings { m_tempDir.filePath("test.ini") };

    IocContainer m_ioc;

    ConfManager m_confManager { ":memory:" };
    ConfAppManager m_confAppManager;
    ConfProxyManager m_confProxyManager;
    ConfPublisherManager m_confPublisherManager;
    ConfZoneManager m_confZoneManager;
    DnsManagerRpc m_dnsManager;
    OverviewDriverManager m_driverManager;
    ProxyManagerRpc m_proxyManager;
    QuotaManagerRpc m_quotaManager;
    StatManager m_statManager { ":memory:" };
    TaskManagerRpc m_taskManager;

    OverviewModel m_model;
    QSignalSpy m_resetSpy { &m_model, &OverviewModel::modelReset };
};

void OverviewModelTest::SetUp()
{
    m_ioc.pinToThread();

    m_ioc.set<FortSettings>(m_settings);
    m_ioc.set<ConfManager>(m_confManager);
    m_ioc.set<ConfAppManager>(m_confAppManager);
    m_ioc.set<ConfProxyManager>(m_confProxyManager);
    m_ioc.set<ConfPublisherManager>(m_confPublisherManager);
    m_ioc.set<ConfZoneManager>(m_confZoneManager);
    m_ioc.set<DnsManager>(m_dnsManager);
    m_ioc.set<DriverManager>(m_driverManager);
    m_ioc.set<ProxyManager>(m_proxyManager);
    m_ioc.set<QuotaManager>(m_quotaManager);
    m_ioc.set<StatManager>(m_statManager);
    m_ioc.set<TaskManager>(m_taskManager);

    m_confManager.setUp();
    m_confManager.conf().setFilterEnabled(true);

    m_statManager.setUp();

    setDriverOpened();

    m_model.initialize();

    ASSERT_EQ(m_model.rowCount(), 0);
}

bool OverviewModelTest::waitReset(bool driverOpened)
{
    if (driverOpened) {
        setDriverOpened();
    }

    return m_resetSpy.wait();
}

QVector<ProblemItem::Type> OverviewModelTest::types() const
{
    QVector<ProblemItem::Type> list;
    for (const ProblemItem &item : m_model.items()) {
        list.append(item.type);
    }
    return list;
}

qint64 OverviewModelTest::addAlertedApp(const QString &path, quint16 trustedPublisherId)
{
    App app;
    app.alerted = true;
    app.trustPublisher = (trustedPublisherId != 0);
    app.setAction(App::ActionAsk);
    app.publisherId = trustedPublisherId;
    app.appOriginPath = app.appPath = path;

    return m_confAppManager.addOrUpdateApp(app) ? app.appId : 0;
}

int OverviewModelTest::addZone(const QString &name, bool enabled)
{
    Zone zone;
    zone.enabled = enabled;
    zone.zoneName = name;
    zone.sourceCode = "text";

    return m_confZoneManager.addOrUpdateZone(zone) ? zone.zoneId : 0;
}

void OverviewModelTest::setZoneRun(
        int zoneId, const QDateTime &lastRun, const QDateTime &lastSuccess)
{
    Zone zone;
    ASSERT_TRUE(m_confZoneManager.loadZoneById(zone, zoneId));

    zone.lastRun = lastRun;
    zone.lastSuccess = lastSuccess;
    ASSERT_TRUE(m_confZoneManager.updateZoneResult(zone));
}

void OverviewModelTest::setCountriesRun(
        CountryDbError::ErrorCode errorCode, const QDateTime &lastSuccess)
{
    QByteArray data;
    QDataStream stream(&data, QDataStream::WriteOnly);
    stream << quint16(1) << qint8(errorCode) << qint8(0) << int(0) << int(0);

    TaskInfo *taskInfo = m_taskManager.taskInfoCountryDownloader();
    taskInfo->setData(data);
    taskInfo->setLastSuccess(lastSuccess);

    ASSERT_TRUE(m_taskManager.saveSettings());

    m_taskManager.updateState(/*runningMask=*/1u << TaskInfo::CountryDownloader);
    m_taskManager.updateState(/*runningMask=*/0);
}

void OverviewModelTest::setTraffic(const char *table, qint32 trafTime, qint64 inBytes)
{
    const QString sql = QString("INSERT OR REPLACE INTO %1(traf_time, in_bytes, out_bytes)"
                                "  VALUES(?1, ?2, 0);")
                                .arg(table);

    ASSERT_TRUE(DbQuery(m_statManager.sqliteDb())
                    .sql(sql.toLatin1().constData())
                    .vars({ trafTime, inBytes })
                    .executeOk());
}

void OverviewModelTest::setTrafficDay(qint64 inBytes)
{
    setTraffic("traffic_day", DateUtil::getUnixDay(DateUtil::getUnixTime()), inBytes);
}

void OverviewModelTest::setTrafficMonth(qint64 inBytes)
{
    setTraffic("traffic_month",
            DateUtil::getUnixMonth(DateUtil::getUnixTime(), Fort::ini().monthStart()), inBytes);
}

TEST_F(OverviewModelTest, driver)
{
    m_driverManager.updateState(/*errorCode=*/0, /*isDeviceOpened=*/false);
    ASSERT_TRUE(waitReset(/*driverOpened=*/false));
    ASSERT_EQ(types(), QVector { ProblemItem::TypeDriver });
    ASSERT_EQ(m_model.itemAt(0).severity, ProblemItem::SeverityError);

    const QString notInstalledText = m_model.itemAt(0).text;

    m_driverManager.updateState(DriverCommon::driverVersionErrorCode(), /*isDeviceOpened=*/false);
    ASSERT_TRUE(waitReset(/*driverOpened=*/false));
    ASSERT_EQ(types(), QVector { ProblemItem::TypeDriver });
    ASSERT_NE(m_model.itemAt(0).text, notInstalledText);
    ASSERT_TRUE(m_model.itemAt(0).text.contains(m_driverManager.errorMessage()));

    ASSERT_TRUE(waitReset());
    ASSERT_EQ(m_model.rowCount(), 0);
}

TEST_F(OverviewModelTest, filter)
{
    m_confManager.conf().setFilterEnabled(false);
    emit m_confManager.confChanged(/*onlyFlags=*/true, FirewallConf::OptEdited);
    ASSERT_TRUE(waitReset());
    ASSERT_EQ(types(), QVector { ProblemItem::TypeFilter });
    ASSERT_EQ(m_model.itemAt(0).severity, ProblemItem::SeverityError);

    m_confManager.conf().setFilterEnabled(true);
    emit m_confManager.confChanged(/*onlyFlags=*/true, FirewallConf::OptEdited);
    ASSERT_TRUE(waitReset());
    ASSERT_EQ(m_model.rowCount(), 0);
}

TEST_F(OverviewModelTest, dns)
{
    for (int i = 0; i < DnsForwarderStatus::StatusCount; ++i) {
        const auto status = DnsForwarderStatus::Status(i);
        const bool isError = (status != DnsForwarderStatus::StatusOff
                && status != DnsForwarderStatus::StatusStarted
                && status != DnsForwarderStatus::StatusChecking);

        m_dnsManager.updateState({ .status = status });
        m_model.reset();

        ASSERT_EQ(m_model.rowCount(), isError ? 1 : 0) << i;

        if (isError) {
            ASSERT_EQ(m_model.itemAt(0).type, ProblemItem::TypeDns) << i;
            ASSERT_FALSE(m_model.itemAt(0).text.isEmpty()) << i;
        }
    }

    m_dnsManager.updateState({ .status = DnsForwarderStatus::StatusStarted });
    ASSERT_TRUE(waitReset());
    ASSERT_EQ(m_model.rowCount(), 0);
}

TEST_F(OverviewModelTest, proxy)
{
    m_proxyManager.updateState({ .errorMessage = "Error 1\nError 2" });
    ASSERT_TRUE(waitReset());
    ASSERT_EQ(types(), QVector { ProblemItem::TypeProxy });
    ASSERT_TRUE(m_model.itemAt(0).text.contains("Error 1; Error 2"));

    m_proxyManager.updateState({});
    ASSERT_TRUE(waitReset());
    ASSERT_EQ(m_model.rowCount(), 0);
}

TEST_F(OverviewModelTest, unresolvedProxies)
{
    const auto addProxy = [&](const QString &name) {
        Proxy proxy;
        proxy.name = name;
        proxy.host = "proxy.invalid";
        proxy.port = 1080;

        return m_confProxyManager.addOrUpdateProxy(proxy) ? proxy.proxyId : quint8(0);
    };

    const quint8 resolvedId = addProxy("Resolved");
    const quint8 unresolvedId = addProxy("Unresolved");
    ASSERT_NE(resolvedId, 0);
    ASSERT_NE(unresolvedId, 0);

    // The hosts are looked up while the Proxies are disabled too
    m_proxyManager.updateState({ .unresolvedMask = ProxyServer::idBit(unresolvedId) });
    m_model.reset();
    ASSERT_EQ(m_model.rowCount(), 0);

    for (const bool enabled : { true, false, true }) {
        m_confManager.conf().setProxyEnabled(enabled);
        emit m_confManager.confChanged(/*onlyFlags=*/true, FirewallConf::OptEdited);
        ASSERT_TRUE(waitReset());
        ASSERT_EQ(m_model.rowCount(), enabled ? 1 : 0);
    }

    ASSERT_EQ(types(), QVector { ProblemItem::TypeProxy });
    ASSERT_TRUE(m_model.itemAt(0).text.contains("\"Unresolved\""));

    ASSERT_TRUE(m_confProxyManager.updateProxyName(unresolvedId, "Renamed"));
    ASSERT_TRUE(waitReset());
    ASSERT_TRUE(m_model.itemAt(0).text.contains("\"Renamed\""));

    m_proxyManager.updateState({});
    ASSERT_TRUE(waitReset());
    ASSERT_EQ(m_model.rowCount(), 0);
}

TEST_F(OverviewModelTest, zones)
{
    const QDateTime now = DateUtil::now();
    const QDateTime old = now.addDays(-1);

    const int notRunId = addZone("NotRun");
    const int disabledId = addZone("Disabled", /*enabled=*/false);
    const int updatedId = addZone("Updated");
    const int failedId = addZone("Failed");
    const int neverId = addZone("Never");
    ASSERT_NE(notRunId, 0);

    setZoneRun(disabledId, now, old);
    setZoneRun(updatedId, now, now);
    setZoneRun(failedId, now, old);
    setZoneRun(neverId, now, {});

    ASSERT_TRUE(waitReset());
    ASSERT_EQ(types(), QVector({ ProblemItem::TypeZone, ProblemItem::TypeZone }));
    ASSERT_EQ(m_model.itemAt(0).zoneId, failedId);
    ASSERT_TRUE(m_model.itemAt(0).text.contains("Failed"));
    ASSERT_TRUE(m_model.itemAt(0).text.contains(DateUtil::localeDateTime(old)));
    ASSERT_EQ(m_model.itemAt(1).zoneId, neverId);

    setZoneRun(failedId, now, now);
    ASSERT_TRUE(waitReset());
    ASSERT_EQ(types(), QVector { ProblemItem::TypeZone });

    ASSERT_TRUE(m_confZoneManager.updateZoneEnabled(neverId, false));
    ASSERT_TRUE(waitReset());
    ASSERT_EQ(m_model.rowCount(), 0);
}

TEST_F(OverviewModelTest, countries)
{
    const QDateTime old = DateUtil::now().addDays(-1);

    setCountriesRun(CountryDbError::ErrorDownload, /*lastSuccess=*/ {});
    ASSERT_TRUE(waitReset());
    ASSERT_EQ(types(), QVector { ProblemItem::TypeCountries });

    const QString neverText = m_model.itemAt(0).text;

    setCountriesRun(CountryDbError::ErrorDownload, old);
    ASSERT_TRUE(waitReset());
    ASSERT_EQ(types(), QVector { ProblemItem::TypeCountries });
    ASSERT_NE(m_model.itemAt(0).text, neverText);
    ASSERT_TRUE(m_model.itemAt(0).text.contains(DateUtil::localeDateTime(old)));

    TaskInfo *taskInfo = m_taskManager.taskInfoCountryDownloader();

    for (const bool enabled : { false, true }) {
        taskInfo->setEnabled(enabled);
        emit m_confManager.confChanged(/*onlyFlags=*/true, FirewallConf::TaskEdited);
        ASSERT_TRUE(waitReset());
        ASSERT_EQ(m_model.rowCount(), enabled ? 1 : 0);
    }

    setCountriesRun(CountryDbError::ErrorOk, DateUtil::now());
    ASSERT_TRUE(waitReset());
    ASSERT_EQ(m_model.rowCount(), 0);
}

TEST_F(OverviewModelTest, quotas)
{
    constexpr qint64 mb = 1024 * 1024;

    const auto setQuotas = [&](int dayMb, int monthMb) {
        Fort::ini().setQuotaDayMb(dayMb);
        Fort::ini().setQuotaMonthMb(monthMb);
        emit m_confManager.confChanged(/*onlyFlags=*/true, FirewallConf::IniEdited);
    };

    // Without the quotas
    setTrafficDay(5 * mb);
    setTrafficMonth(5 * mb);
    m_model.reset();
    ASSERT_EQ(m_model.rowCount(), 0);

    setQuotas(/*dayMb=*/5, /*monthMb=*/4);
    ASSERT_TRUE(waitReset());
    ASSERT_EQ(types(), QVector { ProblemItem::TypeQuota });
    ASSERT_EQ(m_model.itemAt(0).text, QuotaManager::alertTypeText(QuotaManager::AlertMonth));

    setTrafficDay(5 * mb + 1);
    emit m_quotaManager.alert(QuotaManager::AlertDay);
    ASSERT_TRUE(waitReset());
    ASSERT_EQ(types(), QVector({ ProblemItem::TypeQuota, ProblemItem::TypeQuota }));
    ASSERT_EQ(m_model.itemAt(0).text, QuotaManager::alertTypeText(QuotaManager::AlertDay));

    setQuotas(/*dayMb=*/0, /*monthMb=*/0);
    ASSERT_TRUE(waitReset());
    ASSERT_EQ(m_model.rowCount(), 0);

    setQuotas(/*dayMb=*/1, /*monthMb=*/0);
    ASSERT_TRUE(waitReset());
    ASSERT_EQ(m_model.rowCount(), 1);

    setTrafficDay(0);
    emit m_statManager.trafficCleared();
    ASSERT_TRUE(waitReset());
    ASSERT_EQ(m_model.rowCount(), 0);
}

// The service writes the traffic to the DB after its signals
TEST_F(OverviewModelTest, quotaByLaterWrittenTraffic)
{
    for (TriggerTimer *timer : m_model.findChildren<TriggerTimer *>()) {
        timer->setInterval(300);
    }

    Fort::ini().setQuotaDayMb(1);

    emit m_quotaManager.alert(QuotaManager::AlertDay);
    ASSERT_FALSE(m_resetSpy.wait(200));

    setTrafficDay(2 * 1024 * 1024);
    ASSERT_TRUE(waitReset());
    ASSERT_EQ(types(), QVector { ProblemItem::TypeQuota });

    // A new day's traffic
    setTrafficDay(0);
    emit m_statManager.trafficAdded(/*unixTime=*/0, /*inBytes=*/1, /*outBytes=*/1);
    ASSERT_TRUE(waitReset());
    ASSERT_EQ(m_model.rowCount(), 0);
}

TEST_F(OverviewModelTest, alerts)
{
    Publisher publisher = Publisher::knownPublishers().constFirst();
    ASSERT_TRUE(m_confPublisherManager.addPublisher(publisher));

    const qint64 appId = addAlertedApp("c:\\test\\app1.exe");
    ASSERT_NE(appId, 0);
    ASSERT_NE(addAlertedApp("c:\\test\\app2.exe"), 0);
    // Alerted in the Programs list only
    ASSERT_NE(addAlertedApp("c:\\test\\app3.exe", publisher.publisherId), 0);

    ASSERT_TRUE(waitReset());
    ASSERT_EQ(types(), QVector { ProblemItem::TypeAlerts });
    ASSERT_TRUE(m_model.itemAt(0).text.contains("2"));

    ASSERT_TRUE(m_confAppManager.deleteApps({ appId }));
    ASSERT_TRUE(waitReset());
    ASSERT_TRUE(m_model.itemAt(0).text.contains("1"));

    ASSERT_TRUE(m_confAppManager.clearAlerts());
    ASSERT_TRUE(waitReset());
    ASSERT_EQ(m_model.rowCount(), 0);
}

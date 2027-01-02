#include "overviewmodel.h"

#include <conf/confappmanager.h>
#include <conf/confmanager.h>
#include <conf/confproxymanager.h>
#include <conf/confzonemanager.h>
#include <conf/firewallconf.h>
#include <conf/inioptions.h>
#include <conf/proxy.h>
#include <conf/zone.h>
#include <dns/dnsmanager.h>
#include <driver/drivermanager.h>
#include <form/opt/pages/dnspage.h>
#include <fortglobal.h>
#include <proxy/proxymanager.h>
#include <stat/quotamanager.h>
#include <stat/statmanager.h>
#include <task/taskinfocountrydownloader.h>
#include <task/taskmanager.h>
#include <util/dateutil.h>
#include <util/iconcache.h>

using namespace Fort;

namespace {

// Longer than the interval of the service's writes of the traffic to the DB
inline constexpr int quotaCheckMsecs = 12 * 1000;

void addDriverItem(QVector<ProblemItem> &items)
{
    const auto driverManager = Fort::driverManager();

    const bool isError = driverManager->isDeviceError();
    if (driverManager->isDeviceOpened() && !isError)
        return;

    items.append({
            .type = ProblemItem::TypeDriver,
            .severity = ProblemItem::SeverityError,
            .text = isError ? OverviewModel::tr("Driver: %1").arg(driverManager->errorMessage())
                            : OverviewModel::tr("The driver isn't installed"),
    });
}

void addFilterItem(QVector<ProblemItem> &items)
{
    if (conf().filterEnabled())
        return;

    items.append({
            .type = ProblemItem::TypeFilter,
            .severity = ProblemItem::SeverityError,
            .text = OverviewModel::tr("The filter is disabled"),
    });
}

void addDnsItem(QVector<ProblemItem> &items)
{
    const DnsForwarderStatus status = DnsPage::forwarderStatus();
    if (!status.isError())
        return;

    items.append({
            .type = ProblemItem::TypeDns,
            .text = DnsPage::forwarderWarningText(status),
    });
}

// The same error as of the tray's message
void addProxyRelayItem(QVector<ProblemItem> &items, const ProxyRelayStatus &status)
{
    QString errorMessage = status.errorMessage;
    if (errorMessage.isEmpty())
        return;

    // A line per listener
    errorMessage.replace('\n', "; ");

    items.append({
            .type = ProblemItem::TypeProxy,
            .text = OverviewModel::tr("Proxy relay error: %1").arg(errorMessage),
    });
}

// The hosts are looked up while the Proxies are disabled too
void addProxyHostItems(QVector<ProblemItem> &items, const ProxyRelayStatus &status)
{
    if (status.unresolvedMask == 0 || !conf().proxyEnabled())
        return;

    confProxyManager()->walkProxies([&](const Proxy &proxy) {
        if (status.isHostUnresolved(proxy.proxyId)) {
            items.append({
                    .type = ProblemItem::TypeProxy,
                    .text = OverviewModel::tr("The host of the Proxy \"%1\" is not resolved")
                            .arg(proxy.name),
            });
        }
        return true;
    });
}

void addProxyItems(QVector<ProblemItem> &items)
{
    const auto proxyManager = Fort::proxyManager(); // none on Windows 7
    if (!proxyManager)
        return;

    addProxyRelayItem(items, proxyManager->status());
    addProxyHostItems(items, proxyManager->status());
}

QString zoneText(const Zone &zone)
{
    if (zone.lastSuccess.isNull()) {
        return OverviewModel::tr("The Zone \"%1\" has never been updated").arg(zone.zoneName);
    }

    return OverviewModel::tr("The Zone \"%1\" hasn't been updated since %2")
            .arg(zone.zoneName, DateUtil::localeDateTime(zone.lastSuccess));
}

void addZoneItems(QVector<ProblemItem> &items)
{
    confZoneManager()->walkZones([&](const Zone &zone) {
        if (zone.enabled && zone.isUpdateFailed()) {
            items.append({
                    .type = ProblemItem::TypeZone,
                    .zoneId = quint8(zone.zoneId),
                    .text = zoneText(zone),
            });
        }
        return true;
    });
}

QString countriesText(const QDateTime &lastSuccess)
{
    if (lastSuccess.isNull()) {
        return OverviewModel::tr("The countries' database has never been downloaded");
    }

    return OverviewModel::tr("The countries' database hasn't been updated since %1")
            .arg(DateUtil::localeDateTime(lastSuccess));
}

void addCountriesItem(QVector<ProblemItem> &items)
{
    const TaskInfo *taskInfo = taskManager()->taskInfoCountryDownloader();
    if (!taskInfo->enabled() || taskInfo->lastErrorText().isEmpty())
        return;

    items.append({
            .type = ProblemItem::TypeCountries,
            .text = countriesText(taskInfo->lastSuccess()),
    });
}

bool isQuotaExceeded(qint64 quotaMb, const TrafBytes &bytes)
{
    return quotaMb != 0 && bytes.inBytes > quotaMb * 1024 * 1024;
}

void addQuotaItem(QVector<ProblemItem> &items, QuotaManager::AlertType alertType)
{
    items.append({
            .type = ProblemItem::TypeQuota,
            .text = QuotaManager::alertTypeText(alertType),
    });
}

// By the traffic: a client doesn't get the quotas' alerted state
void addQuotaItems(QVector<ProblemItem> &items)
{
    auto statManager = Fort::statManager();

    if (isQuotaExceeded(ini().quotaDayMb(), statManager->getTrafficDay())) {
        addQuotaItem(items, QuotaManager::AlertDay);
    }

    if (isQuotaExceeded(ini().quotaMonthMb(), statManager->getTrafficMonth())) {
        addQuotaItem(items, QuotaManager::AlertMonth);
    }
}

// The same programs as the tray alerts of
void addAlertsItem(QVector<ProblemItem> &items)
{
    const int count = confAppManager()->alertedAppIds(/*onlyAsked=*/true).size();
    if (count == 0)
        return;

    items.append({
            .type = ProblemItem::TypeAlerts,
            .text = OverviewModel::tr("Programs with alerts: %1").arg(count),
    });
}

}

OverviewModel::OverviewModel(QObject *parent) :
    TableItemModel(parent), m_quotaTimer(quotaCheckMsecs, this)
{
    connect(&m_quotaTimer, &QTimer::timeout, this, &OverviewModel::reset);
}

void OverviewModel::initialize()
{
    setupDriverManager();
    setupConfManager();
    setupDnsManager();
    setupProxyManager();
    setupZoneManager();
    setupTaskManager();
    setupQuotaManager();
    setupStatManager();
    setupAppManager();

    reset();
}

int OverviewModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_items.size();
}

int OverviewModel::columnCount(const QModelIndex & /*parent*/) const
{
    return 1;
}

QVariant OverviewModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid())
        return {};

    const ProblemItem &item = itemAt(index.row());

    switch (role) {
    // Label
    case Qt::DisplayRole:
        return item.text;

    // The long text is wrapped as a rich one only
    case Qt::ToolTipRole:
        return QString("<qt>" + item.text.toHtmlEscaped() + "</qt>");

    // Icon
    case Qt::DecorationRole:
        return IconCache::icon((item.severity == ProblemItem::SeverityError) ? ":/icons/cancel.png"
                                                                             : ":/icons/error.png");
    }

    return {};
}

void OverviewModel::reset()
{
    QVector<ProblemItem> items;

    addDriverItem(items);
    addFilterItem(items);
    addDnsItem(items);
    addProxyItems(items);
    addZoneItems(items);
    addCountriesItem(items);
    addQuotaItems(items);
    addAlertsItem(items);

    // Without changes the model isn't reset, so the current row stays
    if (items == m_items)
        return;

    beginResetModel();
    m_items = items;
    invalidateRowCache();
    endResetModel();
}

bool OverviewModel::updateTableRow(const QVariantHash & /*vars*/, int /*row*/) const
{
    return true;
}

void OverviewModel::setupDriverManager()
{
    auto driverManager = Fort::driverManager();

    connect(driverManager, &DriverManager::errorCodeChanged, this, &OverviewModel::resetLater);
    connect(driverManager, &DriverManager::isDeviceOpenedChanged, this, &OverviewModel::resetLater);
}

void OverviewModel::setupConfManager()
{
    connect(confManager(), &ConfManager::confChanged, this, &OverviewModel::resetLater);
}

void OverviewModel::setupDnsManager()
{
    // Only with the Service
    auto dnsManager = Fort::dnsManager();
    if (!dnsManager)
        return;

    connect(dnsManager, &DnsManager::statusChanged, this, &OverviewModel::resetLater);
}

void OverviewModel::setupProxyManager()
{
    auto proxyManager = Fort::proxyManager(); // none on Windows 7
    if (!proxyManager)
        return;

    connect(proxyManager, &ProxyManager::statusChanged, this, &OverviewModel::resetLater);

    // The names of the Proxies with unresolved hosts
    auto confProxyManager = Fort::confProxyManager();

    connect(confProxyManager, &ConfProxyManager::proxyRemoved, this, &OverviewModel::resetLater);
    connect(confProxyManager, &ConfProxyManager::proxyUpdated, this, &OverviewModel::resetLater);
    connect(confProxyManager, &ConfProxyManager::proxyRenamed, this, &OverviewModel::resetLater);
}

void OverviewModel::setupZoneManager()
{
    auto confZoneManager = Fort::confZoneManager();

    connect(confZoneManager, &ConfZoneManager::zoneAdded, this, &OverviewModel::resetLater);
    connect(confZoneManager, &ConfZoneManager::zoneRemoved, this, &OverviewModel::resetLater);
    connect(confZoneManager, &ConfZoneManager::zoneUpdated, this, &OverviewModel::resetLater);
}

void OverviewModel::setupTaskManager()
{
    connect(taskManager(), &TaskManager::taskFinished, this, &OverviewModel::resetLater);
}

void OverviewModel::setupQuotaManager()
{
    // The client may read the exceeding traffic only after its write to the DB
    connect(quotaManager(), &QuotaManager::alert, this, [&] {
        resetLater();
        m_quotaTimer.start();
    });
}

void OverviewModel::setupStatManager()
{
    auto statManager = Fort::statManager();

    connect(statManager, &StatManager::trafficCleared, this, &OverviewModel::resetLater);

    // Also by the first traffic of the new day or month
    connect(statManager, &StatManager::trafficAdded, &m_quotaTimer, &TriggerTimer::startTrigger);
}

void OverviewModel::setupAppManager()
{
    auto confAppManager = Fort::confAppManager();

    connect(confAppManager, &ConfAppManager::appAlerted, this, &OverviewModel::resetLater);
    connect(confAppManager, &ConfAppManager::appsChanged, this, &OverviewModel::resetLater);
    connect(confAppManager, &ConfAppManager::appUpdated, this, &OverviewModel::resetLater);
}

#include "filtersimconn.h"

#include <QCoreApplication>
#include <QUrl>

#include <algorithm>

#include <common/fortdef.h>

#include <model/connlistmodel.h>
#include <util/conf/conn.h>
#include <util/fileutil.h>
#include <util/net/netformatutil.h>
#include <util/net/netutil.h>

namespace {

QString flagsReasonText(DriverCommon::ConnFlagsReason flagsReason)
{
    // Sync with enum DriverCommon::ConnFlagsReason
    static const char *const texts[] = {
        "",
        QT_TRANSLATE_NOOP("FilterSimWindow", "Loopback isn't filtered"),
        QT_TRANSLATE_NOOP("FilterSimWindow", "Broadcast isn't filtered"),
        QT_TRANSLATE_NOOP("FilterSimWindow", "Filter Disabled"),
        QT_TRANSLATE_NOOP("FilterSimWindow", "Block All Traffic"),
        QT_TRANSLATE_NOOP("FilterSimWindow", "Block LAN Traffic"),
        QT_TRANSLATE_NOOP("FilterSimWindow", "Local Network isn't filtered"),
        QT_TRANSLATE_NOOP("FilterSimWindow", "Block Internet Traffic"),
    };

    return QCoreApplication::translate("FilterSimWindow", texts[flagsReason]);
}

}

void FilterSimConn::setConn(const Conn &v)
{
    appPath = v.appPath;
    inheritAppPath = v.inheritAppPath;
    hostName = v.remoteHost;

    conn.inbound = v.inbound;
    conn.isIPv6 = v.isIPv6;
    conn.is_loopback = v.loopback;
    // The Service's connection is known by its reason only, the System's is of its HTTP/3 servers
    conn.is_fort_service =
            (v.reason == FORT_CONN_REASON_DNS_FORWARDER && !FileUtil::isSystemApp(v.appPath));
    conn.proxied = v.proxied;
    conn.ip_proto = v.ipProto;
    conn.local_port = v.localPort;
    conn.remote_port = v.remotePort;
    conn.local_ip = v.localIp;
    conn.remote_ip = v.remoteIp;
}

bool FilterSimConn::setRemoteIp(const QString &text, bool isLoopback)
{
    bool isIPv6 = false;

    if (!NetFormatUtil::textToIp(text, conn.remote_ip, isIPv6))
        return false;

    conn.isIPv6 = isIPv6;
    conn.is_loopback = isLoopback || NetUtil::isLoopbackIp(conn.remote_ip, isIPv6);

    return true;
}

bool FilterSimConn::setLocalIp(const QString &text)
{
    const QString ipText = text.trimmed();
    if (ipText.isEmpty())
        return true;

    bool isIPv6 = false;

    return NetFormatUtil::textToIp(ipText, conn.local_ip, isIPv6) && isIPv6 == bool(conn.isIPv6);
}

bool FilterSimConn::setHostName(const QString &text)
{
    const QString name = text.trimmed();
    if (name.isEmpty()) {
        hostName.clear();
        return true;
    }

    hostName = QString::fromLatin1(QUrl::toAce(name));

    return !hostName.isEmpty();
}

RuleSetList FilterSimConn::subRuleIds() const
{
    return RuleSetList(conn.sub_rule_ids, conn.sub_rule_ids + conn.sub_rule_ids_count);
}

void FilterSimConn::setSubRuleIds(const RuleSetList &v)
{
    const auto count = qMin(v.size(), qsizetype(FORT_CONF_SUB_RULE_IDS_MAX));

    std::copy_n(v.constData(), count, conn.sub_rule_ids);
    conn.sub_rule_ids_count = UCHAR(count);
}

QString FilterSimConn::reasonText() const
{
    if (hostNameResult == HostNameBlocked) {
        return QCoreApplication::translate("FilterSimWindow", "Block Zone of the DNS Forwarder");
    }

    if (flagsReason != DriverCommon::ConnFlagsNone) {
        return flagsReasonText(flagsReason);
    }

    return ConnListModel::reasonText(FortConnReason(conn.reason));
}

#include "controlcommandconn.h"

#include <algorithm>
#include <limits>

#include <conf/confappmanager.h>
#include <fortglobal.h>
#include <model/appconnsearchmodel.h>
#include <util/conf/connlistfilter.h>
#include <util/dateutil.h>
#include <util/net/countryrange.h>
#include <util/net/dirrange.h>
#include <util/net/hostmatcher.h>
#include <util/net/hostrange.h>
#include <util/net/netformatutil.h>

#include "controlcommandutil.h"

using namespace Fort;

namespace {

inline constexpr int connsLimitDefault = 100;

// A rare match is searched in the whole log: up to 3 seconds per million connections
inline constexpr int listResultWaitMsecs = 10 * 1000;

// Which connections to list
struct ConnsQuery
{
    bool isFiltering() const { return hasHost || timeMin > 0 || !connFilter.isEmpty(); }
    bool isTimeMatched(const ConnRow &connRow) const
    {
        return connRow.connTime.toSecsSinceEpoch() >= timeMin;
    }
    bool isMatched(const ConnRow &connRow) const;

    bool hasHost = false;
    int limit = connsLimitDefault;
    qint64 after = -1; // conn_id, negative: the last connections
    qint64 timeMin = 0; // Unix time
    ConnListFilter connFilter;
    HostMatcher hostMatcher;
};

bool ConnsQuery::isMatched(const ConnRow &connRow) const
{
    if (!connFilter.isMatched(connRow) || !isTimeMatched(connRow))
        return false;

    return !hasHost || !hostMatcher.match(connRow.remoteHost).isEmpty();
}

bool parseHost(ProcessCommandResult &r, const QVariantMap &fields, ConnsQuery &query)
{
    const QVariant host = fields["host"];
    if (host.isNull())
        return true;

    const QString hostName = host.toString();

    // An empty name is skipped by the list
    HostRange hostRange;
    if (!hostRange.fromList({ hostName }) || hostRange.isEmpty()) {
        return ControlCommandUtil::setInvalidFieldResult(
                r, fields, "host", "Values: a name, or *.name for its subdomains");
    }

    query.hasHost = true;
    query.hostMatcher.addHostFilter(hostRange);

    return true;
}

bool parseSince(ProcessCommandResult &r, const QVariantMap &fields, ConnsQuery &query)
{
    const QVariant since = fields["since"];
    if (since.isNull())
        return true;

    const qint64 secs = DateUtil::parseDuration(since.toString());
    if (secs <= 0) {
        return ControlCommandUtil::setInvalidFieldResult(
                r, fields, "since", "Values: 30s, 10m, 2h, 1d");
    }

    query.timeMin = DateUtil::getUnixTime() - secs;

    return true;
}

bool parseQuery(ProcessCommandResult &r, const QVariantMap &fields, ConnsQuery &query)
{
    query.limit = fields["limit"].toInt();
    if (query.limit <= 0) {
        return ControlCommandUtil::setInvalidFieldResult(r, fields, "limit");
    }

    query.after = fields["after"].toLongLong();

    const QVariant blocked = fields["blocked"];
    if (!blocked.isNull()) {
        query.connFilter.setFilterValue(
                ConnListFilter::FilterBlocked, blocked.toBool() ? Qt::Checked : Qt::Unchecked);
    }

    return parseHost(r, fields, query) && parseSince(r, fields, query);
}

// Returns whether there may be more connections
bool appendConns(
        QVector<ConnRow> &connRows, const QVector<ConnRow> &batchRows, const ConnsQuery &query)
{
    for (const ConnRow &connRow : batchRows) {
        if (!query.isMatched(connRow))
            continue;

        connRows.append(connRow);

        if (connRows.size() >= query.limit)
            return false;
    }

    return true;
}

// In the order of reading: from the newer to the older ones, when before the id
QVector<ConnRow> loadConnsBatch(
        ConnSearchModel &model, qint64 connId, int batchCount, bool isBefore)
{
    QVector<ConnRow> connRows;

    if (isBefore) {
        model.loadConnRowsBefore(connId, connRows, batchCount);
        std::reverse(connRows.begin(), connRows.end());
    } else {
        model.loadConnRows(connId, connRows, batchCount);
    }

    return connRows;
}

// Ascending by conn_id
QVector<ConnRow> loadConns(ConnSearchModel &model, const ConnsQuery &query)
{
    const int batchCount = query.isFiltering() ? ConnSearchModel::connsBatchCount : query.limit;
    const bool isBefore = (query.after < 0);
    qint64 connId = isBefore ? std::numeric_limits<qint64>::max() : query.after;

    QVector<ConnRow> connRows;
    bool hasMore = true;

    while (hasMore) {
        const QVector<ConnRow> batchRows = loadConnsBatch(model, connId, batchCount, isBefore);

        hasMore = appendConns(connRows, batchRows, query) && batchRows.size() >= batchCount;

        if (hasMore) {
            const ConnRow &lastRow = batchRows.constLast();

            connId = lastRow.connId;
            hasMore = !isBefore || query.isTimeMatched(lastRow); // else the rest are older
        }
    }

    if (isBefore) {
        std::reverse(connRows.begin(), connRows.end());
    }

    return connRows;
}

bool listConns(ProcessCommandResult &r, const QVariantList &args)
{
    // The null ones aren't filtered by
    QVariantMap fields = {
        { "after", QVariant::fromValue(qint64(-1)) },
        { "blocked", ControlCommandUtil::nullField<bool>() },
        { "host", ControlCommandUtil::nullField<QString>() },
        { "limit", connsLimitDefault },
        { "since", ControlCommandUtil::nullField<QString>() },
    };

    int keysIndex;
    const QString appPath = ControlCommandConn::listAppPath(args, keysIndex);

    if (!ControlCommandUtil::parseFieldArgs(args, keysIndex, fields, r))
        return false;

    ConnsQuery query;
    if (!parseQuery(r, fields, query))
        return false;

    const auto model =
            ControlCommandConn::createConnModel<ConnSearchModel, AppConnSearchModel>(appPath);

    return ControlCommandConn::setConnsResult(r, loadConns(*model, query));
}

}

ControlCommandHelp ControlCommandConn::help() const
{
    return {
        .summary = "List the logged connections",
        .usages = { "conn list [<app-path>] [blocked=0|1] [host=<name>] [since=<period>] "
                    "[after=<conn-id>] [limit=<count>]" },
        .notes = { "host: example.com, *.example.com for its subdomains, "
                   ".example.com for both",
                "since: of the last 30s, 10m, 2h or 1d",
                "after: list the connections after this id, else the last ones",
                "The ids start anew after clearing all connections, the later ones are shifted "
                "down after removing the found ones",
                ControlCommandHelp::listNote },
    };
}

bool ControlCommandConn::processCommand(const ProcessCommandArgs &p, ProcessCommandResult &r) const
{
    return listConns(r, p.args);
}

int ControlCommandConn::resultWaitMsecs(const QVariantList & /*args*/) const
{
    return listResultWaitMsecs;
}

QString ControlCommandConn::listAppPath(const QVariantList &args, int &keysIndex)
{
    const QString appPath = args.value(1).toString();
    const bool hasAppPath = args.size() > 1 && !ControlCommandUtil::isKeyArg(appPath);

    keysIndex = hasAppPath ? 2 : 1;

    return hasAppPath ? appPath.trimmed() : QString();
}

ConnRow ControlCommandConn::connRowById(ConnSearchModel &model, qint64 connId)
{
    if (connId <= 0)
        return {};

    QVector<ConnRow> connRows;
    model.loadConnRows(connId - 1, connRows, /*count=*/1);

    const ConnRow connRow = connRows.value(0);

    return (connRow.connId == connId) ? connRow : ConnRow();
}

QVariantMap ControlCommandConn::connFields(const ConnRow &connRow)
{
    QVariantMap fields = {
        { "blocked", connRow.blocked },
        { "dropped", connRow.dropped },
        { "alerted", connRow.alerted },
        { "terminated", connRow.terminated },
        { "inherited", connRow.inherited },
        { "inheritPath", connRow.inheritAppPath },
        { "injected", connRow.injected },
        { "proxied", connRow.proxied },
        { "proxyRelay", connRow.proxyRelay },
        { "proxy", connRow.proxyId },
        { "dir", DirRange::directionName(connRow.inbound).toLower() },
        { "loopback", connRow.loopback },
        { "localNet", connRow.localNet },
        { "proto", int(connRow.ipProto) },
        { "local",
                NetFormatUtil::ipPortToAddressText(
                        connRow.localIp, connRow.localPort, connRow.isIPv6) },
        { "remote",
                NetFormatUtil::ipPortToAddressText(
                        connRow.remoteIp, connRow.remotePort, connRow.isIPv6) },
        { "host", connRow.remoteHost },
        { "country", CountryRange::codeText(connRow.country) },
        { "pid", connRow.pid },
        { "path", connRow.appPath },
        { "time", connRow.connTime.toSecsSinceEpoch() },
        { "id", connRow.connId },
    };

    fields.insert(ControlCommandUtil::reasonFields(connRow.reason, connRow.ruleId, connRow.zoneId));

    return fields;
}

bool ControlCommandConn::setConnsResult(ProcessCommandResult &r, const QVector<ConnRow> &connRows)
{
    QVariantList objects;

    for (const ConnRow &connRow : connRows) {
        objects.append(connFields(connRow));
    }

    return ControlCommandUtil::setListResult(r, /*ok=*/true, objects);
}

void ControlCommandConn::setModelApp(AppConnSearchModel &model, const QString &appPath)
{
    model.setApp(confAppManager()->appByPath(appPath));
}

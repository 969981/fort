#include "controlcommandconn.h"

#include <algorithm>

#include <conf/confappmanager.h>
#include <fortglobal.h>
#include <model/appconnsearchmodel.h>
#include <stat/statconnmanager.h>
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

// A listed connection takes about 14 KB of the memory till the result is sent
inline constexpr int connsLimitMax = 10000;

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
    bool limited = false; // in time: without the password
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
    if (query.limit <= 0 || query.limit > connsLimitMax) {
        return ControlCommandUtil::setInvalidFieldResult(r, fields, "limit",
                QString("Values: 1-%1, list the next ones by after=<conn-id>").arg(connsLimitMax));
    }

    query.after = fields["after"].toLongLong();

    const QVariant blocked = fields["blocked"];
    if (!blocked.isNull()) {
        query.connFilter.setFilterValue(
                ConnListFilter::FilterBlocked, blocked.toBool() ? Qt::Checked : Qt::Unchecked);
    }

    return parseHost(r, fields, query) && parseSince(r, fields, query);
}

// Reads the connections by windows of ids, not of rows: a program's ones may be rare
class ConnsReader
{
public:
    explicit ConnsReader(ConnSearchModel &model, const ConnsQuery &query) :
        m_model(model), m_query(query)
    {
    }

    // The connections' fields, ascending by conn_id; returns false when the time budget is spent
    bool read(QVariantList &objects);

private:
    bool isBefore() const { return m_query.after < 0; }
    bool hasMore() const { return m_objects.size() < m_query.limit && m_idTo - m_idFrom > 1; }

    template<class Work>
    bool run(const Work &work) const;

    void setupIds();
    void skipOldConns();

    void readWindow();
    QVector<ConnRow> loadWindow(int count);

    void appendConns(const QVector<ConnRow> &connRows);

private:
    ConnSearchModel &m_model;
    const ConnsQuery &m_query;

    // The ids left to read are between them
    qint64 m_idFrom = 0;
    qint64 m_idTo = 0;

    QVariantList m_objects; // in the order of reading
};

bool ConnsReader::read(QVariantList &objects)
{
    if (!run([&] { setupIds(); }))
        return false;

    while (hasMore()) {
        if (!run([&] { readWindow(); }))
            return false;
    }

    if (isBefore()) {
        std::reverse(m_objects.begin(), m_objects.end());
    }

    objects = m_objects;

    return true;
}

template<class Work>
bool ConnsReader::run(const Work &work) const
{
    if (m_query.limited) {
        return statConnManager()->listBudget().run(work);
    }

    work();

    return true;
}

void ConnsReader::setupIds()
{
    qint64 idMin = 0, idMax = 0;
    StatConnManager::getConnIdRange(m_model.sqliteDb(), idMin, idMax);

    m_idFrom = qMax(idMin - 1, m_query.after);
    m_idTo = idMax + 1;

    if (m_query.timeMin > 0) {
        skipOldConns();
    }
}

// The windows with an old last connection: its time is read without the other ones
void ConnsReader::skipOldConns()
{
    while (hasMore()) {
        const qint64 lastId = qMin(m_idFrom + ConnSearchModel::connsBatchCount, m_idTo - 1);

        if (StatConnManager::getConnTimeFrom(m_model.sqliteDb(), lastId) >= m_query.timeMin)
            break;

        m_idFrom = lastId;
    }
}

void ConnsReader::readWindow()
{
    constexpr int batchCount = ConnSearchModel::connsBatchCount;
    const int leftCount = m_query.limit - int(m_objects.size());

    appendConns(loadWindow(m_query.isFiltering() ? batchCount : qMin(leftCount, batchCount)));
}

// In the order of reading: from the newer to the older ones, when before the id
QVector<ConnRow> ConnsReader::loadWindow(int count)
{
    constexpr int windowSize = ConnSearchModel::connsBatchCount;

    QVector<ConnRow> connRows;

    if (isBefore()) {
        const qint64 idFrom = qMax(m_idTo - 1 - windowSize, m_idFrom);

        m_model.loadConnRowsBefore(m_idTo, connRows, count, idFrom);
        std::reverse(connRows.begin(), connRows.end());

        m_idTo = idFrom + 1;
    } else {
        const qint64 idTo = qMin(m_idFrom + 1 + windowSize, m_idTo);

        m_model.loadConnRows(m_idFrom, connRows, count, idTo);

        m_idFrom = idTo - 1;
    }

    return connRows;
}

void ConnsReader::appendConns(const QVector<ConnRow> &connRows)
{
    for (const ConnRow &connRow : connRows) {
        if (m_objects.size() >= m_query.limit)
            break;

        if (m_query.isMatched(connRow)) {
            m_objects.append(ControlCommandConn::connFields(connRow));
        }
    }
}

bool listConns(const ProcessCommandArgs &p, ProcessCommandResult &r)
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
    const QString appPath = ControlCommandConn::listAppPath(p.args, keysIndex);

    if (!ControlCommandUtil::parseFieldArgs(p.args, keysIndex, fields, r))
        return false;

    ConnsQuery query;
    if (!parseQuery(r, fields, query))
        return false;

    query.limited = !ControlCommandUtil::isClientUnlocked(p.worker);

    const auto model =
            ControlCommandConn::createConnModel<ConnSearchModel, AppConnSearchModel>(appPath);

    QVariantList objects;
    if (!ConnsReader(*model, query).read(objects)) {
        return ControlCommandUtil::setErrorResult(r, Control::ErrorBusy,
                "Listing the connections takes too long without the password",
                "Add since= or a smaller limit=, or repeat the command in some seconds");
    }

    return ControlCommandUtil::setListResult(r, /*ok=*/true, objects);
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
                QString("limit: up to %1, %2 by default").arg(connsLimitMax).arg(connsLimitDefault),
                "The ids start anew after clearing all connections, the later ones are shifted "
                "down after removing the found ones",
                ControlCommandHelp::listNote },
    };
}

bool ControlCommandConn::processCommand(const ProcessCommandArgs &p, ProcessCommandResult &r) const
{
    return listConns(p, r);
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

void ControlCommandConn::setModelApp(AppConnSearchModel &model, const QString &appPath)
{
    model.setApp(confAppManager()->appByPath(appPath));
}

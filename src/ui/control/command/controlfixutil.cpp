#include "controlfixutil.h"

#include <algorithm>

#include <common/fortdef.h>

#include <conf/app.h>
#include <conf/confappmanager.h>
#include <conf/confgroupmanager.h>
#include <conf/confrulemanager.h>
#include <conf/confzonemanager.h>
#include <conf/filtersimconn.h>
#include <fortglobal.h>
#include <util/conf/confutil.h>
#include <util/fileutil.h>
#include <util/net/netformatutil.h>
#include <util/net/netutil.h>

using namespace Fort;

namespace {

struct ConnFix
{
    QString hint;
    QVariantList options; // {scope, commands[]}
};

// The Program to change
struct FixApp
{
    // The commands find the Program by the path, else they add the path to the list
    bool isListed = false;

    App app; // decided the connection: of the path, a mask or several paths; invalid - none
    QString appPath;
};

struct ReasonHint
{
    int reason;
    const char *text; // %1 is the deciding object's name
};

inline constexpr ReasonHint flagsReasonHints[] = {
    { DriverCommon::ConnFlagsBlockTraffic,
            "All traffic is blocked (blockTraffic of \"conf get\"): ask the user" },
    { DriverCommon::ConnFlagsBlockLan,
            "The local network is blocked (blockLanTraffic of \"conf get\"): ask the user" },
    { DriverCommon::ConnFlagsBlockInet,
            "The Internet is blocked (blockInetTraffic of \"conf get\"): ask the user" },
};

inline constexpr char proxyHint[] =
        "The program's connections go by its proxy only, and this one can't: check \"proxy\" of "
        "\"prog get\" and \"proxy list\"";

inline constexpr ReasonHint connReasonHints[] = {
    { FORT_CONN_REASON_IP_BLOCK_INET,
            "The address is in the blocked Internet addresses of all programs (\"addr\", "
            "block-inet): ask the user" },
    { FORT_CONN_REASON_PROGRAM,
            "The user forbade the program to run (action=kill): don't allow it without asking the "
            "user" },
    { FORT_CONN_REASON_GROUP,
            "The program's Groups are off: %1. Ask the user before turning them on" },
    { FORT_CONN_REASON_RULE_GLOB_PRE,
            "The global Rule %1 is checked before the programs' settings, for all programs: ask "
            "the user before changing it" },
    { FORT_CONN_REASON_RULE_GLOB_POST,
            "The global Rule %1 is of all programs. The program's own allowing Rule wins over it: "
            "\"rule add\", then \"prog add-rule\"" },
    { FORT_CONN_REASON_PROGRAM_FILTER,
            "The program's Network Filters block it: see \"filters\" of \"prog get --json\", "
            "change them by \"prog set-filters\"" },
    { FORT_CONN_REASON_BLOCK_DNS,
            "DNS past Fort's DNS forwarder is blocked (blockDnsPorts of \"conf get\"): let the "
            "program use the system's DNS, or ask the user" },
    { FORT_CONN_REASON_BLOCK_DOT,
            "DNS over TLS past Fort's DNS forwarder is blocked (blockDnsPorts of \"conf get\"): "
            "let the program use the system's DNS, or ask the user" },
    { FORT_CONN_REASON_PROXY_BLOCKED, proxyHint },
    { FORT_CONN_REASON_PROXY_RELAY_UNKNOWN, proxyHint },
    { FORT_CONN_REASON_PROXY_REDIRECT_LOST, proxyHint },
    { FORT_CONN_REASON_BIND_BLOCKED,
            "The program is bound to a network interface, which this connection can't use: check "
            "\"interface\" of \"prog get\" and \"interface list\"" },
    { FORT_CONN_REASON_APP_PUBLISHER_MISMATCH,
            "The program's file is of another publisher: only the user decides, in Fort's window" },
    { FORT_CONN_REASON_APP_FILE_CHANGED,
            "The program's file was changed: only the user decides, in Fort's window" },
    { FORT_CONN_REASON_APP_FILE_UNVERIFIED,
            "The program's file can't be verified: only the user decides, in Fort's window" },
};

inline constexpr char askHint[] =
        "Only the user decides, in Fort's window: see \"pending list\" after the program connects";

inline constexpr char blockZoneHint[] =
        "The Block Zone %1 of Fort's DNS forwarder lists the host name: ask the user";

inline constexpr char zoneHint[] =
        "The program's rejected Zone %1 has the address: see rejectZoneNames of \"prog get "
        "--json\"";

inline constexpr char otherZonesHint[] =
        "The program's accepted Zones don't have the address: see acceptZoneNames of \"prog get "
        "--json\"";

inline constexpr char ruleHint[] =
        "The Rule %1 blocks what its text describes, this connection too. Exclude it from the "
        "text: \"rule get --json\", then \"rule set\" with the new \"text=\". Other programs may "
        "have the same Rule";

inline constexpr char ruleTerminatedHint[] =
        "The Rule %1 blocks all that its text doesn't describe. Add this connection to the text: "
        "\"rule get --json\", then \"rule set\" with the new \"text=\". Other programs may have "
        "the same Rule";

inline constexpr char pendingHint[] =
        "The program's file isn't checked yet: repeat the command in some seconds";

inline constexpr char pendingLimitedHint[] =
        "The program's file isn't checked yet. Without the password a repeat doesn't help: the "
        "file is checked when the program connects";

inline constexpr char pathHint[] =
        "No commands: a shell or Fort would take the program's path for another one. Let the user "
        "allow the program in Fort's window";

inline constexpr char inheritedHint[] =
        "The process inherits the settings of %1, which isn't in the list by its own path. Added "
        "by it, that program needs applyChild=1 too, by \"prog set\"";

inline constexpr char maskHint[] =
        "The program is in the list by %1. The commands add its own path, which has none of that "
        "one's settings";

inline constexpr char ownSettingsHint[] =
        "No commands for this address only: the program has its own Rules, Network Filters, "
        "Groups, Zones or flags (blockInbound, blockOutbound, blockInet, blockLan), which decide "
        "after \"prog allow\"";

// The name may have a "%1" too
QString namedText(const char *text, const QString &name)
{
    return QString(text).replace("%1", name);
}

QString quotedName(const QString &name)
{
    return '"' + name + '"';
}

QString quotedNames(const QStringList &names)
{
    return quotedName(names.join("\", \""));
}

template<std::size_t N>
const char *reasonHint(const ReasonHint (&hints)[N], int reason)
{
    const auto it = std::find_if(std::begin(hints), std::end(hints),
            [&](const ReasonHint &hint) { return hint.reason == reason; });

    return (it != std::end(hints)) ? it->text : "";
}

// The deepest sub-rule decided by its text. The top one of the global Rules has no name
QString decidingRuleName(const FilterSimConn &simConn)
{
    const RuleSetList subRuleIds = simConn.subRuleIds();
    const quint16 ruleId = subRuleIds.isEmpty() ? simConn.conn.rule_id : subRuleIds.last();

    return confRuleManager()->ruleNameById(ruleId);
}

// The object which decided the connection
QString reasonObjectName(const FilterSimConn &simConn, const App &app)
{
    const FORT_CONF_META_CONN &conn = simConn.conn;

    switch (conn.reason) {
    case FORT_CONN_REASON_GROUP: {
        const quint32 offGroups = app.groups & ~confGroupManager()->activeGroupsMask();
        return quotedNames(confGroupManager()->groupNamesByMask(offGroups));
    }
    case FORT_CONN_REASON_ZONE:
        return quotedName(confZoneManager()->zoneNameById(conn.act.zone_id));
    default:
        return quotedName(decidingRuleName(simConn));
    }
}

const char *connReasonHint(const FilterSimConn &simConn)
{
    const FORT_CONF_META_CONN &conn = simConn.conn;

    switch (conn.reason) {
    case FORT_CONN_REASON_ZONE:
        return (conn.act.zone_id != 0) ? zoneHint : otherZonesHint;
    case FORT_CONN_REASON_RULE:
        return conn.act.terminated ? ruleTerminatedHint : ruleHint;
    case FORT_CONN_REASON_PUBLISHER_PENDING:
        return simConn.limited ? pendingLimitedHint : pendingHint;
    default:
        return reasonHint(connReasonHints, conn.reason);
    }
}

QString blockedHint(const FilterSimConn &simConn, const App &app)
{
    if (simConn.hostNameResult == FilterSimConn::HostNameBlocked) {
        const quint8 zoneId = simConn.conn.act.zone_id;
        return namedText(blockZoneHint, quotedName(confZoneManager()->zoneNameById(zoneId)));
    }

    if (simConn.flagsReason != DriverCommon::ConnFlagsNone) {
        return reasonHint(flagsReasonHints, simConn.flagsReason);
    }

    return namedText(connReasonHint(simConn), reasonObjectName(simConn, app));
}

// Decided by the Program's action or flags, or the Filter Mode for a Program not in the list
bool isAppFixed(const FORT_CONF_META_CONN &conn, const App &app)
{
    switch (conn.reason) {
    case FORT_CONN_REASON_FILTER_MODE:
    case FORT_CONN_REASON_BLOCK_INBOUND:
    case FORT_CONN_REASON_BLOCK_OUTBOUND:
    case FORT_CONN_REASON_BLOCK_INET:
    case FORT_CONN_REASON_BLOCK_LAN:
        return true;
    case FORT_CONN_REASON_PROGRAM:
        return app.action() == App::ActionBlock;
    default:
        return false;
    }
}

// PowerShell, cmd and the other shells keep the path in the double quotes as is.
// PowerShell takes the typographic double quotes for the plain ones
bool isShellPath(const QString &appPath)
{
    static const QString specialChars =
            QString("$`%\"\r\n") + QChar(0x201C) + QChar(0x201D) + QChar(0x201E);

    return std::none_of(
            appPath.begin(), appPath.end(), [&](QChar c) { return specialChars.contains(c); });
}

// The path is of one program, not of a mask
bool isFixPath(const QString &appPath)
{
    return !appPath.isEmpty() && !ConfUtil::hasWildcard(appPath) && isShellPath(appPath);
}

QString progCommand(const QString &action, const QString &appPath, const QString &args = {})
{
    const QString command = "FortCtl prog " + action + ' ' + quotedName(appPath);

    return args.isEmpty() ? command : command + ' ' + args;
}

QVariantMap fixOption(const QString &scope, const QStringList &commands)
{
    return { { "scope", scope }, { "commands", commands } };
}

// All the Program's flags blocking the connection: the driver reports the first one only
QStringList unblockFlagArgs(const FORT_CONF_META_CONN &conn, const App &app)
{
    const bool isDirectionBlocked = conn.inbound ? app.blockInbound : app.blockOutbound;
    const bool isLanBlocked = app.blockLan && !conn.is_loopback;
    const bool isNetBlocked = conn.is_local_net ? isLanBlocked : app.blockInet;

    QStringList args;

    if (isDirectionBlocked) {
        args << (conn.inbound ? "blockInbound=0" : "blockOutbound=0");
    }
    if (isNetBlocked) {
        args << (conn.is_local_net ? "blockLan=0" : "blockInet=0");
    }

    return args;
}

QStringList programCommands(const FORT_CONF_META_CONN &conn, const FixApp &fixApp)
{
    const App &app = fixApp.app;

    // The added path keeps the asking of its mask
    if (!fixApp.isListed) {
        return { progCommand(app.ask ? "ask" : "allow", fixApp.appPath) };
    }

    QStringList commands;

    const QStringList flagArgs = unblockFlagArgs(conn, app);
    if (!flagArgs.isEmpty()) {
        commands << progCommand("set", fixApp.appPath, flagArgs.join(' '));
    }

    if (app.blocked) {
        commands << progCommand("allow", fixApp.appPath);
    }

    return commands;
}

QString protoText(const FORT_CONF_META_CONN &conn)
{
    return "proto(" + NetUtil::protocolName(conn.ip_proto).toLower() + ')';
}

QString portText(const QString &filterName, quint16 port)
{
    return filterName + '(' + QString::number(port) + ')';
}

// The simulated connection's port is 0, when it isn't given
bool hasPort(const FORT_CONF_META_CONN &conn, quint16 port)
{
    return port != 0 && NetUtil::hasPorts(conn.ip_proto);
}

QString inboundText(const FORT_CONF_META_CONN &conn)
{
    const QString localPortText = hasPort(conn, conn.local_port)
            ? ':' + portText("local_port", conn.local_port)
            : QString();

    return protoText(conn) + localPortText + ":dir(in)";
}

QString outboundText(const FORT_CONF_META_CONN &conn)
{
    return hasPort(conn, conn.remote_port)
            ? portText(NetUtil::protocolName(conn.ip_proto).toLower(), conn.remote_port)
            : protoText(conn);
}

// The Rule's text of the connection
QString connRuleText(const FORT_CONF_META_CONN &conn)
{
    return NetFormatUtil::ipToAddressText(conn.remote_ip, conn.isIPv6) + ':'
            + (conn.inbound ? inboundText(conn) : outboundText(conn));
}

// The name not used by another Rule
QString newRuleName(const FORT_CONF_META_CONN &conn, const QString &appPath)
{
    const QString baseName = FileUtil::fileName(appPath) + ": "
            + NetFormatUtil::ipToText(conn.remote_ip, conn.isIPv6);

    QString ruleName = baseName;

    for (int i = 2; !confRuleManager()->getRulesByName(ruleName).isEmpty(); ++i) {
        ruleName = baseName + " (" + QString::number(i) + ')';
    }

    return ruleName;
}

// The Program is allowed the last: it isn't open in between
QStringList addressCommands(const FORT_CONF_META_CONN &conn, const FixApp &fixApp)
{
    const QString &appPath = fixApp.appPath;
    const QString ruleNameArg = quotedName(newRuleName(conn, appPath));

    QStringList commands = { "FortCtl rule add " + ruleNameArg + ' '
        + quotedName("text=" + connRuleText(conn)) + " terminate=1 terminateAction=block" };

    // The blocked one is in the list already
    if (!fixApp.isListed) {
        commands << progCommand("block", appPath);
    }

    commands << progCommand("add-rule", appPath, ruleNameArg) << progCommand("allow", appPath);

    return commands;
}

// The Program has nothing to decide before the new Rule
bool canAllowAddress(const FORT_CONF_META_CONN &conn, const FixApp &fixApp)
{
    if (conn.reason == FORT_CONN_REASON_FILTER_MODE)
        return true;

    if (conn.reason != FORT_CONN_REASON_PROGRAM)
        return false;

    const App &app = fixApp.app;

    const bool hasOwnRules = app.hasRule() || app.hasFilters();
    const bool hasLinks = app.hasGroup() || app.hasZone();

    return !fixApp.isListed || !(hasOwnRules || hasLinks);
}

QString appFixHint(const FORT_CONF_META_CONN &conn, const FixApp &fixApp, bool isAddressFixed)
{
    const App &app = fixApp.app;

    if (app.isValid() && !fixApp.isListed) {
        return namedText(maskHint, quotedName(app.appPath));
    }

    return (conn.reason == FORT_CONN_REASON_PROGRAM && !isAddressFixed) ? ownSettingsHint
                                                                        : QString();
}

ConnFix listedAppFix(const FORT_CONF_META_CONN &conn, const FixApp &fixApp)
{
    const bool isAddressFixed = canAllowAddress(conn, fixApp);

    ConnFix fix;
    fix.hint = appFixHint(conn, fixApp, isAddressFixed);

    if (isAddressFixed) {
        fix.options << fixOption("address", addressCommands(conn, fixApp));
    }

    fix.options << fixOption("program", programCommands(conn, fixApp));

    return fix;
}

// The commands change the inherited Program, not the process's one
ConnFix appFix(const FilterSimConn &simConn, const App &app)
{
    const bool inherited = !simConn.inheritAppPath.isEmpty();

    FixApp fixApp;
    fixApp.app = app;
    fixApp.appPath = inherited ? simConn.inheritAppPath : simConn.appPath;

    if (!isFixPath(fixApp.appPath)) {
        return { .hint = pathHint };
    }

    fixApp.isListed =
            app.isValid() && confAppManager()->appByPath(fixApp.appPath).appId == app.appId;

    // The added path doesn't apply its settings to the child processes
    if (inherited && !fixApp.isListed) {
        return { .hint = namedText(inheritedHint, quotedName(fixApp.appPath)) };
    }

    return listedAppFix(simConn.conn, fixApp);
}

ConnFix connFix(const FilterSimConn &simConn)
{
    if (simConn.result == DriverCommon::ConnFilterAsk) {
        return { .hint = askHint };
    }

    if (simConn.result != DriverCommon::ConnFilterBlocked)
        return {};

    const FORT_APP_DATA &appData = simConn.conn.app.data;
    const App app = appData.flags.found ? confAppManager()->appById(appData.app_id) : App();

    return isAppFixed(simConn.conn, app) ? appFix(simConn, app)
                                         : ConnFix { .hint = blockedHint(simConn, app) };
}

}

QVariantMap ControlFixUtil::fixFields(const FilterSimConn &simConn, bool isJson)
{
    const ConnFix fix = connFix(simConn);

    QVariantMap fields = { { "hint", fix.hint } };

    if (isJson) {
        fields.insert("fix", fix.options);
    }

    return fields;
}

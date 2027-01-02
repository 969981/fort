#include "controlcommandprog.h"

#include <algorithm>
#include <optional>

#include <appinfo/appinfo.h>
#include <appinfo/appinfomanager.h>
#include <appinfo/appinfoutil.h>
#include <conf/app.h>
#include <conf/confappmanager.h>
#include <conf/confbindmanager.h>
#include <conf/confgroupmanager.h>
#include <conf/confproxymanager.h>
#include <conf/confpublishermanager.h>
#include <conf/confrulemanager.h>
#include <conf/confspeedlimitmanager.h>
#include <conf/confzonemanager.h>
#include <conf/rule.h>
#include <fortglobal.h>
#include <manager/windowmanager.h>
#include <util/conf/confutil.h>
#include <util/fileutil.h>
#include <util/textmatcher.h>
#include <util/variantutil.h>

#include "controlcommandutil.h"
#include "controlruletextutil.h"

using namespace Fort;

namespace {

enum ProgAction : qint8 {
    ProgActionInvalid = -1,
    ProgActionAllow = 0,
    ProgActionBlock,
    ProgActionKill,
    ProgActionAsk,
    ProgActionAdd,
    ProgActionList,
    ProgActionDel,
    ProgActionGet,
    ProgActionSet,
    ProgActionSetFilters,
    ProgActionGetFilters,
    ProgActionSetRules,
    ProgActionGetRules,
    ProgActionAddRule,
};

QStringList progActionNames()
{
    // Sync with enum ProgAction
    return { "allow", "block", "kill", "ask", "add", "list", "del", "get", "set", "set-filters",
        "get-filters", "set-rules", "get-rules", "add-rule" };
}

// Sync with enum ProgAction
inline constexpr App::Action appActions[] = { App::ActionAllow, App::ActionBlock,
    App::ActionKillProcess, App::ActionAsk };

App::Action appActionByProg(ProgAction progAction)
{
    return appActions[progAction];
}

// Allow, Block, Kill or Ask
bool isAppAction(ProgAction progAction)
{
    return progAction >= ProgActionAllow && progAction <= ProgActionAsk;
}

ProgAction progActionByApp(const App &app)
{
    const auto it = std::find(std::begin(appActions), std::end(appActions), app.action());

    return ProgAction(it - std::begin(appActions));
}

ProgAction progActionByText(const QString &commandText, bool &report)
{
    report = (commandText == "report");

    return ProgAction(progActionNames().indexOf(commandText));
}

int progActionArgsCount(ProgAction progAction)
{
    // The set actions have the fields, the <file-path> or the <rule-name> argument
    return (progAction >= ProgActionSet) ? 3 : 1;
}

bool isAppPathRequired(ProgAction progAction)
{
    return progAction != ProgActionAdd && progAction != ProgActionList;
}

// Which programs to list
struct AppsQuery
{
    bool isMatched(const App &app) const;

    std::optional<bool> alerted;
    std::optional<App::Action> action;
    TextMatcher textMatcher;
};

// The normalized paths of the program, one per line
QString appPathsText(const App &app)
{
    return FileUtil::normalizePath(app.appOriginPath);
}

bool AppsQuery::isMatched(const App &app) const
{
    if (alerted && *alerted != app.alerted)
        return false;

    if (action && *action != app.action())
        return false;

    return textMatcher.isMatched(appPathsText(app) + '\n' + app.appName + '\n' + app.notes);
}

// Of a file, not a mask, several paths, the System or a service
bool isAppFilePath(const QString &appPath)
{
    if (appPath.isEmpty() || appPath.contains('\n'))
        return false;

    return FileUtil::isAppFile(appPath) && !ConfUtil::hasWildcard(appPath);
}

// A program may be not installed yet. Checked by the client: an unavailable server's path
// takes many seconds
void checkClientAppFile(ProcessCommandResult &r, const QString &appPath)
{
    if (isAppFilePath(appPath) && AppInfoUtil::pathInfo(appPath).realPath.isEmpty()) {
        r.warnings.append("File not found: " + appPath);
    }
}

ProgAction clientProgAction(const QVariantList &args)
{
    bool report = false;
    const ProgAction progAction = progActionByText(args.value(0).toString(), report);

    // The running instance reports the invalid arguments
    return (args.size() >= progActionArgsCount(progAction)) ? progAction : ProgActionInvalid;
}

QString argAppPath(const QVariantList &args)
{
    return args.value(1).toString().trimmed();
}

QString appNotFoundHint(const QString &appPath)
{
    bool isNumber;
    appPath.toLongLong(&isNumber);

    return isNumber ? QString("A program is given by its full path, as printed by prog list")
                    : "Add the program first: prog allow \"" + appPath + '"';
}

bool loadAppByPath(ProcessCommandResult &r, App &app, const QString &appPath)
{
    app = confAppManager()->appByPath(appPath);

    if (!app.isValid()) {
        return ControlCommandUtil::setErrorResult(
                r, Control::ErrorNotFound, "App not found", appNotFoundHint(appPath));
    }

    return true;
}

bool reportCommandProgAction(ProcessCommandResult &r, const App &app)
{
    const auto progAction = progActionByApp(app);

    return ControlCommandUtil::setReportResult(r, progAction, progActionNames().value(progAction));
}

QVariantMap appFields(const App &app)
{
    return {
        { "action", progActionNames().value(progActionByApp(app)) },
        { "applyParent", app.applyParent },
        { "applyChild", app.applyChild },
        { "applySpecChild", app.applySpecChild },
        { "killChild", app.killChild },
        { "blockInbound", app.blockInbound },
        { "blockOutbound", app.blockOutbound },
        { "blockInet", app.blockInet },
        { "blockLan", app.blockLan },
        { "parked", app.parked },
        { "logStat", app.logStat },
        { "logAllowedConn", app.logAllowedConn },
        { "logBlockedConn", app.logBlockedConn },
        { "inLimitEnabled", app.inLimitEnabled },
        { "outLimitEnabled", app.outLimitEnabled },
        { "inLimit", QVariant::fromValue(app.speedLimits.in_limit_id) },
        { "outLimit", QVariant::fromValue(app.speedLimits.out_limit_id) },
        { "proxy", QVariant::fromValue(app.proxyId) },
        { "groups", ControlCommandUtil::maskIds(app.groups) },
        { "acceptZones", ControlCommandUtil::maskIds(app.zones.accept_mask) },
        { "rejectZones", ControlCommandUtil::maskIds(app.zones.reject_mask) },
    };
}

void fillAppFlags(App &app, const QVariantMap &fields)
{
    app.applyParent = fields["applyParent"].toBool();
    app.applyChild = fields["applyChild"].toBool();
    app.applySpecChild = fields["applySpecChild"].toBool();
    app.killChild = fields["killChild"].toBool();
    app.blockInbound = fields["blockInbound"].toBool();
    app.blockOutbound = fields["blockOutbound"].toBool();
    app.blockInet = fields["blockInet"].toBool();
    app.blockLan = fields["blockLan"].toBool();
    app.parked = fields["parked"].toBool();
    app.logStat = fields["logStat"].toBool();
    app.logAllowedConn = fields["logAllowedConn"].toBool();
    app.logBlockedConn = fields["logBlockedConn"].toBool();
    app.inLimitEnabled = fields["inLimitEnabled"].toBool();
    app.outLimitEnabled = fields["outLimitEnabled"].toBool();
}

void fillAppIds(App &app, const QVariantMap &fields)
{
    app.speedLimits.in_limit_id = fields["inLimit"].toUInt();
    app.speedLimits.out_limit_id = fields["outLimit"].toUInt();
    app.groups = ControlCommandUtil::idsMask(fields["groups"]);
    app.zones.accept_mask = ControlCommandUtil::idsMask(fields["acceptZones"]);
    app.zones.reject_mask = ControlCommandUtil::idsMask(fields["rejectZones"]);
}

bool parseAppAction(ProcessCommandResult &r, const QVariantMap &fields, App::Action &action)
{
    // The App's actions only
    const QStringList actionNames = progActionNames().mid(0, int(std::size(appActions)));

    const int progAction = ControlCommandUtil::nameIndex(fields, "action", actionNames, r);
    if (progAction < 0)
        return false;

    action = appActionByProg(ProgAction(progAction));

    return true;
}

bool fillAppAction(ProcessCommandResult &r, App &app, const QVariantMap &fields)
{
    App::Action action;
    if (!parseAppAction(r, fields, action))
        return false;

    app.setAction(action);

    return true;
}

bool isAppProxyIdValid(uint proxyId)
{
    switch (proxyId) {
    case App::ProxyIdUnset:
    case App::ProxyIdNone:
    case App::ProxyIdDefault:
        return true;
    default:
        return ControlCommandUtil::proxyExists(proxyId);
    }
}

bool fillAppProxy(ProcessCommandResult &r, App &app, const QVariantMap &fields)
{
    const uint proxyId = fields["proxy"].toUInt();

    // The field not given keeps its id, even of a missing Proxy
    if (proxyId == app.proxyId)
        return true;

    if (!isAppProxyIdValid(proxyId)) {
        return ControlCommandUtil::setErrorResult(
                r, Control::ErrorNotFound, QString("Proxy not found: %1").arg(proxyId));
    }

    app.proxyId = proxyId;

    return true;
}

bool updateApp(ProcessCommandResult &r, App &app)
{
    return ControlCommandUtil::checkActionResult(
            r, confAppManager()->updateApp(app), "Cannot save the program");
}

bool setAppFields(ProcessCommandResult &r, App &app, const QVariantList &args)
{
    QVariantMap fields = appFields(app);

    if (!ControlCommandUtil::parseFieldArgs(args, 2, fields, r))
        return false;

    if (!fillAppAction(r, app, fields))
        return false;

    if (!fillAppProxy(r, app, fields))
        return false;

    fillAppFlags(app, fields);
    fillAppIds(app, fields);

    return updateApp(r, app);
}

QStringList signStatusNames()
{
    // Sync with enum AppInfo::SignStatus
    return { "none", "unsigned", "valid", "invalid", "untrusted", "error" };
}

// The file's last check: the file isn't accessed, as an unavailable server's path takes many
// seconds
void addAppFileFields(QVariantMap &fields, const App &app)
{
    AppInfo appInfo;
    appInfoManager()->loadInfoFromDb(app.appPath, appInfo);

    fields.insert("signStatus", signStatusNames().value(appInfo.signStatus));
    fields.insert("signer", appInfo.signer);
    fields.insert("virusTotal", appInfo.virusTotalReport.resultText());
}

// Not set by the "set" action
void addAppReadOnlyFields(QVariantMap &fields, const App &app)
{
    fields.insert("id", app.appId);
    fields.insert("name", app.appName);
    fields.insert("alerted", app.alerted);
    fields.insert("publisher", int(app.publisherId));
    fields.insert("publisherName", confPublisherManager()->publisherTextById(app.publisherId));
    fields.insert("interface", int(app.bindId));
    fields.insert("interfaceName", confBindManager()->bindNameById(app.bindId));
    fields.insert("proxyName", confProxyManager()->proxyNameById(app.proxyId));
    fields.insert("inLimitName",
            confSpeedLimitManager()->speedLimitNameById(app.speedLimits.in_limit_id));
    fields.insert("outLimitName",
            confSpeedLimitManager()->speedLimitNameById(app.speedLimits.out_limit_id));

    addAppFileFields(fields, app);
}

void addAppJsonFields(QVariantMap &fields, const App &app)
{
    QVariantList ruleIds;
    VariantUtil::vectorToList(app.ruleSet, ruleIds);

    fields.insert("filters", app.filtersText);
    fields.insert("rules", ruleIds);
    fields.insert("ruleNames", confRuleManager()->ruleNamesByIds(app.ruleSet));
    fields.insert("groupNames", confGroupManager()->groupNamesByMask(app.groups));
    fields.insert("acceptZoneNames", confZoneManager()->zoneNamesByMask(app.zones.accept_mask));
    fields.insert("rejectZoneNames", confZoneManager()->zoneNamesByMask(app.zones.reject_mask));
}

// The JSON has also the texts of many lines and the lists
QVariantMap appObject(const App &app, bool isJson)
{
    QVariantMap fields = appFields(app);
    fields.insert("path", isJson ? appPathsText(app) : app.appPath);

    addAppReadOnlyFields(fields, app);

    if (isJson) {
        addAppJsonFields(fields, app);
    }

    return fields;
}

bool getAppFields(ProcessCommandResult &r, const App &app)
{
    return ControlCommandUtil::setObjectResult(r, appObject(app, r.isJson));
}

bool parseQuery(ProcessCommandResult &r, const QVariantMap &fields, AppsQuery &query)
{
    const QVariant alerted = fields["alerted"];
    if (!alerted.isNull()) {
        query.alerted = alerted.toBool();
    }

    if (!fields["action"].isNull()) {
        App::Action action;
        if (!parseAppAction(r, fields, action))
            return false;

        query.action = action;
    }

    return ControlCommandUtil::parseTextFilter(r, fields, query.textMatcher);
}

bool listApps(ProcessCommandResult &r, const QVariantList &args)
{
    // The null ones aren't filtered by
    QVariantMap fields = {
        { "action", ControlCommandUtil::nullField<QString>() },
        { "alerted", ControlCommandUtil::nullField<bool>() },
        { "text", ControlCommandUtil::nullField<QString>() },
    };

    if (!ControlCommandUtil::parseFieldArgs(args, 1, fields, r))
        return false;

    AppsQuery query;
    if (!parseQuery(r, fields, query))
        return false;

    return ControlCommandUtil::listObjects(
            r,
            [&](const auto &func) {
                return confAppManager()->walkApps(
                        [&](const App &app) { return !query.isMatched(app) || func(app); });
            },
            [&](const App &app) { return appObject(app, r.isJson); });
}

// The text's start is kept for the place of its error
QString withoutEndSpaces(QString text)
{
    while (!text.isEmpty() && text.back().isSpace()) {
        text.chop(1);
    }

    return text;
}

bool setAppFilters(ProcessCommandResult &r, App &app, const QString &filtersText)
{
    Rule rule;
    ConfUtil::parseAppFiltersText(withoutEndSpaces(filtersText), rule);

    if (!ControlRuleTextUtil::validateRuleText(r, rule.ruleText))
        return false;

    rule.ruleText = rule.ruleText.trimmed();

    app.filtersText = ConfUtil::appFiltersText(rule);

    return updateApp(r, app);
}

bool getAppFilters(ProcessCommandResult &r, const App &app)
{
    // The client writes the text to the file
    r.errorMessage = app.filtersText;

    return true;
}

bool addAppRuleByName(ProcessCommandResult &r, RuleSetList &ruleSet, const QString &ruleName)
{
    if (ruleSet.size() >= ConfUtil::ruleSetMaxCount()) {
        return ControlCommandUtil::setErrorResult(r, Control::ErrorTooLarge, "Too many Rules");
    }

    Rule rule;
    if (!ControlCommandUtil::findRuleByName(ruleName, rule, r))
        return false;

    if ((Rule::ruleTypeBit(rule.ruleType) & Rule::assignedRuleTypes()) == 0) {
        return ControlCommandUtil::setErrorResult(
                r, Control::ErrorInvalidArgument, "Not an App or Preset Rule: " + ruleName);
    }

    if (ruleSet.contains(rule.ruleId)) {
        return ControlCommandUtil::setErrorResult(
                r, Control::ErrorAlreadyExists, "Duplicate Rule: " + ruleName);
    }

    ruleSet.append(rule.ruleId);

    return true;
}

// The Rules' names, one per line
bool setAppRules(ProcessCommandResult &r, App &app, const QString &rulesText)
{
    RuleSetList ruleSet;

    for (const QString &line : rulesText.split('\n', Qt::SkipEmptyParts)) {
        const QString ruleName = line.trimmed();
        if (ruleName.isEmpty())
            continue;

        if (!addAppRuleByName(r, ruleSet, ruleName))
            return false;
    }

    app.ruleSet = ruleSet;

    return updateApp(r, app);
}

bool addAppRule(ProcessCommandResult &r, const App &app, const QString &ruleName)
{
    RuleSetList ruleSet = app.ruleSet;

    if (!addAppRuleByName(r, ruleSet, ruleName))
        return false;

    return ControlCommandUtil::checkActionResult(
            r, confAppManager()->addAppsRule({ app.appId }, ruleSet.last()), "Cannot add the rule");
}

bool getAppRules(ProcessCommandResult &r, const App &app)
{
    // The client writes the text to the file
    r.errorMessage = confRuleManager()->ruleNamesByIds(app.ruleSet).join('\n');

    return true;
}

using AppActionFunc = bool (*)(ProcessCommandResult &r, App &app, const QVariantList &args);

// Sync with enum ProgAction, from ProgActionDel
inline constexpr AppActionFunc appActionFuncs[] = {
    // Delete
    [](ProcessCommandResult &r, App &app, const QVariantList & /*args*/) {
        return ControlCommandUtil::checkActionResult(
                r, confAppManager()->deleteApps({ app.appId }), "Cannot delete the program");
    },
    // Get
    [](ProcessCommandResult &r, App &app, const QVariantList & /*args*/) {
        return getAppFields(r, app);
    },
    // Set
    [](ProcessCommandResult &r, App &app, const QVariantList &args) {
        return setAppFields(r, app, args);
    },
    // Set Filters
    [](ProcessCommandResult &r, App &app, const QVariantList &args) {
        return setAppFilters(r, app, args.value(2).toString());
    },
    // Get Filters
    [](ProcessCommandResult &r, App &app, const QVariantList & /*args*/) {
        return getAppFilters(r, app);
    },
    // Set Rules
    [](ProcessCommandResult &r, App &app, const QVariantList &args) {
        return setAppRules(r, app, args.value(2).toString());
    },
    // Get Rules
    [](ProcessCommandResult &r, App &app, const QVariantList & /*args*/) {
        return getAppRules(r, app);
    },
    // Add Rule
    [](ProcessCommandResult &r, App &app, const QVariantList &args) {
        return addAppRule(r, app, args.value(2).toString());
    },
};

static_assert(std::size(appActionFuncs) == ProgActionAddRule - ProgActionDel + 1);

bool processCommandAppAction(
        ProcessCommandResult &r, const QVariantList &args, ProgAction progAction, bool report)
{
    App app;

    if (!loadAppByPath(r, app, argAppPath(args)))
        return false;

    if (report) {
        return reportCommandProgAction(r, app);
    }

    return appActionFuncs[progAction - ProgActionDel](r, app, args);
}

bool processCommandProgAction(
        ProcessCommandResult &r, const QVariantList &args, ProgAction progAction, bool report)
{
    // Report, Delete or the App's fields
    if (report || progAction >= ProgActionDel) {
        return processCommandAppAction(r, args, progAction, report);
    }

    const QString appPath = argAppPath(args);

    switch (progAction) {
    case ProgActionAdd: {
        return ControlCommandUtil::checkActionResult(r,
                windowManager()->showProgramEditForm(appPath), "Cannot show the program's window");
    }
    case ProgActionList: {
        return listApps(r, args);
    }
    default: // Allow, Block, Kill or Ask
        return ControlCommandUtil::checkActionResult(r,
                confAppManager()->addOrUpdateAppPath(appPath, appActionByProg(progAction)),
                "Cannot save the program");
    }
}

}

ControlCommandHelp ControlCommandProg::help() const
{
    return {
        .summary = "Manage the programs: their action, settings, filters and rules",
        .usages = { "prog list [alerted=0|1] [action=allow|block|kill|ask] [text=<text>]",
                "prog allow|block|kill|ask|add|del|report|get <app-path>",
                "prog set <app-path> <key>=<value>...", "prog add-rule <app-path> <rule-name>",
                "prog set-filters|get-filters|set-rules|get-rules <app-path> <file-path>" },
        .notes = { "alerted: the new programs, not reviewed by the user yet",
                "text: the words in the path, name or notes, or a regular expression after /",
                "<key>: as printed by prog get; the groups, zones, speed limits and proxy by their "
                "ids or unique names",
                "Read-only keys: the ids' names (proxyName, ruleNames, ...), alerted, id, "
                "interface, name, path, publisher, signStatus, signer, virusTotal",
                "<file-path> of set-filters and set-rules: - is the standard input",
                "The file of set-rules has a Rule's name per line", ControlCommandHelp::listNote },
    };
}

bool ControlCommandProg::checkArgs(const QVariantList &args, ProcessCommandResult &r) const
{
    bool report = false;
    const ProgAction progAction = progActionByText(args.value(0).toString(), report);

    const bool isValidAction = (progAction != ProgActionInvalid || report);
    if (!isValidAction || args.size() < progActionArgsCount(progAction)) {
        return setUsageResult(r);
    }

    if (isAppPathRequired(progAction) && argAppPath(args).isEmpty()) {
        return ControlCommandUtil::setErrorResult(
                r, Control::ErrorInvalidArgument, "<app-path> is empty");
    }

    return true;
}

bool ControlCommandProg::processCommand(const ProcessCommandArgs &p, ProcessCommandResult &r) const
{
    bool report = false;
    const ProgAction progAction = progActionByText(p.args.value(0).toString(), report);

    return processCommandProgAction(r, p.args, progAction, report);
}

bool ControlCommandProg::needsWindows(const QVariantList &args) const
{
    // The add action shows the program's edit form
    bool report = false;
    return progActionByText(args.value(0).toString(), report) == ProgActionAdd;
}

bool ControlCommandProg::isReadOnly(const QVariantList &args) const
{
    bool report = false;

    switch (progActionByText(args.value(0).toString(), report)) {
    case ProgActionList:
    case ProgActionGet:
    case ProgActionGetFilters:
    case ProgActionGetRules:
        return true;
    default:
        return report;
    }
}

bool ControlCommandProg::prepareClientArgs(QVariantList &args, ProcessCommandResult &r) const
{
    // The other actions find the already saved Program by its path as is
    if (isAppAction(clientProgAction(args))) {
        ControlCommandUtil::convertClientAppPathArg(args, 1);
        checkClientAppFile(r, argAppPath(args));
    }

    return ControlCommandBase::prepareClientArgs(args, r);
}

ControlCommandBase::ClientFileArg ControlCommandProg::clientFileArg(const QVariantList &args) const
{
    switch (clientProgAction(args)) {
    case ProgActionSetFilters:
    case ProgActionSetRules:
        return ClientFileRead;
    case ProgActionGetFilters:
    case ProgActionGetRules:
        return ClientFileWrite;
    default:
        return ClientFileNone;
    }
}

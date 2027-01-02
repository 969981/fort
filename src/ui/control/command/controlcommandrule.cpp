#include "controlcommandrule.h"

#include <conf/confrulemanager.h>
#include <conf/rule.h>
#include <fortglobal.h>
#include <util/net/actionrange.h>
#include <util/textmatcher.h>

#include "controlcommandutil.h"
#include "controlruletextutil.h"

using namespace Fort;

namespace {

inline constexpr QLatin1String textArgPrefix("text=", 5);

enum RuleAction : qint8 {
    RuleActionInvalid = -1,
    RuleActionOn = 0,
    RuleActionOff,
    RuleActionDel,
    RuleActionGet,
    RuleActionTest,
    RuleActionAdd,
    RuleActionSet,
    RuleActionSetText,
    RuleActionGetText,
    RuleActionList,
};

QStringList ruleActionNames()
{
    // Sync with enum RuleAction
    return { "on", "off", "del", "get", "test", "add", "set", "set-text", "get-text", "list" };
}

QStringList ruleTypeNames()
{
    // Sync with enum Rule::RuleType
    return { "app", "global-before", "global-after", "preset" };
}

RuleAction ruleActionByText(const QString &commandText, bool &report)
{
    report = (commandText == "report");

    return RuleAction(ruleActionNames().indexOf(commandText));
}

int ruleActionArgsCount(RuleAction ruleAction)
{
    if (ruleAction == RuleActionList)
        return 1;

    // The add and set actions have the <file-path> or the fields' arguments
    return (ruleAction >= RuleActionAdd) ? 3 : 2;
}

RuleAction clientRuleAction(const QVariantList &args)
{
    bool report = false;
    const RuleAction ruleAction = ruleActionByText(args.value(0).toString(), report);

    // The running instance reports the invalid arguments
    return (args.size() >= ruleActionArgsCount(ruleAction)) ? ruleAction : RuleActionInvalid;
}

bool hasRuleNameArg(RuleAction ruleAction)
{
    return ruleAction != RuleActionList && ruleAction != RuleActionTest;
}

QString argRuleName(const QVariantList &args)
{
    return args.value(1).toString();
}

// The add action's text is given on the command line instead of the <file-path>
bool hasTextArg(const QVariantList &args)
{
    return args.value(2).toString().startsWith(textArgPrefix);
}

QString argRuleText(const QVariantList &args)
{
    const QString text = args.value(2).toString();

    return hasTextArg(args) ? text.mid(textArgPrefix.size()) : text;
}

bool reportCommandRuleAction(ProcessCommandResult &r, const Rule &rule)
{
    const auto ruleAction = rule.enabled ? RuleActionOn : RuleActionOff;

    return ControlCommandUtil::setReportResult(r, ruleAction, ruleActionNames().value(ruleAction));
}

QString actionTypeName(quint8 actionTypeId)
{
    return ActionRange::actionTypeName(actionTypeId).toLower();
}

QVariantMap ruleFields(const Rule &rule)
{
    return {
        { "enabled", rule.enabled },
        { "trayMenu", rule.trayMenu },
        { "action", actionTypeName(rule.actionTypeId()) },
        { "exclusive", rule.exclusive },
        { "inlineZones", rule.inlineZones },
        { "terminate", rule.terminate },
        { "terminateAction", actionTypeName(rule.terminateActionTypeId()) },
        { "terminateAlert", rule.terminateAlert },
        { "logAllowedConn", rule.logAllowedConn },
        { "logBlockedConn", rule.logBlockedConn },
        { "periodEnabled", rule.periodEnabled },
        { "type", ruleTypeNames().value(rule.ruleType) },
        { "period", QVariant::fromValue(rule.periodId) },
        { "acceptZones", ControlCommandUtil::maskIds(rule.zones.accept_mask) },
        { "rejectZones", ControlCommandUtil::maskIds(rule.zones.reject_mask) },
        { "name", rule.ruleName },
        { "notes", rule.notes },
    };
}

void fillRuleFlags(Rule &rule, const QVariantMap &fields)
{
    rule.enabled = fields["enabled"].toBool();
    rule.trayMenu = fields["trayMenu"].toBool();
    rule.exclusive = fields["exclusive"].toBool();
    rule.inlineZones = fields["inlineZones"].toBool();
    rule.terminate = fields["terminate"].toBool();
    rule.terminateAlert = fields["terminateAlert"].toBool();
    rule.logAllowedConn = fields["logAllowedConn"].toBool();
    rule.logBlockedConn = fields["logBlockedConn"].toBool();
    rule.periodEnabled = fields["periodEnabled"].toBool();
}

void fillRuleIds(Rule &rule, const QVariantMap &fields)
{
    rule.periodId = fields["period"].toUInt();
    rule.zones.accept_mask = ControlCommandUtil::idsMask(fields["acceptZones"]);
    rule.zones.reject_mask = ControlCommandUtil::idsMask(fields["rejectZones"]);
}

// The field's action of the allowed ones, 0 - invalid
quint8 fieldActionTypeId(const QVariantMap &fields, const QString &key, quint8 actionTypesMask,
        ProcessCommandResult &r)
{
    const QString text = fields[key].toString();
    const quint8 actionTypeId = ActionRange::actionTypeIdByName(text) & actionTypesMask;

    if (actionTypeId == 0) {
        ControlCommandUtil::setErrorResult(
                r, Control::ErrorInvalidArgument, ControlCommandUtil::invalidValueText(key, text));
    }

    return actionTypeId;
}

bool fillRuleActions(ProcessCommandResult &r, Rule &rule, const QVariantMap &fields)
{
    constexpr quint8 actionTypesMask = FORT_RULE_FILTER_ACTION_ALLOW | FORT_RULE_FILTER_ACTION_BLOCK
            | FORT_RULE_FILTER_ACTION_ASK;
    constexpr quint8 terminateActionTypesMask = actionTypesMask | FORT_RULE_FILTER_ACTION_DROP;

    const quint8 actionTypeId = fieldActionTypeId(fields, "action", actionTypesMask, r);
    if (actionTypeId == 0)
        return false;

    const quint8 terminateActionTypeId =
            fieldActionTypeId(fields, "terminateAction", terminateActionTypesMask, r);
    if (terminateActionTypeId == 0)
        return false;

    rule.setActionTypeId(actionTypeId);
    rule.setTerminateActionTypeId(terminateActionTypeId);

    return true;
}

bool checkRuleNameUnused(ProcessCommandResult &r, const QString &ruleName)
{
    if (!confRuleManager()->getRulesByName(ruleName).isEmpty()) {
        return ControlCommandUtil::setErrorResult(r, Control::ErrorAlreadyExists,
                "Rule already exists: " + ruleName, "Change it: rule set or rule set-text");
    }

    return true;
}

bool fillRuleName(ProcessCommandResult &r, Rule &rule, const QString &ruleName)
{
    if (ruleName == rule.ruleName)
        return true;

    if (ruleName.isEmpty()) {
        return ControlCommandUtil::setErrorResult(r, Control::ErrorInvalidArgument,
                ControlCommandUtil::invalidValueText("name", ruleName));
    }

    if (!checkRuleNameUnused(r, ruleName))
        return false;

    rule.ruleName = ruleName;

    return true;
}

bool fillRuleType(ProcessCommandResult &r, Rule &rule, const QVariantMap &fields)
{
    const auto ruleType =
            Rule::RuleType(ControlCommandUtil::nameIndex(fields, "type", ruleTypeNames(), r));

    if (ruleType == Rule::RuleNone)
        return false;

    if (ruleType != rule.ruleType && confRuleManager()->isGlobalRulesCountExceeded(ruleType)) {
        return ControlCommandUtil::setErrorResult(
                r, Control::ErrorTooLarge, "Global rules count exceeded");
    }

    rule.ruleType = ruleType;

    return true;
}

// The fields to check
bool fillRuleChecked(ProcessCommandResult &r, Rule &rule, const QVariantMap &fields)
{
    if (!fillRuleActions(r, rule, fields))
        return false;

    if (!fillRuleType(r, rule, fields))
        return false;

    return fillRuleName(r, rule, fields["name"].toString());
}

bool saveRuleFields(ProcessCommandResult &r, Rule &rule, const QVariantMap &fields)
{
    if (!fillRuleChecked(r, rule, fields))
        return false;

    fillRuleFlags(rule, fields);
    fillRuleIds(rule, fields);

    rule.notes = fields["notes"].toString();

    return ControlCommandUtil::checkActionResult(
            r, confRuleManager()->addOrUpdateRule(rule), "Cannot save the rule");
}

// The JSON has also the text of many lines
QVariantMap ruleObject(const Rule &rule, bool isJson)
{
    QVariantMap fields = ruleFields(rule);
    fields.insert("id", QVariant::fromValue(rule.ruleId));

    if (isJson) {
        fields.insert("text", rule.ruleText);
    }

    return fields;
}

bool getRuleFields(ProcessCommandResult &r, const Rule &rule)
{
    return ControlCommandUtil::setObjectResult(r, ruleObject(rule, r.isJson));
}

bool listRules(ProcessCommandResult &r, const QVariantList &args)
{
    // The null one isn't filtered by
    QVariantMap fields = {
        { "text", ControlCommandUtil::nullField<QString>() },
    };

    if (!ControlCommandUtil::parseFieldArgs(args, 1, fields, r))
        return false;

    TextMatcher textMatcher;
    if (!ControlCommandUtil::parseTextFilter(r, fields, textMatcher))
        return false;

    const auto isMatched = [&](const Rule &rule) {
        return textMatcher.isMatched(rule.ruleName + '\n' + rule.notes);
    };

    return ControlCommandUtil::listObjects(
            r,
            [&](const auto &func) {
                return confRuleManager()->walkStoredRules(
                        [&](const Rule &rule) { return !isMatched(rule) || func(rule); });
            },
            [&](const Rule &rule) { return ruleObject(rule, r.isJson); });
}

bool addRule(ProcessCommandResult &r, const QVariantList &args)
{
    const QString ruleName = argRuleName(args);

    if (!checkRuleNameUnused(r, ruleName))
        return false;

    Rule rule;
    rule.ruleName = ruleName;
    rule.ruleText = argRuleText(args);

    if (!ControlRuleTextUtil::validateRuleText(r, rule.ruleText))
        return false;

    QVariantMap fields = ruleFields(rule);

    if (!ControlCommandUtil::parseFieldArgs(args, 3, fields, r))
        return false;

    if (!saveRuleFields(r, rule, fields))
        return false;

    return ControlCommandUtil::setIdResult(r, rule.ruleId);
}

bool setRule(ProcessCommandResult &r, Rule &rule, const QVariantList &args)
{
    QVariantMap fields = ruleFields(rule);
    fields.insert("text", rule.ruleText);

    if (!ControlCommandUtil::parseFieldArgs(args, 2, fields, r))
        return false;

    const QString ruleText = fields["text"].toString();
    if (ruleText != rule.ruleText && !ControlRuleTextUtil::validateRuleText(r, ruleText))
        return false;

    rule.ruleText = ruleText;

    return saveRuleFields(r, rule, fields);
}

bool setRuleText(ProcessCommandResult &r, const Rule &rule, const QString &ruleText)
{
    if (ruleText == rule.ruleText)
        return true;

    if (!ControlRuleTextUtil::validateRuleText(r, ruleText))
        return false;

    return ControlCommandUtil::checkActionResult(r,
            confRuleManager()->updateRuleText(rule.ruleId, ruleText),
            "Cannot save the rule's text");
}

bool getRuleText(ProcessCommandResult &r, const Rule &rule)
{
    // The client writes the text to the file
    r.errorMessage = rule.ruleText;

    return true;
}

bool processCommandRuleOfName(
        ProcessCommandResult &r, Rule &rule, const QVariantList &args, RuleAction ruleAction)
{
    switch (ruleAction) {
    case RuleActionDel: {
        return ControlCommandUtil::checkActionResult(
                r, confRuleManager()->deleteRule(rule.ruleId), "Cannot delete the rule");
    }
    case RuleActionGet: {
        return getRuleFields(r, rule);
    }
    case RuleActionSet: {
        return setRule(r, rule, args);
    }
    case RuleActionSetText: {
        return setRuleText(r, rule, args.value(2).toString());
    }
    case RuleActionGetText: {
        return getRuleText(r, rule);
    }
    default: // On or Off
        return ControlCommandUtil::checkActionResult(r,
                confRuleManager()->updateRuleEnabled(rule.ruleId, ruleAction == RuleActionOn),
                "Cannot switch the rule");
    }
}

bool processCommandRuleAction(
        ProcessCommandResult &r, const QVariantList &args, RuleAction ruleAction, bool report)
{
    switch (ruleAction) {
    case RuleActionTest: {
        // The client sends the file's text
        return ControlRuleTextUtil::validateRuleText(r, args.value(1).toString());
    }
    case RuleActionAdd: {
        return addRule(r, args);
    }
    case RuleActionList: {
        return listRules(r, args);
    }
    default:
        break;
    }

    Rule rule;

    if (!ControlCommandUtil::findRuleByName(argRuleName(args), rule, r))
        return false;

    if (report) {
        return reportCommandRuleAction(r, rule);
    }

    return processCommandRuleOfName(r, rule, args, ruleAction);
}

}

ControlCommandHelp ControlCommandRule::help() const
{
    return {
        .summary = "Manage the Rules: the named texts of filters",
        .usages = { "rule list [text=<text>]", "rule on|off|report|get|del <rule-name>",
                "rule test <file-path>",
                "rule add <rule-name> <file-path>|text=<text> [<key>=<value>...]",
                "rule set <rule-name> <key>=<value>...",
                "rule set-text|get-text <rule-name> <file-path>" },
        .notes = { "text of list: the words in the name or notes, or a regular expression after /",
                "test: check the file's rule text, nothing is saved",
                "<file-path> of test, add and set-text: - is the standard input",
                "text of add and set: the rule's text on one line, e.g. \"text=1.1.1.1:tcp(443)\"",
                "<key>: as printed by rule get, except id; the period by its id or unique name",
                ControlCommandHelp::listNote },
    };
}

bool ControlCommandRule::checkArgs(const QVariantList &args, ProcessCommandResult &r) const
{
    bool report = false;
    const RuleAction ruleAction = ruleActionByText(args.value(0).toString(), report);

    const bool isValidAction = (ruleAction != RuleActionInvalid || report);
    if (!isValidAction || args.size() < ruleActionArgsCount(ruleAction)) {
        return setUsageResult(r);
    }

    if (hasRuleNameArg(ruleAction) && argRuleName(args).isEmpty()) {
        return ControlCommandUtil::setErrorResult(
                r, Control::ErrorInvalidArgument, "<rule-name> is empty");
    }

    return true;
}

bool ControlCommandRule::processCommand(const ProcessCommandArgs &p, ProcessCommandResult &r) const
{
    bool report = false;
    const RuleAction ruleAction = ruleActionByText(p.args.value(0).toString(), report);

    return processCommandRuleAction(r, p.args, ruleAction, report);
}

bool ControlCommandRule::isReadOnly(const QVariantList &args) const
{
    bool report = false;

    switch (ruleActionByText(args.value(0).toString(), report)) {
    case RuleActionGet:
    case RuleActionTest:
    case RuleActionGetText:
    case RuleActionList:
        return true;
    default:
        return report;
    }
}

ControlCommandBase::ClientFileArg ControlCommandRule::clientFileArg(const QVariantList &args) const
{
    switch (clientRuleAction(args)) {
    case RuleActionAdd:
        return hasTextArg(args) ? ClientFileNone : ClientFileRead;
    case RuleActionTest:
    case RuleActionSetText:
        return ClientFileRead;
    case RuleActionGetText:
        return ClientFileWrite;
    default:
        return ClientFileNone;
    }
}

int ControlCommandRule::clientFileArgIndex(const QVariantList &args) const
{
    return (clientRuleAction(args) == RuleActionTest) ? 1 : 2;
}

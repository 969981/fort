#include "controlcommandexplain.h"

#include <conf/confrulemanager.h>
#include <conf/confzonemanager.h>
#include <conf/filtersimconn.h>
#include <fortglobal.h>
#include <model/connsearchmodel.h>
#include <util/apptranslator.h>

#include "controlcommandconn.h"
#include "controlcommandsimulate.h"
#include "controlcommandutil.h"
#include "controlfixutil.h"

using namespace Fort;

namespace {

// The connection's decision by the current conf
QVariantMap nowFields(const FilterSimConn &simConn)
{
    const FORT_CONF_META_CONN &conn = simConn.conn;

    const AppTranslator::SourceTextScope sourceTextScope;

    return {
        { "now", ControlCommandSimulate::resultName(simConn) },
        { "nowReasonText", simConn.reasonText() },
        { "nowRuleName", confRuleManager()->ruleNameById(conn.rule_id) },
        { "nowZoneName", confZoneManager()->zoneNameById(conn.act.zone_id) },
        { "hostDependent", simConn.hostDependent },
        { "profileDependent", simConn.profileDependent },
        { "fileUnknown", bool(conn.file_unknown) },
    };
}

// The blocked connection is allowed now, as far as it's known
const char *allowedNowHint(const FilterSimConn &simConn, bool isProfileGiven)
{
    if (simConn.profileDependent && !isProfileGiven) {
        return "It's allowed now in the public network profile, but the result changes in another "
               "one: repeat the command with the connection's \"profile=\"";
    }

    if (simConn.hostDependent) {
        return "It's allowed now without a host name, but the result depends on it: run "
               "\"simulate\" with \"host=\"";
    }

    return "Nothing to fix: it's allowed now, let the program try again";
}

// The logged connection may be blocked by the conf changed after it
QVariantMap fixFields(
        const ConnRow &connRow, const FilterSimConn &simConn, bool isProfileGiven, bool isJson)
{
    QVariantMap fields = ControlFixUtil::fixFields(simConn, isJson);

    if (connRow.blocked && simConn.result == DriverCommon::ConnFilterAllowed) {
        fields["hint"] = allowedNowHint(simConn, isProfileGiven);
    }

    return fields;
}

bool explainConn(const ProcessCommandArgs &p, ProcessCommandResult &r, const ConnRow &connRow,
        const QVariantMap &keyFields)
{
    FilterSimConn simConn;
    simConn.setConn(connRow);

    if (!ControlCommandSimulate::fillConnProfile(r, simConn, keyFields)
            || !ControlCommandSimulate::simulateConn(p, r, simConn))
        return false;

    QVariantMap fields = ControlCommandConn::connFields(connRow);
    fields.insert(nowFields(simConn));
    fields.insert(fixFields(connRow, simConn, /*isProfileGiven=*/p.args.size() > 1, r.isJson));

    return ControlCommandUtil::setObjectResult(r, fields);
}

}

ControlCommandHelp ControlCommandExplain::help() const
{
    return {
        .summary = "Show a logged connection and how it would be decided now, without changes",
        .usages = { "explain <conn-id> [profile=public|private|domain]" },
        .notes = { "<conn-id>: the id of \"conn list\", not of \"pending list\"",
                "profile: the network profile of Windows, which isn't logged; public by default",
                "now: allowed, blocked, ask or ignored, by nowReasonText, nowRuleName and "
                "nowZoneName",
                "profileDependent: the result changes in another network profile",
                ControlFixUtil::helpNote },
    };
}

bool ControlCommandExplain::checkArgs(const QVariantList &args, ProcessCommandResult &r) const
{
    if (args.isEmpty()) {
        return setUsageResult(r);
    }

    return true;
}

bool ControlCommandExplain::processCommand(
        const ProcessCommandArgs &p, ProcessCommandResult &r) const
{
    QVariantMap fields = { { "profile", QString("public") } };

    if (!ControlCommandUtil::parseFieldArgs(p.args, 1, fields, r))
        return false;

    ConnSearchModel model;

    const QString connIdText = p.args.constFirst().toString();
    const ConnRow connRow = ControlCommandConn::connRowById(model, connIdText.toLongLong());

    if (connRow.connId == 0) {
        return ControlCommandUtil::setErrorResult(r, Control::ErrorNotFound,
                "Connection not found: " + connIdText, "List them: conn list");
    }

    return explainConn(p, r, connRow, fields);
}

bool ControlCommandExplain::isReadOnly(const QVariantList & /*args*/) const
{
    return true;
}

#include "confmanagerrpc.h"

#include <sqlite/sqlitedb.h>

#include <conf/filtersimconn.h>
#include <conf/firewallconf.h>
#include <control/controlworker.h>
#include <fortglobal.h>
#include <fortsettings.h>
#include <rpc/rpcmanager.h>
#include <util/net/netutil.h>
#include <util/variantutil.h>

using namespace Fort;

namespace {

inline bool processConfManager_confChanged(ConfManager *confManager, const ProcessCommandArgs &p)
{
    if (auto cm = qobject_cast<ConfManagerRpc *>(confManager)) {
        cm->onConfChanged(p.args.value(0));
    }
    return true;
}

bool processConfManager_saveVariant(
        ConfManager *confManager, const ProcessCommandArgs &p, ProcessCommandResult & /*r*/)
{
    return confManager->saveVariant(p.args.value(0));
}

bool processConfManager_exportMasterBackup(
        ConfManager *confManager, const ProcessCommandArgs &p, ProcessCommandResult & /*r*/)
{
    return confManager->exportMasterBackup(p.args.value(0).toString());
}

bool processConfManager_importMasterBackup(
        ConfManager *confManager, const ProcessCommandArgs &p, ProcessCommandResult & /*r*/)
{
    return confManager->importMasterBackup(p.args.value(0).toString());
}

bool processConfManager_checkPassword(
        ConfManager *confManager, const ProcessCommandArgs &p, ProcessCommandResult &r)
{
    const bool ok =
            !settings()->hasPassword() || confManager->checkPassword(p.args.value(0).toString());

    if (ok) {
        p.worker->setIsClientValidated(true);
        p.worker->setPasswordHash(settings()->passwordHash());
    }

    // The tray process checks the password by the service
    if (!ok && !rpcManager()->errorMessage().isEmpty()) {
        r.args = { Control::CommandResultNone,
            "Cannot check the password: the service is not available" };
    }

    return ok;
}

bool processConfManager_simulateConn(
        ConfManager *confManager, const ProcessCommandArgs &p, ProcessCommandResult &r)
{
    FilterSimConn simConn = ConfManagerRpc::varListToSimConn(p.args);

    // Any user may connect to the service: the client's own flag isn't trusted
    simConn.limited |= !rpcManager()->checkClientValidated(p.worker);

    // The busy one is a result too: a failed call's args aren't returned
    if (!confManager->simulateConn(simConn) && !simConn.busy)
        return false;

    r.args = ConfManagerRpc::simConnToVarList(simConn);

    return true;
}

using processConfManager_func = bool (*)(
        ConfManager *confManager, const ProcessCommandArgs &p, ProcessCommandResult &r);

static const processConfManager_func processConfManager_funcList[] = {
    &processConfManager_saveVariant, // Rpc_ConfManager_saveVariant,
    &processConfManager_exportMasterBackup, // Rpc_ConfManager_exportMasterBackup,
    &processConfManager_importMasterBackup, // Rpc_ConfManager_importMasterBackup,
    &processConfManager_checkPassword, // Rpc_ConfManager_checkPassword,
    &processConfManager_simulateConn, // Rpc_ConfManager_simulateConn,
};

inline bool processConfManagerRpcResult(
        ConfManager *confManager, const ProcessCommandArgs &p, ProcessCommandResult &r)
{
    const processConfManager_func func =
            RpcManager::getProcessFunc(p.command, processConfManager_funcList,
                    Control::Rpc_ConfManager_saveVariant, Control::Rpc_ConfManager_simulateConn);

    return func ? func(confManager, p, r) : false;
}

}

ConfManagerRpc::ConfManagerRpc(const QString &filePath, QObject *parent) :
    ConfManager(filePath, parent, SqliteDb::OpenDefaultReadOnly)
{
}

bool ConfManagerRpc::saveConf(FirewallConf &conf, IniOptions &ini)
{
    const QVariant confVar = conf.toVariant(ini, /*onlyEdited=*/true);

    if (!saveVariant(confVar))
        return false;

    // Already applied by onConfChanged() & applySavedConf()
    conf.resetEdited();

    return true;
}

bool ConfManagerRpc::saveVariant(const QVariant &confVar)
{
    if (rpcManager()->callOnServer(Control::Rpc_ConfManager_saveVariant, { confVar }))
        return true;

    setErrorMessage(rpcManager()->errorMessage());
    return false;
}

bool ConfManagerRpc::exportMasterBackup(const QString &path)
{
    return rpcManager()->doOnServer(Control::Rpc_ConfManager_exportMasterBackup, { path },
            /*resArgs=*/nullptr, ControlWorker::backupWaitMsecs);
}

bool ConfManagerRpc::importMasterBackup(const QString &path)
{
    return rpcManager()->doOnServer(Control::Rpc_ConfManager_importMasterBackup, { path },
            /*resArgs=*/nullptr, ControlWorker::backupWaitMsecs);
}

bool ConfManagerRpc::checkPassword(const QString &password)
{
    return rpcManager()->doOnServer(Control::Rpc_ConfManager_checkPassword, { password });
}

bool ConfManagerRpc::simulateConn(FilterSimConn &simConn)
{
    QVariantList resArgs;

    if (!rpcManager()->doOnServer(
                Control::Rpc_ConfManager_simulateConn, simConnToVarList(simConn), &resArgs))
        return false;

    simConn = varListToSimConn(resArgs);

    return !simConn.busy;
}

void ConfManagerRpc::onConfChanged(const QVariant &confVar)
{
    settings()->clearCache(); // FirewallConf::IniEdited is handled here

    const uint editedFlags = FirewallConf::editedFlagsFromVariant(confVar);

    if ((editedFlags & FirewallConf::OptEdited) != 0) {
        // Reload from storage
        reload();
    } else {
        // Apply only flags
        conf().fromVariant(ini(), confVar, /*onlyEdited=*/true);

        applySavedConf(conf());
    }
}

QVariantList ConfManagerRpc::simConnToVarList(const FilterSimConn &simConn)
{
    const FORT_CONF_META_CONN &conn = simConn.conn;

    QVariantList subRuleIdsList;
    VariantUtil::vectorToList(simConn.subRuleIds(), subRuleIdsList);

    return { int(simConn.result), int(simConn.flagsReason), int(simConn.hostNameResult),
        simConn.limited, simConn.busy, simConn.hostDependent, simConn.profileDependent,
        simConn.fileChecked, VariantUtil::fromOptional(simConn.fileChanged),
        VariantUtil::fromOptional(simConn.fileUnverified),
        VariantUtil::fromOptional(simConn.publisherId), bool(simConn.file.changed),
        bool(simConn.file.unverified), simConn.file.publisher_id, simConn.rejectedAppId,
        bool(conn.inbound), bool(conn.isIPv6), int(conn.profile_id), bool(conn.is_loopback),
        bool(conn.is_local_net), bool(conn.is_fort_service), bool(conn.file_unknown),
        bool(conn.proxied), conn.proxy_id, conn.ip_proto, conn.local_port, conn.remote_port,
        NetUtil::ip6ToArrayView(conn.local_ip.v6).toByteArray(),
        NetUtil::ip6ToArrayView(conn.remote_ip.v6).toByteArray(), conn.reason, conn.rule_id,
        subRuleIdsList, bool(conn.act.terminated), conn.act.zone_id, conn.app.data.app_id,
        bool(conn.app.data.flags.found), simConn.appPath, simConn.inheritAppPath,
        simConn.hostName };
}

FilterSimConn ConfManagerRpc::varListToSimConn(const QVariantList &v)
{
    int i = 0;

    FilterSimConn simConn;
    simConn.result = DriverCommon::ConnFilterResult(v.value(i++).toInt());
    simConn.flagsReason = DriverCommon::ConnFlagsReason(v.value(i++).toInt());
    simConn.hostNameResult = FilterSimConn::HostNameResult(v.value(i++).toInt());
    simConn.limited = v.value(i++).toBool();
    simConn.busy = v.value(i++).toBool();
    simConn.hostDependent = v.value(i++).toBool();
    simConn.profileDependent = v.value(i++).toBool();
    simConn.fileChecked = v.value(i++).toBool();
    simConn.fileChanged = VariantUtil::toOptional<bool>(v.value(i++));
    simConn.fileUnverified = VariantUtil::toOptional<bool>(v.value(i++));
    simConn.publisherId = VariantUtil::toOptional<quint16>(v.value(i++));
    simConn.file.changed = v.value(i++).toBool();
    simConn.file.unverified = v.value(i++).toBool();
    simConn.file.publisher_id = v.value(i++).toUInt();
    simConn.rejectedAppId = v.value(i++).toUInt();

    FORT_CONF_META_CONN &conn = simConn.conn;
    conn.inbound = v.value(i++).toBool();
    conn.isIPv6 = v.value(i++).toBool();
    conn.profile_id = v.value(i++).toUInt();
    conn.is_loopback = v.value(i++).toBool();
    conn.is_local_net = v.value(i++).toBool();
    conn.is_fort_service = v.value(i++).toBool();
    conn.file_unknown = v.value(i++).toBool();
    conn.proxied = v.value(i++).toBool();
    conn.proxy_id = v.value(i++).toUInt();
    conn.ip_proto = v.value(i++).toUInt();
    conn.local_port = v.value(i++).toUInt();
    conn.remote_port = v.value(i++).toUInt();
    conn.local_ip.v6 = NetUtil::arrayViewToIp6(v.value(i++).toByteArray());
    conn.remote_ip.v6 = NetUtil::arrayViewToIp6(v.value(i++).toByteArray());
    conn.reason = v.value(i++).toUInt();
    conn.rule_id = v.value(i++).toUInt();

    RuleSetList subRuleIds;
    VariantUtil::listToVector(v.value(i++).toList(), subRuleIds);
    simConn.setSubRuleIds(subRuleIds);

    conn.act.terminated = v.value(i++).toBool();
    conn.act.zone_id = v.value(i++).toUInt();
    conn.app.data.app_id = v.value(i++).toUInt();
    conn.app.data.flags.found = v.value(i++).toBool();

    simConn.appPath = v.value(i++).toString();
    simConn.inheritAppPath = v.value(i++).toString();
    simConn.hostName = v.value(i++).toString();

    return simConn;
}

bool ConfManagerRpc::processServerCommand(const ProcessCommandArgs &p, ProcessCommandResult &r)
{
    auto confManager = Fort::confManager();

    switch (p.command) {
    case Control::Rpc_ConfManager_confChanged: {
        return processConfManager_confChanged(confManager, p);
    }
    case Control::Rpc_ConfManager_imported: {
        emit confManager->imported();
        return true;
    }
    default: {
        r.ok = processConfManagerRpcResult(confManager, p, r);
        r.isSendResult = true;
        return true;
    }
    }
}

void ConfManagerRpc::setupServerSignals(RpcManager *rpcManager)
{
    auto confManager = Fort::confManager();

    connect(confManager, &ConfManager::confChanged, rpcManager,
            [=](bool onlyFlags, uint editedFlags) {
                const QVariant confVar =
                        Fort::confManager()->toPatchVariant(Fort::ini(), onlyFlags, editedFlags);
                rpcManager->invokeOnClients(Control::Rpc_ConfManager_confChanged, { confVar });
            });
    connect(confManager, &ConfManager::imported, rpcManager,
            [=] { rpcManager->invokeOnClients(Control::Rpc_ConfManager_imported); });
}

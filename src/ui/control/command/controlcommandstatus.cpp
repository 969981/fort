#include "controlcommandstatus.h"

#include <fort_version.h>

#include <conf/confappmanager.h>
#include <conf/confscenariomanager.h>
#include <conf/firewallconf.h>
#include <conf/scenario.h>
#include <control/controlworker.h>
#include <driver/drivermanager.h>
#include <fortglobal.h>
#include <fortsettings.h>
#include <rpc/rpcmanager.h>
#include <stat/pendingconnmanager.h>
#include <util/apptranslator.h>

#include "controlcommandutil.h"
#include "controlobjectutil.h"

using namespace Fort;

namespace {

QString cmdLineModeName(Control::CmdLineMode cmdLineMode)
{
    // Sync with enum Control::CmdLineMode
    static const QStringList names = { "full", "confirmed", "read-only", "disabled" };

    return names.value(cmdLineMode);
}

QString driverErrorText()
{
    const AppTranslator::SourceTextScope sourceTextScope;

    const auto driverManager = Fort::driverManager();

    if (driverManager->isDeviceError()) {
        return driverManager->errorMessage();
    }

    return driverManager->isDeviceOpened() ? QString() : QString("The driver isn't installed");
}

// The tray process works by the service, when it's installed
QString serviceStateName()
{
    if (!settings()->hasService())
        return "none";

    const bool isRunning = settings()->isService() || rpcManager()->client()->isConnected();

    return isRunning ? "running" : "disconnected";
}

QString activeScenarioName()
{
    Scenario scenario;

    return confScenarioManager()->loadScenarioById(scenario, conf().scenarioId())
            ? ControlObjectUtil::scenarioName(scenario)
            : QString();
}

}

ControlCommandHelp ControlCommandStatus::help() const
{
    return {
        .summary = "Show the firewall's state",
        .usages = { "status" },
    };
}

bool ControlCommandStatus::checkArgs(const QVariantList &args, ProcessCommandResult &r) const
{
    if (!args.isEmpty()) {
        return setUsageResult(r);
    }

    return true;
}

bool ControlCommandStatus::processCommand(
        const ProcessCommandArgs & /*p*/, ProcessCommandResult &r) const
{
    const FirewallConf &conf = Fort::conf();

    return ControlCommandUtil::setObjectResult(r,
            {
                    { "version", APP_VERSION_STR },
                    { "filter", conf.filterEnabled() },
                    { "filterMode",
                            ControlCommandUtil::filterModeNames().value(conf.filterMode()) },
                    { "block",
                            ControlCommandUtil::blockTrafficNames().value(
                                    conf.blockTrafficIndex()) },
                    { "driver", driverManager()->isDeviceOpened() },
                    { "driverError", driverErrorText() },
                    { "service", serviceStateName() },
                    { "scenario", activeScenarioName() },
                    { "cmdLineMode", cmdLineModeName(r.cmdLineMode) },
                    { "hasPassword", settings()->hasPassword() },
                    { "alertedPrograms", confAppManager()->alertedAppIds().size() },
                    { "pendingConns", pendingConnManager()->connsCount() },
            });
}

bool ControlCommandStatus::isReadOnly(const QVariantList & /*args*/) const
{
    return true;
}

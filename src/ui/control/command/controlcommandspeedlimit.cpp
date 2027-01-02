#include "controlcommandspeedlimit.h"

#include <conf/confspeedlimitmanager.h>
#include <conf/speedlimit.h>
#include <fortglobal.h>

#include "controlcommandutil.h"

using namespace Fort;

namespace {

QVariantMap speedLimitObject(const SpeedLimit &limit)
{
    return {
        { "enabled", bool(limit.enabled) },
        { "inbound", bool(limit.inbound) },
        { "periodEnabled", bool(limit.periodEnabled) },
        { "id", int(limit.limitId) },
        { "period", int(limit.periodId) },
        { "packetLoss", double(limit.packetLoss) / 100.0 },
        { "latency", limit.latency },
        { "kbps", limit.kbps },
        { "bufferSize", limit.bufferSize },
        { "name", limit.name },
        { "notes", limit.notes },
    };
}

}

ControlCommandHelp ControlCommandSpeedLimit::help() const
{
    return {
        .summary = "List the Speed Limits",
        .usages = { "speed-limit list" },
        .notes = { "inbound: 1 - of the received traffic, 0 - of the sent one",
                "kbps: kilobits per second, latency: milliseconds, packetLoss: percent, "
                "bufferSize: bytes",
                "The Speed Limits work only when speedLimiterEnabled of conf get is 1",
                ControlCommandHelp::listNote },
    };
}

bool ControlCommandSpeedLimit::processCommand(
        const ProcessCommandArgs &p, ProcessCommandResult &r) const
{
    return ControlCommandUtil::listObjects(
            r, p.args,
            [](const auto &func) { return confSpeedLimitManager()->walkSpeedLimits(func); },
            speedLimitObject);
}

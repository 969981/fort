#include "controlcommandinterface.h"

#include <conf/bind.h>
#include <conf/confbindmanager.h>
#include <fortglobal.h>

#include "controlcommandutil.h"

using namespace Fort;

namespace {

QVariantMap interfaceObject(const Bind &bind)
{
    auto bindManager = confBindManager();

    return {
        { "bindUdp", bind.bindUdp },
        { "id", int(bind.bindId) },
        { "name", bind.name },
        { "adapter", bind.adapterGuid },
        { "adapterName", bindManager->adapterByGuid(bind.adapterGuid).name },
        { "ip4", bindManager->driverIp4Text(bind.bindId) },
        { "ip6", bindManager->driverIp6Text(bind.bindId) },
    };
}

}

ControlCommandHelp ControlCommandInterface::help() const
{
    return {
        .summary = "List the network interfaces to bind the programs to",
        .usages = { "interface list" },
        .notes = { "adapter, adapterName: the system's interface, without the name when it's "
                   "missing",
                "ip4, ip6: its addresses in use now, empty when none",
                "bindUdp: 1 - UDP is bound too, 0 - UDP is blocked", ControlCommandHelp::listNote },
    };
}

bool ControlCommandInterface::processCommand(
        const ProcessCommandArgs &p, ProcessCommandResult &r) const
{
    return ControlCommandUtil::listObjects(
            r, p.args, [](const auto &func) { return confBindManager()->walkBinds(func); },
            interfaceObject);
}

#include "controlcommandpublisher.h"

#include <conf/confpublishermanager.h>
#include <conf/publisher.h>
#include <fortglobal.h>

#include "controlcommandutil.h"

using namespace Fort;

namespace {

QVariantMap trustedPublisherObject(const Publisher &publisher, bool enabled)
{
    return {
        { "enabled", enabled },
        { "id", int(publisher.publisherId) },
        { "name", confPublisherManager()->publisherText(publisher) },
        { "signer", publisher.signer },
        { "roots", QVariantList(publisher.roots.begin(), publisher.roots.end()) },
    };
}

}

ControlCommandHelp ControlCommandPublisher::help() const
{
    return {
        .summary = "List the trusted publishers",
        .usages = { "publisher list" },
        .notes = { "enabled: 0 - the publisher isn't trusted now",
                "roots: the SHA-1 thumbprints of the allowed root certificates",
                "A publisher of prog list, which isn't trusted, isn't listed",
                ControlCommandHelp::listNote },
    };
}

bool ControlCommandPublisher::processCommand(
        const ProcessCommandArgs &p, ProcessCommandResult &r) const
{
    return ControlCommandUtil::listObjects(
            r, p.args,
            [](const auto &func) { return confPublisherManager()->walkTrustedPublisherRows(func); },
            trustedPublisherObject);
}

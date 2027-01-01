#include "controlcommandlist.h"

bool ControlCommandList::checkArgs(const QVariantList &args, ProcessCommandResult &r) const
{
    return args.value(0).toString() == "list" || setUsageResult(r);
}

bool ControlCommandList::isReadOnly(const QVariantList & /*args*/) const
{
    return true;
}

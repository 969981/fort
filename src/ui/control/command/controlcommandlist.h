#ifndef CONTROLCOMMANDLIST_H
#define CONTROLCOMMANDLIST_H

#include "controlcommandbase.h"

// The command with the "list" action only
class ControlCommandList : public ControlCommandBase
{
public:
    bool checkArgs(const QVariantList &args, ProcessCommandResult &r) const override;
    bool isReadOnly(const QVariantList &args) const override;
};

#endif // CONTROLCOMMANDLIST_H

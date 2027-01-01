#ifndef CONTROLCOMMANDSTATUS_H
#define CONTROLCOMMANDSTATUS_H

#include "controlcommandbase.h"

class ControlCommandStatus : public ControlCommandBase
{
public:
    ControlCommandHelp help() const override;
    bool needsArgs() const override { return false; }
    bool checkArgs(const QVariantList &args, ProcessCommandResult &r) const override;
    bool processCommand(const ProcessCommandArgs &p, ProcessCommandResult &r) const override;
    bool isReadOnly(const QVariantList &args) const override;
};

#endif // CONTROLCOMMANDSTATUS_H

#ifndef CONTROLCOMMANDSPEEDLIMIT_H
#define CONTROLCOMMANDSPEEDLIMIT_H

#include "controlcommandlist.h"

class ControlCommandSpeedLimit : public ControlCommandList
{
public:
    ControlCommandHelp help() const override;
    bool processCommand(const ProcessCommandArgs &p, ProcessCommandResult &r) const override;
};

#endif // CONTROLCOMMANDSPEEDLIMIT_H

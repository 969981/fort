#ifndef CONTROLCOMMANDINTERFACE_H
#define CONTROLCOMMANDINTERFACE_H

#include "controlcommandlist.h"

class ControlCommandInterface : public ControlCommandList
{
public:
    ControlCommandHelp help() const override;
    bool processCommand(const ProcessCommandArgs &p, ProcessCommandResult &r) const override;
};

#endif // CONTROLCOMMANDINTERFACE_H

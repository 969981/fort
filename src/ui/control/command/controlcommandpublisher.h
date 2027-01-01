#ifndef CONTROLCOMMANDPUBLISHER_H
#define CONTROLCOMMANDPUBLISHER_H

#include "controlcommandlist.h"

class ControlCommandPublisher : public ControlCommandList
{
public:
    ControlCommandHelp help() const override;
    bool processCommand(const ProcessCommandArgs &p, ProcessCommandResult &r) const override;
};

#endif // CONTROLCOMMANDPUBLISHER_H

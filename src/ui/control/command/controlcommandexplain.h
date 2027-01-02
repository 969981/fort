#ifndef CONTROLCOMMANDEXPLAIN_H
#define CONTROLCOMMANDEXPLAIN_H

#include "controlcommandbase.h"

class ControlCommandExplain : public ControlCommandBase
{
public:
    ControlCommandHelp help() const override;
    bool checkArgs(const QVariantList &args, ProcessCommandResult &r) const override;
    bool processCommand(const ProcessCommandArgs &p, ProcessCommandResult &r) const override;
    bool isReadOnly(const QVariantList &args) const override;
};

#endif // CONTROLCOMMANDEXPLAIN_H

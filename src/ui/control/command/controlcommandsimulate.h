#ifndef CONTROLCOMMANDSIMULATE_H
#define CONTROLCOMMANDSIMULATE_H

#include "controlcommandbase.h"

struct FilterSimConn;

class ControlCommandSimulate : public ControlCommandBase
{
public:
    ControlCommandHelp help() const override;
    bool checkArgs(const QVariantList &args, ProcessCommandResult &r) const override;
    bool processCommand(const ProcessCommandArgs &p, ProcessCommandResult &r) const override;
    bool isReadOnly(const QVariantList &args) const override;

    // Set the network profile by the "profile" field
    static bool fillConnProfile(
            ProcessCommandResult &r, FilterSimConn &simConn, const QVariantMap &fields);

    static bool simulateConn(
            const ProcessCommandArgs &p, ProcessCommandResult &r, FilterSimConn &simConn);

    static QString resultName(const FilterSimConn &simConn);

protected:
    bool prepareClientArgs(QVariantList &args, ProcessCommandResult &r) const override;
};

#endif // CONTROLCOMMANDSIMULATE_H

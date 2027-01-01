#ifndef CONTROLCOMMANDCONN_H
#define CONTROLCOMMANDCONN_H

#include <memory>

#include "controlcommandlist.h"

class AppConnSearchModel;
class ConnSearchModel;
struct ConnRow;

class ControlCommandConn : public ControlCommandList
{
public:
    ControlCommandHelp help() const override;
    bool processCommand(const ProcessCommandArgs &p, ProcessCommandResult &r) const override;
    int resultWaitMsecs(const QVariantList &args) const override;

    // The program's connections' model, of all programs for the empty path
    template<class Model, class AppModel>
    static std::unique_ptr<ConnSearchModel> createConnModel(const QString &appPath)
    {
        if (appPath.isEmpty())
            return std::make_unique<Model>();

        auto model = std::make_unique<AppModel>();
        setModelApp(*model, appPath);

        return model;
    }

    // The list's optional <app-path>, empty for all programs, and the index of the keys after it
    static QString listAppPath(const QVariantList &args, int &keysIndex);

    // The model's connection, its id is 0 when not found
    static ConnRow connRowById(ConnSearchModel &model, qint64 connId);

    static QVariantMap connFields(const ConnRow &connRow);

    // The result of the connections' list
    static bool setConnsResult(ProcessCommandResult &r, const QVector<ConnRow> &connRows);

private:
    static void setModelApp(AppConnSearchModel &model, const QString &appPath);
};

#endif // CONTROLCOMMANDCONN_H

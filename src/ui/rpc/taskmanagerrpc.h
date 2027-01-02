#ifndef TASKMANAGERRPC_H
#define TASKMANAGERRPC_H

#include <control/control_types.h>
#include <task/taskmanager.h>

class RpcManager;

class TaskManagerRpc : public TaskManager
{
    Q_OBJECT

public:
    explicit TaskManagerRpc(QObject *parent = nullptr);

    void updateState(quint32 runningMask);

    void onTaskStarted(qint8 taskType);
    void onTaskFinished(qint8 taskType);

    static QVariantList updateState_args();

    static bool processInitClient(ControlWorker *w);
    static bool processServerCommand(const ProcessCommandArgs &p, ProcessCommandResult &r);

    static void setupServerSignals(RpcManager *rpcManager);
    static void setupClientSignals(RpcManager *rpcManager);

public slots:
    void runTask(qint8 taskType) override;
    void abortTask(qint8 taskType) override;

    void runZonesTask(quint32 zonesMask) override;

protected slots:
    void runExpiredTasks() override { }

protected:
    void initializeTasks() override { }

    void setupTimer(int /*secs*/) override { }

    void setupConfImport(ConfManager * /*confManager*/) override { }
};

#endif // TASKMANAGERRPC_H

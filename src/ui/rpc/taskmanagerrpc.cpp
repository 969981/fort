#include "taskmanagerrpc.h"

#include <control/controlworker.h>
#include <fortglobal.h>
#include <rpc/rpcmanager.h>
#include <task/taskinfo.h>

using namespace Fort;

namespace {

bool processTaskManager_appVersionUpdated(
        TaskManager *taskManager, const ProcessCommandArgs & /*p*/)
{
    emit taskManager->appVersionUpdated();
    return true;
}

bool processTaskManager_appVersionDownloaded(TaskManager *taskManager, const ProcessCommandArgs &p)
{
    emit taskManager->appVersionDownloaded(p.args[0].toString());
    return true;
}

bool processTaskManager_zonesDownloaded(TaskManager *taskManager, const ProcessCommandArgs &p)
{
    emit taskManager->zonesDownloaded(p.args[0].toStringList());
    return true;
}

using processTaskManagerSignal_func = bool (*)(
        TaskManager *taskManager, const ProcessCommandArgs &p);

static const processTaskManagerSignal_func processTaskManagerSignal_funcList[] = {
    &processTaskManager_appVersionUpdated, // Rpc_TaskManager_appVersionUpdated,
    &processTaskManager_appVersionDownloaded, // Rpc_TaskManager_appVersionDownloaded,
    &processTaskManager_zonesDownloaded, // Rpc_TaskManager_zonesDownloaded,
};

inline bool processTaskManagerRpcSignal(TaskManager *taskManager, const ProcessCommandArgs &p)
{
    const processTaskManagerSignal_func func = RpcManager::getProcessFunc(p.command,
            processTaskManagerSignal_funcList, Control::Rpc_TaskManager_appVersionUpdated,
            Control::Rpc_TaskManager_zonesDownloaded);

    return func ? func(taskManager, p) : false;
}

inline bool processTaskManager_runTask(TaskManager *taskManager, const ProcessCommandArgs &p)
{
    taskManager->runTask(p.args.value(0).toInt());
    return true;
}

inline bool processTaskManager_abortTask(TaskManager *taskManager, const ProcessCommandArgs &p)
{
    taskManager->abortTask(p.args.value(0).toInt());
    return true;
}

inline bool processTaskManager_runZonesTask(TaskManager *taskManager, const ProcessCommandArgs &p)
{
    taskManager->runZonesTask(p.args.value(0).toUInt());
    return true;
}

inline bool processTaskManager_updateState(TaskManager *taskManager, const ProcessCommandArgs &p)
{
    if (auto tm = qobject_cast<TaskManagerRpc *>(taskManager)) {
        tm->updateState(p.args.value(0).toUInt());
    }
    return true;
}

inline bool processTaskManagerRpcResult(TaskManager *taskManager, const ProcessCommandArgs &p)
{
    switch (p.command) {
    case Control::Rpc_TaskManager_runTask: {
        return processTaskManager_runTask(taskManager, p);
    }
    case Control::Rpc_TaskManager_abortTask: {
        return processTaskManager_abortTask(taskManager, p);
    }
    case Control::Rpc_TaskManager_runZonesTask: {
        return processTaskManager_runZonesTask(taskManager, p);
    }
    case Control::Rpc_TaskManager_updateState: {
        return processTaskManager_updateState(taskManager, p);
    }
    default:
        return false;
    }
}

inline quint32 taskBit(const TaskInfo *taskInfo)
{
    return quint32(1) << taskInfo->type();
}

}

TaskManagerRpc::TaskManagerRpc(QObject *parent) : TaskManager(parent) { }

void TaskManagerRpc::updateState(quint32 runningMask)
{
    for (TaskInfo *taskInfo : taskInfoList()) {
        const bool running = (runningMask & taskBit(taskInfo)) != 0;
        if (taskInfo->running() == running)
            continue;

        taskInfo->setRunning(running);

        if (running) {
            emit taskStarted(taskInfo->type());
        } else {
            loadSettings();

            emit taskFinished(taskInfo->type());
        }
    }
}

void TaskManagerRpc::runTask(qint8 taskType)
{
    rpcManager()->invokeOnServer(Control::Rpc_TaskManager_runTask, { taskType });
}

void TaskManagerRpc::abortTask(qint8 taskType)
{
    rpcManager()->invokeOnServer(Control::Rpc_TaskManager_abortTask, { taskType });
}

void TaskManagerRpc::runZonesTask(quint32 zonesMask)
{
    rpcManager()->invokeOnServer(Control::Rpc_TaskManager_runZonesTask, { zonesMask });
}

QVariantList TaskManagerRpc::updateState_args()
{
    quint32 runningMask = 0;

    for (const TaskInfo *taskInfo : Fort::taskManager()->taskInfoList()) {
        if (taskInfo->running()) {
            runningMask |= taskBit(taskInfo);
        }
    }

    return { runningMask };
}

bool TaskManagerRpc::processInitClient(ControlWorker *w)
{
    return w->sendCommand(Control::Rpc_TaskManager_updateState, updateState_args());
}

bool TaskManagerRpc::processServerCommand(const ProcessCommandArgs &p, ProcessCommandResult & /*r*/)
{
    auto taskManager = Fort::taskManager();

    switch (p.command) {
    case Control::Rpc_TaskManager_appVersionUpdated:
    case Control::Rpc_TaskManager_appVersionDownloaded:
    case Control::Rpc_TaskManager_zonesDownloaded: {
        return processTaskManagerRpcSignal(taskManager, p);
    }
    default:
        return processTaskManagerRpcResult(taskManager, p);
    }
}

void TaskManagerRpc::setupServerSignals(RpcManager *rpcManager)
{
    auto taskManager = Fort::taskManager();

    const auto updateClientStates = [=] {
        rpcManager->invokeOnClients(Control::Rpc_TaskManager_updateState, updateState_args());
    };

    connect(taskManager, &TaskManager::taskStarted, rpcManager, updateClientStates);
    connect(taskManager, &TaskManager::taskFinished, rpcManager, updateClientStates);

    connect(taskManager, &TaskManager::appVersionUpdated, rpcManager,
            [=] { rpcManager->invokeOnClients(Control::Rpc_TaskManager_appVersionUpdated); });
    connect(taskManager, &TaskManager::appVersionDownloaded, rpcManager,
            [=](const QString &version) {
                rpcManager->invokeOnClients(
                        Control::Rpc_TaskManager_appVersionDownloaded, { version });
            });
    connect(taskManager, &TaskManager::zonesDownloaded, rpcManager,
            [=](const QStringList &zoneNames) {
                rpcManager->invokeOnClients(
                        Control::Rpc_TaskManager_zonesDownloaded, { zoneNames });
            });
}

void TaskManagerRpc::setupClientSignals(RpcManager *rpcManager)
{
    auto taskManager = qobject_cast<TaskManagerRpc *>(Fort::taskManager());

    // The connected service sends its running tasks
    connect(rpcManager->client(), &ControlWorker::disconnected, taskManager,
            [=] { taskManager->updateState(/*runningMask=*/0); });
}

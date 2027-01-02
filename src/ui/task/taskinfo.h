#ifndef TASKINFO_H
#define TASKINFO_H

#include <QDateTime>
#include <QObject>

#include <util/classhelpers.h>

#include "taskeditinfo.h"

class TaskManager;
class TaskWorker;

class TaskInfo : public QObject
{
    Q_OBJECT

public:
    enum TaskType : qint8 {
        TypeNone = -1,
        UpdateChecker = 0,
        ZoneDownloader,
        AppPurger,
        CountryDownloader,
    };
    Q_ENUM(TaskType)

    explicit TaskInfo(TaskInfo::TaskType type, TaskManager &taskManager);
    ~TaskInfo() override;
    CLASS_DELETE_COPY_MOVE(TaskInfo)

    TaskManager *taskManager() const;

    QString name() const { return typeToString(type()); }

    bool enabled() const { return m_editInfo.enabled(); }
    void setEnabled(bool v) { m_editInfo.setEnabled(v); }

    bool runOnStartup() const { return m_editInfo.runOnStartup(); }
    void setRunOnStartup(bool v) { m_editInfo.setRunOnStartup(v); }

    bool delayStartup() const { return m_editInfo.delayStartup(); }
    void setDelayStartup(bool v) { m_editInfo.setDelayStartup(v); }

    bool aborted() const { return m_aborted; }

    bool running() const { return m_running; }
    void setRunning(bool v) { m_running = v; }

    QString title() const;
    static QString title(TaskType type);

    TaskInfo::TaskType type() const { return m_type; }
    void setType(TaskInfo::TaskType v) { m_type = v; }

    qint64 id() const { return m_id; }
    void setId(qint64 id) { m_id = id; }

    int maxRetries() const { return m_editInfo.maxRetries(); }
    void setMaxRetries(int v) { m_editInfo.setMaxRetries(v); }

    int retrySeconds() const { return m_editInfo.retrySeconds(); }
    void setRetrySeconds(int v) { m_editInfo.setRetrySeconds(v); }

    int intervalMinutes() const { return m_editInfo.intervalMinutes(); }
    void setIntervalMinutes(int v) { m_editInfo.setIntervalMinutes(v); }

    QDateTime lastRun() const { return m_lastRun; }
    void setLastRun(const QDateTime &v) { m_lastRun = v; }

    QDateTime lastSuccess() const { return m_lastSuccess; }
    void setLastSuccess(const QDateTime &v) { m_lastSuccess = v; }

    virtual QByteArray data() const { return QByteArray(); }
    virtual void setData(const QByteArray &data) { Q_UNUSED(data); }

    // Of the last run: empty on its success
    virtual QString lastErrorText() const { return {}; }

    TaskWorker *taskWorker() const { return m_taskWorker; }
    void setTaskWorker(TaskWorker *v) { m_taskWorker = v; }

    // Whether the failed run is to be retried, unless the interval's run is earlier
    bool hasFailedRun() const { return m_failedCount > 0; }

    const TaskEditInfo &editInfo() const { return m_editInfo; }
    void edit(const TaskEditInfo &task) { m_editInfo = task; }

    static TaskEditInfo defaultEditInfo(TaskType type);

    qint64 secondsToRun(const QDateTime &now, bool isFirstRun);

    virtual void initialize() { }

    static QString typeToString(TaskInfo::TaskType type);
    static TaskInfo::TaskType stringToType(const QString &name);

signals:
    void workStarted();
    void workFinished(bool success);

public slots:
    virtual void run();
    // The run planned by secondsToRun()
    void runPlanned();
    // The planned retry of the failed run
    virtual void runRetry() { run(); }
    void abortTask();

    virtual void processResult(bool success) = 0;

protected slots:
    virtual void setupTaskWorker();
    virtual void runTaskWorker();

    virtual void handleFinished(bool success);

protected:
    void finishRun(bool success);

    // Whether the next run is planned apart from the interval: a retry or the delayed startup
    bool hasPlannedRun() const { return !m_plannedRun.isNull(); }

    // Plans the retry of the failed run, or finishes the retries
    void planRetry(bool success);

private:
    // The next run by the interval: invalid before the first run
    QDateTime intervalRun() const { return lastRun().addSecs(intervalMinutes() * 60); }

    // The failed run's retry doesn't delay the interval's run, unlike the delayed startup
    bool isIntervalRunNext() const;

    TaskWorker *createWorker();

private:
    bool m_running : 1 = false;
    bool m_aborted : 1 = false; // transient

    TaskType m_type = TypeNone;

    quint8 m_failedCount = 0; // transient

    TaskEditInfo m_editInfo;

    qint64 m_id = 0;

    QDateTime m_lastRun;
    QDateTime m_lastSuccess;

    QDateTime m_plannedRun; // transient

    TaskWorker *m_taskWorker = nullptr;
};

#endif // TASKINFO_H

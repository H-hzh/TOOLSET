#ifndef COPYWORKER_H
#define COPYWORKER_H

#include <QObject>
#include <QMutex>
#include <QWaitCondition>

#include "../common/pathutils.h"
#include "copyplan.h"

class CopyWorker : public QObject
{
    Q_OBJECT

public:
    explicit CopyWorker(const CopyPlan &plan, QObject *parent = nullptr);

public slots:
    void process();
    void requestPause(bool paused);
    void requestCancel();

signals:
    void progressChanged(int completedTasks, int totalTasks, const QString &message);
    void logMessage(const QString &message);
    void pausedStateChanged(bool paused);
    void finished(const CopySummary &summary);

private:
    PathUtils::CopyResult copySourceToTarget(const SourceEntry &source,
                                             const QString &targetDirectory,
                                             QString *detailMessage);
    PathUtils::CopyResult copyDirectoryToTarget(const QString &sourceDirectoryPath,
                                                QString targetDirectoryPath,
                                                QString *detailMessage);
    PathUtils::CopyResult copyFileToTarget(const QString &sourceFilePath,
                                           const QString &targetFilePath,
                                           QString *detailMessage);
    bool waitIfPausedOrCancelled();

    CopyPlan m_plan;
    mutable QMutex m_stateMutex;
    QWaitCondition m_pauseCondition;
    bool m_pauseRequested = false;
    bool m_cancelRequested = false;
};

#endif // COPYWORKER_H
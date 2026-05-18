#ifndef COPYPLAN_H
#define COPYPLAN_H

#include <QList>
#include <QMetaType>
#include <QString>
#include <QStringList>

enum class ConflictStrategy {
    Overwrite = 0,
    Skip,
    Rename
};

struct SourceEntry
{
    QString path;
    bool isDirectory = false;
};

struct CopyPlan
{
    QList<SourceEntry> sources;
    QStringList targetDirectories;
    ConflictStrategy conflictStrategy = ConflictStrategy::Overwrite;

    int taskCount() const
    {
        return sources.count() * targetDirectories.count();
    }
};

struct CopySummary
{
    int totalTasks = 0;
    int completedTasks = 0;
    int successCount = 0;
    int failureCount = 0;
    int skippedCount = 0;
    bool cancelled = false;
    QStringList failureMessages;
};

Q_DECLARE_METATYPE(ConflictStrategy)
Q_DECLARE_METATYPE(CopySummary)

#endif // COPYPLAN_H
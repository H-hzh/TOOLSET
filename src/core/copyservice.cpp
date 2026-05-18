#include "copyservice.h"

#include <QFileInfo>
#include <QSet>

#include "../common/pathutils.h"

bool CopyService::buildPlan(const QStringList &rawSources,
                            const QStringList &rawTargets,
                            CopyPlan *plan,
                            QString *errorMessage)
{
    if (plan == nullptr) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("内部错误：复制计划输出为空。");
        }
        return false;
    }

    plan->sources.clear();
    plan->targetDirectories.clear();

    if (rawSources.isEmpty()) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("请至少添加一个源文件或源文件夹。");
        }
        return false;
    }

    if (rawTargets.isEmpty()) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("请至少添加一个目标文件夹。");
        }
        return false;
    }

    QSet<QString> uniqueSources;
    for (const QString &rawSource : rawSources) {
        const QString normalizedSource = PathUtils::normalizePath(rawSource);
        const QFileInfo sourceInfo(normalizedSource);

        if (!sourceInfo.exists()) {
            if (errorMessage != nullptr) {
                *errorMessage = QStringLiteral("源路径不存在：%1")
                        .arg(PathUtils::displayPath(normalizedSource));
            }
            return false;
        }

        if (uniqueSources.contains(normalizedSource)) {
            continue;
        }

        uniqueSources.insert(normalizedSource);

        SourceEntry entry;
        entry.path = normalizedSource;
        entry.isDirectory = sourceInfo.isDir();
        plan->sources.append(entry);
    }

    QSet<QString> uniqueTargets;
    for (const QString &rawTarget : rawTargets) {
        const QString normalizedTarget = PathUtils::normalizePath(rawTarget);
        const QFileInfo targetInfo(normalizedTarget);

        if (targetInfo.exists() && !targetInfo.isDir()) {
            if (errorMessage != nullptr) {
                *errorMessage = QStringLiteral("目标路径不是文件夹：%1")
                        .arg(PathUtils::displayPath(normalizedTarget));
            }
            return false;
        }

        if (uniqueTargets.contains(normalizedTarget)) {
            continue;
        }

        uniqueTargets.insert(normalizedTarget);
        plan->targetDirectories.append(normalizedTarget);
    }

    if (plan->sources.isEmpty() || plan->targetDirectories.isEmpty()) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("复制计划为空，请检查输入项。");
        }
        return false;
    }

    return true;
}
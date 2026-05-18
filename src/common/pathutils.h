#ifndef PATHUTILS_H
#define PATHUTILS_H

#include <functional>
#include <QDir>
#include <QFile>
#include <QFileInfo>

#include "../core/copyplan.h"

namespace PathUtils {

enum class CopyResult {
    Success,
    Skipped,
    Cancelled,
    Failed
};

inline QString normalizePath(const QString &path)
{
    const QFileInfo info(path);
    const QString canonicalPath = info.canonicalFilePath();
    if (!canonicalPath.isEmpty()) {
        return QDir::fromNativeSeparators(canonicalPath);
    }

    return QDir::fromNativeSeparators(info.absoluteFilePath());
}

inline QString displayPath(const QString &path)
{
    return QDir::toNativeSeparators(path);
}

inline QString uniquePathVariant(const QString &targetPath, bool directory)
{
    const QFileInfo info(targetPath);
    const QDir parentDirectory = info.dir();
    const QString baseName = directory ? info.fileName() : info.completeBaseName();
    const QString suffix = directory ? QString() : info.completeSuffix();

    int index = 1;
    while (true) {
        QString candidateName;
        if (directory || suffix.isEmpty()) {
            candidateName = QStringLiteral("%1 (%2)").arg(baseName).arg(index);
        } else {
            candidateName = QStringLiteral("%1 (%2).%3").arg(baseName).arg(index).arg(suffix);
        }

        const QString candidatePath = parentDirectory.filePath(candidateName);
        if (!QFileInfo::exists(candidatePath)) {
            return candidatePath;
        }

        ++index;
    }
}

inline bool ensureDirectory(const QString &directoryPath, QString *errorMessage)
{
    QDir directory;
    if (directory.mkpath(directoryPath)) {
        return true;
    }

    if (errorMessage != nullptr) {
        *errorMessage = QStringLiteral("无法创建目录：%1").arg(displayPath(directoryPath));
    }
    return false;
}

    inline CopyResult copyFileWithStrategy(const QString &sourceFilePath,
                                           QString targetFilePath,
                                           ConflictStrategy strategy,
                                           QString *detailMessage,
                                           const std::function<bool()> &continueCheck = nullptr)
{
    const QFileInfo sourceInfo(sourceFilePath);
    if (!sourceInfo.exists() || !sourceInfo.isFile()) {
        if (detailMessage != nullptr) {
            *detailMessage = QStringLiteral("源文件不存在：%1").arg(displayPath(sourceFilePath));
        }
        return CopyResult::Failed;
    }

    if (continueCheck && !continueCheck()) {
        if (detailMessage != nullptr) {
            *detailMessage = QStringLiteral("任务已取消。");
        }
        return CopyResult::Cancelled;
    }

    const QFileInfo targetInfo(targetFilePath);
    QString ensureError;
    if (!ensureDirectory(targetInfo.absolutePath(), &ensureError)) {
        if (detailMessage != nullptr) {
            *detailMessage = ensureError;
        }
        return CopyResult::Failed;
    }

    QFileInfo effectiveTargetInfo(targetFilePath);
    if (effectiveTargetInfo.exists() && effectiveTargetInfo.isDir()) {
        if (detailMessage != nullptr) {
            *detailMessage = QStringLiteral("目标路径被目录占用：%1").arg(displayPath(targetFilePath));
        }
        return CopyResult::Failed;
    }

    if (QFile::exists(targetFilePath)) {
        if (strategy == ConflictStrategy::Skip) {
            if (detailMessage != nullptr) {
                *detailMessage = QStringLiteral("已跳过已存在文件：%1").arg(displayPath(targetFilePath));
            }
            return CopyResult::Skipped;
        }

        if (strategy == ConflictStrategy::Rename) {
            targetFilePath = uniquePathVariant(targetFilePath, false);
        } else if (!QFile::remove(targetFilePath)) {
            if (detailMessage != nullptr) {
                *detailMessage = QStringLiteral("无法覆盖目标文件：%1").arg(displayPath(targetFilePath));
            }
            return CopyResult::Failed;
        }
    }

    QFile source(sourceFilePath);
    if (!source.open(QIODevice::ReadOnly)) {
        if (detailMessage != nullptr) {
            *detailMessage = QStringLiteral("无法打开源文件：%1").arg(displayPath(sourceFilePath));
        }
        return CopyResult::Failed;
    }

    QFile target(targetFilePath);
    if (!target.open(QIODevice::WriteOnly)) {
        if (detailMessage != nullptr) {
            *detailMessage = QStringLiteral("无法创建目标文件：%1").arg(displayPath(targetFilePath));
        }
        return CopyResult::Failed;
    }

    const qint64 bufferSize = 64 * 1024;
    while (!source.atEnd()) {
        if (continueCheck && !continueCheck()) {
            source.close();
            target.close();
            target.remove();
            if (detailMessage != nullptr) {
                *detailMessage = QStringLiteral("任务已取消。");
            }
            return CopyResult::Cancelled;
        }

        const QByteArray chunk = source.read(bufferSize);
        if (chunk.isEmpty() && !source.atEnd()) {
            if (detailMessage != nullptr) {
                *detailMessage = QStringLiteral("读取源文件失败：%1").arg(displayPath(sourceFilePath));
            }
            target.close();
            target.remove();
            return CopyResult::Failed;
        }

        qint64 written = target.write(chunk);
        if (written != chunk.size()) {
            if (detailMessage != nullptr) {
                *detailMessage = QStringLiteral("写入目标文件失败：%1").arg(displayPath(targetFilePath));
            }
            target.close();
            target.remove();
            return CopyResult::Failed;
        }
    }

    if (!target.flush()) {
        if (detailMessage != nullptr) {
            *detailMessage = QStringLiteral("无法保存目标文件：%1").arg(displayPath(targetFilePath));
        }
        target.close();
        target.remove();
        return CopyResult::Failed;
    }

    if (detailMessage != nullptr) {
        *detailMessage = sourceFilePath == targetFilePath
                ? QStringLiteral("完成：%1").arg(displayPath(targetFilePath))
                : QStringLiteral("完成：%1 -> %2")
                      .arg(displayPath(sourceFilePath), displayPath(targetFilePath));
    }

    return CopyResult::Success;
}

    inline CopyResult copyDirectoryRecursively(const QString &sourceDirectoryPath,
                                               QString targetDirectoryPath,
                                               ConflictStrategy strategy,
                                               QString *detailMessage,
                                               const std::function<bool()> &continueCheck = nullptr)
{
    if (continueCheck && !continueCheck()) {
        if (detailMessage != nullptr) {
            *detailMessage = QStringLiteral("任务已取消。");
        }
        return CopyResult::Cancelled;
    }

    const QDir sourceDirectory(sourceDirectoryPath);
    if (!sourceDirectory.exists()) {
        if (detailMessage != nullptr) {
            *detailMessage = QStringLiteral("源目录不存在：%1").arg(displayPath(sourceDirectoryPath));
        }
        return CopyResult::Failed;
    }

    const QFileInfo targetInfo(targetDirectoryPath);
    if (targetInfo.exists() && targetInfo.isFile()) {
        if (detailMessage != nullptr) {
            *detailMessage = QStringLiteral("目标路径被文件占用：%1").arg(displayPath(targetDirectoryPath));
        }
        return CopyResult::Failed;
    }

    if (targetInfo.exists()) {
        if (strategy == ConflictStrategy::Skip) {
            if (detailMessage != nullptr) {
                *detailMessage = QStringLiteral("已跳过已存在目录：%1").arg(displayPath(targetDirectoryPath));
            }
            return CopyResult::Skipped;
        }

        if (strategy == ConflictStrategy::Rename) {
            targetDirectoryPath = uniquePathVariant(targetDirectoryPath, true);
        }
    }

    QString ensureError;
    if (!ensureDirectory(targetDirectoryPath, &ensureError)) {
        if (detailMessage != nullptr) {
            *detailMessage = ensureError;
        }
        return CopyResult::Failed;
    }

    const QFileInfoList entries = sourceDirectory.entryInfoList(
        QDir::NoDotAndDotDot | QDir::AllEntries,
        QDir::DirsFirst | QDir::Name);

    QStringList subMessages;

    for (const QFileInfo &entry : entries) {
        if (continueCheck && !continueCheck()) {
            if (detailMessage != nullptr) {
                *detailMessage = QStringLiteral("任务已取消。");
            }
            return CopyResult::Cancelled;
        }

        const QString targetPath = QDir(targetDirectoryPath).filePath(entry.fileName());

        if (entry.isDir()) {
            QString nestedMessage;
            const CopyResult result = copyDirectoryRecursively(entry.absoluteFilePath(), targetPath, strategy, &nestedMessage, continueCheck);
            if (result == CopyResult::Failed) {
                if (detailMessage != nullptr) {
                    *detailMessage = nestedMessage;
                }
                return CopyResult::Failed;
            }
            if (result == CopyResult::Cancelled) {
                if (detailMessage != nullptr) {
                    *detailMessage = nestedMessage;
                }
                return CopyResult::Cancelled;
            }
            if (!nestedMessage.isEmpty()) {
                subMessages.append(nestedMessage);
            }
            continue;
        }

        QString fileMessage;
        const CopyResult result = copyFileWithStrategy(entry.absoluteFilePath(), targetPath, strategy, &fileMessage, continueCheck);
        if (result == CopyResult::Failed) {
            if (detailMessage != nullptr) {
                *detailMessage = fileMessage;
            }
            return CopyResult::Failed;
        }
        if (result == CopyResult::Cancelled) {
            if (detailMessage != nullptr) {
                *detailMessage = fileMessage;
            }
            return CopyResult::Cancelled;
        }
        if (!fileMessage.isEmpty()) {
            subMessages.append(fileMessage);
        }
    }

    if (detailMessage != nullptr) {
        if (subMessages.isEmpty()) {
            *detailMessage = QStringLiteral("完成：%1").arg(displayPath(targetDirectoryPath));
        } else {
            *detailMessage = subMessages.last();
        }
    }

    return CopyResult::Success;
}

} // namespace PathUtils

#endif // PATHUTILS_H
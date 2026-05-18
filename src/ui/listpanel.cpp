#include "listpanel.h"

#include <QAbstractItemView>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMimeData>
#include <QPushButton>
#include <QSettings>
#include <QUrl>
#include <QVBoxLayout>

#include "../common/pathutils.h"

namespace {

QString settingsPathKey(const QString &settingsKey)
{
    return QStringLiteral("listPanel/%1/recentDirectory").arg(settingsKey);
}

QStringList selectFiles(QWidget *parent, const QString &title, const QString &initialDirectory)
{
    QFileDialog dialog(parent, title, initialDirectory);
    dialog.setFileMode(QFileDialog::ExistingFiles);

    if (dialog.exec() != QDialog::Accepted) {
        return QStringList();
    }

    return dialog.selectedFiles();
}

QStringList selectDirectories(QWidget *parent, const QString &title, const QString &initialDirectory)
{
    QFileDialog dialog(parent, title, initialDirectory);
    dialog.setFileMode(QFileDialog::Directory);
    dialog.setOption(QFileDialog::ShowDirsOnly, true);
    dialog.setOption(QFileDialog::DontUseNativeDialog, true);

    const auto views = dialog.findChildren<QAbstractItemView *>();
    for (QAbstractItemView *view : views) {
        view->setSelectionMode(QAbstractItemView::ExtendedSelection);
    }

    if (dialog.exec() != QDialog::Accepted) {
        return QStringList();
    }

    QStringList directories;
    const QStringList selectedPaths = dialog.selectedFiles();
    for (const QString &path : selectedPaths) {
        if (!path.isEmpty()) {
            directories.append(path);
        }
    }

    directories.removeDuplicates();
    return directories;
}

} // namespace

ListPanel::ListPanel(const QString &title,
                     const QString &settingsKey,
                     bool allowFiles,
                     QWidget *parent)
    : QWidget(parent)
    , m_listWidget(new QListWidget(this))
    , m_settingsKey(settingsKey)
    , m_allowFiles(allowFiles)
{
    auto *titleLabel = new QLabel(title, this);
    auto *rootLayout = new QVBoxLayout(this);
    auto *buttonLayout = new QHBoxLayout();

    m_listWidget->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_listWidget->setAcceptDrops(true);
    m_listWidget->viewport()->setAcceptDrops(true);
    setAcceptDrops(true);
    installEventFilter(this);
    m_listWidget->installEventFilter(this);
    m_listWidget->viewport()->installEventFilter(this);

    if (m_allowFiles) {
        auto *addFileButton = new QPushButton(QStringLiteral("添加文件"), this);
        connect(addFileButton, &QPushButton::clicked, this, &ListPanel::addFiles);
        buttonLayout->addWidget(addFileButton);
    }

    auto *addDirectoryButton = new QPushButton(QStringLiteral("添加文件夹(可多选)"), this);
    auto *removeButton = new QPushButton(QStringLiteral("移除选中"), this);
    auto *clearButton = new QPushButton(QStringLiteral("清空"), this);

    connect(addDirectoryButton, &QPushButton::clicked, this, &ListPanel::addDirectory);
    connect(removeButton, &QPushButton::clicked, this, &ListPanel::removeSelected);
    connect(clearButton, &QPushButton::clicked, this, &ListPanel::clearAll);

    buttonLayout->addWidget(addDirectoryButton);
    buttonLayout->addWidget(removeButton);
    buttonLayout->addWidget(clearButton);

    rootLayout->addWidget(titleLabel);
    rootLayout->addWidget(m_listWidget, 1);
    rootLayout->addLayout(buttonLayout);
}

QStringList ListPanel::paths() const
{
    QStringList result;
    for (int index = 0; index < m_listWidget->count(); ++index) {
        result.append(m_listWidget->item(index)->data(Qt::UserRole).toString());
    }
    return result;
}

void ListPanel::setPaths(const QStringList &paths)
{
    m_listWidget->clear();
    addPaths(paths);
}

bool ListPanel::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == this || watched == m_listWidget || watched == m_listWidget->viewport()) {
        if (event->type() == QEvent::DragEnter) {
            auto *dragEvent = static_cast<QDragEnterEvent *>(event);
            if (!extractAcceptedPaths(dragEvent->mimeData()).isEmpty()) {
                dragEvent->acceptProposedAction();
                return true;
            }
        }

        if (event->type() == QEvent::DragMove) {
            auto *dragEvent = static_cast<QDragMoveEvent *>(event);
            if (!extractAcceptedPaths(dragEvent->mimeData()).isEmpty()) {
                dragEvent->acceptProposedAction();
                return true;
            }
        }

        if (event->type() == QEvent::Drop) {
            auto *dropEvent = static_cast<QDropEvent *>(event);
            const QStringList acceptedPaths = extractAcceptedPaths(dropEvent->mimeData());
            if (!acceptedPaths.isEmpty()) {
                addPaths(acceptedPaths);
                rememberRecentPath(acceptedPaths.first());
                dropEvent->acceptProposedAction();
                return true;
            }
        }
    }

    return QWidget::eventFilter(watched, event);
}

void ListPanel::addFiles()
{
    const QStringList selectedFiles = selectFiles(this,
                                                  QStringLiteral("选择源文件"),
                                                  recentDirectory());
    if (selectedFiles.isEmpty()) {
        return;
    }

    addPaths(selectedFiles);
    rememberRecentPath(selectedFiles.first());
}

void ListPanel::addDirectory()
{
    const QStringList directoryPaths = selectDirectories(
        this,
        m_allowFiles ? QStringLiteral("选择源文件夹") : QStringLiteral("选择目标文件夹"),
        recentDirectory());

    if (directoryPaths.isEmpty()) {
        return;
    }

    addPaths(directoryPaths);
    rememberRecentPath(directoryPaths.first());
}

void ListPanel::removeSelected()
{
    if (m_listWidget->selectedItems().isEmpty()) {
        return;
    }

    qDeleteAll(m_listWidget->selectedItems());
    emit pathsChanged();
}

void ListPanel::clearAll()
{
    if (m_listWidget->count() == 0) {
        return;
    }

    m_listWidget->clear();
    emit pathsChanged();
}

void ListPanel::addPaths(const QStringList &paths)
{
    bool changed = false;
    for (const QString &path : paths) {
        changed = addUniquePath(path) || changed;
    }

    if (changed) {
        emit pathsChanged();
    }
}

bool ListPanel::addUniquePath(const QString &path)
{
    const QString normalizedPath = PathUtils::normalizePath(path);
    for (int index = 0; index < m_listWidget->count(); ++index) {
        if (m_listWidget->item(index)->data(Qt::UserRole).toString() == normalizedPath) {
            return false;
        }
    }

    auto *item = new QListWidgetItem(PathUtils::displayPath(normalizedPath), m_listWidget);
    item->setData(Qt::UserRole, normalizedPath);
    return true;
}

bool ListPanel::isAcceptedPath(const QFileInfo &fileInfo) const
{
    if (!fileInfo.exists()) {
        return false;
    }

    if (m_allowFiles) {
        return fileInfo.isFile() || fileInfo.isDir();
    }

    return fileInfo.isDir();
}

QStringList ListPanel::extractAcceptedPaths(const QMimeData *mimeData) const
{
    if (mimeData == nullptr || !mimeData->hasUrls()) {
        return QStringList();
    }

    QStringList acceptedPaths;
    for (const QUrl &url : mimeData->urls()) {
        if (!url.isLocalFile()) {
            continue;
        }

        const QFileInfo fileInfo(url.toLocalFile());
        if (isAcceptedPath(fileInfo)) {
            acceptedPaths.append(fileInfo.absoluteFilePath());
        }
    }

    acceptedPaths.removeDuplicates();
    return acceptedPaths;
}

QString ListPanel::recentDirectory() const
{
    QSettings settings;
    const QString value = settings.value(settingsPathKey(m_settingsKey)).toString();
    return value;
}

void ListPanel::rememberRecentPath(const QString &path)
{
    const QFileInfo fileInfo(path);
    const QString directory = fileInfo.isDir() ? fileInfo.absoluteFilePath() : fileInfo.absolutePath();
    if (directory.isEmpty()) {
        return;
    }

    QSettings settings;
    settings.setValue(settingsPathKey(m_settingsKey), directory);
}
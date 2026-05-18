#include "mainwindow.h"

#include <QAbstractItemView>
#include <QCloseEvent>
#include <QComboBox>
#include <QDateTime>
#include <QFrame>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QListWidget>
#include <QListWidgetItem>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSettings>
#include <QStackedWidget>
#include <QThread>
#include <QVBoxLayout>
#include <QWidget>

#include "../core/copyservice.h"
#include "../core/copyworker.h"
#include "historydetaildialog.h"
#include "listpanel.h"
#include "progressdialog.h"

namespace {

QString serializeHistoryEntry(const QString &timestamp,
                             const QString &summary,
                             const QStringList &failures,
                             const QString &log,
                             const QStringList &sourcePaths,
                             const QStringList &targetPaths,
                             int conflictStrategy)
{
    QJsonObject root;
    root.insert(QStringLiteral("timestamp"), timestamp);
    root.insert(QStringLiteral("summary"), summary);
    root.insert(QStringLiteral("log"), log);

    QJsonArray failureArray;
    for (const QString &failure : failures) {
        failureArray.append(failure);
    }
    root.insert(QStringLiteral("failures"), failureArray);

    QJsonArray sourceArray;
    for (const QString &path : sourcePaths) {
        sourceArray.append(path);
    }
    root.insert(QStringLiteral("sourcePaths"), sourceArray);

    QJsonArray targetArray;
    for (const QString &path : targetPaths) {
        targetArray.append(path);
    }
    root.insert(QStringLiteral("targetPaths"), targetArray);

    root.insert(QStringLiteral("conflictStrategy"), conflictStrategy);
    return QString::fromUtf8(QJsonDocument(root).toJson(QJsonDocument::Compact));
}

QJsonObject deserializeHistoryEntry(const QString &serialized)
{
    const QJsonDocument document = QJsonDocument::fromJson(serialized.toUtf8());
    if (!document.isObject()) {
        QJsonObject legacyEntry;
        legacyEntry.insert(QStringLiteral("timestamp"), QString());
        legacyEntry.insert(QStringLiteral("summary"), serialized);
        legacyEntry.insert(QStringLiteral("log"), serialized);
        legacyEntry.insert(QStringLiteral("failures"), QJsonArray());
        return legacyEntry;
    }

    return document.object();
}

QString historyItemTitle(const QJsonObject &entry)
{
    const QString timestamp = entry.value(QStringLiteral("timestamp")).toString();
    const QString summary = entry.value(QStringLiteral("summary")).toString();
    if (timestamp.isEmpty()) {
        return summary;
    }

    QString displaySummary = summary;
    displaySummary.replace(QLatin1Char('\n'), QStringLiteral(" | "));
    return QStringLiteral("[%1] %2").arg(timestamp, displaySummary);
}

QString historyDetailText(const QJsonObject &entry)
{
    QStringList sections;

    const QString summary = entry.value(QStringLiteral("summary")).toString();
    if (!summary.isEmpty()) {
        sections.append(summary);
    }

    const QJsonArray failureArray = entry.value(QStringLiteral("failures")).toArray();
    if (!failureArray.isEmpty()) {
        QStringList failures;
        for (const QJsonValue &value : failureArray) {
            failures.append(QStringLiteral("- %1").arg(value.toString()));
        }
        sections.append(QStringLiteral("失败明细：\n%1").arg(failures.join(QStringLiteral("\n"))));
    }

    const QString log = entry.value(QStringLiteral("log")).toString();
    if (!log.isEmpty()) {
        sections.append(QStringLiteral("执行日志：\n%1").arg(log));
    }

    const QJsonArray sourceArray = entry.value(QStringLiteral("sourcePaths")).toArray();
    if (!sourceArray.isEmpty()) {
        QStringList sourcePaths;
        for (const QJsonValue &value : sourceArray) {
            sourcePaths.append(value.toString());
        }
        sections.append(QStringLiteral("源路径：\n%1").arg(sourcePaths.join(QStringLiteral("\n"))));
    }

    const QJsonArray targetArray = entry.value(QStringLiteral("targetPaths")).toArray();
    if (!targetArray.isEmpty()) {
        QStringList targetPaths;
        for (const QJsonValue &value : targetArray) {
            targetPaths.append(value.toString());
        }
        sections.append(QStringLiteral("目标路径：\n%1").arg(targetPaths.join(QStringLiteral("\n"))));
    }

    const int historyConflictStrategy = entry.value(QStringLiteral("conflictStrategy")).toInt(-1);
    if (historyConflictStrategy >= 0) {
        const QStringList strategyNames = {QStringLiteral("覆盖"), QStringLiteral("跳过"), QStringLiteral("重命名")};
        const QString strategyText = strategyNames.value(historyConflictStrategy, QStringLiteral("未知"));
        sections.append(QStringLiteral("冲突策略：%1").arg(strategyText));
    }

    return sections.join(QStringLiteral("\n\n"));
}

} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , m_navigationList(nullptr)
    , m_historyList(nullptr)
    , m_toolStack(nullptr)
    , m_sourcePanel(nullptr)
    , m_targetPanel(nullptr)
    , m_conflictStrategyBox(nullptr)
    , m_startButton(nullptr)
    , m_viewHistoryButton(nullptr)
    , m_clearHistoryButton(nullptr)
    , m_statusLabel(nullptr)
    , m_summaryLabel(nullptr)
    , m_activeThread(nullptr)
    , m_activeWorker(nullptr)
    , m_progressDialog(nullptr)
    , m_historyDetailDialog(nullptr)
{
    setupUi();
    restoreUiState();
}

MainWindow::~MainWindow()
{
    if (m_activeThread != nullptr) {
        m_activeThread->quit();
        m_activeThread->wait();
    }
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    saveUiState();
    QMainWindow::closeEvent(event);
}

void MainWindow::startCopy()
{
    if (m_activeThread != nullptr) {
        QMessageBox::information(this, QStringLiteral("任务进行中"), QStringLiteral("请等待当前复制任务结束。"));
        return;
    }

    CopyPlan plan;
    plan.conflictStrategy = currentConflictStrategy();
    QString errorMessage;
    if (!CopyService::buildPlan(m_sourcePanel->paths(), m_targetPanel->paths(), &plan, &errorMessage)) {
        QMessageBox::warning(this, QStringLiteral("无法执行"), errorMessage);
        return;
    }

    if (m_progressDialog != nullptr) {
        m_progressDialog->deleteLater();
        m_progressDialog = nullptr;
    }

    m_progressDialog = new ProgressDialog(this);
    m_progressDialog->setAttribute(Qt::WA_DeleteOnClose);
    m_progressDialog->prepare(plan.taskCount());
    m_progressDialog->show();
    m_progressDialog->raise();
    m_progressDialog->activateWindow();

    connect(m_progressDialog, &QObject::destroyed, this, [this]() {
        m_progressDialog = nullptr;
    });

    auto *worker = new CopyWorker(plan);
    m_activeWorker = worker;
    m_activeThread = new QThread(this);
    worker->moveToThread(m_activeThread);

    connect(m_activeThread, &QThread::started, worker, &CopyWorker::process);
    connect(worker, &CopyWorker::progressChanged, this, &MainWindow::onCopyProgress, Qt::QueuedConnection);
    connect(worker, &CopyWorker::progressChanged, m_progressDialog, &ProgressDialog::setProgress, Qt::QueuedConnection);
    connect(worker, &CopyWorker::logMessage, m_progressDialog, &ProgressDialog::appendMessage, Qt::QueuedConnection);
    connect(worker, &CopyWorker::pausedStateChanged, this, &MainWindow::onWorkerPausedStateChanged, Qt::QueuedConnection);
    connect(worker, &CopyWorker::pausedStateChanged, m_progressDialog, &ProgressDialog::setPausedState, Qt::QueuedConnection);
    connect(worker, &CopyWorker::finished, m_progressDialog, &ProgressDialog::markFinished, Qt::QueuedConnection);
    connect(worker, &CopyWorker::finished, this, &MainWindow::handleCopyFinished, Qt::QueuedConnection);
    connect(worker, &CopyWorker::finished, worker, &QObject::deleteLater);
    connect(worker, &CopyWorker::finished, m_activeThread, &QThread::quit);
    connect(m_progressDialog, &ProgressDialog::pauseToggled, worker, &CopyWorker::requestPause, Qt::QueuedConnection);
    connect(m_progressDialog, &ProgressDialog::cancelRequested, worker, &CopyWorker::requestCancel, Qt::QueuedConnection);
    connect(m_activeThread, &QThread::finished, m_activeThread, &QObject::deleteLater);
    connect(m_activeThread, &QThread::finished, this, [this]() {
        m_activeWorker = nullptr;
        m_activeThread = nullptr;
    });

    m_startButton->setEnabled(false);
    m_statusLabel->setText(QStringLiteral("状态：复制中"));
    m_summaryLabel->setText(QStringLiteral("最近一次执行：进行中"));

    m_activeThread->start();
}

void MainWindow::onCopyProgress(int completedTasks, int totalTasks, const QString &message)
{
    m_statusLabel->setText(QStringLiteral("状态：复制中 %1/%2").arg(completedTasks).arg(totalTasks));
    m_summaryLabel->setText(message);
}

void MainWindow::handleCopyFinished(const CopySummary &summary)
{
    m_startButton->setEnabled(true);
    m_statusLabel->setText(summary.cancelled ? QStringLiteral("状态：已取消") : QStringLiteral("状态：空闲"));
    m_summaryLabel->setText(summaryText(summary));
    appendHistoryEntry(summary);
    saveUiState();

    const QString message = summaryText(summary);
    if (summary.failureCount > 0) {
        QMessageBox::warning(this, QStringLiteral("复制完成"), message);
        return;
    }

    QMessageBox::information(this, QStringLiteral("复制完成"), message);
}

void MainWindow::switchToolPage(int index)
{
    if (index < 0 || index >= m_toolStack->count()) {
        return;
    }

    m_toolStack->setCurrentIndex(index);
}

void MainWindow::showSelectedHistoryEntry()
{
    if (m_historyList == nullptr || m_historyList->currentItem() == nullptr) {
        return;
    }

    const QJsonObject entry = deserializeHistoryEntry(
        m_historyList->currentItem()->data(Qt::UserRole).toString());

    if (m_historyDetailDialog == nullptr) {
        m_historyDetailDialog = new HistoryDetailDialog(this);
        connect(m_historyDetailDialog, &QObject::destroyed, this, [this]() {
            m_historyDetailDialog = nullptr;
        });
    }

    m_historyDetailDialog->setEntryContent(historyItemTitle(entry), historyDetailText(entry));
    m_historyDetailDialog->show();
    m_historyDetailDialog->raise();
    m_historyDetailDialog->activateWindow();
}

void MainWindow::clearHistory()
{
    if (m_taskHistory.isEmpty()) {
        return;
    }

    const QMessageBox::StandardButton answer = QMessageBox::question(
        this,
        QStringLiteral("清空历史"),
        QStringLiteral("确认清空最近任务历史吗？"));
    if (answer != QMessageBox::Yes) {
        return;
    }

    m_taskHistory.clear();
    refreshHistoryList();
    saveUiState();
}

void MainWindow::applySelectedHistoryConfig()
{
    if (m_historyList == nullptr || m_historyList->currentItem() == nullptr) {
        return;
    }

    const QJsonObject entry = deserializeHistoryEntry(
        m_historyList->currentItem()->data(Qt::UserRole).toString());

    const QJsonArray sourceArray = entry.value(QStringLiteral("sourcePaths")).toArray();
    const QJsonArray targetArray = entry.value(QStringLiteral("targetPaths")).toArray();
    const int historyConflictStrategy = entry.value(QStringLiteral("conflictStrategy")).toInt(-1);

    QStringList sources;
    for (const QJsonValue &value : sourceArray) {
        sources.append(value.toString());
    }

    QStringList targets;
    for (const QJsonValue &value : targetArray) {
        targets.append(value.toString());
    }

    if (!sources.isEmpty()) {
        m_sourcePanel->setPaths(sources);
    }
    if (!targets.isEmpty()) {
        m_targetPanel->setPaths(targets);
    }
    if (historyConflictStrategy >= 0 && historyConflictStrategy < m_conflictStrategyBox->count()) {
        m_conflictStrategyBox->setCurrentIndex(historyConflictStrategy);
    }

    saveUiState();
}

void MainWindow::onWorkerPausedStateChanged(bool paused)
{
    if (paused) {
        m_statusLabel->setText(QStringLiteral("状态：已暂停"));
        return;
    }

    if (m_activeThread != nullptr) {
        m_statusLabel->setText(QStringLiteral("状态：复制中"));
    }
}

QWidget *MainWindow::createDispatcherPage(QWidget *parent)
{
    auto *page = new QWidget(parent);
    auto *rootLayout = new QVBoxLayout(page);
    auto *headerLayout = new QHBoxLayout();
    auto *headerTextLayout = new QVBoxLayout();
    auto *panelLayout = new QHBoxLayout();
    auto *actionLayout = new QHBoxLayout();
    auto *historyHeaderLayout = new QHBoxLayout();
    auto *historyLabel = new QLabel(QStringLiteral("最近任务历史"), page);

    auto *titleLabel = new QLabel(QStringLiteral("文件分发"), page);
    auto *hintLabel = new QLabel(QStringLiteral("支持拖拽导入、最近路径记忆和多目标复制。"), page);
    auto *conflictLabel = new QLabel(QStringLiteral("冲突策略"), page);

    m_sourcePanel = new ListPanel(QStringLiteral("源文件/文件夹"), QStringLiteral("source"), true, page);
    m_targetPanel = new ListPanel(QStringLiteral("目标文件夹"), QStringLiteral("target"), false, page);
    m_conflictStrategyBox = new QComboBox(page);
    m_startButton = new QPushButton(QStringLiteral("开始复制"), page);
    m_viewHistoryButton = new QPushButton(QStringLiteral("查看详情"), page);
    m_applyHistoryButton = new QPushButton(QStringLiteral("应用配置"), page);
    m_clearHistoryButton = new QPushButton(QStringLiteral("清空历史"), page);
    m_statusLabel = new QLabel(QStringLiteral("状态：空闲"), page);
    m_summaryLabel = new QLabel(QStringLiteral("最近一次执行：暂无"), page);
    m_historyList = new QListWidget(page);
    m_summaryLabel->setWordWrap(true);
    m_historyList->setSelectionMode(QAbstractItemView::SingleSelection);
    m_historyList->setAlternatingRowColors(true);

    titleLabel->setStyleSheet(QStringLiteral("font-size: 18px; font-weight: 600;"));
    hintLabel->setStyleSheet(QStringLiteral("color: #666666;"));
    historyLabel->setStyleSheet(QStringLiteral("font-weight: 600;"));

    m_conflictStrategyBox->addItem(QStringLiteral("覆盖"), static_cast<int>(ConflictStrategy::Overwrite));
    m_conflictStrategyBox->addItem(QStringLiteral("跳过"), static_cast<int>(ConflictStrategy::Skip));
    m_conflictStrategyBox->addItem(QStringLiteral("重命名"), static_cast<int>(ConflictStrategy::Rename));

    m_applyHistoryButton = new QPushButton(QStringLiteral("应用配置"), page);

    connect(m_startButton, &QPushButton::clicked, this, &MainWindow::startCopy);
    connect(m_viewHistoryButton, &QPushButton::clicked, this, &MainWindow::showSelectedHistoryEntry);
    connect(m_applyHistoryButton, &QPushButton::clicked, this, &MainWindow::applySelectedHistoryConfig);
    connect(m_clearHistoryButton, &QPushButton::clicked, this, &MainWindow::clearHistory);
    connect(m_historyList, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *) {
        showSelectedHistoryEntry();
    });
    connect(m_historyList, &QListWidget::itemActivated, this, [this](QListWidgetItem *) {
        showSelectedHistoryEntry();
    });
    connect(m_historyList, &QListWidget::currentRowChanged, this, [this]() {
        const bool hasSelection = m_historyList->currentItem() != nullptr;
        m_viewHistoryButton->setEnabled(hasSelection);
        m_applyHistoryButton->setEnabled(hasSelection);
    });
    connect(m_sourcePanel, &ListPanel::pathsChanged, this, &MainWindow::saveUiState);
    connect(m_targetPanel, &ListPanel::pathsChanged, this, &MainWindow::saveUiState);
    connect(m_conflictStrategyBox,
            QOverload<int>::of(&QComboBox::currentIndexChanged),
            this,
            [this]() { saveUiState(); });

    headerTextLayout->addWidget(titleLabel);
    headerTextLayout->addWidget(hintLabel);
    headerLayout->addLayout(headerTextLayout, 1);
    headerLayout->addWidget(conflictLabel);
    headerLayout->addWidget(m_conflictStrategyBox);

    panelLayout->addWidget(m_sourcePanel, 1);
    panelLayout->addWidget(m_targetPanel, 1);

    actionLayout->addWidget(m_statusLabel);
    actionLayout->addStretch(1);
    actionLayout->addWidget(m_startButton);

    rootLayout->addLayout(headerLayout);
    rootLayout->addLayout(panelLayout, 1);
    rootLayout->addLayout(actionLayout);
    rootLayout->addWidget(m_summaryLabel);

    historyHeaderLayout->addWidget(historyLabel);
    historyHeaderLayout->addStretch(1);
    historyHeaderLayout->addWidget(m_viewHistoryButton);
    historyHeaderLayout->addWidget(m_applyHistoryButton);
    historyHeaderLayout->addWidget(m_clearHistoryButton);

    rootLayout->addLayout(historyHeaderLayout);
    rootLayout->addWidget(m_historyList, 1);

    m_viewHistoryButton->setEnabled(false);
    m_applyHistoryButton->setEnabled(false);
    m_clearHistoryButton->setEnabled(false);

    return page;
}

QWidget *MainWindow::createPlaceholderPage(QWidget *parent) const
{
    auto *page = new QWidget(parent);
    auto *layout = new QVBoxLayout(page);
    auto *card = new QFrame(page);
    auto *cardLayout = new QVBoxLayout(card);
    auto *titleLabel = new QLabel(QStringLiteral("更多工具入口"), card);
    auto *descLabel = new QLabel(QStringLiteral("这里预留后续功能模块，例如批量重命名、文件校验、目录同步。"), card);

    card->setFrameShape(QFrame::StyledPanel);
    titleLabel->setStyleSheet(QStringLiteral("font-size: 18px; font-weight: 600;"));
    descLabel->setWordWrap(true);
    descLabel->setStyleSheet(QStringLiteral("color: #666666;"));

    cardLayout->addWidget(titleLabel);
    cardLayout->addWidget(descLabel);
    layout->addStretch(1);
    layout->addWidget(card);
    layout->addStretch(1);

    return page;
}

ConflictStrategy MainWindow::currentConflictStrategy() const
{
    return static_cast<ConflictStrategy>(m_conflictStrategyBox->currentData().toInt());
}

void MainWindow::appendHistoryEntry(const CopySummary &summary)
{
    const QString entry = serializeHistoryEntry(
        QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")),
        summaryText(summary),
        summary.failureMessages,
        m_progressDialog == nullptr ? QString() : m_progressDialog->logText(),
        m_sourcePanel->paths(),
        m_targetPanel->paths(),
        m_conflictStrategyBox->currentIndex());

    m_taskHistory.prepend(entry);
    while (m_taskHistory.size() > 10) {
        m_taskHistory.removeLast();
    }

    refreshHistoryList();
}

void MainWindow::refreshHistoryList()
{
    if (m_historyList == nullptr) {
        return;
    }

    m_historyList->clear();
    for (const QString &serialized : m_taskHistory) {
        const QJsonObject entry = deserializeHistoryEntry(serialized);
        auto *item = new QListWidgetItem(historyItemTitle(entry), m_historyList);
        item->setData(Qt::UserRole, serialized);
        item->setToolTip(entry.value(QStringLiteral("summary")).toString().replace(QLatin1Char('\n'), QStringLiteral(" | ")));
    }

    m_clearHistoryButton->setEnabled(!m_taskHistory.isEmpty());
    if (m_historyList->count() > 0) {
        m_historyList->setCurrentRow(0);
    } else {
        m_viewHistoryButton->setEnabled(false);
    }
}

void MainWindow::restoreUiState()
{
    QSettings settings;
    m_restoringState = true;

    const QSignalBlocker sourceBlocker(m_sourcePanel);
    const QSignalBlocker targetBlocker(m_targetPanel);
    const QSignalBlocker strategyBlocker(m_conflictStrategyBox);
    const QSignalBlocker navigationBlocker(m_navigationList);

    restoreGeometry(settings.value(QStringLiteral("mainWindow/geometry")).toByteArray());

    m_sourcePanel->setPaths(settings.value(QStringLiteral("dispatcher/sources")).toStringList());
    m_targetPanel->setPaths(settings.value(QStringLiteral("dispatcher/targets")).toStringList());

    const int strategyIndex = settings.value(QStringLiteral("dispatcher/conflictStrategy"), 0).toInt();
    m_conflictStrategyBox->setCurrentIndex(qBound(0, strategyIndex, m_conflictStrategyBox->count() - 1));

    const int toolIndex = settings.value(QStringLiteral("mainWindow/toolIndex"), 0).toInt();
    m_navigationList->setCurrentRow(qBound(0, toolIndex, m_navigationList->count() - 1));

    m_taskHistory = settings.value(QStringLiteral("dispatcher/taskHistory")).toStringList();
    refreshHistoryList();
    m_toolStack->setCurrentIndex(m_navigationList->currentRow());

    m_restoringState = false;
}

void MainWindow::saveUiState() const
{
    if (m_restoringState) {
        return;
    }

    QSettings settings;
    settings.setValue(QStringLiteral("mainWindow/geometry"), saveGeometry());
    settings.setValue(QStringLiteral("mainWindow/toolIndex"), m_navigationList->currentRow());
    settings.setValue(QStringLiteral("dispatcher/sources"), m_sourcePanel->paths());
    settings.setValue(QStringLiteral("dispatcher/targets"), m_targetPanel->paths());
    settings.setValue(QStringLiteral("dispatcher/conflictStrategy"), m_conflictStrategyBox->currentIndex());
    settings.setValue(QStringLiteral("dispatcher/taskHistory"), m_taskHistory);
}

void MainWindow::setupUi()
{
    setWindowTitle(QStringLiteral("Toolset - 文件分发工具"));
    resize(1180, 720);

    auto *centralWidget = new QWidget(this);
    auto *rootLayout = new QHBoxLayout(centralWidget);
    auto *navigationCard = new QFrame(centralWidget);
    auto *navigationLayout = new QVBoxLayout(navigationCard);
    auto *navigationTitle = new QLabel(QStringLiteral("工具导航"), navigationCard);
    auto *navigationHint = new QLabel(QStringLiteral("当前保留多工具入口结构，便于后续模块扩展。"), navigationCard);

    m_navigationList = new QListWidget(navigationCard);
    m_toolStack = new QStackedWidget(centralWidget);

    navigationCard->setFrameShape(QFrame::StyledPanel);
    navigationCard->setFixedWidth(220);
    navigationTitle->setStyleSheet(QStringLiteral("font-size: 16px; font-weight: 600;"));
    navigationHint->setWordWrap(true);
    navigationHint->setStyleSheet(QStringLiteral("color: #666666;"));
    m_navigationList->setSelectionMode(QAbstractItemView::SingleSelection);
    m_navigationList->addItem(QStringLiteral("文件分发"));
    m_navigationList->addItem(QStringLiteral("更多工具（预留）"));

    navigationLayout->addWidget(navigationTitle);
    navigationLayout->addWidget(navigationHint);
    navigationLayout->addWidget(m_navigationList, 1);

    m_toolStack->addWidget(createDispatcherPage(centralWidget));
    m_toolStack->addWidget(createPlaceholderPage(centralWidget));

    connect(m_navigationList, &QListWidget::currentRowChanged, this, &MainWindow::switchToolPage);
    connect(m_navigationList,
            &QListWidget::currentRowChanged,
            this,
            [this]() { saveUiState(); });

    rootLayout->addWidget(navigationCard);
    rootLayout->addWidget(m_toolStack, 1);

    setCentralWidget(centralWidget);
}

QString MainWindow::summaryText(const CopySummary &summary) const
{
    const QString prefix = summary.cancelled ? QStringLiteral("最近一次执行：任务已取消")
                                             : QStringLiteral("最近一次执行");
    QString text = QStringLiteral("%1，总任务 %2，已完成 %3，成功 %4，失败 %5，跳过 %6")
                       .arg(prefix)
                       .arg(summary.totalTasks)
                       .arg(summary.completedTasks)
                       .arg(summary.successCount)
                       .arg(summary.failureCount)
                       .arg(summary.skippedCount);

    if (!summary.failureMessages.isEmpty()) {
        text.append(QStringLiteral("\n首个错误：%1").arg(summary.failureMessages.first()));
    }

    return text;
}
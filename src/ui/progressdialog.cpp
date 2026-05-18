#include "progressdialog.h"

#include <QCloseEvent>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QLabel>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QStandardPaths>
#include <QTextStream>
#include <QHBoxLayout>
#include <QVBoxLayout>

ProgressDialog::ProgressDialog(QWidget *parent)
    : QDialog(parent)
    , m_currentLabel(new QLabel(QStringLiteral("等待开始..."), this))
    , m_summaryLabel(new QLabel(this))
    , m_progressBar(new QProgressBar(this))
    , m_logEdit(new QPlainTextEdit(this))
    , m_pauseButton(new QPushButton(QStringLiteral("暂停"), this))
    , m_cancelButton(new QPushButton(QStringLiteral("取消任务"), this))
    , m_exportButton(new QPushButton(QStringLiteral("导出日志"), this))
    , m_closeButton(new QPushButton(QStringLiteral("关闭"), this))
    , m_isFinished(false)
    , m_isPaused(false)
{
    setWindowTitle(QStringLiteral("复制进度"));
    resize(640, 420);

    m_logEdit->setReadOnly(true);
    m_summaryLabel->setWordWrap(true);
    m_summaryLabel->setText(QStringLiteral("执行摘要将在完成后显示。"));
    m_pauseButton->setEnabled(false);
    m_cancelButton->setEnabled(false);
    m_exportButton->setEnabled(false);
    m_closeButton->setEnabled(false);

    connect(m_closeButton, &QPushButton::clicked, this, &QDialog::accept);
    connect(m_exportButton, &QPushButton::clicked, this, &ProgressDialog::exportLog);
    connect(m_pauseButton, &QPushButton::clicked, this, &ProgressDialog::togglePause);
    connect(m_cancelButton, &QPushButton::clicked, this, &ProgressDialog::requestCancel);

    auto *layout = new QVBoxLayout(this);
    auto *buttonLayout = new QHBoxLayout();
    layout->addWidget(m_currentLabel);
    layout->addWidget(m_summaryLabel);
    layout->addWidget(m_progressBar);
    layout->addWidget(m_logEdit, 1);
    buttonLayout->addWidget(m_pauseButton);
    buttonLayout->addWidget(m_cancelButton);
    buttonLayout->addWidget(m_exportButton);
    buttonLayout->addStretch(1);
    buttonLayout->addWidget(m_closeButton);
    layout->addLayout(buttonLayout);
}

void ProgressDialog::prepare(int totalTasks)
{
    m_isFinished = false;
    m_currentLabel->setText(QStringLiteral("准备执行..."));
    m_summaryLabel->setText(QStringLiteral("执行摘要将在完成后显示。"));
    m_progressBar->setRange(0, totalTasks > 0 ? totalTasks : 1);
    m_progressBar->setValue(0);
    m_logEdit->clear();
    m_isPaused = false;
    m_pauseButton->setText(QStringLiteral("暂停"));
    m_pauseButton->setEnabled(true);
    m_cancelButton->setEnabled(true);
    m_exportButton->setEnabled(false);
    m_closeButton->setEnabled(false);
}

QString ProgressDialog::logText() const
{
    return m_logEdit->toPlainText();
}

void ProgressDialog::setProgress(int completedTasks, int totalTasks, const QString &message)
{
    m_progressBar->setRange(0, totalTasks > 0 ? totalTasks : 1);
    m_progressBar->setValue(completedTasks);
    m_currentLabel->setText(message);
}

void ProgressDialog::appendMessage(const QString &message)
{
    m_logEdit->appendPlainText(message);
}

void ProgressDialog::setPausedState(bool paused)
{
    m_isPaused = paused;
    m_pauseButton->setText(paused ? QStringLiteral("继续") : QStringLiteral("暂停"));
    if (!m_isFinished) {
        m_currentLabel->setText(paused ? QStringLiteral("任务已暂停") : QStringLiteral("任务继续执行"));
    }
}

void ProgressDialog::markFinished(const CopySummary &summary)
{
    m_isFinished = true;
    m_progressBar->setValue(summary.cancelled ? summary.completedTasks : summary.totalTasks);
    m_currentLabel->setText(summary.cancelled ? QStringLiteral("任务已取消") : QStringLiteral("执行完成"));
    m_summaryLabel->setText(buildSummaryText(summary));
    m_logEdit->appendPlainText(QString());
    m_logEdit->appendPlainText(buildSummaryText(summary));
    if (!summary.failureMessages.isEmpty()) {
        m_logEdit->appendPlainText(QStringLiteral(""));
        m_logEdit->appendPlainText(QStringLiteral("失败明细："));
        for (const QString &message : summary.failureMessages) {
            m_logEdit->appendPlainText(QStringLiteral("- %1").arg(message));
        }
    }

    m_pauseButton->setEnabled(false);
    m_cancelButton->setEnabled(false);
    m_exportButton->setEnabled(true);
    m_closeButton->setEnabled(true);
}

void ProgressDialog::closeEvent(QCloseEvent *event)
{
    if (m_isFinished) {
        QDialog::closeEvent(event);
        return;
    }

    event->ignore();
}

void ProgressDialog::exportLog()
{
    const QString defaultDirectory = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    const QString defaultFileName = QStringLiteral("toolset-log-%1.txt")
                                        .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss")));
    const QString filePath = QFileDialog::getSaveFileName(this,
                                                          QStringLiteral("导出日志"),
                                                          QDir(defaultDirectory).filePath(defaultFileName),
                                                          QStringLiteral("Text Files (*.txt);;All Files (*.*)"));
    if (filePath.isEmpty()) {
        return;
    }

    QFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QMessageBox::warning(this, QStringLiteral("导出失败"), QStringLiteral("无法写入日志文件。"));
        return;
    }

    QTextStream stream(&file);
    stream.setCodec("UTF-8");
    stream << m_currentLabel->text() << "\n\n";
    stream << m_summaryLabel->text() << "\n\n";
    stream << logText();
    file.close();

    QMessageBox::information(this, QStringLiteral("导出完成"), QStringLiteral("日志已导出到：%1").arg(filePath));
}

void ProgressDialog::togglePause()
{
    if (m_isFinished) {
        return;
    }

    setPausedState(!m_isPaused);
    emit pauseToggled(m_isPaused);
}

void ProgressDialog::requestCancel()
{
    if (m_isFinished) {
        return;
    }

    m_pauseButton->setEnabled(false);
    m_cancelButton->setEnabled(false);
    m_currentLabel->setText(QStringLiteral("正在取消任务..."));
    emit cancelRequested();
}

QString ProgressDialog::buildSummaryText(const CopySummary &summary) const
{
    const QString prefix = summary.cancelled ? QStringLiteral("汇总：任务已取消") : QStringLiteral("汇总");
    return QStringLiteral("%1，总任务 %2，已完成 %3，成功 %4，失败 %5，跳过 %6")
            .arg(prefix)
            .arg(summary.totalTasks)
            .arg(summary.completedTasks)
            .arg(summary.successCount)
            .arg(summary.failureCount)
            .arg(summary.skippedCount);
}
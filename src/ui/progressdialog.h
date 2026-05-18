#ifndef PROGRESSDIALOG_H
#define PROGRESSDIALOG_H

#include <QDialog>

#include "../core/copyplan.h"

class QLabel;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QCloseEvent;

class ProgressDialog : public QDialog
{
    Q_OBJECT

public:
    explicit ProgressDialog(QWidget *parent = nullptr);

    void prepare(int totalTasks);
    QString logText() const;

signals:
    void pauseToggled(bool paused);
    void cancelRequested();

public slots:
    void setProgress(int completedTasks, int totalTasks, const QString &message);
    void appendMessage(const QString &message);
    void setPausedState(bool paused);
    void markFinished(const CopySummary &summary);

protected:
    void closeEvent(QCloseEvent *event) override;

private slots:
    void exportLog();
    void togglePause();
    void requestCancel();

private:
    QString buildSummaryText(const CopySummary &summary) const;

    QLabel *m_currentLabel;
    QLabel *m_summaryLabel;
    QProgressBar *m_progressBar;
    QPlainTextEdit *m_logEdit;
    QPushButton *m_pauseButton;
    QPushButton *m_cancelButton;
    QPushButton *m_exportButton;
    QPushButton *m_closeButton;
    bool m_isFinished;
    bool m_isPaused;
};

#endif // PROGRESSDIALOG_H
#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>

#include <QStringList>

#include "../core/copyplan.h"

class QComboBox;
class QCloseEvent;
class QLabel;
class QListWidget;
class QListWidgetItem;
class QPushButton;
class QStackedWidget;
class QThread;
class QWidget;

class CopyWorker;
class HistoryDetailDialog;
class ListPanel;
class ProgressDialog;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

protected:
    void closeEvent(QCloseEvent *event) override;

private slots:
    void startCopy();
    void onCopyProgress(int completedTasks, int totalTasks, const QString &message);
    void handleCopyFinished(const CopySummary &summary);
    void switchToolPage(int index);
    void showSelectedHistoryEntry();
    void applySelectedHistoryConfig();
    void clearHistory();
    void onWorkerPausedStateChanged(bool paused);

private:
    QWidget *createDispatcherPage(QWidget *parent);
    QWidget *createPlaceholderPage(QWidget *parent) const;
    void appendHistoryEntry(const CopySummary &summary);
    ConflictStrategy currentConflictStrategy() const;
    void refreshHistoryList();
    void restoreUiState();
    void saveUiState() const;
    void setupUi();
    QString summaryText(const CopySummary &summary) const;

    QListWidget *m_navigationList;
    QListWidget *m_historyList;
    QStackedWidget *m_toolStack;
    ListPanel *m_sourcePanel;
    ListPanel *m_targetPanel;
    QComboBox *m_conflictStrategyBox;
    QPushButton *m_startButton;
    QPushButton *m_viewHistoryButton;
    QPushButton *m_applyHistoryButton;
    QPushButton *m_clearHistoryButton;
    QLabel *m_statusLabel;
    QLabel *m_summaryLabel;
    QThread *m_activeThread;
    CopyWorker *m_activeWorker;
    ProgressDialog *m_progressDialog;
    HistoryDetailDialog *m_historyDetailDialog;
    QStringList m_taskHistory;
    bool m_restoringState = false;
};

#endif // MAINWINDOW_H
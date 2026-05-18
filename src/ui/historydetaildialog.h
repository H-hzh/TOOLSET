#ifndef HISTORYDETAILDIALOG_H
#define HISTORYDETAILDIALOG_H

#include <QDialog>

class QLabel;
class QPlainTextEdit;
class QPushButton;

class HistoryDetailDialog : public QDialog
{
    Q_OBJECT

public:
    explicit HistoryDetailDialog(QWidget *parent = nullptr);

    void setEntryContent(const QString &title, const QString &detailText);

private slots:
    void copyAllText();
    void exportText();

private:
    QLabel *m_titleLabel;
    QPlainTextEdit *m_detailEdit;
    QPushButton *m_copyButton;
    QPushButton *m_exportButton;
    QPushButton *m_closeButton;
};

#endif // HISTORYDETAILDIALOG_H
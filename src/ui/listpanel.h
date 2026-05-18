#ifndef LISTPANEL_H
#define LISTPANEL_H

#include <QStringList>
#include <QWidget>

class QFileInfo;
class QListWidget;
class QMimeData;
class QEvent;

class ListPanel : public QWidget
{
    Q_OBJECT

public:
    explicit ListPanel(const QString &title,
                       const QString &settingsKey,
                       bool allowFiles,
                       QWidget *parent = nullptr);

    QStringList paths() const;
    void setPaths(const QStringList &paths);

signals:
    void pathsChanged();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private slots:
    void addFiles();
    void addDirectory();
    void removeSelected();
    void clearAll();

private:
    void addPaths(const QStringList &paths);
    bool addUniquePath(const QString &path);
    bool isAcceptedPath(const QFileInfo &fileInfo) const;
    QStringList extractAcceptedPaths(const QMimeData *mimeData) const;
    QString recentDirectory() const;
    void rememberRecentPath(const QString &path);

    QListWidget *m_listWidget;
    QString m_settingsKey;
    bool m_allowFiles;
};

#endif // LISTPANEL_H
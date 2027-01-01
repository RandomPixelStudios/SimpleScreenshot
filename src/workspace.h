#pragma once
#include <QFileSystemWatcher>
#include <QHash>
#include <QListWidget>
#include <QWidget>

class QComboBox;
class QToolButton;

/// List that can be dragged into other programs as files.
class HistoryList : public QListWidget {
    Q_OBJECT
public:
    using QListWidget::QListWidget;
    QStringList selectedPaths() const;
protected:
    QMimeData *mimeData(const QList<QListWidgetItem *> &items) const override;
};

/// Main window: capture buttons plus the history of the target folder.
class Workspace : public QWidget {
    Q_OBJECT
public:
    explicit Workspace(const QString &directory, QWidget *parent = nullptr);
    void setDirectory(const QString &directory);
    void setRecording(bool on);
    void setDelay(int seconds);
    void refresh();
Q_SIGNALS:
    void command(const QString &id);
    void openRequested(const QString &path);
    void ocrRequested(const QImage &image);
    void delayChanged(int seconds);
    void message(const QString &text);
    void closed();
protected:
    void closeEvent(QCloseEvent *) override;
private:
    void menu(const QPoint &pos);
    void loadThumbnails();
    void removeFiles(const QStringList &paths);
    void renameFile(const QString &path);
    void merge(const QStringList &paths);
    void makeGif(const QString &path);

    QString directory_;
    HistoryList *list_;
    QToolButton *record_;
    QComboBox *delay_;
    QFileSystemWatcher watcher_;
    QHash<QString, QIcon> thumbs_; // key contains the modification time
    QStringList pending_;
};

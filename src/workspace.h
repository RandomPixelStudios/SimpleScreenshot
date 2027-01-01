#pragma once
#include "settings.h"
#include <QFileSystemWatcher>
#include <QHash>
#include <QListWidget>
#include <QWidget>

class QAction;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QStackedWidget;

/// List that can be dragged into other programs as files.
class HistoryList : public QListWidget {
    Q_OBJECT
public:
    using QListWidget::QListWidget;
    QStringList selectedPaths() const;
protected:
    QMimeData *mimeData(const QList<QListWidgetItem *> &items) const override;
};

/// Main window: capture modes and folders on the left, history on the right.
class Workspace : public QWidget {
    Q_OBJECT
public:
    explicit Workspace(const Settings &settings, QWidget *parent = nullptr);
    /// Takes over changed options, shortcuts and folder.
    void setSettings(const Settings &settings);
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
    QWidget *sidebar();
    QWidget *header();
    QWidget *actionBar();
    void buildActions();
    void menu(const QPoint &pos);
    void folderMenu(const QPoint &pos);
    void openFolder(const QString &path);
    void refreshFolders();
    void newFolder();
    void moveTo(const QStringList &paths, const QString &folder);
    void selectionChanged();
    void loadThumbnails();
    void removeFiles(const QStringList &paths);
    void renameFile(const QString &path);
    void merge(const QStringList &paths);
    void editVideo(const QString &path);
    void createDocument(QStringList paths);

    QString root_, folder_;
    HistoryList *list_;
    QListWidget *folders_;
    QMap<QString, QPushButton *> modes_;
    QMap<QString, QLabel *> modeKeys_;
    QMap<QString, QAction *> actions_;
    QComboBox *delay_, *type_;
    QLineEdit *search_;
    QLabel *title_, *count_, *empty_;
    QStackedWidget *stack_;
    QFileSystemWatcher watcher_;
    QHash<QString, QIcon> thumbs_; // key contains the modification time
    QStringList pending_;
};

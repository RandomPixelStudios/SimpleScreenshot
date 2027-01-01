#pragma once
#include "picker.h"
#include "recorder.h"
#include "settings.h"
#include "stitcher.h"
#include <QPointer>
#include <memory>
#include <QSystemTrayIcon>
#include <QTimer>

class Editor;
class PortalHotkeys;
class QLabel;
class QMenu;
class SettingsDialog;
class Sway;
class Workspace;
class X11;

/// Connects capture, editor, history, tray and hotkeys.
class App : public QObject {
    Q_OBJECT
public:
    App();
    ~App() override;
    void command(const QString &id, const QString &argument = {});
    static QStringList commands();
private:
    void buildTray();
    void bindHotkeys();
    /// Hands the keys to X11 or Sway. Returns the ids that are not available.
    QStringList setHotkeys(const QMap<QString, QKeySequence> &keys);
    void showWorkspace();
    void capture(const QString &id);
    void grab(const QString &id);
    void pick(const Shot &shot, PickMode mode, std::function<void(const Selection &)> done);
    void deliver(const QImage &image);
    void done();
    void fail(const QString &text);
    void openFile(const QString &path);
    void startScroll(const QRect &native, QScreen *screen);
    void scrollStep();
    void finishScroll();
    void recognise(const QImage &image);
    void notify(const QString &text, bool warning = false);

    Settings settings_;
    Recorder recorder_;
    X11 *x11_ = nullptr;
    Sway *sway_ = nullptr;
    PortalHotkeys *portalKeys_ = nullptr;
    Workspace *workspace_;
    QMenu *menu_ = nullptr;
    QAction *recordAction_ = nullptr;
    QSystemTrayIcon tray_;
    QPointer<SettingsDialog> dialog_;
    QPointer<QLabel> countdown_;
    bool busy_ = false, restoreWorkspace_ = false;

    QString lastScreen_;
    QRect lastRegion_;

    std::unique_ptr<Stitcher> stitcher_;
    QTimer scrollTimer_;
    QRect scrollRect_;
    QPointer<QScreen> scrollScreen_;
    int scrollIdle_ = 0;
};

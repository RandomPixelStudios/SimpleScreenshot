#include "app.h"
#include "document.h"
#include "editor.h"
#include "portal.h"
#include "share.h"
#include "settingsdialog.h"
#include "sway.h"
#include "util.h"
#include "workspace.h"
#include "x11.h"
#include <QApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QProcess>
#include <QTemporaryFile>
#include <QUrl>

QStringList App::commands() {
    return {"region", "window", "full", "repeat", "scroll", "record", "ocr", "color", "clipboard", "pin", "show", "settings", "edit", "quit"};
}

App::App() : settings_(Settings::load()), workspace_(new Workspace(settings_)) {
    if (Sway::running()) {
        sway_ = new Sway(this);
    } else if (isWayland()) {
        portal::registerApp();
        portalKeys_ = new PortalHotkeys(this);
        connect(portalKeys_, &PortalHotkeys::activated, this, [this](const QString &id) { command(id); });
        connect(portalKeys_, &PortalHotkeys::failed, this, [] {
            qWarning("No global shortcuts through the portal. Bind 'simplescreenshot region' in the desktop settings.");
        });
    } else if (QGuiApplication::platformName() == "xcb") {
        x11_ = new X11(this);
        connect(x11_, &X11::hotkey, this, [this](const QString &id) { command(id); });
    }
    buildTray();
    bindHotkeys();

    connect(workspace_, &Workspace::command, this, [this](const QString &id) { command(id); });
    connect(workspace_, &Workspace::openRequested, this, &App::openFile);
    connect(workspace_, &Workspace::ocrRequested, this, &App::recognise);
    connect(workspace_, &Workspace::message, this, [this](const QString &t) { notify(t); });
    connect(workspace_, &Workspace::delayChanged, this, [this](int s) {
        settings_.delay = s;
        settings_.save();
    });
    connect(workspace_, &Workspace::closed, this, [this] {
        if (!QSystemTrayIcon::isSystemTrayAvailable() && !recorder_.active()) command("quit"); // no other way back
    });

    connect(&recorder_, &Recorder::started, this, [this] {
        busy_ = false;
        tray_.setIcon(appIcon(true));
        recordAction_->setText(L("Aufnahme stoppen", "Stop recording"));
        workspace_->setRecording(true);
        if (!QSystemTrayIcon::isSystemTrayAvailable()) workspace_->showMinimized();
    });
    connect(&recorder_, &Recorder::finished, this, [this](const QString &path, const QString &error) {
        tray_.setIcon(appIcon());
        recordAction_->setText(L("Video aufnehmen", "Record video"));
        workspace_->setRecording(false);
        busy_ = false;
        restoreWorkspace_ = false;
        if (!error.isEmpty()) return fail(error);
        if (path.isEmpty()) return;
        workspace_->refresh();
        notify(L("Video gespeichert: ", "Video saved: ") + path);
        if (settings_.after != AfterCapture::Nothing) showWorkspace();
    });
    scrollTimer_.setInterval(350); // leaves time for smooth scrolling to settle
    connect(&scrollTimer_, &QTimer::timeout, this, &App::scrollStep);
}

App::~App() { delete workspace_; delete menu_; }

void App::buildTray() {
    menu_ = new QMenu;
    const auto add = [&](const char *ic, const QString &text, const QString &id) {
        return menu_->addAction(icon(ic), text, this, [this, id] { command(id); });
    };
    add("region", L("Bereich aufnehmen", "Capture region"), "region");
    add("window", L("Fenster aufnehmen", "Capture window"), "window");
    add("full", L("Vollbild aufnehmen", "Capture full screen"), "full");
    add("scroll", L("Scrollenden Bereich aufnehmen", "Capture scrolling area"), "scroll")->setVisible(x11_);
    recordAction_ = add("record", L("Video aufnehmen", "Record video"), "record");
    add("picker", L("Farbe bestimmen", "Pick colour"), "color");
    add("ocr", L("Text vom Bildschirm kopieren", "Copy text from the screen"), "ocr");
    menu_->addSeparator();
    add("clipboard", L("Zwischenablage bearbeiten", "Edit clipboard image"), "clipboard");
    add("pin", L("Zwischenablage anheften", "Pin clipboard image"), "pin");
    menu_->addSeparator();
    add("image", L("Übersicht", "Workspace"), "show");
    add("settings", L("Optionen", "Settings"), "settings");
    menu_->addAction(L("Beenden", "Quit"), this, [this] { command("quit"); });
    tray_.setIcon(appIcon());
    tray_.setToolTip("SimpleScreenshot");
    tray_.setContextMenu(menu_);
    connect(&tray_, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason r) {
        if (r != QSystemTrayIcon::Trigger) return;
        if (recorder_.active()) recorder_.stop();
        else showWorkspace();
    });
    tray_.show();
}

QStringList App::setHotkeys(const QMap<QString, QKeySequence> &keys) {
    return x11_ ? x11_->setHotkeys(keys) : sway_ ? sway_->setHotkeys(keys) : QStringList();
}

void App::bindHotkeys() {
    if (portalKeys_) portalKeys_->bind(settings_.globalHotkeys());
    if (!x11_ && !sway_) return;
    QStringList labels;
    const QStringList failed = setHotkeys(settings_.globalHotkeys());
    for (const auto &h : Settings::hotkeyInfo())
        if (failed.contains(h.id)) labels << QString("%1 (%2)").arg(h.label, keyText(settings_.hotkeys[h.id]));
    if (!labels.isEmpty())
        notify(L("Diese Tastenkürzel sind schon belegt: ", "These hotkeys are already taken: ") + labels.join(", "), true);
}

void App::notify(const QString &text, bool warning) {
    if (warning) qWarning("%s", qPrintable(text));
    tray_.showMessage("SimpleScreenshot", text, warning ? QSystemTrayIcon::Warning : QSystemTrayIcon::Information, 5000);
}

void App::fail(const QString &text) {
    done();
    notify(text.section('\n', 0, 0), true);
    auto *box = new QMessageBox(QMessageBox::Warning, "SimpleScreenshot", text);
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->show();
}

void App::showWorkspace() {
    workspace_->refresh();
    workspace_->showNormal();
    workspace_->raise();
    workspace_->activateWindow();
}

void App::done() {
    busy_ = false;
    if (std::exchange(restoreWorkspace_, false)) workspace_->show();
}

void App::command(const QString &id, const QString &argument) {
    if (id == "show") showWorkspace();
    else if (id == "quit") QApplication::quit();
    else if (id == "edit") openFile(argument);
    else if (id == "folder") QDesktopServices::openUrl(QUrl::fromLocalFile(settings_.directory));
    else if (id == "settings") {
        if (!dialog_) {
            dialog_ = new SettingsDialog(settings_);
            connect(dialog_, &SettingsDialog::applied, this, [this](const Settings &s) {
                const bool keys = s.globalHotkeys() != settings_.globalHotkeys(), look = s.theme != settings_.theme;
                const int delay = settings_.delay; // may have changed in the workspace meanwhile
                settings_ = s;
                settings_.delay = delay;
                settings_.save();
                if (keys) bindHotkeys();
                if (look) applyTheme(settings_.theme);
                workspace_->setSettings(settings_);
                for (auto *w : QApplication::topLevelWidgets())
                    if (auto *e = qobject_cast<Editor *>(w)) e->setSettings(settings_);
            });
            if (x11_ || sway_) { // otherwise the old action would fire while its key is being changed
                connect(dialog_->shortcuts(), &ShortcutPage::recording, this, [this](bool on) {
                    if (on) setHotkeys({});
                    else setHotkeys(settings_.globalHotkeys());
                });
                dialog_->shortcuts()->available = [this](const QKeySequence &key) {
                    const bool ok = setHotkeys({{"probe", key}}).isEmpty();
                    setHotkeys(settings_.globalHotkeys());
                    return ok;
                };
            }
        }
        dialog_->show();
        dialog_->raise();
        dialog_->activateWindow();
    } else if (id == "clipboard" || id == "pin") {
        const QImage img = clipboardImage();
        if (img.isNull()) return notify(L("In der Zwischenablage ist kein Bild.", "There is no image in the clipboard."));
        if (id == "pin") return pinImage(img);
        const QString path = settings_.newFilePath(settings_.format);
        if (!exportImage(img, path, settings_.quality)) return fail(L("Speichern fehlgeschlagen: ", "Saving failed: ") + path);
        openFile(path);
    } else if (id == "record" && recorder_.active()) recorder_.stop();
    else if (stitcher_) finishScroll(); // any capture key ends a running scroll capture
    else if (!busy_ && commands().contains(id)) capture(id);
}

void App::capture(const QString &id) {
    if (id == "scroll" && !x11_)
        return fail(L("Scrollende Aufnahmen sind nur unter X11 möglich.", "Scrolling capture only works on X11."));
    busy_ = true;
    restoreWorkspace_ = workspace_->isVisible() && !workspace_->isMinimized();
    workspace_->hide();
    if (settings_.delay == 0 || id == "color") {
        // Give the compositor time to remove our window and close menus.
        QTimer::singleShot(restoreWorkspace_ ? 250 : 80, this, [this, id] { grab(id); });
        return;
    }
    countdown_ = new QLabel(QString::number(settings_.delay), nullptr,
                            Qt::ToolTip | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::WindowTransparentForInput);
    countdown_->setAttribute(Qt::WA_ShowWithoutActivating);
    countdown_->setAlignment(Qt::AlignCenter);
    countdown_->setFixedSize(110, 110);
    countdown_->setStyleSheet(QString("background:%1;color:white;font-size:56px;font-weight:600;").arg(theme().accent.name()));
    countdown_->move(QGuiApplication::primaryScreen()->geometry().center() - QPoint(55, 55));
    countdown_->show();
    auto *t = new QTimer(countdown_);
    connect(t, &QTimer::timeout, this, [this, id, left = settings_.delay]() mutable {
        if (--left > 0) return countdown_->setText(QString::number(left));
        countdown_->hide();
        countdown_->deleteLater();
        QTimer::singleShot(200, this, [this, id] { grab(id); });
    });
    t->start(1000);
}

void App::pick(const Shot &shot, PickMode mode, std::function<void(const Selection &)> fn) {
    auto *p = new Picker(shot, x11_ ? x11_->windows() : sway_ ? Sway::windows() : QList<QRect>(), mode, this);
    connect(p, &Picker::cancelled, this, &App::done);
    connect(p, &Picker::picked, this, fn);
    if (p->overlays().isEmpty()) {
        p->deleteLater();
        fail(L("Kein Bildschirm gefunden.", "No screen found."));
    }
}

void App::grab(const QString &id) {
    const bool wlroots = sway_ && hasProgram("wf-recorder");
    if (id == "record" && sway_ && !wlroots && !hasProgram("gst-launch-1.0"))
        return fail(L("Für Videos unter Sway bitte das Paket wf-recorder installieren.", "Recording on Sway needs the package wf-recorder."));
    if (id == "record" && isWayland() && !wlroots) return recorder_.startWayland(settings_);
    const bool interactive = id == "window" && isWayland() && !sway_; // only the desktop knows the windows there
    grabDesktop(this, interactive, [this, id, interactive](const Shot &shot, const QString &error) {
        if (!error.isEmpty()) return fail(error);
        if (shot.full.isNull()) return done();
        if (id == "full" || interactive) return deliver(shot.full);
        if (id == "repeat") {
            for (const auto &p : shot.pieces)
                if (p.screen && p.screen->name() == lastScreen_ && p.image.rect().contains(lastRegion_))
                    return deliver(p.image.copy(lastRegion_));
        }
        const PickMode mode = id == "color" ? PickMode::Color : id == "window" ? PickMode::Window : PickMode::Region;
        pick(shot, mode, [this, id](const Selection &s) {
            if (id == "color") {
                const QString hex = s.color.name().toUpper();
                copyText(hex);
                notify(L("Farbe kopiert: ", "Colour copied: ") + hex);
                return done();
            }
            if (id == "record") // wait until the overlay is gone
                return QTimer::singleShot(200, this, [this, x11 = !isWayland(), r = isWayland() ? s.logical() : s.native()] {
                    if (x11) recorder_.startX11(r, settings_);
                    else recorder_.startWlroots(r, settings_);
                });
            if (id == "ocr") {
                done();
                return recognise(s.image);
            }
            if (id == "scroll") return startScroll(s.native(), s.screen);
            lastScreen_ = s.screen ? s.screen->name() : QString();
            lastRegion_ = s.pixels;
            deliver(s.image);
        });
    });
}

void App::deliver(const QImage &image) {
    const QString path = settings_.newFilePath(settings_.format);
    if (!exportImage(image, path, settings_.quality))
        return fail(L("Speichern fehlgeschlagen: ", "Saving failed: ") + path);
    if (settings_.autoCopy) copyImage(image);
    const bool restore = std::exchange(restoreWorkspace_, false);
    busy_ = false;
    if (settings_.after == AfterCapture::Editor) openFile(path);
    else if (settings_.after == AfterCapture::Workspace || restore) showWorkspace();
    else notify(L("Gespeichert: ", "Saved: ") + path);
}

void App::openFile(const QString &path) {
    if (isVideo(path) || path.endsWith(".gif", Qt::CaseInsensitive)) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(path));
        return;
    }
    const QString abs = QFileInfo(path).absoluteFilePath();
    for (auto *w : QApplication::topLevelWidgets())
        if (auto *e = qobject_cast<Editor *>(w); e && e->path() == abs && e->isVisible()) {
            e->raise();
            e->activateWindow();
            return;
        }
    if (QImage(abs).isNull()) return fail(L("Das Bild lässt sich nicht öffnen: ", "Cannot open the image: ") + abs);
    auto *e = new Editor(abs, settings_);
    connect(e, &Editor::saved, workspace_, &Workspace::refresh);
    connect(e, &Editor::ocrRequested, this, &App::recognise);
    e->show();
    e->raise();
    e->activateWindow();
}

void App::startScroll(const QRect &native, QScreen *screen) {
    stitcher_ = std::make_unique<Stitcher>();
    scrollRect_ = native;
    scrollScreen_ = screen;
    scrollIdle_ = 0;
    scrollTimer_.start();
}

void App::scrollStep() {
    if (!scrollScreen_) return finishScroll();
    const QImage all = scrollScreen_->grabWindow(0).toImage();
    QImage frame = all.copy(scrollRect_.translated(-scrollScreen_->geometry().topLeft()));
    frame.setDevicePixelRatio(1);
    const auto r = stitcher_->add(frame);
    scrollIdle_ = r == Stitcher::Result::Same ? scrollIdle_ + 1 : 0;
    // Nothing moves any more, content jumped, or the image reached a sane maximum.
    if (scrollIdle_ >= 3 || r == Stitcher::Result::NoMatch || stitcher_->image().height() > 30000) return finishScroll();
    x11_->scrollDown(scrollRect_.center(), scrollRect_.height() > 500 ? 3 : 1);
}

void App::finishScroll() {
    scrollTimer_.stop();
    const QImage img = stitcher_->image();
    stitcher_.reset();
    if (img.isNull()) done();
    else deliver(img);
}

void App::recognise(const QImage &image) {
    if (!hasProgram("tesseract"))
        return fail(L("Für die Texterkennung fehlt tesseract.\nArch: tesseract tesseract-data-deu\nUbuntu: tesseract-ocr tesseract-ocr-deu",
                      "Text recognition needs tesseract.\nArch: tesseract tesseract-data-eng\nUbuntu: tesseract-ocr"));
    auto *tmp = new QTemporaryFile(QDir::tempPath() + "/ss-ocr-XXXXXX.png", this);
    if (!tmp->open() || !image.save(tmp, "PNG") || !tmp->flush()) {
        delete tmp;
        return;
    }
    QProcess list;
    list.start("tesseract", {"--list-langs"});
    list.waitForFinished(3000);
    const QStringList installed = QString::fromUtf8(list.readAllStandardOutput()).split('\n');
    QStringList langs;
    for (auto l : {"deu", "eng"})
        if (installed.contains(l)) langs << l;
    auto *p = new QProcess(this);
    tmp->setParent(p);
    connect(p, &QProcess::finished, this, [this, p](int code) {
        const QString text = QString::fromUtf8(p->readAllStandardOutput()).trimmed();
        p->deleteLater();
        if (code != 0) return fail(L("Texterkennung fehlgeschlagen.", "Text recognition failed."));
        if (text.isEmpty()) return notify(L("Kein Text gefunden.", "No text found."));
        copyText(text);
        notify(L("Text kopiert: ", "Text copied: ") + text.left(120));
    });
    QStringList args{tmp->fileName(), "stdout"};
    if (!langs.isEmpty()) args << "-l" << langs.join('+');
    p->start("tesseract", args);
}

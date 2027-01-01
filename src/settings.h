#pragma once
#include <QDateTime>
#include <QKeySequence>
#include <QMap>
#include <QString>
#include "util.h"

enum class AfterCapture { Editor, Workspace, Nothing };
enum class Audio { None, System, Microphone };

/// Where a shortcut applies. The same key may be used once per scope; global keys apply everywhere.
enum class Scope { Global, Editor, Workspace, Picker };

struct HotkeyInfo {
    QString id, label;
    QKeySequence fallback;
    Scope scope = Scope::Global;
    QString group;
};

struct Settings {
    QString directory;
    QString pattern = "Screenshot_{date}_{time}";
    QString format = "png";
    int quality = 92;
    int delay = 0;
    AfterCapture after = AfterCapture::Editor;
    bool autoCopy = true;
    int fps = 30;
    Audio audio = Audio::None;
    ThemeMode theme = ThemeMode::Dark;
    QMap<QString, QKeySequence> hotkeys; // every shortcut of the app, by id

    static Settings load();
    void save() const;
    static const QList<HotkeyInfo> &hotkeyInfo();
    /// Shortcut as last loaded or saved.
    static QKeySequence shortcut(const QString &id);
    QMap<QString, QKeySequence> globalHotkeys() const;
    /// Id of another action that already uses this key in an overlapping scope, or empty.
    QString conflict(const QString &id, const QKeySequence &key) const;

    /// Returns an unused absolute path in `directory` (created if needed).
    QString newFilePath(const QString &suffix, const QDateTime &when = QDateTime::currentDateTime()) const;

    static bool autostart();
    static bool setAutostart(bool on);
};

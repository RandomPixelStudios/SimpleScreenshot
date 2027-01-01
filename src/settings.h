#pragma once
#include <QDateTime>
#include <QKeySequence>
#include <QMap>
#include <QString>

enum class AfterCapture { Editor, Workspace, Nothing };
enum class Audio { None, System, Microphone };

struct HotkeyInfo {
    QString id, label;
    QKeySequence fallback;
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
    QMap<QString, QKeySequence> hotkeys;

    static Settings load();
    void save() const;
    static const QList<HotkeyInfo> &hotkeyInfo();

    /// Returns an unused absolute path in `directory` (created if needed).
    QString newFilePath(const QString &suffix, const QDateTime &when = QDateTime::currentDateTime()) const;

    static bool autostart();
    static bool setAutostart(bool on);
};

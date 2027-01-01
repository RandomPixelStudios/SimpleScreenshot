#include "settings.h"
#include "util.h"
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>

const QList<HotkeyInfo> &Settings::hotkeyInfo() {
    static const QList<HotkeyInfo> list{
        {"region", L("Bereich aufnehmen", "Capture region"), QKeySequence("Print")},
        {"window", L("Fenster aufnehmen", "Capture window"), QKeySequence("Shift+Print")},
        {"full", L("Vollbild aufnehmen", "Capture full screen"), QKeySequence("Ctrl+Print")},
        {"repeat", L("Letzten Bereich wiederholen", "Repeat last region"), QKeySequence("Ctrl+Shift+Print")},
        {"record", L("Videoaufnahme starten/stoppen", "Start/stop recording"), QKeySequence("Meta+Print")},
    };
    return list;
}

Settings Settings::load() {
    QSettings q;
    Settings s;
    QString pics = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    if (pics.isEmpty()) pics = QDir::homePath();
    s.directory = q.value("directory", pics + "/SimpleScreenshot").toString();
    s.pattern = q.value("pattern", s.pattern).toString();
    s.format = q.value("format", s.format).toString();
    s.quality = qBound(1, q.value("quality", s.quality).toInt(), 100);
    s.delay = qBound(0, q.value("delay", 0).toInt(), 60);
    s.after = AfterCapture(qBound(0, q.value("after", 0).toInt(), 2));
    s.autoCopy = q.value("autoCopy", true).toBool();
    s.fps = qBound(5, q.value("fps", 30).toInt(), 60);
    s.audio = Audio(qBound(0, q.value("audio", 0).toInt(), 2));
    for (const auto &h : hotkeyInfo())
        s.hotkeys[h.id] = QKeySequence(q.value("hotkeys/" + h.id, h.fallback.toString()).toString());
    return s;
}

void Settings::save() const {
    QSettings q;
    q.setValue("directory", directory);
    q.setValue("pattern", pattern);
    q.setValue("format", format);
    q.setValue("quality", quality);
    q.setValue("delay", delay);
    q.setValue("after", int(after));
    q.setValue("autoCopy", autoCopy);
    q.setValue("fps", fps);
    q.setValue("audio", int(audio));
    for (auto it = hotkeys.begin(); it != hotkeys.end(); ++it)
        q.setValue("hotkeys/" + it.key(), it.value().toString());
}

QString Settings::newFilePath(const QString &suffix, const QDateTime &when) const {
    QString name = pattern;
    name.replace("{date}", when.toString("yyyy-MM-dd")).replace("{time}", when.toString("HH-mm-ss"));
    name.replace(QRegularExpression(R"([/\\\x00-\x1f])"), "_");
    while (name.startsWith('.')) name.remove(0, 1);
    if (name.trimmed().isEmpty()) name = "Screenshot";
    QDir dir(directory);
    dir.mkpath(".");
    QString path = dir.absoluteFilePath(name + '.' + suffix);
    for (int i = 2; QFile::exists(path); ++i)
        path = dir.absoluteFilePath(QString("%1-%2.%3").arg(name).arg(i).arg(suffix));
    return path;
}

static QString autostartFile() {
    return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + "/autostart/" + kAppId + ".desktop";
}

bool Settings::autostart() { return QFile::exists(autostartFile()); }

bool Settings::setAutostart(bool on) {
    const QString path = autostartFile();
    if (!on) return !QFile::exists(path) || QFile::remove(path);
    QDir().mkpath(QFileInfo(path).path());
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return false;
    return f.write(QString("[Desktop Entry]\nType=Application\nName=SimpleScreenshot\nIcon=%1\n"
                           "Exec=\"%2\" --background\n")
                       .arg(QLatin1String(kAppId), QCoreApplication::applicationFilePath()).toUtf8()) > 0;
}

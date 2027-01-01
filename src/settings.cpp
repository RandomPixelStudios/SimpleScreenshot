#include "settings.h"
#include "util.h"
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>

const QList<HotkeyInfo> &Settings::hotkeyInfo() {
    static const QList<HotkeyInfo> list = [] {
        QList<HotkeyInfo> l;
        QString group;
        Scope scope = Scope::Global;
        const auto add = [&](const char *id, const QString &label, const char *key = "") {
            l << HotkeyInfo{id, label, QKeySequence(key), scope, group};
        };
        group = L("Überall (auch wenn die App im Hintergrund läuft)", "Everywhere (even while the app is in the background)");
        add("region", L("Bereich aufnehmen", "Capture region"), "Print");
        add("window", L("Fenster aufnehmen", "Capture window"), "Shift+Print");
        add("full", L("Vollbild aufnehmen", "Capture full screen"), "Ctrl+Print");
        add("repeat", L("Letzten Bereich wiederholen", "Repeat last region"), "Ctrl+Shift+Print");
        add("scroll", L("Scrollenden Bereich aufnehmen", "Capture scrolling area"));
        add("record", L("Videoaufnahme starten/stoppen", "Start/stop recording"), "Meta+Print");
        add("ocr", L("Text vom Bildschirm kopieren", "Copy text from the screen"));
        add("color", L("Farbe bestimmen", "Pick colour"));
        add("clipboard", L("Bild aus der Zwischenablage bearbeiten", "Edit image from the clipboard"));
        add("pin", L("Bild aus der Zwischenablage anheften", "Pin image from the clipboard"));
        add("show", L("Übersicht öffnen", "Open workspace"));
        scope = Scope::Picker;
        group = L("Beim Auswählen eines Bereichs", "While selecting a region");
        add("pick.screen", L("Ganzen Bildschirm nehmen", "Take the whole screen"), "Return");
        add("pick.cancel", L("Abbrechen", "Cancel"), "Esc");
        scope = Scope::Editor;
        group = L("Editor: Werkzeuge", "Editor: tools");
        add("tool.select", L("Auswählen", "Select"), "V");
        add("tool.arrow", L("Pfeil", "Arrow"), "A");
        add("tool.line", L("Linie", "Line"), "L");
        add("tool.rect", L("Rechteck", "Rectangle"), "R");
        add("tool.ellipse", "Ellipse", "E");
        add("tool.pen", L("Stift", "Pen"), "P");
        add("tool.highlight", L("Textmarker", "Highlighter"), "H");
        add("tool.text", "Text", "T");
        add("tool.bubble", L("Sprechblase", "Speech bubble"), "G");
        add("tool.step", L("Nummerierung", "Numbered step"), "N");
        add("tool.blur", L("Weichzeichnen", "Blur"), "B");
        add("tool.pixelate", L("Verpixeln", "Pixelate"), "X");
        add("tool.spotlight", L("Hervorheben", "Spotlight"), "S");
        add("tool.magnifier", L("Lupe", "Magnifier"), "M");
        add("tool.crop", L("Zuschneiden", "Crop"), "C");
        group = L("Editor: Aktionen", "Editor: actions");
        add("edit.save", L("Speichern", "Save"), "Ctrl+S");
        add("edit.export", L("Exportieren als …", "Export as …"), "Ctrl+Shift+S");
        add("edit.copy", L("In Zwischenablage kopieren", "Copy to clipboard"), "Ctrl+C");
        add("edit.paste", L("Bild aus der Zwischenablage einfügen", "Insert image from the clipboard"), "Ctrl+V");
        add("edit.insert", L("Bilddatei einfügen …", "Insert image file …"), "Ctrl+I");
        add("edit.print", L("Drucken …", "Print …"), "Ctrl+P");
        add("edit.pin", L("Auf dem Bildschirm anheften", "Pin to the screen"), "Ctrl+Shift+P");
        add("edit.mail", L("Per E-Mail senden", "Send by email"), "Ctrl+M");
        add("edit.ocr", L("Text erkennen", "Recognise text"), "Ctrl+T");
        add("edit.undo", L("Rückgängig", "Undo"), "Ctrl+Z");
        add("edit.redo", L("Wiederholen", "Redo"), "Ctrl+Shift+Z");
        add("edit.delete", L("Objekt löschen", "Delete object"), "Del");
        add("edit.duplicate", L("Objekt duplizieren", "Duplicate object"), "Ctrl+D");
        add("edit.front", L("Objekt nach vorn", "Bring object to front"), "PgUp");
        add("edit.back", L("Objekt nach hinten", "Send object to back"), "PgDown");
        add("edit.resize", L("Bildgröße ändern …", "Resize image …"), "Ctrl+R");
        add("edit.rotateLeft", L("Nach links drehen", "Rotate left"), "Ctrl+Left");
        add("edit.rotateRight", L("Nach rechts drehen", "Rotate right"), "Ctrl+Right");
        add("edit.flipH", L("Waagerecht spiegeln", "Flip horizontally"));
        add("edit.flipV", L("Senkrecht spiegeln", "Flip vertically"));
        add("edit.zoomIn", L("Vergrößern", "Zoom in"), "Ctrl++");
        add("edit.zoomOut", L("Verkleinern", "Zoom out"), "Ctrl+-");
        add("edit.zoom100", L("Originalgröße", "Actual size"), "Ctrl+1");
        add("edit.fit", L("Einpassen", "Fit to window"), "Ctrl+0");
        add("edit.close", L("Editor schließen", "Close editor"), "Ctrl+W");
        scope = Scope::Workspace;
        group = L("Übersicht", "Workspace");
        add("ws.open", L("Öffnen", "Open"), "Return");
        add("ws.copy", L("Kopieren", "Copy"), "Ctrl+C");
        add("ws.pin", L("Auf dem Bildschirm anheften", "Pin to the screen"), "Ctrl+P");
        add("ws.document", L("Dokument erstellen …", "Create document …"), "Ctrl+D");
        add("ws.mail", L("Per E-Mail senden", "Send by email"), "Ctrl+M");
        add("ws.rename", L("Umbenennen …", "Rename …"), "F2");
        add("ws.delete", L("In den Papierkorb", "Move to trash"), "Del");
        add("ws.search", L("Suchen", "Search"), "Ctrl+F");
        add("ws.settings", L("Optionen", "Settings"), "Ctrl+,");
        return l;
    }();
    return list;
}

static QMap<QString, QKeySequence> active;

QKeySequence Settings::shortcut(const QString &id) {
    if (active.contains(id)) return active.value(id);
    for (const auto &h : hotkeyInfo())
        if (h.id == id) return h.fallback;
    return {};
}

QMap<QString, QKeySequence> Settings::globalHotkeys() const {
    QMap<QString, QKeySequence> out;
    for (const auto &h : hotkeyInfo())
        if (h.scope == Scope::Global) out[h.id] = hotkeys.value(h.id);
    return out;
}

QString Settings::conflict(const QString &id, const QKeySequence &key) const {
    if (key.isEmpty()) return {};
    Scope scope = Scope::Global;
    for (const auto &h : hotkeyInfo())
        if (h.id == id) scope = h.scope;
    for (const auto &h : hotkeyInfo())
        if (h.id != id && hotkeys.value(h.id) == key && (h.scope == scope || h.scope == Scope::Global || scope == Scope::Global)) return h.id;
    return {};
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
    s.theme = ThemeMode(qBound(0, q.value("theme", 0).toInt(), 2));
    active = s.hotkeys;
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
    q.setValue("theme", int(theme));
    active = hotkeys;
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

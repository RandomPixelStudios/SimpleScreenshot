#include "sway.h"
#include "util.h"
#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

static QByteArray ask(const QStringList &args, bool *ok = nullptr) {
    QProcess p;
    p.start("swaymsg", args);
    const bool good = p.waitForFinished(2000) && p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0;
    if (ok) *ok = good;
    return p.readAllStandardOutput();
}

bool Sway::running() { return isWayland() && qEnvironmentVariableIsSet("SWAYSOCK") && hasProgram("swaymsg"); }

Sway::Sway(QObject *parent) : QObject(parent) {
    connect(&watch_, &QProcess::readyReadStandardOutput, this, [this] {
        bool reloaded = false;
        while (watch_.canReadLine())
            reloaded |= QJsonDocument::fromJson(watch_.readLine()).object()["change"].toString() == "reload";
        if (!reloaded) return;
        bound_.clear();
        setHotkeys(QMap(keys_));
    });
    watch_.start("swaymsg", {"-r", "-m", "-t", "subscribe", R"(["workspace"])"});
}

Sway::~Sway() {
    unbind();
    watch_.disconnect();
    watch_.terminate();
    if (!watch_.waitForFinished(500)) watch_.kill();
}

QString Sway::combo(const QKeySequence &key) {
    if (key.isEmpty()) return {};
    const auto m = key[0].keyboardModifiers();
    QString out;
    if (m & Qt::ControlModifier) out += "Ctrl+";
    if (m & Qt::ShiftModifier) out += "Shift+";
    if (m & Qt::AltModifier) out += "Mod1+";
    if (m & Qt::MetaModifier) out += "Mod4+";
    const int k = key[0].key();
    static const QHash<int, const char *> names{
        {Qt::Key_Print, "Print"}, {Qt::Key_Pause, "Pause"}, {Qt::Key_ScrollLock, "Scroll_Lock"}, {Qt::Key_Insert, "Insert"},
        {Qt::Key_Delete, "Delete"}, {Qt::Key_Home, "Home"}, {Qt::Key_End, "End"}, {Qt::Key_PageUp, "Prior"}, {Qt::Key_PageDown, "Next"},
        {Qt::Key_Left, "Left"}, {Qt::Key_Right, "Right"}, {Qt::Key_Up, "Up"}, {Qt::Key_Down, "Down"}, {Qt::Key_Space, "space"},
        {Qt::Key_Return, "Return"}, {Qt::Key_Tab, "Tab"}, {Qt::Key_Backspace, "BackSpace"}, {Qt::Key_Escape, "Escape"}, {Qt::Key_Menu, "Menu"},
        {Qt::Key_VolumeDown, "XF86AudioLowerVolume"}, {Qt::Key_VolumeMute, "XF86AudioMute"}, {Qt::Key_VolumeUp, "XF86AudioRaiseVolume"},
        {Qt::Key_MediaPlay, "XF86AudioPlay"}, {Qt::Key_MediaTogglePlayPause, "XF86AudioPlay"}, {Qt::Key_MediaStop, "XF86AudioStop"},
        {Qt::Key_MediaPrevious, "XF86AudioPrev"}, {Qt::Key_MediaNext, "XF86AudioNext"}};
    if (names.contains(k)) return out + names[k];
    if (k >= Qt::Key_F1 && k <= Qt::Key_F35) return out + QString("F%1").arg(k - Qt::Key_F1 + 1);
    if ((k >= Qt::Key_0 && k <= Qt::Key_9) || (k >= Qt::Key_A && k <= Qt::Key_Z)) return out + QChar(k).toLower();
    if (k > 0x20 && k <= 0xff) return out + QString("U%1").arg(uint(QChar(k).toLower().unicode()), 4, 16, QChar('0')); // xkb name by code point
    return {};
}

void Sway::unbind() {
    for (const auto &c : std::as_const(bound_)) ask({"--", "unbindsym " + c});
    bound_.clear();
}

QStringList Sway::setHotkeys(const QMap<QString, QKeySequence> &keys) {
    unbind();
    keys_ = keys;
    QStringList failed;
    for (auto it = keys.begin(); it != keys.end(); ++it) {
        if (it.value().isEmpty()) continue;
        const QString c = combo(it.value());
        bool ok = !c.isEmpty();
        if (ok) ask({"--", QString("bindsym --no-warn %1 exec \"'%2' %3\"").arg(c, QCoreApplication::applicationFilePath(), it.key())}, &ok);
        if (ok) bound_ << c;
        else failed << it.key();
    }
    return failed;
}

static void collect(const QJsonObject &node, QList<QRect> &out) {
    const auto rect = [](const QJsonValue &v) {
        const auto o = v.toObject();
        return QRect(o["x"].toInt(), o["y"].toInt(), o["width"].toInt(), o["height"].toInt());
    };
    const auto floating = node["floating_nodes"].toArray(), nodes = node["nodes"].toArray();
    for (auto i = floating.size(); i-- > 0;) collect(floating[i].toObject(), out); // floating windows are on top
    for (const auto &n : nodes) collect(n.toObject(), out);
    if (node["pid"].isDouble() && nodes.isEmpty() && node["visible"].toBool()) {
        out << rect(node["rect"]);
    }
}

QList<QRect> Sway::parseWindows(const QByteArray &tree) {
    QList<QRect> out;
    collect(QJsonDocument::fromJson(tree).object(), out);
    return out;
}

QList<QRect> Sway::windows() { return parseWindows(ask({"-r", "-t", "get_tree"})); }

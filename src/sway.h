#pragma once
#include <QKeySequence>
#include <QMap>
#include <QObject>
#include <QProcess>
#include <QRect>

/// Sway has no portal for global shortcuts, but can be asked directly through swaymsg.
class Sway : public QObject {
    Q_OBJECT
public:
    explicit Sway(QObject *parent = nullptr);
    ~Sway() override;
    static bool running();
    /// Binds the keys until the app ends. Returns the ids Sway refused.
    QStringList setHotkeys(const QMap<QString, QKeySequence> &keys);
    /// Visible windows in logical coordinates, topmost first.
    static QList<QRect> windows();
    static QList<QRect> parseWindows(const QByteArray &tree);
    static QString combo(const QKeySequence &key);
private:
    void unbind();
    QMap<QString, QKeySequence> keys_;
    QStringList bound_;
    QProcess watch_; // a config reload drops our bindings
};

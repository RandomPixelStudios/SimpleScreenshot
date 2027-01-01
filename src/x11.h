#pragma once
#include <QKeySequence>
#include <QMap>
#include <QObject>
#include <QRect>

struct xcb_connection_t;

/// Small X11 backend on its own connection, independent of Qt's event handling.
class X11 : public QObject {
    Q_OBJECT
public:
    explicit X11(QObject *parent = nullptr);
    ~X11() override;
    bool valid() const { return conn_; }

    /// Visible top-level windows in native root coordinates, topmost first.
    QList<QRect> windows() const;
    /// Moves the pointer there and turns the wheel down by the given number of notches.
    void scrollDown(const QPoint &native, int notches);
    /// Replaces all global hotkeys. Returns the ids that could not be grabbed.
    QStringList setHotkeys(const QMap<QString, QKeySequence> &keys);
Q_SIGNALS:
    void hotkey(const QString &id);
private:
    struct Grab { quint8 code; quint16 mods; QString id; };
    void readEvents();
    void ungrab();
    xcb_connection_t *conn_ = nullptr;
    quint32 root_ = 0;
    QList<Grab> grabs_;
};

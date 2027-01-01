#pragma once
#include <QDBusObjectPath>
#include <QDBusUnixFileDescriptor>
#include <QKeySequence>
#include <QMap>
#include <QObject>
#include <QVariantMap>
#include <functional>

/// Helpers for org.freedesktop.portal.*, the standard capture API on Wayland.
namespace portal {
/// code: 0 = ok, 1 = cancelled by the user, 2 = other failure, 3 = the call itself failed
using Callback = std::function<void(uint code, const QVariantMap &results)>;
void registerApp();
void request(QObject *owner, const QString &iface, const QString &method, QVariantList args,
             QVariantMap options, Callback cb);
QString newToken();
void closeSession(const QString &handle);
QDBusUnixFileDescriptor openPipeWire(const QString &session);
}

class PortalRequest : public QObject {
    Q_OBJECT
public:
    PortalRequest(QObject *owner, portal::Callback cb) : QObject(owner), cb_(std::move(cb)) {}
    void finish(uint code, const QVariantMap &results);
public Q_SLOTS:
    void onResponse(uint code, const QVariantMap &results) { finish(code, results); }
private:
    portal::Callback cb_;
};

/// Global shortcuts through the portal (KDE, Hyprland, GNOME 48+).
class PortalHotkeys : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
    void bind(const QMap<QString, QKeySequence> &keys);
Q_SIGNALS:
    void activated(const QString &id);
    void failed();
private Q_SLOTS:
    void onActivated(const QDBusObjectPath &session, const QString &id, qulonglong time, const QVariantMap &options);
private:
    QString session_;
};

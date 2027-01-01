#include "portal.h"
#include "settings.h"
#include "util.h"
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDBusReply>
#include <QRandomGenerator>

static const QString kService = "org.freedesktop.portal.Desktop";
static const QString kPath = "/org/freedesktop/portal/desktop";

struct Shortcut {
    QString id;
    QVariantMap props;
};
Q_DECLARE_METATYPE(Shortcut)
QDBusArgument &operator<<(QDBusArgument &a, const Shortcut &s) {
    a.beginStructure();
    a << s.id << s.props;
    a.endStructure();
    return a;
}
const QDBusArgument &operator>>(const QDBusArgument &a, Shortcut &s) {
    a.beginStructure();
    a >> s.id >> s.props;
    a.endStructure();
    return a;
}

void PortalRequest::finish(uint code, const QVariantMap &results) {
    if (!cb_) return;
    auto cb = std::exchange(cb_, nullptr);
    deleteLater();
    cb(code, results);
}

QString portal::newToken() { return QString("ss%1").arg(QRandomGenerator::global()->generate()); }

void portal::registerApp() {
    // Unsandboxed apps announce their id so that permissions and shortcuts persist (portal >= 1.20).
    auto m = QDBusMessage::createMethodCall(kService, kPath, "org.freedesktop.host.portal.Registry", "Register");
    m << QString(kAppId) << QVariantMap{};
    QDBusConnection::sessionBus().call(m, QDBus::Block, 1000);
}

void portal::request(QObject *owner, const QString &iface, const QString &method, QVariantList args,
                     QVariantMap options, Callback cb) {
    auto bus = QDBusConnection::sessionBus();
    auto *req = new PortalRequest(owner, std::move(cb));
    const QString token = newToken(), sender = bus.baseService().mid(1).replace('.', '_');
    // Subscribe before calling: the response may arrive before the method reply.
    bus.connect(kService, QString("%1/request/%2/%3").arg(kPath, sender, token),
                "org.freedesktop.portal.Request", "Response", req, SLOT(onResponse(uint,QVariantMap)));
    options["handle_token"] = token;
    args << options;
    auto msg = QDBusMessage::createMethodCall(kService, kPath, "org.freedesktop.portal." + iface, method);
    msg.setArguments(args);
    auto *watch = new QDBusPendingCallWatcher(bus.asyncCall(msg), req);
    QObject::connect(watch, &QDBusPendingCallWatcher::finished, req, [req, method](QDBusPendingCallWatcher *w) {
        if (!w->isError()) return;
        qWarning("portal %s: %s", qPrintable(method), qPrintable(w->error().message()));
        req->finish(3, {});
    });
}

void portal::closeSession(const QString &handle) {
    if (handle.isEmpty()) return;
    QDBusConnection::sessionBus().asyncCall(
        QDBusMessage::createMethodCall(kService, handle, "org.freedesktop.portal.Session", "Close"));
}

QDBusUnixFileDescriptor portal::openPipeWire(const QString &session) {
    auto m = QDBusMessage::createMethodCall(kService, kPath, "org.freedesktop.portal.ScreenCast", "OpenPipeWireRemote");
    m << QVariant::fromValue(QDBusObjectPath(session)) << QVariantMap{};
    const QDBusReply<QDBusUnixFileDescriptor> r = QDBusConnection::sessionBus().call(m, QDBus::Block, 5000);
    return r.isValid() ? r.value() : QDBusUnixFileDescriptor();
}

// Syntax of the XDG shortcuts specification, e.g. "CTRL+SHIFT+Print".
static QString trigger(const QKeySequence &seq) {
    QStringList parts = seq.toString(QKeySequence::PortableText).split('+', Qt::SkipEmptyParts);
    for (auto &p : parts) {
        if (p == "Ctrl") p = "CTRL";
        else if (p == "Shift") p = "SHIFT";
        else if (p == "Alt") p = "ALT";
        else if (p == "Meta") p = "LOGO";
        else if (p.size() == 1) p = p.toLower();
    }
    return parts.join('+');
}

void PortalHotkeys::bind(const QMap<QString, QKeySequence> &keys) {
    qDBusRegisterMetaType<Shortcut>();
    qDBusRegisterMetaType<QList<Shortcut>>();
    portal::closeSession(session_);
    session_.clear();
    QDBusConnection::sessionBus().connect(
        kService, kPath, "org.freedesktop.portal.GlobalShortcuts", "Activated", this,
        SLOT(onActivated(QDBusObjectPath,QString,qulonglong,QVariantMap)));
    portal::request(this, "GlobalShortcuts", "CreateSession", {}, {{"session_handle_token", portal::newToken()}},
                    [this, keys](uint code, const QVariantMap &res) {
        if (code) {
            Q_EMIT failed();
            return;
        }
        session_ = res.value("session_handle").toString();
        QList<Shortcut> list;
        for (const auto &info : Settings::hotkeyInfo())
            if (const auto seq = keys.value(info.id); !seq.isEmpty())
                list << Shortcut{info.id, {{"description", info.label}, {"preferred_trigger", trigger(seq)}}};
        portal::request(this, "GlobalShortcuts", "BindShortcuts",
                        {QVariant::fromValue(QDBusObjectPath(session_)), QVariant::fromValue(list), QString()}, {},
                        [this](uint c, const QVariantMap &) { if (c) Q_EMIT failed(); });
    });
}

void PortalHotkeys::onActivated(const QDBusObjectPath &session, const QString &id, qulonglong, const QVariantMap &) {
    if (session.path() == session_) Q_EMIT activated(id);
}

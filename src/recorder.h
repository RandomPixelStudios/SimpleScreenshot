#pragma once
#include "settings.h"
#include <QObject>
#include <QProcess>
#include <QRect>
#include <QVariantMap>

/// Screen recorder. X11 uses ffmpeg, Wayland uses the ScreenCast portal with GStreamer.
class Recorder : public QObject {
    Q_OBJECT
public:
    explicit Recorder(QObject *parent = nullptr);
    ~Recorder() override;
    bool active() const { return state_ != State::Idle; }

    void startX11(const QRect &native, const Settings &settings);
    /// Region on wlroots compositors, in logical coordinates. Needs wf-recorder.
    void startWlroots(const QRect &logical, const Settings &settings);
    void startWayland(const Settings &settings);
    void stop();
    static QStringList x11Arguments(const QRect &native, const Settings &settings, const QString &output);
Q_SIGNALS:
    void started();
    /// An empty error with an empty path means the user cancelled.
    void finished(const QString &path, const QString &error);
private:
    enum class State { Idle, Starting, Running, Stopping };
    void run(const QString &program, const QStringList &args, int inheritFd = -1);
    void startStream(const QVariantMap &results, const Settings &settings);
    void end(const QString &path, const QString &error);

    State state_ = State::Idle;
    QProcess *process_ = nullptr;
    QString output_, session_;
};

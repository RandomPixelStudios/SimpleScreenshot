#include "recorder.h"
#include "portal.h"
#include "util.h"
#include <QDBusArgument>
#include <QFileInfo>
#include <QTimer>
#include <csignal>
#include <fcntl.h>

Recorder::Recorder(QObject *parent) : QObject(parent) {}

Recorder::~Recorder() {
    if (!process_) return;
    process_->disconnect(this);
    ::kill(pid_t(process_->processId()), SIGINT); // lets the muxer finalise the file
    if (!process_->waitForFinished(4000)) process_->kill();
}

void Recorder::end(const QString &path, const QString &error) {
    state_ = State::Idle;
    portal::closeSession(std::exchange(session_, {}));
    Q_EMIT finished(path, error);
}

void Recorder::run(const QString &program, const QStringList &args, int fd) {
    process_ = new QProcess(this);
    process_->setProcessChannelMode(QProcess::MergedChannels);
    if (fd >= 0) process_->setChildProcessModifier([fd] { ::fcntl(fd, F_SETFD, 0); });
    connect(process_, &QProcess::started, this, [this] {
        state_ = State::Running;
        Q_EMIT started();
    });
    connect(process_, &QProcess::errorOccurred, this, [this, program](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart) return;
        std::exchange(process_, nullptr)->deleteLater();
        end({}, L("Programm fehlt: ", "Missing program: ") + program);
    });
    connect(process_, &QProcess::finished, this, [this] {
        const QString log = QString::fromLocal8Bit(process_->readAll()).right(600).trimmed();
        std::exchange(process_, nullptr)->deleteLater();
        const bool wanted = state_ == State::Stopping, exists = QFileInfo(output_).size() > 0;
        if (wanted && exists) return end(output_, {});
        if (!exists) QFile::remove(output_);
        end({}, L("Die Aufnahme wurde unerwartet beendet.\n", "The recording ended unexpectedly.\n") + log);
    });
    process_->start(program, args);
}

QStringList Recorder::x11Arguments(const QRect &r, const Settings &s, const QString &output) {
    QStringList a{"-hide_banner", "-nostdin", "-loglevel", "error", "-nostats", "-y", "-f", "x11grab",
                  "-framerate", QString::number(s.fps), "-video_size", QString("%1x%2").arg(r.width() & ~1).arg(r.height() & ~1),
                  "-i", QString("%1+%2,%3").arg(qEnvironmentVariable("DISPLAY", ":0")).arg(r.x()).arg(r.y())};
    if (s.audio != Audio::None)
        a << "-f" << "pulse" << "-i"
          << (s.audio == Audio::System ? "@DEFAULT_MONITOR@" : "@DEFAULT_SOURCE@") << "-c:a" << "aac" << "-b:a" << "160k";
    a << "-c:v" << "libx264" << "-preset" << "veryfast" << "-crf" << "21" << "-pix_fmt" << "yuv420p"
      << "-movflags" << "+faststart" << output;
    return a;
}

void Recorder::startX11(const QRect &native, const Settings &s) {
    if (active() || native.width() < 2 || native.height() < 2) return;
    state_ = State::Starting;
    output_ = s.newFilePath("mp4");
    run("ffmpeg", x11Arguments(native, s, output_));
}

void Recorder::startWlroots(const QRect &r, const Settings &s) {
    if (active() || r.width() < 2 || r.height() < 2) return;
    state_ = State::Starting;
    output_ = s.newFilePath("mp4");
    QStringList a{"-y", "-D", "-r", QString::number(s.fps), "-g", QString("%1,%2 %3x%4").arg(r.x()).arg(r.y()).arg(r.width() & ~1).arg(r.height() & ~1),
                  "-c", "libx264", "-x", "yuv420p", "-p", "preset=veryfast", "-p", "crf=21", "-f", output_};
    if (s.audio != Audio::None) a << (s.audio == Audio::System ? "--audio=@DEFAULT_MONITOR@" : "--audio=@DEFAULT_SOURCE@");
    run("wf-recorder", a);
}

void Recorder::startWayland(const Settings &s) {
    if (active()) return;
    state_ = State::Starting;
    const auto failed = [this](uint code) {
        if (!code) return false;
        end({}, code == 1 ? QString() : L("Das Desktop-Portal unterstützt hier keine Bildschirmaufnahme. Unter Sway hilft das Paket wf-recorder.",
                                          "The desktop portal does not support screen recording here. On Sway install the package wf-recorder."));
        return true;
    };
    portal::request(this, "ScreenCast", "CreateSession", {}, {{"session_handle_token", portal::newToken()}},
                    [this, s, failed](uint code, const QVariantMap &res) {
        if (failed(code)) return;
        session_ = res.value("session_handle").toString();
        const QVariant handle = QVariant::fromValue(QDBusObjectPath(session_));
        // types: monitor | window, cursor_mode: embedded
        portal::request(this, "ScreenCast", "SelectSources", {handle}, {{"types", 3u}, {"cursor_mode", 2u}},
                        [this, s, failed, handle](uint c, const QVariantMap &) {
            if (failed(c)) return;
            portal::request(this, "ScreenCast", "Start", {handle, QString()}, {},
                            [this, s, failed](uint c2, const QVariantMap &r) {
                if (!failed(c2)) startStream(r, s);
            });
        });
    });
}

static QString firstElement(const QStringList &names) {
    for (const auto &n : names)
        if (QProcess::execute("gst-inspect-1.0", {"--exists", n}) == 0) return n;
    return {};
}

void Recorder::startStream(const QVariantMap &results, const Settings &s) {
    uint node = 0;
    const auto arg = results.value("streams").value<QDBusArgument>();
    if (arg.currentType() == QDBusArgument::ArrayType) {
        arg.beginArray();
        if (!arg.atEnd()) {
            QVariantMap props;
            arg.beginStructure();
            arg >> node >> props;
            arg.endStructure();
        }
        arg.endArray();
    }
    const auto fd = portal::openPipeWire(session_);
    if (!node || !fd.isValid()) return end({}, L("Kein Videostrom erhalten.", "No video stream received."));
    if (!hasProgram("gst-launch-1.0") || !hasProgram("gst-inspect-1.0"))
        return end({}, L("GStreamer-Werkzeuge fehlen (Ubuntu: gstreamer1.0-tools).", "GStreamer tools are missing (Ubuntu: gstreamer1.0-tools)."));

    const QString enc = firstElement({"x264enc", "openh264enc", "vp8enc"});
    if (enc.isEmpty() || firstElement({"pipewiresrc"}).isEmpty())
        return end({}, L("GStreamer-Plugins fehlen: pipewire sowie good und ugly.", "GStreamer plugins are missing: pipewire plus good and ugly."));
    const bool webm = enc == "vp8enc";
    output_ = s.newFilePath(webm ? "webm" : "mp4");
    QStringList a{"-e", "-q", webm ? "webmmux" : "mp4mux", "name=mux", "!", "filesink", "location=" + output_,
                  "pipewiresrc", QString("fd=%1").arg(fd.fileDescriptor()), QString("path=%1").arg(node),
                  "do-timestamp=true", "keepalive-time=1000", "!", "queue", "!", "videorate", "!",
                  QString("video/x-raw,framerate=%1/1").arg(s.fps), "!", "videoconvert", "!"};
    if (enc == "x264enc") 
        a << "video/x-raw,format=I420" << "!" << "x264enc" << "speed-preset=veryfast" << "pass=qual" << "quantizer=21" << "!" << "h264parse";
    else if (webm) a << "vp8enc" << "deadline=1" << "cpu-used=6" << "target-bitrate=8000000";
    else a << "openh264enc" << "bitrate=8000000" << "!" << "h264parse";
    a << "!" << "queue" << "!" << "mux.";
    if (s.audio != Audio::None) {
        const QString aenc = webm ? firstElement({"opusenc", "vorbisenc"}) : firstElement({"fdkaacenc", "avenc_aac", "voaacenc", "lamemp3enc", "opusenc"});
        if (!aenc.isEmpty()) {
            a << "pulsesrc" << QString("device=%1").arg(s.audio == Audio::System ? "@DEFAULT_MONITOR@" : "@DEFAULT_SOURCE@")
              << "!" << "queue" << "!" << "audioconvert" << "!" << "audioresample" << "!" << aenc;
            if (aenc.contains("aac")) a << "!" << "aacparse";
            a << "!" << "queue" << "!" << "mux.";
        }
    }
    run("gst-launch-1.0", a, fd.fileDescriptor());
    process_->waitForStarted(3000); // fd must stay open until the child has inherited it
}

void Recorder::stop() {
    if (state_ != State::Running || !process_) return;
    state_ = State::Stopping;
    ::kill(pid_t(process_->processId()), SIGINT);
    QTimer::singleShot(15000, process_, [p = process_] { p->kill(); });
}

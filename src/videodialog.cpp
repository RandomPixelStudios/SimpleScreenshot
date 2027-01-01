#include "videodialog.h"
#include "util.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileInfo>
#include <QFormLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QSlider>
#include <cmath>

QStringList videoEditArguments(const QString &in, const QString &out, const VideoEdit &e) {
    const auto num = [](double v) { return QString::number(v, 'f', 3); };
    QStringList a{"-nostdin", "-loglevel", "error", "-y", "-ss", num(e.start), "-t", num(e.end - e.start), "-i", in};
    const QString pts = QString("setpts=(PTS-STARTPTS)/%1").arg(num(e.speed));
    if (e.gif)
        return a << "-filter_complex" << pts + ",fps=12,scale='min(960,iw)':-2:flags=lanczos,split[a][b];[a]palettegen[p];[b][p]paletteuse" << out;
    a << "-vf" << pts << "-c:v" << "libx264" << "-preset" << "veryfast" << "-crf" << "20" << "-pix_fmt" << "yuv420p";
    if (e.mute || !e.hasAudio) {
        a << "-an";
    } else {
        QStringList tempo; // one atempo filter handles 0.5 to 2 in every ffmpeg version
        double s = e.speed;
        for (; s > 2; s /= 2) tempo << "atempo=2";
        for (; s < 0.5; s *= 2) tempo << "atempo=0.5";
        tempo << "atempo=" + num(s);
        a << "-af" << tempo.join(',') << "-c:a" << "aac" << "-b:a" << "160k";
    }
    return a << "-movflags" << "+faststart" << out;
}

VideoDialog::VideoDialog(const QString &path, QWidget *parent) : QDialog(parent), path_(path) {
    setWindowTitle(L("Video bearbeiten", "Edit video") + " – " + QFileInfo(path).fileName());
    QProcess probe;
    probe.start("ffprobe", {"-v", "error", "-show_entries", "format=duration:stream=codec_type", "-of", "json", path});
    probe.waitForFinished(5000);
    const auto o = QJsonDocument::fromJson(probe.readAllStandardOutput()).object();
    const double length = o["format"].toObject()["duration"].toString().toDouble();
    bool audio = false;
    for (const auto &s : o["streams"].toArray()) audio |= s.toObject()["codec_type"].toString() == "audio";

    picture_ = new QLabel;
    picture_->setFixedSize(640, 360);
    picture_->setAlignment(Qt::AlignCenter);
    picture_->setStyleSheet("background:black;border-radius:6px");
    auto *pos = new QSlider(Qt::Horizontal);
    pos->setRange(0, qMax(1, int(length * 100)));
    auto *now = new QLabel;
    auto *from = new QDoubleSpinBox, *to = new QDoubleSpinBox;
    for (auto *s : {from, to}) {
        s->setRange(0, std::floor(length * 100) / 100);
        s->setButtonSymbols(QAbstractSpinBox::NoButtons);
        s->setSuffix(" s");
        s->setSingleStep(0.1);
        connect(s, &QDoubleSpinBox::valueChanged, this, [pos](double v) { pos->setValue(qRound(v * 100)); });
    }
    to->setValue(to->maximum());
    connect(pos, &QSlider::valueChanged, this, [=, this](int v) {
        now->setText(QString("%1 s").arg(v / 100.0, 0, 'f', 2));
        preview(v / 100.0);
    });
    const auto take = [=, this](const QString &text, QDoubleSpinBox *target) {
        auto *b = new QPushButton(text);
        b->setAutoDefault(false);
        connect(b, &QPushButton::clicked, this, [=] { target->setValue(pos->value() / 100.0); });
        auto *r = new QHBoxLayout;
        r->addWidget(target, 1);
        r->addWidget(b);
        return r;
    };
    auto *speed = new QComboBox;
    for (double f : {0.5, 1.0, 1.5, 2.0, 4.0}) speed->addItem(QString("%1×").arg(f), f);
    speed->setCurrentIndex(1);
    auto *mute = new QCheckBox(L("Ton entfernen", "Remove sound"));
    mute->setEnabled(audio);
    if (!audio) mute->setText(L("Das Video hat keinen Ton", "The video has no sound"));
    auto *format = new QComboBox;
    format->addItems({"MP4", "GIF"});
    connect(format, &QComboBox::currentIndexChanged, mute, [=](int i) { mute->setEnabled(audio && i == 0); });
    auto *form = new QFormLayout;
    form->setVerticalSpacing(10);
    form->addRow(L("Anfang", "Start"), take(L("Aktuelle Stelle", "Current position"), from));
    form->addRow(L("Ende", "End"), take(L("Aktuelle Stelle", "Current position"), to));
    form->addRow(L("Geschwindigkeit", "Speed"), speed);
    form->addRow("Format", format);
    form->addRow({}, mute);
    status_ = new QLabel(L("Das Original bleibt erhalten, es entsteht eine neue Datei.", "The original is kept, a new file is created."));
    status_->setObjectName("hint");
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
    go_ = buttons->addButton(L("Erstellen", "Create"), QDialogButtonBox::AcceptRole);
    go_->setDefault(true);
    go_->setEnabled(length > 0);
    if (length <= 0) status_->setText(L("Das Video lässt sich nicht lesen.", "The video cannot be read."));
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, this, [=, this] {
        if (to->value() - from->value() < 0.1) {
            status_->setText(L("Das Ende muss nach dem Anfang liegen.", "The end must be after the start."));
            return;
        }
        run({from->value(), to->value(), speed->currentData().toDouble(), mute->isChecked(), audio, format->currentIndex() == 1});
    });
    auto *bar = new QHBoxLayout;
    bar->addWidget(pos, 1);
    bar->addWidget(now);
    now->setMinimumWidth(64);
    auto *box = new QVBoxLayout(this);
    box->setContentsMargins(18, 18, 18, 14);
    box->setSpacing(12);
    box->addWidget(picture_, 0, Qt::AlignHCenter);
    box->addLayout(bar);
    box->addLayout(form);
    box->addWidget(status_);
    box->addWidget(buttons);
    pos->setValue(0);
    now->setText("0.00 s");
    preview(0);
}

void VideoDialog::preview(double second) { // only the latest request matters while the slider moves
    wanted_ = second;
    if (loading_) return;
    loading_ = true;
    auto *p = new QProcess(this);
    const auto done = [this, p, second] {
        const QImage img = QImage::fromData(p->readAllStandardOutput());
        if (!img.isNull()) picture_->setPixmap(QPixmap::fromImage(img.scaled(picture_->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation)));
        p->deleteLater();
        loading_ = false;
        if (wanted_ != second) preview(wanted_);
    };
    connect(p, &QProcess::finished, this, done);
    connect(p, &QProcess::errorOccurred, this, [done](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) done(); });
    p->start("ffmpeg", {"-nostdin", "-loglevel", "error", "-ss", QString::number(second, 'f', 3), "-i", path_, "-frames:v", "1", "-f", "image2pipe", "-c:v", "png", "-"});
}

void VideoDialog::run(const VideoEdit &e) {
    const QFileInfo fi(path_);
    QString out;
    for (int n = 1; out.isEmpty() || QFile::exists(out); ++n)
        out = QString("%1/%2-edit%3.%4").arg(fi.path(), fi.completeBaseName()).arg(n).arg(e.gif ? "gif" : "mp4");
    go_->setEnabled(false);
    status_->setText(L("Wird erstellt …", "Creating …"));
    auto *p = new QProcess(this);
    connect(this, &QDialog::rejected, p, [p, out] {
        p->disconnect();
        p->kill();
        p->waitForFinished(2000);
        QFile::remove(out);
    });
    const auto fail = [this, out](const QString &why) {
        QFile::remove(out);
        go_->setEnabled(true);
        status_->setText(L("Das hat nicht geklappt: ", "That did not work: ") + why.trimmed().right(200));
    };
    connect(p, &QProcess::finished, this, [=, this](int code, QProcess::ExitStatus st) {
        p->deleteLater();
        if (code != 0 || st != QProcess::NormalExit) return fail(QString::fromLocal8Bit(p->readAllStandardError()));
        Q_EMIT written(out);
        accept();
    });
    connect(p, &QProcess::errorOccurred, this, [=](QProcess::ProcessError err) { if (err == QProcess::FailedToStart) fail("ffmpeg"); });
    p->start("ffmpeg", videoEditArguments(path_, out, e));
}

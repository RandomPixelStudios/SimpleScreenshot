#include "capture.h"
#include "portal.h"
#include "sway.h"
#include "util.h"
#include <QFile>
#include <QGuiApplication>
#include <QPainter>
#include <QPixmap>
#include <QProcess>
#include <QUrl>

Shot splitDesktop(const QImage &full) {
    Shot shot{full, {}};
    QRect v;
    for (auto *s : QGuiApplication::screens()) v |= s->geometry();
    const qreal sx = qreal(full.width()) / v.width(), sy = qreal(full.height()) / v.height();
    for (auto *s : QGuiApplication::screens()) {
        const QRect g = s->geometry().translated(-v.topLeft());
        const QRect px(qRound(g.x() * sx), qRound(g.y() * sy), qRound(g.width() * sx), qRound(g.height() * sy));
        shot.pieces << Shot::Piece{s, full.copy(px & full.rect())};
    }
    return shot;
}

static Shot grabX11() {
    Shot shot;
    QRect bounds;
    for (auto *s : QGuiApplication::screens()) {
        QImage img = s->grabWindow(0).toImage().convertToFormat(QImage::Format_RGB32);
        img.setDevicePixelRatio(1);
        // With scaling, Qt keeps the native origin and only divides the size.
        bounds |= QRect(s->geometry().topLeft(), img.size());
        shot.pieces << Shot::Piece{s, img};
    }
    if (shot.pieces.size() == 1) {
        shot.full = shot.pieces[0].image;
        return shot;
    }
    shot.full = QImage(bounds.size(), QImage::Format_RGB32);
    shot.full.fill(Qt::black);
    QPainter p(&shot.full);
    for (const auto &piece : std::as_const(shot.pieces))
        p.drawImage(piece.screen->geometry().topLeft() - bounds.topLeft(), piece.image);
    return shot;
}

static void grabGrim(QObject *owner, ShotCallback cb) { // wlroots compositors without a working portal
    auto *p = new QProcess(owner);
    QObject::connect(p, &QProcess::finished, owner, [p, cb] {
        const QImage img = QImage::fromData(p->readAllStandardOutput());
        p->deleteLater();
        if (img.isNull()) cb({}, L("grim konnte den Bildschirm nicht aufnehmen.", "grim could not capture the screen."));
        else cb(splitDesktop(img), {});
    });
    p->start("grim", {"-t", "png", "-"});
}

void grabDesktop(QObject *owner, bool interactive, ShotCallback cb) {
    if (!isWayland()) {
        const Shot s = grabX11();
        cb(s, s.full.isNull() ? L("Der Bildschirm konnte nicht aufgenommen werden.", "The screen could not be captured.") : QString());
        return;
    }
    if (Sway::running() && !interactive && hasProgram("grim")) return grabGrim(owner, cb);
    portal::request(owner, "Screenshot", "Screenshot", {QString()}, {{"interactive", interactive}},
                    [owner, interactive, cb](uint code, const QVariantMap &res) {
        if (code == 1) return cb({}, {});
        const QString file = QUrl(res.value("uri").toString()).toLocalFile();
        const QImage img(file);
        if (code == 0 && !img.isNull()) {
            // The portal wrote this file only for our request. In interactive mode the user may want it.
            if (!interactive) QFile::remove(file);
            return cb(interactive ? Shot{img, {}} : splitDesktop(img), {});
        }
        if (!interactive && hasProgram("grim")) return grabGrim(owner, cb);
        if (Sway::running()) return cb({}, L("Unter Sway wird das Programm „grim“ gebraucht. Bitte das Paket grim installieren.",
                                             "Sway needs the program “grim”. Please install the package grim."));
        cb({}, L("Das Desktop-Portal hat kein Bildschirmfoto geliefert. Bitte das zum Desktop passende Paket "
                 "installieren: xdg-desktop-portal-gnome, -kde, -hyprland oder -wlr.",
                 "The desktop portal did not deliver a screenshot. Please install the package for your desktop: "
                 "xdg-desktop-portal-gnome, -kde, -hyprland or -wlr."));
    });
}

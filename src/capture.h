#pragma once
#include <QImage>
#include <QPointer>
#include <QScreen>
#include <functional>

/// A frozen picture of the whole desktop, split by monitor. All images use device pixels.
struct Shot {
    struct Piece {
        QPointer<QScreen> screen;
        QImage image;
    };
    QImage full;
    QList<Piece> pieces;
};

using ShotCallback = std::function<void(const Shot &shot, const QString &error)>;

/// Grabs asynchronously. An empty shot with an empty error means the user cancelled.
/// `interactive` shows the desktop's own dialog (Wayland only, used for single windows).
void grabDesktop(QObject *owner, bool interactive, ShotCallback cb);

/// Cuts an image of the complete virtual desktop into monitors.
Shot splitDesktop(const QImage &full);

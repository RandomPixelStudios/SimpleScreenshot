#pragma once
#include "capture.h"
#include <QObject>
#include <QWidget>

struct Selection {
    QPointer<QScreen> screen;
    QRect pixels;  // within the monitor, in device pixels
    QSize monitor; // size of the whole monitor in device pixels
    QImage image;
    QColor color;  // colour picker only
    /// Position in X11 root coordinates.
    /// Position in Wayland's scaled desktop coordinates.
    QRect logical() const {
        if (!screen || monitor.isEmpty()) return {};
        const QRect g = screen->geometry();
        const double f = double(g.width()) / monitor.width();
        return QRectF(g.x() + pixels.x() * f, g.y() + pixels.y() * f, pixels.width() * f, pixels.height() * f).toRect();
    }
    QRect native() const { return pixels.translated(screen ? screen->geometry().topLeft() : QPoint()); }
};

enum class PickMode { Region, Window, Color };

class PickerWindow;

/// Covers all monitors with the frozen screenshot and lets the user select something.
class Picker : public QObject {
    Q_OBJECT
public:
    /// `windows` are native rectangles, topmost first. A click selects the window below the pointer.
    Picker(const Shot &shot, const QList<QRect> &windows, PickMode mode, QObject *parent = nullptr);
    ~Picker() override;
    QList<PickerWindow *> overlays() const { return overlays_; }
Q_SIGNALS:
    void picked(const Selection &selection);
    void cancelled();
private:
    void finish(const Selection *s);
    QList<PickerWindow *> overlays_;
    bool done_ = false;
};

class PickerWindow : public QWidget {
    Q_OBJECT
public:
    PickerWindow(const Shot::Piece &piece, const QList<QRect> &windows, PickMode mode);
Q_SIGNALS:
    void picked(const Selection &selection);
    void cancelled();
protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
    void leaveEvent(QEvent *) override;
private:
    QPoint toPixel(const QPointF &p) const;
    QRect current() const;
    void choose(const QRect &r);
    void paintHint(QPainter &p) const;
    void paintMagnifier(QPainter &p) const;

    Shot::Piece piece_;
    QList<QRect> windows_; // in pixels of this monitor
    PickMode mode_;
    QPoint start_, cursor_{-1, -1};
    bool pressed_ = false, dragging_ = false;
};

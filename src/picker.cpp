#include "picker.h"
#include "settings.h"
#include "util.h"
#include <QMouseEvent>
#include <QPainter>
#include <QWindow>

Picker::Picker(const Shot &shot, const QList<QRect> &windows, PickMode mode, QObject *parent) : QObject(parent) {
    for (const auto &piece : shot.pieces) {
        if (!piece.screen || piece.image.isNull()) continue;
        auto *w = new PickerWindow(piece, windows, mode);
        connect(w, &PickerWindow::picked, this, [this](const Selection &s) { finish(&s); });
        connect(w, &PickerWindow::cancelled, this, [this] { finish(nullptr); });
        overlays_ << w;
    }
    for (auto *w : std::as_const(overlays_)) {
        w->showFullScreen();
        w->raise();
        if (w->geometry().contains(QCursor::pos())) w->activateWindow();
    }
}

Picker::~Picker() {
    for (auto *w : std::as_const(overlays_)) w->deleteLater();
}

void Picker::finish(const Selection *s) {
    if (std::exchange(done_, true)) return;
    for (auto *w : std::as_const(overlays_)) w->hide();
    if (s) Q_EMIT picked(*s);
    else Q_EMIT cancelled();
    deleteLater();
}

PickerWindow::PickerWindow(const Shot::Piece &piece, const QList<QRect> &windows, PickMode mode)
    : QWidget(nullptr, Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint), piece_(piece), mode_(mode) {
    for (const auto &w : windows) {
        QRect r = w.translated(-piece.screen->geometry().topLeft());
        if (isWayland()) { // logical coordinates there
            const double f = double(piece.image.width()) / piece.screen->geometry().width();
            r = QRectF(r.x() * f, r.y() * f, r.width() * f, r.height() * f).toRect();
        }
        r &= piece.image.rect();
        if (!r.isEmpty()) windows_ << r;
    }
    setGeometry(piece.screen->geometry());
    winId(); // Wayland needs the target monitor before the window is shown
    windowHandle()->setScreen(piece.screen);
    setMouseTracking(true);
    setCursor(Qt::CrossCursor);
    setFocusPolicy(Qt::StrongFocus);
}

QPoint PickerWindow::toPixel(const QPointF &p) const {
    const QSize s = piece_.image.size();
    return {qBound(0, int(p.x() * s.width() / width()), s.width() - 1),
            qBound(0, int(p.y() * s.height() / height()), s.height() - 1)};
}

QRect PickerWindow::current() const {
    if (dragging_) return QRect(QPoint(qMin(start_.x(), cursor_.x()), qMin(start_.y(), cursor_.y())),
                                QPoint(qMax(start_.x(), cursor_.x()), qMax(start_.y(), cursor_.y())));
    if (mode_ == PickMode::Color || cursor_.x() < 0) return {};
    for (const auto &w : windows_)
        if (w.contains(cursor_)) return w;
    return piece_.image.rect();
}

void PickerWindow::choose(const QRect &r) {
    Selection s;
    s.screen = piece_.screen;
    s.monitor = piece_.image.size();
    s.pixels = r & piece_.image.rect();
    if (s.pixels.isEmpty()) return;
    s.image = piece_.image.copy(s.pixels);
    Q_EMIT picked(s);
}

void PickerWindow::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.drawImage(rect(), piece_.image);
    if (mode_ != PickMode::Color) {
        p.fillRect(rect(), QColor(8, 12, 18, 115));
        if (const QRect sel = current(); !sel.isEmpty()) {
            const qreal fx = qreal(width()) / piece_.image.width(), fy = qreal(height()) / piece_.image.height();
            const QRectF v(sel.x() * fx, sel.y() * fy, sel.width() * fx, sel.height() * fy);
            p.drawImage(v, piece_.image, sel);
            p.setPen(QPen(QColor("#2dd4bf"), 2));
            p.drawRect(v);
            const QString label = QString("%1 × %2").arg(sel.width()).arg(sel.height());
            QRectF box = QRectF(p.fontMetrics().boundingRect(label)).adjusted(-8, -4, 8, 4);
            box.moveTopLeft({qBound(0.0, v.left(), width() - box.width()),
                             v.top() > box.height() + 8 ? v.top() - box.height() - 6 : v.top() + 6});
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor("#0f766e"));
            p.drawRoundedRect(box, 5, 5);
            p.setPen(Qt::white);
            p.drawText(box, Qt::AlignCenter, label);
        }
    }
    if (!dragging_ && !pressed_) paintHint(p);
    if (cursor_.x() >= 0 && mode_ != PickMode::Window) paintMagnifier(p);
}

void PickerWindow::paintHint(QPainter &p) const {
    const auto key = [](const char *id) { return keyText(Settings::shortcut(id)); };
    QStringList parts;
    if (mode_ == PickMode::Region) parts << L("Ziehen: Bereich", "Drag: region");
    if (mode_ == PickMode::Color) parts << L("Klicken: Farbe kopieren", "Click: copy colour");
    else {
        if (!windows_.isEmpty()) parts << L("Klicken: Fenster", "Click: window");
        if (const QString k = key("pick.screen"); !k.isEmpty()) parts << k + L(": ganzer Bildschirm", ": whole screen");
    }
    parts << (key("pick.cancel").isEmpty() ? QString("Esc") : key("pick.cancel")) + L(": abbrechen", ": cancel");
    const QString text = parts.join("     ");
    QRectF box = QRectF(p.fontMetrics().boundingRect(text)).adjusted(-16, -8, 16, 8);
    box.moveCenter({width() / 2.0, 20 + box.height() / 2});
    const double y = (cursor_.y() + 0.5) * height() / piece_.image.height();
    if (cursor_.y() >= 0 && y < 110) box.moveBottom(height() - 20); // out of the way
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(22, 25, 29, 235));
    p.drawRoundedRect(box, 9, 9);
    p.setPen(Qt::white);
    p.drawText(box, Qt::AlignCenter, text);
}

void PickerWindow::paintMagnifier(QPainter &p) const {
    constexpr int cells = 15, cell = 8, side = cells * cell;
    const QPointF c((cursor_.x() + 0.5) * width() / piece_.image.width(), (cursor_.y() + 0.5) * height() / piece_.image.height());
    QPointF pos = c + QPointF(22, 22);
    if (pos.x() + side > width()) pos.setX(c.x() - side - 22);
    if (pos.y() + side + 24 > height()) pos.setY(c.y() - side - 46);
    const QRectF box(pos, QSizeF(side, side));
    p.setRenderHint(QPainter::Antialiasing, false);
    p.setRenderHint(QPainter::SmoothPixmapTransform, false);
    p.fillRect(box.adjusted(-1, -1, 1, 25), QColor("#14171d"));
    p.drawImage(box, piece_.image.copy(cursor_.x() - cells / 2, cursor_.y() - cells / 2, cells, cells));
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor("#2dd4bf"), 1));
    p.drawRect(box);
    p.setPen(QPen(Qt::white, 1));
    p.drawRect(QRectF(pos + QPointF(cells / 2 * cell, cells / 2 * cell), QSizeF(cell, cell)));
    p.drawText(QRectF(pos.x(), box.bottom(), side, 24), Qt::AlignCenter, piece_.image.pixelColor(cursor_).name().toUpper());
}

void PickerWindow::mousePressEvent(QMouseEvent *e) {
    if (e->button() == Qt::RightButton) {
        if (dragging_ || pressed_) pressed_ = dragging_ = false;
        else Q_EMIT cancelled();
        update();
    } else if (e->button() == Qt::LeftButton) {
        start_ = cursor_ = toPixel(e->position());
        pressed_ = true;
    }
}

void PickerWindow::mouseMoveEvent(QMouseEvent *e) {
    cursor_ = toPixel(e->position());
    if (pressed_ && mode_ == PickMode::Region && (cursor_ - start_).manhattanLength() > 4) dragging_ = true;
    update();
}

void PickerWindow::mouseReleaseEvent(QMouseEvent *e) {
    if (e->button() != Qt::LeftButton || !pressed_) return;
    cursor_ = toPixel(e->position());
    if (mode_ == PickMode::Color) {
        Selection s;
        s.screen = piece_.screen;
        s.color = piece_.image.pixelColor(cursor_);
        Q_EMIT picked(s);
        return;
    }
    const QRect r = current();
    pressed_ = dragging_ = false;
    choose(r);
}

void PickerWindow::keyPressEvent(QKeyEvent *e) {
    const QKeySequence key(e->modifiers().setFlag(Qt::KeypadModifier, false) | Qt::Key(e->key() == Qt::Key_Enter ? Qt::Key_Return : e->key()));
    if (key == Settings::shortcut("pick.cancel") || key == QKeySequence(Qt::Key_Escape)) Q_EMIT cancelled(); // Esc always works
    else if (mode_ != PickMode::Color && key == Settings::shortcut("pick.screen"))
        choose(piece_.image.rect());
}

void PickerWindow::leaveEvent(QEvent *) {
    if (pressed_) return;
    cursor_ = {-1, -1};
    update();
}

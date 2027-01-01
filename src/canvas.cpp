#include "canvas.h"
#include "util.h"
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QTextEdit>
#include <algorithm>
#include <cmath>

Canvas::Canvas(Document doc, QWidget *parent) : QWidget(parent), doc_(std::move(doc)) {
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setMinimumSize(200, 150);
    toolCursor();
}

void Canvas::setSaved() {
    modified_ = false;
    Q_EMIT changed();
}

void Canvas::checkpoint(const Document &previous) {
    undo_ << previous;
    if (undo_.size() > 100) undo_.removeFirst();
    redo_.clear();
    modified_ = true;
    series_.clear();
}

void Canvas::checkpointSeries(const QString &what) {
    if (series_ != what || !seriesTime_.isValid() || seriesTime_.elapsed() > 900) checkpoint(doc_);
    modified_ = true;
    series_ = what;
    seriesTime_.start();
}

void Canvas::restore(QList<Document> &from, QList<Document> &to) {
    finishText();
    if (from.isEmpty() || drag_ != Drag::None) return;
    const QSize size = doc_.base.size();
    series_.clear();
    to << doc_;
    doc_ = from.takeLast();
    modified_ = true;
    select(-1);
    if (doc_.base.size() != size) fit();
    Q_EMIT changed();
}

void Canvas::undo() { restore(undo_, redo_); }
void Canvas::redo() { restore(redo_, undo_); }

void Canvas::select(int i) {
    selected_ = i;
    Q_EMIT selectionChanged(i >= 0 ? &doc_.items[i] : nullptr);
    update();
}

void Canvas::toolCursor() {
    setCursor(tool_ == Tool::Select ? Qt::ArrowCursor : tool_ == Tool::Text ? Qt::IBeamCursor : Qt::CrossCursor);
}

void Canvas::setTool(Tool t) {
    if (drag_ != Drag::None) return;
    finishText();
    tool_ = t;
    if (t != Tool::Select) select(-1);
    toolCursor();
    Q_EMIT toolChanged(t);
    update();
}

template <class F> void Canvas::change(const QString &what, F f) {
    if (selected_ < 0 || drag_ != Drag::None) return;
    checkpointSeries(what + QString::number(selected_));
    f(doc_.items[selected_]);
    Q_EMIT changed();
    update();
}

void Canvas::setColor(const QColor &c) { color_ = c; change("color", [&](Annotation &a) { a.color = c; }); }
void Canvas::setStroke(double w) { stroke_ = w; change("width", [&](Annotation &a) { a.width = w; }); }
void Canvas::setFilled(bool on) { filled_ = on; change("fill", [&](Annotation &a) { a.filled = on; }); }

void Canvas::setFrame(Frame frame) {
    if (doc_.frame == frame) return;
    finishText();
    checkpoint(doc_);
    doc_.frame = frame;
    Q_EMIT changed();
}

void Canvas::setWatermark(const QString &text) {
    if (doc_.watermark == text) return;
    checkpointSeries("watermark");
    doc_.watermark = text;
    Q_EMIT changed();
    update();
}

void Canvas::transformImage(const QTransform &t) {
    finishText();
    if (drag_ != Drag::None) return;
    checkpoint(doc_);
    doc_.transform(t);
    select(selected_);
    fit();
}

void Canvas::insertImage(const QImage &image) {
    finishText();
    if (image.isNull() || drag_ != Drag::None) return;
    checkpoint(doc_);
    Annotation a;
    a.kind = Kind::Image;
    a.image = image;
    a.image.setDevicePixelRatio(1);
    QSizeF s = image.size();
    const QSizeF room = QSizeF(doc_.base.size()) * 0.8;
    if (s.width() > room.width() || s.height() > room.height()) s.scale(room, Qt::KeepAspectRatio);
    a.a = QRectF(doc_.base.rect()).center() - QPointF(s.width() / 2, s.height() / 2);
    a.b = a.a + QPointF(s.width(), s.height());
    doc_.items << a;
    setTool(Tool::Select);
    select(int(doc_.items.size()) - 1);
    Q_EMIT changed();
}

void Canvas::duplicateSelected() {
    if (selected_ < 0 || drag_ != Drag::None) return;
    checkpoint(doc_);
    Annotation a = doc_.items[selected_];
    a.drag({16, 16});
    if (a.kind == Kind::Step) a.number = doc_.nextNumber();
    doc_.items << a;
    select(int(doc_.items.size()) - 1);
    Q_EMIT changed();
}

void Canvas::restack(bool front) {
    const int to = front ? int(doc_.items.size()) - 1 : 0;
    if (selected_ < 0 || selected_ == to || drag_ != Drag::None) return;
    checkpoint(doc_);
    doc_.items.move(selected_, to);
    select(to);
    Q_EMIT changed();
}

void Canvas::resizeImage(int width) {
    finishText();
    checkpoint(doc_);
    doc_.resize(width);
    fit();
}

void Canvas::removeSelected() {
    if (selected_ < 0 || drag_ != Drag::None) return;
    checkpoint(doc_);
    doc_.items.removeAt(selected_);
    select(-1);
    Q_EMIT changed();
}

void Canvas::fit() {
    autoFit_ = true;
    const QSizeF s = doc_.base.size();
    if (s.isEmpty()) return;
    zoom_ = qMax(0.02, std::min({1.0 / devicePixelRatioF(), (width() - 32) / s.width(), (height() - 32) / s.height()}));
    clampOffset();
    Q_EMIT changed();
    update();
}

void Canvas::clampOffset() {
    const auto axis = [](double off, double view, double img) {
        return img <= view ? (view - img) / 2 : qBound(view - img - 60, off, 60.0);
    };
    offset_ = {axis(offset_.x(), width(), doc_.base.width() * zoom_), axis(offset_.y(), height(), doc_.base.height() * zoom_)};
}

void Canvas::setZoom(double z, QPointF anchor) {
    finishText();
    const QPointF img = toImage(anchor);
    zoom_ = qBound(0.02, z, 16.0);
    autoFit_ = false;
    offset_ = anchor - img * zoom_;
    clampOffset();
    Q_EMIT changed();
    update();
}

void Canvas::resizeEvent(QResizeEvent *) {
    if (autoFit_) fit();
    else clampOffset();
}

void Canvas::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.fillRect(rect(), theme().canvas);
    p.save();
    p.translate(offset_);
    p.scale(zoom_, zoom_);
    p.setRenderHint(QPainter::SmoothPixmapTransform, zoom_ < 2);
    p.setClipRect(doc_.base.rect());
    doc_.paint(p);
    p.restore();

    p.setRenderHint(QPainter::Antialiasing);
    const QColor accent("#2dd4bf");
    if (selected_ >= 0) {
        const auto &a = doc_.items[selected_];
        const QRectF b = a.bounds();
        p.setPen(QPen(accent, 1, Qt::DashLine));
        p.drawRect(QRectF(toView(b.topLeft()), toView(b.bottomRight())));
        p.setPen(QPen(Qt::white, 1.5));
        p.setBrush(accent);
        for (const auto &h : a.handles()) p.drawEllipse(toView(h), 5, 5);
    }
    if (drag_ == Drag::Crop) {
        QPainterPath outer, inner;
        outer.addRect(rect());
        const QRectF v(toView(crop_.topLeft()), toView(crop_.bottomRight()));
        inner.addRect(v);
        p.fillPath(outer.subtracted(inner), QColor(0, 0, 0, 140));
        p.setPen(QPen(accent, 1.5));
        p.setBrush(Qt::NoBrush);
        p.drawRect(v);
        p.drawText(v.topLeft() + QPointF(6, 18), QString("%1 × %2").arg(qRound(crop_.width())).arg(qRound(crop_.height())));
    }
}

int Canvas::handleAt(const QPointF &view) const {
    if (selected_ < 0) return -1;
    const auto hs = doc_.items[selected_].handles();
    for (int i = 0; i < hs.size(); ++i)
        if (QLineF(toView(hs[i]), view).length() < 10) return i;
    return -1;
}

void Canvas::mousePressEvent(QMouseEvent *e) {
    if (drag_ != Drag::None) return;
    const bool wasEditing = textEdit_;
    finishText();
    setFocus();
    press_ = last_ = e->position();
    moved_ = false;
    if (e->button() == Qt::MiddleButton) {
        drag_ = Drag::Pan;
        setCursor(Qt::ClosedHandCursor);
        return;
    }
    if (e->button() != Qt::LeftButton) return;
    const QPointF p = toImage(press_);
    before_ = doc_;
    if (tool_ == Tool::Crop) {
        drag_ = Drag::Crop;
        crop_ = QRectF(p, p);
        return;
    }
    if (tool_ == Tool::Select) {
        handle_ = handleAt(press_);
        if (handle_ >= 0) {
            drag_ = Drag::Handle;
            return;
        }
        int found = -1;
        for (int i = int(doc_.items.size()) - 1; i >= 0 && found < 0; --i)
            if (doc_.items[i].hit(p, 6 / zoom_)) found = i;
        select(found);
        drag_ = found >= 0 ? Drag::Move : Drag::None;
        return;
    }
    if (tool_ == Tool::Text && wasEditing) return; // this click only finished the previous text
    Annotation a;
    a.kind = Kind(int(tool_) - 1);
    a.a = a.b = p;
    a.color = color_;
    a.width = stroke_;
    a.filled = filled_;
    if (a.kind == Kind::Pen) a.points << p;
    if (a.kind == Kind::Step) a.number = doc_.nextNumber();
    doc_.items << a;
    if (a.kind == Kind::Text) {
        editText(int(doc_.items.size()) - 1);
        return;
    }
    drag_ = Drag::Create;
    update();
}

void Canvas::mouseMoveEvent(QMouseEvent *e) {
    const QPointF pos = e->position(), p = toImage(pos);
    switch (drag_) {
    case Drag::None:
        if (tool_ == Tool::Select) setCursor(handleAt(pos) >= 0 ? Qt::SizeAllCursor : Qt::ArrowCursor);
        return;
    case Drag::Pan:
        offset_ += pos - last_;
        autoFit_ = false;
        clampOffset();
        break;
    case Drag::Crop:
        crop_ = QRectF(toImage(press_), p).normalized() & QRectF(doc_.base.rect());
        break;
    case Drag::Move:
        if (!moved_ && (pos - press_).manhattanLength() < 3) return;
        doc_.items[selected_].drag((pos - last_) / zoom_);
        moved_ = true;
        break;
    case Drag::Handle:
        doc_.items[selected_].moveHandle(handle_, p);
        if (auto &a = doc_.items[selected_]; a.kind == Kind::Image && !(e->modifiers() & Qt::ShiftModifier) && a.image.width() > 0) {
            // keep the proportions, the opposite corner stays where it is
            const double h = std::abs(a.b.x() - a.a.x()) * a.image.height() / a.image.width();
            const bool movesA = handle_ == 0 || handle_ == 3;
            if (movesA) a.a.setY(a.b.y() + (a.a.y() < a.b.y() ? -h : h));
            else a.b.setY(a.a.y() + (a.b.y() < a.a.y() ? -h : h));
        }
        moved_ = true;
        break;
    case Drag::Create: {
        auto &a = doc_.items.last();
        if (a.kind == Kind::Pen) a.points << p;
        else if (a.kind == Kind::Step) a.a = p;
        else a.b = p;
        if (a.kind == Kind::Magnifier) a.tail = a.rect().center();
        if (a.kind == Kind::Bubble) a.tail = a.rect().bottomLeft() + QPointF(a.rect().width() * 0.15, qMax(18.0, a.rect().height() * 0.45));
        if (!(e->modifiers() & Qt::ShiftModifier)) break;
        if (a.kind == Kind::Arrow || a.kind == Kind::Line) { // snap to 45 degrees
            QLineF l(a.a, p);
            l.setAngle(std::round(l.angle() / 45) * 45);
            a.b = l.p2();
        } else if (a.kind == Kind::Rect || a.kind == Kind::Ellipse || a.kind == Kind::Magnifier) { // square, circle
            const QPointF d = p - a.a;
            const double s = qMax(std::abs(d.x()), std::abs(d.y()));
            a.b = a.a + QPointF(std::copysign(s, d.x()), std::copysign(s, d.y()));
        }
        break;
    }
    }
    last_ = pos;
    update();
}

void Canvas::mouseReleaseEvent(QMouseEvent *e) {
    const Drag d = drag_;
    if (d == Drag::None || e->button() != (d == Drag::Pan ? Qt::MiddleButton : Qt::LeftButton)) return;
    drag_ = Drag::None;
    bool commit = false, writeBubble = false;
    if (d == Drag::Pan) {
        toolCursor();
    } else if (d == Drag::Crop) {
        const QRect r = crop_.toAlignedRect() & doc_.base.rect();
        commit = r.width() > 3 && r.height() > 3;
        if (commit) doc_.crop(r);
    } else if (d == Drag::Create) {
        commit = !doc_.items.last().tooSmall();
        if (!commit) doc_ = before_;
        writeBubble = commit && doc_.items.last().kind == Kind::Bubble;
    } else {
        commit = moved_;
    }
    if (commit) {
        checkpoint(before_);
        if (d == Drag::Crop) {
            fit();
            setTool(Tool::Select);
        }
        Q_EMIT changed();
    }
    if (writeBubble) {
        before_ = doc_;
        editText(int(doc_.items.size()) - 1);
    }
    update();
}

void Canvas::mouseDoubleClickEvent(QMouseEvent *e) {
    if (tool_ == Tool::Select && selected_ >= 0 && doc_.items[selected_].hasText()
        && doc_.items[selected_].hit(toImage(e->position()), 6 / zoom_)) {
        before_ = doc_;
        editText(selected_);
    } else {
        mousePressEvent(e);
    }
}

void Canvas::editText(int index) {
    textIndex_ = index;
    const Annotation a = doc_.items[index];
    auto *edit = textEdit_ = new QTextEdit(this);
    edit->setAcceptRichText(false);
    edit->setPlainText(a.text);
    QFont f = a.font();
    const int px = qMax(8, qRound(f.pixelSize() * zoom_));
    edit->setStyleSheet(QString("QTextEdit{background:rgba(20,23,29,215);color:%1;border:1px solid #2dd4bf;"
                                "border-radius:5px;font-size:%2px;font-weight:600;}")
                            .arg(qGray(a.color.rgb()) < 90 || a.kind == Kind::Bubble ? QString("#ffffff") : a.color.name()).arg(px));
    edit->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    edit->document()->setDocumentMargin(4);
    if (a.kind == Kind::Bubble) {
        edit->move(toView(a.rect().topLeft()).toPoint());
        edit->resize((a.rect().size() * zoom_).toSize().expandedTo({140, px * 8 / 5 + 16}));
    } else {
        edit->move(toView(a.a).toPoint() - QPoint(5, 5));
        edit->resize(qMax(260, int(a.bounds().width() * zoom_) + 40), qMax(px * 8 / 5 + 16, int(a.bounds().height() * zoom_) + 16));
    }
    connect(edit, &QTextEdit::textChanged, edit, [edit] {
        edit->resize(edit->width(), qMax(edit->height(), int(edit->document()->size().height()) + 6));
    });
    edit->installEventFilter(this);
    edit->show();
    edit->setFocus();
    doc_.items[index].text.clear(); // hidden while the input field shows it
    update();
}

bool Canvas::eventFilter(QObject *o, QEvent *e) {
    if (o == textEdit_ && e->type() == QEvent::KeyPress) {
        auto *k = static_cast<QKeyEvent *>(e);
        const bool enter = k->key() == Qt::Key_Return || k->key() == Qt::Key_Enter;
        if (k->key() == Qt::Key_Escape || (enter && !(k->modifiers() & Qt::ShiftModifier))) {
            finishText();
            return true;
        }
    }
    return QWidget::eventFilter(o, e);
}

void Canvas::finishText() {
    if (!textEdit_) return;
    auto *edit = std::exchange(textEdit_, nullptr);
    const int i = std::exchange(textIndex_, -1);
    const QString text = edit->toPlainText();
    edit->hide();
    edit->deleteLater();
    const bool existed = i < before_.items.size();
    const QString old = existed ? before_.items[i].text : QString();
    const bool empty = text.trimmed().isEmpty();
    if (text == old || (!existed && empty)) {
        doc_ = before_;
    } else {
        if (empty && doc_.items[i].kind == Kind::Text) doc_.items.removeAt(i);
        else doc_.items[i].text = text;
        checkpoint(before_);
    }
    select(-1);
    setFocus();
    Q_EMIT changed();
}

void Canvas::wheelEvent(QWheelEvent *e) {
    if (e->modifiers() & Qt::ControlModifier) {
        setZoom(zoom_ * std::pow(1.0015, e->angleDelta().y()), e->position());
        return;
    }
    finishText();
    QPointF d = e->pixelDelta().isNull() ? QPointF(e->angleDelta()) / 2 : QPointF(e->pixelDelta());
    if (e->modifiers() & Qt::ShiftModifier) d = {d.y(), d.x()};
    offset_ += d;
    autoFit_ = false;
    clampOffset();
    update();
}

void Canvas::keyPressEvent(QKeyEvent *e) {
    QPointF d;
    switch (e->key()) {
    case Qt::Key_Escape: setTool(Tool::Select); if (drag_ == Drag::None) select(-1); return;
    case Qt::Key_Backspace: removeSelected(); return;
    case Qt::Key_Left: d = {-1, 0}; break;
    case Qt::Key_Right: d = {1, 0}; break;
    case Qt::Key_Up: d = {0, -1}; break;
    case Qt::Key_Down: d = {0, 1}; break;
    default: QWidget::keyPressEvent(e); return;
    }
    change("move", [&](Annotation &a) { a.drag(e->modifiers() & Qt::ShiftModifier ? d * 10 : d); });
}

#include "share.h"
#include "util.h"
#include <QContextMenuEvent>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPrintDialog>
#include <QPrinter>
#include <QProcess>
#include <QScreen>
#include <QWindow>
#include <cmath>

namespace {
class PinWindow : public QWidget {
public:
    explicit PinWindow(QImage image)
        : QWidget(nullptr, Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint), image_(std::move(image)) {
        setAttribute(Qt::WA_DeleteOnClose);
        setWindowTitle(L("Angeheftet", "Pinned"));
        setToolTip(L("Ziehen: verschieben\nMausrad: Größe\nStrg+Mausrad: Deckkraft\nDoppelklick oder Esc: schließen",
                     "Drag: move\nWheel: size\nCtrl+wheel: opacity\nDouble click or Esc: close"));
        image_.setDevicePixelRatio(1);
        const QSize room = screen()->availableSize() * 0.7;
        scale_ = std::min({1 / devicePixelRatioF(), double(room.width()) / image_.width(), double(room.height()) / image_.height()});
        rescale(1);
    }
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.fillRect(rect(), theme().panel);
        p.drawImage(rect(), image_);
        p.setPen(QPen(theme().accent, 2));
        p.drawRect(rect());
    }
    void mousePressEvent(QMouseEvent *e) override {
        if (e->button() == Qt::LeftButton && windowHandle()) windowHandle()->startSystemMove();
    }
    void mouseDoubleClickEvent(QMouseEvent *) override { close(); }
    void keyPressEvent(QKeyEvent *e) override {
        if (e->key() == Qt::Key_Escape) close();
    }
    void wheelEvent(QWheelEvent *e) override {
        const double f = std::pow(1.001, e->angleDelta().y());
        if (e->modifiers() & Qt::ControlModifier) setWindowOpacity(qBound(0.2, windowOpacity() * f, 1.0));
        else rescale(f);
    }
    void contextMenuEvent(QContextMenuEvent *e) override {
        QMenu m;
        m.addAction(icon("copy"), L("Bild kopieren", "Copy image"), this, [this] { copyImage(image_); });
        m.addAction(icon("fit"), L("Originalgröße", "Actual size"), this, [this] {
            scale_ = 1 / devicePixelRatioF();
            rescale(1);
        });
        m.addAction(icon("clear"), L("Schließen", "Close"), this, &QWidget::close);
        m.exec(e->globalPos());
    }
private:
    void rescale(double f) {
        scale_ = qBound(40.0 / qMax(image_.width(), image_.height()), scale_ * f, 8.0);
        resize((QSizeF(image_.size()) * scale_).toSize().expandedTo({8, 8}));
    }
    QImage image_;
    double scale_ = 1;
};
}

void pinImage(const QImage &image) {
    if (image.isNull()) return;
    auto *w = new PinWindow(image);
    w->show();
    w->raise();
}

void mailFiles(const QStringList &paths, QWidget *parent) {
    if (paths.isEmpty()) return;
    QStringList args;
    for (const auto &p : paths) args << "--attach" << p;
    if (!hasProgram("xdg-email") || !QProcess::startDetached("xdg-email", args))
        QMessageBox::warning(parent, "SimpleScreenshot", L("Zum Senden fehlt das Paket xdg-utils.", "Sending needs the package xdg-utils."));
}

void printImage(const QImage &image, QWidget *parent) {
    QPrinter printer(QPrinter::HighResolution);
    if (image.width() > image.height()) printer.setPageOrientation(QPageLayout::Landscape);
    QPrintDialog d(&printer, parent);
    if (d.exec() != QDialog::Accepted) return;
    QPainter p(&printer);
    const QRect page = p.viewport();
    // Natural size at 96 dpi, smaller if the page requires it.
    const double f = std::min({printer.resolution() / 96.0, double(page.width()) / image.width(), double(page.height()) / image.height()});
    p.drawImage(QRectF(page.x() + (page.width() - image.width() * f) / 2, page.y(), image.width() * f, image.height() * f), image);
}

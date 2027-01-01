#include "editor.h"
#include "util.h"
#include <QActionGroup>
#include <QCloseEvent>
#include <QColorDialog>
#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QLabel>
#include <QMessageBox>
#include <QPainter>
#include <QScreen>
#include <QSlider>
#include <QStatusBar>
#include <QToolBar>
#include <QToolButton>

static QIcon swatch(const QColor &c) {
    QPixmap pm(40, 40);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(QColor(255, 255, 255, 90), 2));
    p.setBrush(c);
    p.drawEllipse(5, 5, 30, 30);
    return pm;
}

Editor::Editor(const QString &path, const Settings &settings, QWidget *parent)
    : QMainWindow(parent), path_(path), settings_(settings), canvas_(new Canvas(Document::open(path), this)) {
    setAttribute(Qt::WA_DeleteOnClose);
    setCentralWidget(canvas_);
    setContextMenuPolicy(Qt::NoContextMenu);
    info_ = new QLabel(this);
    statusBar()->addPermanentWidget(info_);
    buildActions();
    buildTools();
    connect(canvas_, &Canvas::changed, this, &Editor::refresh);
    connect(canvas_, &Canvas::toolChanged, this, [this](Tool t) { tools_[int(t)]->setChecked(true); });
    connect(canvas_, &Canvas::selectionChanged, this, [this](const Annotation *a) {
        if (!a) return;
        const QSignalBlocker b1(width_), b2(fill_);
        width_->setValue(qRound(a->width));
        fill_->setChecked(a->filled);
        showColor(a->color);
    });
    resize(QSize(1180, 780).boundedTo(screen()->availableSize() * 0.9));
    refresh();
    canvas_->setFocus();
}

void Editor::buildActions() {
    auto *bar = addToolBar("main");
    bar->setMovable(false);
    bar->setIconSize({22, 22});
    const auto add = [&](const char *ic, const QString &text, const QKeySequence &key, auto fn) {
        auto *a = bar->addAction(icon(ic), text);
        a->setShortcut(key);
        a->setToolTip(QString("%1 (%2)").arg(text, key.toString(QKeySequence::NativeText)));
        connect(a, &QAction::triggered, this, fn);
        return a;
    };
    add("save", L("Speichern", "Save"), QKeySequence("Ctrl+S"), [this] { save(); });
    add("copy", L("In Zwischenablage kopieren", "Copy to clipboard"), QKeySequence("Ctrl+C"), [this] {
        canvas_->finishText();
        copyImage(canvas_->document().render());
        statusBar()->showMessage(L("Kopiert", "Copied"), 2500);
    });
    add("export", L("Exportieren als …", "Export as …"), QKeySequence("Ctrl+Shift+S"), [this] { exportAs(); });
    bar->addSeparator();
    undo_ = add("undo", L("Rückgängig", "Undo"), QKeySequence("Ctrl+Z"), [this] { canvas_->undo(); });
    redo_ = add("redo", L("Wiederholen", "Redo"), QKeySequence("Ctrl+Shift+Z"), [this] { canvas_->redo(); });
    bar->addSeparator();
    frame_ = add("frame", L("Rahmen mit Schatten beim Speichern", "Frame with shadow when saving"), QKeySequence("Ctrl+F"),
                 [this] { canvas_->setFrame(frame_->isChecked()); });
    frame_->setCheckable(true);
    add("resize", L("Bildgröße ändern …", "Resize image …"), QKeySequence("Ctrl+R"), [this] { askResize(); });
    add("ocr", L("Text erkennen", "Recognise text"), QKeySequence("Ctrl+T"),
        [this] { Q_EMIT ocrRequested(canvas_->document().base); });
    add("fit", L("Einpassen", "Fit to window"), QKeySequence("Ctrl+0"), [this] { canvas_->fit(); });
    bar->addSeparator();

    const auto pick = [this](const QColor &c) {
        canvas_->setColor(c);
        showColor(c);
    };
    color_ = new QToolButton;
    color_->setToolTip(L("Eigene Farbe …", "Custom colour …"));
    connect(color_, &QToolButton::clicked, this, [this, pick] {
        if (const QColor c = QColorDialog::getColor(Qt::red, this); c.isValid()) pick(c);
    });
    bar->addWidget(color_);
    for (auto name : {"#ef4444", "#f59e0b", "#fde047", "#22c55e", "#3b82f6", "#a855f7", "#111827", "#ffffff"}) {
        auto *b = new QToolButton;
        b->setIcon(swatch(QColor(name)));
        b->setStyleSheet("padding:2px");
        connect(b, &QToolButton::clicked, this, [pick, c = QColor(name)] { pick(c); });
        bar->addWidget(b);
    }
    bar->addSeparator();
    width_ = new QSlider(Qt::Horizontal);
    width_->setRange(1, 24);
    width_->setValue(4);
    width_->setFixedWidth(120);
    width_->setToolTip(L("Strichstärke / Größe", "Stroke width / size"));
    connect(width_, &QSlider::valueChanged, this, [this](int v) { canvas_->setStroke(v); });
    bar->addWidget(width_);
    fill_ = new QToolButton;
    fill_->setCheckable(true);
    fill_->setIcon(icon("fill"));
    fill_->setToolTip(L("Gefüllt", "Filled"));
    connect(fill_, &QToolButton::toggled, this, [this](bool on) { canvas_->setFilled(on); });
    bar->addWidget(fill_);
    showColor(QColor("#ef4444"));
}

void Editor::buildTools() {
    auto *bar = new QToolBar("tools", this);
    bar->setMovable(false);
    bar->setIconSize({22, 22});
    addToolBar(Qt::LeftToolBarArea, bar);
    auto *group = new QActionGroup(this);
    struct Def { const char *icon; QString text; const char *key; };
    const Def defs[] = { // same order as enum Tool
        {"select", L("Auswählen", "Select"), "V"}, {"arrow", L("Pfeil", "Arrow"), "A"},
        {"line", L("Linie", "Line"), "L"}, {"rect", L("Rechteck", "Rectangle"), "R"},
        {"ellipse", "Ellipse", "E"}, {"pen", L("Stift", "Pen"), "P"},
        {"highlight", L("Textmarker", "Highlighter"), "H"}, {"text", "Text", "T"},
        {"step", L("Nummerierung", "Numbered step"), "N"}, {"blur", L("Weichzeichnen", "Blur"), "B"},
        {"pixelate", L("Verpixeln", "Pixelate"), "X"}, {"spotlight", L("Hervorheben", "Spotlight"), "S"},
        {"crop", L("Zuschneiden", "Crop"), "C"}};
    for (const auto &d : defs) {
        auto *a = bar->addAction(icon(d.icon), d.text);
        a->setCheckable(true);
        a->setShortcut(QKeySequence(d.key));
        a->setToolTip(QString("%1 (%2)").arg(d.text, d.key));
        group->addAction(a);
        const Tool t = Tool(tools_.size());
        connect(a, &QAction::triggered, this, [this, t] { canvas_->setTool(t); });
        tools_ << a;
    }
    tools_[int(canvas_->tool())]->setChecked(true);
}

void Editor::showColor(const QColor &c) { color_->setIcon(swatch(c)); }

void Editor::refresh() {
    const auto &d = canvas_->document();
    undo_->setEnabled(canvas_->canUndo());
    redo_->setEnabled(canvas_->canRedo());
    frame_->setChecked(d.frame);
    setWindowTitle(QString("%1%2 – SimpleScreenshot").arg(canvas_->modified() ? "● " : "", QFileInfo(path_).fileName()));
    info_->setText(QString("%1 × %2 px   %3 %").arg(d.base.width()).arg(d.base.height())
                       .arg(qRound(canvas_->zoom() * devicePixelRatioF() * 100)));
}

bool Editor::save() {
    canvas_->finishText();
    if (!canvas_->document().save(path_, settings_.quality)) {
        QMessageBox::warning(this, "SimpleScreenshot", L("Die Datei konnte nicht gespeichert werden:\n", "The file could not be saved:\n") + path_);
        return false;
    }
    canvas_->setSaved();
    statusBar()->showMessage(L("Gespeichert: ", "Saved: ") + path_, 3000);
    Q_EMIT saved(path_);
    return true;
}

void Editor::exportAs() {
    canvas_->finishText();
    const QFileInfo fi(path_);
    QString out = QFileDialog::getSaveFileName(this, L("Exportieren", "Export"), fi.path() + '/' + fi.completeBaseName() + "-export.png",
                                               "PNG (*.png);;JPEG (*.jpg *.jpeg);;WebP (*.webp);;PDF (*.pdf)");
    if (out.isEmpty()) return;
    if (QFileInfo(out).suffix().isEmpty()) out += ".png";
    if (exportImage(canvas_->document().render(), out, settings_.quality)) Q_EMIT saved(out);
    else QMessageBox::warning(this, "SimpleScreenshot", L("Export fehlgeschlagen:\n", "Export failed:\n") + out);
}

void Editor::askResize() {
    bool ok = false;
    const int old = canvas_->document().base.width();
    const int w = QInputDialog::getInt(this, L("Bildgröße", "Image size"), L("Neue Breite in Pixeln:", "New width in pixels:"),
                                       old, 1, 30000, 1, &ok);
    if (ok && w != old) canvas_->resizeImage(w);
}

void Editor::closeEvent(QCloseEvent *e) {
    canvas_->finishText();
    if (!canvas_->modified()) return e->accept();
    const auto r = QMessageBox::question(this, "SimpleScreenshot", L("Änderungen speichern?", "Save changes?"),
                                         QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Save);
    e->setAccepted(r == QMessageBox::Discard || (r == QMessageBox::Save && save()));
}

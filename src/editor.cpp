#include "editor.h"
#include "share.h"
#include "util.h"
#include <QActionGroup>
#include <QCheckBox>
#include <QCloseEvent>
#include <QColorDialog>
#include <QComboBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QSlider>
#include <QToolButton>
#include <algorithm>

static QIcon swatch(const QColor &c, bool active) {
    QPixmap pm(60, 60);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(theme().border, 2));
    p.setBrush(c);
    p.drawEllipse(10, 10, 40, 40);
    if (active) {
        p.setPen(QPen(theme().text, 4));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(3, 3, 54, 54);
    }
    return pm;
}

static QLabel *section(const QString &text) {
    auto *l = new QLabel(text);
    l->setObjectName("section");
    return l;
}

static QFrame *divider() {
    auto *f = new QFrame;
    f->setFixedSize(1, 24);
    f->setStyleSheet("background:palette(mid)");
    return f;
}

static constexpr const char *kColors[] = {"#ef4444", "#f97316", "#facc15", "#22c55e", "#0ea5e9",
                                          "#3b5bdb", "#a855f7", "#ec4899", "#16191d", "#ffffff"};

Editor::Editor(const QString &path, const Settings &settings, QWidget *parent)
    : QMainWindow(parent), path_(path), settings_(settings), canvas_(new Canvas(Document::open(path), this)) {
    setAttribute(Qt::WA_DeleteOnClose);
    setContextMenuPolicy(Qt::NoContextMenu);
    buildActions();
    auto *root = new QWidget;
    auto *grid = new QGridLayout(root);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setSpacing(0);
    grid->addWidget(topBar(), 0, 0, 1, 3);
    grid->addWidget(toolPanel(), 1, 0);
    grid->addWidget(canvas_, 1, 1);
    grid->addWidget(propertyPanel(), 1, 2);
    grid->addWidget(bottomBar(), 2, 0, 1, 3);
    grid->setColumnStretch(1, 1);
    grid->setRowStretch(1, 1);
    setCentralWidget(root);
    applyShortcuts();

    connect(canvas_, &Canvas::changed, this, &Editor::refresh);
    connect(canvas_, &Canvas::toolChanged, this, [this](Tool t) {
        tools_[t]->setChecked(true);
        describe();
    });
    connect(canvas_, &Canvas::selectionChanged, this, [this](const Annotation *a) {
        hasSelection_ = a;
        for (auto id : {"edit.delete", "edit.duplicate", "edit.front", "edit.back"}) actions_[id]->setEnabled(a);
        if (a) {
            kind_ = a->kind;
            const QSignalBlocker b1(width_), b2(fill_);
            width_->setValue(qRound(a->width));
            fill_->setChecked(a->filled);
            showColor(a->color);
        }
        describe();
    });
    connect(canvas_, &Canvas::customContextMenuRequested, this, [this](const QPoint &p) {
        QMenu m;
        for (auto id : {"edit.duplicate", "edit.front", "edit.back", "edit.delete", "", "edit.paste", "edit.copy", "edit.pin"})
            if (*id) m.addAction(actions_[id]);
            else m.addSeparator();
        m.exec(canvas_->mapToGlobal(p));
    });
    canvas_->setContextMenuPolicy(Qt::CustomContextMenu);
    resize(QSize(1280, 820).boundedTo(screen()->availableSize() * 0.92));
    showColor(color_);
    for (auto id : {"edit.delete", "edit.duplicate", "edit.front", "edit.back"}) actions_[id]->setEnabled(false);
    describe();
    refresh();
    canvas_->setFocus();
}

void Editor::buildActions() {
    const auto add = [this](const QString &id, const char *ic, auto fn) {
        QString label;
        for (const auto &h : Settings::hotkeyInfo())
            if (h.id == id) label = h.label;
        auto *a = new QAction(icon(ic), label, this);
        addAction(a);
        actions_[id] = a;
        connect(a, &QAction::triggered, this, fn);
        return a;
    };
    add("edit.save", "save", [this] { save(); });
    add("edit.export", "export", [this] { exportAs(); });
    add("edit.copy", "copy", [this] {
        canvas_->finishText();
        copyImage(canvas_->document().render());
        tip_->setText(L("In die Zwischenablage kopiert", "Copied to the clipboard"));
    });
    add("edit.paste", "clipboard", [this] { paste(); });
    add("edit.insert", "image", [this] { insertFile(); });
    add("edit.print", "print", [this] {
        canvas_->finishText();
        printImage(canvas_->document().render(), this);
    });
    add("edit.pin", "pin", [this] {
        canvas_->finishText();
        pinImage(canvas_->document().render());
    });
    add("edit.mail", "mail", [this] { if (save()) mailFiles({path_}, this); });
    add("edit.ocr", "ocr", [this] { Q_EMIT ocrRequested(canvas_->document().base); });
    add("edit.undo", "undo", [this] { canvas_->undo(); });
    add("edit.redo", "redo", [this] { canvas_->redo(); });
    add("edit.delete", "trash", [this] { canvas_->removeSelected(); });
    add("edit.duplicate", "copy", [this] { canvas_->duplicateSelected(); });
    add("edit.front", "export", [this] { canvas_->restack(true); });
    add("edit.back", "line", [this] { canvas_->restack(false); });
    actions_["edit.back"]->setIcon({});
    actions_["edit.front"]->setIcon({});
    add("edit.resize", "resize", [this] { askResize(); });
    add("edit.rotateLeft", "rotate-left", [this] { canvas_->transformImage(QTransform().rotate(-90)); });
    add("edit.rotateRight", "rotate-right", [this] { canvas_->transformImage(QTransform().rotate(90)); });
    add("edit.flipH", "flip-h", [this] { canvas_->transformImage(QTransform::fromScale(-1, 1)); });
    add("edit.flipV", "flip-v", [this] { canvas_->transformImage(QTransform::fromScale(1, -1)); });
    add("edit.zoomIn", "plus", [this] { canvas_->zoomBy(1.25); });
    add("edit.zoomOut", "minus", [this] { canvas_->zoomBy(0.8); });
    add("edit.zoom100", "full", [this] { canvas_->zoomBy(1 / devicePixelRatioF() / canvas_->zoom()); });
    add("edit.fit", "fit", [this] { canvas_->fit(); });
    add("edit.close", "clear", [this] { close(); });

    auto *group = new QActionGroup(this);
    const struct { Tool tool; const char *name; } tools[] = {
        {Tool::Select, "select"}, {Tool::Crop, "crop"}, {Tool::Arrow, "arrow"}, {Tool::Line, "line"}, {Tool::Rect, "rect"},
        {Tool::Ellipse, "ellipse"}, {Tool::Pen, "pen"}, {Tool::Highlight, "highlight"}, {Tool::Text, "text"}, {Tool::Bubble, "bubble"},
        {Tool::Step, "step"}, {Tool::Magnifier, "magnifier"}, {Tool::Blur, "blur"}, {Tool::Pixelate, "pixelate"}, {Tool::Spotlight, "spotlight"}};
    for (const auto &t : tools) {
        auto *a = add(QString("tool.") + t.name, t.name, [this, tool = t.tool] { canvas_->setTool(tool); });
        a->setCheckable(true);
        group->addAction(a);
        tools_[t.tool] = a;
    }
    tools_[canvas_->tool()]->setChecked(true);
}

void Editor::applyShortcuts() {
    for (auto it = actions_.begin(); it != actions_.end(); ++it) {
        const QKeySequence key = settings_.hotkeys.value(it.key(), Settings::shortcut(it.key()));
        it.value()->setShortcut(key);
        it.value()->setToolTip(key.isEmpty() ? it.value()->text()
                                            : QString("%1  (%2)").arg(it.value()->text(), keyText(key)));
    }
}

void Editor::setSettings(const Settings &s) {
    settings_ = s;
    applyShortcuts();
    showColor(color_); // theme may have changed
}

QToolButton *Editor::button(const QString &id) {
    auto *b = new QToolButton;
    b->setDefaultAction(actions_[id]);
    b->setIconSize({20, 20});
    b->setFixedSize(36, 36);
    b->setFocusPolicy(Qt::NoFocus); // keys belong to the canvas
    return b;
}

QWidget *Editor::topBar() {
    auto *bar = new QWidget;
    bar->setObjectName("topbar");
    auto *row = new QHBoxLayout(bar);
    row->setContentsMargins(8, 8, 8, 8);
    row->setSpacing(1);
    for (auto id : {"edit.undo", "edit.redo", "", "edit.rotateLeft", "edit.rotateRight", "edit.flipH", "edit.flipV", "edit.resize", "",
                    "edit.insert", "edit.ocr", ""}) {
        if (*id) {
            row->addWidget(button(id));
            continue;
        }
        row->addSpacing(3);
        row->addWidget(divider());
        row->addSpacing(3);
    }
    for (auto id : {"edit.pin", "edit.mail", "edit.print", "edit.export"}) row->addWidget(button(id));
    row->addStretch();
    const auto big = [&](const char *ic, const QString &text, const char *id) {
        auto *b = new QPushButton(icon(ic), text);
        b->setIconSize({18, 18});
        b->setFocusPolicy(Qt::NoFocus);
        b->setToolTip(actions_[id]->text());
        connect(b, &QPushButton::clicked, actions_[id], &QAction::trigger);
        row->addWidget(b);
        return b;
    };
    copyButton_ = big("copy", L("Kopieren", "Copy"), "edit.copy");
    row->addSpacing(4);
    auto *s = saveButton_ = big("save", L("Speichern", "Save"), "edit.save");
    s->setIcon(icon("save", Qt::white));
    s->setObjectName("primary");
    s->setStyleSheet("padding:7px 14px");
    return bar;
}

QWidget *Editor::toolPanel() {
    auto *w = new QWidget;
    w->setObjectName("sidebar");
    auto *box = new QVBoxLayout(w);
    box->setContentsMargins(8, 10, 8, 10);
    box->setSpacing(6);
    const auto group = [&](const QString &title, std::initializer_list<Tool> list) {
        box->addWidget(section(title));
        auto *g = new QGridLayout;
        g->setSpacing(4);
        int i = 0;
        for (Tool t : list) {
            auto *b = button(tools_[t]->property("id").toString());
            b->setFixedSize(40, 38);
            b->setIconSize({21, 21});
            g->addWidget(b, i / 2, i % 2);
            ++i;
        }
        g->setColumnStretch(2, 1);
        box->addLayout(g);
        box->addSpacing(8);
    };
    for (auto it = actions_.begin(); it != actions_.end(); ++it) it.value()->setProperty("id", it.key());
    group(L("Bild", "Image"), {Tool::Select, Tool::Crop});
    group(L("Formen", "Shapes"), {Tool::Arrow, Tool::Line, Tool::Rect, Tool::Ellipse, Tool::Pen, Tool::Highlight});
    group(L("Erklären", "Explain"), {Tool::Text, Tool::Bubble, Tool::Step, Tool::Magnifier, Tool::Spotlight});
    group(L("Verbergen", "Conceal"), {Tool::Blur, Tool::Pixelate});
    box->addStretch();
    return w;
}

QWidget *Editor::propertyPanel() {
    auto *w = new QWidget;
    w->setObjectName("panel");
    auto *box = new QVBoxLayout(w);
    box->setContentsMargins(16, 14, 16, 14);
    box->setSpacing(8);
    object_ = new QLabel;
    object_->setObjectName("title");
    box->addWidget(object_);
    box->addSpacing(6);

    box->addWidget(section(L("Farbe", "Colour")));
    auto *colors = new QGridLayout;
    colors->setSpacing(2);
    const auto pick = [this](const QColor &c) {
        canvas_->setColor(c);
        showColor(c);
    };
    int i = 0;
    for (auto name : kColors) {
        auto *b = new QToolButton;
        b->setFixedSize(38, 36);
        b->setIconSize({26, 26});
        b->setStyleSheet("padding:0");
        b->setFocusPolicy(Qt::NoFocus);
        b->setToolTip(name);
        connect(b, &QToolButton::clicked, this, [pick, c = QColor(name)] { pick(c); });
        colors->addWidget(b, i / 5, i % 5);
        swatches_ << b;
        ++i;
    }
    box->addLayout(colors);
    auto *custom = new QPushButton(icon("picker"), L("Andere Farbe …", "Other colour …"));
    custom->setFocusPolicy(Qt::NoFocus);
    connect(custom, &QPushButton::clicked, this, [this, pick] {
        if (const QColor c = QColorDialog::getColor(color_, this); c.isValid()) pick(c);
    });
    box->addWidget(custom);
    box->addSpacing(8);

    auto *line = new QHBoxLayout;
    widthName_ = section({});
    widthValue_ = new QLabel("4");
    line->addWidget(widthName_);
    line->addStretch();
    line->addWidget(widthValue_);
    box->addLayout(line);
    width_ = new QSlider(Qt::Horizontal);
    width_->setRange(1, 24);
    width_->setValue(4);
    width_->setFocusPolicy(Qt::NoFocus);
    connect(width_, &QSlider::valueChanged, this, [this](int v) {
        canvas_->setStroke(v);
        describe();
    });
    box->addWidget(width_);
    fill_ = new QCheckBox(L("Gefüllt", "Filled"));
    fill_->setFocusPolicy(Qt::NoFocus);
    connect(fill_, &QCheckBox::toggled, this, [this](bool on) { canvas_->setFilled(on); });
    box->addWidget(fill_);
    box->addSpacing(14);

    box->addWidget(section(L("Rahmen des Bildes", "Image frame")));
    frame_ = new QComboBox;
    frame_->addItems({L("Kein Rahmen", "No frame"), L("Farbverlauf", "Gradient"), L("Schatten", "Shadow"),
                      L("Dünne Linie", "Thin line"), L("Abgerissenes Papier", "Torn paper")});
    frame_->setFocusPolicy(Qt::ClickFocus);
    connect(frame_, &QComboBox::activated, this, [this](int n) {
        canvas_->setFrame(Frame(n));
        canvas_->setFocus();
    });
    box->addWidget(frame_);
    auto *preview = new QPushButton(L("Vorschau", "Preview"));
    preview->setFocusPolicy(Qt::NoFocus);
    connect(preview, &QPushButton::clicked, this, [this] {
        canvas_->finishText();
        QDialog d(this);
        d.setWindowTitle(L("So wird das Bild gespeichert", "This is how the image is saved"));
        auto *l = new QLabel;
        QPixmap pm = QPixmap::fromImage(canvas_->document().render());
        const QSize room = size() * 0.8 * devicePixelRatioF();
        if (pm.width() > room.width() || pm.height() > room.height()) pm = pm.scaled(room, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        pm.setDevicePixelRatio(devicePixelRatioF());
        l->setPixmap(pm);
        auto *v = new QVBoxLayout(&d);
        v->addWidget(l);
        d.exec();
    });
    box->addWidget(preview);
    box->addSpacing(8);
    box->addWidget(section(L("Wasserzeichen", "Watermark")));
    watermark_ = new QLineEdit;
    watermark_->setPlaceholderText(L("z. B. © Dein Name", "e.g. © your name"));
    connect(watermark_, &QLineEdit::textEdited, canvas_, &Canvas::setWatermark);
    connect(watermark_, &QLineEdit::returnPressed, this, [this] { canvas_->setFocus(); });
    box->addWidget(watermark_);
    box->addStretch();

    auto *scroll = new QScrollArea;
    scroll->setObjectName("rightbar");
    scroll->setWidget(w);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setFixedWidth(244);
    properties_ = scroll;
    return scroll;
}

QWidget *Editor::bottomBar() {
    auto *bar = new QWidget;
    bar->setObjectName("bottombar");
    auto *row = new QHBoxLayout(bar);
    row->setContentsMargins(12, 4, 8, 4);
    row->setSpacing(2);
    tip_ = new QLabel;
    tip_->setObjectName("hint");
    info_ = new QLabel;
    info_->setObjectName("hint");
    row->addWidget(tip_, 1);
    row->addWidget(info_);
    row->addSpacing(14);
    const auto small = [this](const char *id) {
        auto *b = button(id);
        b->setFixedSize(30, 28);
        b->setIconSize({16, 16});
        return b;
    };
    row->addWidget(small("edit.zoomOut"));
    zoom_ = new QToolButton;
    zoom_->setFixedSize(62, 28);
    zoom_->setFocusPolicy(Qt::NoFocus);
    zoom_->setToolTip(actions_["edit.zoom100"]->text());
    connect(zoom_, &QToolButton::clicked, actions_["edit.zoom100"], &QAction::trigger);
    row->addWidget(zoom_);
    row->addWidget(small("edit.zoomIn"));
    row->addWidget(small("edit.fit"));
    return bar;
}

void Editor::showColor(const QColor &c) {
    color_ = c;
    for (int i = 0; i < swatches_.size(); ++i) swatches_[i]->setIcon(swatch(QColor(kColors[i]), QColor(kColors[i]).rgb() == c.rgb()));
}

/// Names the current tool or object and labels the controls accordingly.
void Editor::describe() {
    const Tool t = canvas_->tool();
    const bool select = t == Tool::Select, crop = t == Tool::Crop;
    if (!select && !crop) kind_ = Kind(int(t) - 1);
    const bool any = select ? hasSelection_ : !crop;
    QString name = tools_[t]->text();
    if (select && hasSelection_) name = kind_ == Kind::Image ? L("Bild", "Image") : tools_[Tool(int(kind_) + 1)]->text();
    object_->setText(name);
    const auto is = [this](std::initializer_list<Kind> l) { return std::find(l.begin(), l.end(), kind_) != l.end(); };
    const bool sized = is({Kind::Text, Kind::Bubble, Kind::Step}), lens = is({Kind::Magnifier});
    widthName_->setText(sized ? L("Größe", "Size") : lens ? L("Vergrößerung", "Magnification") : L("Stärke", "Strength"));
    widthValue_->setText(lens ? QString("%1×").arg(1.25 + width_->value() * 0.1875, 0, 'f', 1) : QString::number(width_->value()));
    width_->setEnabled(!any ? select || crop : !is({Kind::Highlight, Kind::Spotlight, Kind::Image}));
    fill_->setEnabled(any && is({Kind::Rect, Kind::Ellipse, Kind::Text, Kind::Bubble}));
    QString tip;
    switch (t) {
    case Tool::Select: tip = L("Anklicken: auswählen · Ziehen: verschieben · Doppelklick: Text ändern", "Click: select · Drag: move · Double click: edit text"); break;
    case Tool::Crop: tip = L("Den Teil aufziehen, der übrig bleiben soll", "Drag over the part to keep"); break;
    case Tool::Arrow: case Tool::Line: tip = L("Ziehen · mit Umschalt in 45°-Schritten", "Drag · hold Shift for 45° steps"); break;
    case Tool::Rect: case Tool::Ellipse: tip = L("Ziehen · mit Umschalt gleichmäßig", "Drag · hold Shift for equal sides"); break;
    case Tool::Text: tip = L("Anklicken und schreiben · Umschalt+Enter: neue Zeile", "Click and type · Shift+Enter: new line"); break;
    case Tool::Bubble: tip = L("Blase aufziehen, dann schreiben · Spitze mit dem Auswahlwerkzeug ziehen", "Drag the bubble, then type · move its tip with the select tool"); break;
    case Tool::Step: tip = L("Anklicken: nächste Nummer setzen", "Click: place the next number"); break;
    case Tool::Magnifier: tip = L("Über der Stelle aufziehen, danach die Lupe mit dem Auswahlwerkzeug zur Seite schieben", "Drag over the spot, then move the lens aside with the select tool"); break;
    default: tip = L("Ziehen zum Zeichnen · Strg+Mausrad: Zoom", "Drag to draw · Ctrl+wheel: zoom");
    }
    tip_->setText(tip);
}

void Editor::refresh() {
    const auto &d = canvas_->document();
    actions_["edit.undo"]->setEnabled(canvas_->canUndo());
    actions_["edit.redo"]->setEnabled(canvas_->canRedo());
    frame_->setCurrentIndex(int(d.frame));
    if (watermark_->text() != d.watermark) watermark_->setText(d.watermark);
    setWindowTitle(QString("%1%2 – SimpleScreenshot").arg(canvas_->modified() ? "● " : "", QFileInfo(path_).fileName()));
    info_->setText(QString("%1 × %2 px").arg(d.base.width()).arg(d.base.height()));
    zoom_->setText(QString("%1 %").arg(qRound(canvas_->zoom() * devicePixelRatioF() * 100)));
}

void Editor::insertFile() {
    const QString f = QFileDialog::getOpenFileName(this, L("Bild einfügen", "Insert image"), QFileInfo(path_).path(),
                                                   L("Bilder", "Images") + " (*.png *.jpg *.jpeg *.webp *.gif *.bmp *.svg)");
    if (f.isEmpty()) return;
    const QImage img(f);
    if (img.isNull()) QMessageBox::warning(this, "SimpleScreenshot", L("Das Bild lässt sich nicht öffnen: ", "Cannot open the image: ") + f);
    else canvas_->insertImage(img);
}

void Editor::paste() {
    const QImage img = clipboardImage();
    if (img.isNull()) tip_->setText(L("In der Zwischenablage ist kein Bild", "There is no image in the clipboard"));
    else canvas_->insertImage(img);
}

bool Editor::save() {
    canvas_->finishText();
    if (!canvas_->document().save(path_, settings_.quality)) {
        QMessageBox::warning(this, "SimpleScreenshot", L("Die Datei konnte nicht gespeichert werden:\n", "The file could not be saved:\n") + path_);
        return false;
    }
    canvas_->setSaved();
    tip_->setText(L("Gespeichert: ", "Saved: ") + path_);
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

void Editor::resizeEvent(QResizeEvent *e) { // tiling desktops hand out narrow windows
    QMainWindow::resizeEvent(e);
    const bool narrow = width() < 860;
    copyButton_->setText(narrow ? QString() : L("Kopieren", "Copy"));
    saveButton_->setText(narrow ? QString() : L("Speichern", "Save"));
    properties_->setFixedWidth(narrow ? 224 : 244);
}

void Editor::closeEvent(QCloseEvent *e) {
    canvas_->finishText();
    if (!canvas_->modified()) return e->accept();
    const auto r = QMessageBox::question(this, "SimpleScreenshot", L("Änderungen speichern?", "Save changes?"),
                                         QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Save);
    e->setAccepted(r == QMessageBox::Discard || (r == QMessageBox::Save && save()));
}

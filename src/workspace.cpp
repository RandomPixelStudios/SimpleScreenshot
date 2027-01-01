#include "workspace.h"
#include "docgen.h"
#include "document.h"
#include "share.h"
#include "util.h"
#include "videodialog.h"
#include <QAction>
#include <QCloseEvent>
#include <QComboBox>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QHBoxLayout>
#include <QImageReader>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QPainter>
#include <QPainterPath>
#include <QProcess>
#include <QPushButton>
#include <QStackedWidget>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <algorithm>

static constexpr QSize kThumb{212, 132};
static constexpr int kInfoRole = Qt::UserRole + 1;

/// Card with the picture on top, name and date below.
class CardDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override { return kThumb + QSize(20, 62); }
    void paint(QPainter *p, const QStyleOptionViewItem &o, const QModelIndex &i) const override {
        const Theme &t = theme();
        const bool on = o.state & QStyle::State_Selected;
        const QRectF card = QRectF(o.rect).adjusted(4, 4, -4, -4);
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        p->setPen(QPen(on ? t.accent : o.state & QStyle::State_MouseOver ? t.muted : t.border, on ? 2.5 : 1));
        p->setBrush(t.panel);
        p->drawRoundedRect(card, 10, 10);
        const QRect pic(int(card.left()) + 6, int(card.top()) + 6, kThumb.width(), kThumb.height());
        qvariant_cast<QIcon>(i.data(Qt::DecorationRole)).paint(p, pic);
        QFont f = o.font;
        f.setWeight(QFont::DemiBold);
        p->setFont(f);
        p->setPen(t.text);
        QRect line(pic.left() + 3, pic.bottom() + 6, pic.width() - 6, 18);
        p->drawText(line, Qt::AlignVCenter, QFontMetrics(f).elidedText(i.data().toString(), Qt::ElideMiddle, line.width()));
        p->setFont(o.font);
        p->setPen(t.muted);
        line.translate(0, 18);
        p->drawText(line, Qt::AlignVCenter, p->fontMetrics().elidedText(i.data(kInfoRole).toString(), Qt::ElideRight, line.width()));
        p->restore();
    }
};

QStringList HistoryList::selectedPaths() const {
    QStringList out;
    for (int r = 0; r < count(); ++r) // in display order, not in the order of clicks
        if (item(r)->isSelected()) out << item(r)->data(Qt::UserRole).toString();
    return out;
}

QMimeData *HistoryList::mimeData(const QList<QListWidgetItem *> &items) const {
    QList<QUrl> urls;
    for (auto *i : items) urls << QUrl::fromLocalFile(i->data(Qt::UserRole).toString());
    auto *m = new QMimeData;
    m->setUrls(urls);
    return m;
}

Workspace::Workspace(const Settings &settings, QWidget *parent) : QWidget(parent) {
    setWindowTitle("SimpleScreenshot");
    resize(1120, 720);
    setMinimumSize(760, 560);
    buildActions();

    list_ = new HistoryList;
    list_->setItemDelegate(new CardDelegate(list_));
    list_->setViewMode(QListView::IconMode);
    list_->setIconSize(kThumb);
    list_->setGridSize(kThumb + QSize(24, 66));
    list_->setResizeMode(QListView::Adjust);
    list_->setMovement(QListView::Static);
    list_->setMouseTracking(true);
    list_->setDragEnabled(true);
    list_->setDragDropMode(QAbstractItemView::DragOnly);
    list_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    list_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    list_->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(list_, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *i) { Q_EMIT openRequested(i->data(Qt::UserRole).toString()); });
    connect(list_, &QWidget::customContextMenuRequested, this, &Workspace::menu);
    connect(list_, &QListWidget::itemSelectionChanged, this, &Workspace::selectionChanged);
    empty_ = new QLabel;
    empty_->setObjectName("hint");
    empty_->setAlignment(Qt::AlignCenter);
    stack_ = new QStackedWidget;
    stack_->addWidget(list_);
    stack_->addWidget(empty_);

    auto *right = new QVBoxLayout;
    right->setSpacing(0);
    right->addWidget(header());
    auto *pad = new QHBoxLayout;
    pad->setContentsMargins(12, 10, 4, 0);
    pad->addWidget(stack_);
    right->addLayout(pad, 1);
    right->addWidget(actionBar());
    auto *box = new QHBoxLayout(this);
    box->setContentsMargins(0, 0, 0, 0);
    box->setSpacing(0);
    box->addWidget(sidebar());
    box->addLayout(right, 1);

    auto *debounce = new QTimer(this);
    debounce->setSingleShot(true);
    debounce->setInterval(250);
    connect(debounce, &QTimer::timeout, this, &Workspace::refresh);
    connect(&watcher_, &QFileSystemWatcher::directoryChanged, debounce, qOverload<>(&QTimer::start));
    setSettings(settings);
    list_->setFocus();
}

void Workspace::buildActions() {
    const auto add = [this](const QString &id, const char *ic, auto fn) {
        QString label;
        for (const auto &h : Settings::hotkeyInfo())
            if (h.id == id) label = h.label;
        auto *a = new QAction(icon(ic), label, this);
        connect(a, &QAction::triggered, this, fn);
        addAction(a);
        actions_[id] = a;
    };
    const auto first = [this] { return list_->selectedPaths().value(0); };
    add("ws.open", "edit", [=, this] { if (!first().isEmpty()) Q_EMIT openRequested(first()); });
    add("ws.copy", "copy", [=, this] {
        const QStringList paths = list_->selectedPaths();
        if (paths.size() == 1 && !isVideo(paths[0])) copyImage(QImage(paths[0]));
        else copyFiles(paths);
        count_->setText(L("In die Zwischenablage kopiert", "Copied to the clipboard"));
    });
    add("ws.pin", "pin", [this] {
        for (const auto &p : list_->selectedPaths().mid(0, 10))
            if (!isVideo(p)) pinImage(QImage(p));
    });
    add("ws.document", "document", [this] { createDocument(list_->selectedPaths()); });
    add("ws.mail", "mail", [this] { mailFiles(list_->selectedPaths(), this); });
    add("ws.rename", "text", [=, this] { if (list_->selectedPaths().size() == 1) renameFile(first()); });
    add("ws.delete", "trash", [this] { removeFiles(list_->selectedPaths()); });
    add("ws.search", "search", [this] {
        search_->setFocus();
        search_->selectAll();
    });
    add("ws.settings", "settings", [this] { Q_EMIT command("settings"); });
}

QWidget *Workspace::sidebar() {
    auto *w = new QWidget;
    w->setObjectName("sidebar");
    w->setFixedWidth(264);
    auto *box = new QVBoxLayout(w);
    box->setContentsMargins(12, 14, 12, 12);
    box->setSpacing(2);
    auto *brand = new QHBoxLayout;
    auto *logo = new QLabel;
    logo->setPixmap(appIcon().pixmap(28, 28));
    auto *name = new QLabel("SimpleScreenshot");
    name->setStyleSheet("font-size:15px;font-weight:600");
    brand->addWidget(logo);
    brand->addWidget(name, 1);
    box->addLayout(brand);
    box->addSpacing(12);
    const auto mode = [&](const char *ic, const QString &text, const QString &id, bool primary = false) {
        auto *b = new QPushButton(icon(ic, primary ? QColor(Qt::white) : QColor()), text);
        b->setIconSize({20, 20});
        if (primary) b->setObjectName("primary");
        else b->setStyleSheet("QPushButton{background:transparent;border:1px solid transparent;text-align:left;padding:8px 10px}"
                              "QPushButton:hover,QPushButton:focus{background:palette(button)}");
        auto *key = new QLabel;
        key->setAttribute(Qt::WA_TransparentForMouseEvents);
        key->setStyleSheet(primary ? "color:rgba(255,255,255,200);background:transparent" : "color:palette(placeholder-text);background:transparent");
        auto *l = new QHBoxLayout(b);
        l->setContentsMargins(0, 0, 12, 0);
        l->addStretch();
        l->addWidget(key);
        connect(b, &QPushButton::clicked, this, [this, id] { Q_EMIT command(id); });
        box->addWidget(b);
        modes_[id] = b;
        modeKeys_[id] = key;
        return b;
    };
    mode("region", L("Bereich", "Region"), "region", true);
    box->addSpacing(4);
    mode("window", L("Fenster", "Window"), "window");
    mode("full", L("Vollbild", "Full screen"), "full");
    mode("repeat", L("Wiederholen", "Repeat"), "repeat");
    auto *scroll = mode("scroll", L("Scrollen", "Scrolling"), "scroll");
    if (isWayland()) {
        scroll->setEnabled(false);
        scroll->setToolTip(L("Nur unter X11 möglich: Wayland erlaubt kein Fernsteuern fremder Fenster.",
                             "X11 only: Wayland does not allow controlling other windows."));
    }
    mode("record", "Video", "record");
    mode("ocr", L("Text kopieren", "Copy text"), "ocr");
    mode("picker", L("Farbe bestimmen", "Pick colour"), "color");
    box->addSpacing(8);
    delay_ = new QComboBox;
    for (int s : {0, 3, 5, 10}) delay_->addItem(s ? L("%1 s Verzögerung", "%1 s delay").arg(s) : L("Ohne Verzögerung", "No delay"), s);
    connect(delay_, &QComboBox::activated, this, [this] { Q_EMIT delayChanged(delay_->currentData().toInt()); });
    box->addWidget(delay_);
    box->addSpacing(14);
    auto *head = new QHBoxLayout;
    auto *label = new QLabel(L("Ordner", "Folders"));
    label->setObjectName("section");
    auto *plus = new QToolButton;
    plus->setIcon(icon("plus"));
    plus->setIconSize({16, 16});
    plus->setToolTip(L("Neuer Ordner", "New folder"));
    connect(plus, &QToolButton::clicked, this, &Workspace::newFolder);
    head->addWidget(label, 1);
    head->addWidget(plus);
    box->addLayout(head);
    folders_ = new QListWidget;
    folders_->setObjectName("nav");
    folders_->setIconSize({18, 18});
    folders_->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(folders_, &QListWidget::currentItemChanged, this, [this](QListWidgetItem *i) { if (i) openFolder(i->data(Qt::UserRole).toString()); });
    connect(folders_, &QWidget::customContextMenuRequested, this, &Workspace::folderMenu);
    box->addWidget(folders_, 1);
    auto *options = new QPushButton(icon("settings"), L("Optionen", "Settings"));
    options->setIconSize({20, 20});
    connect(options, &QPushButton::clicked, actions_["ws.settings"], &QAction::trigger);
    box->addWidget(options);
    return w;
}

QWidget *Workspace::header() {
    auto *w = new QWidget;
    auto *row = new QHBoxLayout(w);
    row->setContentsMargins(20, 14, 16, 2);
    title_ = new QLabel;
    title_->setObjectName("title");
    title_->setTextFormat(Qt::PlainText);
    row->addWidget(title_, 1);
    search_ = new QLineEdit;
    search_->setPlaceholderText(L("Name suchen", "Search name"));
    search_->setClearButtonEnabled(true);
    search_->addAction(icon("search", theme().muted), QLineEdit::LeadingPosition);
    search_->setMaximumWidth(240);
    connect(search_, &QLineEdit::textChanged, this, &Workspace::refresh);
    type_ = new QComboBox;
    type_->addItems({L("Alle", "All"), L("Bilder", "Images"), "Videos"});
    connect(type_, &QComboBox::activated, this, &Workspace::refresh);
    auto *open = new QToolButton;
    open->setIcon(icon("folder"));
    open->setIconSize({20, 20});
    open->setToolTip(L("Im Dateimanager öffnen", "Open in the file manager"));
    connect(open, &QToolButton::clicked, this, [this] { QDesktopServices::openUrl(QUrl::fromLocalFile(folder_)); });
    row->addWidget(search_, 1);
    row->addWidget(type_);
    row->addWidget(open);
    return w;
}

QWidget *Workspace::actionBar() {
    auto *w = new QWidget;
    w->setObjectName("bottombar");
    auto *row = new QHBoxLayout(w);
    row->setContentsMargins(20, 7, 12, 7);
    row->setSpacing(4);
    count_ = new QLabel;
    count_->setObjectName("hint");
    row->addWidget(count_, 1);
    for (auto id : {"ws.open", "ws.copy", "ws.pin", "ws.document", "ws.mail", "ws.delete"}) {
        auto *b = new QToolButton;
        b->setDefaultAction(actions_[id]);
        b->setIconSize({19, 19});
        if (QString(id) == "ws.open" || QString(id) == "ws.copy") b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        row->addWidget(b);
    }
    return w;
}

void Workspace::setSettings(const Settings &s) {
    for (auto it = actions_.begin(); it != actions_.end(); ++it) {
        const QKeySequence key = s.hotkeys.value(it.key());
        it.value()->setShortcut(key);
        it.value()->setToolTip(key.isEmpty() ? it.value()->text() : QString("%1  (%2)").arg(it.value()->text(), keyText(key)));
    }
    for (auto it = modeKeys_.begin(); it != modeKeys_.end(); ++it) it.value()->setText(keyText(s.hotkeys.value(it.key())));
    setDelay(s.delay);
    if (root_ != s.directory) {
        root_ = folder_ = s.directory;
        QDir().mkpath(root_);
        openFolder(root_);
    }
}

void Workspace::openFolder(const QString &path) {
    folder_ = QFileInfo(path).isDir() ? path : root_;
    if (!watcher_.directories().isEmpty()) watcher_.removePaths(watcher_.directories());
    watcher_.addPath(root_);
    if (folder_ != root_) watcher_.addPath(folder_);
    list_->clearSelection();
    refresh();
}

void Workspace::refreshFolders() {
    const QSignalBlocker block(folders_);
    folders_->clear();
    const auto add = [this](const QString &name, const QString &path) {
        auto *i = new QListWidgetItem(icon("folder"), name, folders_);
        i->setSizeHint({0, 38});
        i->setData(Qt::UserRole, path);
        if (path == folder_) folders_->setCurrentItem(i);
    };
    add(L("Aufnahmen", "Captures"), root_);
    for (const auto &fi : QDir(root_).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::LocaleAware)) add(fi.fileName(), fi.filePath());
    title_->setText(folders_->currentItem() ? folders_->currentItem()->text() : QString());
}

void Workspace::newFolder() {
    const QString name = QInputDialog::getText(this, L("Neuer Ordner", "New folder"), L("Name:", "Name:")).trimmed().replace('/', '_');
    if (name.isEmpty() || name.startsWith('.')) return;
    const QString path = QDir(root_).filePath(name);
    if (!QDir(path).exists() && !QDir().mkpath(path)) {
        QMessageBox::warning(this, windowTitle(), L("Der Ordner konnte nicht angelegt werden.", "The folder could not be created."));
        return;
    }
    openFolder(path);
}

void Workspace::folderMenu(const QPoint &pos) {
    auto *i = folders_->itemAt(pos);
    if (!i) return;
    const QString path = i->data(Qt::UserRole).toString();
    QMenu m;
    m.addAction(icon("folder"), L("Im Dateimanager öffnen", "Open in the file manager"), this, [=] { QDesktopServices::openUrl(QUrl::fromLocalFile(path)); });
    m.addAction(icon("plus"), L("Neuer Ordner …", "New folder …"), this, &Workspace::newFolder);
    if (path != root_)
        m.addAction(icon("trash"), L("Leeren Ordner entfernen", "Remove empty folder"), this, [=, this] { // never touches contents
            if (!QDir().rmdir(path)) QMessageBox::information(this, windowTitle(), L("Der Ordner ist nicht leer.", "The folder is not empty."));
            else openFolder(root_);
        });
    m.exec(folders_->viewport()->mapToGlobal(pos));
}

void Workspace::moveTo(const QStringList &paths, const QString &folder) {
    QStringList failed;
    for (const auto &p : paths) {
        const QString to = QDir(folder).filePath(QFileInfo(p).fileName());
        if (!QFile::exists(to) && QFile::rename(p, to)) Document::renamed(p, to);
        else failed << QFileInfo(p).fileName();
    }
    if (!failed.isEmpty())
        QMessageBox::warning(this, windowTitle(), L("Konnte nicht verschoben werden (gibt es den Namen dort schon?):\n", "Could not be moved (does the name already exist there?):\n") + failed.join('\n'));
    refresh();
}

void Workspace::setRecording(bool on) {
    modes_["record"]->setIcon(on ? icon("stop", QColor("#ef4444")) : icon("record"));
    modes_["record"]->setText(on ? L("Aufnahme stoppen", "Stop recording") : "Video");
}

void Workspace::setDelay(int s) {
    int i = delay_->findData(s);
    if (i < 0) {
        delay_->addItem(L("%1 s Verzögerung", "%1 s delay").arg(s), s);
        i = delay_->count() - 1;
    }
    delay_->setCurrentIndex(i);
}

void Workspace::selectionChanged() {
    const QStringList paths = list_->selectedPaths();
    const int n = int(paths.size());
    const bool images = n > 0 && std::none_of(paths.begin(), paths.end(), isVideo);
    for (auto id : {"ws.open", "ws.rename"}) actions_[id]->setEnabled(n == 1);
    for (auto id : {"ws.copy", "ws.mail", "ws.delete"}) actions_[id]->setEnabled(n > 0);
    for (auto id : {"ws.pin", "ws.document"}) actions_[id]->setEnabled(images);
    count_->setText(n ? L("%1 von %2 ausgewählt", "%1 of %2 selected").arg(n).arg(list_->count())
                      : list_->count() == 1 ? L("1 Datei", "1 file") : L("%1 Dateien", "%1 files").arg(list_->count()));
}

static QIcon thumbnail(const QImage &src, bool video) {
    QPixmap pm(kThumb * 2);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath clip;
    clip.addRoundedRect(pm.rect(), 14, 14);
    p.setClipPath(clip);
    p.fillRect(pm.rect(), QColor(128, 138, 148, 45));
    if (!src.isNull()) {
        const QImage s = src.scaled(pm.size(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
        p.drawImage((pm.width() - s.width()) / 2, (pm.height() - s.height()) / 2, s);
    }
    if (video) {
        const QPointF c = QRectF(pm.rect()).center();
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 160));
        p.drawEllipse(c, 34, 34);
        p.setBrush(Qt::white);
        p.drawPolygon(QPolygonF{c + QPointF(-10, -16), c + QPointF(18, 0), c + QPointF(-10, 16)});
    }
    return pm;
}

static QString thumbKey(const QFileInfo &fi) { return fi.filePath() + QString::number(fi.lastModified().toMSecsSinceEpoch()); }

void Workspace::refresh() {
    if (!QFileInfo(folder_).isDir()) folder_ = root_;
    refreshFolders();
    const QStringList selected = list_->selectedPaths();
    {
        const QSignalBlocker block(list_);
        list_->clear();
        pending_.clear();
        const QStringList pictures{"*.png", "*.jpg", "*.jpeg", "*.webp", "*.gif"}, videos{"*.mp4", "*.webm", "*.mkv"};
        const int type = type_->currentIndex();
        const auto files = QDir(folder_).entryInfoList(type == 1 ? pictures : type == 2 ? videos : pictures + videos, QDir::Files, QDir::Time);
        static const QIcon blank = thumbnail({}, false);
        for (const auto &fi : files) {
            if (!search_->text().isEmpty() && !fi.fileName().contains(search_->text(), Qt::CaseInsensitive)) continue;
            if (list_->count() >= 500) break;
            const QString key = thumbKey(fi);
            auto *i = new QListWidgetItem(thumbs_.value(key, blank), fi.fileName(), list_);
            i->setData(Qt::UserRole, fi.filePath());
            i->setData(kInfoRole, QLocale().toString(fi.lastModified(), QLocale::ShortFormat) + "  ·  " + QLocale().formattedDataSize(fi.size(), 1));
            i->setToolTip(fi.fileName());
            i->setSelected(selected.contains(fi.filePath()));
            if (!thumbs_.contains(key)) pending_ << fi.filePath();
        }
    }
    const QString key = keyText(Settings::shortcut("region"));
    empty_->setText(!search_->text().isEmpty() || type_->currentIndex() ? L("Nichts gefunden", "Nothing found")
                    : folder_ != root_ ? L("Dieser Ordner ist leer.\nAufnahmen per Rechtsklick hierher verschieben.", "This folder is empty.\nRight-click captures to move them here.")
                    : key.isEmpty() ? L("Noch keine Aufnahmen", "No captures yet")
                                    : L("Noch keine Aufnahmen\nMit %1 einen Bereich aufnehmen", "No captures yet\nPress %1 to capture a region").arg(key));
    stack_->setCurrentIndex(list_->count() ? 0 : 1);
    selectionChanged();
    if (!pending_.isEmpty()) QTimer::singleShot(0, this, &Workspace::loadThumbnails);
}

void Workspace::loadThumbnails() { // one per event loop round, the window stays responsive
    if (pending_.isEmpty()) return;
    const QString path = pending_.takeFirst(), key = thumbKey(QFileInfo(path));
    const auto apply = [this, path, key](const QImage &img) {
        thumbs_[key] = thumbnail(img, isVideo(path));
        for (int i = 0; i < list_->count(); ++i)
            if (list_->item(i)->data(Qt::UserRole).toString() == path) list_->item(i)->setIcon(thumbs_[key]);
        QTimer::singleShot(0, this, &Workspace::loadThumbnails);
    };
    if (isVideo(path)) {
        auto *p = new QProcess(this);
        connect(p, &QProcess::finished, this, [p, apply] {
            apply(QImage::fromData(p->readAllStandardOutput()));
            p->deleteLater();
        });
        connect(p, &QProcess::errorOccurred, this, [p, apply](QProcess::ProcessError e) {
            if (e != QProcess::FailedToStart) return;
            apply({});
            p->deleteLater();
        });
        p->start("ffmpeg", {"-loglevel", "error", "-i", path, "-frames:v", "1", "-vf", "scale=400:-2", "-f", "image2pipe", "-c:v", "png", "-"});
        return;
    }
    QImageReader r(path);
    if (const QSize s = r.size(); s.width() > kThumb.width() * 2 || s.height() > kThumb.height() * 2)
        r.setScaledSize(s.scaled(kThumb * 2, Qt::KeepAspectRatio).expandedTo({1, 1}));
    apply(r.read());
}

void Workspace::menu(const QPoint &pos) {
    const QStringList paths = list_->selectedPaths();
    if (paths.isEmpty()) return;
    const QString path = paths.first();
    const bool one = paths.size() == 1, images = std::none_of(paths.begin(), paths.end(), isVideo);
    QMenu m;
    m.addAction(actions_["ws.open"]);
    if (one && !images) m.addAction(icon("cut"), L("Schneiden und umwandeln …", "Trim and convert …"), this, [=, this] { editVideo(path); });
    m.addAction(actions_["ws.copy"]);
    if (images) m.addAction(actions_["ws.pin"]);
    if (one && images) m.addAction(icon("ocr"), L("Text erkennen", "Recognise text"), this, [=, this] { Q_EMIT ocrRequested(QImage(path)); });
    m.addSeparator();
    if (images) m.addAction(actions_["ws.document"]);
    if (!one && images) m.addAction(icon("scroll"), L("Bilder untereinander zusammenfügen", "Join images vertically"), this, [=, this] { merge(paths); });
    m.addAction(actions_["ws.mail"]);
    m.addAction(icon("document"), L("Dateipfad kopieren", "Copy file path"), this, [=] { copyText(paths.join('\n')); });
    m.addSeparator();
    auto *move = m.addMenu(icon("folder"), L("Verschieben nach", "Move to"));
    for (int i = 0; i < folders_->count(); ++i) {
        const QString to = folders_->item(i)->data(Qt::UserRole).toString();
        if (to != folder_) move->addAction(folders_->item(i)->text().replace('&', "&&"), this, [=, this] { moveTo(paths, to); });
    }
    move->setEnabled(!move->isEmpty());
    if (one) m.addAction(actions_["ws.rename"]);
    m.addAction(actions_["ws.delete"]);
    m.exec(list_->viewport()->mapToGlobal(pos));
}

void Workspace::editVideo(const QString &path) {
    VideoDialog d(path, this);
    connect(&d, &VideoDialog::written, this, [this](const QString &to) { Q_EMIT message(L("Gespeichert: ", "Saved: ") + to); });
    d.exec();
    refresh();
}

void Workspace::createDocument(QStringList paths) {
    std::reverse(paths.begin(), paths.end()); // the list shows the newest first, a guide starts with the oldest
    GuideDialog d(paths, this);
    if (d.exec() != QDialog::Accepted) return;
    Q_EMIT message(L("Dokument gespeichert: ", "Document saved: ") + d.result());
    QDesktopServices::openUrl(QUrl::fromLocalFile(d.result()));
}

void Workspace::removeFiles(const QStringList &paths) {
    QStringList failed;
    for (const auto &p : paths) {
        if (QFile::moveToTrash(p)) Document::forget(p);
        else failed << QFileInfo(p).fileName();
    }
    if (!failed.isEmpty())
        QMessageBox::warning(this, windowTitle(), L("Konnte nicht in den Papierkorb gelegt werden:\n", "Could not be moved to trash:\n") + failed.join('\n'));
    refresh();
}

void Workspace::renameFile(const QString &path) {
    const QFileInfo fi(path);
    const QString name = QInputDialog::getText(this, windowTitle(), L("Neuer Name:", "New name:"), QLineEdit::Normal, fi.completeBaseName()).trimmed();
    if (name.isEmpty() || name == fi.completeBaseName()) return;
    const QString to = fi.path() + '/' + QString(name).replace('/', '_') + '.' + fi.suffix();
    if (QFile::exists(to) || !QFile::rename(path, to)) {
        QMessageBox::warning(this, windowTitle(), L("Umbenennen nicht möglich. Gibt es den Namen schon?", "Could not rename. Does the name already exist?"));
        return;
    }
    Document::renamed(path, to);
    refresh();
}

void Workspace::merge(const QStringList &paths) {
    QList<QImage> images;
    QSize size;
    for (const auto &p : paths) {
        QImage i(p);
        if (i.isNull()) continue;
        size = {qMax(size.width(), i.width()), size.height() + i.height()};
        images << i;
    }
    if (images.size() < 2) return;
    QImage out(size, QImage::Format_ARGB32_Premultiplied);
    if (out.isNull()) return;
    out.fill(Qt::transparent);
    QPainter p(&out);
    int y = 0;
    for (const auto &i : std::as_const(images)) {
        p.drawImage(0, y, i);
        y += i.height();
    }
    p.end();
    const QFileInfo fi(paths.first());
    QString to;
    for (int n = 1; to.isEmpty() || QFile::exists(to); ++n) to = QString("%1/%2_merged%3.png").arg(fi.path(), fi.completeBaseName()).arg(n);
    if (exportImage(out, to, -1)) Q_EMIT openRequested(to);
}

void Workspace::closeEvent(QCloseEvent *e) {
    e->accept();
    Q_EMIT closed();
}

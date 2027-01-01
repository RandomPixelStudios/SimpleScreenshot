#include "workspace.h"
#include "document.h"
#include "util.h"
#include <QCloseEvent>
#include <QComboBox>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QHBoxLayout>
#include <QImageReader>
#include <QInputDialog>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QPainter>
#include <QPainterPath>
#include <QProcess>
#include <QShortcut>
#include <QTimer>
#include <QToolButton>
#include <QUrl>

static constexpr QSize kThumb{184, 116};

QStringList HistoryList::selectedPaths() const {
    QStringList out;
    for (auto *i : selectedItems()) out << i->data(Qt::UserRole).toString();
    return out;
}

QMimeData *HistoryList::mimeData(const QList<QListWidgetItem *> &items) const {
    QList<QUrl> urls;
    for (auto *i : items) urls << QUrl::fromLocalFile(i->data(Qt::UserRole).toString());
    auto *m = new QMimeData;
    m->setUrls(urls);
    return m;
}

Workspace::Workspace(const QString &directory, QWidget *parent) : QWidget(parent) {
    setWindowTitle("SimpleScreenshot");
    resize(880, 600);
    auto *top = new QHBoxLayout;
    top->setSpacing(4);
    const auto button = [&](const char *ic, const QString &text, const QString &id) {
        auto *b = new QToolButton;
        b->setIcon(icon(ic));
        b->setIconSize({26, 26});
        b->setText(text);
        b->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        b->setMinimumWidth(78);
        connect(b, &QToolButton::clicked, this, [this, id] { Q_EMIT command(id); });
        top->addWidget(b);
        return b;
    };
    button("region", L("Bereich", "Region"), "region");
    button("window", L("Fenster", "Window"), "window");
    button("full", L("Vollbild", "Full screen"), "full");
    auto *scroll = button("scroll", L("Scrollen", "Scrolling"), "scroll");
    if (isWayland()) {
        scroll->setEnabled(false);
        scroll->setToolTip(L("Nur unter X11 möglich: Wayland erlaubt kein Fernsteuern fremder Fenster.",
                             "X11 only: Wayland does not allow controlling other windows."));
    }
    record_ = button("record", "Video", "record");
    button("picker", L("Farbe", "Colour"), "color");
    top->addStretch();
    delay_ = new QComboBox;
    for (int s : {0, 3, 5, 10}) delay_->addItem(s ? L("%1 s Verzögerung", "%1 s delay").arg(s) : L("Sofort", "No delay"), s);
    connect(delay_, &QComboBox::activated, this, [this] { Q_EMIT delayChanged(delay_->currentData().toInt()); });
    top->addWidget(delay_);
    button("folder", L("Ordner", "Folder"), "folder");
    button("settings", L("Optionen", "Settings"), "settings");

    list_ = new HistoryList;
    list_->setViewMode(QListView::IconMode);
    list_->setIconSize(kThumb);
    list_->setGridSize({208, 166});
    list_->setResizeMode(QListView::Adjust);
    list_->setMovement(QListView::Static);
    list_->setDragEnabled(true);
    list_->setDragDropMode(QAbstractItemView::DragOnly);
    list_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    list_->setTextElideMode(Qt::ElideMiddle);
    list_->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(list_, &QListWidget::itemActivated, this, [this](QListWidgetItem *i) { Q_EMIT openRequested(i->data(Qt::UserRole).toString()); });
    connect(list_, &QWidget::customContextMenuRequested, this, &Workspace::menu);
    connect(new QShortcut(QKeySequence::Delete, list_), &QShortcut::activated, this, [this] { removeFiles(list_->selectedPaths()); });

    auto *box = new QVBoxLayout(this);
    box->setContentsMargins(10, 10, 10, 10);
    box->addLayout(top);
    box->addWidget(list_, 1);

    auto *debounce = new QTimer(this);
    debounce->setSingleShot(true);
    debounce->setInterval(250);
    connect(debounce, &QTimer::timeout, this, &Workspace::refresh);
    connect(&watcher_, &QFileSystemWatcher::directoryChanged, debounce, qOverload<>(&QTimer::start));
    setDirectory(directory);
}

void Workspace::setDirectory(const QString &directory) {
    directory_ = directory;
    QDir().mkpath(directory);
    if (!watcher_.directories().isEmpty()) watcher_.removePaths(watcher_.directories());
    watcher_.addPath(directory);
    refresh();
}

void Workspace::setRecording(bool on) {
    record_->setIcon(on ? icon("stop", QColor("#f87171")) : icon("record"));
    record_->setText(on ? "Stopp" : "Video");
}

void Workspace::setDelay(int s) {
    int i = delay_->findData(s);
    if (i < 0) {
        delay_->addItem(L("%1 s Verzögerung", "%1 s delay").arg(s), s);
        i = delay_->count() - 1;
    }
    delay_->setCurrentIndex(i);
}

static QIcon thumbnail(const QImage &src, bool video) {
    QPixmap pm(kThumb * 2);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath clip;
    clip.addRoundedRect(pm.rect(), 14, 14);
    p.setClipPath(clip);
    p.fillRect(pm.rect(), QColor("#272d38"));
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
    const QStringList selected = list_->selectedPaths();
    list_->clear();
    pending_.clear();
    const auto files = QDir(directory_).entryInfoList({"*.png", "*.jpg", "*.jpeg", "*.webp", "*.gif", "*.mp4", "*.webm", "*.mkv"},
                                                      QDir::Files, QDir::Time);
    static const QIcon empty = thumbnail({}, false);
    for (const auto &fi : files.mid(0, 300)) {
        const QString key = thumbKey(fi);
        auto *i = new QListWidgetItem(thumbs_.value(key, empty), fi.fileName(), list_);
        i->setData(Qt::UserRole, fi.filePath());
        i->setToolTip(fi.fileName() + '\n' + QLocale().toString(fi.lastModified(), QLocale::ShortFormat) + "\n"
                      + QLocale().formattedDataSize(fi.size()));
        i->setSelected(selected.contains(fi.filePath()));
        if (!thumbs_.contains(key)) pending_ << fi.filePath();
    }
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
    const bool video = isVideo(path);
    QMenu m;
    if (paths.size() == 1) {
        m.addAction(video ? L("Abspielen", "Play") : L("Bearbeiten", "Edit"), this, [=, this] { Q_EMIT openRequested(path); });
        if (!video) {
            m.addAction(L("Bild kopieren", "Copy image"), this, [=] { copyImage(QImage(path)); });
            m.addAction(L("Text erkennen", "Recognise text"), this, [=, this] { Q_EMIT ocrRequested(QImage(path)); });
        } else {
            m.addAction(L("In GIF umwandeln", "Convert to GIF"), this, [=, this] { makeGif(path); });
        }
        m.addAction(L("Umbenennen …", "Rename …"), this, [=, this] { renameFile(path); });
    } else if (std::none_of(paths.begin(), paths.end(), isVideo)) {
        m.addAction(L("Bilder untereinander zusammenfügen", "Join images vertically"), this, [=, this] { merge(paths); });
    }
    m.addAction(L("Dateipfad kopieren", "Copy file path"), this, [=] { copyText(paths.join('\n')); });
    m.addSeparator();
    m.addAction(L("In den Papierkorb", "Move to trash"), this, [=, this] { removeFiles(paths); });
    m.exec(list_->viewport()->mapToGlobal(pos));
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

void Workspace::makeGif(const QString &path) {
    const QFileInfo fi(path);
    const QString to = fi.path() + '/' + fi.completeBaseName() + ".gif";
    auto *p = new QProcess(this);
    connect(p, &QProcess::finished, this, [this, p, to](int code) {
        Q_EMIT message(code == 0 ? L("GIF gespeichert: ", "GIF saved: ") + to
                                 : L("GIF-Umwandlung fehlgeschlagen: ", "GIF conversion failed: ") + QString::fromLocal8Bit(p->readAllStandardError()).right(300));
        p->deleteLater();
    });
    Q_EMIT message(L("GIF wird erstellt …", "Creating GIF …"));
    p->start("ffmpeg", {"-loglevel", "error", "-y", "-i", path, "-filter_complex",
                        "fps=12,scale='min(960,iw)':-2:flags=lanczos,split[a][b];[a]palettegen[p];[b][p]paletteuse", to});
}

void Workspace::closeEvent(QCloseEvent *e) {
    e->accept();
    Q_EMIT closed();
}

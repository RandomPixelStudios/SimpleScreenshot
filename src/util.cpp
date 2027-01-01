#include "util.h"
#include <QApplication>
#include <QBuffer>
#include <QClipboard>
#include <QFileInfo>
#include <QHash>
#include <QIconEngine>
#include <QLocale>
#include <QMimeData>
#include <QPainter>
#include <QPalette>
#include <QProcess>
#include <QStandardPaths>
#include <QSvgRenderer>
#include <QUrl>

QString L(const char *de, const char *en) {
    static const bool german = QLocale::system().language() == QLocale::German;
    return QString::fromUtf8(german ? de : en);
}

QString keyText(const QKeySequence &key) {
    return key.toString(QKeySequence::NativeText).replace("Meta+", "Super+").replace("Return", "Enter");
}

static QPixmap renderSvg(const QString &svg, int size) {
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    QSvgRenderer(svg.toUtf8()).render(&p);
    return pm;
}

static void initResources() { Q_INIT_RESOURCE(app); } // needed because of the static library

static Theme current;
const Theme &theme() { return current; }

static const char *iconPath(const QString &name) {
    static const QHash<QString, const char *> paths{
        {"region", "M4 8V4H8M16 4H20V8M20 16V20H16M8 20H4V16M9 12H15M12 9V15"},
        {"window", "M3 5H21V19H3ZM3 9H21M6 7H6.1M9 7H9.1"},
        {"full", "M3 4H21V16H3ZM8 20H16M12 16V20"},
        {"scroll", "M6 3H18V21H6ZM12 7V16M9 13L12 16L15 13"},
        {"record", "M3 6H15V18H3ZM15 11L21 7V17L15 13"},
        {"stop", "M6 6H18V18H6Z"},
        {"picker", "M4 20L5 16L14 7L17 10L8 19ZM13 6L18 11M16 8L19 5"},
        {"settings", "M4 7H11M17 7H20M4 17H7M13 17H20M14 4V10M10 14V20"},
        {"folder", "M3 6H9L11 8H21V19H3Z"},
        {"edit", "M4 20L5 16L16 5L19 8L8 19ZM14 7L17 10"},
        {"select", "M6 3L18 12L12 13L9 19Z"},
        {"arrow", "M5 19L19 5M10 5H19V14"},
        {"line", "M5 19L19 5"},
        {"rect", "M4 6H20V18H4Z"},
        {"ellipse", "M3 12A9 7 0 1 0 21 12A9 7 0 1 0 3 12"},
        {"pen", "M3 16C6 6 9 6 10 12S14 19 16 12S19 7 21 8"},
        {"highlight", "M4 21H20M8 16L7 12L15 4L19 8L11 16Z"},
        {"text", "M5 7V4H19V7M12 4V20M9 20H15"},
        {"step", "M3 12A9 9 0 1 0 21 12A9 9 0 1 0 3 12M10 9L12.5 7V17"},
        {"blur", "M12 3C8 9 6 11 6 15A6 6 0 0 0 18 15C18 11 16 9 12 3Z"},
        {"pixelate", "M4 4H20V20H4ZM4 12H20M12 4V20"},
        {"spotlight", "M8 12A4 4 0 1 0 16 12A4 4 0 1 0 8 12M12 2V5M12 19V22M2 12H5M19 12H22"},
        {"crop", "M7 2V17H22M2 7H17V22"},
        {"undo", "M8 4L4 8L8 12M4 8H14A5 5 0 0 1 14 18H8"},
        {"redo", "M16 4L20 8L16 12M20 8H10A5 5 0 0 0 10 18H16"},
        {"copy", "M8 8H20V20H8ZM16 8V4H4V16H8"},
        {"save", "M4 4H17L20 7V20H4ZM8 4V9H15V4M8 20V14H16V20"},
        {"export", "M12 15V3M8 7L12 3L16 7M4 14V20H20V14"},
        {"frame", "M6 6H18V18H6ZM3 9V3H9M15 21H21V15"},
        {"resize", "M4 14V20H10M20 10V4H14M4 20L20 4"},
        {"ocr", "M4 8V4H8M16 4H20V8M20 16V20H16M8 20H4V16M8 9H16M12 9V16"},
        {"fit", "M4 9V4H9M15 4H20V9M20 15V20H15M9 20H4V15"},
        {"fill", "M4 4H20V20H4ZM8 8H16V16H8ZM10 12H14"},
        {"bubble", "M4 4H20V16H11L7 20V16H4Z"},
        {"magnifier", "M4 10.5A6.5 6.5 0 1 0 17 10.5A6.5 6.5 0 1 0 4 10.5M15.5 15.5L21 21M10.5 8V13M8 10.5H13"},
        {"image", "M3 5H21V19H3ZM3 16L8 11L12 15L15 12L21 18M15.5 8.5H15.6"},
        {"rotate-left", "M4 4V9H9M4.5 9A8 8 0 1 1 4 13"},
        {"rotate-right", "M20 4V9H15M19.5 9A8 8 0 1 0 20 13"},
        {"flip-h", "M12 3V21M9 7L3 18H9ZM15 7L21 18H15Z"},
        {"flip-v", "M3 12H21M7 9L18 3V9ZM7 15L18 21V15Z"},
        {"pin", "M9 3H15L14 10L18 14H6L10 10ZM12 14V21"},
        {"mail", "M3 6H21V18H3ZM3 7L12 13L21 7"},
        {"print", "M7 9V3H17V9M7 17H4V9H20V17H17M7 14H17V21H7Z"},
        {"document", "M6 3H14L19 8V21H6ZM14 3V8H19M9 13H16M9 17H16"},
        {"trash", "M4 7H20M9 7V4H15V7M6 7L7 20H17L18 7M10 11V16M14 11V16"},
        {"search", "M4 10.5A6.5 6.5 0 1 0 17 10.5A6.5 6.5 0 1 0 4 10.5M15.5 15.5L21 21"},
        {"plus", "M12 5V19M5 12H19"},
        {"minus", "M5 12H19"},
        {"reset", "M4 4V9H9M4.5 9A8 8 0 1 1 4 13"},
        {"clear", "M6 6L18 18M18 6L6 18"},
        {"repeat", "M4 11A5 5 0 0 1 9 6H19M16 3L19 6L16 9M20 13A5 5 0 0 1 15 18H5M8 15L5 18L8 21"},
        {"keyboard", "M2 6H22V18H2ZM6 10H6.1M10 10H10.1M14 10H14.1M18 10H18.1M7 14H17"},
        {"clipboard", "M8 5H5V21H19V5H16M8 3H16V7H8Z"},
        {"cut", "M7 3V17M7 21H7.1M17 3V17M17 21H17.1M3 7H21"},
        {"more", "M5 12H5.1M12 12H12.1M19 12H19.1"},
        {"info", "M3 12A9 9 0 1 0 21 12A9 9 0 1 0 3 12M12 11V16M12 8H12.1"},
        {"play", "M7 4L19 12L7 20Z"},
    };
    return paths.value(name, "");
}

namespace {
/// Draws at paint time: always sharp and always in the colours of the current theme.
class LineIcon : public QIconEngine {
public:
    LineIcon(QString name, QColor color) : name_(std::move(name)), color_(std::move(color)) {}
    void paint(QPainter *p, const QRect &r, QIcon::Mode mode, QIcon::State state) override {
        QColor c = color_.isValid() ? color_ : state == QIcon::On || mode == QIcon::Selected ? QColor(Qt::white) : current.text;
        if (mode == QIcon::Disabled) c.setAlpha(80);
        QSvgRenderer(QString("<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24'><path d='%1' fill='none' stroke='%2' "
                             "stroke-opacity='%3' stroke-width='1.7' stroke-linecap='round' stroke-linejoin='round'/></svg>")
                         .arg(QLatin1String(iconPath(name_)), c.name()).arg(c.alphaF()).toUtf8()).render(p, r);
    }
    QPixmap pixmap(const QSize &size, QIcon::Mode mode, QIcon::State state) override {
        QPixmap pm(size);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        paint(&p, pm.rect(), mode, state);
        return pm;
    }
    QIconEngine *clone() const override { return new LineIcon(*this); }
private:
    QString name_;
    QColor color_;
};
}

QIcon icon(const QString &name, const QColor &color) { return QIcon(new LineIcon(name, color)); }

QIcon appIcon(bool recording) {
    initResources();
    QFile f(":/app.svg");
    if (!f.open(QIODevice::ReadOnly)) return {};
    QString svg = QString::fromUtf8(f.readAll());
    if (recording) svg.replace("#27cdb6", "#ff7a6b").replace("#0a5c63", "#b3202c").replace("#ffc24b", "#ffffff").replace("#074349", "#7d1420");
    QIcon ic;
    for (int s : {16, 22, 24, 32, 48, 64, 128, 256}) ic.addPixmap(renderSvg(svg, s));
    return ic;
}

void applyTheme(ThemeMode mode) {
    static const bool systemDark = QGuiApplication::palette().color(QPalette::Window).lightness() < 128; // before we change it
    const bool dark = mode == ThemeMode::Dark || (mode == ThemeMode::System && systemDark);
    initResources();
    current = dark ? Theme{"#16191d", "#1e2227", "#2a2f36", "#383e47", "#e9ecef", "#98a1ad", "#0f8a7e", "#0f1114"}
                   : Theme{"#f4f6f7", "#ffffff", "#e9edef", "#d3d9dd", "#1a2024", "#5d6770", "#0c7c72", "#dfe4e7"};
    const Theme &t = current;
    QApplication::setStyle("Fusion");
    QPalette p;
    p.setColor(QPalette::Window, t.window);
    p.setColor(QPalette::Base, t.panel);
    p.setColor(QPalette::AlternateBase, t.raised);
    p.setColor(QPalette::Button, t.raised);
    p.setColor(QPalette::ToolTipBase, t.raised);
    p.setColor(QPalette::Mid, t.border);
    for (auto r : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText, QPalette::ToolTipText}) p.setColor(r, t.text);
    QColor faint = t.muted;
    faint.setAlpha(130);
    for (auto r : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText}) p.setColor(QPalette::Disabled, r, faint);
    p.setColor(QPalette::PlaceholderText, t.muted);
    p.setColor(QPalette::Highlight, t.accent);
    p.setColor(QPalette::HighlightedText, Qt::white);
    p.setColor(QPalette::Link, t.accent);
    QApplication::setPalette(p);
    QString css = R"(
        * { dialogbuttonbox-buttons-have-icons: 0; }
        QToolTip { background:@raised; color:@text; border:1px solid @border; padding:4px 7px; }
        QWidget#panel { background:@panel; }
        QWidget#topbar { background:@panel; border-bottom:1px solid @border; }
        QWidget#bottombar { background:@panel; border-top:1px solid @border; }
        QWidget#sidebar { background:@panel; border-right:1px solid @border; }
        QWidget#rightbar { background:@panel; border-left:1px solid @border; }
        QLabel#title { font-size:19px; font-weight:600; }
        QLabel#section { color:@muted; font-weight:600; }
        QLabel#hint { color:@muted; }
        QToolButton { border:none; border-radius:7px; padding:6px; color:@text; }
        QToolButton:hover { background:@raised; }
        QToolButton:checked, QToolButton:pressed { background:@accent; color:white; }
        QToolButton:disabled { color:@faint; }
        QToolButton:focus { background:@raised; }
        QToolButton:checked:focus { background:@accent; }
        QToolButton::menu-indicator { image:none; }
        QPushButton { background:@raised; border:1px solid @border; border-radius:7px; padding:7px 14px; }
        QPushButton:hover, QPushButton:focus { border-color:@accent; }
        QPushButton:disabled { color:@faint; }
        QPushButton:default, QPushButton#primary { background:@accent; border-color:@accent; color:white; }
        QPushButton#primary { font-weight:600; }
        QPushButton#primary { padding:10px 14px; text-align:left; }
        QPushButton#primary:hover, QPushButton#primary:focus { border-color:@text; }
        QPushButton#key { min-width:150px; font-weight:600; }
        QPushButton#key:checked { background:@accent; color:white; border-color:@accent; }
        QPushButton#key[empty="true"] { color:@muted; font-weight:400; }
        QListWidget, QListView { background:@window; border:none; outline:none; }
        QListWidget#nav { background:@panel; }
        QListWidget#nav::item { border-radius:7px; padding:8px 10px; margin:1px 0; }
        QListWidget#nav::item:hover { background:@raised; }
        QListWidget#nav::item:selected { background:@accent; color:white; }
        QLineEdit, QSpinBox, QDoubleSpinBox, QComboBox, QPlainTextEdit { background:@window; border:1px solid @border; border-radius:6px; padding:6px 8px; selection-background-color:@accent; }
        QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus, QComboBox:focus, QPlainTextEdit:focus { border-color:@accent; }
        QCheckBox { spacing:9px; }
        QCheckBox::indicator { width:16px; height:16px; border:1px solid @muted; border-radius:4px; background:@window; }
        QCheckBox::indicator:hover, QCheckBox::indicator:focus { border-color:@accent; }
        QCheckBox::indicator:checked { background:@accent; border-color:@accent; image:url(:/check.svg); }
        QCheckBox::indicator:disabled { border-color:@border; }
        QComboBox::drop-down { border:none; width:22px; }
        QComboBox::down-arrow { image:none; width:0; border-left:4px solid @window; border-right:4px solid @window; border-top:5px solid @muted; }
        QComboBox QAbstractItemView { background:@panel; border:1px solid @border; selection-background-color:@accent; }
        QMenu { background:@panel; border:1px solid @border; padding:5px; }
        QMenu::item { padding:7px 24px 7px 10px; border-radius:5px; }
        QMenu::icon { padding-left:8px; }
        QMenu::item:selected { background:@accent; color:white; }
        QMenu::item:disabled { color:@faint; }
        QMenu::separator { height:1px; background:@border; margin:4px 8px; }
        QScrollArea { border:none; background:transparent; }
        QScrollBar:vertical { background:transparent; width:10px; margin:2px; }
        QScrollBar:horizontal { background:transparent; height:10px; margin:2px; }
        QScrollBar::handle { background:@border; border-radius:3px; min-height:30px; min-width:30px; }
        QScrollBar::handle:hover { background:@muted; }
        QScrollBar::add-line, QScrollBar::sub-line { width:0; height:0; }
        QScrollBar::add-page, QScrollBar::sub-page { background:transparent; }
    )";
    const QList<QPair<QString, QColor>> tokens{{"@window", t.window}, {"@panel", t.panel}, {"@raised", t.raised}, {"@border", t.border},
                                               {"@text", t.text}, {"@muted", t.muted}, {"@accent", t.accent}};
    for (const auto &[k, c] : tokens) css.replace(k, c.name());
    css.replace("@faint", QString("rgba(%1,%2,%3,130)").arg(t.muted.red()).arg(t.muted.green()).arg(t.muted.blue()));
    qApp->setStyleSheet(css);
}

bool isWayland() {
    const QString platform = QGuiApplication::platformName();
    return platform.startsWith("wayland") || (platform == "xcb" && qEnvironmentVariableIsSet("WAYLAND_DISPLAY"));
}

bool hasProgram(const QString &name) { return !QStandardPaths::findExecutable(name).isEmpty(); }

// Wayland only lets a focused client set the clipboard. wl-copy also works from the background.
static bool wlCopy(const QString &mime, const QByteArray &data) {
    if (!isWayland() || !hasProgram("wl-copy")) return false;
    QProcess p;
    p.setStandardOutputFile(QProcess::nullDevice());
    p.setStandardErrorFile(QProcess::nullDevice());
    p.start("wl-copy", {"--type", mime});
    if (!p.waitForStarted(1000)) return false;
    p.write(data);
    p.closeWriteChannel();
    return p.waitForFinished(3000) && p.exitCode() == 0;
}

void copyImage(const QImage &image) {
    if (isWayland()) {
        QByteArray png;
        QBuffer buf(&png);
        buf.open(QIODevice::WriteOnly);
        image.save(&buf, "PNG");
        if (wlCopy("image/png", png)) return;
    }
    QGuiApplication::clipboard()->setImage(image);
}

QImage clipboardImage() {
    const auto *m = QGuiApplication::clipboard()->mimeData();
    if (m && m->hasUrls() && !m->urls().isEmpty())
        if (const QImage img(m->urls().first().toLocalFile()); !img.isNull()) return img;
    if (m && m->hasImage()) return qvariant_cast<QImage>(m->imageData());
    return {};
}

void copyFiles(const QStringList &paths) {
    QList<QUrl> urls;
    QByteArray list;
    for (const auto &p : paths) {
        urls << QUrl::fromLocalFile(p);
        list += urls.last().toEncoded() + "\r\n";
    }
    if (wlCopy("text/uri-list", list)) return;
    auto *m = new QMimeData;
    m->setUrls(urls);
    QGuiApplication::clipboard()->setMimeData(m);
}

void copyText(const QString &text) {
    if (!wlCopy("text/plain;charset=utf-8", text.toUtf8())) QGuiApplication::clipboard()->setText(text);
}

bool isVideo(const QString &path) {
    const QString s = QFileInfo(path).suffix().toLower();
    return s == "mp4" || s == "webm" || s == "mkv";
}

#include "util.h"
#include <QApplication>
#include <QBuffer>
#include <QClipboard>
#include <QFileInfo>
#include <QHash>
#include <QLocale>
#include <QPainter>
#include <QPalette>
#include <QProcess>
#include <QStandardPaths>
#include <QSvgRenderer>

QString L(const char *de, const char *en) {
    static const bool german = QLocale::system().language() == QLocale::German;
    return QString::fromUtf8(german ? de : en);
}

static QPixmap renderSvg(const QString &svg, int size) {
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    QSvgRenderer(svg.toUtf8()).render(&p);
    return pm;
}

QIcon icon(const QString &name, const QColor &color) {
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
    };
    const auto make = [&](const QColor &c, int s) {
        return renderSvg(QString("<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24'><path d='%1' "
                                 "fill='none' stroke='%2' stroke-width='1.8' stroke-linecap='round' "
                                 "stroke-linejoin='round'/></svg>").arg(QLatin1String(paths.value(name, "")), c.name()), s);
    };
    QIcon ic;
    for (int s : {24, 48}) {
        ic.addPixmap(make(color, s));
        ic.addPixmap(make(QColor("#5b6472"), s), QIcon::Disabled);
    }
    return ic;
}

QIcon appIcon(bool recording) {
    const QString svg = QString(
        "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 64 64'><rect x='4' y='4' width='56' "
        "height='56' rx='15' fill='%1'/><path d='M17 27V17H27M37 17H47V27M47 37V47H37M27 47H17V37' "
        "fill='none' stroke='#fff' stroke-width='5' stroke-linecap='round' "
        "stroke-linejoin='round'/><circle cx='32' cy='32' r='%2' fill='#fff'/></svg>")
        .arg(QLatin1String(recording ? "#ef4444" : "#14b8a6")).arg(recording ? 9 : 6);
    QIcon ic;
    for (int s : {22, 32, 64, 128}) ic.addPixmap(renderSvg(svg, s));
    return ic;
}

void applyTheme() {
    QApplication::setStyle("Fusion");
    QPalette p;
    p.setColor(QPalette::Window, QColor("#1b1f27"));
    p.setColor(QPalette::Base, QColor("#14171d"));
    p.setColor(QPalette::AlternateBase, QColor("#20252e"));
    p.setColor(QPalette::Button, QColor("#272d38"));
    p.setColor(QPalette::ToolTipBase, QColor("#272d38"));
    for (auto r : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText, QPalette::ToolTipText})
        p.setColor(r, QColor("#e5e9f0"));
    for (auto r : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
        p.setColor(QPalette::Disabled, r, QColor("#5b6472"));
    p.setColor(QPalette::PlaceholderText, QColor("#8b95a5"));
    p.setColor(QPalette::Highlight, QColor("#0f9488"));
    p.setColor(QPalette::HighlightedText, Qt::white);
    p.setColor(QPalette::Link, QColor("#2dd4bf"));
    QApplication::setPalette(p);
    qApp->setStyleSheet(R"(
        * { dialogbuttonbox-buttons-have-icons: 0; }
        QToolBar { background:#20252e; border:none; padding:6px; spacing:4px; }
        QToolButton { border:none; border-radius:8px; padding:7px; }
        QToolButton:hover { background:#323a48; }
        QToolButton:checked { background:#0f766e; }
        QToolButton:pressed { background:#0d5f59; }
        QPushButton { background:#272d38; border:1px solid #38414f; border-radius:7px; padding:6px 14px; }
        QPushButton:hover { background:#323a48; }
        QPushButton:default { background:#0f766e; border-color:#14b8a6; }
        QListWidget { background:#14171d; border:none; outline:none; padding:6px; }
        QListWidget::item { border-radius:10px; padding:6px; }
        QListWidget::item:hover { background:#20252e; }
        QListWidget::item:selected { background:#134e4a; color:white; }
        QLineEdit, QKeySequenceEdit { background:#14171d; border:1px solid #38414f; border-radius:6px; padding:4px 8px; }
        QMenu { background:#20252e; border:1px solid #38414f; padding:5px; }
        QMenu::item { padding:6px 22px; border-radius:5px; }
        QMenu::item:selected { background:#0f766e; }
        QMenu::separator { height:1px; background:#38414f; margin:4px 8px; }
        QStatusBar { background:#20252e; color:#9aa4b2; }
    )");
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

void copyText(const QString &text) {
    if (!wlCopy("text/plain;charset=utf-8", text.toUtf8())) QGuiApplication::clipboard()->setText(text);
}

bool isVideo(const QString &path) {
    const QString s = QFileInfo(path).suffix().toLower();
    return s == "mp4" || s == "webm" || s == "mkv";
}

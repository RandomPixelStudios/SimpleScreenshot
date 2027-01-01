#pragma once
#include <QIcon>
#include <QImage>
#include <QKeySequence>
#include <QString>

inline constexpr auto kAppId = "io.github.randompixelstudios.SimpleScreenshot";

/// Picks the German or English text depending on the system locale.
QString L(const char *de, const char *en);

/// Readable name of a shortcut, e.g. "Strg+Druck".
QString keyText(const QKeySequence &key);

struct Theme {
    QColor window, panel, raised, border, text, muted, accent, canvas;
};
enum class ThemeMode { Dark, Light, System };
const Theme &theme();
/// Can be called again at any time, open windows follow.
void applyTheme(ThemeMode mode);

/// Built-in line icons. Without a colour they follow the theme, even after it changes.
QIcon icon(const QString &name, const QColor &color = {});
QIcon appIcon(bool recording = false);

/// True in a Wayland session, even if Qt itself runs through XWayland.
bool isWayland();
bool hasProgram(const QString &name);

void copyImage(const QImage &image);
/// Image in the clipboard, also if it holds a copied image file. Null without one.
QImage clipboardImage();
void copyFiles(const QStringList &paths);
void copyText(const QString &text);
bool isVideo(const QString &path);

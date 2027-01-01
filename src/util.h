#pragma once
#include <QIcon>
#include <QImage>
#include <QString>

inline constexpr auto kAppId = "io.github.randompixelstudios.SimpleScreenshot";

/// Picks the German or English text depending on the system locale.
QString L(const char *de, const char *en);

/// Built-in line icons, rendered from vector paths in the given colour.
QIcon icon(const QString &name, const QColor &color = QColor("#e5e9f0"));
QIcon appIcon(bool recording = false);
void applyTheme();

/// True in a Wayland session, even if Qt itself runs through XWayland.
bool isWayland();
bool hasProgram(const QString &name);

void copyImage(const QImage &image);
void copyText(const QString &text);
bool isVideo(const QString &path);

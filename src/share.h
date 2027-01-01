#pragma once
#include <QImage>
#include <QStringList>

class QWidget;

/// Floating copy of an image that stays above other windows.
void pinImage(const QImage &image);
/// Opens the mail program with the files attached.
void mailFiles(const QStringList &paths, QWidget *parent);
void printImage(const QImage &image, QWidget *parent);

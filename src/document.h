#pragma once
#include "annotation.h"

/// Screenshot plus annotations. Copies are cheap (implicit sharing), which makes undo trivial.
struct Document {
    QImage base;
    QList<Annotation> items;
    bool frame = false;

    void paint(QPainter &p) const;
    /// Flattened result, including the optional decorative frame.
    QImage render() const;
    void crop(const QRect &r);
    void resize(int width);
    int nextNumber() const;

    /// Writes the flattened image. Annotations stay editable through a private side file.
    bool save(const QString &path, int quality) const;
    static Document open(const QString &path);
    static void forget(const QString &path);
    static void renamed(const QString &from, const QString &to);
};

/// Writes PNG, JPEG, WebP or PDF depending on the suffix.
bool exportImage(const QImage &img, const QString &path, int quality);

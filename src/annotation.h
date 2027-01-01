#pragma once
#include <QColor>
#include <QFont>
#include <QImage>
#include <QJsonObject>
#include <QPointF>
#include <QPolygonF>
#include <QRectF>
#include <QTransform>

class QPainter;

enum class Kind { Arrow, Line, Rect, Ellipse, Pen, Highlight, Text, Step, Blur, Pixelate, Spotlight, Bubble, Magnifier, Image };

/// One editable object on top of the screenshot. Plain value type, in image coordinates.
struct Annotation {
    Kind kind = Kind::Arrow;
    QPointF a, b;      // end points or opposite corners; text and steps only use a
    QPolygonF points;  // freehand only
    QPointF tail;      // tip of a speech bubble, or the spot a magnifier looks at
    QImage image;      // inserted pictures only
    QString text;
    int number = 1;
    QColor color = QColor("#ef4444");
    double width = 4;
    bool filled = false;

    QRectF rect() const { return QRectF(a, b).normalized(); }
    QRectF bounds() const;
    bool hit(const QPointF &p, double tolerance) const;
    void move(const QPointF &d);
    /// Move by the user: a magnifier keeps looking at the same spot.
    void drag(const QPointF &d);
    /// Rotation in 90 degree steps or mirroring of the whole picture.
    void transform(const QTransform &t);
    bool hasText() const { return kind == Kind::Text || kind == Kind::Bubble; }
    double magnification() const { return 1.25 + width * 0.1875; }
    void scale(double f);
    QList<QPointF> handles() const;
    void moveHandle(int index, const QPointF &p);
    bool tooSmall() const;
    /// `base` is the picture below, with blurred areas already applied for magnifiers.
    /// Spotlights are drawn together by the document, not here.
    void paint(QPainter &p, const QImage &base) const;
    QFont font() const;

    QJsonObject toJson() const;
    static Annotation fromJson(const QJsonObject &o);
};

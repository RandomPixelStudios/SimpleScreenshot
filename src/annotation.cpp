#include "annotation.h"
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QJsonArray>
#include <QLineF>
#include <QPainter>
#include <QPainterPath>
#include <QPainterPathStroker>

static QColor contrast(const QColor &c) { return qGray(c.rgb()) > 160 ? QColor("#14171d") : QColor(Qt::white); }

QFont Annotation::font() const {
    QFont f = QGuiApplication::font();
    f.setPixelSize(qMax(6, qRound(12 + width * 3)));
    f.setWeight(QFont::DemiBold);
    return f;
}

QRectF Annotation::bounds() const {
    const double m = width / 2 + 1;
    switch (kind) {
    case Kind::Text: {
        const QRectF r = QFontMetricsF(font()).boundingRect(QRectF(0, 0, 1e5, 1e5), Qt::AlignLeft | Qt::AlignTop,
                                                            text.isEmpty() ? QString(" ") : text);
        return QRectF(a, r.size()).adjusted(-8, -5, 8, 5);
    }
    case Kind::Step: {
        const double r = 12 + width * 2;
        return QRectF(a.x() - r, a.y() - r, 2 * r, 2 * r);
    }
    case Kind::Pen: return points.boundingRect().adjusted(-m, -m, m, m);
    case Kind::Arrow: return rect().adjusted(-3 * m - 6, -3 * m - 6, 3 * m + 6, 3 * m + 6);
    case Kind::Line: case Kind::Rect: case Kind::Ellipse: return rect().adjusted(-m, -m, m, m);
    default: return rect();
    }
}

bool Annotation::hit(const QPointF &p, double tol) const {
    if (!bounds().adjusted(-tol, -tol, tol, tol).contains(p)) return false;
    QPainterPath path;
    switch (kind) {
    case Kind::Arrow: case Kind::Line: path.moveTo(a); path.lineTo(b); break;
    case Kind::Pen: path.addPolygon(points); break;
    case Kind::Rect:
        if (filled) return true;
        path.addRect(rect());
        break;
    case Kind::Ellipse:
        path.addEllipse(rect());
        if (filled && path.contains(p)) return true;
        break;
    default: return true;
    }
    QPainterPathStroker s;
    s.setWidth(width + 2 * tol);
    return s.createStroke(path).contains(p);
}

void Annotation::move(const QPointF &d) {
    a += d;
    b += d;
    points.translate(d);
}

void Annotation::scale(double f) {
    a *= f;
    b *= f;
    for (auto &p : points) p *= f;
    width *= f;
}

QList<QPointF> Annotation::handles() const {
    switch (kind) {
    case Kind::Arrow: case Kind::Line: return {a, b};
    case Kind::Text: case Kind::Step: case Kind::Pen: return {};
    default: return {a, b, {a.x(), b.y()}, {b.x(), a.y()}};
    }
}

void Annotation::moveHandle(int i, const QPointF &p) {
    switch (i) {
    case 0: a = p; break;
    case 1: b = p; break;
    case 2: a.setX(p.x()); b.setY(p.y()); break;
    case 3: b.setX(p.x()); a.setY(p.y()); break;
    }
}

bool Annotation::tooSmall() const {
    switch (kind) {
    case Kind::Step: return false;
    case Kind::Text: return text.trimmed().isEmpty();
    case Kind::Pen: return points.size() < 2;
    case Kind::Arrow: case Kind::Line: return QLineF(a, b).length() < 4;
    default: return rect().width() < 3 || rect().height() < 3;
    }
}

static void paintArrow(QPainter &p, const Annotation &an) {
    const double len = QLineF(an.a, an.b).length();
    if (len < 1) return;
    const double head = qMin(len * 0.6, 10 + an.width * 3), half = head * 0.55;
    const QPointF u((an.b - an.a) / len), n(-u.y(), u.x()), neck = an.b - u * head, barb = neck - u * head * 0.12;
    // One outline with a shaft that widens towards the head.
    const QPolygonF poly{an.a + n * an.width * 0.25, neck + n * an.width * 0.6, barb + n * half, an.b,
                         barb - n * half, neck - n * an.width * 0.6, an.a - n * an.width * 0.25};
    p.setPen(QPen(an.color, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(an.color);
    p.drawPolygon(poly);
}

// Averages to a few cells first, so the detail is really gone and not just smeared.
static void paintObscured(QPainter &p, const Annotation &an, const QImage &base) {
    const QRect r = an.rect().toAlignedRect() & base.rect();
    if (r.isEmpty()) return;
    const int cell = qMax(8, qRound(an.width * 3));
    const QImage tiny = base.copy(r).scaled(qMax(1, r.width() / cell), qMax(1, r.height() / cell),
                                            Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    const bool blur = an.kind == Kind::Blur;
    p.setRenderHint(QPainter::SmoothPixmapTransform, blur);
    p.drawImage(r, tiny.scaled(r.size(), Qt::IgnoreAspectRatio, blur ? Qt::SmoothTransformation : Qt::FastTransformation));
}

void Annotation::paint(QPainter &p, const QImage &base) const {
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(color, width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(filled ? QBrush(color) : QBrush(Qt::NoBrush));
    switch (kind) {
    case Kind::Arrow: paintArrow(p, *this); break;
    case Kind::Line: p.drawLine(a, b); break;
    case Kind::Rect: p.drawRoundedRect(rect(), 3, 3); break;
    case Kind::Ellipse: p.drawEllipse(rect()); break;
    case Kind::Pen: p.drawPolyline(points); break;
    case Kind::Highlight:
        p.setCompositionMode(QPainter::CompositionMode_Multiply);
        p.fillRect(rect(), color.lighter(130));
        break;
    case Kind::Text: {
        const QRectF r = bounds();
        if (filled) {
            p.setPen(Qt::NoPen);
            p.drawRoundedRect(r, 6, 6);
        }
        p.setFont(font());
        p.setPen(filled ? contrast(color) : color);
        p.drawText(QRectF(a, r.size()), Qt::AlignLeft | Qt::AlignTop, text);
        break;
    }
    case Kind::Step: {
        const QRectF r = bounds();
        p.setBrush(color);
        p.setPen(QPen(contrast(color), qMax(1.5, r.width() / 16)));
        p.drawEllipse(r.adjusted(1, 1, -1, -1));
        QFont f = font();
        f.setPixelSize(qMax(6, qRound(r.height() * (number > 99 ? 0.38 : 0.52))));
        p.setFont(f);
        p.drawText(r, Qt::AlignCenter, QString::number(number));
        break;
    }
    case Kind::Blur: case Kind::Pixelate: paintObscured(p, *this, base); break;
    case Kind::Spotlight: break;
    }
    p.restore();
}

QJsonObject Annotation::toJson() const {
    QJsonArray pts;
    for (const auto &q : points) pts << q.x() << q.y();
    return {{"kind", int(kind)}, {"ax", a.x()}, {"ay", a.y()}, {"bx", b.x()}, {"by", b.y()}, {"points", pts},
            {"text", text}, {"number", number}, {"color", color.name(QColor::HexArgb)}, {"width", width}, {"filled", filled}};
}

Annotation Annotation::fromJson(const QJsonObject &o) {
    Annotation n;
    n.kind = Kind(qBound(0, o["kind"].toInt(), int(Kind::Spotlight)));
    n.a = {o["ax"].toDouble(), o["ay"].toDouble()};
    n.b = {o["bx"].toDouble(), o["by"].toDouble()};
    const auto pts = o["points"].toArray();
    for (int i = 0; i + 1 < pts.size(); i += 2) n.points << QPointF(pts[i].toDouble(), pts[i + 1].toDouble());
    n.text = o["text"].toString();
    n.number = o["number"].toInt(1);
    n.color = QColor(o["color"].toString());
    n.width = qBound(0.5, o["width"].toDouble(4), 200.0);
    n.filled = o["filled"].toBool();
    return n;
}

#include "document.h"
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPageSize>
#include <QPainter>
#include <QPainterPath>
#include <QPdfWriter>
#include <QSaveFile>
#include <QStandardPaths>
#include <algorithm>

void Document::paint(QPainter &p) const {
    // Inserted pictures belong to the background, so that blur covers them as well.
    QImage below = base;
    const auto any = [this](Kind k) { return std::any_of(items.begin(), items.end(), [k](const Annotation &i) { return i.kind == k; }); };
    if (any(Kind::Image)) {
        QPainter q(&below);
        for (const auto &i : items)
            if (i.kind == Kind::Image) i.paint(q, base);
    }
    QPainterPath lit;
    lit.setFillRule(Qt::WindingFill);
    QImage hidden = below;
    {
        QPainter q;
        for (const auto &i : items) {
            if (i.kind == Kind::Spotlight) lit.addRect(i.rect());
            if (i.kind != Kind::Blur && i.kind != Kind::Pixelate) continue;
            if (!q.isActive()) q.begin(&hidden);
            i.paint(q, below);
        }
    }
    p.drawImage(0, 0, hidden);
    if (!lit.isEmpty()) {
        QPainterPath dark;
        dark.addRect(base.rect());
        p.fillPath(dark.subtracted(lit), QColor(0, 0, 0, 150));
    }
    for (const auto &i : items) // magnifiers must never reveal what was blurred, hence `hidden`
        if (i.kind != Kind::Blur && i.kind != Kind::Pixelate && i.kind != Kind::Image) i.paint(p, hidden);
    if (!watermark.isEmpty()) {
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        QFont f = QGuiApplication::font();
        f.setPixelSize(qBound(11, base.width() / 45, 60));
        f.setWeight(QFont::DemiBold);
        const double m = f.pixelSize() * 0.7;
        const QRectF r = QRectF(base.rect()).adjusted(m, m, -m, -m);
        p.setFont(f);
        p.setPen(QColor(0, 0, 0, 130));
        p.drawText(r.translated(1, 1), Qt::AlignRight | Qt::AlignBottom, watermark);
        p.setPen(QColor(255, 255, 255, 200));
        p.drawText(r, Qt::AlignRight | Qt::AlignBottom, watermark);
        p.restore();
    }
}

/// Outline with a ragged right and bottom edge, like paper torn off.
static QPainterPath tornPath(const QRectF &r) {
    const double step = qBound(6.0, qMin(r.width(), r.height()) / 40, 18.0);
    const auto depth = [step](int i) { return step * (0.25 + 0.75 * ((i * 7919) % 101) / 100.0); }; // same result every time
    QPainterPath path(r.topLeft());
    path.lineTo(r.topRight());
    int i = 0;
    for (double y = r.top() + step; y < r.bottom() - step; y += step) path.lineTo(r.right() - depth(++i), y);
    for (double x = r.right() - step; x > r.left(); x -= step) path.lineTo(x, r.bottom() - depth(++i));
    path.lineTo(r.left(), r.bottom() - depth(++i));
    path.closeSubpath();
    return path;
}

QImage Document::render() const {
    QImage out = base.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    {
        QPainter p(&out);
        p.setCompositionMode(QPainter::CompositionMode_Source);
        p.fillRect(out.rect(), Qt::transparent);
        p.setCompositionMode(QPainter::CompositionMode_SourceOver);
        paint(p);
    }
    if (frame == Frame::None) return out;

    const int longest = qMax(out.width(), out.height());
    const int margin = frame == Frame::Border ? qBound(2, longest / 300, 8) : frame == Frame::Gradient ? qBound(24, longest / 16, 120) : qBound(14, longest / 40, 48);
    QImage big(out.size() + QSize(2 * margin, 2 * margin), QImage::Format_ARGB32_Premultiplied);
    big.fill(frame == Frame::Border ? QColor("#5d6770") : QColor(Qt::transparent));
    QPainter p(&big);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r(margin, margin, out.width(), out.height());
    if (frame == Frame::Gradient) {
        QLinearGradient g(0, 0, big.width(), big.height());
        g.setColorAt(0, QColor("#0f766e"));
        g.setColorAt(1, QColor("#1e3a5f"));
        p.fillRect(big.rect(), g);
    }
    QPainterPath clip;
    const double radius = frame == Frame::Gradient ? qBound(6.0, margin / 5.0, 16.0) : frame == Frame::Shadow ? 6 : 0;
    if (frame == Frame::Torn) clip = tornPath(r);
    else clip.addRoundedRect(r, radius, radius);
    if (frame != Frame::Border) {
        const int soft = margin * 2 / 3;
        p.setBrush(Qt::NoBrush);
        for (int i = soft; i > 0; i -= 2) { // wide strokes around the outline add up to a soft shadow
            p.setPen(QPen(QColor(0, 0, 0, 12), 2 * i, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawPath(clip.translated(0, margin / 10.0));
        }
    }
    QBrush tex(out);
    tex.setTransform(QTransform::fromTranslate(margin, margin));
    if (frame != Frame::Border) { // no shadow shining through transparent parts
        p.setCompositionMode(frame == Frame::Gradient ? QPainter::CompositionMode_SourceOver : QPainter::CompositionMode_Source);
    }
    p.fillPath(clip, tex);
    p.end();
    return big;
}

void Document::transform(const QTransform &t) {
    const QTransform real = QImage::trueMatrix(t, base.width(), base.height());
    // trueMatrix works on pixel centres, annotations use continuous coordinates.
    const QRectF area = t.mapRect(QRectF(base.rect()));
    const QTransform map = t * QTransform::fromTranslate(-area.x(), -area.y());
    base = base.transformed(real);
    for (auto &i : items) i.transform(map);
}

void Document::crop(const QRect &rect) {
    const QRect r = rect.normalized() & base.rect();
    if (r.isEmpty()) return;
    base = base.copy(r);
    for (auto &i : items) i.move(-QPointF(r.topLeft()));
}

void Document::resize(int width) {
    if (width < 1 || width == base.width()) return;
    const double f = double(width) / base.width();
    base = base.scaled(width, qMax(1, qRound(base.height() * f)), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    for (auto &i : items) i.scale(f);
}

int Document::nextNumber() const {
    int n = 0;
    for (const auto &i : items)
        if (i.kind == Kind::Step) n = qMax(n, i.number);
    return n + 1;
}

// Side files live in the private data directory, not next to the (possibly synced) pictures:
// they contain the original without blurring.
static QString sideFile(const QString &path) {
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/edits";
    if (QDir().mkpath(dir))
        QFile::setPermissions(dir, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    const auto hash = QCryptographicHash::hash(QFileInfo(path).absoluteFilePath().toUtf8(), QCryptographicHash::Sha1);
    return dir + '/' + QString::fromLatin1(hash.toHex());
}

static QString stamp(const QString &path) {
    const QFileInfo fi(path);
    return QString("%1-%2").arg(fi.size()).arg(fi.lastModified().toMSecsSinceEpoch());
}

bool exportImage(const QImage &img, const QString &path, int quality) {
    const QString suffix = QFileInfo(path).suffix().toLower();
    if (suffix == "pdf") {
        QPdfWriter w(path);
        w.setResolution(96);
        w.setPageSize(QPageSize(QSizeF(img.size()) * 72.0 / 96.0, QPageSize::Point, {}, QPageSize::ExactMatch));
        w.setPageMargins({});
        QPainter p;
        if (!p.begin(&w)) return false;
        p.drawImage(QRect(0, 0, w.width(), w.height()), img);
        return p.end();
    }
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return false;
    const bool jpg = suffix == "jpg" || suffix == "jpeg", webp = suffix == "webp";
    QImage out = img;
    if (jpg) { // no alpha channel
        out = QImage(img.size(), QImage::Format_RGB32);
        out.fill(Qt::white);
        QPainter(&out).drawImage(0, 0, img);
    }
    if (!out.save(&f, jpg ? "JPG" : webp ? "WEBP" : "PNG", jpg || webp ? quality : -1)) return false;
    return f.commit();
}

bool Document::save(const QString &path, int quality) const {
    if (!exportImage(render(), path, quality)) return false;
    forget(path);
    if (items.isEmpty() && frame == Frame::None && watermark.isEmpty()) return true;
    QJsonArray arr;
    for (const auto &i : items) arr << i.toJson();
    const QString side = sideFile(path);
    QSaveFile f(side + ".json");
    if (base.save(side + ".png", "PNG") && f.open(QIODevice::WriteOnly)) {
        f.write(QJsonDocument(QJsonObject{{"stamp", stamp(path)}, {"frame", int(frame)}, {"watermark", watermark}, {"items", arr}}).toJson());
        f.commit();
    }
    return true; // the picture is saved even if it cannot be re-edited
}

Document Document::open(const QString &path) {
    Document d;
    const QString side = sideFile(path);
    QFile f(side + ".json");
    if (f.open(QIODevice::ReadOnly)) {
        const auto o = QJsonDocument::fromJson(f.readAll()).object();
        const QImage orig(side + ".png");
        if (!orig.isNull() && o["stamp"].toString() == stamp(path)) { // not changed by other programs
            d.base = orig;
            d.frame = Frame(qBound(0, o["frame"].toInt(o["frame"].toBool()), int(Frame::Torn))); // 1.0 stored a bool
            d.watermark = o["watermark"].toString();
            for (const auto &v : o["items"].toArray()) d.items << Annotation::fromJson(v.toObject());
        }
    }
    if (d.base.isNull()) d.base = QImage(path);
    d.base = d.base.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    d.base.setDevicePixelRatio(1);
    return d;
}

void Document::forget(const QString &path) {
    for (auto s : {".json", ".png"}) QFile::remove(sideFile(path) + s);
}

void Document::renamed(const QString &from, const QString &to) {
    forget(to);
    for (auto s : {".json", ".png"}) QFile::rename(sideFile(from) + s, sideFile(to) + s);
}

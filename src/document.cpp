#include "document.h"
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPageSize>
#include <QPainter>
#include <QPainterPath>
#include <QPdfWriter>
#include <QSaveFile>
#include <QStandardPaths>

void Document::paint(QPainter &p) const {
    p.drawImage(0, 0, base);
    QPainterPath lit;
    lit.setFillRule(Qt::WindingFill);
    // Obscured areas come first so that arrows and labels always stay readable on top.
    for (const auto &i : items) {
        if (i.kind == Kind::Spotlight) lit.addRect(i.rect());
        if (i.kind == Kind::Blur || i.kind == Kind::Pixelate) i.paint(p, base);
    }
    if (!lit.isEmpty()) {
        QPainterPath dark;
        dark.addRect(base.rect());
        p.fillPath(dark.subtracted(lit), QColor(0, 0, 0, 150));
    }
    for (const auto &i : items)
        if (i.kind != Kind::Blur && i.kind != Kind::Pixelate) i.paint(p, base);
}

QImage Document::render() const {
    QImage out = base.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    {
        QPainter p(&out);
        paint(p);
    }
    if (!frame) return out;

    const int margin = qBound(24, qMax(out.width(), out.height()) / 16, 120);
    const double radius = qBound(6.0, margin / 5.0, 16.0);
    QImage big(out.size() + QSize(2 * margin, 2 * margin), QImage::Format_ARGB32_Premultiplied);
    QPainter p(&big);
    p.setRenderHint(QPainter::Antialiasing);
    QLinearGradient g(0, 0, big.width(), big.height());
    g.setColorAt(0, QColor("#0f766e"));
    g.setColorAt(1, QColor("#1e3a5f"));
    p.fillRect(big.rect(), g);
    const QRectF r(margin, margin, out.width(), out.height());
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0, 0, 0, 9));
    for (int i = margin / 3; i > 0; --i)
        p.drawRoundedRect(r.adjusted(-i, -i + margin / 10, i, i + margin / 10), radius + i, radius + i);
    QPainterPath clip;
    clip.addRoundedRect(r, radius, radius);
    QBrush tex(out);
    tex.setTransform(QTransform::fromTranslate(margin, margin));
    p.fillPath(clip, tex);
    p.end();
    return big;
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
    if (items.isEmpty() && !frame) return true;
    QJsonArray arr;
    for (const auto &i : items) arr << i.toJson();
    const QString side = sideFile(path);
    QSaveFile f(side + ".json");
    if (base.save(side + ".png", "PNG") && f.open(QIODevice::WriteOnly)) {
        f.write(QJsonDocument(QJsonObject{{"stamp", stamp(path)}, {"frame", frame}, {"items", arr}}).toJson());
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
            d.frame = o["frame"].toBool();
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

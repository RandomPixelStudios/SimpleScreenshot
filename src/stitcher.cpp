#include "stitcher.h"
#include <QPainter>
#include <cstdlib>
#include <limits>

/// Mean grey difference between two rows. The right edge (scroll bar) is ignored.
static double rowDiff(const QImage &a, int ya, const QImage &b, int yb) {
    const uchar *pa = a.constScanLine(ya), *pb = b.constScanLine(yb);
    const int w = a.width() > 120 ? a.width() - 24 : a.width();
    int sum = 0, n = 0;
    for (int x = 0; x < w; x += 3, ++n) sum += std::abs(pa[x] - pb[x]);
    return double(sum) / n;
}

Stitcher::Result Stitcher::add(const QImage &input) {
    constexpr double tolerance = 2.5;
    const QImage frame = input.convertToFormat(QImage::Format_RGB32);
    const QImage grey = frame.convertToFormat(QImage::Format_Grayscale8);
    if (canvas_.isNull()) {
        canvas_ = frame;
        last_ = grey;
        return Result::First;
    }
    if (grey.size() != last_.size()) return Result::NoMatch;

    // Fixed headers and footers do not scroll and must not take part in matching.
    const int h = grey.height();
    int top = 0, bottom = h;
    while (top < h && rowDiff(last_, top, grey, top) < 0.1) ++top;
    if (top == h) return Result::Same;
    while (bottom > top && rowDiff(last_, bottom - 1, grey, bottom - 1) < 0.1) --bottom;

    const int span = bottom - top, minOverlap = qMax(12, span / 10);
    double best = std::numeric_limits<double>::max();
    int shift = 0;
    for (int d = 1; d <= span - minOverlap; ++d) {
        const int rows = span - d;
        const double limit = qMin(best, tolerance) * rows;
        double sum = 0;
        int y = 0;
        for (; y < rows && sum < limit; ++y) sum += rowDiff(last_, top + y + d, grey, top + y);
        if (y == rows && sum < limit) {
            best = sum / rows;
            shift = d;
            if (best == 0) break;
        }
    }
    if (!shift) return Result::NoMatch;

    // The canvas always ends with the complete previous frame: replace its footer, add the new rows.
    const int footer = h - bottom, keep = canvas_.height() - footer, fresh = shift + footer;
    QImage next(canvas_.width(), keep + fresh, QImage::Format_RGB32);
    QPainter p(&next);
    p.drawImage(0, 0, canvas_, 0, 0, -1, keep);
    p.drawImage(0, keep, frame, 0, h - fresh, -1, fresh);
    p.end();
    canvas_ = next;
    last_ = grey;
    return Result::Appended;
}

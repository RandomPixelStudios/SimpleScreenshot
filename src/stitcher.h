#pragma once
#include <QImage>

/// Joins successive frames of a vertically scrolled area into one long image.
class Stitcher {
public:
    enum class Result { First, Same, Appended, NoMatch };
    Result add(const QImage &frame);
    QImage image() const { return canvas_; }
private:
    QImage canvas_, last_;
};

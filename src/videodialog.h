#pragma once
#include <QDialog>

struct VideoEdit {
    double start = 0, end = 0; // seconds in the source
    double speed = 1;
    bool mute = false, hasAudio = false, gif = false;
};

QStringList videoEditArguments(const QString &in, const QString &out, const VideoEdit &edit);

/// Trim, mute, change speed or convert to GIF. Always writes a new file.
class VideoDialog : public QDialog {
    Q_OBJECT
public:
    explicit VideoDialog(const QString &path, QWidget *parent = nullptr);
Q_SIGNALS:
    void written(const QString &path);
private:
    void preview(double second);
    void run(const VideoEdit &edit);
    QString path_;
    double wanted_ = -1;
    bool loading_ = false;
    class QLabel *picture_, *status_;
    class QPushButton *go_;
};

#pragma once
#include "canvas.h"
#include "settings.h"
#include <QMainWindow>

class QAction;
class QLabel;
class QSlider;
class QToolButton;

class Editor : public QMainWindow {
    Q_OBJECT
public:
    Editor(const QString &path, const Settings &settings, QWidget *parent = nullptr);
    QString path() const { return path_; }
    Canvas *canvas() const { return canvas_; }
    bool save();
Q_SIGNALS:
    void saved(const QString &path);
    void ocrRequested(const QImage &image);
protected:
    void closeEvent(QCloseEvent *) override;
private:
    void buildActions();
    void buildTools();
    void exportAs();
    void askResize();
    void refresh();
    void showColor(const QColor &c);

    QString path_;
    Settings settings_;
    Canvas *canvas_;
    QAction *undo_, *redo_, *frame_;
    QList<QAction *> tools_;
    QToolButton *color_, *fill_;
    QSlider *width_;
    QLabel *info_;
};

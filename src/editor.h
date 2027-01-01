#pragma once
#include "canvas.h"
#include "settings.h"
#include <QMainWindow>
#include <QMap>

class QAction;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSlider;
class QToolButton;

class Editor : public QMainWindow {
    Q_OBJECT
public:
    Editor(const QString &path, const Settings &settings, QWidget *parent = nullptr);
    QString path() const { return path_; }
    Canvas *canvas() const { return canvas_; }
    bool save();
    /// Takes over changed options and shortcuts.
    void setSettings(const Settings &settings);
Q_SIGNALS:
    void saved(const QString &path);
    void ocrRequested(const QImage &image);
protected:
    void closeEvent(QCloseEvent *) override;
    void resizeEvent(QResizeEvent *) override;
private:
    void buildActions();
    QWidget *topBar();
    QWidget *toolPanel();
    QWidget *propertyPanel();
    QWidget *bottomBar();
    void applyShortcuts();
    void exportAs();
    void insertFile();
    void paste();
    void askResize();
    void refresh();
    void describe();
    void showColor(const QColor &c);
    QToolButton *button(const QString &id);

    QString path_;
    Settings settings_;
    Canvas *canvas_;
    QMap<QString, QAction *> actions_; // by shortcut id
    QMap<Tool, QAction *> tools_;
    QColor color_{"#ef4444"};
    QList<QToolButton *> swatches_;
    QCheckBox *fill_;
    QSlider *width_;
    QLabel *info_, *tip_, *widthName_, *widthValue_, *object_;
    QComboBox *frame_;
    QLineEdit *watermark_;
    QToolButton *zoom_;
    QPushButton *copyButton_, *saveButton_;
    QWidget *properties_;
    Kind kind_ = Kind::Arrow; // what the property panel describes
    bool hasSelection_ = false;
};

#pragma once
#include "document.h"
#include <QElapsedTimer>
#include <QWidget>

class QTextEdit;

/// After Select the order matches enum Kind.
enum class Tool { Select, Arrow, Line, Rect, Ellipse, Pen, Highlight, Text, Step, Blur, Pixelate, Spotlight, Bubble, Magnifier, Crop };

/// Zoomable drawing surface with undo history.
class Canvas : public QWidget {
    Q_OBJECT
public:
    explicit Canvas(Document doc, QWidget *parent = nullptr);

    const Document &document() const { return doc_; }
    bool modified() const { return modified_; }
    void setSaved();
    bool canUndo() const { return !undo_.isEmpty(); }
    bool canRedo() const { return !redo_.isEmpty(); }
    double zoom() const { return zoom_; }
    Tool tool() const { return tool_; }

    void setTool(Tool t);
    void setColor(const QColor &c);
    void setStroke(double w);
    void setFilled(bool on);
    void setFrame(Frame frame);
    void setWatermark(const QString &text);
    void transformImage(const QTransform &t);
    void insertImage(const QImage &image);
    void duplicateSelected();
    void restack(bool front);
    void resizeImage(int width);
    void undo();
    void redo();
    void removeSelected();
    void finishText();
    void fit();
    void zoomBy(double factor) { setZoom(zoom_ * factor, rect().center()); }
    void setZoom(double z, QPointF anchor);

    QPointF toImage(const QPointF &p) const { return (p - offset_) / zoom_; }
    QPointF toView(const QPointF &p) const { return p * zoom_ + offset_; }
Q_SIGNALS:
    void changed();
    void toolChanged(Tool t);
    void selectionChanged(const Annotation *a);
protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void mouseDoubleClickEvent(QMouseEvent *) override;
    void wheelEvent(QWheelEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    bool eventFilter(QObject *, QEvent *) override;
private:
    enum class Drag { None, Create, Move, Handle, Pan, Crop };
    void checkpoint(const Document &previous);
    /// Like checkpoint, but a quick series of the same change becomes one undo step.
    void checkpointSeries(const QString &what);
    void restore(QList<Document> &from, QList<Document> &to);
    void select(int index);
    void editText(int index);
    void clampOffset();
    void toolCursor();
    int handleAt(const QPointF &view) const;
    template <class F> void change(const QString &what, F f);

    QString series_;
    QElapsedTimer seriesTime_;
    Document doc_, before_;
    QList<Document> undo_, redo_;
    Tool tool_ = Tool::Arrow;
    QColor color_{"#ef4444"};
    double stroke_ = 4;
    bool filled_ = false, modified_ = false, autoFit_ = true, moved_ = false;
    double zoom_ = 1;
    QPointF offset_, press_, last_;
    Drag drag_ = Drag::None;
    int selected_ = -1, handle_ = -1;
    QRectF crop_;
    QTextEdit *textEdit_ = nullptr;
    int textIndex_ = -1;
};

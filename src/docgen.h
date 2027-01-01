#pragma once
#include <QDialog>
#include <QStringList>

struct DocumentStep { QString image, caption; };

/// Writes a step-by-step guide. The suffix decides: pdf, html (one self-contained file) or odt (LibreOffice, Word).
bool writeGuide(const QString &path, const QString &title, const QList<DocumentStep> &steps);

/// Lets the user order and describe the images before writing.
class GuideDialog : public QDialog {
    Q_OBJECT
public:
    explicit GuideDialog(const QStringList &images, QWidget *parent = nullptr);
    QString result() const { return result_; }
private:
    QString result_;
};

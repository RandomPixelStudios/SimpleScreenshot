#include "docgen.h"
#include "util.h"
#include <QBuffer>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPageSize>
#include <QPdfWriter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSaveFile>
#include <QAbstractTextDocumentLayout>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextDocumentWriter>
#include <QVBoxLayout>

static QString paragraphs(const QString &text) { return text.toHtmlEscaped().replace('\n', "<br>"); }

static bool writeHtml(const QString &path, const QString &title, const QList<DocumentStep> &steps) {
    QString out = QString("<!DOCTYPE html>\n<html><head><meta charset=\"utf-8\"><meta name=\"viewport\" content=\"width=device-width\">"
                          "<title>%1</title><style>body{font:16px/1.5 system-ui,sans-serif;max-width:900px;margin:40px auto;padding:0 16px;color:#1a2024}"
                          "img{max-width:100%;border:1px solid #d3d9dd;border-radius:6px}section{margin:0 0 40px}</style></head><body>\n<h1>%1</h1>\n")
                      .arg(title.toHtmlEscaped());
    int n = 0;
    for (const auto &s : steps) {
        const QImage img(s.image);
        if (img.isNull()) return false;
        QByteArray png;
        QBuffer buf(&png);
        buf.open(QIODevice::WriteOnly);
        img.save(&buf, "PNG");
        out += QString("<section><p><b>%1.</b> ").arg(++n) + paragraphs(s.caption) + "</p><img alt=\"\" src=\"data:image/png;base64,"
            + QString::fromLatin1(png.toBase64()) + "\"></section>\n";
    }
    out += "</body></html>\n";
    QSaveFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(out.toUtf8()) > 0 && f.commit();
}

bool writeGuide(const QString &path, const QString &title, const QList<DocumentStep> &steps) {
    const QString suffix = QFileInfo(path).suffix().toLower();
    if (suffix == "html") return writeHtml(path, title, steps);

    QPdfWriter pdf(path);
    const bool isPdf = suffix == "pdf";
    pdf.setPageSize(QPageSize(QPageSize::A4));
    pdf.setPageMargins(QMarginsF(18, 18, 18, 18), QPageLayout::Millimeter);
    pdf.setResolution(96);
    pdf.setTitle(title);
    QTextDocument doc;
    doc.setDefaultFont(QFont("sans-serif", 11));
    doc.setDocumentMargin(0);
    // Without this the document lays itself out for the screen instead of the page.
    doc.documentLayout()->setPaintDevice(&pdf);
    const QSizeF page(pdf.width(), pdf.height());
    doc.setPageSize(page);
    QTextCursor c(&doc);
    QTextCharFormat big, normal, bold;
    big.setFontPointSize(20);
    big.setFontWeight(QFont::Bold);
    bold.setFontWeight(QFont::Bold);
    QTextBlockFormat space;
    space.setBottomMargin(10);
    c.setBlockFormat(space);
    c.insertText(title, big);
    int n = 0;
    for (const auto &s : steps) {
        const QImage img(s.image);
        if (img.isNull()) return false;
        QTextBlockFormat head;
        head.setTopMargin(14);
        head.setBottomMargin(6);
        head.setPageBreakPolicy(QTextFormat::PageBreak_Auto);
        c.insertBlock(head, normal);
        c.insertText(QString("%1. ").arg(++n), bold);
        c.insertText(QString(s.caption).replace('\n', QChar::LineSeparator), normal);
        c.insertBlock(QTextBlockFormat(), normal);
        QSizeF size = img.size();
        const QSizeF room(page.width() - 2, page.height() * 0.8); // leaves space for the text above
        if (size.width() > room.width() || size.height() > room.height()) size.scale(room, Qt::KeepAspectRatio);
        const QUrl name(QString("step%1.png").arg(n));
        doc.addResource(QTextDocument::ImageResource, name, img);
        QTextImageFormat f;
        f.setName(name.toString());
        f.setWidth(size.width());
        f.setHeight(size.height());
        c.insertImage(f);
    }
    if (isPdf) {
        // Keep a description on the same page as its picture.
        for (QTextBlock b = doc.begin().next(); b.isValid(); b = b.next().next()) {
            const QTextBlock picture = b.next();
            if (!picture.isValid()) break;
            const auto *lay = doc.documentLayout();
            const int p1 = int(lay->blockBoundingRect(b).top() / page.height());
            const int p2 = int((lay->blockBoundingRect(picture).bottom() - 1) / page.height());
            if (p1 == p2) continue;
            QTextCursor edit(b);
            QTextBlockFormat f = b.blockFormat();
            f.setPageBreakPolicy(QTextFormat::PageBreak_AlwaysBefore);
            edit.setBlockFormat(f);
        }
        doc.print(&pdf);
        return QFileInfo(path).size() > 0;
    }
    QTextDocumentWriter w(path, "odf");
    return w.write(&doc);
}

GuideDialog::GuideDialog(const QStringList &images, QWidget *parent) : QDialog(parent) {
    setWindowTitle(L("Dokument erstellen", "Create document"));
    resize(760, 560);
    auto *title = new QLineEdit(L("Anleitung", "Guide"));
    auto *list = new QListWidget;
    list->setIconSize({120, 76});
    list->setSpacing(3);
    list->setFixedWidth(300);
    for (const auto &p : images) {
        const QImage img(p);
        if (img.isNull()) continue;
        auto *i = new QListWidgetItem(QIcon(QPixmap::fromImage(img.scaled(240, 152, Qt::KeepAspectRatio, Qt::SmoothTransformation))), {}, list);
        i->setData(Qt::UserRole, p);
    }
    const auto renumber = [list] {
        for (int i = 0; i < list->count(); ++i) {
            const QString text = list->item(i)->data(Qt::UserRole + 1).toString().simplified();
            list->item(i)->setText(QString("%1. %2").arg(i + 1).arg(text.isEmpty() ? L("(ohne Text)", "(no text)") : text.left(40)));
        }
    };
    auto *caption = new QPlainTextEdit;
    caption->setPlaceholderText(L("Was ist auf diesem Bild zu tun?", "What should be done in this image?"));
    auto *big = new QLabel;
    big->setAlignment(Qt::AlignCenter);
    big->setMinimumSize(360, 240);
    connect(list, &QListWidget::currentItemChanged, this, [=](QListWidgetItem *i) {
        if (!i) return;
        const QSignalBlocker block(caption);
        caption->setPlainText(i->data(Qt::UserRole + 1).toString());
        big->setPixmap(QPixmap::fromImage(QImage(i->data(Qt::UserRole).toString()).scaled(400, 250, Qt::KeepAspectRatio, Qt::SmoothTransformation)));
    });
    connect(caption, &QPlainTextEdit::textChanged, this, [=] {
        if (auto *i = list->currentItem()) i->setData(Qt::UserRole + 1, caption->toPlainText());
        renumber();
    });
    const auto shift = [=](int d) {
        const int r = list->currentRow(), to = r + d;
        if (r < 0 || to < 0 || to >= list->count()) return;
        {
            const QSignalBlocker block(list);
            list->insertItem(to, list->takeItem(r));
        }
        list->setCurrentRow(to);
        renumber();
    };
    auto *up = new QPushButton(L("Nach oben", "Move up")), *down = new QPushButton(L("Nach unten", "Move down"));
    for (auto *b : {up, down}) b->setAutoDefault(false);
    connect(up, &QPushButton::clicked, this, [shift] { shift(-1); });
    connect(down, &QPushButton::clicked, this, [shift] { shift(1); });
    renumber();
    list->setCurrentRow(0);

    auto *format = new QComboBox;
    format->addItem("PDF", "pdf");
    format->addItem(L("Webseite (HTML)", "Web page (HTML)"), "html");
    format->addItem("LibreOffice / Word (ODT)", "odt");
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
    auto *create = buttons->addButton(L("Erstellen …", "Create …"), QDialogButtonBox::AcceptRole);
    create->setDefault(true);
    create->setEnabled(list->count() > 0);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, this, [=, this] {
        const QString ext = format->currentData().toString();
        const QString name = QString(title->text().trimmed().isEmpty() ? "document" : title->text().trimmed()).replace('/', '_');
        QString to = QFileDialog::getSaveFileName(this, windowTitle(), QFileInfo(list->item(0)->data(Qt::UserRole).toString()).path() + '/' + name + '.' + ext,
                                                  ext.toUpper() + " (*." + ext + ")");
        if (to.isEmpty()) return;
        if (QFileInfo(to).suffix().toLower() != ext) to += '.' + ext;
        QList<DocumentStep> steps;
        for (int i = 0; i < list->count(); ++i)
            steps << DocumentStep{list->item(i)->data(Qt::UserRole).toString(), list->item(i)->data(Qt::UserRole + 1).toString()};
        if (!writeGuide(to, title->text(), steps)) {
            QMessageBox::warning(this, windowTitle(), L("Das Dokument konnte nicht geschrieben werden:\n", "The document could not be written:\n") + to);
            return;
        }
        result_ = to;
        accept();
    });
    auto *left = new QVBoxLayout;
    left->addWidget(list, 1);
    auto *order = new QHBoxLayout;
    order->addWidget(up);
    order->addWidget(down);
    left->addLayout(order);
    auto *right = new QVBoxLayout;
    right->addWidget(new QLabel(L("Titel", "Title")));
    right->addWidget(title);
    right->addWidget(big, 1);
    right->addWidget(new QLabel(L("Text zu diesem Bild", "Text for this image")));
    right->addWidget(caption);
    caption->setFixedHeight(110);
    right->addWidget(format);
    auto *row = new QHBoxLayout;
    row->addLayout(left);
    row->addSpacing(12);
    row->addLayout(right, 1);
    auto *box = new QVBoxLayout(this);
    box->setContentsMargins(18, 18, 18, 14);
    box->addLayout(row, 1);
    box->addWidget(buttons);
}

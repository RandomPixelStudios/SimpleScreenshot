#include "canvas.h"
#include "document.h"
#include "editor.h"
#include "docgen.h"
#include "picker.h"
#include "recorder.h"
#include "settings.h"
#include "settingsdialog.h"
#include "stitcher.h"
#include "sway.h"
#include "util.h"
#include "videodialog.h"
#include <QLineEdit>
#include <QPainter>
#include <QRandomGenerator>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTextEdit>
#include <QtTest>

static QImage noise(int w, int h, quint32 seed = 1) {
    QImage img(w, h, QImage::Format_RGB32);
    QRandomGenerator g(seed);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) img.setPixel(x, y, g.generate() | 0xff000000);
    return img;
}

static void drag(QWidget *w, QPoint a, QPoint b) {
    QTest::mousePress(w, Qt::LeftButton, {}, a);
    for (int i = 1; i <= 5; ++i) { // offscreen delivers mouseMove without buttons reliably
        QTest::mouseMove(w, a + (b - a) * i / 5);
    }
    QTest::mouseRelease(w, Qt::LeftButton, {}, b);
}

class Tests : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void initTestCase() {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setApplicationName("simplescreenshot-tests");
    }

    void fileNames() {
        QTemporaryDir dir;
        Settings s;
        s.directory = dir.path() + "/new";
        s.pattern = "../a/{date}";
        const QDateTime t(QDate(2027, 1, 2), QTime(3, 4, 5));
        const QString p = s.newFilePath("png", t);
        QCOMPARE(QFileInfo(p).path(), s.directory);
        QCOMPARE(QFileInfo(p).fileName(), QString("_a_2027-01-02.png"));
        QFile f(p);
        QVERIFY(f.open(QIODevice::WriteOnly));
        QCOMPARE(QFileInfo(s.newFilePath("png", t)).fileName(), QString("_a_2027-01-02-2.png"));
    }

    void stitchScroll() {
        const QImage page = noise(300, 1000), head = noise(300, 30, 7), foot = noise(300, 20, 8);
        const auto view = [&](int y) {
            QImage v(300, 300, QImage::Format_RGB32);
            QPainter p(&v);
            p.drawImage(0, 0, head);
            p.drawImage(0, 30, page, 0, y, -1, 250);
            p.drawImage(0, 280, foot);
            return v;
        };
        Stitcher s;
        QCOMPARE(s.add(view(0)), Stitcher::Result::First);
        for (int y : {90, 210, 211, 400, 600, 750}) QCOMPARE(s.add(view(y)), Stitcher::Result::Appended);
        QCOMPARE(s.add(view(750)), Stitcher::Result::Same);
        QCOMPARE(s.image().size(), QSize(300, 1050));
        QCOMPARE(s.image().copy(0, 30, 300, 1000), page);
        QCOMPARE(s.image().copy(0, 1030, 300, 20), foot);
        QCOMPARE(s.add(noise(300, 300, 99)), Stitcher::Result::NoMatch);
    }

    void blurDestroysDetail() {
        Document d;
        d.base = noise(200, 200);
        Annotation a;
        a.kind = Kind::Pixelate;
        a.a = {50, 50};
        a.b = {150, 150};
        d.items << a;
        const QImage r = d.render();
        QCOMPARE(r.pixel(10, 10), d.base.pixel(10, 10));
        QCOMPARE(r.pixel(51, 51), r.pixel(55, 55)); // one uniform cell
    }

    void saveAndReopen() {
        QTemporaryDir dir;
        const QString path = dir.filePath("x.png");
        Document d;
        d.base = noise(120, 80);
        Annotation a;
        a.kind = Kind::Rect;
        a.a = {10, 10};
        a.b = {60, 50};
        a.filled = true;
        d.items << a;
        QVERIFY(d.save(path, 90));
        Document again = Document::open(path);
        QCOMPARE(again.items.size(), 1);
        QCOMPARE(again.items[0].b, QPointF(60, 50));
        QCOMPARE(again.base.pixel(30, 30), d.base.pixel(30, 30));
        QCOMPARE(QImage(path).pixelColor(30, 30), QColor("#ef4444"));
        QVERIFY(noise(5, 5).save(path)); // changed elsewhere: side file is stale
        QCOMPARE(Document::open(path).base.width(), 5);
    }

    void exports() {
        QTemporaryDir dir;
        for (auto n : {"a.png", "a.jpg", "a.pdf"}) {
            QVERIFY(exportImage(noise(50, 40), dir.filePath(n), 90));
            QVERIFY(QFileInfo(dir.filePath(n)).size() > 100);
        }
        QCOMPARE(QImage(dir.filePath("a.png")), noise(50, 40));
        QVERIFY(!exportImage(noise(5, 5), dir.filePath("missing/a.png"), 90));
    }

    void canvasEditing() {
        Document d;
        d.base = noise(400, 300);
        Canvas c(d);
        c.resize(600, 500);
        c.show();
        const auto at = [&](double x, double y) { return c.toView({x, y}).toPoint(); };
        for (int t = int(Tool::Arrow); t <= int(Tool::Spotlight); ++t) {
            if (Tool(t) == Tool::Text) continue;
            c.setTool(Tool(t));
            drag(&c, at(50, 50), at(200, 150));
        }
        QCOMPARE(c.document().items.size(), 10);
        c.setTool(Tool::Arrow);
        drag(&c, at(10, 10), at(10, 10)); // plain click creates nothing
        QCOMPARE(c.document().items.size(), 10);
        for (int i = 0; i < 10; ++i) c.undo();
        QVERIFY(c.document().items.isEmpty() && !c.canUndo());
        c.redo();
        QCOMPARE(c.document().items.size(), 1);

        c.setTool(Tool::Select);
        drag(&c, at(125, 100), at(145, 120));
        QVERIFY(QLineF(c.document().items[0].a, {70, 70}).length() < 3);

        c.setTool(Tool::Text);
        QTest::mouseClick(&c, Qt::LeftButton, {}, at(100, 200));
        auto *edit = c.findChild<QTextEdit *>();
        QVERIFY(edit);
        QTest::keyClicks(edit, "Hallo");
        QTest::keyClick(edit, Qt::Key_Return);
        QCOMPARE(c.document().items.last().text, QString("Hallo"));
        c.undo();
        QCOMPARE(c.document().items.size(), 1);

        c.setTool(Tool::Crop);
        drag(&c, at(100, 100), at(300, 200));
        QVERIFY(qAbs(c.document().base.width() - 200) <= 2);
        c.undo();
        QCOMPARE(c.document().base.size(), QSize(400, 300));
    }

    void regionPicker() {
        QScreen *screen = QGuiApplication::primaryScreen();
        const QImage img = noise(screen->size().width(), screen->size().height());
        const QRect win(300, 200, 120, 90);
        for (const auto mode : {PickMode::Region, PickMode::Window}) {
            auto *p = new Picker(Shot{img, {{screen, img}}}, {win}, mode);
            Selection got;
            connect(p, &Picker::picked, this, [&](const Selection &s) { got = s; });
            auto *w = p->overlays().first();
            if (mode == PickMode::Region) {
                drag(w, {20, 30}, {119, 79});
                QCOMPARE(got.pixels, QRect(20, 30, 100, 50));
                QCOMPARE(got.image, img.copy(20, 30, 100, 50));
            } else {
                QTest::mouseMove(w, {350, 250});
                QTest::mouseClick(w, Qt::LeftButton, {}, {350, 250});
                QCOMPARE(got.pixels, win);
            }
        }
        auto *p = new Picker(Shot{img, {{screen, img}}}, {}, PickMode::Region);
        QSignalSpy spy(p, &Picker::cancelled);
        QTest::keyClick(p->overlays().first(), Qt::Key_Escape);
        QCOMPARE(spy.count(), 1);
    }

    void shortcutsAreUniqueByDefault() {
        Settings s;
        QSet<QString> ids;
        for (const auto &h : Settings::hotkeyInfo()) {
            QVERIFY2(!ids.contains(h.id), qPrintable(h.id));
            ids << h.id;
            s.hotkeys[h.id] = h.fallback;
        }
        for (const auto &h : Settings::hotkeyInfo()) QVERIFY2(s.conflict(h.id, h.fallback).isEmpty(), qPrintable(h.id));
        QCOMPARE(s.conflict("tool.line", QKeySequence("A")), QString("tool.arrow"));
        QCOMPARE(s.conflict("ws.open", QKeySequence("A")), QString()); // other window
        QCOMPARE(s.conflict("ws.open", QKeySequence("Print")), QString("region")); // global keys apply everywhere
    }

    void everyShortcutCanBeChanged() {
        Settings s = Settings::load();
        ShortcutPage page(s);
        page.show();
        const auto buttons = page.findChildren<KeyButton *>();
        QCOMPARE(buttons.size(), Settings::hotkeyInfo().size());
        QSignalSpy spy(&page, &ShortcutPage::recording);
        for (int i = 0; i < buttons.size(); ++i) { // Ctrl+Alt+F1.. are free
            buttons[i]->click();
            QTest::keyClick(buttons[i], Qt::Key_Control, Qt::ControlModifier); // a modifier alone does not count
            QVERIFY(buttons[i]->isChecked());
            QTest::keyClick(buttons[i], Qt::Key(Qt::Key_F1 + i % 30), i < 30 ? Qt::ControlModifier | Qt::AltModifier : i < 60 ? Qt::ControlModifier | Qt::ShiftModifier : Qt::AltModifier | Qt::ShiftModifier);
            QVERIFY(!buttons[i]->isChecked());
        }
        QCOMPARE(spy.count(), 2 * buttons.size());
        const auto keys = page.keys();
        for (const auto &h : Settings::hotkeyInfo()) QVERIFY2(keys[h.id] != h.fallback && !keys[h.id].isEmpty(), qPrintable(h.id));
        QCOMPARE(keys["region"], QKeySequence("Ctrl+Alt+F1"));
        buttons[0]->click(); // Esc and Print are ordinary keys here
        QTest::keyClick(buttons[0], Qt::Key_Print, Qt::AltModifier);
        QCOMPARE(page.keys()["region"], QKeySequence("Alt+Print"));
        buttons[0]->click();
        QTest::keyClick(buttons[0], Qt::Key_A); // would block typing everywhere
        QCOMPARE(page.keys()["region"], QKeySequence("Alt+Print"));

        s.hotkeys = keys;
        s.save();
        QCOMPARE(Settings::load().hotkeys, keys);
        QCOMPARE(Settings::shortcut("tool.arrow"), keys["tool.arrow"]);
        s.hotkeys["tool.arrow"] = {}; // "not set" survives as well
        s.save();
        QVERIFY(Settings::load().hotkeys["tool.arrow"].isEmpty());
        for (const auto &h : Settings::hotkeyInfo()) s.hotkeys[h.id] = h.fallback;
        s.save();
    }

    void editorUsesShortcuts() {
        QTemporaryDir dir;
        const QString path = dir.filePath("x.png");
        QVERIFY(noise(300, 200).save(path));
        Settings s = Settings::load();
        auto *e = new Editor(path, s);
        e->show();
        QVERIFY(QTest::qWaitForWindowExposed(e));
        e->activateWindow();
        QTest::qWait(50);
        QTest::keyClick(e->canvas(), Qt::Key_R);
        QCOMPARE(e->canvas()->tool(), Tool::Rect);
        s.hotkeys["tool.rect"] = QKeySequence("Ctrl+9");
        s.hotkeys["edit.rotateRight"] = QKeySequence("F6");
        e->setSettings(s);
        QTest::keyClick(e->canvas(), Qt::Key_V);
        QTest::keyClick(e->canvas(), Qt::Key_R);
        QCOMPARE(e->canvas()->tool(), Tool::Select);
        QTest::keyClick(e->canvas(), Qt::Key_9, Qt::ControlModifier);
        QCOMPARE(e->canvas()->tool(), Tool::Rect);
        QTest::keyClick(e->canvas(), Qt::Key_F6);
        QCOMPARE(e->canvas()->document().base.size(), QSize(200, 300));
        QVERIFY(e->save());
        delete e;
    }

    void newObjects() {
        Document d;
        d.base = QImage(400, 300, QImage::Format_ARGB32_Premultiplied);
        d.base.fill(Qt::white);
        Canvas c(d);
        c.resize(600, 500);
        c.show();
        const auto at = [&](double x, double y) { return c.toView({x, y}).toPoint(); };
        c.setTool(Tool::Bubble);
        drag(&c, at(50, 50), at(200, 120));
        auto *edit = c.findChild<QTextEdit *>();
        QVERIFY(edit);
        QTest::keyClicks(edit, "Klick");
        QTest::keyClick(edit, Qt::Key_Return);
        QCOMPARE(c.document().items.last().text, QString("Klick"));
        c.insertImage(noise(40, 30));
        QCOMPARE(c.document().items.size(), 2);
        c.duplicateSelected();
        QCOMPARE(c.document().items.size(), 3);
        c.restack(false);
        for (int i = 0; i < 4; ++i) c.transformImage(QTransform().rotate(90)); // full circle
        QCOMPARE(c.document().base.size(), QSize(400, 300));
        QVERIFY(QLineF(c.document().items[1].a, {50, 50}).length() < 3);
        QTemporaryDir dir;
        for (int f = 0; f <= int(Frame::Torn); ++f) {
            Document copy = c.document();
            copy.frame = Frame(f);
            copy.watermark = "© Test";
            QVERIFY(copy.save(dir.filePath("f.png"), 90));
            const Document again = Document::open(dir.filePath("f.png"));
            QCOMPARE(again.frame, copy.frame);
            QCOMPARE(again.watermark, copy.watermark);
            QCOMPARE(again.items[0].image.size(), QSize(40, 30));
            QCOMPARE(again.items[1].tail, copy.items[1].tail);
        }
    }

    void sliderIsOneUndoStep() {
        Document d;
        d.base = noise(400, 300);
        Canvas c(d);
        c.resize(600, 500);
        c.show();
        c.insertImage(noise(40, 30));
        for (int i = 2; i < 12; ++i) c.setStroke(i);
        c.undo();
        QCOMPARE(c.document().items[0].width, 4.0);
        c.undo();
        QVERIFY(c.document().items.isEmpty());
    }

    void magnifierRespectsBlur() {
        Document d;
        d.base = noise(400, 300);
        Annotation blur, lens;
        blur.kind = Kind::Pixelate;
        blur.a = {0, 0};
        blur.b = {200, 200};
        blur.width = 20;
        lens.kind = Kind::Magnifier;
        lens.a = {250, 50};
        lens.b = {350, 150};
        lens.tail = {90, 90};
        d.items << lens << blur;
        const QImage r = d.render();
        QSet<QRgb> colors;
        for (int x = 290; x < 310; ++x) colors << r.pixel(x, 100);
        QVERIFY2(colors.size() < 8, qPrintable(QString::number(colors.size()))); // noise would show about twenty
    }

    void guides() {
        QTemporaryDir dir;
        const QString a = dir.filePath("a.png"), b = dir.filePath("b.png");
        QVERIFY(noise(900, 500).save(a) && noise(300, 1200).save(b));
        for (auto n : {"g.pdf", "g.html", "g.odt"}) {
            QVERIFY2(writeGuide(dir.filePath(n), "Titel <1>", {{a, "Erst & dann"}, {b, "Zwei\nZeilen"}}), n);
            QVERIFY(QFileInfo(dir.filePath(n)).size() > 1000);
        }
        QFile f(dir.filePath("g.html"));
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QByteArray html = f.readAll();
        QVERIFY(html.contains("Titel &lt;1&gt;") && html.contains("Erst &amp; dann") && html.count("data:image/png") == 2);
        QVERIFY(!writeGuide(dir.filePath("h.pdf"), "x", {{dir.filePath("missing.png"), ""}}));
    }

    void videoArguments() {
        const auto a = videoEditArguments("i.mp4", "o.mp4", {1, 3.5, 4, false, true, false});
        QCOMPARE(a[a.indexOf("-t") + 1], QString("2.500"));
        QCOMPARE(a[a.indexOf("-af") + 1], QString("atempo=2,atempo=2.000"));
        QVERIFY(videoEditArguments("i", "o", {0, 1, 1, true, true, false}).contains("-an"));
    }

    void swayHelpers() {
        QCOMPARE(Sway::combo(QKeySequence("Ctrl+Shift+Print")), QString("Ctrl+Shift+Print"));
        QCOMPARE(Sway::combo(QKeySequence("Meta+Alt+A")), QString("Mod1+Mod4+a"));
        QCOMPARE(Sway::combo(QKeySequence(Qt::CTRL | Qt::Key_Odiaeresis)), QString("Ctrl+U00f6"));
        const auto w = Sway::parseWindows(R"({"nodes":[{"nodes":[{"type":"con","pid":1,"visible":true,"rect":{"x":1,"y":2,"width":30,"height":40},"nodes":[]},
            {"type":"con","pid":2,"visible":false,"rect":{"x":0,"y":0,"width":9,"height":9},"nodes":[]}],
            "floating_nodes":[{"type":"floating_con","pid":3,"visible":true,"rect":{"x":5,"y":5,"width":6,"height":6},"nodes":[]}]}]})");
        QCOMPARE(w, (QList<QRect>{{5, 5, 6, 6}, {1, 2, 30, 40}}));
    }

    void recorderArguments() {
        Settings s;
        const auto a = Recorder::x11Arguments({5, 6, 101, 51}, s, "o.mp4");
        QVERIFY(a.contains("100x50"));
        QVERIFY(a[a.indexOf("-i") + 1].endsWith("+5,6"));
        QCOMPARE(a.last(), QString("o.mp4"));
    }
};

QTEST_MAIN(Tests)
#include "tests.moc"

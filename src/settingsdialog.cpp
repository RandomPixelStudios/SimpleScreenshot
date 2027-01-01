#include "settingsdialog.h"
#include "util.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTabWidget>

SettingsDialog::SettingsDialog(const Settings &s, QWidget *parent) : QDialog(parent) {
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowTitle(L("Optionen", "Settings"));
    setMinimumWidth(520);
    auto *tabs = new QTabWidget;
    const auto page = [&](const QString &title) {
        auto *w = new QWidget;
        auto *f = new QFormLayout(w);
        f->setContentsMargins(16, 16, 16, 16);
        f->setVerticalSpacing(10);
        tabs->addTab(w, title);
        return f;
    };

    auto *general = page(L("Aufnahme", "Capture"));
    auto *dir = new QLineEdit(s.directory);
    auto *browse = new QPushButton("…");
    auto *row = new QHBoxLayout;
    row->addWidget(dir);
    row->addWidget(browse);
    connect(browse, &QPushButton::clicked, this, [=, this] {
        const QString d = QFileDialog::getExistingDirectory(this, {}, dir->text());
        if (!d.isEmpty()) dir->setText(d);
    });
    general->addRow(L("Zielordner", "Target folder"), row);
    auto *pattern = new QLineEdit(s.pattern);
    pattern->setToolTip("{date}  {time}");
    general->addRow(L("Dateiname", "File name"), pattern);
    auto *format = new QComboBox;
    format->addItems({"png", "jpg", "webp"});
    format->setCurrentText(s.format);
    general->addRow("Format", format);
    auto *quality = new QSpinBox;
    quality->setRange(1, 100);
    quality->setValue(s.quality);
    general->addRow(L("Qualität (JPG/WebP)", "Quality (JPG/WebP)"), quality);
    auto *after = new QComboBox;
    after->addItems({L("Editor öffnen", "Open editor"), L("Übersicht zeigen", "Show workspace"), L("Nur speichern", "Only save")});
    after->setCurrentIndex(int(s.after));
    general->addRow(L("Nach der Aufnahme", "After capture"), after);
    auto *copy = new QCheckBox(L("Automatisch in die Zwischenablage kopieren", "Copy to clipboard automatically"));
    copy->setChecked(s.autoCopy);
    general->addRow(copy);
    auto *autostart = new QCheckBox(L("Beim Anmelden im Hintergrund starten", "Start in background at login"));
    autostart->setChecked(Settings::autostart());
    general->addRow(autostart);

    auto *video = page("Video");
    auto *fps = new QSpinBox;
    fps->setRange(5, 60);
    fps->setValue(s.fps);
    video->addRow(L("Bilder pro Sekunde", "Frames per second"), fps);
    auto *audio = new QComboBox;
    audio->addItems({L("Kein Ton", "No sound"), L("Systemton", "System sound"), L("Mikrofon", "Microphone")});
    audio->setCurrentIndex(int(s.audio));
    video->addRow(L("Ton", "Sound"), audio);

    auto *keys = page(L("Tastenkürzel", "Hotkeys"));
    QMap<QString, QKeySequenceEdit *> edits;
    for (const auto &h : Settings::hotkeyInfo()) {
        auto *e = new QKeySequenceEdit(s.hotkeys.value(h.id));
        edits[h.id] = e;
        auto *clear = new QPushButton("×");
        clear->setFixedWidth(36);
        connect(clear, &QPushButton::clicked, e, &QKeySequenceEdit::clear);
        auto *l = new QHBoxLayout;
        l->addWidget(e);
        l->addWidget(clear);
        keys->addRow(h.label, l);
    }
    auto *hint = new QLabel(isWayland()
        ? L("Unter Wayland entscheidet der Desktop über die Tasten. Klappt das nicht, in den Systemeinstellungen "
            "ein eigenes Kürzel für „simplescreenshot region“ anlegen.",
            "On Wayland the desktop decides about the keys. If that fails, create a custom shortcut for "
            "“simplescreenshot region” in the system settings.")
        : L("Belegt der Desktop eine Taste bereits selbst, muss sie dort zuerst freigegeben werden.",
            "If the desktop already uses a key, it has to be released there first."));
    hint->setWordWrap(true);
    hint->setStyleSheet("color:#8b95a5");
    keys->addRow(hint);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, this, [=, this] {
        Settings n = s;
        if (!dir->text().trimmed().isEmpty()) n.directory = dir->text().trimmed();
        n.pattern = pattern->text();
        n.format = format->currentText();
        n.quality = quality->value();
        n.after = AfterCapture(after->currentIndex());
        n.autoCopy = copy->isChecked();
        n.fps = fps->value();
        n.audio = Audio(audio->currentIndex());
        for (auto it = edits.begin(); it != edits.end(); ++it) {
            const auto seq = it.value()->keySequence();
            n.hotkeys[it.key()] = seq.isEmpty() ? seq : QKeySequence(seq[0]); // single chord only
        }
        if (autostart->isChecked() != Settings::autostart()) Settings::setAutostart(autostart->isChecked());
        Q_EMIT applied(n);
        accept();
    });
    auto *box = new QVBoxLayout(this);
    box->addWidget(tabs);
    box->addWidget(buttons);
}

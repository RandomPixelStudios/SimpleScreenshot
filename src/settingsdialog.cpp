#include "settingsdialog.h"
#include "sway.h"
#include "util.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QScrollArea>
#include <QSpinBox>
#include <QStackedWidget>
#include <QStyle>
#include <QToolButton>

static QLabel *hint(const QString &text) {
    auto *l = new QLabel(text);
    l->setObjectName("hint");
    l->setWordWrap(true);
    return l;
}

// --- KeyButton ---

KeyButton::KeyButton(QWidget *parent) : QPushButton(parent) {
    setObjectName("key");
    setCheckable(true);
    setAutoDefault(false);
    connect(this, &QPushButton::toggled, this, [this](bool on) {
        if (on) {
            setFocus();
            setText(L("Tasten drücken …", "Press keys …"));
        } else {
            setKey(key_);
        }
        Q_EMIT recording(on);
    });
}

void KeyButton::setKey(const QKeySequence &key) {
    key_ = key;
    setProperty("empty", key.isEmpty());
    setText(key.isEmpty() ? L("Nicht belegt", "Not set") : keyText(key).replace('&', "&&"));
    style()->unpolish(this);
    style()->polish(this);
}

void KeyButton::stop() { setChecked(false); }

void KeyButton::focusOutEvent(QFocusEvent *e) {
    stop();
    QPushButton::focusOutEvent(e);
}

bool KeyButton::event(QEvent *e) {
    if (!isChecked()) return QPushButton::event(e);
    if (e->type() == QEvent::ShortcutOverride) { // otherwise Esc, Enter or Alt+letter would act on the dialog
        e->accept();
        return true;
    }
    if (e->type() == QEvent::KeyRelease) return true;
    if (e->type() != QEvent::KeyPress) return QPushButton::event(e);
    auto *k = static_cast<QKeyEvent *>(e);
    const int key = k->key();
    for (int m : {int(Qt::Key_Shift), int(Qt::Key_Control), int(Qt::Key_Alt), int(Qt::Key_Meta), int(Qt::Key_AltGr), int(Qt::Key_Super_L),
                  int(Qt::Key_Super_R), int(Qt::Key_CapsLock), int(Qt::Key_NumLock), int(Qt::Key_unknown), 0})
        if (key == m) return true; // wait for the real key
    if (k->isAutoRepeat()) return true;
    const auto mods = k->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier);
    Qt::Key real = Qt::Key(key);
    if (real == Qt::Key_Backtab) real = Qt::Key_Tab;
    if (real == Qt::Key_SysReq) real = Qt::Key_Print; // Alt+Print
    if (real == Qt::Key_Enter) real = Qt::Key_Return;
    stop();
    Q_EMIT entered(QKeySequence(QKeyCombination(mods, real)));
    return true;
}

// --- ShortcutPage ---

ShortcutPage::ShortcutPage(const Settings &settings, QWidget *parent) : QWidget(parent), state_(settings) {
    auto *box = new QVBoxLayout(this);
    box->setContentsMargins(0, 0, 0, 0);
    box->setSpacing(10);
    auto *top = new QHBoxLayout;
    auto *search = new QLineEdit;
    search->setPlaceholderText(L("Aktion oder Taste suchen", "Search action or key"));
    search->setClearButtonEnabled(true);
    search->addAction(icon("search", theme().muted), QLineEdit::LeadingPosition);
    connect(search, &QLineEdit::textChanged, this, &ShortcutPage::filter);
    auto *all = new QPushButton(icon("reset"), L("Alle zurücksetzen", "Reset all"));
    all->setAutoDefault(false);
    connect(all, &QPushButton::clicked, this, [this] {
        if (QMessageBox::question(this, L("Tastenkürzel", "Shortcuts"), L("Alle Tastenkürzel auf den Standard zurücksetzen?", "Reset all shortcuts to their defaults?")) != QMessageBox::Yes) return;
        for (const auto &r : std::as_const(rows_)) set(r.info.id, r.info.fallback);
        say(L("Alle Kürzel stehen wieder auf Standard.", "All shortcuts are back to their defaults."), false);
    });
    top->addWidget(search, 1);
    top->addWidget(all);
    box->addLayout(top);
    status_ = hint({});
    box->addWidget(status_);

    auto *list = new QWidget;
    list->setObjectName("window");
    auto *rows = new QVBoxLayout(list);
    rows->setContentsMargins(0, 0, 8, 0);
    rows->setSpacing(2);
    for (const auto &h : Settings::hotkeyInfo()) {
        if (!headers_.contains(h.group)) {
            auto *l = new QLabel(h.group);
            l->setObjectName("section");
            l->setContentsMargins(0, headers_.isEmpty() ? 0 : 16, 0, 4);
            rows->addWidget(l);
            headers_[h.group] = l;
        }
        auto *w = new QWidget;
        auto *line = new QHBoxLayout(w);
        line->setContentsMargins(0, 1, 0, 1);
        line->setSpacing(4);
        auto *key = new KeyButton;
        key->setAccessibleName(h.label);
        const auto small = [&](const char *ic, const QString &tip) {
            auto *b = new QToolButton;
            b->setIcon(icon(ic));
            b->setIconSize({16, 16});
            b->setToolTip(tip);
            QSizePolicy p = b->sizePolicy();
            p.setRetainSizeWhenHidden(true);
            b->setSizePolicy(p);
            return b;
        };
        auto *reset = small("reset", L("Standard: ", "Default: ") + (h.fallback.isEmpty() ? L("nicht belegt", "not set") : keyText(h.fallback)));
        auto *clear = small("clear", L("Kürzel entfernen", "Remove shortcut"));
        connect(reset, &QToolButton::clicked, this, [this, h] { assign(h.id, h.fallback); });
        connect(clear, &QToolButton::clicked, this, [this, h] { assign(h.id, {}); });
        connect(key, &KeyButton::entered, this, [this, h](const QKeySequence &k) { assign(h.id, k); });
        connect(key, &KeyButton::recording, this, [this](bool on) {
            if (on) say(L("Jetzt die neue Kombination drücken. Abbrechen: an eine andere Stelle klicken.", "Press the new combination now. Click elsewhere to cancel."), false);
            Q_EMIT recording(on);
        });
        line->addWidget(new QLabel(h.label), 1);
        line->addWidget(reset);
        line->addWidget(key);
        line->addWidget(clear);
        rows->addWidget(w);
        rows_ << Row{h, w, key, reset, clear};
        set(h.id, state_.hotkeys.value(h.id));
    }
    rows->addStretch();
    auto *scroll = new QScrollArea;
    scroll->setWidget(list);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    box->addWidget(scroll, 1);
    say(isWayland() && !Sway::running() ? L("Zum Ändern auf ein Kürzel klicken. Unter Wayland vergibt der Desktop die globalen Kürzel: Übernimmt er eine Änderung nicht, "
                        "bitte in den Systemeinstellungen ändern oder dort „simplescreenshot region“ als eigenes Kürzel anlegen.",
                        "Click a shortcut to change it. On Wayland the desktop assigns the global shortcuts: if it ignores a change, edit it in the "
                        "system settings or add “simplescreenshot region” there as a custom shortcut.")
                    : L("Zum Ändern auf ein Kürzel klicken und die neue Kombination drücken.", "Click a shortcut, then press the new combination."), false);
}

QString ShortcutPage::label(const QString &id) const {
    for (const auto &r : rows_)
        if (r.info.id == id) return r.info.label;
    return id;
}

void ShortcutPage::say(const QString &text, bool problem) {
    status_->setText(text);
    status_->setStyleSheet(problem ? "color:#e5564f;font-weight:600" : QString());
}

void ShortcutPage::set(const QString &id, const QKeySequence &key) {
    state_.hotkeys[id] = key;
    for (const auto &r : std::as_const(rows_)) {
        if (r.info.id != id) continue;
        r.button->setKey(key);
        r.reset->setVisible(key != r.info.fallback);
        r.clear->setVisible(!key.isEmpty());
    }
}

void ShortcutPage::assign(const QString &id, const QKeySequence &key) {
    const QString shown = keyText(key);
    bool global = false;
    for (const auto &r : std::as_const(rows_))
        if (r.info.id == id) global = r.info.scope == Scope::Global;
    if (global && !key.isEmpty()) {
        const int k = key[0].key();
        const bool typing = (k >= 0x20 && k < 0x1000000) || k == Qt::Key_Return || k == Qt::Key_Tab || k == Qt::Key_Backspace
            || k == Qt::Key_Delete || k == Qt::Key_Escape || (k >= Qt::Key_Home && k <= Qt::Key_PageDown);
        if (typing && !(key[0].keyboardModifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)))
            return say(L("„%1“ allein würde in allen Programmen das Tippen stören. Bitte mit Strg, Alt oder Super kombinieren.",
                         "“%1” alone would break typing in every program. Combine it with Ctrl, Alt or Super.").arg(shown), true);
        if (available && !available(key))
            return say(L("„%1“ ist schon vom Desktop oder einem anderen Programm belegt. Dort zuerst freigeben oder eine andere Kombination wählen.",
                         "“%1” is already used by the desktop or another program. Release it there first or choose another combination.").arg(shown), true);
    }
    QStringList others;
    Settings probe = state_;
    for (QString other = probe.conflict(id, key); !other.isEmpty(); other = probe.conflict(id, key)) {
        others << other;
        probe.hotkeys[other] = {};
    }
    if (!others.isEmpty()) {
        QStringList names;
        for (const auto &o : std::as_const(others)) names << "„" + label(o) + "“";
        QMessageBox ask(QMessageBox::Question, L("Kürzel schon vergeben", "Shortcut already in use"),
                        L("%1 gehört schon zu %2.\nFür „%3“ übernehmen?", "%1 already belongs to %2.\nUse it for “%3” instead?").arg(shown, names.join(", "), label(id)),
                        QMessageBox::Cancel, this);
        auto *take = ask.addButton(L("Übernehmen", "Use it here"), QMessageBox::AcceptRole);
        ask.exec();
        if (ask.clickedButton() != take) return;
        for (const auto &o : std::as_const(others)) set(o, {});
    }
    set(id, key);
    say(key.isEmpty() ? L("Kürzel für „%1“ entfernt.", "Shortcut for “%1” removed.").arg(label(id))
                      : L("„%1“ liegt jetzt auf %2. Mit OK speichern.", "“%1” is now on %2. Save with OK.").arg(label(id), shown), false);
}

void ShortcutPage::filter(const QString &text) {
    QMap<QString, bool> visible;
    for (const auto &r : std::as_const(rows_)) {
        const bool on = text.trimmed().isEmpty() || r.info.label.contains(text.trimmed(), Qt::CaseInsensitive)
            || keyText(r.button->key()).contains(text.trimmed(), Qt::CaseInsensitive);
        r.widget->setVisible(on);
        visible[r.info.group] |= on;
    }
    for (auto it = headers_.begin(); it != headers_.end(); ++it) it.value()->setVisible(visible.value(it.key()));
}

// --- SettingsDialog ---

SettingsDialog::SettingsDialog(const Settings &s, QWidget *parent) : QDialog(parent) {
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowTitle(L("Optionen", "Settings"));
    resize(820, 620);
    nav_ = new QListWidget;
    nav_->setObjectName("nav");
    nav_->setIconSize({20, 20});
    auto *pages = new QStackedWidget;
    const auto add = [&](const char *ic, const QString &title, QWidget *content) {
        auto *entry = new QListWidgetItem(icon(ic), title, nav_);
        entry->setSizeHint({0, 40});
        auto *w = new QWidget;
        auto *v = new QVBoxLayout(w);
        v->setContentsMargins(24, 20, 24, 12);
        v->setSpacing(14);
        auto *t = new QLabel(title);
        t->setObjectName("title");
        v->addWidget(t);
        v->addWidget(content, 1);
        pages->addWidget(w);
    };
    const auto form = [](QWidget *&w) {
        w = new QWidget;
        auto *f = new QFormLayout(w);
        f->setContentsMargins(0, 0, 0, 0);
        f->setVerticalSpacing(12);
        f->setHorizontalSpacing(20);
        f->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);
        return f;
    };

    QWidget *page = nullptr;
    auto *general = form(page);
    auto *look = new QComboBox;
    look->addItems({L("Dunkel", "Dark"), L("Hell", "Light"), L("Wie das System", "Same as the system")});
    look->setCurrentIndex(int(s.theme));
    general->addRow(L("Aussehen", "Appearance"), look);
    auto *after = new QComboBox;
    after->addItems({L("Editor öffnen", "Open editor"), L("Übersicht zeigen", "Show workspace"), L("Nur speichern", "Only save")});
    after->setCurrentIndex(int(s.after));
    general->addRow(L("Nach der Aufnahme", "After capture"), after);
    auto *copy = new QCheckBox(L("Aufnahmen automatisch in die Zwischenablage kopieren", "Copy captures to the clipboard automatically"));
    copy->setChecked(s.autoCopy);
    general->addRow({}, copy);
    auto *autostart = new QCheckBox(L("Beim Anmelden im Hintergrund starten", "Start in background at login"));
    autostart->setChecked(Settings::autostart());
    general->addRow({}, autostart);
    general->addRow({}, hint(L("Empfohlen: Die globalen Tastenkürzel funktionieren nur, solange die App läuft.", "Recommended: global shortcuts only work while the app is running.")));
    add("settings", L("Allgemein", "General"), page);

    auto *files = form(page);
    auto *dir = new QLineEdit(s.directory);
    auto *browse = new QPushButton(L("Wählen …", "Choose …"));
    browse->setAutoDefault(false);
    auto *row = new QHBoxLayout;
    row->addWidget(dir);
    row->addWidget(browse);
    connect(browse, &QPushButton::clicked, this, [=, this] {
        const QString d = QFileDialog::getExistingDirectory(this, {}, dir->text());
        if (!d.isEmpty()) dir->setText(d);
    });
    files->addRow(L("Ordner", "Folder"), row);
    auto *pattern = new QLineEdit(s.pattern);
    files->addRow(L("Dateiname", "File name"), pattern);
    auto *example = hint({});
    files->addRow({}, example);
    auto *format = new QComboBox;
    format->addItem(L("PNG (verlustfrei)", "PNG (lossless)"), "png");
    format->addItem(L("JPG (klein)", "JPG (small)"), "jpg");
    format->addItem(L("WebP (sehr klein)", "WebP (very small)"), "webp");
    format->setCurrentIndex(qMax(0, format->findData(s.format)));
    files->addRow("Format", format);
    auto *quality = new QSpinBox;
    quality->setRange(1, 100);
    quality->setButtonSymbols(QAbstractSpinBox::NoButtons);
    quality->setSuffix(" %");
    quality->setValue(s.quality);
    files->addRow(L("Qualität", "Quality"), quality);
    const auto update = [=] {
        QString name = pattern->text();
        name.replace("{date}", QDate::currentDate().toString("yyyy-MM-dd")).replace("{time}", QTime::currentTime().toString("HH-mm-ss"));
        example->setText(L("Beispiel: %1.%2   ·   Platzhalter: {date} und {time}", "Example: %1.%2   ·   Placeholders: {date} and {time}").arg(name, format->currentData().toString()));
        quality->setEnabled(format->currentIndex() > 0);
    };
    connect(pattern, &QLineEdit::textChanged, this, update);
    connect(format, &QComboBox::currentIndexChanged, this, update);
    update();
    add("folder", L("Speichern", "Saving"), page);

    auto *video = form(page);
    auto *fps = new QComboBox;
    for (int f : {15, 24, 30, 60}) fps->addItem(L("%1 Bilder pro Sekunde", "%1 frames per second").arg(f), f);
    if (fps->findData(s.fps) < 0) fps->addItem(L("%1 Bilder pro Sekunde", "%1 frames per second").arg(s.fps), s.fps);
    fps->setCurrentIndex(fps->findData(s.fps));
    video->addRow(L("Bildrate", "Frame rate"), fps);
    auto *audio = new QComboBox;
    audio->addItems({L("Kein Ton", "No sound"), L("Systemton", "System sound"), L("Mikrofon", "Microphone")});
    audio->setCurrentIndex(int(s.audio));
    video->addRow(L("Ton", "Sound"), audio);
    add("record", "Video", page);

    shortcuts_ = new ShortcutPage(s);
    add("keyboard", L("Tastenkürzel", "Shortcuts"), shortcuts_);

    auto *about = new QWidget;
    auto *v = new QVBoxLayout(about);
    v->setContentsMargins(0, 0, 0, 0);
    auto *logo = new QLabel;
    logo->setPixmap(appIcon().pixmap(96, 96));
    v->addWidget(logo);
    auto *text = new QLabel("<b>SimpleScreenshot " SS_VERSION "</b><br>Random Pixel Studios · MIT<br><br>"
                            "<a href='https://github.com/RandomPixelStudios/SimpleScreenshot'>github.com/RandomPixelStudios/SimpleScreenshot</a>");
    text->setOpenExternalLinks(true);
    v->addWidget(text);
    v->addStretch();
    add("info", L("Über", "About"), about);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    buttons->setContentsMargins(24, 0, 24, 16);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, this, [=, this] {
        Settings n = s;
        if (!dir->text().trimmed().isEmpty()) n.directory = dir->text().trimmed();
        n.pattern = pattern->text();
        n.format = format->currentData().toString();
        n.quality = quality->value();
        n.after = AfterCapture(after->currentIndex());
        n.autoCopy = copy->isChecked();
        n.fps = fps->currentData().toInt();
        n.audio = Audio(audio->currentIndex());
        n.theme = ThemeMode(look->currentIndex());
        n.hotkeys = shortcuts_->keys();
        if (autostart->isChecked() != Settings::autostart() && !Settings::setAutostart(autostart->isChecked()))
            QMessageBox::warning(this, windowTitle(), L("Der Autostart konnte nicht geändert werden.", "Autostart could not be changed."));
        Q_EMIT applied(n);
        accept();
    });

    auto *side = new QWidget;
    side->setObjectName("sidebar");
    side->setFixedWidth(200);
    auto *sl = new QVBoxLayout(side);
    sl->setContentsMargins(10, 16, 10, 10);
    sl->addWidget(nav_);
    auto *right = new QVBoxLayout;
    right->setSpacing(0);
    right->addWidget(pages, 1);
    right->addWidget(buttons);
    auto *box = new QHBoxLayout(this);
    box->setContentsMargins(0, 0, 0, 0);
    box->setSpacing(0);
    box->addWidget(side);
    box->addLayout(right, 1);
    connect(nav_, &QListWidget::currentRowChanged, pages, &QStackedWidget::setCurrentIndex);
    for (auto *c : pages->findChildren<QComboBox *>()) c->setMinimumWidth(260);
    nav_->setCurrentRow(0);
}

void SettingsDialog::showPage(int i) { nav_->setCurrentRow(i); }

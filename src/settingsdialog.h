#pragma once
#include "settings.h"
#include <QDialog>
#include <QPushButton>
#include <functional>

/// Button that shows a shortcut. Click it, press the new keys, done.
class KeyButton : public QPushButton {
    Q_OBJECT
public:
    explicit KeyButton(QWidget *parent = nullptr);
    void setKey(const QKeySequence &key);
    QKeySequence key() const { return key_; }
Q_SIGNALS:
    void recording(bool on);
    void entered(const QKeySequence &key);
protected:
    bool event(QEvent *) override;
    void focusOutEvent(QFocusEvent *) override;
private:
    void stop();
    QKeySequence key_;
};

/// List of every shortcut with search, conflict check and reset.
class ShortcutPage : public QWidget {
    Q_OBJECT
public:
    explicit ShortcutPage(const Settings &settings, QWidget *parent = nullptr);
    QMap<QString, QKeySequence> keys() const { return state_.hotkeys; }
    /// Tells whether the system lets us use a global key. Optional.
    std::function<bool(const QKeySequence &)> available;
Q_SIGNALS:
    void recording(bool on);
private:
    struct Row { HotkeyInfo info; QWidget *widget; KeyButton *button; QWidget *reset; QWidget *clear; };
    void assign(const QString &id, const QKeySequence &key);
    void set(const QString &id, const QKeySequence &key);
    void filter(const QString &text);
    void say(const QString &text, bool problem);
    QString label(const QString &id) const;
    Settings state_;
    QList<Row> rows_;
    QMap<QString, QWidget *> headers_;
    class QLabel *status_;
};

class SettingsDialog : public QDialog {
    Q_OBJECT
public:
    explicit SettingsDialog(const Settings &settings, QWidget *parent = nullptr);
    void showPage(int index);
    ShortcutPage *shortcuts() const { return shortcuts_; }
Q_SIGNALS:
    void applied(const Settings &settings);
private:
    class QListWidget *nav_;
    ShortcutPage *shortcuts_;
};

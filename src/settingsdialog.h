#pragma once
#include "settings.h"
#include <QDialog>

class SettingsDialog : public QDialog {
    Q_OBJECT
public:
    explicit SettingsDialog(const Settings &settings, QWidget *parent = nullptr);
Q_SIGNALS:
    void applied(const Settings &settings);
};

#pragma once

#include "appearance.h"
#include <QDialog>

class Preferences final : public QDialog {
public:
    explicit Preferences(const Colors &colors, QWidget *parent = nullptr);
    Appearance appearance() const { return draft; }
    static int choosePageWidth(const Colors &colors, QWidget *parent);

private:
    Appearance draft;
};

#pragma once

#include "appearance.h"
#include <QDialog>

class QSlider;
class QSpinBox;

class PageWidthControl final : public QWidget {
    Q_OBJECT
public:
    explicit PageWidthControl(QWidget *parent = nullptr);
    void setValue(int percent);
    void setTheme(const Colors &colors);

signals:
    void dragging(int percent);
    void valueChanged(int percent);

private:
    QSlider *slider;
    QSpinBox *input;
};

class Preferences final : public QDialog {
public:
    explicit Preferences(const Colors &colors, QWidget *parent = nullptr);
    Appearance appearance() const { return draft; }

private:
    Appearance draft;
};

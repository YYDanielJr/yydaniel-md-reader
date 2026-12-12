#pragma once
#include <QColor>
#include <QFont>
#include <QIcon>
#include <QPalette>

enum class Glyph {
    File, Open, Save, Undo, Redo, Source, Split, Preview, Search, Outline,
    More, Down, Heading, Bold, Italic, Strike, Code, Link, Quote, Bullet,
    Task, Sync, Up, Close, Minus, Plus, Sun, Moon, Image
};

struct Colors {
    QColor canvas, paper, text, muted, subtle, edge, hover, accent, tint, code, violet, green;
    explicit Colors(bool dark = false);
    QPalette palette() const;
    QString styleSheet() const;
};

void configurePlatform();
QIcon appIcon();
QIcon glyph(Glyph symbol, const QColor &color);
QFont uiFont(int pixels);
QFont codeFont(int pixels);

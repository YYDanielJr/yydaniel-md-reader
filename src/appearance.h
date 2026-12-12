#pragma once
#include <QColor>
#include <QFont>
#include <QIcon>
#include <QImage>
#include <QPalette>

class QSettings;

enum class Glyph {
    File, Open, Save, Undo, Redo, Source, Split, Preview, Search, Outline,
    More, Down, Heading, Bold, Italic, Strike, Code, Link, Quote, Bullet,
    Task, Sync, Up, Close, Minus, Plus, Sun, Moon, Image, Pencil, Width
};

struct Appearance {
    static constexpr int minPageWidth = 320, defaultPageWidth = 890, maxPageWidth = 8192;

    QString sourceFamily, bodyFamily;
    int sourceSize = 16, bodySize = 17, lineHeight = 132, pageWidth = defaultPageWidth;
    bool fullWidth = false, lineNumbers = true;
    QColor accent;
    QString background;
    QImage image;
    int opacity = 12, placement = 0;

    static Appearance read(const QSettings &settings);
    bool operator==(const Appearance &) const = default;
    void writePageWidth(QSettings &settings) const;
    void write(QSettings &settings) const;
    bool loadImage(const QString &path);
    void paintImage(QPainter &painter, const QRect &area) const;
    QFont sourceFont(int pixels) const;
    QFont bodyFont(int pixels) const;
};

struct Colors {
    QColor canvas, paper, text, muted, subtle, edge, hover, accent, tint, code, violet, green;
    Appearance look;
    explicit Colors(bool dark = false, const Appearance &appearance = {});
    QPalette palette() const;
    QString styleSheet() const;
};

void configurePlatform();
QIcon appIcon();
QIcon glyph(Glyph symbol, const QColor &color);
QFont uiFont(int pixels);
QFont codeFont(int pixels);

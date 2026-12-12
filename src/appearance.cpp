#include "appearance.h"

#include <QFontDatabase>
#include <QImageReader>
#include <QPainter>
#include <QPainterPath>
#include <QSettings>

void configurePlatform()
{
#ifdef Q_OS_WIN
    // Use the lighter Windows font backend unless the caller selected a QPA plugin.
    if (!qEnvironmentVariableIsSet("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "windows:fontengine=gdi");
#endif
}

Appearance Appearance::read(const QSettings &settings)
{
    Appearance look;
    const auto number = [&](QString key, int fallback, int low, int high) {
        bool ok = false;
        int value = settings.value("appearance/" + key).toInt(&ok);
        return ok ? qBound(low, value, high) : fallback;
    };
    look.sourceFamily = settings.value("appearance/sourceFamily").toString();
    look.bodyFamily = settings.value("appearance/bodyFamily").toString();
    look.sourceSize = number("sourceSize", look.sourceSize, 11, 36);
    look.bodySize = number("bodySize", look.bodySize, 11, 36);
    look.lineHeight = number("lineHeight", look.lineHeight, 100, 220);
    look.pageWidthPercent = number("pageWidthPercent", look.pageWidthPercent, minWidthPercent, 100);
    look.lineNumbers = settings.value("appearance/lineNumbers", true).toBool();
    look.accent = QColor(settings.value("appearance/accent").toString());
    look.opacity = number("opacity", look.opacity, 0, 80);
    look.placement = number("placement", look.placement, 0, 2);
    look.loadImage(settings.value("appearance/background").toString());
    return look;
}

void Appearance::writePageWidth(QSettings &settings) const
{
    if (pageWidthPercent < 100)
        settings.setValue("appearance/previousWidthPercent", pageWidthPercent);
    settings.setValue("appearance/pageWidthPercent", pageWidthPercent);
}

void Appearance::write(QSettings &settings) const
{
    writePageWidth(settings);
    settings.beginGroup("appearance");
    settings.setValue("sourceFamily", sourceFamily);
    settings.setValue("bodyFamily", bodyFamily);
    settings.setValue("sourceSize", sourceSize);
    settings.setValue("bodySize", bodySize);
    settings.setValue("lineHeight", lineHeight);
    settings.setValue("lineNumbers", lineNumbers);
    settings.setValue("accent", accent.isValid() ? accent.name() : QString());
    settings.setValue("background", background);
    settings.setValue("opacity", opacity);
    settings.setValue("placement", placement);
    settings.endGroup();
}

bool Appearance::loadImage(const QString &path)
{
    if (path.isEmpty()) {
        image = {};
        background.clear();
        return true;
    }
    QImageReader reader(path);
    const QSize size = reader.size();
    if (size.isEmpty() || qint64(size.width()) * size.height() > 32000000)
        return false;
    reader.setAutoTransform(true);
    if (size.width() > 1920 || size.height() > 1920)
        reader.setScaledSize(size.scaled(1920, 1920, Qt::KeepAspectRatio));
    auto decoded = reader.read();
    if (decoded.isNull() || decoded.sizeInBytes() > 16 * 1024 * 1024)
        return false;
    image = std::move(decoded);
    background = path;
    return true;
}

void Appearance::paintImage(QPainter &painter, const QRect &area) const
{
    if (image.isNull() || !opacity || area.isEmpty())
        return;
    painter.save();
    painter.setClipRect(area, Qt::IntersectClip);
    painter.setOpacity(opacity / 100.);
    if (placement == 2) {
        painter.fillRect(area, QBrush(image));
    } else {
        const auto size = image.size().scaled(area.size(), placement == 0
            ? Qt::KeepAspectRatioByExpanding : Qt::KeepAspectRatio);
        QRect target(QPoint(), size);
        target.moveCenter(area.center());
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        painter.drawImage(target, image);
    }
    painter.restore();
}

QFont Appearance::sourceFont(int pixels) const
{
    auto font = codeFont(pixels);
    if (!sourceFamily.isEmpty())
        font.setFamily(sourceFamily);
    return font;
}

QFont Appearance::bodyFont(int pixels) const
{
    auto font = uiFont(pixels);
    if (!bodyFamily.isEmpty())
        font.setFamily(bodyFamily);
    return font;
}

Colors::Colors(bool dark, const Appearance &appearance) : look(appearance)
{
    canvas = dark ? "#202124" : "#f3f5f8";
    paper  = dark ? "#292b2f" : "#ffffff";
    text   = dark ? "#f0f2f5" : "#1f2630";
    muted  = dark ? "#bdc3cc" : "#596373";
    subtle = dark ? "#8d97a4" : "#909aaa";
    edge   = dark ? "#404349" : "#e0e4ea";
    hover  = dark ? "#393c42" : "#e7ebf1";
    accent = dark ? "#76caff" : "#0067b8";
    tint   = dark ? "#293e50" : "#e9f3ff";
    code   = dark ? "#212327" : "#f4f6f9";
    violet = dark ? "#cfa6ff" : "#7742a5";
    green  = dark ? "#71d7c9" : "#08756e";
    if (look.accent.isValid()) {
        accent = look.accent;
        // Keep accent text legible even for very pale or very dark choices.
        auto mix = [](QColor a, QColor b, int weight) {
            auto channel = [weight](int x, int y) { return (x * (100 - weight) + y * weight) / 100; };
            return QColor(channel(a.red(), b.red()), channel(a.green(), b.green()), channel(a.blue(), b.blue()));
        };
        while (qAbs(qGray(accent.rgb()) - qGray(paper.rgb())) < 116)
            accent = mix(accent, text, 12);
        tint = mix(paper, accent, dark ? 18 : 10);
    }
}

QPalette Colors::palette() const
{
    QPalette p;
    p.setColor(QPalette::Window, canvas);
    p.setColor(QPalette::Base, paper);
    p.setColor(QPalette::AlternateBase, code);
    p.setColor(QPalette::Button, paper);
    p.setColor(QPalette::ToolTipBase, paper);
    p.setColor(QPalette::PlaceholderText, subtle);
    p.setColor(QPalette::Highlight, look.accent.isValid() ? accent : QColor("#0067b8"));
    p.setColor(QPalette::HighlightedText, look.accent.isValid() && qGray(accent.rgb()) > 150
               ? Qt::black : Qt::white);
    p.setColor(QPalette::Link, accent);
    p.setColor(QPalette::LinkVisited, violet);
    for (auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText, QPalette::ToolTipText}) {
        p.setColor(role, text);
        p.setColor(QPalette::Disabled, role, subtle);
    }
    return p;
}

QString Colors::styleSheet() const
{
    return QStringLiteral(R"(
        QWidget#workspace { background: %1; }
        QFrame#sheet, QFrame#outline { background: %2; border: 1px solid %3; border-radius: 9px; }
        QFrame#rule { background: %3; border: none; }
        QFrame#modes { background: %4; border: 1px solid %3; border-radius: 7px; }
        QToolButton {
            color: %5; border: 1px solid transparent; background: transparent;
            border-radius: 5px; padding: 0 5px;
        }
        QToolButton:hover { background: %4; }
        QToolButton:pressed, QToolButton:checked { background: %6; color: %7; }
        QToolButton:focus { border-color: %7; }
        QToolButton:disabled { color: %8; }
        QToolButton::menu-indicator { image: none; width: 0; }
        QFrame#modes QToolButton:hover { background: %1; }
        QFrame#modes QToolButton:checked { background: %2; color: %7; border-color: %3; }
        QLabel#status, QLabel#empty, QLabel#hint { color: %9; background: transparent; }
        QLabel#widthTitle { color: %5; font-weight: 600; }
        QLabel#widthLabel { color: %7; background: %6; border: 1px solid %7; border-radius: 6px; padding: 4px 10px; }
        QPlainTextEdit, QTextBrowser, QListWidget { border: 0; background: %2; color: %5; }
        QListWidget { outline: none; }
        QListWidget::item { padding: 7px 5px; border-radius: 5px; }
        QListWidget::item:hover { background: %4; }
        QListWidget::item:selected { background: %6; color: %7; }
        QLineEdit {
            padding: 4px 8px; color: %5; background: %2;
            border: 1px solid %3; border-bottom: 2px solid %8; border-radius: 5px;
        }
        QLineEdit:focus { border-bottom-color: %7; }
        QSplitter::handle { background: %3; }
        QSplitter::handle:hover, QSplitter::handle:pressed { background: %7; }
        QScrollBar:vertical { width: 10px; margin: 2px 1px; background: transparent; }
        QScrollBar:horizontal { height: 10px; margin: 1px 2px; background: transparent; }
        QScrollBar::handle { background: %8; border: 2px solid %2; border-radius: 4px; min-height: 32px; min-width: 32px; }
        QScrollBar::handle:hover { background: %9; }
        QScrollBar::sub-line, QScrollBar::add-line, QScrollBar::add-page, QScrollBar::sub-page {
            width: 0; height: 0; background: transparent; border: none;
        }
        QMenu { background: %2; color: %5; border: 1px solid %3; border-radius: 7px; padding: 4px; }
        QMenu::item { padding: 7px 22px; border-radius: 4px; }
        QMenu::item:selected { background: %4; }
        QMenu::item:disabled { color: %8; }
        QMenu::separator { height: 1px; background: %3; margin: 4px 6px; }
        QToolTip { padding: 4px 7px; color: %5; background: %2; border: 1px solid %3; }
    )").arg(canvas.name(), paper.name(), edge.name(), hover.name(), text.name(),
            tint.name(), accent.name(), subtle.name(), muted.name());
}

QFont uiFont(int pixels)
{
    QFont font = QFontDatabase::systemFont(QFontDatabase::GeneralFont);
#ifdef Q_OS_WIN
    font.setFamilies({"Segoe UI", "Microsoft YaHei UI"});
#endif
    font.setPixelSize(pixels);
    return font;
}

QFont codeFont(int pixels)
{
    QFont font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
#ifdef Q_OS_WIN
    font.setFamilies({"Consolas", "Microsoft YaHei UI"});
#endif
    font.setPixelSize(pixels);
    return font;
}

QIcon appIcon()
{
    QIcon result;
    for (const int size : {16, 24, 32, 48, 64, 128, 256}) {
        QPixmap pix(size, size);
        pix.fill(Qt::transparent);
        QPainter p(&pix);
        p.setRenderHint(QPainter::Antialiasing);
        p.scale(size / 32., size / 32.);
        p.setPen(Qt::NoPen);
        QLinearGradient blue(6, 2, 25, 30);
        blue.setColorAt(0, QColor("#22b4f6"));
        blue.setColorAt(0.65, QColor("#0668db"));
        blue.setColorAt(1, QColor("#3547bd"));
        p.setBrush(blue);
        p.drawRoundedRect(QRectF(1, 1, 30, 30), 7, 7);
        p.setBrush(Qt::white);
        p.drawPolygon(QPolygonF{{5, 22}, {5, 10}, {8.5, 10}, {12, 15}, {15.5, 10},
                                {19, 10}, {19, 22}, {15.5, 22}, {15.5, 15.5},
                                {12, 20}, {8.5, 15.5}, {8.5, 22}});
        p.drawPolygon(QPolygonF{{22, 10}, {25, 10}, {25, 17}, {28, 17},
                                {23.5, 22}, {19.5, 17}, {22, 17}});
        p.end();
        result.addPixmap(pix);
    }
    return result;
}

QIcon glyph(Glyph symbol, const QColor &color)
{
    QPixmap pix(48, 48);
    pix.fill(Qt::transparent);
    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(2, 2);
    p.setPen(QPen(color, 1.75, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    const auto line = [&](int x, int y, int a, int b) { p.drawLine(x, y, a, b); };
    const auto path = [&](QPolygonF pts) { p.drawPolyline(pts); };
    const auto box = [&](int x, int y, int w, int h) { p.drawRoundedRect(x, y, w, h, 2, 2); };
    QPainterPath curve;
    switch (symbol) {
    case Glyph::File:
        path({{19, 9}, {19, 21}, {5, 21}, {5, 3}, {13, 3}, {19, 9}, {13, 9}, {13, 3}});
        line(9, 13, 15, 13); line(9, 17, 13, 17); break;
    case Glyph::Open:
        path({{2, 18}, {2, 5}, {9, 5}, {12, 8}, {20, 8}, {20, 11}});
        path({{2, 19}, {5, 11}, {22, 11}, {19, 19}, {2, 19}}); break;
    case Glyph::Save:
        path({{4, 3}, {16, 3}, {21, 8}, {21, 20}, {4, 20}, {4, 3}});
        path({{8, 3}, {8, 9}, {15, 9}, {15, 3}});
        path({{8, 20}, {8, 14}, {17, 14}, {17, 20}}); break;
    case Glyph::Redo:
        p.translate(24, 0); p.scale(-1, 1);
        [[fallthrough]];
    case Glyph::Undo:
        path({{9, 4}, {3, 10}, {9, 16}});
        curve.moveTo(3, 10); curve.lineTo(13, 10); curve.quadTo(21, 10, 21, 19);
        p.drawPath(curve); break;
    case Glyph::Source:
        path({{7, 7}, {2, 12}, {7, 17}}); path({{17, 7}, {22, 12}, {17, 17}});
        line(14, 4, 10, 20); break;
    case Glyph::Split:
        box(2, 4, 20, 16); line(12, 4, 12, 20); break;
    case Glyph::Width:
        line(2, 5, 2, 19); line(22, 5, 22, 19);
        path({{9, 8}, {5, 12}, {9, 16}}); path({{15, 8}, {19, 12}, {15, 16}});
        line(5, 12, 19, 12); break;
    case Glyph::Pencil:
        path({{3, 21}, {4, 16}, {17, 3}, {21, 7}, {8, 20}, {3, 21}});
        line(14, 6, 18, 10); break;
    case Glyph::Preview:
        curve.moveTo(1, 12); curve.cubicTo(7, 2, 17, 2, 23, 12);
        curve.cubicTo(17, 22, 7, 22, 1, 12); p.drawPath(curve);
        p.drawEllipse(QPoint(12, 12), 3, 3); break;
    case Glyph::Search:
        p.drawEllipse(QPoint(10, 10), 7, 7); line(15, 15, 21, 21); break;
    case Glyph::Outline:
        box(2, 3, 20, 18); line(9, 3, 9, 21);
        line(5, 8, 6, 8); line(5, 12, 6, 12); line(5, 16, 6, 16); break;
    case Glyph::More:
        p.setBrush(color);
        for (int i : {4, 12, 20}) p.drawEllipse(QPoint(i, 12), 1, 1);
        break;
    case Glyph::Down: path({{6, 9}, {12, 15}, {18, 9}}); break;
    case Glyph::Up: path({{6, 15}, {12, 9}, {18, 15}}); break;
    case Glyph::Heading:
        line(5, 5, 5, 19); line(17, 5, 17, 19); line(5, 12, 17, 12); break;
    case Glyph::Bold:
        p.setPen(QPen(color, 2.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        curve.moveTo(7, 5); curve.lineTo(13, 5); curve.cubicTo(19, 5, 19, 12, 13, 12);
        curve.lineTo(7, 12); curve.lineTo(14, 12); curve.cubicTo(20, 12, 20, 19, 14, 19);
        curve.lineTo(7, 19); curve.closeSubpath(); p.drawPath(curve); break;
    case Glyph::Italic:
        line(11, 5, 19, 5); line(5, 19, 13, 19); line(15, 5, 9, 19); break;
    case Glyph::Strike:
        curve.moveTo(17, 6); curve.cubicTo(12, 1, 2, 7, 10, 11);
        curve.moveTo(14, 13); curve.cubicTo(22, 17, 12, 23, 6, 18); p.drawPath(curve);
        line(3, 12, 21, 12); break;
    case Glyph::Code:
        path({{8, 6}, {2, 12}, {8, 18}}); path({{16, 6}, {22, 12}, {16, 18}}); break;
    case Glyph::Link:
        p.translate(12, 12); p.rotate(-45);
        curve.moveTo(-3, -4); curve.lineTo(-7, -4); curve.cubicTo(-13, -4, -13, 4, -7, 4);
        curve.lineTo(-3, 4); p.drawPath(curve); p.rotate(180); p.drawPath(curve);
        line(-5, 0, 5, 0); break;
    case Glyph::Quote:
        for (int x : {4, 14}) {
            box(x, 6, 6, 7); curve.moveTo(x + 6, 11); curve.quadTo(x + 6, 18, x + 1, 19);
        }
        p.drawPath(curve); break;
    case Glyph::Bullet:
        for (int y : {5, 12, 19}) { line(9, y, 21, y); line(3, y, 4, y); }
        break;
    case Glyph::Task:
        box(3, 3, 18, 18); path({{7, 12}, {11, 16}, {17, 8}}); break;
    case Glyph::Sync:
        path({{3, 8}, {20, 8}, {16, 4}}); path({{21, 16}, {4, 16}, {8, 20}}); break;
    case Glyph::Close: line(6, 6, 18, 18); line(18, 6, 6, 18); break;
    case Glyph::Plus: line(12, 5, 12, 19); [[fallthrough]];
    case Glyph::Minus: line(5, 12, 19, 12); break;
    case Glyph::Sun:
        p.drawEllipse(QPoint(12, 12), 4, 4);
        p.translate(12, 12);
        for (int i = 0; i < 8; ++i) { line(0, 8, 0, 10); p.rotate(45); }
        break;
    case Glyph::Moon:
        curve.moveTo(10, 3); curve.cubicTo(7, 11, 13, 17, 21, 14);
        curve.cubicTo(17, 27, -3, 16, 10, 3); p.drawPath(curve); break;
    case Glyph::Image:
        box(2, 4, 20, 16); p.drawEllipse(QPoint(8, 9), 2, 2);
        path({{5, 20}, {15, 10}, {22, 17}}); break;
    }
    p.end();
    return QIcon(pix);
}

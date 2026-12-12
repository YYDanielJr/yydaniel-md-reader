#include "preferences.h"

#include <QCheckBox>
#include <QColorDialog>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontComboBox>
#include <QGridLayout>
#include <QImageReader>
#include <QLabel>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QSlider>
#include <QSpinBox>
#include <QToolButton>

namespace {
// Draw the small control glyphs with the current text color. Some Windows
// styles otherwise use nearly black arrows even for a dark custom palette.
template<class Base>
class Picker final : public Base {
protected:
    void paintEvent(QPaintEvent *event) override
    {
        Base::paintEvent(event);
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(this->palette().text().color(), 1.3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.translate(this->width() - 13, this->height() / 2);
        if constexpr (std::is_same_v<Base, QSpinBox>) {
            p.drawLine(-3, -6, 3, -6);
            p.drawLine(0, -9, 0, -3);
            p.drawLine(-3, 6, 3, 6);
        } else {
            p.drawPolyline(QPolygonF{{-4, -2}, {0, 2}, {4, -2}});
        }
    }
};

class Sample final : public QWidget {
public:
    Sample(const Appearance &look, bool dark) : look(look), dark(dark)
    {
        setFixedHeight(120);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        const Colors colors(dark, look);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(colors.edge);
        p.setBrush(colors.paper);
        p.drawRoundedRect(rect().adjusted(0, 0, -1, -1), 8, 8);
        look.paintImage(p, rect().adjusted(2, 2, -2, -2));
        p.setPen(colors.accent);
        auto heading = look.bodyFont(qMin(29, look.bodySize + 5));
        heading.setWeight(QFont::DemiBold);
        p.setFont(heading);
        p.drawText(18, 8, width() - 36, 36, Qt::AlignVCenter, "阅读与写作");
        p.setFont(look.bodyFont(look.bodySize));
        p.setPen(colors.text);
        p.drawText(18, 43, width() - 36, 36, Qt::AlignVCenter, "山间有风，窗前有书。");
        p.setFont(look.sourceFont(look.sourceSize));
        p.setPen(colors.green);
        p.drawText(18, 78, width() - 36, 36, Qt::AlignVCenter, "# Hello, Markdown!");
    }

private:
    const Appearance &look;
    bool dark;
};

QString preferencesStyle(const Colors &colors)
{
    return QString(R"(
        QDialog { background: %1; }
        QLabel, QCheckBox { color: %2; }
        QPushButton, QComboBox, QSpinBox {
            background: %3; color: %2; border: 1px solid %4; border-radius: 5px;
            padding: 4px 8px; min-height: 21px;
        }
        QPushButton:hover { background: %5; }
        QComboBox::drop-down { border: 0; width: 25px; }
        QComboBox::down-arrow, QSpinBox::up-arrow, QSpinBox::down-arrow { image: none; width: 0; }
        QSpinBox::up-button, QSpinBox::down-button { width: 24px; border: none; }
        QSpinBox::up-button:hover, QSpinBox::down-button:hover { background: %5; }
        QSlider::groove:horizontal { height: 4px; border-radius: 2px; background: %4; }
        QSlider::sub-page:horizontal { background: %6; border-radius: 2px; }
        QSlider::handle:horizontal { width: 12px; margin: -6px 0; border: 2px solid %3; border-radius: 8px; background: %6; }
        QSlider::handle:horizontal:disabled, QSlider::sub-page:horizontal:disabled { background: %7; }
        QPushButton:focus, QComboBox:focus, QSpinBox:focus { border-color: %6; }
        QPushButton:disabled, QLabel:disabled, QSpinBox:disabled { color: %7; }
        QPushButton#apply { background: %6; color: %3; padding: 4px 20px; }
        QPushButton#apply:hover { background: %2; }
        QComboBox QAbstractItemView { color: %2; background: %3; selection-background-color: %5; selection-color: %2; }
    )").arg(colors.canvas.name(), colors.text.name(), colors.paper.name(), colors.edge.name(),
            colors.hover.name(), colors.accent.name(), colors.subtle.name());
}
}

int Preferences::choosePageWidth(const Colors &colors, QWidget *parent)
{
    QDialog dialog(parent);
    dialog.setWindowTitle("预览宽度");
    dialog.setWindowFlag(Qt::WindowContextHelpButtonHint, false);
    dialog.setStyleSheet(preferencesStyle(colors));
    auto layout = new QGridLayout(&dialog);
    layout->setContentsMargins(20, 18, 20, 18);
    layout->setSpacing(14);
    auto label = new QLabel(QString("宽度（%1 到 %2 像素）")
                            .arg(Appearance::minPageWidth).arg(Appearance::maxPageWidth));
    auto input = new Picker<QSpinBox>;
    input->setAccessibleName("预览宽度");
    input->setRange(Appearance::minPageWidth, Appearance::maxPageWidth);
    input->setSuffix(" px");
    input->setValue(colors.look.pageWidth);
    input->setMinimumWidth(110);
    input->selectAll();
    label->setBuddy(input);
    layout->addWidget(label, 0, 0, 1, 2);
    layout->addWidget(input, 0, 2);
    auto cancel = new QPushButton("取消");
    auto apply = new QPushButton("确定");
    cancel->setMinimumWidth(80);
    apply->setObjectName("apply");
    apply->setDefault(true);
    layout->setColumnStretch(0, 1);
    layout->addWidget(cancel, 1, 1);
    layout->addWidget(apply, 1, 2);
    connect(cancel, &QPushButton::clicked, &dialog, &QDialog::reject);
    connect(apply, &QPushButton::clicked, &dialog, &QDialog::accept);
    return dialog.exec() == QDialog::Accepted ? input->value() : 0;
}

Preferences::Preferences(const Colors &colors, QWidget *parent)
    : QDialog(parent), draft(colors.look)
{
    setWindowTitle("个性化");
    setMinimumWidth(514);
    setWindowFlag(Qt::WindowContextHelpButtonHint, false);
    const bool dark = colors.paper.lightness() < 128;
    setStyleSheet(preferencesStyle(colors));
    auto layout = new QVBoxLayout(this);
    layout->setContentsMargins(22, 20, 22, 18);
    layout->setSpacing(15);
    auto sample = new Sample(draft, dark);
    layout->addWidget(sample);

    auto grid = new QGridLayout;
    layout->addLayout(grid);
    grid->setHorizontalSpacing(12);
    grid->setVerticalSpacing(11);
    grid->setColumnStretch(1, 1);
    const auto label = [grid](int row, const QString &text, QWidget *target) {
        auto field = new QLabel(text);
        field->setBuddy(target);
        target->setAccessibleName(text);
        grid->addWidget(field, row, 0);
    };
    const auto spin = [this, sample](const QString &key, int low, int high, int &value,
                                     const QString &unit = " px") {
        auto input = new Picker<QSpinBox>;
        input->setObjectName(key);
        input->setRange(low, high);
        input->setSuffix(unit);
        input->setMinimumWidth(100);
        connect(input, &QSpinBox::valueChanged, this, [sample, &value](int n) {
            value = n;
            sample->update();
        });
        return input;
    };
    const auto fontField = [&](int row, const QString &title, QString &family, QSpinBox *size) {
        auto fonts = new Picker<QFontComboBox>;
        fonts->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        fonts->setMinimumContentsLength(14);
        label(row, title, fonts);
        size->setAccessibleName(title + "大小");
        grid->addWidget(fonts, row, 1, 1, 2);
        grid->addWidget(size, row, 3);
        connect(fonts, &QFontComboBox::currentFontChanged, this, [sample, &family](const QFont &font) {
            family = font.family();
            sample->update();
        });
        return fonts;
    };
    auto bodySize = spin("bodySize", 11, 36, draft.bodySize);
    auto sourceSize = spin("sourceSize", 11, 36, draft.sourceSize);
    auto body = fontField(0, "正文字体", draft.bodyFamily, bodySize);
    auto source = fontField(1, "源码字体", draft.sourceFamily, sourceSize);
    auto height = spin("lineHeight", 100, 220, draft.lineHeight, "%");
    auto width = spin("pageWidth", Appearance::minPageWidth, Appearance::maxPageWidth, draft.pageWidth);
    width->setSingleStep(20);
    label(2, "正文行高", height);
    grid->addWidget(height, 2, 1);
    grid->addWidget(new QLabel("预览宽度"), 2, 2);
    grid->addWidget(width, 2, 3);
    width->setAccessibleName("预览宽度");
    auto numbers = new QCheckBox("显示源码行号");
    grid->addWidget(numbers, 3, 1);
    connect(numbers, &QCheckBox::toggled, this, [this](bool on) { draft.lineNumbers = on; });
    auto full = new QCheckBox("铺满窗口");
    full->setObjectName("fullWidth");
    grid->addWidget(full, 3, 2, 1, 2);
    connect(full, &QCheckBox::toggled, this, [this, width](bool on) {
        draft.fullWidth = on;
        width->setDisabled(on);
    });

    auto accents = new QHBoxLayout;
    accents->setSpacing(7);
    auto custom = new QPushButton;
    custom->setToolTip("自定义颜色");
    custom->setMinimumWidth(100);
    label(4, "主题色", custom);
    grid->addLayout(accents, 4, 1, 1, 2);
    grid->addWidget(custom, 4, 3);
    const auto updateAccent = [this, custom, sample, accents, dark] {
        custom->setText(draft.accent.isValid() ? draft.accent.name().toUpper() : "自定义…");
        for (int i = 0; i < accents->count(); ++i) {
            if (auto b = qobject_cast<QToolButton *>(accents->itemAt(i)->widget())) {
                const auto value = b->property("color").value<QColor>();
                const QColor fill = value.isValid() ? value : Colors(dark).accent;
                const bool selected = value == draft.accent;
                b->setChecked(selected);
                b->setText(selected ? QStringLiteral("✓") : QString());
                b->setStyleSheet(QString("QToolButton { background: %1; color: %2; border-radius: 14px;"
                                         " padding: 0; font-weight: bold; } QToolButton:hover, QToolButton:focus { border: 2px solid %2; }")
                                     .arg(fill.name(), qGray(fill.rgb()) > 150 ? "black" : "white"));
            }
        }
        sample->update();
    };
    for (const auto &entry : QList<QPair<QString, QColor>>{{"默认", {}}, {"青绿", "#008477"},
             {"靛蓝", "#5659c9"}, {"紫罗兰", "#9550b8"}, {"玫红", "#c03466"}, {"琥珀", "#c56812"}}) {
        auto swatch = new QToolButton;
        swatch->setProperty("color", entry.second);
        swatch->setToolTip(entry.first);
        swatch->setAccessibleName(entry.first);
        swatch->setCheckable(true);
        swatch->setFixedSize(28, 28);
        connect(swatch, &QToolButton::clicked, this, [this, updateAccent, color = entry.second] {
            draft.accent = color;
            updateAccent();
        });
        accents->addWidget(swatch);
    }
    accents->addStretch();
    connect(custom, &QPushButton::clicked, this, [this, updateAccent, dark] {
        const auto color = QColorDialog::getColor(draft.accent.isValid() ? draft.accent : Colors(dark).accent,
                                                   this, "主题色");
        if (color.isValid()) {
            draft.accent = color;
            updateAccent();
        }
    });

    auto file = new QPushButton;
    file->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    auto remove = new QPushButton("移除");
    label(5, "背景图", file);
    grid->addWidget(file, 5, 1, 1, 2);
    grid->addWidget(remove, 5, 3);
    auto opacity = new QSlider(Qt::Horizontal);
    opacity->setRange(0, 80);
    auto percent = new QLabel;
    percent->setMinimumWidth(38);
    auto placement = new Picker<QComboBox>;
    placement->addItems({"填充", "适应", "平铺"});
    placement->setAccessibleName("图片布局");
    label(6, "不透明度", opacity);
    grid->addWidget(opacity, 6, 1);
    grid->addWidget(percent, 6, 2);
    grid->addWidget(placement, 6, 3);
    const auto updateImage = [=, this] {
        bool enabled = !draft.image.isNull();
        file->setText(enabled ? file->fontMetrics().elidedText(QFileInfo(draft.background).fileName(),
                                                              Qt::ElideMiddle, 210).replace("&", "&&")
                              : "选择图片…");
        file->setToolTip(draft.background);
        remove->setEnabled(enabled);
        opacity->setEnabled(enabled);
        placement->setEnabled(enabled);
        percent->setEnabled(enabled);
        percent->setText(QString::number(draft.opacity) + "%");
        sample->update();
    };
    connect(file, &QPushButton::clicked, this, [this, updateImage] {
        QStringList patterns;
        const auto supported = QImageReader::supportedImageFormats();
        for (const auto format : {"jpg", "jpeg", "png", "bmp", "webp", "gif"}) {
            if (supported.contains(format))
                patterns.append("*." + QString::fromLatin1(format));
        }
        const auto path = QFileDialog::getOpenFileName(this, "选择背景图", draft.background,
                                                        "图片 (" + patterns.join(' ') + ")");
        if (path.isEmpty())
            return;
        if (draft.loadImage(path))
            updateImage();
        else
            QMessageBox::warning(this, "背景图", "无法读取图片，请选择较小的本地图片。");
    });
    connect(remove, &QPushButton::clicked, this, [this, updateImage] {
        draft.loadImage({});
        updateImage();
    });
    connect(opacity, &QSlider::valueChanged, this, [this, percent, sample](int n) {
        draft.opacity = n;
        percent->setText(QString::number(n) + "%");
        sample->update();
    });
    connect(placement, &QComboBox::currentIndexChanged, this, [this, sample](int i) {
        draft.placement = i;
        sample->update();
    });
    auto actions = new QHBoxLayout;
    auto reset = new QPushButton("恢复默认");
    auto cancel = new QPushButton("取消");
    auto apply = new QPushButton("确定");
    apply->setObjectName("apply");
    apply->setDefault(true);
    actions->addWidget(reset);
    actions->addStretch();
    actions->addWidget(cancel);
    actions->addWidget(apply);
    layout->addLayout(actions);
    const auto populate = [=, this] {
        QSignalBlocker blockBody(body), blockSource(source);
        body->setCurrentFont(draft.bodyFont(draft.bodySize));
        source->setCurrentFont(draft.sourceFont(draft.sourceSize));
        bodySize->setValue(draft.bodySize);
        sourceSize->setValue(draft.sourceSize);
        height->setValue(draft.lineHeight);
        width->setValue(draft.pageWidth);
        full->setChecked(draft.fullWidth);
        opacity->setValue(draft.opacity);
        placement->setCurrentIndex(draft.placement);
        numbers->setChecked(draft.lineNumbers);
        updateAccent();
        updateImage();
    };
    populate();
    connect(reset, &QPushButton::clicked, this, [this, populate] {
        draft = {};
        populate();
    });
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(apply, &QPushButton::clicked, this, &QDialog::accept);
}

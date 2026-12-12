#include "mainwindow.h"

#include "editor.h"
#include "liveedit.h"
#include "preferences.h"
#include "preview.h"

#include <QActionGroup>
#include <QApplication>
#include <QButtonGroup>
#include <QCloseEvent>
#include <QDir>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QInputMethod>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QPainter>
#include <QPushButton>
#include <QScreen>
#include <QScopedValueRollback>
#include <QScrollBar>
#include <QShortcut>
#include <QSplitter>
#include <QStyleHints>
#include <QTextBlock>
#include <QToolButton>
#include <QWidgetAction>

namespace {
class PaperSplitter final : public QSplitter {
public:
    Appearance look;
protected:
    void paintEvent(QPaintEvent *event) override
    {
        QSplitter::paintEvent(event);
        if (!look.image.isNull()) {
            QPainter painter(this);
            look.paintImage(painter, rect());
        }
    }
};

const QString filters = QStringLiteral("Markdown (*.md *.markdown *.mdown *.mkd);;文本 (*.txt);;所有文件 (*)");

QHBoxLayout *rowIn(QWidget *parent, int spacing = 2)
{
    auto row = new QHBoxLayout(parent);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(spacing);
    return row;
}

QToolButton *button(QHBoxLayout *row, Glyph symbol, const QString &tip,
                    const QKeySequence &shortcut = {})
{
    auto b = new QToolButton;
    b->setProperty("glyph", int(symbol));
    b->setAccessibleName(tip);
    b->setToolTip(shortcut.isEmpty() ? tip : tip + "  " + shortcut.toString(QKeySequence::NativeText));
    b->setIconSize(QSize(19, 19));
    b->setFixedSize(34, 32);
    b->setFocusPolicy(Qt::TabFocus);
    b->setAutoRaise(true);
    row->addWidget(b);
    b->setShortcut(shortcut);
    return b;
}

void menuButton(QToolButton *b, QMenu *menu)
{
    b->setMenu(menu);
    b->setPopupMode(QToolButton::InstantPopup);
}

void separator(QHBoxLayout *row)
{
    auto rule = new QFrame;
    rule->setObjectName("rule");
    rule->setFixedSize(1, 18);
    row->addSpacing(6);
    row->addWidget(rule);
    row->addSpacing(6);
}

QLabel *status(QHBoxLayout *row)
{
    auto label = new QLabel;
    label->setObjectName("status");
    label->setFont(uiFont(13));
    label->setTextFormat(Qt::PlainText);
    row->addWidget(label);
    return label;
}

double fraction(QScrollBar *bar)
{
    return bar->maximum() == 0 ? 0.0 : double(bar->value()) / bar->maximum();
}
}

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent)
{
    setAcceptDrops(true);
    setFont(uiFont(14));
    setMinimumSize(780, 440);
    resize(QSize(1160, 780).boundedTo(screen()->availableGeometry().size() * 0.92));
    restoreGeometry(settings.value("geometry").toByteArray());
    zoom = qBound(60, settings.value("zoom", 100).toInt(), 200);
    colors.look = Appearance::read(settings);
    buildWindow();
    timer.setSingleShot(true);
    connect(&timer, &QTimer::timeout, this, &MainWindow::refresh);
    connect(editor->document(), &QTextDocument::contentsChange, this, [this](int, int removed, int added) {
        if (live->mirroring()) {
            outlineDirty = true;
            if (dirty)
                scheduleRefresh();
            else if (!outline->isHidden())
                timer.start(260);
            updateStatus();
            return;
        }
        if (removed || added)
            scheduleRefresh();
    });
    connect(live, &LiveEdit::syntaxChanged, this, &MainWindow::scheduleRefresh);
    connect(live, &LiveEdit::editExpression, this, &MainWindow::editExpression);
    connect(preview, &Preview::compositionFinished, this, [this] {
        if (dirty || (!outline->isHidden() && outlineDirty))
            timer.start(160);
    });
    connect(live, &LiveEdit::rebuild, this, [this] {
        dirty = true;
        refresh();
        preview->ensureCursorVisible();
    });
    connect(live, &LiveEdit::historyRequested, this, &MainWindow::history);
    hintTimer.setSingleShot(true);
    connect(&hintTimer, &QTimer::timeout, this, &MainWindow::updateEditHint);
    connect(live, &LiveEdit::protectedText, this, &MainWindow::showProtectedHint);
    connect(preview, &Preview::cursorPositionChanged, this, &MainWindow::updateEditHint);
    connect(editor, &Editor::cursorPositionChanged, this, &MainWindow::updateStatus);
    connect(editor, &Editor::modificationChanged, this, &MainWindow::updateTitle);
    connect(editor, &Editor::undoAvailable, undoButton, &QToolButton::setEnabled);
    connect(editor, &Editor::redoAvailable, redoButton, &QToolButton::setEnabled);
    connect(editor->verticalScrollBar(), &QScrollBar::valueChanged, this, [this] { syncScroll(true); });
    connect(preview->verticalScrollBar(), &QScrollBar::valueChanged, this, [this] { syncScroll(false); });
    connect(preview, &Preview::openRequested, this, &MainWindow::openFile, Qt::QueuedConnection);
    connect(preview, &Preview::graphicsReady, this, [this] { syncScroll(true); });
    connect(qApp->styleHints(), &QStyleHints::colorSchemeChanged, this, &MainWindow::applyAppearance);
    for (auto *view : {editor->viewport(), preview->viewport()})
        view->installEventFilter(this);
    applyAppearance();
    setMode(Mode(qBound(0, settings.value("mode", int(Split)).toInt(), int(Visual))));
    editor->document()->setModified(false);
    updateTitle();
}

void MainWindow::showEvent(QShowEvent *event)
{
    QMainWindow::showEvent(event);
    // Older versions saved a pixel limit. Convert once after restoring the
    // window layout, using the entire reading area even if split mode is open.
    if (settings.contains("appearance/pageWidthPercent")
        || (!settings.contains("appearance/pageWidth") && !settings.contains("appearance/fullWidth")))
        return;
    const int oldWidth = settings.value("appearance/pageWidth").toInt();
    int percent = Appearance::defaultWidthPercent;
    if (oldWidth >= 320 && oldWidth <= 8192 && oldWidth != 890 && splitter->width() > 0)
        percent = qBound(Appearance::minWidthPercent, qRound(100.0 * oldWidth / splitter->width()), 100);
    if (settings.value("appearance/fullWidth").toBool()) {
        if (percent < 100)
            settings.setValue("appearance/previousWidthPercent", percent);
        percent = 100;
    }
    if (percent == colors.look.pageWidthPercent)
        colors.look.writePageWidth(settings);
    else
        setPageWidth(percent);
}

void MainWindow::buildWindow()
{
    auto surface = new QWidget;
    surface->setObjectName("workspace");
    setCentralWidget(surface);
    auto column = new QVBoxLayout(surface);
    column->setContentsMargins(12, 8, 12, 3);
    column->setSpacing(0);

    editor = new Editor;
    preview = new Preview;
    live = new LiveEdit(editor, preview);
    auto top = new QHBoxLayout;
    column->addLayout(top);
    buildCommands(top);
    column->addSpacing(9);
    findBar = new QWidget;
    buildSearch(rowIn(findBar));
    column->addWidget(findBar);
    findBar->hide();

    auto body = new QHBoxLayout;
    body->setSpacing(9);
    column->addLayout(body, 1);
    auto rail = new QFrame;
    rail->setObjectName("outline");
    rail->setFixedWidth(202);
    auto railLayout = new QVBoxLayout(rail);
    railLayout->setContentsMargins(9, 12, 9, 9);
    auto title = new QLabel(QStringLiteral("  大纲"));
    QFont heavy = uiFont(15);
    heavy.setWeight(QFont::DemiBold);
    title->setFont(heavy);
    railLayout->addWidget(title);
    empty = new QLabel(QStringLiteral("  暂无标题"));
    empty->setObjectName("empty");
    railLayout->addWidget(empty);
    headings = new QListWidget;
    headings->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    headings->setUniformItemSizes(true);
    connect(headings, &QListWidget::currentRowChanged, this, &MainWindow::jumpToHeading);
    railLayout->addWidget(headings, 1);
    outline = rail;
    body->addWidget(outline);
    outline->hide();

    auto sheet = new QFrame;
    sheet->setObjectName("sheet");
    body->addWidget(sheet, 1);
    auto paper = new QVBoxLayout(sheet);
    paper->setContentsMargins(2, 2, 2, 7);
    paper->setSpacing(0);
    formatBar = new QWidget;
    auto ribbon = new QVBoxLayout(formatBar);
    ribbon->setContentsMargins(0, 4, 0, 0);
    ribbon->setSpacing(4);
    auto tools = new QHBoxLayout;
    tools->setContentsMargins(9, 0, 9, 0);
    tools->setSpacing(2);
    buildFormatBar(tools);
    formatBar->installEventFilter(this);
    ribbon->addLayout(tools);
    auto rule = new QFrame;
    rule->setObjectName("rule");
    rule->setFixedHeight(1);
    ribbon->addWidget(rule);
    paper->addWidget(formatBar);

    splitter = new PaperSplitter;
    splitter->setChildrenCollapsible(false);
    splitter->setHandleWidth(1);
    splitter->addWidget(editor);
    splitter->addWidget(preview);
    splitter->setSizes({550, 550});
    splitter->restoreState(settings.value("splitter").toByteArray());
    paper->addWidget(splitter, 1);
    auto bottom = new QHBoxLayout;
    column->addLayout(bottom);
    buildStatus(bottom);
}

void MainWindow::buildCommands(QHBoxLayout *row)
{
    auto left = new QHBoxLayout;
    left->setSpacing(3);
    row->addLayout(left, 1);
    outlineButton = button(left, Glyph::Outline, "大纲", QKeySequence("Ctrl+Shift+O"));
    outlineButton->setCheckable(true);
    connect(outlineButton, &QToolButton::toggled, this, [this](bool show) {
        outline->setVisible(show);
        if (show)
            updateOutline();
    });

    auto files = button(left, Glyph::Down, "文件");
    files->setText("文件");
    files->setLayoutDirection(Qt::RightToLeft);
    files->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    files->setIconSize({14, 14});
    files->setFixedWidth(67);
    auto menu = new QMenu(files);
    menu->setLayoutDirection(Qt::LeftToRight);
    menuButton(files, menu);
    const auto add = [this, menu](const QString &label, const QKeySequence &key, auto fn) {
        auto action = menu->addAction(label, key, this, fn);
        addAction(action);
    };
    add("新建", QKeySequence::New, [this] { newDocument(); });
    add("打开…", QKeySequence::Open, [this] { chooseFile(); });
    recent = menu->addMenu("最近打开");
    connect(menu, &QMenu::aboutToShow, this, [this] {
        recent->clear();
        const auto paths = settings.value("recent").toStringList();
        recent->setEnabled(!paths.isEmpty());
        for (auto path : paths) {
            auto action = recent->addAction(QDir::toNativeSeparators(path).replace("&", "&&"));
            connect(action, &QAction::triggered, this, [this, path] { openFile(path); });
        }
        recent->addSeparator();
        recent->addAction("清空记录", this, [this] { settings.remove("recent"); });
    });
    menu->addSeparator();
    add("保存", QKeySequence::Save, [this] { save(false); });
    add("另存为…", QKeySequence("Ctrl+Shift+S"), [this] { save(true); });
    menu->addSeparator();
    add("关闭窗口", QKeySequence("Ctrl+W"), [this] { close(); });
    connect(button(left, Glyph::Open, "打开  Ctrl+O"), &QToolButton::clicked, this, &MainWindow::chooseFile);
    connect(button(left, Glyph::Save, "保存  Ctrl+S"), &QToolButton::clicked, this, [this] { save(false); });
    left->addStretch();

    auto segment = new QFrame;
    segment->setObjectName("modes");
    auto choices = rowIn(segment, 1);
    choices->setContentsMargins(3, 3, 3, 3);
    modes = new QButtonGroup(this);
    const auto modeButton = [&](Mode id, Glyph icon, const QString &name) {
        auto b = button(choices, icon, name);
        b->setCheckable(true);
        b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        b->setText(name);
        b->setFixedSize(id == Visual ? 106 : 80, 30);
        b->setIconSize(QSize(18, 18));
        const QKeySequence key("Ctrl+" + QString::number(id + 1));
        b->setShortcut(key);
        b->setToolTip(name + "  " + key.toString());
        modes->addButton(b, id);
    };
    modeButton(Source, Glyph::Source, "源码");
    modeButton(Split, Glyph::Split, "并排");
    modeButton(Read, Glyph::Preview, "预览");
    modeButton(Visual, Glyph::Pencil, "即时编辑");
    connect(modes, &QButtonGroup::idClicked, this, [this](int id) { setMode(Mode(id)); });
    row->addWidget(segment);

    auto right = new QHBoxLayout;
    right->setSpacing(3);
    row->addLayout(right, 1);
    right->addStretch();
    buildWidthMenu(right);
    connect(button(right, Glyph::Search, "查找", QKeySequence::Find), &QToolButton::clicked,
            this, [this] { toggleSearch(true); });
    auto theme = button(right, Glyph::Sun, "外观");
    theme->setObjectName("theme");
    auto themes = new QMenu(theme);
    menuButton(theme, themes);
    auto group = new QActionGroup(themes);
    const QStringList names = {"跟随系统", "浅色", "深色"};
    for (int i = 0; i < names.size(); ++i) {
        auto action = themes->addAction(names[i]);
        group->addAction(action);
        action->setCheckable(true);
        action->setChecked(settings.value("theme", 0).toInt() == i);
        connect(action, &QAction::triggered, this, [this, i] {
            settings.setValue("theme", i);
            applyAppearance();
        });
    }
    themes->addSeparator();
    auto customize = themes->addAction("个性化…", QKeySequence("Ctrl+,"), this, [this] {
        Preferences dialog(colors, this);
        if (dialog.exec() != QDialog::Accepted)
            return;
        const auto next = dialog.appearance();
        auto resized = colors.look;
        resized.pageWidthPercent = next.pageWidthPercent;
        if (resized == next) {
            setPageWidth(next.pageWidthPercent);
            return;
        }
        colors.look = next;
        colors.look.write(settings);
        applyAppearance();
    });
    addAction(customize);
    auto more = button(right, Glyph::More, "更多");
    auto extra = new QMenu(more);
    menuButton(more, extra);
    extra->addAction("打开示例", this, [this] { newDocument(":/example.md"); });
    extra->addAction("即时编辑示例", this, [this] { newDocument(":/editing.md"); });
    extra->addAction("公式与图表示例", this, [this] { newDocument(":/graphics.md"); });
    extra->addAction("关于 YY Markdown阅读器", this, [this] {
        QMessageBox::about(this, "关于 YY Markdown阅读器", "YY Markdown Reader  " INKPAGE_VERSION "\nYY Markdown阅读器\n\nQt " QT_VERSION_STR);
    });
}

void MainWindow::buildWidthMenu(QHBoxLayout *row)
{
    widthButton = button(row, Glyph::Width, "预览宽度");
    widthButton->setObjectName("previewWidth");
    widthButton->setToolTip("预览宽度\n拖动正文两侧可调整宽度");
    auto menu = new QMenu(widthButton);
    menuButton(widthButton, menu);
    auto panel = new QWidget;
    auto layout = new QVBoxLayout(panel);
    layout->setContentsMargins(12, 8, 12, 8);
    layout->setSpacing(6);
    auto title = new QLabel("预览宽度");
    title->setObjectName("widthTitle");
    auto control = new PageWidthControl;
    title->setBuddy(control);
    layout->addWidget(title);
    layout->addWidget(control);
    auto field = new QWidgetAction(menu);
    field->setDefaultWidget(panel);
    menu->addAction(field);
    menu->addSeparator();
    const auto preset = [this, menu](const QString &name, int percent) {
        auto action = menu->addAction(name + "\t" + QString::number(percent) + "%");
        action->setCheckable(true);
        action->setData(percent);
        connect(action, &QAction::triggered, this, [this, percent] {
            if (percent == 100 && colors.look.pageWidthPercent == 100)
                setPageWidth(settings.value("appearance/previousWidthPercent", Appearance::defaultWidthPercent).toInt());
            else
                setPageWidth(percent);
        });
    };
    preset("窄幅", 60);
    preset("默认", Appearance::defaultWidthPercent);
    preset("宽幅", 90);
    preset("铺满窗口", 100);
    const auto updateChecks = [menu](int percent) {
        for (auto action : menu->actions())
            if (action->isCheckable())
                action->setChecked(action->data().toInt() == percent);
    };
    connect(menu, &QMenu::aboutToShow, this, [this, control, updateChecks] {
        control->setTheme(colors);
        control->setValue(colors.look.pageWidthPercent);
        updateChecks(colors.look.pageWidthPercent);
    });
    connect(control, &PageWidthControl::dragging, preview, &Preview::showWidthGuide);
    connect(control, &PageWidthControl::valueChanged, this, [this, updateChecks](int percent) {
        setPageWidth(percent);
        updateChecks(percent);
    });
    connect(menu, &QMenu::aboutToHide, preview, &Preview::hideWidthGuide);
    connect(preview, &Preview::pageWidthRequested, this, &MainWindow::setPageWidth);
}

void MainWindow::setPageWidth(int percent)
{
    preview->hideWidthGuide();
    percent = qBound(Appearance::minWidthPercent, percent, 100);
    auto &look = colors.look;
    if (look.pageWidthPercent == percent)
        return;
    look.pageWidthPercent = percent;
    look.writePageWidth(settings);
    if (mode == Source)
        return;
    live->finishCell();
    // Reflow the existing preview without scrolling the source pane in response.
    const QScopedValueRollback<bool> guard(updating, true);
    preview->setPageWidth(percent);
}

void MainWindow::buildFormatBar(QHBoxLayout *row)
{
    undoButton = button(row, Glyph::Undo, "撤销  Ctrl+Z");
    redoButton = button(row, Glyph::Redo, "重做  Ctrl+Y");
    undoButton->setEnabled(false);
    redoButton->setEnabled(false);
    connect(undoButton, &QToolButton::clicked, this, [this] { history(false); });
    connect(redoButton, &QToolButton::clicked, this, [this] { history(true); });
    separator(row);
    auto heading = button(row, Glyph::Heading, "标题");
    auto menu = new QMenu(heading);
    menuButton(heading, menu);
    for (int i = 0; i <= 6; ++i) {
        menu->addAction(i == 0 ? "正文" : QString("标题 %1").arg(i), this, [this, i] {
            formatText([&] { editor->prefixLines(i == 0 ? QString() : QString(i, '#') + ' ', true); });
        });
    }
    const auto inlineButton = [&](Glyph icon, const QString &label, const QString &left,
                                  const QString &right, const QKeySequence &key) {
        connect(button(row, icon, label, key), &QToolButton::clicked, this,
                [this, left, right, label] {
                    if (mode == Visual && live->formatSelection(left, right))
                        return;
                    formatText([&] { editor->wrap(left, right, label); }, true);
                });
    };
    inlineButton(Glyph::Bold, "加粗", "**", "**", QKeySequence::Bold);
    inlineButton(Glyph::Italic, "斜体", "*", "*", QKeySequence::Italic);
    inlineButton(Glyph::Strike, "删除线", "~~", "~~", QKeySequence("Ctrl+Shift+X"));
    inlineButton(Glyph::Code, "行内代码", "\x60", "\x60", QKeySequence("Ctrl+E"));
    separator(row);
    const auto prefixButton = [&](Glyph icon, const QString &label, const QString &prefix) {
        connect(button(row, icon, label), &QToolButton::clicked, this,
                [this, prefix] { formatText([&] { editor->prefixLines(prefix); }); });
    };
    prefixButton(Glyph::Quote, "引用", "> ");
    prefixButton(Glyph::Bullet, "列表", "- ");
    prefixButton(Glyph::Task, "任务列表", "- [ ] ");
    separator(row);
    inlineButton(Glyph::Link, "链接", "[", "](https://)", QKeySequence("Ctrl+K"));
    connect(button(row, Glyph::Image, "插入图片"), &QToolButton::clicked, this, [this] {
        if (file.path.isEmpty() && !save(true))
            return;
        const auto folder = QFileInfo(file.path).absoluteDir();
        const auto path = QFileDialog::getOpenFileName(this, "插入图片", folder.path(),
                                                       "图片 (*.png *.jpg *.jpeg *.bmp *.gif)");
        if (path.isEmpty())
            return;
        const auto relative = folder.relativeFilePath(path);
        if (relative.startsWith("../") || QDir::isAbsolutePath(relative)) {
            QMessageBox::information(this, "插入图片", "请选择文档目录或子目录中的图片。");
            return;
        }
        const auto encoded = QString::fromLatin1(QUrl::toPercentEncoding(relative, "/"));
        formatText([&] { editor->wrap("![", "](" + encoded + ")", QFileInfo(path).baseName()); });
    });
    row->addStretch();
    editHint = status(row);
    editHint->setMinimumWidth(0);
    editHint->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    row->setStretchFactor(editHint, 4);
    editHint->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    sync = button(row, Glyph::Sync, "同步滚动");
    sync->setCheckable(true);
    sync->setChecked(settings.value("sync", true).toBool());
    sync->setText("同步滚动");
    sync->setFont(uiFont(13));
    sync->setIconSize({17, 17});
    sync->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    sync->setFixedSize(98, 29);
    connect(sync, &QToolButton::toggled, this, [this] { syncScroll(true); });
}

void MainWindow::editExpression(int index, const QString &body)
{
    // Look up the occurrence again because typing before an image shifts its
    // source offsets. Identical formulas can share a bitmap but not a range.
    if (dirty) {
        refresh();
        return;
    }
    const auto parsed = extractExpressions(editor->source());
    if (index < 0 || index >= parsed.expressions.size() || parsed.expressions.at(index).body != body)
        return;
    const auto &item = parsed.expressions.at(index);
    const bool diagram = item.kind == ExpressionKind::Mermaid;
    QDialog dialog(this);
    dialog.setWindowTitle(diagram ? "编辑 Mermaid" : "编辑公式");
    dialog.resize(560, diagram ? 350 : 220);
    auto layout = new QVBoxLayout(&dialog);
    auto input = new QPlainTextEdit(body);
    input->setStyleSheet(QString("background: %1; border: 1px solid %2; border-radius: 5px; padding: 6px;")
                         .arg(colors.paper.name(), colors.edge.name()));
    input->setFont(colors.look.sourceFont(colors.look.sourceSize));
    input->selectAll();
    layout->addWidget(input);
    auto buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    auto ok = buttons->button(QDialogButtonBox::Ok);
    ok->setText("确定");
    buttons->button(QDialogButtonBox::Cancel)->setText("取消");
    connect(input, &QPlainTextEdit::textChanged, &dialog, [=] {
        const auto text = input->toPlainText();
        ok->setEnabled(!text.trimmed().isEmpty()
                       && (item.kind != ExpressionKind::Inline || !text.contains('\n')));
    });
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    if (dialog.exec() != QDialog::Accepted)
        return;
    auto replacement = input->document()->toRawText().replace(QChar::ParagraphSeparator, '\n');
    if (replacement == body)
        return;
    QTextCursor cursor(editor->document());
    cursor.setPosition(item.bodyStart);
    cursor.setPosition(item.bodyStart + body.size(), QTextCursor::KeepAnchor);
    cursor.insertText(replacement);
    editor->setTextCursor(cursor);
    refresh();
}

void MainWindow::history(bool redo)
{
    live->finishCell();
    if (redo)
        editor->redo();
    else
        editor->undo();
    if (mode == Visual) {
        refresh();
        preview->ensureCursorVisible();
    }
}

void MainWindow::showProtectedHint()
{
    editHint->setText("请在源码中修改此处  Ctrl+1");
    hintTimer.start(3200);
}

void MainWindow::updateEditHint()
{
    if (mode != Visual || hintTimer.isActive())
        return;
    const auto cursor = preview->textCursor();
    if (cursor.currentTable())
        editHint->setText("Tab 换格    右键编辑行列");
    else if (cursor.block().textList())
        editHint->setText("Tab 缩进    Shift+Tab 减少缩进");
    else
        editHint->clear();
}

void MainWindow::formatText(const std::function<void()> &operation, bool inlineText)
{
    if (mode == Visual) {
        if (!inlineText && preview->textCursor().currentTable()) {
            showProtectedHint();
            return;
        }
        if (!live->selectSource())
            return;
    }
    operation();
    if (mode == Visual) {
        refresh();
        preview->setFocus();
        preview->ensureCursorVisible();
    }
}

void MainWindow::buildSearch(QHBoxLayout *row)
{
    row->setContentsMargins(3, 0, 1, 8);
    row->addStretch();
    hint = new QLabel;
    hint->setObjectName("hint");
    row->addWidget(hint);
    row->addSpacing(7);
    query = new QLineEdit;
    query->setObjectName("searchText");
    query->setPlaceholderText("查找");
    query->setClearButtonEnabled(true);
    query->setFixedWidth(260);
    row->addWidget(query);
    connect(query, &QLineEdit::textChanged, this, [this] { findText(false, true); });
    connect(query, &QLineEdit::returnPressed, this, [this] {
        findText(QApplication::keyboardModifiers().testFlag(Qt::ShiftModifier));
    });
    connect(button(row, Glyph::Up, "上一处", QKeySequence("Shift+F3")), &QToolButton::clicked,
            this, [this] { findText(true); });
    connect(button(row, Glyph::Down, "下一处", QKeySequence("F3")), &QToolButton::clicked,
            this, [this] { findText(false); });
    connect(button(row, Glyph::Close, "关闭查找", QKeySequence("Esc")), &QToolButton::clicked,
            this, [this] { toggleSearch(false); });
}

void MainWindow::buildStatus(QHBoxLayout *row)
{
    row->setContentsMargins(6, 2, 2, 0);
    row->setSpacing(2);
    auto icon = new QLabel;
    icon->setObjectName("documentIcon");
    row->addWidget(icon);
    row->addSpacing(4);
    nameLabel = status(row);
    row->addStretch();
    positionLabel = status(row);
    row->addSpacing(20);
    formatLabel = status(row);
    separator(row);
    const auto zoomControl = [&](Glyph icon, const QString &tip, const QKeySequence &key, int delta) {
        auto b = button(row, icon, tip, key);
        b->setFixedSize(27, 27);
        b->setIconSize(QSize(16, 16));
        connect(b, &QToolButton::clicked, this, [this, delta] { setZoom(zoom + delta); });
    };
    zoomControl(Glyph::Minus, "缩小", QKeySequence::ZoomOut, -10);
    zoomButton = new QToolButton;
    zoomButton->setFont(uiFont(13));
    zoomButton->setFixedSize(54, 27);
    zoomButton->setAutoRaise(true);
    zoomButton->setToolTip("重置缩放  Ctrl+0");
    row->addWidget(zoomButton);
    connect(zoomButton, &QToolButton::clicked, this, [this] { setZoom(100); });
    zoomControl(Glyph::Plus, "放大", QKeySequence::ZoomIn, 10);
    new QShortcut(QKeySequence("Ctrl+="), this, [this] { setZoom(zoom + 10); });
    new QShortcut(QKeySequence("Ctrl+0"), this, [this] { setZoom(100); });
}

void MainWindow::applyAppearance()
{
    const auto theme = settings.value("theme", 0).toInt();
    const bool dark = theme == 2 || (!theme && qApp->styleHints()->colorScheme() == Qt::ColorScheme::Dark);
    colors = Colors(dark, colors.look);
    setPalette(colors.palette());
    static_cast<PaperSplitter *>(splitter)->look = colors.look;
    splitter->update();
    auto css = colors.styleSheet();
    if (!colors.look.image.isNull() && colors.look.opacity)
        css += "QPlainTextEdit, QTextBrowser { background: transparent; }";
    setStyleSheet(css);
    for (auto b : findChildren<QToolButton *>()) {
        if (!b->property("glyph").isValid())
            continue;
        auto symbol = Glyph(b->property("glyph").toInt());
        if (b->objectName() == "theme")
            symbol = dark ? Glyph::Moon : Glyph::Sun;
        QIcon icon = glyph(symbol, colors.text);
        if (b->isCheckable())
            icon.addPixmap(glyph(symbol, colors.accent).pixmap(48), QIcon::Normal, QIcon::On);
        if (b == undoButton || b == redoButton)
            icon.addPixmap(glyph(symbol, colors.subtle).pixmap(48), QIcon::Disabled);
        b->setIcon(icon);
    }
    findChild<QLabel *>("documentIcon")->setPixmap(glyph(Glyph::File, colors.muted).pixmap(16));
    setZoom(zoom);
}

void MainWindow::setZoom(int percent)
{
    if (mode == Visual)
        live->selectSource(false);
    zoom = qBound(60, percent, 200);
    zoomButton->setText(QString::number(zoom) + "%");
    editor->setAppearance(colors, zoom);
    dirty = true;
    refresh();
}

void MainWindow::setMode(Mode next)
{
    const bool wasVisual = mode == Visual;
    const auto progress = fraction(mode == Read || wasVisual ? preview->verticalScrollBar() : editor->verticalScrollBar());
    updating = true;
    if (wasVisual)
        live->selectSource(false);
    mode = next;
    if (wasVisual || mode == Visual) {
        live->setEnabled(mode == Visual);
        dirty = true;
    }
    if (mode != Read)
        editor->ensureLoaded();
    modes->button(mode)->setChecked(true);
    formatBar->setVisible(mode != Read);
    hintTimer.stop();
    editHint->clear();
    editHint->setVisible(mode == Visual);
    sync->setVisible(mode == Split);
    widthButton->setVisible(mode != Source);
    editor->setVisible(mode == Source || mode == Split);
    preview->setVisible(mode != Source);
    if (mode == Source) {
        preview->release();
        dirty = true;
    }
    updating = false;
    refresh();
    updating = true;
    for (auto bar : {editor->verticalScrollBar(), preview->verticalScrollBar()})
        bar->setValue(qRound(progress * bar->maximum()));
    updating = false;
    updateStatus();
    toggleSearch(false);
}

void MainWindow::syncScroll(bool fromSource)
{
    if (updating || mode != Split || !sync->isChecked())
        return;
    auto *from = editor->verticalScrollBar();
    auto *to = preview->verticalScrollBar();
    if (!fromSource)
        std::swap(from, to);
    if (!from->maximum())
        return;
    updating = true;
    to->setValue(qRound(fraction(from) * to->maximum()));
    updating = false;
}

void MainWindow::scheduleRefresh()
{
    if (updating)
        return;
    dirty = outlineDirty = true;
    updateStatus();
    if (mode != Source || !outline->isHidden()) {
        const auto size = editor->document()->characterCount();
        timer.start(size > 300000 ? 650 : size > 60000 ? 330 : 140);
    }
}

void MainWindow::refresh()
{
    timer.stop();
    if (updating)
        return;
    if (mode == Visual && preview->composing() && preview->hasFocus())
        return;
    updating = true;
    editor->updateHighlighting();
    if (mode != Source && dirty) {
        auto *bar = preview->verticalScrollBar();
        const auto progress = fraction(bar);
        preview->render(editor->source(), file.path.isEmpty() ? QString() : QFileInfo(file.path).absolutePath(),
                        colors, zoom, mode == Visual ? live : nullptr);
        bar->setValue(qRound(progress * bar->maximum()));
        dirty = false;
    }
    if (outlineDirty && !outline->isHidden())
        updateOutline();
    updating = false;
    syncScroll(true);
}

void MainWindow::updateOutline()
{
    const QSignalBlocker blocker(headings);
    headings->clear();
    for (const auto &h : editor->headings()) {
        auto item = new QListWidgetItem(QString(h.level - 1, QChar(0x2003)) + h.title, headings);
        item->setData(Qt::UserRole, h.position);
        item->setToolTip(h.title);
    }
    empty->setVisible(headings->count() == 0);
    outlineDirty = false;
}

void MainWindow::jumpToHeading(int index)
{
    if (index < 0)
        return;
    updating = true;
    if (mode != Read) {
        QTextCursor cursor(editor->document());
        cursor.setPosition(qMin(headings->item(index)->data(Qt::UserRole).toInt(),
                                editor->document()->characterCount() - 1));
        editor->setTextCursor(cursor);
        editor->centerCursor();
    }
    if (mode != Source)
        preview->showHeading(index);
    updating = false;
}

void MainWindow::toggleSearch(bool show)
{
    findBar->setVisible(show);
    if (show) {
        const auto cursor = mode == Read || mode == Visual ? preview->textCursor() : editor->textCursor();
        if (cursor.hasSelection() && cursor.selectionEnd() - cursor.selectionStart() < 100)
            query->setText(cursor.selectedText());
        query->selectAll();
        query->setFocus();
    } else {
        hint->clear();
        if (mode == Read || mode == Visual)
            preview->setFocus();
        else
            editor->setFocus();
    }
}

void MainWindow::findText(bool backward, bool incremental)
{
    hint->clear();
    if (query->text().isEmpty())
        return;
    auto cursor = mode == Read || mode == Visual ? preview->textCursor() : editor->textCursor();
    auto doc = cursor.document();
    if (incremental)
        cursor.setPosition(cursor.selectionStart());
    QTextDocument::FindFlags flags;
    if (backward)
        flags |= QTextDocument::FindBackward;
    auto found = doc->find(query->text(), cursor, flags);
    if (found.isNull())
        found = doc->find(query->text(), backward ? doc->characterCount() - 1 : 0, flags);
    if (found.isNull())
        hint->setText("未找到");
    else if (mode == Read || mode == Visual)
        preview->setTextCursor(found);
    else
        editor->setTextCursor(found);
}

void MainWindow::start()
{
    if (!settings.value("started", false).toBool()) {
        newDocument(":/example.md");
        settings.setValue("started", true);
    } else if (mode == Read) {
        setMode(Split);
    }
}

void MainWindow::newDocument(const QString &samplePath)
{
    if (!maybeSave())
        return;
    if (samplePath == ":/editing.md")
        setMode(Visual);
    else if (mode == Read)
        setMode(Split);
    const bool showExample = !samplePath.isEmpty();
    QFile sample(samplePath);
    if (showExample && !sample.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(this, "无法打开示例", sample.errorString());
        return;
    }
    setDocument({}, showExample ? QString::fromUtf8(sample.readAll()) : QString(), showExample);
}

void MainWindow::chooseFile()
{
    const auto path = QFileDialog::getOpenFileName(this, "打开", file.path, filters);
    if (!path.isEmpty())
        openFile(path);
}

bool MainWindow::openFile(const QString &path)
{
    if (!maybeSave())
        return false;
    const QFileInfo info(path);
    const bool large = info.size() > 4 * 1024 * 1024;
    if (large && QMessageBox::question(this, "打开", "文档较大，先用源码视图打开？",
                                       QMessageBox::Yes | QMessageBox::Cancel,
                                       QMessageBox::Yes) != QMessageBox::Yes) {
        return false;
    }
    DocumentFile next;
    QString text, error;
    if (!next.read(path, text, error)) {
        QMessageBox::warning(this, "无法打开", error);
        return false;
    }
    if (large)
        setMode(Source);
    setDocument(next, text);
    rememberFile();
    return true;
}

void MainWindow::setDocument(DocumentFile info, const QString &text, bool isExample)
{
    live->finishCell();
    if (mode == Visual)
        QApplication::inputMethod()->reset();
    updating = true;
    file = std::move(info);
    example = isExample;
    editor->loadText(text, mode == Read);
    editor->verticalScrollBar()->setValue(0);
    preview->verticalScrollBar()->setValue(0);
    dirty = outlineDirty = true;
    updating = false;
    toggleSearch(false);
    refresh();
    updateTitle();
}

bool MainWindow::maybeSave()
{
    if (!editor->document()->isModified())
        return true;
    auto answer = QMessageBox::question(this, "YY Markdown阅读器", "保存对文档的更改？",
                                        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
                                        QMessageBox::Save);
    return answer == QMessageBox::Discard || (answer == QMessageBox::Save && save(false));
}

bool MainWindow::save(bool saveAs)
{
    auto path = file.path;
    if (saveAs || path.isEmpty()) {
        QFileDialog dialog(this, "另存为", path, filters);
        dialog.setAcceptMode(QFileDialog::AcceptSave);
        dialog.setDefaultSuffix("md");
        if (path.isEmpty())
            dialog.selectFile(example ? "示例.md" : "未命名.md");
        if (!dialog.exec())
            return false;
        path = dialog.selectedFiles().first();
    }
    const bool same = path == file.path;
    if (same && file.changedOnDisk()) {
        auto answer = QMessageBox::warning(this, "文件已更改", "磁盘上的文件有变化，仍要覆盖？",
                                          QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel);
        if (answer != QMessageBox::Yes)
            return false;
    }
    QString error;
    if (!file.write(path, editor->source(), error)) {
        QMessageBox::warning(this, "无法保存", error);
        return false;
    }
    example = false;
    editor->document()->setModified(false);
    rememberFile();
    updateTitle();
    if (!same) {
        dirty = true;
        refresh();
    }
    return true;
}

void MainWindow::rememberFile()
{
    auto paths = settings.value("recent").toStringList();
    paths.removeAll(file.path);
    paths.prepend(file.path);
    settings.setValue("recent", paths.mid(0, 10));
}

void MainWindow::updateTitle()
{
    auto name = file.path.isEmpty() ? QString(example ? "示例.md" : "未命名.md") : QFileInfo(file.path).fileName();
    setWindowTitle(name + "[*] - YY Markdown阅读器");
    const bool modified = editor->document()->isModified();
    setWindowModified(modified);
    nameLabel->setToolTip(QDir::toNativeSeparators(file.path));
    nameLabel->setText(nameLabel->fontMetrics().elidedText(name, Qt::ElideMiddle, 198)
                       + (modified ? "    未保存" : ""));
    formatLabel->setText(QString(file.bom ? "UTF-8 BOM" : "UTF-8") + (file.crlf ? "     CRLF" : "     LF"));
    updateStatus();
}

void MainWindow::updateStatus()
{
    const auto cursor = editor->textCursor();
    const auto position = mode == Read || mode == Visual ? QString() :
        QString("行 %1，列 %2     ").arg(cursor.blockNumber() + 1).arg(cursor.positionInBlock() + 1);
    positionLabel->setText(position + QString::number(editor->sourceLength()) + " 字符");
}

bool MainWindow::eventFilter(QObject *target, QEvent *event)
{
    if (target == formatBar && event->type() == QEvent::Resize) {
        const bool narrow = formatBar->width() < 635;
        sync->setToolButtonStyle(narrow ? Qt::ToolButtonIconOnly : Qt::ToolButtonTextBesideIcon);
        sync->setFixedWidth(narrow ? 32 : 98);
        for (auto b : formatBar->findChildren<QToolButton *>()) {
            if (b != sync)
                b->setFixedWidth(narrow ? 29 : 34);
        }
    }
    if (event->type() == QEvent::Wheel) {
        auto wheel = static_cast<QWheelEvent *>(event);
        if (wheel->modifiers().testFlag(Qt::ControlModifier) && wheel->angleDelta().y()) {
            setZoom(zoom + (wheel->angleDelta().y() > 0 ? 10 : -10));
            return true;
        }
    }
    return QMainWindow::eventFilter(target, event);
}

void MainWindow::dragEnterEvent(QDragEnterEvent *event)
{
    const auto urls = event->mimeData()->urls();
    if (urls.size() == 1 && urls.first().isLocalFile())
        event->acceptProposedAction();
}

void MainWindow::dropEvent(QDropEvent *event)
{
    const auto urls = event->mimeData()->urls();
    if (urls.size() == 1 && urls.first().isLocalFile() && openFile(urls.first().toLocalFile()))
        event->acceptProposedAction();
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (!maybeSave()) {
        event->ignore();
        return;
    }
    settings.setValue("geometry", saveGeometry());
    settings.setValue("mode", int(mode));
    settings.setValue("zoom", zoom);
    settings.setValue("sync", sync->isChecked());
    settings.setValue("splitter", splitter->saveState());
    event->accept();
}

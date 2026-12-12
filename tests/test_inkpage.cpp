#include "documentfile.h"
#include "editor.h"
#include "liveedit.h"
#include "mainwindow.h"
#include "preview.h"
#include "preferences.h"

#include <QFile>
#include <QFontComboBox>
#include <QInputMethodEvent>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QSpinBox>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QScrollBar>
#include <QSlider>
#include <QSplitter>
#include <QSyntaxHighlighter>
#include <QTemporaryDir>
#include <QTextTable>
#include <QToolButton>
#include <QtTest>

class InkPageTests : public QObject {
    Q_OBJECT

    QTemporaryDir temp;

    static QByteArray contents(const QString &path)
    {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly))
            return {};
        return f.readAll();
    }

    static void write(const QString &path, const QByteArray &data)
    {
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        QCOMPARE(f.write(data), data.size());
    }

    static void capture(QWidget &widget, const QString &name)
    {
        auto folder = qEnvironmentVariable("INKPAGE_SNAPSHOTS");
        if (folder.isEmpty())
            return;
        QDir().mkpath(folder);
        QTest::qWait(120);
        QVERIFY(widget.grab().save(folder + "/" + name + ".png"));
    }

private slots:
    void initTestCase()
    {
        QVERIFY(temp.isValid());
        QCoreApplication::setOrganizationName("InkPageTest");
        QCoreApplication::setApplicationName("Tests");
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, temp.path());
    }

    void init() { QSettings().clear(); }

    void fileFormats()
    {
        auto path = temp.filePath("文 档.md");
        for (const auto &data : {QByteArray("\xef\xbb\xbf# 第一行\r\n\r\nA\xc2\xa0" "B\r\n"),
                                 QByteArray("中文\nabc"), QByteArray()}) {
            write(path, data);
            DocumentFile file;
            QString text, error;
            QVERIFY2(file.read(path, text, error), qPrintable(error));
            QVERIFY(!text.contains('\r'));
            QVERIFY(!text.startsWith(QChar::ByteOrderMark));
            QCOMPARE(file.bom, data.startsWith("\xef\xbb\xbf"));
            QCOMPARE(file.crlf, data.contains("\r\n"));
            QVERIFY(!file.changedOnDisk());
            Editor editor;
            editor.loadText(text);
            QVERIFY(file.write(path, editor.source(), error));
            QCOMPARE(contents(path), data);
            write(path, "changed");
            QVERIFY(file.changedOnDisk());
        }
        DocumentFile file;
        QString text = "keep", error;
        write(path, "bad\xe7\xab");
        QVERIFY(!file.read(path, text, error));
        QCOMPARE(text, "keep");
        write(path, QByteArray("a\0b", 3));
        QVERIFY(!file.read(path, text, error));
        QVERIFY(!file.write(temp.filePath("no-folder/doc.md"), text, error));
        QVERIFY(file.path.isEmpty());
    }

    void editing()
    {
        Editor editor;
        editor.loadText("hello");
        editor.selectAll();
        editor.wrap("**", "**", "加粗");
        QCOMPARE(editor.source(), "**hello**");
        QCOMPARE(editor.textCursor().selectedText(), "hello");
        editor.wrap("**", "**", "加粗");
        QCOMPARE(editor.source(), "hello");
        editor.loadText("one\ntwo\nthree");
        editor.selectAll();
        editor.prefixLines("- ");
        QCOMPARE(editor.source(), "- one\n- two\n- three");
        editor.undo();
        QCOMPARE(editor.source(), "one\ntwo\nthree");
        editor.loadText("- [x] done");
        editor.moveCursor(QTextCursor::End);
        QTest::keyClick(&editor, Qt::Key_Return);
        QCOMPARE(editor.source(), "- [x] done\n- [ ] ");
        QTest::keyClick(&editor, Qt::Key_Return);
        QCOMPARE(editor.source(), "- [x] done\n");
        editor.loadText("# 标题\n\n~~~cpp\n# ignored\n~~~\n## Section\n\n#### End");
        auto titles = editor.headings();
        QCOMPARE(titles.size(), 3);
        QCOMPARE(titles.at(1).level, 2);
        QCOMPARE(titles.at(2).title, "End");
    }

    void rendering()
    {
        Preview view;
        view.resize(620, 560);
        QImage img(20, 15, QImage::Format_RGB32);
        img.fill(Qt::red);
        QVERIFY(img.save(temp.filePath("图 片.png")));
        const QString md = "# 标题\n\n- [x] done\n\n**bold**\n\n| A | B |\n|---|---|\n| 1 | 2 |\n\n"
                           "<b>raw</b>\n\n![图](图%20片.png)\n\n> A quote";
        view.render(md, temp.path(), Colors(), 100);
        auto *doc = view.document();
        QCOMPARE(doc->begin().blockFormat().headingLevel(), 1);
        QCOMPARE(doc->begin().next().blockFormat().marker(), QTextBlockFormat::MarkerType::Checked);
        QVERIFY(doc->toPlainText().contains("<b>raw</b>"));
        QVERIFY(!doc->isUndoRedoEnabled());
        QVERIFY(doc->begin().begin().fragment().charFormat().font().pixelSize() > 25);
        auto table = qobject_cast<QTextTable *>(doc->rootFrame()->childFrames().value(0));
        QVERIFY(table);
        QCOMPARE(table->columns(), 2);
        QCOMPARE(table->rows(), 2);
        QCOMPARE(doc->resource(QTextDocument::ImageResource, QUrl("图%20片.png")).value<QImage>().size(), img.size());
        const auto remote = doc->resource(QTextDocument::ImageResource, QUrl("https://invalid.example/test.png"));
        QCOMPARE(remote.value<QImage>().size(), QSize(18, 18));
        QPointer<QTextDocument> previous = doc;
        view.release();
        QVERIFY(previous.isNull());
        QVERIFY(view.document()->isEmpty());
    }

    void explicitLineBreaks()
    {
        Preview view;
        view.resize(620, 460);
        const QString md = "# 标题\n666\n## 二级\n### 三级\n为什么**加粗**呢？ <br>\n因为他 `代码`！";
        view.render(md, {}, Colors(), 100);
        QCOMPARE(view.document()->lastBlock().text(), QStringLiteral("为什么加粗呢？ \u2028因为他 代码！"));
        QCOMPARE(view.document()->find("代码").charFormat().fontFixedPitch(), true);
        QVERIFY(view.document()->find("加粗").charFormat().fontWeight() >= QFont::DemiBold);
        capture(view, "breaks");

        view.render("a<br>b<BR/>c<Br />d<br><br>e\n\nsoft\nwrap\n\nhard  \nbreak\\\nagain", {}, Colors(), 100);
        QCOMPARE(view.toPlainText(), "a\nb\nc\nd\n\ne\nsoft wrap\nhard\nbreak\nagain");
        view.render("a<br>  \nb\n\n- one<br>two\n\n> first<br>\n> next", {}, Colors(), 100);
        QCOMPARE(view.toPlainText(), "a\nb\none\ntwo\nfirst\nnext");

        view.render("a\\<br>b &lt;br&gt; `<br>` <b>text</b> <br class=x> <break> x<br>y\n\n"
                    "```html\n<br>\n```\n\n    <BR />\n\n> ~~~\n> <br/>\n> ~~~", {}, Colors(), 100);
        QCOMPARE(view.toPlainText(), "a<br>b <br> <br> <b>text</b> <br class=x> <break> x\ny\n<br>\n<BR />\n<br/>");
    }

    void breakBoundaries()
    {
        Preview view;
        view.render("**first<br />second** [left<br>right](<br>)\n\n"
                    "`literal\n<br>` ``<br />`` before<br/>after\n\n"
                    "| header | heading |\n|---|---|\n|x<br />y|a`<br>`b|", {}, Colors(), 100);
        auto doc = view.document();
        QVERIFY(doc->find("second").charFormat().fontWeight() >= QFont::DemiBold);
        QCOMPARE(doc->find("right").charFormat().anchorHref(), "br");
        QCOMPARE(doc->begin().text(), QStringLiteral("first\u2028second left\u2028right"));
        QCOMPARE(doc->begin().next().text(), QStringLiteral("literal <br> <br /> before\u2028after"));
        auto table = qobject_cast<QTextTable *>(doc->rootFrame()->childFrames().value(0));
        QVERIFY(table);
        QCOMPARE(table->cellAt(1, 0).firstCursorPosition().block().text(), QStringLiteral("x\u2028y"));
        QCOMPARE(table->cellAt(1, 1).firstCursorPosition().block().text(), "a<br>b");

        const auto parsed = extractExpressions("$a<br>b$<br>\n\n```mermaid\nA[one<br/>two]\n```");
        QCOMPARE(parsed.expressions.size(), 2);
        QCOMPARE(parsed.expressions.first().body, "a<br>b");
        QCOMPARE(parsed.expressions.last().body, "A[one<br/>two]");
        QCOMPARE(parsed.breaks.size(), 1);

        view.render("- top\n  - child\n    - deep<br>line\n\n"
                    "\uf800\uf801keep<br>text\n\n[ref]: <br>\n\n[link][ref]", {}, Colors(), 100);
        QVERIFY(view.toPlainText().contains("deep\nline"));
        QVERIFY(view.toPlainText().contains(QStringLiteral("\uf800\uf801keep\ntext")));
        QCOMPARE(view.document()->find("link").charFormat().anchorHref(), "br");
        view.render(QString("a<br>").repeated(1100) + "end", {}, Colors(), 100);
        QCOMPARE(view.toPlainText(), QString("a\n").repeated(1100) + "end");
    }

    void largeSource()
    {
        Editor edit;
        const auto text = QString("# Title\n\ncontent\n").repeated(4100);
        edit.loadText(text);
        auto syntax = edit.findChild<QSyntaxHighlighter *>();
        QVERIFY(!syntax->document());
        QCOMPARE(edit.source(), text);
        edit.loadText("short");
        QCOMPARE(syntax->document(), edit.document());
    }

    void inlineImage()
    {
        Preview view;
        view.resize(510, 440);
        QImage img(1200, 720, QImage::Format_RGB32);
        img.fill(Qt::red);
        QVERIFY(img.save(temp.filePath("photo.png")));
        view.show();
        view.render("![photo](photo.png)\n\nText", temp.path(), Colors(), 100);
        QTest::qWait(50);
        for (int i = 0; i < 10; ++i) {
            const auto frame = view.viewport()->grab().toImage();
            QCOMPARE(frame.pixelColor(120, 120), QColor(Qt::red));
        }
        QCOMPARE(view.horizontalScrollBar()->maximum(), 0);
        QVERIFY(view.verticalScrollBar()->maximum() == 0);
    }

    void expressionBoundaries()
    {
        const auto parsed = extractExpressions(
            "正文 $a_i + b^2$，\\(x\\)。\n"
            "$5 and $10, \\$no\\$ and [价格](https://example.com/$test$)\n"
            "`$literal$`  ``$inline$``\n"
            "    $indented$\n"
            "~~~~cpp\n"
            "$keep$\n"
            "~~~mermaid\n"
            "graph TD\n"
            "~~~\n"
            "~~~~\n"
            "\n"
            "$$\n"
            "\\int_0^1 x^2 \\, dx\n"
            "$$\n"
            "\n"
            "\\[a+b\\]\n"
            "\n"
            "~~~latex\n"
            "\\sqrt{x}\n"
            "~~~\n"
            "\n"
            "~~~Mermaid\n"
            "flowchart TD\n"
            "  A --> B\n"
            "~~~\n");
        QCOMPARE(parsed.expressions.size(), 6);
        QCOMPARE(parsed.expressions[0].body, "a_i + b^2");
        QCOMPARE(parsed.expressions[1].kind, ExpressionKind::Inline);
        QCOMPARE(parsed.expressions[2].kind, ExpressionKind::Display);
        QCOMPARE(parsed.expressions[3].body, "a+b");
        QCOMPARE(parsed.expressions[4].body, "\\sqrt{x}");
        QCOMPARE(parsed.expressions[5].kind, ExpressionKind::Mermaid);
        QVERIFY(parsed.markdown.contains("$5 and $10"));
        QVERIFY(parsed.markdown.contains("$keep$"));
        QVERIFY(parsed.markdown.contains("$inline$"));
        QVERIFY(parsed.markdown.contains("$test$"));
        const QString unfinished = "~~~mermaid\nA-->$x$\n";
        QCOMPARE(extractExpressions(unfinished).markdown, unfinished);
        QCOMPARE(extractExpressions("$$\nno end").markdown, "$$\nno end");
        QCOMPARE(extractExpressions(QString("$x$ ").repeated(2000)).expressions.size(), 1024);
    }

    void nativeGraphics()
    {
        const auto path = QFINDTESTDATA("../docs/graphics.md");
        QVERIFY(!path.isEmpty());
        const auto text = QString::fromUtf8(contents(path));
        const auto parsed = extractExpressions(text);
        QCOMPARE(parsed.expressions.size(), 8);
        Preview view;
        view.resize(810, 880);
        view.show();
        view.render(text, {}, Colors(), 100);
        QTRY_VERIFY_WITH_TIMEOUT(!view.isRendering(), 10000);
        auto doc = view.document();
        QCOMPARE(doc->toRawText().count(QChar::ObjectReplacementCharacter), 8);
        QCOMPARE(view.horizontalScrollBar()->maximum(), 0);
        QVERIFY(!doc->isModified());
        QVERIFY(!doc->isUndoRedoEnabled());
        for (int i = 0; i < 8; ++i) {
            const auto url = QUrl("inkpage:render/" + QString::number(i));
            const auto frame = doc->resource(QTextDocument::ImageResource, url).value<QImage>();
            QVERIFY(frame.width() > 30);
            QVERIFY(frame.height() > 10);
            QVERIFY(frame.sizeInBytes() <= 8 * 1024 * 1024);
            const auto bg = frame.pixel(0, 0);
            bool different = false;
            for (int y = 0; y < frame.height() && !different; ++y)
                for (int x = 0; x < frame.width() && !different; ++x)
                    different = frame.pixel(x, y) != bg;
            QVERIFY(different);
        }
        capture(view, "native-light");
        view.render("改动普通文字\n\n" + text, {}, Colors(), 130);
        QVERIFY(!view.isRendering());
        QCOMPARE(view.document()->toRawText().count(QChar::ObjectReplacementCharacter), 8);
        view.resize(420, 720);
        QTest::qWait(40);
        QCOMPARE(view.horizontalScrollBar()->maximum(), 0);
        view.setPalette(Colors(true).palette());
        view.render(text, {}, Colors(true), 100);
        QVERIFY(view.isRendering());
        QTRY_VERIFY_WITH_TIMEOUT(!view.isRendering(), 8000);
        capture(view, "native-dark");
        view.verticalScrollBar()->setValue(view.verticalScrollBar()->maximum());
        capture(view, "native-end");
    }

    void graphicsFallbackAndCancellation()
    {
        Preview view;
        view.render("$x^2$ $x^2$ $z$", {}, Colors(), 100);
        QTRY_VERIFY_WITH_TIMEOUT(!view.isRendering(), 5000);
        QCOMPARE(view.document()->toRawText().count(QChar::ObjectReplacementCharacter), 3);
        view.render("$x^2$ $\\frac{a}{$ $y$ $z$\n\n~~~mermaid\nunknownDiagram\n~~~", {}, Colors(), 100);
        QTRY_VERIFY_WITH_TIMEOUT(!view.isRendering(), 5000);
        const auto raw = view.document()->toRawText();
        QCOMPARE(raw.count(QChar::ObjectReplacementCharacter), 3);
        QVERIFY(raw.contains("unknownDiagram"));
        QVERIFY(raw.contains("$\\frac{a}{$"));
        view.render("$$a+b$$", {}, Colors(), 100);
        QVERIFY(view.isRendering());
        view.render("new document", {}, Colors(), 100);
        QVERIFY(!view.isRendering());
        QTest::qWait(100);
        QCOMPARE(view.toPlainText(), "new document");
        view.render("~~~mermaid\ngraph LR; A-->B\n~~~", {}, Colors(), 100);
        view.release();
        QVERIFY(!view.isRendering());
        QVERIFY(view.document()->isEmpty());
        view.render("$x^2$", {}, Colors(), 100);
        QVERIFY(view.isRendering());
        QTRY_VERIFY_WITH_TIMEOUT(!view.isRendering(), 5000);
    }

    void graphicsSourceRoundTrip()
    {
        MainWindow window;
        window.show();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        const auto path = temp.filePath("formula.md");
        const auto original = contents(":/graphics.md");
        QVERIFY(!original.isEmpty());
        write(path, original);
        QVERIFY(window.openFile(path));
        const auto view = window.findChild<Preview *>();
        const auto editor = window.findChild<Editor *>();
        QTRY_VERIFY_WITH_TIMEOUT(!view->isRendering(), 8000);
        window.setMode(MainWindow::Read);
        window.setMode(MainWindow::Source);
        QVERIFY(!window.isWindowModified());
        QCOMPARE(editor->source().toUtf8(), original);
        QTest::keyClick(editor, Qt::Key_S, Qt::ControlModifier);
        QCOMPARE(contents(path), original);
    }

    void windowViews()
    {
        QSettings().setValue("theme", 1);
        MainWindow window;
        window.resize(1160, 780);
        window.show();
        QVERIFY(!window.findChild<Editor *>()->document()->isModified());
        window.start();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        auto edit = window.findChild<Editor *>();
        auto view = window.findChild<Preview *>();
        QVERIFY(edit->isVisible() && view->isVisible());
        QVERIFY(view->toPlainText().startsWith("YY Markdown阅读器"));
        QPointer<QTextDocument> initial = view->document();
        QTest::qWait(280);
        QVERIFY(initial);
        QVERIFY(!window.isWindowModified());
        capture(window, "split");
        QTest::keyClick(edit, Qt::Key_1, Qt::ControlModifier);
        QTRY_VERIFY(!view->isVisible() && edit->isVisible());
        QVERIFY(view->document()->isEmpty());
        edit->selectAll();
        edit->insertPlainText("# First\n\n## Second");
        QCOMPARE(window.isWindowModified(), true);
        QTest::keyClick(edit, Qt::Key_3, Qt::ControlModifier);
        QTRY_VERIFY(view->isVisible() && !edit->isVisible());
        QVERIFY(view->toPlainText().contains("Second"));
        QTest::keyClick(view, Qt::Key_F, Qt::ControlModifier);
        auto input = window.findChild<QLineEdit *>("searchText");
        QVERIFY(input);
        QTRY_VERIFY(input->isVisible());
        QTest::keyClicks(input, "second");
        QCOMPARE(view->textCursor().selectedText(), "Second");
        QTest::keyClick(input, Qt::Key_Escape);
        QTRY_VERIFY(!input->isVisible());
        QTest::keyClick(view, Qt::Key_2, Qt::ControlModifier);
        QTRY_VERIFY(edit->isVisible() && view->isVisible());
        edit->moveCursor(QTextCursor::End);
        QPointer<QTextDocument> old = view->document();
        QTest::keyClicks(edit, " Example");
        QVERIFY(old);
        QTRY_VERIFY_WITH_TIMEOUT(old.isNull(), 1500);
        QVERIFY(view->toPlainText().contains("Second Example"));
        QTest::keyClick(edit, Qt::Key_O, Qt::ControlModifier | Qt::ShiftModifier);
        auto outline = window.findChild<QListWidget *>();
        QTRY_VERIFY(outline->isVisible());
        QCOMPARE(outline->count(), 2);
        outline->setCurrentRow(1);
        QCOMPARE(edit->textCursor().blockNumber(), 2);
        window.resize(780, 480);
        capture(window, "narrow");
    }

    void darkAndScroll()
    {
        QSettings().setValue("theme", 2);
        MainWindow window;
        window.show();
        window.start();
        window.resize(1160, 780);
        window.setMode(MainWindow::Read);
        capture(window, "read-dark");
        window.setMode(MainWindow::Split);
        capture(window, "split-dark");
        auto edit = window.findChild<Editor *>();
        auto view = window.findChild<Preview *>();
        edit->selectAll();
        edit->insertPlainText(QString("## Example\n\none two three\n\n").repeated(100));
        QTRY_VERIFY(view->verticalScrollBar()->maximum() > 2000);
        auto from = edit->verticalScrollBar();
        auto to = view->verticalScrollBar();
        from->setValue(from->maximum() / 2);
        QVERIFY(qAbs(double(to->value()) / to->maximum() - 0.5) < 0.02);
        to->setValue(to->maximum());
        QCOMPARE(from->value(), from->maximum());
        window.setMode(MainWindow::Source);
        capture(window, "source-dark");
    }

    void readOnDemand()
    {
        auto path = temp.filePath("deferred.md");
        write(path, "# First\n\n## Second\n");
        MainWindow window;
        window.show();
        window.setMode(MainWindow::Read);
        QVERIFY(window.openFile(path));
        auto edit = window.findChild<Editor *>();
        auto view = window.findChild<Preview *>();
        QVERIFY(edit->document()->isEmpty());
        QCOMPARE(edit->sourceLength(), contents(path).size());
        QCOMPARE(edit->headings().size(), 2);
        QVERIFY(view->toPlainText().contains("Second"));
        window.setMode(MainWindow::Split);
        QCOMPARE(edit->toPlainText().toUtf8(), contents(path));
        QVERIFY(!window.isWindowModified());
        QVERIFY(QTest::qWaitForWindowActive(&window));
        edit->selectAll();
        edit->insertPlainText("one");
        edit->selectAll();
        QTest::keyClick(edit, Qt::Key_B, Qt::ControlModifier);
        QTRY_COMPARE_WITH_TIMEOUT(edit->source(), "**one**", 800);
        window.setMode(MainWindow::Read);
        window.setMode(MainWindow::Source);
        edit->undo();
        QCOMPARE(edit->source(), "one");
    }

    void previewWidth()
    {
        QSettings settings;
        settings.setValue("theme", 2);
        MainWindow window;
        window.resize(1440, 720);
        window.show();
        window.setMode(MainWindow::Read);
        QVERIFY(QTest::qWaitForWindowActive(&window));
        auto view = window.findChild<Preview *>();
        auto button = window.findChild<QToolButton *>("previewWidth");
        QVERIFY(button && button->isVisible());
        auto menu = button->menu();
        auto doc = view->document();
        QCOMPARE(view->viewport()->width(), qRound(view->width() * 0.8));
        menu->popup(button->mapToGlobal(button->rect().bottomLeft()));
        auto slider = menu->findChild<QSlider *>("pageWidthSlider");
        auto input = menu->findChild<QSpinBox *>("pageWidthPercent");
        QVERIFY(slider && input);
        QTRY_VERIFY(slider->isVisible());
        QCOMPARE(slider->value(), 80);
        QCOMPARE(input->text(), "80%");
        capture(*menu, "width-menu");

        // Move the actual thumb from its left stop. Guides follow the drag,
        // while persistence and document layout wait for release.
        slider->setValue(slider->minimum());
        const int before = view->viewport()->width();
        QTest::mousePress(slider, Qt::LeftButton, {}, QPoint(8, slider->height() / 2));
        QVERIFY(slider->isSliderDown());
        QTest::mouseMove(slider, slider->rect().center());
        QVERIFY(slider->value() > slider->minimum());
        QCOMPARE(input->value(), slider->value());
        auto guide = view->findChild<QLabel *>("widthLabel");
        QVERIFY(guide->isVisible());
        QCOMPARE(guide->text(), input->text());
        QCOMPARE(view->viewport()->width(), before);
        QCOMPARE(Appearance::read(settings).pageWidthPercent, slider->minimum());
        QTest::mouseRelease(slider, Qt::LeftButton, {}, slider->rect().center());
        QVERIFY(!guide->isVisible());
        QCOMPARE(Appearance::read(settings).pageWidthPercent, slider->value());
        QCOMPARE(view->viewport()->width(), qRound(view->width() * slider->value() / 100.0));
        input->setFocus();
        input->selectAll();
        QTest::keyClicks(input, "73");
        QTest::keyClick(input, Qt::Key_Return);
        QCOMPARE(slider->value(), 73);
        menu->hide();
        QCOMPARE(Appearance::read(settings).pageWidthPercent, 73);

        for (int width : {780, 2060, 1100, 1501, 780, 1501}) {
            window.resize(width, 640);
            QCOMPARE(view->viewport()->width(), qRound(view->width() * 0.73));
            QVERIFY(qAbs(view->viewport()->geometry().center().x() - view->rect().center().x()) <= 1);
        }
        QCOMPARE(view->document(), doc);
        QVERIFY(!window.isWindowModified());
        QTest::keyClick(view, Qt::Key_O, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_VERIFY(window.findChild<QListWidget *>()->isVisible());
        QCOMPARE(view->viewport()->width(), qRound(view->width() * 0.73));
        QTest::keyClick(view, Qt::Key_O, Qt::ControlModifier | Qt::ShiftModifier);
        window.setMode(MainWindow::Source);
        QVERIFY(!button->isVisible());
        window.setMode(MainWindow::Split);
        QVERIFY(button->isVisible());
        auto splitter = window.findChild<QSplitter *>();
        splitter->setSizes({900, 500});
        QCOMPARE(view->viewport()->width(), qRound(view->width() * 0.73));
        splitter->setSizes({420, 980});
        QCOMPARE(view->viewport()->width(), qRound(view->width() * 0.73));
        window.setMode(MainWindow::Visual);
        QCOMPARE(view->viewport()->width(), qRound(view->width() * 0.73));

        MainWindow reopened;
        reopened.resize(1020, 600);
        reopened.setMode(MainWindow::Read);
        reopened.show();
        auto other = reopened.findChild<Preview *>();
        QTRY_COMPARE(other->viewport()->width(), qRound(other->width() * 0.73));
        menu->actions().last()->trigger();
        QCOMPARE(view->viewport()->width(), view->width());
        QCOMPARE(Appearance::read(settings).pageWidthPercent, 100);
        menu->actions().last()->trigger();
        QCOMPARE(Appearance::read(settings).pageWidthPercent, 73);
    }

    void legacyPreviewWidth()
    {
        QSettings settings;
        settings.setValue("appearance/pageWidth", 721);
        MainWindow window;
        window.resize(1440, 720);
        window.show();
        const int expected = qRound(72100.0 / window.findChild<QSplitter *>()->width());
        QCOMPARE(settings.value("appearance/pageWidthPercent").toInt(), expected);
        window.hide();
        window.resize(1100, 640);
        window.show();
        window.setMode(MainWindow::Read);
        auto view = window.findChild<Preview *>();
        QCOMPARE(view->viewport()->width(), qRound(view->width() * expected / 100.0));
        settings.remove("appearance/pageWidthPercent");
        settings.setValue("appearance/fullWidth", true);
        MainWindow full;
        full.resize(1440, 720);
        full.show();
        QCOMPARE(Appearance::read(settings).pageWidthPercent, 100);
        full.findChild<QToolButton *>("previewWidth")->menu()->actions().last()->trigger();
        QCOMPARE(Appearance::read(settings).pageWidthPercent, expected);
    }

    void narrowPreviewWidth()
    {
        Preview view;
        view.resize(960, 480);
        view.show();
        view.setPageWidth(20);
        QCOMPARE(view.viewport()->width(), 192);
        view.resize(240, 480);
        QCOMPARE(view.viewport()->width(), 120);
        view.resize(95, 480);
        QCOMPARE(view.viewport()->width(), view.width());
        view.resize(1200, 480);
        QCOMPARE(view.viewport()->width(), 240);
    }

    void previewWidthReflow()
    {
        MainWindow window;
        window.resize(1520, 640);
        window.show();
        window.setMode(MainWindow::Read);
        const auto path = temp.filePath("wide.md");
        write(path, QString("## 章节\n\n%1\n\n").arg(QString("这是用来测试换行的长段落。").repeated(20)).repeated(90).toUtf8());
        QVERIFY(window.openFile(path));
        QVERIFY(QTest::qWaitForWindowActive(&window));
        auto view = window.findChild<Preview *>();
        auto edit = window.findChild<Editor *>();
        auto menu = window.findChild<QToolButton *>("previewWidth")->menu();
        auto full = menu->actions().last();
        auto doc = view->document();
        auto bar = view->verticalScrollBar();
        QTRY_VERIFY(bar->maximum() > 2000);
        QTRY_COMPARE(view->viewport()->width(), qRound((view->width() - bar->width()) * 0.8));
        bar->setValue(bar->maximum() / 2);
        const auto anchor = view->cursorForPosition({0, 0});
        const int y = view->cursorRect(anchor).top();
        QVERIFY(anchor.blockNumber() > 0);
        full->trigger();
        QTRY_VERIFY(qAbs(view->cursorRect(anchor).top() - y) <= 1);
        QVERIFY(edit->document()->isEmpty());
        QVERIFY(!window.isWindowModified());
        QCOMPARE(doc, view->document());
        window.setMode(MainWindow::Split);
        auto sourceBar = edit->verticalScrollBar();
        sourceBar->setValue(sourceBar->maximum() / 3);
        const int line = sourceBar->value();
        for (auto action : menu->actions())
            if (action->data().toInt() == 60)
                action->trigger();
        QCOMPARE(sourceBar->value(), line);
        QCOMPARE(doc, view->document());
        QCOMPARE(Appearance::read(QSettings()).pageWidthPercent, 60);
    }

    void dragPreviewWidth()
    {
        MainWindow window;
        window.resize(1400, 700);
        window.show();
        auto edit = window.findChild<Editor *>();
        auto view = window.findChild<Preview *>();
        const QString source = QString("## 标题\n\n") + QString("这是一段**测试文字**，用于验证调整宽度后的换行。").repeated(10);
        edit->insertPlainText(source);
        window.setMode(MainWindow::Visual);
        QVERIFY(QTest::qWaitForWindowActive(&window));
        auto doc = view->document();
        view->setTextCursor(doc->find("测试文字"));
        auto left = view->findChild<QWidget *>("leftWidthGrip");
        auto right = view->findChild<QWidget *>("rightWidthGrip");
        auto label = view->findChild<QLabel *>("widthLabel");
        QVERIFY(left && right && label);
        const auto drag = [&](QWidget *grip, int dx, int expected) {
            const auto center = grip->rect().center();
            const auto target = grip->mapToGlobal(center + QPoint(dx, 0));
            QCOMPARE(window.childAt(grip->mapTo(&window, center)), grip);
            const int before = view->viewport()->width();
            QTest::mousePress(grip, Qt::LeftButton, {}, center);
            QTest::mouseMove(grip, grip->mapFromGlobal(target));
            QVERIFY(label->isVisible());
            QCOMPARE(label->text(), QString::number(expected) + "%");
            QCOMPARE(view->viewport()->width(), before);
            if (dx > 0)
                capture(window, "width-drag");
            QTest::mouseRelease(grip, Qt::LeftButton, {}, grip->mapFromGlobal(target));
            QVERIFY(!label->isVisible());
            QCOMPARE(view->viewport()->width(), qRound(view->width() * expected / 100.0));
            QCOMPARE(Appearance::read(QSettings()).pageWidthPercent, expected);
        };
        drag(left, -70, 90);
        drag(right, 34, 95);
        QTest::mouseDClick(right, Qt::LeftButton);
        QCOMPARE(view->viewport()->width(), qRound(view->width() * 0.8));
        QCOMPARE(view->document(), doc);
        QCOMPARE(view->textCursor().selectedText(), "测试文字");
        QTest::mousePress(left, Qt::LeftButton);
        QTest::mouseMove(left, left->rect().center() + QPoint(40, 0));
        QVERIFY(label->isVisible());
        QEvent cancel(QEvent::UngrabMouse);
        QApplication::sendEvent(left, &cancel);
        QTest::mouseRelease(left, Qt::LeftButton);
        QVERIFY(!label->isVisible());
        QCOMPARE(view->viewport()->width(), qRound(view->width() * 0.8));
        QCOMPARE(edit->source(), source);
        QVERIFY(edit->document()->isModified());
        edit->undo();
        QVERIFY(edit->source().isEmpty());
    }

    void wideTableGrips()
    {
        Preview view;
        view.resize(1250, 500);
        view.show();
        const auto row = QString("| 内容 ").repeated(50) + "|\n";
        view.render(row + QString("| --- ").repeated(50) + "|\n" + row, {}, Colors(), 100);
        QTRY_VERIFY(view.horizontalScrollBar()->isVisible());
        for (const auto name : {"leftWidthGrip", "rightWidthGrip"}) {
            auto grip = view.findChild<QWidget *>(name);
            QVERIFY(grip && grip->isVisible());
            QVERIFY(!grip->geometry().intersects(view.viewport()->geometry()));
        }
        view.setPageWidth(100);
        QTRY_VERIFY(!view.findChild<QWidget *>("rightWidthGrip")->isVisible());
        view.render("正文", {}, Colors(), 100);
        QTRY_VERIFY(view.findChild<QWidget *>("rightWidthGrip")->isVisible());
    }

    void customAppearance()
    {
        QSettings settings;
        settings.setValue("theme", 1);
        const auto defaults = Appearance::read(settings);
        QCOMPARE(defaults.bodySize, 17);
        QCOMPARE(defaults.pageWidthPercent, 80);
        QCOMPARE(defaults.sourceSize, 16);
        QCOMPARE(Colors(false, defaults).accent, QColor("#0067b8"));
        Appearance custom;
        custom.sourceFamily = "Courier New";
        custom.bodyFamily = "Microsoft YaHei UI";
        custom.sourceSize = 19;
        custom.bodySize = 21;
        custom.lineHeight = 155;
        custom.pageWidthPercent = 72;
        custom.lineNumbers = false;
        custom.accent = QColor("#9550b8");
        custom.opacity = 24;
        auto path = temp.filePath("测试背景.png");
        QImage image(2200, 1400, QImage::Format_RGB32);
        QPainter painter(&image);
        QLinearGradient gradient(0, 0, 2200, 1400);
        gradient.setColorAt(0, QColor("#91a9e6"));
        gradient.setColorAt(1, QColor("#ecacb5"));
        painter.fillRect(image.rect(), gradient);
        painter.end();
        QVERIFY(image.save(path));
        QVERIFY(custom.loadImage(path));
        QVERIFY(custom.image.width() <= 1920);
        QVERIFY(!custom.loadImage(temp.filePath("missing.png")));
        QCOMPARE(custom.background, path);
        custom.write(settings);
        auto loaded = Appearance::read(settings);
        QCOMPARE(loaded.accent, custom.accent);
        QCOMPARE(loaded.lineHeight, custom.lineHeight);
        QCOMPARE(loaded.pageWidthPercent, custom.pageWidthPercent);
        QCOMPARE(loaded.background, path);
        QVERIFY(!loaded.lineNumbers);
        QVERIFY(!loaded.image.isNull());
        MainWindow window;
        window.show();
        window.start();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        auto edit = window.findChild<Editor *>();
        auto view = window.findChild<Preview *>();
        QCOMPARE(edit->font().pixelSize(), 19);
        QCOMPARE(view->document()->defaultFont().pixelSize(), 21);
        QCOMPARE(view->document()->defaultFont().family(), custom.bodyFamily);
        QCOMPARE(view->document()->begin().next().blockFormat().lineHeight(), 155.);
        capture(window, "custom");
        auto pixel = view->viewport()->grab().toImage().pixelColor(5, 5);
        QVERIFY2(pixel.red() < 255 && pixel.green() < 255, qPrintable(pixel.name()));
        edit->moveCursor(QTextCursor::End);
        edit->insertPlainText("Test");
        const auto text = edit->source();
        QTimer::singleShot(80, this, [&] {
            auto dialog = static_cast<Preferences *>(QApplication::activeModalWidget());
            if (!dialog)
                return;
            capture(*dialog, "preferences");
            dialog->findChild<QSlider *>("pageWidthSlider")->setValue(95);
            dialog->findChild<QSpinBox *>("bodySize")->setValue(29);
            dialog->reject();
        });
        QTest::keyClick(edit, Qt::Key_Comma, Qt::ControlModifier);
        QCOMPARE(Appearance::read(settings).bodySize, 21);
        QCOMPARE(Appearance::read(settings).pageWidthPercent, 72);
        window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        QTimer::singleShot(80, this, [&] {
            auto dialog = static_cast<Preferences *>(QApplication::activeModalWidget());
            if (!dialog)
                return;
            for (auto b : dialog->findChildren<QPushButton *>())
                if (b->text() == "恢复默认")
                    b->click();
            dialog->accept();
        });
        QTest::keyClick(edit, Qt::Key_Comma, Qt::ControlModifier);
        QCOMPARE(view->document()->defaultFont().pixelSize(), 17);
        QCOMPARE(edit->font().pixelSize(), 16);
        QVERIFY(Appearance::read(settings).image.isNull());
        QCOMPARE(edit->source(), text);
        QVERIFY(window.isWindowModified());
        edit->undo();
        QVERIFY(!window.isWindowModified());
        Preferences dark(Colors(true), nullptr);
        dark.show();
        auto width = dark.findChild<QSpinBox *>("pageWidthPercent");
        auto slider = dark.findChild<QSlider *>("pageWidthSlider");
        width->setValue(65);
        QCOMPARE(slider->value(), 65);
        slider->setValue(87);
        QCOMPARE(width->text(), "87%");
        QCOMPARE(dark.appearance().pageWidthPercent, 87);
        capture(dark, "preferences-dark");
    }

    void visualEditing()
    {
        const auto path = temp.filePath("visual.md");
        const QByteArray original = "# Heading\n\nRepeat\n\nRepeat\n\nSome **bold** [text](https://example.com)\n\n"
                                    "- [ ] task\n\n| A | B |\n|---|---|\n| one | two |\n\n"
                                    "Before $x^2$ after.\n\n```mermaid\ngraph LR; A-->B\n```\n";
        write(path, original);
        MainWindow window;
        window.show();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        window.setMode(MainWindow::Read);
        QVERIFY(window.openFile(path));
        auto edit = window.findChild<Editor *>();
        auto view = window.findChild<Preview *>();
        QTest::keyClick(view, Qt::Key_4, Qt::ControlModifier);
        QTRY_VERIFY(!view->isReadOnly() && !edit->isVisible());
        QTRY_VERIFY_WITH_TIMEOUT(!view->isRendering(), 8000);
        QCOMPARE(edit->source().toUtf8(), original);
        QVERIFY(!window.isWindowModified());
        const auto select = [view](QString text, int occurrence = 1) {
            QTextCursor cursor(view->document());
            for (int i = 0; i < occurrence; ++i)
                cursor = view->document()->find(text, cursor);
            QVERIFY2(!cursor.isNull(), qPrintable(text));
            view->setTextCursor(cursor);
        };
        select("Heading");
        QInputMethodEvent commit;
        commit.setCommitString("随笔");
        QApplication::sendEvent(view, &commit);
        QVERIFY2(edit->source().startsWith("# 随笔\n"), qPrintable(edit->source()));
        select("Repeat", 2);
        QTest::keyClicks(view, "Changed");
        QVERIFY(edit->source().contains("Repeat\n\nChanged"));
        select("bold");
        QTest::keyClicks(view, "strong");
        QVERIFY(edit->source().contains("Some **strong** [text]"));
        select("text");
        view->insertPlainText("链接");
        QVERIFY(edit->source().contains("[链接](https://example.com)"));
        select("task");
        QTest::keyClicks(view, "done");
        QVERIFY(edit->source().contains("- [ ] done"));
        select("after");
        view->insertPlainText("之后");
        QVERIFY(edit->source().contains("Before $x^2$ 之后."));
        select("two");
        view->insertPlainText("three");
        QVERIFY(edit->source().contains("| one | three |"));
        auto expected = edit->source();
        select("Changed");
        QTest::keyClick(view, Qt::Key_B, Qt::ControlModifier);
        QTRY_VERIFY(edit->source().contains("**Changed**"));
        QCOMPARE(view->textCursor().selectedText(), "Changed");
        capture(window, "visual");
        QTest::keyClick(view, Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(edit->source(), expected);
        QTest::keyClick(view, Qt::Key_Y, Qt::ControlModifier);
        QTRY_VERIFY(edit->source().contains("**Changed**"));
        QTest::keyClick(view, Qt::Key_S, Qt::ControlModifier);
        expected.replace("Changed", "**Changed**");
        QTRY_COMPARE(contents(path), expected.toUtf8());
        QVERIFY(!window.isWindowModified());
        window.setMode(MainWindow::Read);
        QVERIFY(view->isReadOnly());
        window.setMode(MainWindow::Source);
        edit->undo();
        QVERIFY(edit->source().contains("Repeat\n\nChanged"));
    }

    void visualTable()
    {
        const auto path = temp.filePath("table.md");
        const QString source = "Before\n\n|  Label   | Qty | Label |\n| :----  |---:| :--: |\n"
                               "| same |  **one** | same |\n| x\\|y |   | [site](url) |\n\nAfter\n";
        write(path, source.toUtf8());
        MainWindow window;
        window.show();
        window.setMode(MainWindow::Visual);
        QVERIFY(window.openFile(path));
        auto view = window.findChild<Preview *>();
        auto edit = window.findChild<Editor *>();
        auto live = window.findChild<LiveEdit *>();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        auto select = [view](int row, int column) {
            auto t = view->document()->find("Label").currentTable();
            QVERIFY(t && row < t->rows() && column < t->columns());
            auto c = t->cellAt(row, column).firstCursorPosition();
            c.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
            view->setTextCursor(c);
        };
        select(0, 2);
        view->insertPlainText("名称");
        select(1, 0);
        QTest::keyClicks(view, "longer");
        QTest::keyClick(view, Qt::Key_Tab);
        QCOMPARE(view->textCursor().selectedText(), "one");
        view->insertPlainText("一");
        select(1, 2);
        view->insertPlainText("two|three");
        select(2, 1);
        QTest::keyClicks(view, "42");
        select(2, 2);
        view->insertPlainText("page");
        const QString expected = "Before\n\n|  Label   | Qty | 名称 |\n| :----  |---:| :--: |\n"
                                 "| longer |  **一** | two\\|three |\n| x\\|y | 42  | [page](url) |\n\nAfter\n";
        QCOMPARE(edit->source(), expected);
        QTest::keyClick(view, Qt::Key_S, Qt::ControlModifier);
        QTRY_COMPARE_WITH_TIMEOUT(contents(path), expected.toUtf8(), 1000);
        QTest::keyClick(view, Qt::Key_Tab);
        QVERIFY2(edit->source().contains("\n|  |  |  |\n"), qPrintable(edit->source()));
        QTest::keyClicks(view, "tail");
        QVERIFY(edit->source().contains("| tail |  |  |"));
        live->tableAction(Live::TableAction::DeleteRow);
        QCOMPARE(edit->source(), expected);
        select(1, 1);
        live->tableAction(Live::TableAction::AddColumn);
        QVERIFY2(edit->source().contains("| :----  |---:| --- | :--: |"), qPrintable(edit->source()));
        QCOMPARE(view->textCursor().currentTable()->columns(), 4);
        live->tableAction(Live::TableAction::Center);
        QVERIFY(edit->source().contains("| :---: |"));
        live->tableAction(Live::TableAction::DeleteColumn);
        QCOMPARE(edit->source(), expected);
        QTest::keyClick(view, Qt::Key_Z, Qt::ControlModifier);
        QVERIFY(edit->source().contains("| :---: |"));
        QTest::keyClick(view, Qt::Key_Y, Qt::ControlModifier);
        QCOMPARE(edit->source(), expected);
    }

    void visualLists()
    {
        const auto path = temp.filePath("nested.md");
        QString expected = "1. first\n   - alpha\n   - beta\n     * [X] **task**\n       1) leaf\n"
                           "       2) next\n   - last\n2. second\n";
        write(path, expected.toUtf8());
        MainWindow window;
        window.show();
        window.setMode(MainWindow::Visual);
        QVERIFY(window.openFile(path));
        QVERIFY(QTest::qWaitForWindowActive(&window));
        auto view = window.findChild<Preview *>();
        auto edit = window.findChild<Editor *>();
        auto choose = [view](QString name) {
            auto cursor = view->document()->find(name);
            QVERIFY2(!cursor.isNull(), qPrintable(view->toPlainText()));
            view->setTextCursor(cursor);
        };
        choose("task");
        view->insertPlainText("工作");
        QCOMPARE(edit->source(), expected.replace("task", "工作"));
        QTest::keyClick(view, Qt::Key_Return, Qt::ControlModifier);
        QCOMPARE(edit->source(), expected.replace("[X]", "[ ]"));
        choose("leaf");
        view->insertPlainText("branch");
        QCOMPARE(edit->source(), expected.replace("leaf", "branch"));
        choose("beta");
        QTest::keyClick(view, Qt::Key_Tab);
        QVERIFY2(edit->source().contains("\n     - beta\n       * [ ] **工作**\n         1) branch"), qPrintable(edit->source()));
        QTest::keyClick(view, Qt::Key_Backtab, Qt::ShiftModifier);
        QCOMPARE(edit->source(), expected);
        choose("next");
        view->moveCursor(QTextCursor::EndOfBlock);
        QTest::keyClick(view, Qt::Key_Return);
        QTest::keyClicks(view, "new");
        QCOMPARE(edit->source(), expected.replace("2) next", "2) next\n       3) new"));
        choose("beta");
        view->moveCursor(QTextCursor::EndOfBlock);
        QTest::keyClick(view, Qt::Key_Return);
        QTest::keyClicks(view, "sibling");
        QCOMPARE(edit->source(), expected.replace("3) new", "3) new\n   - sibling"));
        capture(window, "nested");
    }

    void visualMixed()
    {
        const auto path = temp.filePath("mixed.md");
        QString expected = "A **bold** and *italic* then [link](https://example.org) end\n\n"
                           "- [ ] before ~~old~~ and `code` after\n\nOther **bold**.\n";
        write(path, expected.toUtf8());
        MainWindow window;
        window.show();
        window.setMode(MainWindow::Visual);
        QVERIFY(window.openFile(path));
        QVERIFY(QTest::qWaitForWindowActive(&window));
        auto view = window.findChild<Preview *>();
        auto edit = window.findChild<Editor *>();
        auto choose = [view](QString text) {
            auto cursor = view->document()->find(text);
            QVERIFY2(!cursor.isNull(), qPrintable(view->toPlainText()));
            view->setTextCursor(cursor);
        };
        choose("bold and italic");
        QTest::keyClick(view, Qt::Key_B, Qt::ControlModifier);
        QTRY_COMPARE_WITH_TIMEOUT(edit->source(), QString(expected).replace("**bold** and *italic*", "__**bold** and *italic*__"), 1000);
        QCOMPARE(view->textCursor().selectedText(), "bold and italic");
        QTest::keyClick(view, Qt::Key_B, Qt::ControlModifier);
        QTRY_COMPARE_WITH_TIMEOUT(edit->source(), expected, 1000);
        choose("ld and ita");
        QTest::keyClicks(view, "New");
        QCOMPARE(edit->source(), expected.replace("ld** and *ita", "**New*"));
        choose("ic then li");
        view->insertPlainText("另");
        QCOMPARE(edit->source(), expected.replace("ic* then [li", "*另["));
        choose("old and code");
        QTest::keyClicks(view, "OK");
        QCOMPARE(edit->source(), expected.replace("~~old~~ and `code`", "OK"));
        choose("Other bold");
        QTest::keyClick(view, Qt::Key_Delete);
        QCOMPARE(edit->source(), expected.replace("Other **bold**", ""));
        QTest::qWait(330);
        QVERIFY(view->toPlainText().contains("A boNewl另nk end"));
        QTest::keyClick(view, Qt::Key_Z, Qt::ControlModifier);
        QVERIFY(edit->source().contains("Other **bold**."));
    }

    void visualTablePlain()
    {
        const auto path = temp.filePath("plain-table.md");
        const auto original = QByteArray("Name | Count\n---- | ----:\none | two\nthree | four\n");
        write(path, original);
        MainWindow window;
        window.show();
        window.setMode(MainWindow::Visual);
        QVERIFY(window.openFile(path));
        auto view = window.findChild<Preview *>();
        auto edit = window.findChild<Editor *>();
        auto live = window.findChild<LiveEdit *>();
        view->setTextCursor(view->document()->find("one"));
        QVERIFY(view->textCursor().currentTable());
        view->insertPlainText("测试");
        QVERIFY(edit->source().contains("测试 | two"));
        live->tableAction(Live::TableAction::DeleteColumn);
        QVERIFY2(view->textCursor().currentTable(), qPrintable(edit->source()));
        QCOMPARE(view->textCursor().currentTable()->columns(), 1);
        QVERIFY2(edit->source().contains("Count") && edit->source().contains("four"), qPrintable(edit->source()));
    }

    void visualTaskAndContinuations()
    {
        const auto path = temp.filePath("tasks.md");
        QString expected = "- parent\n  - [ ] pending\n    next line\n  - [x] done\n- end";
        write(path, expected.toUtf8());
        MainWindow window;
        window.show();
        window.setMode(MainWindow::Visual);
        QVERIFY(window.openFile(path));
        QVERIFY(QTest::qWaitForWindowActive(&window));
        auto view = window.findChild<Preview *>();
        auto edit = window.findChild<Editor *>();
        view->setTextCursor(view->document()->find("next line"));
        view->insertPlainText("second line");
        QCOMPARE(edit->source(), expected.replace("next line", "second line"));
        auto cursor = view->document()->find("pending");
        cursor.movePosition(QTextCursor::StartOfBlock);
        QTest::mouseClick(view->viewport(), Qt::LeftButton, {}, view->cursorRect(cursor).center() - QPoint(10, 0));
        QCOMPARE(edit->source(), expected.replace("[ ]", "[x]"));
        view->setTextCursor(view->document()->find("done"));
        view->moveCursor(QTextCursor::EndOfBlock);
        QTest::keyClick(view, Qt::Key_Return);
        QCOMPARE(edit->source(), expected.replace("done", "done\n  - [ ] "));
        QTest::keyClick(view, Qt::Key_Return);
        QCOMPARE(edit->source(), expected.replace("\n  - [ ] ", "\n- [ ] "));
        QTest::keyClicks(view, "other");
        QCOMPARE(edit->source(), expected.replace("\n- [ ] ", "\n- [ ] other"));
    }

    void largeTableTyping()
    {
        const auto path = temp.filePath("large-table.md");
        const QString original = "| Key | Value |\n|---|---|\n" + QString("| abc | xyz |\n").repeated(90);
        write(path, original.toUtf8());
        MainWindow window;
        window.show();
        window.setMode(MainWindow::Visual);
        QVERIFY(window.openFile(path));
        QVERIFY(QTest::qWaitForWindowActive(&window));
        auto view = window.findChild<Preview *>();
        auto edit = window.findChild<Editor *>();
        auto doc = QPointer(view->document());
        view->setTextCursor(view->document()->find("abc"));
        QTest::keyClick(view, Qt::Key_X);
        auto input = view->viewport()->findChild<QLineEdit *>();
        QVERIFY(input && input->isVisible());
        QTest::keyClicks(input, "yz");
        QInputMethodEvent commit;
        commit.setCommitString("文字");
        QApplication::sendEvent(input, &commit);
        QVERIFY(edit->source().contains("| xyz文字 | xyz |"));
        QTest::keyClick(input, Qt::Key_S, Qt::ControlModifier);
        QTRY_COMPARE_WITH_TIMEOUT(contents(path), edit->source().toUtf8(), 1000);
        QTest::keyClick(input, Qt::Key_Tab);
        QCOMPARE(view->textCursor().selectedText(), "xyz");
        QTest::keyClick(view, Qt::Key_A);
        QTest::keyClicks(QApplication::focusWidget(), "bc");
        QTest::keyClick(QApplication::focusWidget(), Qt::Key_Escape);
        QTest::qWait(270);
        QVERIFY(doc && doc == view->document());
        QCOMPARE(edit->source(), QString(original).replace(original.indexOf("abc"), 9, "xyz文字 | abc"));
        QVERIFY(view->toPlainText().contains("xyz文字"));
        view->setTextCursor(view->document()->find("xyz文字"));
        QTest::keyClick(view, Qt::Key_Y);
        QTest::keyClick(QApplication::focusWidget(), Qt::Key_Z, Qt::ControlModifier);
        QVERIFY(edit->source().contains("| xyz文字 | abc |"));
        view->setTextCursor(view->document()->find("xyz文字"));
        QTest::keyClick(view, Qt::Key_A);
        window.setMode(MainWindow::Source);
        QVERIFY(edit->source().contains("| a | abc |"));
    }

    void visualPreservesMarkdown()
    {
        const auto path = temp.filePath("preserve.md");
        QByteArray bytes("\xef\xbb\xbf# Plan\r\n\r\n| Value | Value |\r\n| --- | :---: |\r\n"
                         "| **data** *cell* | a\\|b |\r\n\r\n"
                         "Before $x$ after\r\n\r\n* parent\r\n  + [X] first **strong** [site](url) last\r\n");
        write(path, bytes);
        MainWindow window;
        window.resize(1160, 780);
        window.show();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        window.setMode(MainWindow::Visual);
        QVERIFY(window.openFile(path));
        auto view = window.findChild<Preview *>();
        auto edit = window.findChild<Editor *>();
        QTRY_VERIFY_WITH_TIMEOUT(!view->isRendering(), 5000);
        auto cursor = view->document()->find("Before");
        cursor.setPosition(view->document()->find("after").selectionEnd(), QTextCursor::KeepAnchor);
        view->setTextCursor(cursor);
        view->insertPlainText("skip");
        QTRY_VERIFY(view->toPlainText().contains("Before"));
        QVERIFY(!window.isWindowModified());
        view->setTextCursor(view->document()->find("data cell"));
        view->insertPlainText("x|y");
        view->setTextCursor(view->document()->find("strong site"));
        QInputMethodEvent ime;
        ime.setCommitString("新内容");
        QApplication::sendEvent(view, &ime);
        QTest::keyClick(view, Qt::Key_S, Qt::ControlModifier);
        bytes.replace("**data** *cell*", "x\\|y").replace("**strong** [site](url)", "新内容");
        QTRY_COMPARE_WITH_TIMEOUT(contents(path), bytes, 1000);
        QVERIFY(window.openFile(path));
        QVERIFY(view->toPlainText().contains("x|y"));
        QVERIFY(edit->source().contains("first 新内容 last"));
        QVERIFY(!window.isWindowModified());
    }

    void editingExample()
    {
        MainWindow window;
        window.resize(1160, 780);
        window.show();
        auto view = window.findChild<Preview *>();
        for (auto action : window.findChildren<QAction *>()) {
            if (action->text() == "即时编辑示例") {
                action->trigger();
                break;
            }
        }
        QVERIFY(!view->isReadOnly());
        const auto cursor = view->document()->find("林夏");
        QVERIFY(cursor.currentTable());
        view->setTextCursor(cursor);
        capture(window, "editing");
        view->insertPlainText("小雨");
        QVERIFY(window.findChild<Editor *>()->source().contains("| 小雨 |"));
    }

    void visualExpressions()
    {
        const auto path = temp.filePath("visual-formulas.md");
        write(path, "First $x$ second $x$\n\n~~~mermaid\n  graph LR; A-->B\n~~~\n");
        MainWindow window;
        window.show();
        window.setMode(MainWindow::Visual);
        QVERIFY(window.openFile(path));
        auto view = window.findChild<Preview *>();
        auto edit = window.findChild<Editor *>();
        view->setTextCursor(view->document()->find("First"));
        view->insertPlainText("Start here");
        QTRY_VERIFY_WITH_TIMEOUT(!view->isRendering() && view->toPlainText().count(QChar::ObjectReplacementCharacter) == 3, 8000);
        const auto change = [&](int index, const QString &text, bool accept) {
            QTextCursor cursor(view->document());
            for (int i = 0; i <= index; ++i)
                cursor = view->document()->find(QString(QChar::ObjectReplacementCharacter), cursor);
            QVERIFY(!cursor.isNull());
            cursor.setPosition(cursor.selectionStart());
            const auto position = view->cursorRect(cursor).center() + QPoint(2, 0);
            bool opened = false;
            QObject context;
            QTimer::singleShot(40, &context, [&] {
                auto dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
                if (!dialog)
                    return;
                opened = true;
                auto input = dialog->findChild<QPlainTextEdit *>();
                input->setPlainText(text);
                accept ? dialog->accept() : dialog->reject();
            });
            QTest::mouseDClick(view->viewport(), Qt::LeftButton, {}, position);
            QVERIFY(opened);
            QTRY_VERIFY_WITH_TIMEOUT(!view->isRendering(), 5000);
        };
        change(1, "y^2", true);
        QVERIFY(edit->source().startsWith("Start here $x$ second $y^2$"));
        change(2, "graph LR; B-->C", true);
        QVERIFY(edit->source().endsWith("~~~mermaid\n  graph LR; B-->C\n~~~\n"));
        auto before = edit->source();
        change(0, "cancel", false);
        QCOMPARE(edit->source(), before);
        edit->undo();
        QVERIFY(edit->source().endsWith("~~~mermaid\n  graph LR; A-->B\n~~~\n"));
    }

    void visualInput()
    {
        MainWindow window;
        window.show();
        window.setMode(MainWindow::Visual);
        auto edit = window.findChild<Editor *>();
        auto view = window.findChild<Preview *>();
        QInputMethodEvent first;
        first.setCommitString("你好");
        QApplication::sendEvent(view, &first);
        QCOMPARE(edit->source(), "你好");
        QInputMethodEvent preedit("shi", {});
        QApplication::sendEvent(view, &preedit);
        QTest::qWait(270);
        QCOMPARE(edit->source(), "你好");
        QInputMethodEvent second;
        second.setCommitString("世界");
        QApplication::sendEvent(view, &second);
        QCOMPARE(edit->source(), "你好世界");
        QTest::keyClick(view, Qt::Key_Return);
        view->insertPlainText("**One**\n\nTwo");
        QTRY_COMPARE(view->toPlainText(), "你好世界\nOne\nTwo");
        QCOMPARE(edit->source(), "你好世界\n\n**One**\n\nTwo");
    }

    void visualNewDocument()
    {
        MainWindow window;
        window.show();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        auto edit = window.findChild<Editor *>();
        auto view = window.findChild<Preview *>();
        window.setMode(MainWindow::Visual);
        QTest::keyClicks(view, "# Title");
        QTRY_COMPARE(view->toPlainText(), "Title");
        QCOMPARE(edit->source(), "# Title");
        QTest::keyClick(view, Qt::Key_Return);
        QTest::keyClicks(view, "Body");
        QTest::qWait(300);
        QTest::keyClicks(view, " content");
        QCOMPARE(edit->source(), "# Title\n\nBody content");
        QTest::keyClick(view, Qt::Key_Return);
        QTest::keyClicks(view, "- list");
        QTest::keyClick(view, Qt::Key_Return);
        QTest::keyClicks(view, "again");
        QCOMPARE(edit->source(), "# Title\n\nBody content\n\n- list\n- again");
        window.setMode(MainWindow::Split);
        QCOMPARE(view->toPlainText(), "Title\nBody content\nlist\nagain");
    }

    void visualLineBreaks()
    {
        const auto path = temp.filePath("breaks.md");
        QByteArray bytes("\xef\xbb\xbf# 标题\r\n\r\n为什么**加粗**呢？ <br>\r\n因为他 `代码`！\r\n\r\n"
                         "first<BR />second\r\n\r\nfirst<BR />second\r\n\r\n"
                         "alpha  \r\nbeta\\\r\ngamma\r\n\r\n"
                         "> quoted<br>  \r\n> tail\r\n\r\n- item<br>\r\n  next\r\n\r\n"
                         "| key | value |\r\n|---|---|\r\n|a<br/>b|cell|\r\n");
        write(path, bytes);
        MainWindow window;
        window.show();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        auto view = window.findChild<Preview *>();
        auto edit = window.findChild<Editor *>();
        window.setMode(MainWindow::Split);
        QVERIFY(window.openFile(path));
        for (auto mode : {MainWindow::Split, MainWindow::Read, MainWindow::Visual}) {
            window.setMode(mode);
            QVERIFY(view->toPlainText().contains("为什么加粗呢？ \n因为他 代码！"));
            QVERIFY(!window.isWindowModified());
        }
        const auto replace = [&](QString old, QString value, int occurrence = 1) {
            QTextCursor cursor(view->document());
            for (int i = 0; i < occurrence; ++i)
                cursor = view->document()->find(old, cursor);
            QVERIFY2(!cursor.isNull(), qPrintable(old));
            view->setTextCursor(cursor);
            view->insertPlainText(value);
            QVERIFY2(edit->source().contains(value), qPrintable(old));
        };
        replace("加粗", "修改");
        replace("代码", "示例");
        replace("second", "changed", 2);
        replace("alpha", "Alpha");
        replace("beta", "Beta");
        replace("gamma", "Gamma");
        replace("tail", "following");
        replace("next", "continuation");
        auto cursor = view->document()->find("cell");
        QVERIFY(cursor.currentTable());
        cursor = cursor.currentTable()->cellAt(1, 0).lastCursorPosition();
        view->setTextCursor(cursor);
        view->insertPlainText("!");
        QVERIFY(edit->source().contains("|a<br/>b!|cell|"));
        QTest::keyClick(view, Qt::Key_Z, Qt::ControlModifier);
        QTRY_VERIFY(edit->source().contains("|a<br/>b|cell|"));
        QTest::keyClick(view, Qt::Key_Y, Qt::ControlModifier);
        QTRY_VERIFY(edit->source().contains("|a<br/>b!|cell|"));
        bytes.replace("加粗", "修改").replace("代码", "示例")
            .replace("second\r\n\r\nalpha", "changed\r\n\r\nAlpha")
            .replace("beta", "Beta").replace("gamma", "Gamma")
            .replace("tail", "following").replace("next", "continuation").replace("b|cell|", "b!|cell|");
        QTest::keyClick(view, Qt::Key_S, Qt::ControlModifier);
        QTRY_COMPARE(contents(path), bytes);
        QVERIFY(window.openFile(path));
        QVERIFY(view->toPlainText().contains("first\nsecond\nfirst\nchanged"));
        QVERIFY(!window.isWindowModified());
    }

    void typeLineBreak()
    {
        const auto path = temp.filePath("typed-break.md");
        write(path, "left");
        MainWindow window;
        window.show();
        window.setMode(MainWindow::Visual);
        QVERIFY(window.openFile(path));
        auto view = window.findChild<Preview *>();
        auto edit = window.findChild<Editor *>();
        view->moveCursor(QTextCursor::End);
        QTest::keyClicks(view, "<br/>");
        QTRY_COMPARE(view->toPlainText(), "left\n");
        QTest::keyClicks(view, "right");
        QCOMPARE(edit->source(), "left<br/>right");
        QCOMPARE(view->toPlainText(), "left\nright");
        // A selection that includes the non-literal tag cannot overwrite it.
        auto cursor = view->document()->find("left");
        cursor.setPosition(view->document()->find("right").selectionEnd(), QTextCursor::KeepAnchor);
        view->setTextCursor(cursor);
        view->insertPlainText("skip");
        QTRY_COMPARE(view->toPlainText(), "left\nright");
        QCOMPARE(edit->source(), "left<br/>right");
    }

    void visualParagraphs()
    {
        const auto path = temp.filePath("wrapped.md");
        write(path, "alpha\nbeta\n\nalpha beta\ngamma\n\n## End\n\n```txt\nline 1\nline 2\n```");
        MainWindow window;
        window.show();
        window.setMode(MainWindow::Visual);
        QVERIFY(window.openFile(path));
        auto view = window.findChild<Preview *>();
        auto edit = window.findChild<Editor *>();
        const auto first = view->document()->find("beta");
        QVERIFY(!first.isNull());
        view->setTextCursor(first);
        view->insertPlainText("B");
        QVERIFY2(edit->source().startsWith("alpha\nB\n\nalpha beta\ngamma"), qPrintable(view->toPlainText()));
        view->setTextCursor(view->document()->find("gamma"));
        view->insertPlainText("C");
        QVERIFY(edit->source().startsWith("alpha\nB\n\nalpha beta\nC"));
        view->setTextCursor(view->document()->find("line 2"));
        view->insertPlainText("line two");
        QVERIFY(edit->source().endsWith("line 1\nline two\n```"));
        view->setTextCursor(view->document()->find("End"));
        QTest::keyClicks(view, "End #2 ");
        QTest::qWait(350);
        QTest::keyClicks(view, "after");
        QVERIFY2(edit->source().contains("## End #2 after\n"), qPrintable(edit->source()));
    }

    void saveAndCancel()
    {
        auto path = temp.filePath("save.md");
        write(path, "# First\n");
        MainWindow window;
        window.show();
        QVERIFY(window.openFile(path));
        QVERIFY(QTest::qWaitForWindowActive(&window));
        auto edit = window.findChild<Editor *>();
        edit->moveCursor(QTextCursor::End);
        edit->insertPlainText("second");
        QTest::keyClick(edit, Qt::Key_S, Qt::ControlModifier);
        QTRY_COMPARE(contents(path), "# First\nsecond");
        QVERIFY(!window.isWindowModified());
        edit->insertPlainText("modified");
        write(path, "external");
        auto cancel = [] {
            if (auto box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
                box->reject();
        };
        QTimer::singleShot(20, cancel);
        QTest::keyClick(edit, Qt::Key_S, Qt::ControlModifier);
        QCOMPARE(contents(path), "external");
        QVERIFY(window.isWindowModified());
        QTimer::singleShot(20, cancel);
        QVERIFY(!window.close());
        QCOMPARE(edit->source(), "# First\nsecondmodified");
    }
};

QTEST_MAIN(InkPageTests)
#include "test_inkpage.moc"

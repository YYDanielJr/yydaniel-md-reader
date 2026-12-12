#include "documentfile.h"
#include "editor.h"
#include "mainwindow.h"
#include "preview.h"

#include <QFile>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QScrollBar>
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
        QVERIFY(view->toPlainText().startsWith("墨页"));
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
        auto input = window.findChild<QLineEdit *>();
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

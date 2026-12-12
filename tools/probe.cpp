#include "mainwindow.h"
#include "editor.h"
#include "preview.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFileInfo>
#include <QKeyEvent>
#include <QLineEdit>
#include <QPointer>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTextTable>

#include <windows.h>
#include <psapi.h>

static quint64 cpuTicks()
{
    FILETIME start, end, kernel, user;
    if (!GetProcessTimes(GetCurrentProcess(), &start, &end, &kernel, &user))
        qFatal("Cannot query CPU time");
    auto ticks = [](FILETIME t) { return quint64(t.dwHighDateTime) << 32 | t.dwLowDateTime; };
    return ticks(kernel) + ticks(user);
}

int main(int argc, char **argv)
{
    QElapsedTimer startup;
    startup.start();
    configurePlatform();
    QApplication app(argc, argv);
    const auto args = app.arguments();
    const QStringList modes = {"source", "split", "read", "visual"};
    if (args.size() != 3 || !modes.contains(args[1]) || !QFileInfo(args[2]).isFile()
        || QFileInfo(args[2]).size() > 4 * 1024 * 1024) {
        QTextStream(stderr) << "Usage: inkpage_probe source|split|read|visual document.md (UTF-8, up to 4 MiB)\n";
        return 1;
    }
    QTemporaryDir config;
    if (!config.isValid())
        return 2;
    app.setOrganizationName("InkPageProbe");
    app.setApplicationName("Probe");
    app.setWindowIcon(appIcon());
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, config.path());
    QSettings().setValue("mode", modes.indexOf(args[1]));
    MainWindow window;
    window.resize(1160, 780);
    window.setAttribute(Qt::WA_DontShowOnScreen);
    window.show();
    QElapsedTimer timer;
    timer.start();
    if (!window.openFile(args[2]))
        return 3;
    auto *preview = window.findChild<Preview *>();
    if (preview->isRendering()) {
        QEventLoop pending;
        QObject::connect(preview, &Preview::graphicsReady, &pending, &QEventLoop::quit);
        QTimer::singleShot(15000, &pending, &QEventLoop::quit);
        pending.exec();
        if (preview->isRendering())
            return 4;
    }
    window.grab();
    const auto openMs = timer.elapsed();
    const auto startupMs = startup.elapsed();
    QTimer::singleShot(1000, &window, [&] {
        const auto image = qEnvironmentVariable("INKPAGE_PROBE_IMAGE");
        if (!image.isEmpty())
            window.grab().save(image);
        PROCESS_MEMORY_COUNTERS_EX mem{};
        mem.cb = sizeof(mem);
        if (!GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS *>(&mem), sizeof(mem)))
            qFatal("Cannot query memory");
        const auto first = cpuTicks();
        timer.restart();
        QTimer::singleShot(3000, &window, [&, mem, first] {
            const double cpuMs = (cpuTicks() - first) * 0.0001;
            QTextStream out(stdout);
            out.setRealNumberNotation(QTextStream::FixedNotation);
            out.setRealNumberPrecision(2);
            out << args[1] << " | " << QFileInfo(args[2]).size() << " bytes | startup " << startupMs
                << " ms | open " << openMs
                << " ms | private " << mem.PrivateUsage / 1048576.0
                << " MiB | working set " << mem.WorkingSetSize / 1048576.0
                << " MiB | idle CPU " << cpuMs << " ms / " << timer.elapsed() << " ms\n";
            if (args[1] == "visual" && qEnvironmentVariableIsSet("INKPAGE_PROBE_TYPING")) {
                auto *editor = window.findChild<Editor *>();
                const auto original = editor->source();
                auto frames = preview->document()->rootFrame()->childFrames();
                auto table = frames.isEmpty() ? nullptr : qobject_cast<QTextTable *>(frames.first());
                if (!table || table->rows() < 2)
                    qFatal("Typing sample must contain a table with a body row");
                auto cursor = table->cellAt(table->rows() / 2, 0).firstCursorPosition();
                preview->setTextCursor(cursor);
                QPointer<QTextDocument> initial = preview->document();
                int before = editor->sourceLength();
                auto begin = cpuTicks();
                timer.restart();
                const auto send = [preview](Qt::Key key, const QString &text = {}) {
                    QKeyEvent event(QEvent::KeyPress, key, Qt::NoModifier, text);
                    for (auto field : preview->viewport()->findChildren<QLineEdit *>()) {
                        if (!field->isHidden()) {
                            QApplication::sendEvent(field, &event);
                            return;
                        }
                    }
                    QApplication::sendEvent(preview, &event);
                };
                for (int i = 0; i < 200; ++i)
                    send(Qt::Key_A, "a");
                send(Qt::Key_Escape);
                if (editor->sourceLength() != before + 200 || !preview->textCursor().block().text().startsWith(QString(200, 'a')))
                    qFatal("Edits did not reach source");
                for (int i = 0; i < 200; ++i)
                    send(Qt::Key_Backspace, "\b");
                send(Qt::Key_Escape);
                const auto editMs = timer.elapsed();
                const double editCpuMs = (cpuTicks() - begin) * 0.0001;
                if (!initial || editor->source() != original)
                    qFatal("Source mismatch or document replacement during typing");
                out << "400 cell edits | elapsed " << editMs << " ms | CPU " << editCpuMs << " ms\n";
            }
            app.quit();
        });
    });
    return app.exec();
}

#include "appearance.h"
#include "mainwindow.h"

#include <QApplication>
#include <QDir>
#include <QLibraryInfo>
#include <QTranslator>

#ifdef Q_OS_WIN
#include <QScopeGuard>
#include <qt_windows.h>
#endif

int main(int argc, char **argv)
{
#ifdef Q_OS_WIN
    // Setup checks for this handle before replacing files. Multiple windows are allowed.
    const HANDLE running = CreateMutexW(nullptr, FALSE, L"YYDaniel.YYMarkdownReader.Running");
    const auto cleanup = qScopeGuard([running] {
        if (running)
            CloseHandle(running);
    });
#endif
    configurePlatform();
    QApplication app(argc, argv);
    app.setOrganizationName("YYDaniel");
    app.setApplicationName("YY Markdown Reader");
    app.setApplicationVersion(INKPAGE_VERSION);
    app.setApplicationDisplayName(QStringLiteral("YY Markdown阅读器"));
    app.setWindowIcon(appIcon());

    QSettings settings;
    if (!settings.contains("importedSettings")) {
        QSettings previous("YYDaniel", "InkPage");
        for (const auto &key : previous.allKeys()) {
            if (!settings.contains(key))
                settings.setValue(key, previous.value(key));
        }
        settings.setValue("importedSettings", true);
    }

    QTranslator translator;
    for (const auto &path : {QCoreApplication::applicationDirPath() + "/translations",
                             QLibraryInfo::path(QLibraryInfo::TranslationsPath)}) {
        if (translator.load("qtbase_zh_CN", path)) {
            app.installTranslator(&translator);
            break;
        }
    }

    MainWindow window;
    const QStringList args = app.arguments();
    window.show();
    if (args.size() > 1)
        window.openFile(QDir::fromNativeSeparators(args.at(1)));
    else
        window.start();
    return app.exec();
}

#include "appearance.h"
#include "mainwindow.h"

#include <QApplication>
#include <QDir>
#include <QLibraryInfo>
#include <QTranslator>

int main(int argc, char **argv)
{
    configurePlatform();
    QApplication app(argc, argv);
    app.setOrganizationName("YYDaniel");
    app.setApplicationName("YY Markdown Reader");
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

#pragma once

#include <QByteArray>
#include <QString>

struct DocumentFile {
    QString path;
    QByteArray digest;
    bool bom = false;
#ifdef Q_OS_WIN
    bool crlf = true;
#else
    bool crlf = false;
#endif

    bool read(const QString &fileName, QString &text, QString &error);
    bool changedOnDisk() const;
    bool write(const QString &fileName, QString text, QString &error);
};

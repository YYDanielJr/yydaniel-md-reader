#include "documentfile.h"

#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStringDecoder>

namespace {
constexpr auto utf8Bom = "\xef\xbb\xbf";
}

bool DocumentFile::read(const QString &fileName, QString &text, QString &error)
{
    QFile input(fileName);
    if (!input.open(QIODevice::ReadOnly)) {
        error = input.errorString();
        return false;
    }
    const QByteArray bytes = input.readAll();
    if (input.error() != QFileDevice::NoError) {
        error = input.errorString();
        return false;
    }

    QStringDecoder decoder(QStringDecoder::Utf8, QStringConverter::Flag::Stateless);
    QString decoded = decoder.decode(bytes);
    if (decoder.hasError() || decoded.contains(QChar::Null)) {
        error = QStringLiteral("请打开 UTF-8 文本文件。");
        return false;
    }
    path = QFileInfo(input).absoluteFilePath();
    digest = QCryptographicHash::hash(bytes, QCryptographicHash::Sha256);
    bom = bytes.startsWith(utf8Bom);
    const auto newline = bytes.indexOf('\n');
    crlf = newline > 0 && bytes.at(newline - 1) == '\r';
    decoded.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    decoded.replace('\r', '\n');
    text = std::move(decoded);
    return true;
}

bool DocumentFile::changedOnDisk() const
{
    if (path.isEmpty())
        return false;
    QFile current(path);
    QCryptographicHash hash(QCryptographicHash::Sha256);
    return !current.open(QIODevice::ReadOnly) || !hash.addData(&current)
        || hash.result() != digest;
}

bool DocumentFile::write(const QString &fileName, QString text, QString &error)
{
    QSaveFile output(fileName);
    if (!output.open(QIODevice::WriteOnly)) {
        error = output.errorString();
        return false;
    }
    if (crlf)
        text.replace(QStringLiteral("\n"), QStringLiteral("\r\n"));
    QByteArray bytes = text.toUtf8();
    if (bom)
        bytes.prepend(utf8Bom);

    if (output.write(bytes) != bytes.size() || !output.commit()) {
        error = output.errorString();
        return false;
    }
    path = QFileInfo(fileName).absoluteFilePath();
    digest = QCryptographicHash::hash(bytes, QCryptographicHash::Sha256);
    return true;
}

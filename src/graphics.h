#pragma once

#include "expressions.h"
#include <QCache>
#include <QImage>
#include <QObject>
#include <QTextObjectInterface>
#include <QTextFormat>
#include <QThreadPool>
#include <atomic>
#include <memory>

class QTextDocument;

struct Graphic {
    QImage image;
    QSizeF logicalSize;
};

// Owned by one preview. Only detached image data crosses the thread boundary.
class Graphics final : public QObject, public QTextObjectInterface {
    Q_OBJECT
    Q_INTERFACES(QTextObjectInterface)
public:
    static constexpr int ExpressionIndex = QTextFormat::UserProperty + 1;
    explicit Graphics(QObject *parent);
    ~Graphics() override;
    void cancel(bool releaseCache = false);
    void insert(QTextDocument *document, const ParsedMarkdown &parsed, bool dark, int zoom);
    bool busy() const { return bool(current); }
    bool installing() const { return applying; }
    QSizeF intrinsicSize(QTextDocument *doc, int pos, const QTextFormat &format) override;
    void drawObject(QPainter *painter, const QRectF &bounds, QTextDocument *doc, int pos,
                    const QTextFormat &format) override;

signals:
    void ready();

private:
    bool applying = false;
    QCache<QString, Graphic> cache;
    std::shared_ptr<std::atomic_bool> current;
    QThreadPool pool;
};

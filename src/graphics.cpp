#include "graphics.h"

#include <QCoreApplication>
#include <QLibrary>
#include <QPainter>
#include <QPointer>
#include <QSvgRenderer>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QUrl>
#include <QXmlStreamReader>

namespace {
constexpr int cacheBytes = 12 * 1024 * 1024;
constexpr int documentBytes = 16 * 1024 * 1024;
constexpr int maxPixels = 2 * 1024 * 1024;
constexpr int graphicType = QTextFormat::UserObject + 1;

class Engine {
public:
    QByteArray svg(const Expression &item, bool dark) const
    {
        if (!render || !release)
            return {};
        const auto utf8 = item.body.toUtf8();
        auto *raw = render(utf8.constData(), utf8.size(), unsigned(item.kind), dark);
        if (!raw)
            return {};
        QByteArray svg(raw);
        release(raw);
        return svg;
    }

private:
    using Render = char *(*)(const char *, size_t, unsigned, unsigned);
    using Release = void (*)(char *);
    QLibrary module{QCoreApplication::applicationDirPath() + "/" INKPAGE_RENDER_MODULE};
    Render render = reinterpret_cast<Render>(module.resolve("inkpage_render_svg"));
    Release release = reinterpret_cast<Release>(module.resolve("inkpage_free_svg"));
};

bool selfContained(const QByteArray &svg)
{
    // Do not let diagram directives introduce filesystem references into Qt SVG.
    QXmlStreamReader xml(svg);
    while (!xml.atEnd()) {
        xml.readNext();
        if (xml.isDTD())
            return false;
        if (!xml.isStartElement())
            continue;
        if (xml.name() == u"image" || xml.name() == u"script" || xml.name() == u"foreignObject")
            return false;
        for (const auto &attr : xml.attributes()) {
            if (attr.name() == u"href" && !attr.value().startsWith('#'))
                return false;
        }
    }
    return !xml.hasError();
}

Graphic rasterize(const Expression &item, bool dark, qsizetype remaining)
{
    static const Engine engine;
    auto svg = engine.svg(item, dark);
    if (svg.isEmpty() || !selfContained(svg))
        return {};
#ifdef Q_OS_WIN
    if (item.kind == ExpressionKind::Mermaid)
        svg.replace("font-family=\"Segoe UI\"", "font-family=\"Microsoft YaHei UI\"");
#endif

    QSvgRenderer renderer;
    renderer.setAnimationEnabled(false);
    if (!renderer.load(svg))
        return {};
    auto size = renderer.viewBoxF().size();
    if (!size.isValid() || size.isEmpty() || !qIsFinite(size.width()) || !qIsFinite(size.height())
        || size.width() > 16000 || size.height() > 16000)
        return {};
    // A two-times raster normally covers high DPI. Bound very wide or tall diagrams.
    const double scale = qMin(2., qMin(4096. / qMax(size.width(), size.height()),
                                       qSqrt(maxPixels / (size.width() * size.height()))));
    const auto pixels = (size * scale).toSize();
    if (pixels.isEmpty() || qint64(pixels.width()) * pixels.height() * 4 > remaining)
        return {};
    QImage image(pixels, QImage::Format_ARGB32_Premultiplied);
    if (image.isNull())
        return {};
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    renderer.render(&painter, QRectF(QPointF(), pixels));
    painter.end();
    return {image, size};
}

struct Job {
    QString key;
    Expression expression;
    Graphic graphic;
    bool cached;
};

struct Placement {
    int position;
    int job;
    int expression;
    QString fallback;
};

struct Batch {
    QList<Job> jobs;
    QList<Placement> positions;
    qsizetype remaining = documentBytes;
    int zoom;
};

void install(QTextDocument *doc, const Batch &batch, bool finished)
{
    // Before completion, all replacements keep a one-character slot. Failure text
    // can span multiple lines, so apply the final changes from the end backwards.
    QTextCursor cursor(doc);
    cursor.beginEditBlock();
    for (auto it = batch.positions.crbegin(); it != batch.positions.crend(); ++it) {
        const auto &job = batch.jobs[it->job];
        const auto &picture = job.graphic;
        if (finished && job.cached && !picture.image.isNull()
            && doc->characterAt(it->position) == QChar::ObjectReplacementCharacter)
            continue;
        const bool block = job.expression.kind != ExpressionKind::Inline;
        cursor.setPosition(it->position);
        cursor.setPosition(it->position + 1, QTextCursor::KeepAnchor);
        if (picture.image.isNull()) {
            if (finished)
                cursor.insertText(it->fallback);
            else
                cursor.insertText(QStringLiteral("…"));
            continue;
        }
        const QUrl url("inkpage:render/" + QString::number(it->job));
        doc->addResource(QTextDocument::ImageResource, url, picture.image);
        QTextCharFormat image;
        image.setObjectType(graphicType);
        image.setProperty(Graphics::ExpressionIndex, it->expression);
        image.setProperty(QTextFormat::ImageName, url.toString());
        image.setProperty(QTextFormat::ImageWidth, picture.logicalSize.width() * batch.zoom / 100.);
        image.setProperty(QTextFormat::ImageHeight, picture.logicalSize.height() * batch.zoom / 100.);
        image.setProperty(QTextFormat::ImageAltText, job.expression.body);
        image.setToolTip(job.expression.kind == ExpressionKind::Mermaid ? "Mermaid" :
                         job.expression.body.toHtmlEscaped());
        if (!block)
            image.setVerticalAlignment(QTextCharFormat::AlignMiddle);
        if (block) {
            auto format = cursor.blockFormat();
            format.setAlignment(Qt::AlignHCenter);
            format.setLineHeight(100, QTextBlockFormat::ProportionalHeight);
            cursor.setBlockFormat(format);
        }
        cursor.insertText(QString(QChar::ObjectReplacementCharacter), image);
    }
    cursor.endEditBlock();
    doc->setModified(false);
}
}

Graphics::Graphics(QObject *parent) : QObject(parent), cache(cacheBytes)
{
    pool.setMaxThreadCount(1);
    pool.setStackSize(8 * 1024 * 1024);
    pool.setExpiryTimeout(5000);
    pool.setThreadPriority(QThread::LowPriority);
}

Graphics::~Graphics()
{
    cancel();
    pool.waitForDone();
}

QSizeF Graphics::intrinsicSize(QTextDocument *doc, int, const QTextFormat &format)
{
    QSizeF size(format.doubleProperty(QTextFormat::ImageWidth), format.doubleProperty(QTextFormat::ImageHeight));
    const auto available = doc->textWidth() - 2 * doc->documentMargin();
    if (available > 0 && size.width() > available)
        size *= available / size.width();
    return size;
}

void Graphics::drawObject(QPainter *painter, const QRectF &bounds, QTextDocument *doc, int,
                          const QTextFormat &format)
{
    const QUrl url(format.stringProperty(QTextFormat::ImageName));
    const auto image = doc->resource(QTextDocument::ImageResource, url).value<QImage>();
    painter->save();
    painter->setRenderHint(QPainter::SmoothPixmapTransform);
    painter->drawImage(bounds, image);
    painter->restore();
}

void Graphics::cancel(bool releaseCache)
{
    if (current) {
        current->store(true);
        current.reset();
        pool.clear();
    }
    if (releaseCache)
        cache.clear();
}

void Graphics::insert(QTextDocument *doc, const ParsedMarkdown &parsed, bool dark, int zoom)
{
    if (parsed.expressions.isEmpty())
        return;
    doc->documentLayout()->registerHandler(graphicType, this);
    Batch batch;
    batch.zoom = zoom;
    QHash<QString, int> indices;
    bool missing = false;
    for (auto block = doc->begin(); block.isValid(); block = block.next()) {
        const auto text = block.text();
        for (int offset = 0; offset < text.size(); ++offset) {
            const int id = text.at(offset).unicode() - parsed.marker;
            if (id < 0 || id >= parsed.expressions.size())
                continue;
            const auto &expr = parsed.expressions.at(id);
            const QString key = QChar(1 + int(expr.kind) + 3 * dark) + expr.body;
            if (!indices.contains(key)) {
                const auto *hit = cache.object(key);
                indices.insert(key, batch.jobs.size());
                Job job{key, expr, {}, bool(hit)};
                if (hit && hit->image.sizeInBytes() <= batch.remaining) {
                    job.graphic = *hit;
                    batch.remaining -= hit->image.sizeInBytes();
                }
                batch.jobs.append(std::move(job));
                missing |= !hit;
            }
            batch.positions.append({block.position() + offset, indices.value(key), id, expr.fallback});
        }
    }
    install(doc, batch, !missing);
    if (!missing)
        return;
    current = std::make_shared<std::atomic_bool>(false);
    pool.start([this, ticket = current, document = QPointer(doc), dark, batch = std::move(batch)]() mutable {
        for (auto &job : batch.jobs) {
            if (ticket->load())
                return;
            if (job.cached || batch.remaining < 1024)
                continue;
            job.graphic = rasterize(job.expression, dark, batch.remaining);
            batch.remaining -= job.graphic.image.sizeInBytes();
        }
        QMetaObject::invokeMethod(this, [this, ticket, document, batch = std::move(batch)] {
            if (ticket != current || !document)
                return;
            current.reset();
            for (const auto &job : batch.jobs) {
                if (job.cached || job.graphic.image.isNull())
                    continue;
                const int cost = job.graphic.image.sizeInBytes() + 2 * job.key.size() + 128;
                cache.insert(job.key, new Graphic(job.graphic), cost);
            }
            applying = true;
            install(document, batch, true);
            applying = false;
            emit ready();
        }, Qt::QueuedConnection);
    });
}

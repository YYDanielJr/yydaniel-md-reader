#include "preview.h"
#include "liveedit.h"

#include <QAbstractTextDocumentLayout>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QImageReader>
#include <QInputMethodEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QScrollBar>
#include <QTextBlock>
#include <QTextTable>

namespace {
// Return a valid placeholder for rejected images so Qt never retries the raw URL.
class MarkdownDocument final : public QTextDocument {
public:
    MarkdownDocument(const QString &directory, QObject *parent)
        : QTextDocument(parent), root(directory)
    {
        setUndoRedoEnabled(false);
        if (!root.isEmpty())
            setBaseUrl(QUrl::fromLocalFile(QDir(root).absolutePath() + "/"));
    }

protected:
    QVariant loadResource(int type, const QUrl &url) override
    {
        const auto path = QDir::fromNativeSeparators(url.toLocalFile());
        if (type == ImageResource && !root.isEmpty() && url.isLocalFile()
            && url.host().isEmpty() && !path.startsWith("//") && remaining > 0) {
            QFileInfo file(path);
            const auto canonical = file.canonicalFilePath();
            const auto relative = QDir(root).relativeFilePath(canonical);
            if (!canonical.isEmpty() && file.isFile() && !relative.startsWith("../")
                && !QDir::isAbsolutePath(relative)) {
                QImageReader reader(canonical);
                const auto size = reader.size();
                if (size.isValid() && !size.isEmpty() && qint64(size.width()) * size.height() <= 32000000) {
                    reader.setAutoTransform(true);
                    if (size.width() > 1600 || size.height() > 1600)
                        reader.setScaledSize(size.scaled(1600, 1600, Qt::KeepAspectRatio));
                    QImage image = reader.read();
                    if (!image.isNull() && image.sizeInBytes() <= remaining) {
                        remaining -= image.sizeInBytes();
                        // Layout and painting request the same URL. Charge it only once.
                        addResource(type, url, image);
                        return image;
                    }
                }
            }
        }
        static const QImage missing = glyph(Glyph::Image, QColor("#909aaa")).pixmap(18).toImage();
        addResource(type, url, missing);
        return missing;
    }

private:
    QString root;
    qsizetype remaining = 24 * 1024 * 1024;
};

// Qt resolves Markdown structure first. In particular, a physical newline can
// become a space, start another block or belong to a table/list/quoted code.
// Only marked tags in prose turn into a line separator within the same block.
void resolveBreaks(QTextDocument *doc, const ParsedMarkdown &parsed)
{
    if (parsed.breaks.isEmpty())
        return;
    const QChar tag(parsed.breakMarker), ending(char16_t(parsed.breakMarker + 1));
    QTextCursor cursor(doc);
    cursor.beginEditBlock();
    for (auto block = doc->begin(); block.isValid(); block = block.next()) {
        const auto text = block.text();
        if (!text.contains(tag) && !text.contains(ending))
            continue;
        const auto format = block.blockFormat();
        const bool code = format.hasProperty(QTextFormat::BlockCodeFence)
            || format.hasProperty(QTextFormat::BlockCodeLanguage);
        // Work backwards so positions in the original block stay valid.
        for (int i = int(text.size()) - 1; i >= 0; --i) {
            if (text[i] != tag && text[i] != ending)
                continue;
            const int length = breakTagLength(QStringView(text).sliced(i));
            if (!length)
                continue;
            cursor.setPosition(block.position() + i + 1);
            const bool literal = code || cursor.charFormat().fontFixedPitch();
            int stop = i + 1;
            if (!literal) {
                stop = i + length;
                if (text[i] == ending && stop < text.size() && text[stop] == ' ')
                    ++stop;
            }
            cursor.setPosition(block.position() + stop);
            cursor.setPosition(block.position() + i, QTextCursor::KeepAnchor);
            cursor.insertText(literal ? QChar('<') : QChar(QChar::LineSeparator));
        }
    }
    cursor.endEditBlock();
}

void styleTable(QTextTable *table, const Colors &colors)
{
    auto format = table->format();
    format.setBorder(1);
    format.setBorderBrush(colors.edge);
    format.setBorderStyle(QTextFrameFormat::BorderStyle_Solid);
    format.setBorderCollapse(true);
    format.setCellPadding(7);
    format.setCellSpacing(0);
    format.setWidth(QTextLength(QTextLength::PercentageLength, 100));
    table->setFormat(format);
    for (int col = 0; col < table->columns(); ++col) {
        auto cell = table->cellAt(0, col);
        auto header = cell.format();
        header.setBackground(colors.code);
        header.setFontWeight(QFont::DemiBold);
        cell.setFormat(header);
    }
}

void styleBlocks(QTextDocument *doc, const Colors &colors, int pixels)
{
    const auto fixed = colors.look.sourceFont(pixels - 1);
    QTextCursor cursor(doc);
    cursor.beginEditBlock();
    for (auto *frame : doc->rootFrame()->childFrames()) {
        if (auto table = qobject_cast<QTextTable *>(frame))
            styleTable(table, colors);
    }
    const bool compact = doc->blockCount() > 6000 || doc->characterCount() > 300000;
    for (auto block = doc->begin(); block.isValid(); block = block.next()) {
        auto fmt = block.blockFormat();
        const int level = fmt.headingLevel();
        const bool quote = fmt.intProperty(QTextFormat::BlockQuoteLevel) > 0;
        const bool code = fmt.hasProperty(QTextFormat::BlockCodeFence)
            || fmt.hasProperty(QTextFormat::BlockCodeLanguage);
        const bool containsImage = block.text().contains(QChar::ObjectReplacementCharacter);
        if (compact && colors.look.lineHeight == 132 && !level && !code && !quote && !containsImage)
            continue;
        cursor.setPosition(block.position());
        const bool list = block.textList();
        const bool inTable = cursor.currentTable();
        fmt.setLineHeight(code || containsImage ? 100 : inTable ? 110 : level ? 118 : colors.look.lineHeight,
                          QTextBlockFormat::ProportionalHeight);
        fmt.setTopMargin(block.position() == 0 || inTable ? 0 : level ? 20 : code ? 0 : list ? 2 : 9);
        fmt.setBottomMargin(inTable || code ? 0 : list ? 3 : 8);
        if (quote) {
            fmt.setLeftMargin(18);
            fmt.setIndent(0);
        }
        if (code) {
            fmt.setLeftMargin(12);
            fmt.setRightMargin(12);
            fmt.setBackground(colors.code);
            fmt.setNonBreakableLines(false);
        }
        cursor.setBlockFormat(fmt);
        if (quote || code) {
            QTextCharFormat chars;
            if (quote)
                chars.setForeground(colors.muted);
            if (code) {
                chars.setFontFamilies(fixed.families());
                chars.setProperty(QTextFormat::FontPixelSize, fixed.pixelSize());
                chars.setForeground(colors.green);
            }
            cursor.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
            cursor.mergeCharFormat(chars);
        }
        if (code)
            continue;

        // Formatting can merge adjacent fragments. Collect ranges before editing them.
        struct Span { int position, length; QTextCharFormat style; };
        QList<Span> spans;
        for (auto it = block.begin(); !it.atEnd(); ++it) {
            const auto part = it.fragment();
            const auto format = part.charFormat();
            auto style = format;
            if (level) {
                constexpr double scales[] = {1, 1.92, 1.42, 1.24, 1.12, 1.05, 1};
                style.clearProperty(QTextFormat::FontSizeAdjustment);
                style.clearProperty(QTextFormat::FontPointSize);
                style.setProperty(QTextFormat::FontPixelSize, qRound(pixels * scales[qBound(1, level, 6)]));
                style.setFontWeight(QFont::Bold);
            }
            if (format.isImageFormat()) {
                style.setProperty(QTextFormat::ImageMaxWidth,
                                  QTextLength(QTextLength::PercentageLength, 100));
            } else if (format.isAnchor()) {
                style.setForeground(colors.accent);
                style.setFontUnderline(true);
            } else if (format.fontFixedPitch()) {
                style.setBackground(colors.code);
                style.setForeground(colors.green);
                style.setFontFamilies(fixed.families());
            } else if (!level) {
                continue;
            }
            spans.append({part.position(), part.length(), style});
        }
        for (const auto &span : spans) {
            cursor.setPosition(span.position);
            cursor.setPosition(span.position + span.length, QTextCursor::KeepAnchor);
            cursor.setCharFormat(span.style);
        }
    }
    cursor.endEditBlock();
}
}

// Keep the guides outside the scrolling document. Dragging only moves these
// widgets, so even a long document needs a single reflow on release.
class Preview::WidthGrip final : public QWidget {
public:
    WidthGrip(Preview *view, int direction) : QWidget(view), view(view), direction(direction)
    {
        setObjectName(direction < 0 ? "leftWidthGrip" : "rightWidthGrip");
        setAccessibleName(direction < 0 ? "预览左边界" : "预览右边界");
        setCursor(Qt::SizeHorCursor);
        setToolTip("拖动调整预览宽度，双击恢复默认");
    }

protected:
    bool event(QEvent *event) override
    {
        if (start && (event->type() == QEvent::UngrabMouse || event->type() == QEvent::WindowDeactivate
                      || event->type() == QEvent::Hide)) {
            start = 0;
            view->hideWidthGuide();
        }
        return QWidget::event(event);
    }

    void enterEvent(QEnterEvent *) override { update(); }
    void leaveEvent(QEvent *) override { update(); }
    void paintEvent(QPaintEvent *) override
    {
        if (!underMouse() && view->widthLabel->isHidden())
            return;
        QPainter p(this);
        const int x = width() / 2;
        auto color = view->colors.accent;
        p.fillRect(x - 2, (height() - 40) / 2, 4, 40, color);
        color.setAlpha(110);
        p.fillRect(x, 0, 1, height(), color);
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() != Qt::LeftButton)
            return;
        origin = event->globalPosition().toPoint().x();
        start = view->viewport()->width();
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        if (!start || !event->buttons().testFlag(Qt::LeftButton))
            return;
        view->showWidthGuide(draggedPercent(event));
    }

    void mouseReleaseEvent(QMouseEvent *event) override
    {
        if (!start || event->button() != Qt::LeftButton)
            return;
        const int percent = draggedPercent(event);
        start = 0;
        view->hideWidthGuide();
        if (percent != view->colors.look.pageWidthPercent)
            emit view->pageWidthRequested(percent);
    }

    void mouseDoubleClickEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton)
            emit view->pageWidthRequested(Appearance::defaultWidthPercent);
    }

private:
    int draggedPercent(QMouseEvent *event) const
    {
        const int delta = event->globalPosition().toPoint().x() - origin;
        const int available = view->availableWidth();
        if (!delta || !available)
            return view->colors.look.pageWidthPercent;
        const int percent = qRound(100.0 * (start + 2 * direction * delta) / available);
        return qBound(Appearance::minWidthPercent, percent, 100);
    }

    Preview *view;
    const int direction;
    int start = 0, origin = 0;
};

Preview::Preview(QWidget *parent) : QTextBrowser(parent)
{
    widthLabel = new QLabel(this);
    widthLabel->setObjectName("widthLabel");
    widthLabel->hide();
    leftGrip = new WidthGrip(this, -1);
    rightGrip = new WidthGrip(this, 1);
    setFrameShape(QFrame::NoFrame);
    setOpenLinks(false);
    setOpenExternalLinks(false);
    setAcceptDrops(false);
    setAcceptRichText(false);
    setPlaceholderText(QStringLiteral("预览"));
    connect(&graphics, &Graphics::ready, this, &Preview::graphicsReady);
    connect(this, &QTextBrowser::anchorClicked, this, [this](const QUrl &url) {
        if (url.scheme() == "https" || url.scheme() == "http") {
            QDesktopServices::openUrl(url);
        } else if (url.hasFragment() && (url.path().isEmpty() || url.path() == document()->baseUrl().path())) {
            const auto target = url.fragment(QUrl::FullyDecoded).toLower();
            for (auto block = document()->begin(); block.isValid(); block = block.next()) {
                if (block.blockFormat().headingLevel()
                    && block.text().toLower().replace(' ', '-') == target) {
                    jumpTo(block);
                    break;
                }
            }
        } else if (url.isLocalFile() && url.host().isEmpty()) {
            const QFileInfo file(url.toLocalFile());
            const auto ext = file.suffix().toLower();
            if (ext == "md" || ext == "markdown" || ext == "txt")
                emit openRequested(file.absoluteFilePath());
        }
    });
}

void Preview::render(const QString &source, const QString &directory, const Colors &theme, int zoom,
                     LiveEdit *live)
{
    auto parsed = extractExpressions(source);
    if (live)
        live->prepare(parsed, source);
    graphics.cancel(parsed.expressions.isEmpty());
    colors = theme;
    updateMargins();
    auto doc = new MarkdownDocument(directory, this);
    doc->setLayoutEnabled(false);
    const int pixels = qRound(colors.look.bodySize * zoom / 100.);
    doc->setDefaultFont(colors.look.bodyFont(pixels));
    doc->setDocumentMargin(26);
    doc->setIndentWidth(26);
    const QTextDocument::MarkdownFeatures dialect = QTextDocument::MarkdownDialectGitHub;
    doc->setMarkdown(parsed.markdown, dialect | QTextDocument::MarkdownNoHTML);
    resolveBreaks(doc, parsed);
    if (live)
        live->mapBlocks(doc, parsed);
    styleBlocks(doc, theme, pixels);
    graphics.insert(doc, parsed, theme.paper.lightness() < 128, qRound(zoom * colors.look.bodySize / 17.));
    doc->setModified(false);
    doc->setLayoutEnabled(true);
    replaceDocument(doc);
    if (live)
        live->attach();
}

void Preview::replaceDocument(QTextDocument *next)
{
    inPreedit = false;
    // QTextEdit owns its initial document, but not documents supplied by callers.
    QPointer<QTextDocument> old = document();
    setDocument(next);
    if (old && old->parent() == this)
        delete old;
}

void Preview::inputMethodEvent(QInputMethodEvent *event)
{
    const bool wasComposing = inPreedit;
    inPreedit = !event->preeditString().isEmpty();
    imeText = textCursor().block().text();
    if (imeText.isNull())
        imeText = QStringLiteral("");
    QTextBrowser::inputMethodEvent(event);
    imeText.clear();
    if (wasComposing && !inPreedit)
        emit compositionFinished();
}

void Preview::release()
{
    graphics.cancel(true);
    replaceDocument(new QTextDocument(this));
}

void Preview::jumpTo(const QTextBlock &block)
{
    setTextCursor(QTextCursor(block));
    const auto top = document()->documentLayout()->blockBoundingRect(block).top();
    verticalScrollBar()->setValue(qRound(top) - 20);
}

void Preview::showHeading(int index)
{
    for (auto block = document()->begin(); block.isValid(); block = block.next()) {
        if (block.blockFormat().headingLevel() && index-- == 0) {
            jumpTo(block);
            return;
        }
    }
}

int Preview::availableWidth() const
{
    // Include our own gutters, but exclude the vertical scroll bar. Basing the
    // next width on the reduced viewport alone would shrink it on every resize.
    const auto margins = viewportMargins();
    return qMin(width(), viewport()->width() + margins.left() + margins.right());
}

int Preview::columnWidth(int percent) const
{
    const int available = availableWidth();
    // Leave space for text inside the document padding in a narrow split pane.
    return qMin(available, qMax(120, qRound(available * percent / 100.0)));
}

void Preview::showWidthGuide(int percent)
{
    widthLabel->setText(QString::number(percent) + "%");
    widthLabel->adjustSize();
    widthLabel->move((width() - widthLabel->width()) / 2, 12);
    widthLabel->show();
    positionGrips(columnWidth(percent));
}

void Preview::hideWidthGuide()
{
    if (widthLabel->isHidden())
        return;
    widthLabel->hide();
    updateMargins();
}

void Preview::setPageWidth(int percent)
{
    colors.look.pageWidthPercent = percent;
    // Anchor the first visible line without changing the selection or caret.
    auto bar = verticalScrollBar();
    const auto anchor = cursorForPosition({0, 0});
    const int top = cursorRect(anchor).top();
    const bool atStart = bar->value() == 0;
    updateMargins();
    bar->setValue(atStart ? 0 : bar->value() + cursorRect(anchor).top() - top);
}

void Preview::positionGrips(int pixels)
{
    constexpr int gripWidth = 16;
    const auto area = viewport()->geometry().marginsAdded(viewportMargins());
    const int spare = qMax(0, area.width() - pixels);
    // Normally use the document's 26 px padding. When content scrolls
    // horizontally, keep the grips outside the viewport so cells stay editable.
    const bool overflow = horizontalScrollBar()->isVisibleTo(this);
    const int inset = overflow ? -qMin(gripWidth, spare / 2) : 4;
    const bool room = !overflow || spare >= 2 * gripWidth || !widthLabel->isHidden();
    leftGrip->setGeometry(area.left() + spare / 2 + inset, area.top(), gripWidth, area.height());
    rightGrip->setGeometry(area.right() + 1 - (spare - spare / 2) - inset - gripWidth,
                           area.top(), gripWidth, area.height());
    const bool visible = room && columnWidth(Appearance::minWidthPercent) < area.width();
    for (auto grip : {leftGrip, rightGrip}) {
        grip->setVisible(visible);
        grip->update();
    }
}

void Preview::updateMargins()
{
    const int pixels = columnWidth(colors.look.pageWidthPercent);
    const int spare = availableWidth() - pixels;
    const QMargins margins(spare / 2, 0, spare - spare / 2, 0);
    if (viewportMargins() != margins)
        setViewportMargins(margins);
    positionGrips(pixels);
}

void Preview::resizeEvent(QResizeEvent *event)
{
    updateMargins();
    QTextBrowser::resizeEvent(event);
}

void Preview::paintEvent(QPaintEvent *event)
{
    QTextBrowser::paintEvent(event);
    QPainter painter(viewport());
    auto block = cursorForPosition(event->rect().topLeft()).block();
    const auto last = cursorForPosition(event->rect().bottomRight()).block();
    for (; block.isValid() && block.position() <= last.position(); block = block.next()) {
        if (block.blockFormat().intProperty(QTextFormat::BlockQuoteLevel)) {
            auto rect = document()->documentLayout()->blockBoundingRect(block);
            rect.translate(-horizontalScrollBar()->value(), -verticalScrollBar()->value());
            painter.fillRect(QRectF(rect.left(), rect.top(), 3, rect.height()), colors.accent);
        }
    }
}

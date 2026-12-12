#include "editor.h"

#include <QKeyEvent>
#include <QMimeData>
#include <QPainter>
#include <QRegularExpression>
#include <QSyntaxHighlighter>
#include <QTextBlock>

// Zero denotes prose. A signed length identifies an open backtick or tilde fence.
int fenceState(QStringView line, int state)
{
    int i = 0;
    while (i < line.size() && i < 3 && line[i] == ' ')
        ++i;
    line = line.sliced(i);
    if (line.size() < 3 || (line[0] != '~' && line[0] != QChar(96)))
        return state;
    int n = 1;
    while (n < line.size() && line[n] == line[0])
        ++n;
    if (n < 3)
        return state;
    const int marker = line[0] == '~' ? -n : n;
    if (!state)
        return marker;
    if ((state < 0) == (marker < 0) && n >= qAbs(state) && line.sliced(n).trimmed().isEmpty())
        return 0;
    return state;
}

namespace {
const QRegularExpression heading(R"(^ {0,3}(#{1,6})[ \t]+(.+)$)");

class Highlighter final : public QSyntaxHighlighter {
public:
    explicit Highlighter(QObject *owner) : QSyntaxHighlighter(owner) {}
    Colors colors;

private:
    void highlightBlock(const QString &text) override
    {
        int old = previousBlockState();
        if (old == -1)
            old = 0;
        const int state = fenceState(text, old);
        setCurrentBlockState(state);
        if (text.isEmpty() || text.size() > 8192)
            return;
        if (old || state) {
            setFormat(0, text.size(), old == state ? colors.green : colors.violet);
            return;
        }

        static const QRegularExpression list(R"(^\s*(?:[-*+] (?:\[[xX ]\] )?|\d+[.)] |>\s?))");
        static const QRegularExpression spans(
            R"((\x60[^\x60]+\x60)|(!?\[[^\]]*\]\([^)]*\))|(\*\*[^*]+\*\*)|(\*[^*]+\*)|(~~[^~]+~~))");
        if (heading.match(text).hasMatch()) {
            QTextCharFormat fmt;
            fmt.setForeground(colors.accent);
            fmt.setFontWeight(QFont::Bold);
            setFormat(0, text.size(), fmt);
        } else if (const auto prefix = list.match(text); prefix.hasMatch()) {
            setFormat(0, prefix.capturedLength(), colors.accent);
        }
        for (const auto &span : spans.globalMatch(text)) {
            QTextCharFormat fmt;
            switch (span.lastCapturedIndex()) {
            case 1: fmt.setForeground(colors.green); fmt.setBackground(colors.code); break;
            case 2: fmt.setForeground(colors.violet); break;
            case 3: fmt.setFontWeight(QFont::Bold); break;
            case 4: fmt.setFontItalic(true); break;
            case 5: fmt.setFontStrikeOut(true); fmt.setForeground(colors.muted); break;
            }
            setFormat(span.capturedStart(), span.capturedLength(), fmt);
        }
    }
};
}

Editor::Editor(QWidget *parent) : QPlainTextEdit(parent), gutter(new QWidget(this)),
                                  highlighter(new Highlighter(this))
{
    setPlaceholderText(QStringLiteral("输入 Markdown…"));
    setFrameShape(QFrame::NoFrame);
    document()->setDocumentMargin(14);
    gutter->installEventFilter(this);
    connect(this, &QPlainTextEdit::blockCountChanged, this, &Editor::resizeGutter);
    connect(this, &QPlainTextEdit::updateRequest, this, [this](const QRect &rect, int dy) {
        if (dy)
            gutter->scroll(0, dy);
        else
            gutter->update(0, rect.y(), gutter->width(), rect.height());
    });
    connect(this, &QPlainTextEdit::cursorPositionChanged, this, &Editor::highlightLine);
}

void Editor::setAppearance(const Colors &theme, int zoom)
{
    colors = theme;
    setFont(theme.look.sourceFont(qRound(theme.look.sourceSize * zoom / 100.0)));
    setTabStopDistance(fontMetrics().horizontalAdvance(' ') * 4);
    gutter->setFont(codeFont(qMax(11, qMin(20, font().pixelSize() - 2))));
    static_cast<Highlighter *>(highlighter)->colors = theme;
    if (highlighter->document())
        highlighter->rehighlight();
    resizeGutter();
    highlightLine();
}

void Editor::loadText(const QString &text, bool defer)
{
    highlighter->setDocument(nullptr);
    deferred.reset();
    if (defer)
        deferred = text;
    setPlainText(defer ? QString() : text);
    updateHighlighting();
    document()->setModified(false);
}

void Editor::ensureLoaded()
{
    if (deferred) {
        const QString text = std::move(*deferred);
        loadText(text);
    }
}

qsizetype Editor::sourceLength() const
{
    return deferred ? deferred->size() : document()->characterCount() - 1;
}

void Editor::updateHighlighting()
{
    const bool enabled = !deferred && document()->characterCount() <= 512 * 1024 && blockCount() <= 12000;
    if (enabled != bool(highlighter->document()))
        highlighter->setDocument(enabled ? document() : nullptr);
}

QString Editor::source() const
{
    if (deferred)
        return *deferred;
    // toPlainText() converts non-breaking spaces to plain spaces.
    QString text = document()->toRawText();
    text.replace(QChar::ParagraphSeparator, '\n');
    return text;
}

QList<Heading> Editor::headings() const
{
    QList<Heading> result;
    int state = 0;
    const auto inspect = [&](QStringView text, int position) {
        state = fenceState(text, state);
        if (state || !text.left(4).contains('#'))
            return;
        auto match = heading.matchView(text);
        if (match.hasMatch())
            result.append({position, int(match.capturedLength(1)), match.captured(2).trimmed()});
    };
    if (deferred) {
        int offset = 0;
        for (auto line : QStringView(*deferred).tokenize(u'\n')) {
            inspect(line, offset);
            offset += line.size() + 1;
        }
    } else {
        for (auto block = document()->begin(); block.isValid(); block = block.next())
            inspect(block.text(), block.position());
    }
    return result;
}

void Editor::wrap(const QString &left, const QString &right, const QString &placeholder)
{
    auto cursor = textCursor();
    int start = cursor.selectionStart();
    const int end = cursor.selectionEnd();
    QString body = cursor.hasSelection() ? cursor.selectedText() : placeholder;
    QTextCursor around(document());
    const bool fits = start >= left.size() && end + right.size() < document()->characterCount();
    if (fits) {
        around.setPosition(start - left.size());
        around.setPosition(end + right.size(), QTextCursor::KeepAnchor);
    }
    if (fits && cursor.hasSelection() && around.selectedText() == left + body + right) {
        start -= left.size();
        cursor = around;
        cursor.insertText(body);
    } else {
        cursor.insertText(left + body + right);
        start += left.size();
    }
    cursor.setPosition(start);
    cursor.setPosition(start + body.size(), QTextCursor::KeepAnchor);
    setTextCursor(cursor);
    setFocus();
}

void Editor::prefixLines(const QString &prefix, bool isHeading)
{
    QTextCursor cursor = textCursor();
    const int first = document()->findBlock(cursor.selectionStart()).blockNumber();
    const int last = document()->findBlock(qMax(cursor.selectionStart(), cursor.selectionEnd() - 1)).blockNumber();
    cursor.beginEditBlock();
    for (int i = first; i <= last; ++i) {
        const auto block = document()->findBlockByNumber(i);
        const auto line = block.text();
        QTextCursor edit(block);
        int remove = 0;
        if (isHeading) {
            static const QRegularExpression hashes(R"(^#{1,6}[ \t]+)");
            remove = qMax(0, int(hashes.match(line).capturedLength()));
        } else if (line.startsWith(prefix)) {
            remove = prefix.size();
        }
        edit.setPosition(block.position() + remove, QTextCursor::KeepAnchor);
        edit.insertText(remove && !isHeading ? QString() : prefix);
    }
    cursor.endEditBlock();
    setTextCursor(cursor);
    setFocus();
}

void Editor::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Return && event->modifiers() == Qt::NoModifier
        && !textCursor().hasSelection() && textCursor().atBlockEnd()) {
        static const QRegularExpression item(R"(^(\s*)([-*+] |>\s|\d{1,9}[.)] )(\[[xX ]\] )?(.*)$)");
        auto cursor = textCursor();
        const auto match = item.match(cursor.block().text());
        if (match.hasMatch() && (cursor.block().userState() == 0 || cursor.block().userState() == -1)) {
            if (match.captured(4).trimmed().isEmpty()) {
                cursor.movePosition(QTextCursor::StartOfBlock, QTextCursor::KeepAnchor);
                cursor.removeSelectedText();
            } else {
                QString marker = match.captured(2);
                if (marker.front().isDigit())
                    marker = QString::number(marker.chopped(2).toLongLong() + 1) + marker.right(2);
                cursor.insertText("\n" + match.captured(1) + marker + (match.hasCaptured(3) ? "[ ] " : ""));
            }
            setTextCursor(cursor);
            return;
        }
    }
    QPlainTextEdit::keyPressEvent(event);
}

bool Editor::canInsertFromMimeData(const QMimeData *source) const
{
    if (source->hasUrls() && source->urls().value(0).isLocalFile())
        return false;
    return QPlainTextEdit::canInsertFromMimeData(source);
}

void Editor::insertFromMimeData(const QMimeData *source)
{
    if (source->hasText() && highlighter->document()) {
        const auto text = source->text();
        if (text.size() + document()->characterCount() > 512 * 1024
            || text.count('\n') + blockCount() > 12000)
            highlighter->setDocument(nullptr);
    }
    QPlainTextEdit::insertFromMimeData(source);
    updateHighlighting();
}

void Editor::highlightLine()
{
    QTextEdit::ExtraSelection line;
    line.cursor = textCursor();
    line.cursor.clearSelection();
    auto fill = colors.code;
    if (!colors.look.image.isNull())
        fill.setAlpha(135);
    line.format.setBackground(fill);
    line.format.setProperty(QTextFormat::FullWidthSelection, true);
    setExtraSelections({line});
    gutter->update();
}

void Editor::resizeGutter()
{
    const int digits = qMax(2, int(QString::number(blockCount()).size()));
    const int width = colors.look.lineNumbers ? 20 + gutter->fontMetrics().horizontalAdvance('0') * digits : 0;
    gutter->setVisible(width > 0);
    if (viewportMargins().left() != width)
        setViewportMargins(width, 0, 0, 0);
    gutter->setGeometry(0, 0, width, height());
    gutter->update();
}

void Editor::resizeEvent(QResizeEvent *event)
{
    QPlainTextEdit::resizeEvent(event);
    resizeGutter();
}

bool Editor::eventFilter(QObject *target, QEvent *event)
{
    if (target != gutter || event->type() != QEvent::Paint)
        return QPlainTextEdit::eventFilter(target, event);

    QPainter painter(gutter);
    painter.fillRect(gutter->rect(), colors.paper);
    const int active = textCursor().blockNumber();
    const auto bottom = static_cast<QPaintEvent *>(event)->rect().bottom();
    for (auto block = firstVisibleBlock(); block.isValid(); block = block.next()) {
        const auto top = blockBoundingGeometry(block).translated(contentOffset()).top();
        if (top > bottom)
            break;
        painter.setPen(block.blockNumber() == active ? colors.accent : colors.subtle);
        painter.drawText(0, qRound(top), gutter->width() - 3, fontMetrics().height(),
                         Qt::AlignRight | Qt::AlignVCenter, QString::number(block.blockNumber() + 1));
    }
    return true;
}

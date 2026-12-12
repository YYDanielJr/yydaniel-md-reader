#include "liveedit.h"

#include "editor.h"
#include "preview.h"

#include <QKeyEvent>
#include <QMouseEvent>
#include <QRegularExpression>
#include <QScopedValueRollback>
#include <QTextTable>
#include <QTimer>
#include <vector>

namespace {
// Positions are relative to the two blocks. QTextBlock follows changes earlier
// in its document, so typing doesn't have to walk the rest of the file.
struct Run {
    int visible, raw, length;
};

struct Line : QTextBlockUserData {
    QTextBlock source;
    QList<Run> runs;
    int length = 0;
    bool code = false;

    QTextBlock lastBlock() const
    {
        const auto &last = runs.last();
        return source.document()->findBlock(source.position() + last.raw + last.length);
    }

    int runAt(int start, int count) const
    {
        for (int i = 0; i < runs.size(); ++i) {
            const auto &r = runs.at(i);
            if (start >= r.visible && start + count <= r.visible + r.length)
                return i;
        }
        return -1;
    }

    int position(int run, int offset) const
    {
        const auto &r = runs.at(run);
        return source.position() + r.raw + offset - r.visible;
    }
};

Line *mapping(const QTextBlock &block)
{
    return dynamic_cast<Line *>(block.userData());
}

const QRegularExpression prefix(
    R"(^ {0,3}(?:> ?)*(?:#{1,6}[ \t]+|(?:[-+*]|\d{1,9}[.)])[ \t]+(?:\[[xX ]\][ \t]+)?)?)");

// Never match the first half of a soft-wrapped paragraph to an identical
// standalone line elsewhere. Only coalesce ordinary continuation lines.
bool continues(const QString &text)
{
    static const QRegularExpression boundary(
        R"(^\s*(?:$|#{1,6}(?:\s|$)|>|(?:[-+*]|\d{1,9}[.)])(?:\s|$)|\x60{3}|~{3}|[-=*_]{3,}\s*$|\$\$|\\\[|\|))");
    return !boundary.match(text).hasMatch();
}

// Project only known literal spans. Layout, delimiters, link targets and
// formula objects have no writable range. A line must match Qt in full.
QString project(Line &line, const QString &text, const ParsedMarkdown &parsed, int expression)
{
    const auto raw = QStringView(text);
    QString visible;
    const auto append = [&](int from, int end) {
        if (end <= from)
            return;
        line.runs.append({int(visible.size()), from, end - from});
        visible += raw.sliced(from, end - from);
    };
    if (line.code) {
        append(0, text.size());
        line.length = visible.size();
        return visible;
    }
    static const QRegularExpression token(
        R"((?:\*\*([^*\n]+)\*\*|__([^_\n]+)__|\*([^*\n]+)\*|_([^_\n]+)_|~~([^~\n]+)~~|\x60([^\x60]+)\x60|\[([^\]\n]+)\]\([^)\n]*\)))");
    const int begin = prefix.match(text).capturedEnd();
    int end = text.size();
    while (end > begin && text.at(end - 1).isSpace())
        --end;
    int at = begin;
    const auto part = [&](int stop) {
        for (const auto &match : token.globalMatchView(raw.left(stop), at)) {
            append(at, match.capturedStart());
            const int group = match.lastCapturedIndex();
            append(match.capturedStart(group), match.capturedEnd(group));
            at = match.capturedEnd();
        }
        append(at, stop);
    };
    const int base = line.source.position();
    while (expression < parsed.expressions.size()) {
        const auto &item = parsed.expressions.at(expression);
        if (item.start >= base + end)
            break;
        if (item.kind != ExpressionKind::Inline || item.start < base + at || item.end > base + end)
            return {};
        part(item.start - base);
        visible += QChar(char16_t(parsed.marker + expression));
        at = item.end - base;
        ++expression;
    }
    part(end);
    line.length = visible.size();
    return visible;
}

bool codeBlock(QTextBlock block)
{
    auto fmt = block.blockFormat();
    return fmt.hasProperty(QTextFormat::BlockCodeFence) || fmt.hasProperty(QTextFormat::BlockCodeLanguage);
}

QTextCursor rangeAt(const QTextBlock &block, int start, int count)
{
    auto line = mapping(block);
    if (!line || !line->source.isValid() || block.length() - 1 != line->length)
        return {};
    int i = line->runAt(start, count);
    if (i < 0)
        return {};
    QTextCursor cursor(line->source);
    int pos = line->position(i, start);
    cursor.setPosition(pos);
    cursor.setPosition(pos + count, QTextCursor::KeepAnchor);
    return cursor;
}
}

LiveEdit::LiveEdit(Editor *editor, Preview *preview)
    : QObject(preview), source(editor), view(preview)
{
    view->installEventFilter(this);
    view->viewport()->installEventFilter(this);
}

void LiveEdit::setEnabled(bool enabled)
{
    active = enabled;
    disconnect(changes);
    view->setTextInteractionFlags(enabled ? Qt::TextEditorInteraction : Qt::TextBrowserInteraction);
    view->setPlaceholderText(enabled ? "输入 Markdown…" : "预览");
    view->setFocusPolicy(Qt::StrongFocus);
}

void LiveEdit::prepare(ParsedMarkdown &parsed, const QString &sourceText)
{
    // Markdown collapses blank paragraphs. Keep the insertion line alive
    // across reflow, without putting a placeholder in the actual file.
    marker.clear();
    caretLine = source->textCursor().block();
    const auto text = caretLine.text();
    if (prefix.match(text).capturedLength() != text.size())
        return;
    int offset = caretLine.position() + text.size();
    for (const auto &item : parsed.expressions) {
        if (item.start >= caretLine.position() + caretLine.length())
            break;
        if (item.end > caretLine.position())
            return;
        offset += (item.kind == ExpressionKind::Inline ? 1 : 5) - (item.end - item.start);
    }
    if (sourceText.isEmpty() || offset < 0 || offset > parsed.markdown.size())
        return;
    marker = QStringLiteral("\uf8ffYY\uf8fe");
    while (parsed.markdown.contains(marker))
        marker += marker;
    parsed.markdown.insert(offset, marker);
}

void LiveEdit::mapBlocks(QTextDocument *doc, const ParsedMarkdown &parsed)
{
    // Match repeated paragraphs in document order only if the counts agree.
    // Ambiguous and transformed blocks stay protected.
    struct Group {
        QList<QTextBlock> rendered;
        QList<int> original;
    };
    QHash<QString, Group> groups;
    std::vector<std::unique_ptr<Line>> candidates;
    for (auto block = doc->begin(); block.isValid(); block = block.next()) {
        auto text = block.text();
        if (text.isEmpty() && !doc->isEmpty())
            continue;
        if (QTextCursor(block).currentTable())
            continue;
        groups[text].rendered.append(block);
    }

    int expression = 0, fence = 0;
    auto advance = [&](int position) {
        while (expression < parsed.expressions.size() && parsed.expressions.at(expression).end <= position)
            ++expression;
    };
    for (auto block = source->document()->begin(); block.isValid(); block = block.next()) {
        const auto text = block.text();
        const int next = fenceState(text, fence);
        if (next != fence) {
            fence = next;
            continue;
        }
        if (text.size() > 65536)
            continue;
        advance(block.position());
        if (block == caretLine && (!marker.isEmpty() || source->document()->isEmpty())) {
            auto it = groups.find(marker);
            if (it != groups.end() && it->rendered.size() == 1) {
                auto rendered = it->rendered.first();
                if (!marker.isEmpty()) {
                    QTextCursor cursor(rendered);
                    cursor.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
                    cursor.removeSelectedText();
                }
                auto line = new Line;
                line->source = block;
                line->code = fence;
                line->runs.append({0, int(text.size()), 0});
                rendered.setUserData(line);
                groups.erase(it);
            }
            continue;
        }
        if (text.isEmpty())
            continue;
        auto line = std::make_unique<Line>();
        line->source = block;
        line->code = fence;
        auto visible = project(*line, text, parsed, expression);
        if (!fence && continues(text) && !visible.isEmpty()) {
            while (block.next().isValid() && visible.size() < 65536) {
                auto nextText = block.next().text();
                if (nextText.size() > 65536 || !continues(nextText))
                    break;
                block = block.next();
                advance(block.position());
                Line tail;
                tail.source = block;
                const auto part = project(tail, nextText, parsed, expression);
                if (part.isEmpty()) {
                    visible.clear();
                    break;
                }
                visible += ' ';
                for (auto run : std::as_const(tail.runs)) {
                    run.visible += visible.size();
                    run.raw += block.position() - line->source.position();
                    line->runs.append(run);
                }
                visible += part;
            }
            line->length = visible.size();
        }
        auto it = groups.find(visible);
        if (it != groups.end() && !visible.isEmpty() && !line->runs.isEmpty()) {
            it->original.append(int(candidates.size()));
            candidates.push_back(std::move(line));
        }
    }

    int previous = -1;
    for (auto rendered = doc->begin(); rendered.isValid(); rendered = rendered.next()) {
        auto it = groups.find(rendered.text());
        if (it == groups.end() || it->original.isEmpty() || it->original.size() != it->rendered.size()
            || it->rendered.first() != rendered)
            continue;
        it->rendered.removeFirst();
        auto line = std::move(candidates.at(it->original.takeFirst()));
        if (line->source.position() <= previous || codeBlock(rendered) != line->code)
            continue;
        previous = line->lastBlock().position();
        // Markdown trims spaces at the end of a paragraph. Keep them visible
        // at the insertion point so typing after a pause still appends.
        if (line->lastBlock() == caretLine && source->textCursor().atBlockEnd()) {
            auto &r = line->runs.last();
            const int end = line->source.position() + r.raw + r.length;
            if (end < source->textCursor().position()) {
                const auto spaces = caretLine.text().mid(end - caretLine.position());
                if (spaces.trimmed().isEmpty()) {
                    QTextCursor cursor(rendered);
                    cursor.movePosition(QTextCursor::EndOfBlock);
                    cursor.insertText(spaces);
                    line->length += spaces.size();
                    r.length += spaces.size();
                }
            }
        }
        rendered.setUserData(line.release());
    }
    if (!marker.isEmpty()) {
        auto leftover = doc->find(marker);
        if (!leftover.isNull())
            leftover.removeSelectedText();
    }
}

void LiveEdit::attach()
{
    invalid = false;
    disconnect(changes);
    view->document()->setUndoRedoEnabled(false);
    changes = connect(view->document(), &QTextDocument::contentsChange, this, &LiveEdit::changed);
    restoreCursor();
}

void LiveEdit::restoreCursor()
{
    const auto original = source->textCursor();
    int best = -1, selection = 0, distance = INT_MAX;
    for (auto b = view->document()->begin(); b.isValid(); b = b.next()) {
        auto line = mapping(b);
        if (!line || original.block().position() < line->source.position()
            || original.block().position() > line->lastBlock().position())
            continue;
        const int start = original.selectionStart() - line->source.position();
        const int end = original.selectionEnd() - line->source.position();
        for (const auto &r : std::as_const(line->runs)) {
            int offset = qBound(0, start - r.raw, r.length);
            int gap = qAbs(r.raw + offset - start);
            if (gap < distance) {
                best = b.position() + r.visible + offset;
                selection = !gap && end <= r.raw + r.length ? end - start : 0;
                distance = gap;
            }
        }
        break;
    }
    if (best >= 0 && best + selection < view->document()->characterCount()) {
        QTextCursor cursor(view->document());
        cursor.setPosition(best);
        cursor.setPosition(best + selection, QTextCursor::KeepAnchor);
        view->setTextCursor(cursor);
    }
}

bool LiveEdit::selectSource(bool notify)
{
    const auto current = view->textCursor();
    auto block = view->document()->findBlock(current.selectionStart());
    auto raw = rangeAt(block, current.selectionStart() - block.position(),
                       current.selectionEnd() - current.selectionStart());
    if (invalid || raw.isNull()) {
        if (notify)
            emit protectedText();
        return false;
    }
    source->setTextCursor(raw);
    return true;
}

void LiveEdit::rejectEdit()
{
    invalid = true;
    emit protectedText();
    // Never replace a document from inside its own contentsChange signal.
    QTimer::singleShot(0, this, [this] {
        if (active && invalid)
            emit rebuild();
    });
}

void LiveEdit::changed(int position, int removed, int added)
{
    if (!active || invalid || view->installingGraphics() || (!removed && !added))
        return;
    auto doc = view->document();
    auto block = doc->findBlock(position);
    auto line = mapping(block);
    // Qt may report the whole block including its paragraph separator for an
    // IME commit or preedit update. Restrict it to the changed literal text.
    const auto &before = view->beforeInputMethod();
    if (!before.isNull() && line && before.size() == line->length
        && block.length() - 1 == line->length - removed + added) {
        const auto after = block.text();
        int front = 0, back = 0;
        const int common = qMin(before.size(), after.size());
        while (front < common && before[front] == after[front])
            ++front;
        while (back < common - front && before[before.size() - 1 - back] == after[after.size() - 1 - back])
            ++back;
        position = block.position() + front;
        removed = before.size() - front - back;
        added = after.size() - front - back;
        if (!removed && !added)
            return;
    }
    const int start = position - block.position();
    const int index = line ? line->runAt(start, removed) : -1;
    if (index < 0 || !line->source.isValid() || position + added >= doc->characterCount()) {
        rejectEdit();
        return;
    }
    QTextCursor inserted(doc);
    inserted.setPosition(position);
    inserted.setPosition(position + added, QTextCursor::KeepAnchor);
    auto text = inserted.selectedText();
    if (text.contains(QChar::ObjectReplacementCharacter) || text.contains(QChar(0xfdd0))
        || text.contains(QChar(0xfdd1))) {
        rejectEdit();
        return;
    }
    const bool multiline = text.contains(QChar::ParagraphSeparator);
    if (!multiline && block.length() - 1 != line->length + added - removed) {
        rejectEdit();
        return;
    }
    QTextCursor edit(line->source);
    const int raw = line->position(index, start);
    edit.setPosition(raw);
    edit.setPosition(raw + removed, QTextCursor::KeepAnchor);
    if (edit.selectedText() == text)
        return;
    const bool pending = view->isRendering();
    if (pending)
        view->cancelGraphics();
    static const QRegularExpression markup(R"([*_\x60$~#>\[\]()\\\n])");
    bool reparse = pending || multiline || markup.match(text).hasMatch()
        || markup.match(edit.selectedText()).hasMatch() || line->runs.at(index).length == removed;
    text.replace(QChar::ParagraphSeparator, '\n');
    {
        QScopedValueRollback guard(writing, true);
        edit.insertText(text);
        source->setTextCursor(edit);
    }
    if (multiline) {
        invalid = true;
        QTimer::singleShot(0, this, [this] {
            if (active && invalid)
                emit rebuild();
        });
        return;
    }
    const int delta = added - removed;
    line->length += delta;
    line->runs[index].length += delta;
    for (int i = index + 1; i < line->runs.size(); ++i) {
        line->runs[i].visible += delta;
        line->runs[i].raw += delta;
    }
    if (reparse)
        emit syntaxChanged();
}

void LiveEdit::paragraph()
{
    if (!selectSource())
        return;
    auto cursor = source->textCursor();
    const auto line = mapping(view->textCursor().block());
    QString insert = line->code ? "\n" : "\n\n";
    if (!line->code && !cursor.hasSelection() && view->textCursor().atBlockEnd()) {
        // Return after a formatted span belongs after its closing delimiter.
        cursor.movePosition(QTextCursor::EndOfBlock);
        static const QRegularExpression list(R"(^(\s*)([-*+] |>\s|\d{1,9}[.)] )(\[[xX ]\] )?(.*)$)");
        auto item = list.match(cursor.block().text());
        if (item.hasMatch()) {
            if (item.captured(4).isEmpty()) {
                cursor.movePosition(QTextCursor::StartOfBlock, QTextCursor::KeepAnchor);
                insert.clear();
            } else {
                auto bullet = item.captured(2);
                if (bullet.front().isDigit())
                    bullet = QString::number(bullet.chopped(2).toLongLong() + 1) + bullet.right(2);
                insert = "\n" + item.captured(1) + bullet + (item.hasCaptured(3) ? "[ ] " : "");
            }
        }
    }
    cursor.insertText(insert);
    source->setTextCursor(cursor);
    emit rebuild();
}

void LiveEdit::join(bool previous)
{
    auto block = view->textCursor().block();
    auto a = mapping(previous ? block.previous() : block);
    auto b = mapping(previous ? block : block.next());
    if (!a || !b || a->code != b->code) {
        emit protectedText();
        return;
    }
    QTextCursor cursor(a->lastBlock());
    cursor.movePosition(QTextCursor::EndOfBlock);
    if (cursor.position() >= b->source.position())
        return;
    cursor.setPosition(b->source.position(), QTextCursor::KeepAnchor);
    if (!cursor.selectedText().trimmed().isEmpty() || prefix.match(b->source.text()).capturedLength() > 0) {
        emit protectedText();
        return;
    }
    cursor.removeSelectedText();
    source->setTextCursor(cursor);
    emit rebuild();
}

bool LiveEdit::eventFilter(QObject *target, QEvent *event)
{
    if (active && target == view->viewport() && event->type() == QEvent::MouseButtonDblClick) {
        const auto mouse = static_cast<QMouseEvent *>(event);
        const auto cursor = view->cursorForPosition(mouse->position().toPoint());
        for (int pos : {cursor.position(), cursor.position() - 1}) {
            if (pos < 0 || cursor.document()->characterAt(pos) != QChar::ObjectReplacementCharacter)
                continue;
            QTextCursor object(cursor.document());
            object.setPosition(pos + 1);
            const auto format = object.charFormat();
            if (format.hasProperty(Graphics::ExpressionIndex)) {
                emit editExpression(format.intProperty(Graphics::ExpressionIndex),
                                    format.stringProperty(QTextFormat::ImageAltText));
                return true;
            }
        }
    }
    if (active && target == view && event->type() == QEvent::KeyPress) {
        auto key = static_cast<QKeyEvent *>(event);
        if (key->matches(QKeySequence::Undo) || key->matches(QKeySequence::Redo)) {
            emit historyRequested(key->matches(QKeySequence::Redo));
            return true;
        }
        if (key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter) {
            paragraph();
            return true;
        }
        const auto cursor = view->textCursor();
        if (!cursor.hasSelection() && ((key->key() == Qt::Key_Backspace && cursor.atBlockStart())
            || (key->key() == Qt::Key_Delete && cursor.atBlockEnd()))) {
            join(key->key() == Qt::Key_Backspace);
            return true;
        }
    }
    return QObject::eventFilter(target, event);
}

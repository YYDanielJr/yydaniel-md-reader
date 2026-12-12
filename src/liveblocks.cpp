#include "liveedit.h"

#include "editor.h"
#include "livemap.h"
#include "preview.h"

#include <QRegularExpression>
#include <QTextList>
#include <QTextTable>
#include <vector>

using namespace Live;

namespace {
const QRegularExpression prefix(
    R"(^[ \t]*(?:>[ \t]*)*(?:#{1,6}[ \t]+|(?:[-+*]|\d{1,9}[.)])[ \t]+(?:\[[xX ]\][ \t]+)?)?)");

const QRegularExpression listItem(
    R"(^((?:[ \t]*>[ \t]?)*)([ \t]*)([-*+]|\d{1,9}[.)])([ \t]+)(\[[xX ]\][ \t]+)?(.*)$)");

// Never match the first half of a soft-wrapped paragraph to an identical
// standalone line elsewhere. Only coalesce ordinary continuation lines.
int quoteDepth(QStringView text)
{
    int depth = 0;
    for (const auto ch : text) {
        if (ch == '>')
            ++depth;
        else if (ch != ' ' && ch != '\t')
            break;
    }
    return depth;
}

bool continues(QStringView text, int quotes)
{
    static const QRegularExpression boundary(
        R"(^\s*(?:$|#{1,6}(?:\s|$)|>|(?:[-+*]|\d{1,9}[.)])(?:\s|$)|\x60{3}|~{3}|[-=*_]{3,}\s*$|\$\$|\\\[|\|))");
    for (int i = 0; i < quotes; ++i) {
        while (!text.isEmpty() && (text.front() == ' ' || text.front() == '\t'))
            text = text.sliced(1);
        if (!text.startsWith('>'))
            return false;
        text = text.sliced(1);
    }
    return !boundary.matchView(text).hasMatch();
}

// Qt imports a Markdown hard break as a new QTextBlock. A backslash
// only escapes a physical newline inside a paragraph, never at EOF.
bool hardBreak(const QString &text, const QTextBlock &block, int quotes)
{
    if (!text.endsWith("  ") && !text.endsWith('\\'))
        return false;
    if (text.endsWith('\\')) {
        int n = 1;
        while (n < text.size() && text[text.size() - n - 1] == '\\')
            ++n;
        if (!(n % 2))
            return false;
    }
    return block.next().isValid() && continues(block.next().text(), quotes);
}

QString projectLine(Line &line, const QString &text, const ParsedMarkdown &parsed, int expression, bool hard)
{
    const int begin = prefix.match(text).capturedEnd();
    int end = text.size();
    if (hard && text.endsWith('\\')) {
        --end;
    } else {
        while (end > begin && text.at(end - 1).isSpace())
            --end;
    }
    return project(line, text, parsed, expression, begin, end);
}

bool codeBlock(QTextBlock block)
{
    auto fmt = block.blockFormat();
    return fmt.hasProperty(QTextFormat::BlockCodeFence) || fmt.hasProperty(QTextFormat::BlockCodeLanguage);
}

// Keep continuation lines, children and their descendants with the item.
QTextBlock subtreeEnd(QTextBlock last, const QString &indent)
{
    auto result = last;
    for (auto next = last.next(); next.isValid(); next = next.next()) {
        const auto text = next.text();
        if (text.trimmed().isEmpty())
            continue;
        if (!text.startsWith(indent) || text.size() <= indent.size() || !text.at(indent.size()).isSpace())
            break;
        result = next;
    }
    return result;
}

QString nextMarker(const QRegularExpressionMatch &item)
{
    auto marker = item.captured(3);
    if (marker.front().isDigit()) {
        const auto number = marker.chopped(1);
        const auto next = QString::number(number.toLongLong() + 1);
        marker = next.rightJustified(number.size(), '0') + marker.right(1);
    }
    auto task = item.captured(5);
    if (!task.isEmpty())
        task[1] = ' ';
    return item.captured(1) + item.captured(2) + marker + item.captured(4) + task;
}

}

void LiveEdit::prepare(ParsedMarkdown &parsed, const QString &sourceText)
{
    finishCell();
    // Markdown collapses blank paragraphs. Keep the insertion line alive
    // across reflow, without putting a placeholder in the actual file.
    marker.clear();
    caretLine = source->textCursor().block();
    const auto text = caretLine.text();
    if (prefix.match(text).capturedLength() != text.size())
        return;
    int offset = caretLine.position() + text.size();
    for (const auto &tag : parsed.breaks) {
        if (tag.start >= caretLine.position())
            break;
        offset -= tag.padding;
    }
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
    QList<QTextTable *> tables;
    for (auto frame : doc->rootFrame()->childFrames()) {
        if (auto table = qobject_cast<QTextTable *>(frame))
            tables.append(table);
    }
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
        if (!fence && !tables.isEmpty() && text.contains('|') && block.next().text().contains('|')) {
            auto end = mapTable(tables.first(), block, parsed, expression);
            if (end.isValid()) {
                tables.removeFirst();
                block = end;
                continue;
            }
        }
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
        const int quotes = quoteDepth(text);
        bool hard = !fence && hardBreak(text, block, quotes);
        auto visible = projectLine(*line, text, parsed, expression, hard);
        const bool item = !fence && listItem.match(text).hasMatch();
        if (!fence && (continues(text, quotes) || item) && !visible.isEmpty()) {
            while (block.next().isValid() && visible.size() < 65536) {
                if (hard && !visible.endsWith(QChar::LineSeparator))
                    break;
                auto nextText = block.next().text();
                if (nextText.size() > 65536 || !continues(nextText, quotes)
                    || (!tables.isEmpty() && nextText.contains('|') && block.next().next().text().contains('|')))
                    break;
                block = block.next();
                advance(block.position());
                Line tail;
                tail.source = block;
                hard = hardBreak(nextText, block, quotes);
                const auto part = projectLine(tail, nextText, parsed, expression, hard);
                if (part.isEmpty()) {
                    visible.clear();
                    break;
                }
                if (visible.endsWith(QChar::LineSeparator)) {
                    // The next line owns the insertion point after the break.
                    if (!line->runs.isEmpty() && !line->runs.last().length)
                        line->runs.removeLast();
                } else {
                    visible += ' ';
                }
                tail.shift(block.position() - line->source.position());
                for (auto run : std::as_const(tail.runs)) {
                    run.visible += visible.size();
                    line->runs.append(run);
                }
                line->spans.append(tail.spans);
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

void LiveEdit::toggleTask(QTextBlock block)
{
    auto line = mapping(block);
    if (!line || !block.textList() || invalid)
        return;
    const auto item = listItem.match(line->source.text());
    if (!item.hasCaptured(5))
        return;
    QTextCursor cursor(line->source);
    cursor.setPosition(cursor.position() + item.capturedStart(5) + 1);
    cursor.movePosition(QTextCursor::NextCharacter, QTextCursor::KeepAnchor);
    cursor.insertText(item.captured(5).at(1) == ' ' ? "x" : " ");
    source->setTextCursor(cursor);
    emit rebuild();
}

void LiveEdit::indentList(bool outdent)
{
    auto selection = view->textCursor();
    auto first = selection.document()->findBlock(selection.selectionStart());
    auto last = selection.document()->findBlock(qMax(selection.selectionStart(), selection.selectionEnd() - 1));
    auto a = mapping(first), b = mapping(last);
    if (invalid || !a || !b || !first.textList() || !last.textList())
        return;
    const auto item = listItem.match(a->source.text());
    if (!item.hasMatch())
        return;
    const auto quote = item.captured(1), indent = item.captured(2);
    const auto prefix = quote + indent;
    const auto end = subtreeEnd(b->lastBlock(), prefix);
    QString target = prefix;
    // Use the preceding sibling's content column or the parent's actual
    // indentation, including tabs and multi-digit ordered markers.
    for (auto block = a->source.previous(); block.isValid(); block = block.previous()) {
        const auto text = block.text();
        if (text.trimmed().isEmpty())
            continue;
        const auto prev = listItem.match(text);
        if (!prev.hasMatch()) {
            if (text.startsWith(quote + " ") || text.startsWith(quote + "\t"))
                continue;
            break;
        }
        if (prev.captured(1) != quote)
            break;
        const auto level = prev.captured(2);
        if (level.size() > indent.size() || (outdent && level == indent))
            continue;
        if (outdent && indent.startsWith(level)) {
            target = quote + level;
        } else if (!outdent && level == indent) {
            target = prefix + QString(prev.capturedLength(3) + prev.capturedLength(4), ' ');
        }
        break;
    }
    if (target == prefix)
        return;
    QList<QTextBlock> lines;
    for (auto block = a->source; block.isValid() && block.position() <= end.position(); block = block.next()) {
        const auto text = block.text();
        if (text.trimmed().isEmpty())
            continue;
        if (!text.startsWith(prefix) || (!listItem.match(text).hasMatch()
            && (text.size() == prefix.size() || !text.at(prefix.size()).isSpace())))
            return;
        lines.append(block);
    }
    const int offset = selection.selectionStart() - first.position();
    QTextCursor caret = rangeAt(first, offset, 0);
    if (caret.isNull())
        return;
    QTextCursor cursor(a->source);
    cursor.beginEditBlock();
    for (auto it = lines.crbegin(); it != lines.crend(); ++it) {
        cursor.setPosition(it->position());
        cursor.setPosition(it->position() + prefix.size(), QTextCursor::KeepAnchor);
        cursor.insertText(target);
    }
    cursor.endEditBlock();
    source->setTextCursor(caret);
    emit rebuild();
}

void LiveEdit::paragraph()
{
    if (!selectSource())
        return;
    auto cursor = source->textCursor();
    const auto line = mapping(view->textCursor().block());
    QString insert = line->code ? "\n" : "\n\n";
    const auto current = view->textCursor();
    const auto item = listItem.match(line->source.text());
    if (!line->code && item.hasMatch()) {
        if (item.captured(6).isEmpty() && !line->length) {
            if (!item.captured(2).isEmpty()) {
                indentList(true);
                return;
            }
            cursor.movePosition(QTextCursor::StartOfBlock, QTextCursor::KeepAnchor);
            insert = item.captured(1);
        } else {
            insert = "\n" + nextMarker(item);
            if (!cursor.hasSelection() && current.atBlockEnd()) {
                const auto end = subtreeEnd(line->lastBlock(), item.captured(1) + item.captured(2));
                cursor.setPosition(end.position() + end.length() - 1);
            }
        }
    } else if (!line->code && !cursor.hasSelection() && current.atBlockEnd()) {
        // Return after a formatted span belongs after its closing delimiter.
        cursor.movePosition(QTextCursor::EndOfBlock);
        if (cursor.block().text().startsWith("> "))
            insert = "\n> ";
    }
    // Split a span without carrying an unterminated delimiter or a link
    // target into the next paragraph.
    if (!line->code && !line->spans.isEmpty() && (current.hasSelection() || !current.atBlockEnd())) {
        const auto p = line->patch(current.selectionStart() - current.block().position(),
                                   current.selectionEnd() - current.selectionStart(), true);
        if (!p)
            return;
        const int base = line->source.position();
        int from = p->begin, to = p->end;
        QString close = p->close, reopen = p->reopen;
        for (auto s : line->spans) {
            if (s.end == s.finish)
                continue;
            if (from == to && from == s.inner) {
                from = to = s.begin;
            } else if (from == to && to == s.finish) {
                from = to = s.end;
            } else if (s.inner <= from && to <= s.finish) {
                const auto raw = line->source.document()->findBlock(base + s.begin);
                const int offset = base - raw.position();
                close += raw.text().mid(offset + s.finish, s.end - s.finish);
                reopen.prepend(raw.text().mid(offset + s.begin, s.inner - s.begin));
            }
        }
        cursor.setPosition(base + from);
        cursor.setPosition(base + to, QTextCursor::KeepAnchor);
        insert = close + insert + reopen;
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
    if (!a || !b || a->code != b->code || a->cell || b->cell) {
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

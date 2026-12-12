#include "livemap.h"

#include <QRegularExpression>
#include <QTextDocument>
#include <algorithm>

namespace Live {
QTextBlock Line::lastBlock() const
{
    const auto &last = runs.last();
    return source.document()->findBlock(source.position() + last.raw + last.length);
}

int Line::runAt(int offset, int count) const
{
    for (int i = 0; i < runs.size(); ++i) {
        const auto &r = runs.at(i);
        if (offset >= r.visible && offset + count <= r.visible + r.length)
            return i;
    }
    return -1;
}

int Line::position(int index, int offset) const
{
    const auto &r = runs.at(index);
    return source.position() + r.raw + offset - r.visible;
}

Line *mapping(const QTextBlock &block)
{
    return dynamic_cast<Line *>(block.userData());
}

QString escapeCell(const QString &text)
{
    QString result = text;
    return result.replace("\\", "\\\\").replace('|', "\\|");
}

// Spans are collected inside out. A replacement across two styles closes
// the surviving left side and reopens the right side, including link targets.
// Fully selected styles disappear with their text. A replacement *within*
// a single style keeps its delimiters unless its last character is deleted.
std::optional<Patch> Line::patch(int start, int count, bool deleting) const
{
    const int stop = start + count;
    int first = runAt(start, count ? 1 : 0);
    int last = count ? runAt(stop - 1, 1) : first;
    if (first < 0 || last < first || !source.isValid())
        return {};
    for (int i = first; i < last; ++i) {
        // Gaps include embedded formulas, which are never part of a text edit.
        if (runs.at(i).visible + runs.at(i).length != runs.at(i + 1).visible)
            return {};
    }
    const int from = position(first, start) - source.position();
    const int to = position(last, stop) - source.position();
    Patch p{first, last, from, to, {}, {}};
    if (spans.isEmpty())
        return p;
    const auto slice = [&](int begin, int end) {
        QTextCursor c(source);
        c.setPosition(source.position() + begin);
        c.setPosition(source.position() + end, QTextCursor::KeepAnchor);
        return c.selectedText();
    };
    for (auto s : spans) {
        if (s.finish == s.end && from == s.inner) {
            // Keep the backslash next to its escaped punctuation.
            p.begin = s.begin;
            if (!count)
                p.end = p.begin;
            continue;
        }
        if (!count || p.end <= s.begin || p.begin >= s.end)
            continue;
        const bool inside = p.begin >= s.inner && p.end <= s.finish;
        if (inside && !(deleting && p.begin == s.inner && p.end == s.finish))
            continue;
        if (p.begin <= s.inner && p.end >= s.finish) {
            p.begin = qMin(p.begin, s.begin);
            p.end = qMax(p.end, s.end);
        } else if (p.begin > s.inner && p.end > s.finish) {
            p.close += slice(s.finish, s.end);
        } else if (p.begin < s.inner && p.end < s.finish) {
            p.reopen.prepend(slice(s.begin, s.inner));
        }
    }
    return p;
}

void Line::shift(int delta)
{
    for (auto &run : runs)
        run.raw += delta;
    for (auto &s : spans) {
        s.begin += delta;
        s.inner += delta;
        s.finish += delta;
        s.end += delta;
    }
}

// Keep the map usable synchronously between input events. In particular,
// don't reparse the document or create a tracking cursor for every cell.
void Line::splice(const Patch &p, int start, int removed, const QString &inserted, int rawLength)
{
    const int delta = rawLength - (p.end - p.begin);
    const int visibleDelta = inserted.size() - removed;
    length += visibleDelta;
    int closed = 0, opened = 0;
    const int body = p.begin + p.close.size();
    const auto discard = [&](Span &s) {
        if (s.end <= p.begin)
            return false;
        if (s.begin >= p.end) {
            s.begin += delta;
            s.inner += delta;
            s.finish += delta;
            s.end += delta;
        } else if (s.begin >= p.begin && s.end <= p.end) {
            return true;
        } else if (s.inner <= p.begin && s.finish >= p.end) {
            s.finish += delta;
            s.end += delta;
        } else if (s.begin < p.begin) {
            const int n = s.end - s.finish;
            s.finish = p.begin + closed;
            closed += n;
            s.end = p.begin + closed;
        } else {
            const int n = s.inner - s.begin;
            s.inner = p.begin + rawLength - opened;
            opened += n;
            s.begin = p.begin + rawLength - opened;
            s.finish += delta;
            s.end += delta;
        }
        return false;
    };
    int retained = 0;
    for (auto s : std::as_const(spans)) {
        if (!discard(s))
            spans[retained++] = s;
    }
    spans.resize(retained);
    for (int i = p.last + 1; i < runs.size(); ++i) {
        runs[i].visible += visibleDelta;
        runs[i].raw += delta;
    }
    if (p.first == p.last && delta == visibleDelta && !(cell && (inserted.contains('|') || inserted.contains('\\')))) {
        runs[p.first].length += visibleDelta;
        return;
    }
    const Run a = runs.at(p.first), b = runs.at(p.last);
    QList<Run> middle;
    if (start > a.visible)
        middle.append({a.visible, a.raw, start - a.visible});
    int pos = 0, escapes = 0;
    if (cell) {
        for (int i = 0; i < inserted.size(); ++i) {
            if (inserted.at(i) != '|' && inserted.at(i) != '\\')
                continue;
            if (i > pos)
                middle.append({start + pos, body + pos + escapes, i - pos});
            const int slash = body + i + escapes++;
            middle.append({start + i, slash + 1, 1});
            spans.prepend({slash, slash + 1, slash + 2, slash + 2});
            pos = i + 1;
        }
    }
    if (pos < inserted.size())
        middle.append({start + pos, body + pos + escapes, int(inserted.size()) - pos});
    const int right = b.visible + b.length - start - removed;
    if (right > 0)
        middle.append({start + int(inserted.size()), b.raw + b.length + delta - right, right});
    if (middle.isEmpty())
        middle.append({start, body, 0});
    runs.remove(p.first, p.last - p.first + 1);
    for (auto it = middle.crbegin(); it != middle.crend(); ++it)
        runs.insert(p.first, *it);
}

QTextCursor rangeAt(const QTextBlock &block, int start, int count)
{
    auto line = mapping(block);
    if (!line || block.length() - 1 != line->length)
        return {};
    auto p = line->patch(start, count);
    if (!p)
        return {};
    QTextCursor cursor(line->source);
    cursor.setPosition(line->source.position() + p->begin);
    cursor.setPosition(line->source.position() + p->end, QTextCursor::KeepAnchor);
    return cursor;
}

// Only accept the projection when its complete text agrees with Qt's parser.
// Positions in runs and spans are UTF-16 offsets in the original Markdown.
QString project(Line &line, const QString &text, const ParsedMarkdown &parsed, int expression,
                int begin, int end)
{
    const auto raw = QStringView(text);
    QString visible;
    const auto literal = [&](int from, int to) {
        if (to <= from)
            return;
        line.runs.append({int(visible.size()), from, to - from});
        visible += raw.sliced(from, to - from);
    };
    if (line.code) {
        literal(0, text.size());
        line.length = visible.size();
        return visible;
    }
    const int base = line.source.position();
    auto next = std::lower_bound(parsed.breaks.cbegin(), parsed.breaks.cend(), base + begin,
                                 [](const auto &tag, int pos) { return tag.start < pos; });
    const auto append = [&](int from, int to) {
        while (next != parsed.breaks.cend() && next->start < base + to) {
            const auto tag = *next++;
            if (tag.start < base + from || tag.end > base + to)
                continue;
            literal(from, tag.start - base);
            // Leave a gap for the entire tag, just as for inline objects.
            // Empty lines still need an insertion point on each side.
            if (line.runs.isEmpty() || line.runs.last().visible + line.runs.last().length < visible.size())
                line.runs.append({int(visible.size()), tag.start - base, 0});
            visible += QChar::LineSeparator;
            from = tag.end - base;
        }
        literal(from, to);
    };
    static const QRegularExpression token(
        R"((?:\\([\\|\x60*_~\[\]()!#<>])|\x60([^\x60]+)\x60|\[([^\]\n]+)\]\((?:[^()\n]|\([^()\n]*\))*\)|\*\*(.+?)\*\*|__(.+?)__|~~(.+?)~~|\*([^*\n]+)\*|_([^_\n]+)_))");
    const auto inlineText = [&](auto &&self, int at, int stop, int depth) -> void {
        if (depth < 12) {
            for (const auto &match : token.globalMatchView(raw.left(stop), at)) {
                const int group = match.lastCapturedIndex();
                const int inner = match.capturedStart(group), finish = match.capturedEnd(group);
                append(at, match.capturedStart());
                if (group < 3)
                    append(inner, finish);
                else
                    self(self, inner, finish, depth + 1);
                at = match.capturedEnd();
                line.spans.append({int(match.capturedStart()), inner, finish, at});
            }
        }
        append(at, stop);
    };
    int at = begin;
    while (expression < parsed.expressions.size()) {
        const auto &item = parsed.expressions.at(expression);
        if (item.start >= base + end)
            break;
        if (item.end <= base + begin) {
            ++expression;
            continue;
        }
        if (item.kind != ExpressionKind::Inline || item.start < base + at || item.end > base + end)
            return {};
        inlineText(inlineText, at, item.start - base, 0);
        visible += QChar(char16_t(parsed.marker + expression));
        at = item.end - base;
        ++expression;
    }
    inlineText(inlineText, at, end, 0);
    if (visible.endsWith(QChar::LineSeparator))
        line.runs.append({int(visible.size()), end, 0});
    line.length = visible.size();
    return visible;
}
}

#include "expressions.h"

// The caller has already matched '<' or its temporary marker.
int breakTagLength(QStringView text)
{
    if (text.size() < 4 || (text[1] != 'b' && text[1] != 'B')
        || (text[2] != 'r' && text[2] != 'R'))
        return 0;
    int at = 3;
    while (at < text.size() && (text[at] == ' ' || text[at] == '\t'))
        ++at;
    if (at < text.size() && text[at] == '/')
        ++at;
    return at < text.size() && text[at] == '>' ? at + 1 : 0;
}

namespace {
constexpr int maxItems = 1024;
constexpr int maxBody = 16384;
constexpr QChar backtick(96);

int run(QStringView text, QChar c)
{
    int size = 0;
    while (size < text.size() && text.at(size) == c)
        ++size;
    return size;
}

qsizetype lineEnd(QStringView text, qsizetype begin)
{
    const auto end = text.indexOf(u'\n', begin);
    return end < 0 ? text.size() : end;
}

// An unmatched fence protects the rest of the document while the user is typing.
qsizetype closingFence(QStringView text, qsizetype begin, QChar mark, int width)
{
    for (auto pos = begin; pos < text.size();) {
        auto end = lineEnd(text, pos);
        const auto line = text.sliced(pos, end - pos);
        const int indent = run(line, ' ');
        if (indent <= 3) {
            const auto tail = line.sliced(indent);
            const int n = run(tail, mark);
            if (n >= width && tail.sliced(n).trimmed().isEmpty())
                return pos;
        }
        pos = end + 1;
    }
    return -1;
}

qsizetype closingMath(QStringView text, qsizetype begin, QStringView close, bool display)
{
    const auto limit = qMin(text.size(), begin + 4096 + close.size());
    for (auto i = begin; i < limit; ++i) {
        if (text[i] == '\n' && (!display || (i + 1 < limit && text[i + 1] == '\n')))
            break;
        // An unmatched currency symbol must not pair with code or a link destination.
        if (close == u"$" && (text[i] == backtick || text.sliced(i).startsWith(u"](")))
            break;
        if (text.sliced(i).startsWith(close))
            return i;
        if (text[i] == '\\')
            ++i;
    }
    return -1;
}

qsizetype skipCode(QStringView text, qsizetype start, qsizetype end)
{
    const int width = run(text.sliced(start), backtick);
    auto pos = start + width;
    // A code span may continue across soft newlines. Bound lookahead when
    // editing an unfinished span and never look through a blank paragraph.
    const auto limit = qMin(text.size(), end + 4096);
    while (pos < limit) {
        if (text[pos] == backtick) {
            const int n = run(text.sliced(pos), backtick);
            if (n == width)
                return pos + n;
            pos += n;
        } else {
            if (text[pos] == '\n' && pos + 1 < limit && text[pos + 1] == '\n')
                break;
            ++pos;
        }
    }
    return end;
}
}

ParsedMarkdown extractExpressions(const QString &source)
{
    ParsedMarkdown result;
    const QStringView text(source);
    bool hasBreaks = text.contains('<') && text.contains(u"<br", Qt::CaseInsensitive);
    if (!hasBreaks && !text.contains('$') && !text.contains(u"\\(") && !text.contains(u"\\[")
        && !text.contains(u"\x60\x60\x60") && !text.contains(u"~~~")) {
        result.markdown = source;
        return result;
    }

    // Expressions and breaks use disjoint ranges. Two adjacent unused characters
    // distinguish inline tags from tags followed by a physical line ending.
    unsigned used = 0;
    bool occupied[256] = {};
    for (const auto ch : text) {
        if (ch.unicode() >= 0xe000 && ch.unicode() < 0xf800)
            used |= 1u << ((ch.unicode() - 0xe000) / maxItems);
        if (ch.unicode() >= 0xf800 && ch.unicode() < 0xf900)
            occupied[ch.unicode() - 0xf800] = true;
    }
    while (used & 1) {
        result.marker += maxItems;
        used >>= 1;
    }
    while (result.breakMarker < 0xf900 && (occupied[result.breakMarker - 0xf800]
        || occupied[result.breakMarker - 0xf800 + 1]))
        result.breakMarker += 2;
    hasBreaks = hasBreaks && result.breakMarker < 0xf900;
    if (result.marker >= 0xf800 && !hasBreaks) {
        result.markdown = source;
        return result;
    }

    qsizetype copied = 0;
    const auto take = [&](qsizetype start, qsizetype end, ExpressionKind kind,
                          QStringView body, QStringView fallback) {
        if (body.isEmpty() || body.size() > maxBody || result.expressions.size() >= maxItems
            || result.marker >= 0xf800)
            return;
        result.markdown += text.sliced(copied, start - copied);
        if (kind != ExpressionKind::Inline)
            result.markdown += "\n\n";
        result.markdown += QChar(char16_t(result.marker + result.expressions.size()));
        if (kind != ExpressionKind::Inline)
            result.markdown += "\n\n";
        result.expressions.append({kind, body.toString(), fallback.toString(), int(start), int(end),
                                   int(body.data() - text.data())});
        copied = end;
    };

    for (qsizetype pos = 0; pos < text.size() && (hasBreaks || result.expressions.size() < maxItems);) {
        auto end = lineEnd(text, pos);
        const auto line = text.sliced(pos, end - pos);
        const int indent = run(line, ' ');
        const bool indented = indent >= 4 || line.startsWith('\t');
        // Deeply nested list items can have the same indent as code. Let Qt
        // classify these lines before converting their marked break tags.
        if (line.size() == indent || (indented && (!hasBreaks || !line.contains('<')))) {
            pos = end + 1;
            continue;
        }
        const auto tail = line.sliced(indent);
        const QChar first = tail.front();
        if (!indented && (first == backtick || first == '~')) {
            const int width = run(tail, first);
            if (width >= 3) {
                const auto close = closingFence(text, end + 1, first, width);
                if (close < 0)
                    break;
                const auto after = lineEnd(text, close);
                const auto tag = tail.sliced(width).trimmed().toString().section(' ', 0, 0).toLower();
                const bool mermaid = tag == "mermaid";
                if (mermaid || tag == "math" || tag == "latex" || tag == "tex") {
                    const auto body = text.sliced(end + 1, close - end - 1).trimmed();
                    take(pos, after, mermaid ? ExpressionKind::Mermaid : ExpressionKind::Display, body, body);
                }
                pos = after + 1;
                continue;
            }
        }

        for (auto i = pos + indent; i < end;) {
            const auto ch = text[i];
            if (ch == backtick) {
                i = skipCode(text, i, end);
                if (i > end)
                    end = lineEnd(text, i);
                continue;
            }
            if (ch == ']' && i + 1 < end && text[i + 1] == ':' && tail.startsWith('['))
                break; // Reference link definition, including angle-bracket destinations.
            if (ch == ']' && i + 1 < end && text[i + 1] == '(') {
                int depth = 1;
                i += 2;
                while (i < end && depth > 0) {
                    if (text[i] == '(') ++depth;
                    if (text[i] == ')') --depth;
                    if (text[i] == '\\') ++i;
                    ++i;
                }
                continue;
            }
            if (hasBreaks && ch == '<') {
                const auto after = i + breakTagLength(text.sliced(i));
                if (after > i) {
                    auto next = after;
                    while (next < end && (text[next] == ' ' || text[next] == '\t'))
                        ++next;
                    const bool atEnd = next == end;
                    const int padding = atEnd && !indented ? int(end - after) : 0;
                    result.breaks.append({int(i), int(after), padding});
                    result.markdown += text.sliced(copied, i - copied);
                    result.markdown += QChar(char16_t(result.breakMarker + atEnd));
                    result.markdown += text.sliced(i + 1, after - i - 1);
                    // Avoid a second Markdown hard break from trailing spaces.
                    copied = i = after + padding;
                    continue;
                }
            }
            if (indented) {
                i += ch == '\\' ? 2 : 1;
                continue;
            }
            if (ch != '$' && ch != '\\') {
                ++i;
                continue;
            }
            const auto rest = text.sliced(i);
            const bool dollar = ch == '$';
            const bool display = dollar ? rest.startsWith(u"$$") : rest.startsWith(u"\\[");
            if (!dollar && !display && !rest.startsWith(u"\\(")) {
                i += 2;
                continue;
            }
            const QStringView close = dollar ? (display ? u"$$" : u"$") : (display ? u"\\]" : u"\\)");
            const auto begin = i + close.size();
            if (begin >= text.size() || (dollar && !display && text[begin].isSpace())) {
                i = begin;
                continue;
            }
            const auto last = closingMath(text, begin, close, display);
            if (last <= begin || (dollar && !display && (text[last - 1].isSpace()
                || (last + 1 < text.size() && text[last + 1].isDigit())))) {
                i = begin;
                continue;
            }
            const auto after = last + close.size();
            take(i, after, display ? ExpressionKind::Display : ExpressionKind::Inline,
                 text.sliced(begin, last - begin).trimmed(), text.sliced(i, after - i));
            i = after;
            if (i > end)
                end = lineEnd(text, i);
        }
        pos = end + 1;
    }
    if (result.expressions.isEmpty() && result.breaks.isEmpty())
        result.markdown = source;
    else
        result.markdown += text.sliced(copied);
    return result;
}

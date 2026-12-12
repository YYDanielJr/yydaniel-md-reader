#include "expressions.h"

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
    while (pos < end) {
        const auto next = text.sliced(pos, end - pos).indexOf(backtick);
        if (next < 0)
            break;
        pos += next;
        const int n = run(text.sliced(pos), backtick);
        if (n == width)
            return pos + n;
        pos += n;
    }
    return end;
}
}

ParsedMarkdown extractExpressions(const QString &source)
{
    ParsedMarkdown result;
    const QStringView text(source);
    if (!text.contains('$') && !text.contains(u"\\(") && !text.contains(u"\\[")
        && !text.contains(u"\x60\x60\x60") && !text.contains(u"~~~")) {
        result.markdown = source;
        return result;
    }

    // Reserve a collision-free range of single-character markers. Each marker remains
    // one UTF-16 position when replaced by Qt's inline object or pending ellipsis.
    unsigned used = 0;
    for (const auto ch : text) {
        if (ch.unicode() >= 0xe000 && ch.unicode() < 0xf800)
            used |= 1u << ((ch.unicode() - 0xe000) / maxItems);
    }
    while (used & 1) {
        result.marker += maxItems;
        used >>= 1;
    }
    if (result.marker >= 0xf800) {
        result.markdown = source;
        return result;
    }

    qsizetype copied = 0;
    const auto take = [&](qsizetype start, qsizetype end, ExpressionKind kind,
                          QStringView body, QStringView fallback) {
        if (body.isEmpty() || body.size() > maxBody || result.expressions.size() >= maxItems)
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

    for (qsizetype pos = 0; pos < text.size() && result.expressions.size() < maxItems;) {
        auto end = lineEnd(text, pos);
        const auto line = text.sliced(pos, end - pos);
        const int indent = run(line, ' ');
        if (indent >= 4 || line.startsWith('\t') || line.size() == indent) {
            pos = end + 1;
            continue;
        }
        const auto tail = line.sliced(indent);
        const QChar first = tail.front();
        if (first == backtick || first == '~') {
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
                continue;
            }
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
    if (result.expressions.isEmpty())
        result.markdown = source;
    else
        result.markdown += text.sliced(copied);
    return result;
}

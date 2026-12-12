#pragma once

#include "expressions.h"
#include <QTextBlock>
#include <QTextCursor>
#include <optional>

namespace Live {
// All offsets are relative to one rendered block and its first source line.
// The two QTextBlocks track changes in earlier paragraphs automatically.
struct Run {
    int visible, raw, length;
};

struct Span {
    int begin, inner, finish, end;
};

struct Patch {
    int first, last, begin, end;
    QString close, reopen;
};

struct Line final : QTextBlockUserData {
    QTextBlock source;
    QList<Run> runs;
    QList<Span> spans;
    int length = 0;
    bool code = false, cell = false;

    QTextBlock lastBlock() const;
    int runAt(int offset, int count) const;
    int position(int index, int offset) const;
    std::optional<Patch> patch(int start, int count, bool deleting = false) const;
    void splice(const Patch &patch, int start, int removed, const QString &inserted, int rawLength);
    void shift(int delta);
};

Line *mapping(const QTextBlock &block);
QString project(Line &line, const QString &text, const ParsedMarkdown &parsed, int expression,
                int begin, int end);
QTextCursor rangeAt(const QTextBlock &block, int start, int count);
QString escapeCell(const QString &text);
}

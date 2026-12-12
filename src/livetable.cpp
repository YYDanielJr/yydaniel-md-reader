#include "livetable.h"
#include "livemap.h"

#include <QRegularExpression>
#include <QTextTable>
#include <vector>

namespace Live {
namespace {
struct Cell {
    int left, right; // Between separators, including original padding.
    int begin, end;  // Editable content.
};

QList<Cell> splitRow(const QString &text)
{
    QList<Cell> cells;
    int first = 0, end = text.size();
    while (first < end && text.at(first).isSpace())
        ++first;
    while (end > first && text.at(end - 1).isSpace())
        --end;
    if (end <= first || end > 65536)
        return {};
    const auto append = [&](int left, int right) {
        int a = left, b = right;
        while (a < b && text.at(a).isSpace())
            ++a;
        while (b > a && text.at(b - 1).isSpace())
            --b;
        if (a == right)
            a = b = (left + right) / 2;
        cells.append({left, right, a, b});
    };
    int from = first + (text.at(first) == '|');
    for (int i = from; i < end; ++i) {
        if (text.at(i) == '\\') {
            ++i;
        } else if (text.at(i) == '|') {
            append(from, i);
            from = i + 1;
        }
    }
    if (from < end)
        append(from, end);
    return cells;
}

bool isRule(const QString &text, int columns)
{
    static const QRegularExpression rule(R"(^:?-+:?$)");
    const auto cells = splitRow(text);
    if (cells.size() != columns)
        return false;
    for (const auto &c : cells) {
        if (!rule.matchView(QStringView(text).sliced(c.begin, c.end - c.begin)).hasMatch())
            return false;
    }
    return true;
}

QTextBlock renderedCell(QTextTable *table, int row, int column)
{
    return table->cellAt(row, column).firstCursorPosition().block();
}

int physicalRow(int row)
{
    return row + (row > 0);
}
}

// Bind by row and column, not by cell text. Repeated and empty cells must
// remain distinct. Commit the map only after verifying the table shape.
QTextBlock mapTable(QTextTable *table, QTextBlock header, const ParsedMarkdown &parsed, int expression)
{
    const int cols = table->columns();
    if (!header.next().isValid() || !isRule(header.next().text(), cols))
        return {};
    std::vector<std::unique_ptr<Line>> lines;
    auto source = header;
    for (int r = 0; r < table->rows(); ++r) {
        if (r > 0)
            source = source.next();
        if (r == 1)
            source = source.next();
        if (!source.isValid())
            return {};
        auto text = source.text();
        const auto cells = splitRow(text);
        if (cells.size() != cols)
            return {};
        for (int c = 0; c < cols; ++c) {
            const auto &range = cells.at(c);
            auto block = renderedCell(table, r, c);
            auto line = std::make_unique<Line>();
            line->cell = true;
            line->source = source;
            while (expression < parsed.expressions.size()
                   && parsed.expressions.at(expression).end <= source.position() + range.begin)
                ++expression;
            const QString visible = project(*line, text, parsed, expression, range.begin, range.end);
            if (range.begin == range.end)
                line->runs.append({0, range.begin, 0});
            if (line->runs.isEmpty() || visible != block.text())
                line.reset();
            lines.push_back(std::move(line));
        }
    }
    for (int r = 0; r < table->rows(); ++r) {
        for (int c = 0; c < cols; ++c)
            renderedCell(table, r, c).setUserData(lines.at(r * cols + c).release());
    }
    return source == header ? header.next() : source;
}

void shiftCells(QTextBlock block, int delta)
{
    if (!delta)
        return;
    auto cursor = QTextCursor(block);
    auto table = cursor.currentTable();
    if (!table)
        return;
    const auto cell = table->cellAt(cursor);
    for (int col = cell.column() + 1; col < table->columns(); ++col) {
        if (auto other = mapping(renderedCell(table, cell.row(), col)))
            other->shift(delta);
    }
}

bool changeTable(QTextCursor current, TableAction action, QTextCursor &result)
{
    auto table = current.currentTable();
    if (!table || current.hasComplexSelection())
        return false;
    auto anchor = mapping(current.block());
    if (!anchor || !anchor->cell)
        return false;
    const auto cell = table->cellAt(current);
    int row = cell.row(), column = cell.column();
    const int cols = table->columns(), rows = table->rows();
    auto doc = anchor->source.document();
    const int header = anchor->source.blockNumber() - physicalRow(row);
    const auto at = [&](int index) { return doc->findBlockByNumber(header + index); };
    if (header < 0 || !isRule(at(1).text(), cols))
        return false;

    struct Edit { int from, to; QString insert; };
    QList<Edit> edits;
    if (action == TableAction::AddRow) {
        const auto previous = at(row ? row + 1 : 1);
        const auto sample = at(rows > 1 ? qMax(2, row + 1) : 0).text();
        auto parts = splitRow(sample);
        if (parts.size() != cols)
            return false;
        QString blank = sample.left(parts.first().left);
        for (int col = 0; col < cols; ++col) {
            if (col)
                blank += '|';
            blank += "  ";
        }
        blank += sample.mid(parts.last().right);
        // Explicit outer pipes keep empty edge cells in tables without them.
        if (!sample.trimmed().startsWith('|'))
            blank.prepend('|');
        if (!sample.trimmed().endsWith('|'))
            blank += '|';
        const int end = previous.position() + previous.length() - 1;
        edits.append({end, end, "\n" + blank});
        ++row;
    } else if (action == TableAction::DeleteRow) {
        if (!row)
            return false;
        const auto target = at(row + 1);
        edits.append({target.position() - 1, target.position() + target.length() - 1, {}});
        row = qMin(row, rows - 2);
    } else {
        const bool add = action == TableAction::AddColumn;
        const bool remove = action == TableAction::DeleteColumn;
        if (remove && cols < 2)
            return false;
        for (int i = 0; i <= rows; ++i) {
            if (!add && !remove && i != 1)
                continue;
            const auto block = at(i);
            const auto text = block.text();
            const auto parts = splitRow(text);
            if (!block.isValid() || parts.size() != cols)
                return false;
            const auto &part = parts.at(column);
            const int base = block.position();
            if (add) {
                const bool last = column == cols - 1 && !text.trimmed().endsWith('|');
                const auto suffix = last ? "|" : "";
                edits.append({base + part.right, base + part.right,
                              QString(i == 1 ? "| --- " : "|  ") + suffix});
            } else if (remove) {
                int from = part.left, to = part.right;
                if (column + 1 < cols)
                    ++to;
                else
                    --from;
                const bool bare = cols == 2 && !text.trimmed().startsWith('|') && !text.trimmed().endsWith('|');
                edits.append({base + from, base + to, bare ? "|" : ""});
            } else {
                const int count = text.mid(part.begin, part.end - part.begin).count('-');
                auto rule = QString(count, '-');
                if (action != TableAction::Right)
                    rule.prepend(':');
                if (action != TableAction::Left)
                    rule += ':';
                edits.append({base + part.begin, base + part.end, rule});
            }
        }
        if (add)
            ++column;
        if (remove)
            column = qMin(column, cols - 2);
    }
    QTextCursor cursor(anchor->source);
    cursor.beginEditBlock();
    for (auto it = edits.crbegin(); it != edits.crend(); ++it) {
        cursor.setPosition(it->from);
        cursor.setPosition(it->to, QTextCursor::KeepAnchor);
        cursor.insertText(it->insert);
    }
    cursor.endEditBlock();
    const auto target = at(physicalRow(row));
    const auto parts = splitRow(target.text());
    if (column < parts.size())
        cursor.setPosition(target.position() + parts.at(column).begin);
    result = cursor;
    return true;
}
}

#pragma once

#include <QTextBlock>
#include <QTextCursor>

class QTextTable;
struct ParsedMarkdown;

namespace Live {
enum class TableAction { AddRow, DeleteRow, AddColumn, DeleteColumn, Left, Center, Right };

QTextBlock mapTable(QTextTable *table, QTextBlock header, const ParsedMarkdown &parsed, int expression);
bool changeTable(QTextCursor current, TableAction action, QTextCursor &result);
void shiftCells(QTextBlock block, int delta);
}

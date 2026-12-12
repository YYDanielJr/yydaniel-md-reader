#include "liveedit.h"

#include "editor.h"
#include "preview.h"
#include "livemap.h"
#include "livetable.h"

#include <QAbstractTextDocumentLayout>
#include <QApplication>
#include <QContextMenuEvent>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMenu>
#include <QMouseEvent>
#include <QRegularExpression>
#include <QScopedValueRollback>
#include <QScrollBar>
#include <QTextList>
#include <QTextTable>
#include <QTimer>
#include <utility>

using namespace Live;

namespace {
struct Difference {
    int start, removed, added;
};

Difference difference(QStringView before, QStringView after)
{
    int front = 0, back = 0;
    const int common = qMin(before.size(), after.size());
    while (front < common && before.at(front) == after.at(front))
        ++front;
    if (front && front < common && before.at(front).isLowSurrogate())
        --front;
    while (back < common - front && before.at(before.size() - 1 - back) == after.at(after.size() - 1 - back))
        ++back;
    if (back && before.at(before.size() - back).isLowSurrogate())
        --back;
    return {front, int(before.size()) - front - back, int(after.size()) - front - back};
}
}

LiveEdit::LiveEdit(Editor *editor, Preview *preview)
    : QObject(preview), source(editor), view(preview)
{
    view->installEventFilter(this);
    view->viewport()->installEventFilter(this);
    connect(view->verticalScrollBar(), &QScrollBar::valueChanged, this, &LiveEdit::finishCell);
    connect(view->horizontalScrollBar(), &QScrollBar::valueChanged, this, &LiveEdit::finishCell);
}

void LiveEdit::setEnabled(bool enabled)
{
    finishCell();
    active = enabled;
    disconnect(changes);
    view->setTextInteractionFlags(enabled ? Qt::TextEditorInteraction : Qt::TextBrowserInteraction);
    view->setPlaceholderText(enabled ? "输入 Markdown…" : "预览");
    view->setFocusPolicy(Qt::StrongFocus);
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
    const auto locate = [this](int position) {
        int best = -1, distance = INT_MAX;
        for (auto b = view->document()->begin(); b.isValid(); b = b.next()) {
            auto line = mapping(b);
            if (!line || position < line->source.position()
                || position >= line->lastBlock().position() + line->lastBlock().length())
                continue;
            const int raw = position - line->source.position();
            for (const auto &r : std::as_const(line->runs)) {
                const int offset = qBound(0, raw - r.raw, r.length);
                int gap = qAbs(r.raw + offset - raw);
                if (gap < distance) {
                    best = b.position() + r.visible + offset;
                    distance = gap;
                    if (!gap)
                        return best;
                }
            }
            if (!line->cell)
                break;
        }
        return best;
    };
    const int start = locate(original.anchor());
    const int stop = original.hasSelection() ? locate(original.position()) : start;
    if (start >= 0 && stop >= 0 && qMax(start, stop) < view->document()->characterCount()) {
        QTextCursor cursor(view->document());
        cursor.setPosition(start);
        cursor.setPosition(stop, QTextCursor::KeepAnchor);
        view->setTextCursor(cursor);
    }
}

bool LiveEdit::selectSource(bool notify)
{
    finishCell();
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

bool LiveEdit::formatSelection(const QString &left, const QString &right)
{
    finishCell();
    const auto current = view->textCursor();
    if (!current.hasSelection() || invalid)
        return false;
    const auto block = current.document()->findBlock(current.selectionStart());
    const auto line = mapping(block);
    if (!line || current.hasComplexSelection())
        return false;
    auto p = line->patch(current.selectionStart() - block.position(),
                         current.selectionEnd() - current.selectionStart());
    if (!p || p->first == p->last)
        return false;
    // For a partial overlap split the old style at each boundary, preserving
    // both link destinations and the styles of the selected fragments.
    const int base = line->source.position();
    auto slice = [&](int a, int b) {
        QTextCursor part(line->source);
        part.setPosition(base + a);
        part.setPosition(base + b, QTextCursor::KeepAnchor);
        return part.selectedText();
    };
    auto body = slice(p->begin, p->end);
    QString open = left, close = right;
    bool unwrap = false;
    for (auto s : line->spans) {
        if (s.inner == p->begin && s.finish == p->end) {
            const auto mark = slice(s.begin, s.inner);
            if ((mark == left && slice(s.finish, s.end) == right)
                || (left == "**" && mark == "__") || (left == "*" && mark == "_")) {
                p->begin = s.begin;
                p->end = s.end;
                open.clear();
                close.clear();
                unwrap = true;
                break;
            }
        }
        if (s.inner < p->begin && p->begin < s.finish && s.finish < p->end)
            body.prepend(slice(s.begin, s.inner));
        if (s.inner > p->begin && s.inner < p->end && p->end < s.finish)
            body += slice(s.finish, s.end);
    }
    if (!unwrap) {
        if ((left == "**" || left == "*") && body.contains('*'))
            open = close = QString(left.size(), '_');
        if (left == "`" || (left == "[" && body.contains("]("))) {
            emit protectedText();
            return true;
        }
    }
    QTextCursor edit(line->source);
    edit.setPosition(base + p->begin);
    edit.setPosition(base + p->end, QTextCursor::KeepAnchor);
    edit.insertText(p->close + open + body + close + p->reopen);
    const int anchor = base + p->begin + p->close.size() + open.size();
    edit.setPosition(anchor);
    edit.setPosition(anchor + body.size(), QTextCursor::KeepAnchor);
    source->setTextCursor(edit);
    emit rebuild();
    view->setFocus();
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
    if (!active || invalid || writing || view->installingGraphics() || (!removed && !added))
        return;
    auto doc = view->document();
    auto block = doc->findBlock(position);
    auto line = mapping(block);
    // Qt may report the whole block including its paragraph separator for an
    // IME commit or preedit update. Restrict it to the changed literal text.
    const auto &before = view->beforeInputMethod();
    if (!before.isNull() && line && before.size() == line->length
        && block.length() - 1 == line->length - removed + added) {
        const auto diff = difference(before, block.text());
        position = block.position() + diff.start;
        removed = diff.removed;
        added = diff.added;
        if (!removed && !added)
            return;
    }
    const int start = position - block.position();
    if (!line || position + added >= doc->characterCount()) {
        rejectEdit();
        return;
    }
    QTextCursor inserted(doc);
    inserted.setPosition(position);
    inserted.setPosition(position + added, QTextCursor::KeepAnchor);
    applyChange(block, start, removed, inserted.selectedText());
}

void LiveEdit::applyChange(QTextBlock block, int start, int removed, QString text)
{
    const int added = text.size();
    auto line = mapping(block);
    const auto patch = line ? line->patch(start, removed, !added) : std::nullopt;
    if (!patch || text.contains(QChar::ObjectReplacementCharacter) || text.contains(QChar(0xfdd0))
        || text.contains(QChar(0xfdd1))) {
        rejectEdit();
        return;
    }
    const bool multiline = text.contains(QChar::ParagraphSeparator);
    if ((line->cell && multiline) || (!input && !multiline && block.length() - 1 != line->length + added - removed)) {
        rejectEdit();
        return;
    }
    QTextCursor edit(line->source);
    const int raw = line->source.position() + patch->begin;
    edit.setPosition(raw);
    edit.setPosition(line->source.position() + patch->end, QTextCursor::KeepAnchor);
    auto replacement = patch->close + (line->cell ? escapeCell(text) : text) + patch->reopen;
    // Clearing an unbordered edge cell must not turn its only separator
    // into a table border and silently shift the other columns.
    if (line->cell && !added && removed == line->length) {
        const auto row = line->source.text();
        const auto tableCursor = QTextCursor(block);
        auto table = tableCursor.currentTable();
        const int col = table->cellAt(tableCursor).column();
        if (col == 0 && !row.trimmed().startsWith('|'))
            replacement.prepend('|');
        if (col == table->columns() - 1 && !row.trimmed().endsWith('|'))
            replacement += '|';
    }
    if (edit.selectedText() == replacement)
        return;
    const bool pending = view->isRendering();
    if (pending)
        view->cancelGraphics();
    static const QRegularExpression markup(R"([*_\x60$~#<>\[\]()\\\n])");
    bool reparse = pending || multiline || markup.match(text).hasMatch()
        || markup.match(edit.selectedText()).hasMatch() || patch->first != patch->last;
    text.replace(QChar::ParagraphSeparator, '\n');
    {
        QScopedValueRollback guard(writing, true);
        edit.insertText(replacement);
        if (!patch->reopen.isEmpty())
            edit.setPosition(edit.position() - patch->reopen.size());
        source->setTextCursor(edit);
    }
    if (multiline || (line->cell && !added && replacement.contains('|'))) {
        invalid = true;
        QTimer::singleShot(0, this, [this] {
            if (active && invalid)
                emit rebuild();
        });
        return;
    }
    line->splice(*patch, start, removed, text, replacement.size());
    if (line->cell)
        shiftCells(block, replacement.size() - (patch->end - patch->begin));
    if (input)
        pendingSyntax |= reparse;
    else if (reparse)
        emit syntaxChanged();
}

// Qt lays out every row of a QTextTable on each mutation. For large tables
// paint and edit just the active cell until focus leaves it. Source edits and
// undo commands still happen immediately, including for IME commits.
bool LiveEdit::beginCell(QEvent *event)
{
    const auto cursor = view->textCursor();
    auto table = cursor.currentTable();
    if (!table || table->rows() * table->columns() < 120 || invalid || cursor.hasComplexSelection()
        || view->isRendering() || cursor.selectionStart() < cursor.block().position())
        return false;
    auto block = cursor.block();
    auto line = mapping(block);
    if (!line || !line->cell || line->length != block.length() - 1 || line->length > 16384
        || block.text().contains(QChar::ObjectReplacementCharacter)
        || block.text().contains(QChar::LineSeparator))
        return false;
    const auto bounds = view->document()->documentLayout()->blockBoundingRect(block)
        .translated(-view->horizontalScrollBar()->value(), -view->verticalScrollBar()->value());
    const auto caret = view->cursorRect(cursor);
    editingCell = block;
    cellText = block.text();
    pendingSyntax = false;
    input = new QLineEdit(view->viewport());
    input->setAccessibleName("编辑单元格");
    input->setFont(view->document()->defaultFont());
    input->setText(cellText);
    input->setSelection(cursor.anchor() - block.position(), cursor.position() - cursor.anchor());
    int width = qMin(view->viewport()->width(), qMax(110, qRound(bounds.width()) + 14));
    const int height = qMax(input->sizeHint().height(), caret.height() + 8);
    input->setGeometry(qBound(0, qRound(bounds.left()) - 7, view->viewport()->width() - width),
                       caret.center().y() - height / 2, width, height);
    connect(input, &QLineEdit::textEdited, this, &LiveEdit::cellChanged);
    input->installEventFilter(this);
    input->show();
    input->setFocus();
    if (input)
        QApplication::sendEvent(input, event);
    return true;
}

void LiveEdit::cellChanged(const QString &text)
{
    if (!input || invalid)
        return;
    const auto diff = difference(cellText, text);
    applyChange(editingCell, diff.start, diff.removed, text.mid(diff.start, diff.added));
    cellText = text;
}

void LiveEdit::finishCell()
{
    if (!input)
        return;
    auto field = std::exchange(input, nullptr);
    field->removeEventFilter(this);
    disconnect(field, nullptr, this, nullptr);
    const int start = field->hasSelectedText() ? field->selectionStart() : field->cursorPosition();
    const int end = start + field->selectedText().size();
    const bool focus = field->hasFocus();
    field->hide();
    field->deleteLater();
    if (focus)
        view->setFocus();
    if (!invalid && editingCell.isValid() && editingCell.document() == view->document()) {
        QScopedValueRollback guard(writing, true);
        QTextCursor cursor(editingCell);
        const auto previous = editingCell.text();
        if (cellText != previous) {
            const auto diff = difference(previous, cellText);
            cursor.setPosition(editingCell.position() + diff.start);
            cursor.setPosition(cursor.position() + diff.removed, QTextCursor::KeepAnchor);
            cursor.insertText(cellText.mid(diff.start, diff.added));
        }
        cursor.setPosition(editingCell.position() + start);
        cursor.setPosition(editingCell.position() + end, QTextCursor::KeepAnchor);
        view->setTextCursor(cursor);
    }
    cellText.clear();
    editingCell = {};
    if (pendingSyntax) {
        pendingSyntax = false;
        emit syntaxChanged();
    }
}

void LiveEdit::tableAction(TableAction action)
{
    finishCell();
    QTextCursor cursor;
    if (!active || invalid || !changeTable(view->textCursor(), action, cursor)) {
        emit protectedText();
        return;
    }
    source->setTextCursor(cursor);
    emit rebuild();
}

void LiveEdit::moveCell(bool backwards, bool vertical)
{
    auto cursor = view->textCursor();
    auto table = cursor.currentTable();
    if (!table || cursor.hasComplexSelection())
        return;
    const auto here = table->cellAt(cursor);
    const int cols = table->columns();
    int next = here.row() * cols + here.column() + (backwards ? -1 : 1) * (vertical ? cols : 1);
    if (next < 0)
        return;
    if (next >= table->rows() * cols) {
        tableAction(TableAction::AddRow);
        if (vertical)
            return;
        table = view->textCursor().currentTable();
        if (!table || next >= table->rows() * cols)
            return;
    }
    auto dest = table->cellAt(next / cols, next % cols).firstCursorPosition();
    if (!vertical)
        dest.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
    view->setTextCursor(dest);
}

bool LiveEdit::eventFilter(QObject *target, QEvent *event)
{
    if (input && target == input) {
        if (event->type() == QEvent::FocusOut && static_cast<QFocusEvent *>(event)->reason() != Qt::PopupFocusReason)
            finishCell();
        if (event->type() == QEvent::KeyPress) {
            auto key = static_cast<QKeyEvent *>(event);
            if (key->key() == Qt::Key_Escape) {
                finishCell();
                return true;
            }
            if (key->key() == Qt::Key_Tab || key->key() == Qt::Key_Backtab
                || key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter
                || key->matches(QKeySequence::Undo) || key->matches(QKeySequence::Redo)) {
                finishCell();
                return eventFilter(view, event);
            }
        }
    }
    if (active && target == view && event->type() == QEvent::InputMethod && !input && beginCell(event))
        return true;
    if (input && target == view->viewport() && (event->type() == QEvent::MouseButtonPress
                                               || event->type() == QEvent::Resize))
        finishCell();
    if (active && target == view->viewport() && event->type() == QEvent::MouseButtonPress) {
        auto mouse = static_cast<QMouseEvent *>(event);
        auto cursor = view->cursorForPosition(mouse->position().toPoint());
        cursor.movePosition(QTextCursor::StartOfBlock);
        const auto rect = view->cursorRect(cursor);
        const auto distance = rect.left() - mouse->position().x();
        if (mouse->button() == Qt::LeftButton && cursor.block().textList()
            && distance > 0 && distance <= rect.height() && mouse->position().y() >= rect.top()
            && mouse->position().y() <= rect.bottom()
            && cursor.blockFormat().marker() != QTextBlockFormat::MarkerType::NoMarker) {
            toggleTask(cursor.block());
            return true;
        }
    }
    if (active && target == view->viewport() && event->type() == QEvent::ContextMenu) {
        auto context = static_cast<QContextMenuEvent *>(event);
        auto cursor = context->reason() == QContextMenuEvent::Keyboard
            ? view->textCursor() : view->cursorForPosition(context->pos());
        if (auto table = cursor.currentTable()) {
            if (cursor.block() != view->textCursor().block())
                view->setTextCursor(cursor);
            std::unique_ptr<QMenu> menu(view->createStandardContextMenu());
            menu->addSeparator();
            const auto add = [this, &menu](const QString &name, TableAction action) {
                return menu->addAction(name, this, [this, action] { tableAction(action); });
            };
            add("下方插入行", TableAction::AddRow);
            add("删除当前行", TableAction::DeleteRow)->setEnabled(table->cellAt(cursor).row() != 0);
            add("右侧插入列", TableAction::AddColumn);
            add("删除当前列", TableAction::DeleteColumn)->setEnabled(table->columns() > 1);
            menu->addSeparator();
            add("列左对齐", TableAction::Left);
            add("列居中", TableAction::Center);
            add("列右对齐", TableAction::Right);
            menu->exec(context->globalPos());
            return true;
        }
    }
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
        // Unhandled keys can bubble up from the editor. Never send them
        // back to the child that just ignored them.
        if (input)
            return true;
        if (key->matches(QKeySequence::Undo) || key->matches(QKeySequence::Redo)) {
            emit historyRequested(key->matches(QKeySequence::Redo));
            return true;
        }
        const auto cursor = view->textCursor();
        const bool enter = key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter;
        const bool tab = key->key() == Qt::Key_Tab || key->key() == Qt::Key_Backtab;
        const bool reverse = key->key() == Qt::Key_Backtab || key->modifiers().testFlag(Qt::ShiftModifier);
        if ((enter || tab) && cursor.currentTable()) {
            if (enter && key->modifiers().testFlag(Qt::ControlModifier))
                tableAction(TableAction::AddRow);
            else
                moveCell(reverse, enter);
            return true;
        }
        if (cursor.block().textList()) {
            if (tab) {
                indentList(reverse);
                return true;
            }
            if (enter && key->modifiers().testFlag(Qt::ControlModifier)) {
                toggleTask(cursor.block());
                return true;
            }
            if (!cursor.hasSelection() && cursor.atBlockStart() && key->key() == Qt::Key_Backspace
                && cursor.block().textList()->format().indent() > 1) {
                indentList(true);
                return true;
            }
        }
        if (enter) {
            paragraph();
            return true;
        }
        const bool typing = !key->text().isEmpty() && key->text().front().isPrint()
            && !key->modifiers().testFlag(Qt::ControlModifier);
        if ((typing || key->key() == Qt::Key_Backspace || key->key() == Qt::Key_Delete
             || key->matches(QKeySequence::Paste) || key->matches(QKeySequence::Cut)) && beginCell(event))
            return true;
        if (!cursor.hasSelection() && ((key->key() == Qt::Key_Backspace && cursor.atBlockStart())
            || (key->key() == Qt::Key_Delete && cursor.atBlockEnd()))) {
            join(key->key() == Qt::Key_Backspace);
            return true;
        }
    }
    return QObject::eventFilter(target, event);
}

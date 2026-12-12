#pragma once

#include "livetable.h"
#include <QObject>
#include <QTextBlock>

class Editor;
class QLineEdit;
class Preview;
struct ParsedMarkdown;

// Only the active rendered editor needs a mapping. The source document owns
// all undo commands and is always the document that is saved.
class LiveEdit final : public QObject {
    Q_OBJECT
public:
    LiveEdit(Editor *editor, Preview *preview);
    void setEnabled(bool enabled);
    bool mirroring() const { return writing; }
    void prepare(ParsedMarkdown &parsed, const QString &source);
    void mapBlocks(QTextDocument *doc, const ParsedMarkdown &parsed);
    void attach();
    bool selectSource(bool notify = true);
    void restoreCursor();
    void tableAction(Live::TableAction action);
    bool formatSelection(const QString &left, const QString &right);
    void finishCell();

signals:
    void rebuild();
    void syntaxChanged();
    void protectedText();
    void historyRequested(bool redo);
    void editExpression(int index, const QString &body);

protected:
    bool eventFilter(QObject *target, QEvent *event) override;

private:
    void changed(int position, int removed, int added);
    void applyChange(QTextBlock block, int start, int removed, QString text);
    bool beginCell(QEvent *event);
    void cellChanged(const QString &text);
    void paragraph();
    void join(bool previous);
    void moveCell(bool backwards, bool vertical);
    void indentList(bool outdent);
    void toggleTask(QTextBlock block);
    void rejectEdit();
    Editor *source;
    Preview *view;
    bool active = false, writing = false, invalid = false;
    QString marker;
    QTextBlock caretLine;
    QMetaObject::Connection changes;
    QLineEdit *input = nullptr;
    QTextBlock editingCell;
    QString cellText;
    bool pendingSyntax = false;
};

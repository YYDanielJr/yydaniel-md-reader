#pragma once

#include <QObject>
#include <QTextBlock>

class Editor;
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
    void paragraph();
    void join(bool previous);
    void rejectEdit();
    Editor *source;
    Preview *view;
    bool active = false, writing = false, invalid = false;
    QString marker;
    QTextBlock caretLine;
    QMetaObject::Connection changes;
};

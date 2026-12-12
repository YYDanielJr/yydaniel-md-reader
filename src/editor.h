#pragma once

#include "appearance.h"
#include <QPlainTextEdit>
#include <optional>

class QSyntaxHighlighter;
int fenceState(QStringView line, int state);

struct Heading {
    int position;
    int level;
    QString title;
};

class Editor final : public QPlainTextEdit {
    Q_OBJECT
public:
    explicit Editor(QWidget *parent = nullptr);
    void setAppearance(const Colors &theme, int zoom);
    void loadText(const QString &text, bool defer = false);
    void ensureLoaded();
    qsizetype sourceLength() const;
    void updateHighlighting();
    QString source() const;
    QList<Heading> headings() const;
    void wrap(const QString &left, const QString &right, const QString &placeholder);
    void prefixLines(const QString &prefix, bool isHeading = false);

protected:
    void resizeEvent(QResizeEvent *event) override;
    bool eventFilter(QObject *target, QEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    bool canInsertFromMimeData(const QMimeData *source) const override;
    void insertFromMimeData(const QMimeData *source) override;

private:
    void highlightLine();
    void resizeGutter();

    QWidget *gutter;
    QSyntaxHighlighter *highlighter;
    std::optional<QString> deferred;
    Colors colors;
};

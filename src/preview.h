#pragma once

#include "appearance.h"
#include "graphics.h"
#include <QTextBrowser>

class Preview final : public QTextBrowser {
    Q_OBJECT
public:
    explicit Preview(QWidget *parent = nullptr);
    void render(const QString &source, const QString &directory, const Colors &theme, int zoom);
    void release();
    bool isRendering() const { return graphics.busy(); }
    void showHeading(int index);

signals:
    void openRequested(const QString &path);
    void graphicsReady();

protected:
    void resizeEvent(QResizeEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    void replaceDocument(QTextDocument *next);
    void jumpTo(const QTextBlock &block);
    Colors colors;
    Graphics graphics{this};
};

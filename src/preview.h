#pragma once

#include "appearance.h"
#include "graphics.h"
#include <QTextBrowser>

class LiveEdit;
class QLabel;

class Preview final : public QTextBrowser {
    Q_OBJECT
public:
    explicit Preview(QWidget *parent = nullptr);
    void render(const QString &source, const QString &directory, const Colors &theme, int zoom,
                LiveEdit *live = nullptr);
    bool installingGraphics() const { return graphics.installing(); }
    const QString &beforeInputMethod() const { return imeText; }
    bool composing() const { return inPreedit; }
    void cancelGraphics() { graphics.cancel(); }
    void release();
    bool isRendering() const { return graphics.busy(); }
    void showHeading(int index);
    void setPageWidth(int percent);
    void showWidthGuide(int percent);
    void hideWidthGuide();

signals:
    void openRequested(const QString &path);
    void graphicsReady();
    void compositionFinished();
    void pageWidthRequested(int percent);

protected:
    void resizeEvent(QResizeEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void inputMethodEvent(QInputMethodEvent *event) override;

private:
    class WidthGrip;
    WidthGrip *leftGrip, *rightGrip;
    QLabel *widthLabel;
    int availableWidth() const;
    int columnWidth(int percent) const;
    void positionGrips(int pixels);
    void updateMargins();
    void replaceDocument(QTextDocument *next);
    void jumpTo(const QTextBlock &block);
    Colors colors;
    QString imeText;
    bool inPreedit = false;
    Graphics graphics{this};
};

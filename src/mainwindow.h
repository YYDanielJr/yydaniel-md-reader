#pragma once

#include "appearance.h"
#include "documentfile.h"

#include <QMainWindow>
#include <QSettings>
#include <QTimer>

class Editor;
class LiveEdit;
class Preview;
class QButtonGroup;
class QHBoxLayout;
class QLabel;
class QLineEdit;
class QListWidget;
class QMenu;
class QSplitter;
class QToolButton;

class MainWindow final : public QMainWindow {
    Q_OBJECT
public:
    enum Mode { Source, Split, Read, Visual };
    explicit MainWindow(QWidget *parent = nullptr);
    void start();
    bool openFile(const QString &path);
    void setMode(Mode next);

protected:
    void showEvent(QShowEvent *event) override;
    void closeEvent(QCloseEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;
    bool eventFilter(QObject *target, QEvent *event) override;

private:
    void buildWindow();
    void buildCommands(QHBoxLayout *row);
    void buildWidthMenu(QHBoxLayout *row);
    void setPageWidth(int percent);
    void buildFormatBar(QHBoxLayout *row);
    void formatText(const std::function<void()> &operation, bool inlineText = false);
    void history(bool redo);
    void editExpression(int index, const QString &body);
    void buildSearch(QHBoxLayout *row);
    void buildStatus(QHBoxLayout *row);
    void applyAppearance();
    void setZoom(int percent);
    void updateStatus();
    void updateEditHint();
    void showProtectedHint();
    void updateTitle();
    void scheduleRefresh();
    void refresh();
    void updateOutline();
    void jumpToHeading(int index);
    void syncScroll(bool fromSource);
    void findText(bool backward, bool incremental = false);
    void toggleSearch(bool show);
    void chooseFile();
    void setDocument(DocumentFile info, const QString &text, bool example = false);
    void newDocument(const QString &samplePath = {});
    bool maybeSave();
    bool save(bool saveAs);
    void rememberFile();

    QSettings settings;
    DocumentFile file;
    Colors colors;
    Mode mode = Split;
    int zoom = 100;
    bool example = false;
    bool updating = false;
    bool dirty = true;
    bool outlineDirty = true;
    QTimer timer, hintTimer;

    Editor *editor;
    Preview *preview;
    LiveEdit *live;
    QSplitter *splitter;
    QWidget *formatBar = nullptr, *findBar, *outline;
    QButtonGroup *modes;
    QToolButton *sync, *outlineButton, *undoButton, *redoButton, *zoomButton, *widthButton;
    QLabel *positionLabel, *formatLabel, *nameLabel, *hint, *empty;
    QLabel *editHint;
    QLineEdit *query;
    QListWidget *headings;
    QMenu *recent;
};

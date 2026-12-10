#include "core/Theme.h"

#include <QApplication>
#include <QHash>
#include <QPainter>
#include <QPalette>
#include <QProxyStyle>
#include <QStyleFactory>

// Resources in a static library must be registered explicitly (outside any namespace).
static void initCoreResources() { Q_INIT_RESOURCE(core); }

namespace lumen::theme {

namespace {

Colors darkColors()
{
    Colors c;
    c.window = QColor("#2e2e2e");  c.base = QColor("#252526");   c.alt = QColor("#2a2a2b");
    c.button = QColor("#353535");  c.text = QColor("#e6e6e6");   c.dimText = QColor("#8a8a8a");
    c.border = QColor("#1f1f1f");  c.header = QColor("#353535"); c.hover = QColor("#404040");
    c.accent = QColor("#3a8ee6");

    c.editorBg = QColor("#1e1e1e");     c.editorText = QColor("#d4d4d4");
    c.editorSelection = QColor("#264f78"); c.currentLine = QColor("#2a2d2e");
    c.gutterText = QColor("#6e7681");   c.gutterCurrent = QColor("#c6c6c6");

    // Roughly Studio's dark script theme.
    c.synKeyword = QColor("#f86d7c"); c.synBuiltin = QColor("#84d6f7"); c.synNumber = QColor("#ffc600");
    c.synString = QColor("#adf195");  c.synComment = QColor("#6a737d"); c.synFunction = QColor("#fdfbac");

    c.logInfo = QColor("#e0e0e0"); c.logWarning = QColor("#ffb74d"); c.logError = QColor("#ef5350");
    c.logSystem = QColor("#64b5f6"); c.logTime = QColor("#7a7a85");
    return c;
}

Colors lightColors()
{
    Colors c;
    c.window = QColor("#f3f3f3");  c.base = QColor("#ffffff");   c.alt = QColor("#f7f7f7");
    c.button = QColor("#e9e9e9");  c.text = QColor("#1e1e1e");   c.dimText = QColor("#6e6e6e");
    c.border = QColor("#cfcfcf");  c.header = QColor("#e6e6e6"); c.hover = QColor("#d9d9d9");
    c.accent = QColor("#2f7de1");

    c.editorBg = QColor("#ffffff");     c.editorText = QColor("#1e1e1e");
    c.editorSelection = QColor("#add6ff"); c.currentLine = QColor("#f2f5f9");
    c.gutterText = QColor("#a0a0a0");   c.gutterCurrent = QColor("#333333");

    c.synKeyword = QColor("#0033b3"); c.synBuiltin = QColor("#00627a"); c.synNumber = QColor("#1750eb");
    c.synString = QColor("#067d17");  c.synComment = QColor("#8c8c8c"); c.synFunction = QColor("#795e26");

    c.logInfo = QColor("#1e1e1e"); c.logWarning = QColor("#b26a00"); c.logError = QColor("#c62828");
    c.logSystem = QColor("#1565c0"); c.logTime = QColor("#8a8a8a");
    return c;
}

Mode g_mode = Mode::Dark;
Colors g_colors = darkColors();

// @name@ placeholders are replaced with the theme's colours.
const char* kStyleSheet = R"(
    QMainWindow::separator { background: @border@; width: 3px; height: 3px; }
    QDockWidget::title { background: @header@; padding: 4px 6px; border-bottom: 1px solid @border@; }

    QTabWidget::pane { border: 0; border-top: 1px solid @border@; }
    QTabBar::tab {
        background: @window@; color: @dimText@; padding: 6px 10px 6px 10px; min-width: 60px;
        border: 0; border-right: 1px solid @border@; border-top: 2px solid transparent;
    }
    QTabBar::tab:selected { background: @editorBg@; color: @text@; border-top: 2px solid @accent@; }
    QTabBar::tab:hover:!selected { background: @hover@; color: @text@; }
    QTabBar::close-button {
        image: url(:/lumen/icons/close-@mode@.svg); subcontrol-position: right;
        width: 14px; height: 14px; margin-left: 6px; border-radius: 3px;
    }
    QTabBar::close-button:hover { background: @hover@; }

    QToolBar { background: @window@; border-bottom: 1px solid @border@; spacing: 4px; padding: 3px; }
    QToolButton { padding      : 3px -1px  3px  3px ; border-radius: 3px; }
    QToolButton:hover { background: @hover@; }
    QToolButton:checked { background: @accent@; }
    QMenuBar { background: @window@; border-bottom: 1px solid @border@; }
    QMenuBar::item:selected { background: @hover@; }
    QMenu { background: @base@; border: 1px solid @border@; }
    QMenu::item:selected { background: @accent@; color: white; }
    QTreeView, QListView, QPlainTextEdit { border: 0; }
    QHeaderView::section { background: @header@; border: 0; border-right: 1px solid @border@; padding: 3px 6px; }
    QStatusBar { background: @window@; border-top: 1px solid @border@; }

    QLabel#DimLabel { color: @dimText@; }
    QLabel#BrandTitle { font-size: 26px; font-weight: 600; }
    QLabel#SectionTitle { font-size: 16px; font-weight: 600; }
    QListWidget#RecentList { background: @alt@; border: 1px solid @border@; }
    QListWidget#RecentList::item { padding: 8px; }
    QLabel#PropertiesHeader { padding: 5px 6px; background: @header@; border-bottom: 1px solid @border@; }
    QScrollArea#ImagePreview { background: @editorBg@; }
    lumen--FindBar { background: @header@; border-top: 1px solid @border@; }
    lumen--CodeEditor {
        background: @editorBg@; color: @editorText@; selection-background-color: @editorSelection@;
    }
    QListView#CompleterPopup {
        background: @base@; color: @text@; border: 1px solid @border@;
        selection-background-color: @accent@; selection-color: white;
    }
    QFrame#TabSwitcher { background: @base@; border: 1px solid @border@; }
    QFrame#TabSwitcher QListWidget { background: @base@; color: @text@; selection-background-color: @accent@; selection-color: white; }
    QLabel#InfoPopup {
        background: @base@; color: @text@; border: 1px solid @border@; padding: 5px 7px;
    }

)";

QString buildStyleSheet(const Colors& c, Mode mode)
{
    const QHash<QString, QColor> map = {
        {"window", c.window}, {"base", c.base}, {"alt", c.alt}, {"text", c.text},
        {"dimText", c.dimText}, {"border", c.border}, {"header", c.header}, {"hover", c.hover},
        {"accent", c.accent}, {"editorBg", c.editorBg}, {"editorText", c.editorText},
        {"editorSelection", c.editorSelection},
    };
    QString qss = QString::fromLatin1(kStyleSheet);
    for (auto it = map.begin(); it != map.end(); ++it)
        qss.replace('@' + it.key() + '@', it.value().name());
    qss.replace("@mode@", mode == Mode::Dark ? "dark" : "light");
    return qss;
}

// Fusion centres a button's icon and its text separately, and because of the
// font's descent the text ends up 1-2 px lower than the icon. Nudge small
// icons down so they line up with the text's visual centre (tool buttons,
// push buttons, tabs, ...).
class LumenStyle : public QProxyStyle
{
public:
    using QProxyStyle::QProxyStyle;

    void drawItemPixmap(QPainter* painter, const QRect& rect, int alignment, const QPixmap& pixmap) const override
    {
        const qreal h = pixmap.height() / pixmap.devicePixelRatio();
        if ((alignment & Qt::AlignVCenter) && h <= 24) {
            QProxyStyle::drawItemPixmap(painter, rect.translated(0, 1), alignment, pixmap);
            return;
        }
        QProxyStyle::drawItemPixmap(painter, rect, alignment, pixmap);
    }
};

} // namespace
void apply(QApplication& app, Mode mode)
{
    initCoreResources();
    g_mode = mode;
    g_colors = mode == Mode::Dark ? darkColors() : lightColors();
    const Colors& c = g_colors;

    app.setStyle(new LumenStyle(QStyleFactory::create("Fusion")));

    QPalette p;
    p.setColor(QPalette::Window, c.window);
    p.setColor(QPalette::WindowText, c.text);
    p.setColor(QPalette::Base, c.base);
    p.setColor(QPalette::AlternateBase, c.alt);
    p.setColor(QPalette::ToolTipBase, c.base);
    p.setColor(QPalette::ToolTipText, c.text);
    p.setColor(QPalette::Text, c.text);
    p.setColor(QPalette::Button, c.button);
    p.setColor(QPalette::ButtonText, c.text);
    p.setColor(QPalette::BrightText, Qt::red);
    p.setColor(QPalette::Link, c.accent);
    p.setColor(QPalette::Highlight, c.accent);
    p.setColor(QPalette::HighlightedText, Qt::white);
    p.setColor(QPalette::PlaceholderText, c.dimText);
    p.setColor(QPalette::Mid, c.border);
    p.setColor(QPalette::Disabled, QPalette::Text, c.dimText);
    p.setColor(QPalette::Disabled, QPalette::ButtonText, c.dimText);
    p.setColor(QPalette::Disabled, QPalette::WindowText, c.dimText);
    app.setPalette(p);

    app.setStyleSheet(buildStyleSheet(c, mode));
}

Mode mode() { return g_mode; }
const Colors& colors() { return g_colors; }

} // namespace lumen::theme

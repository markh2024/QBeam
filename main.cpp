#include <QApplication>
#include <QStyle>
#include "mainwindow.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setOrganizationName("EliteServices");
    app.setApplicationName("QBeam");
    app.setStyle("Fusion");
    app.setPalette(app.style()->standardPalette());
    app.setStyleSheet(R"(
        QMenuBar, QToolBar { background:#1f3a5f; color:white; }
        QMenuBar::item:selected { background:#35598a; }
        QToolBar QToolButton { color:white; padding:6px 12px; border-radius:4px; }
        QToolBar QToolButton:hover { background:#35598a; }
        QHeaderView::section { background:#e4eaf2; color:#1f3a5f; font-weight:bold;
            padding:5px; border:0; border-right:1px solid #c5cfdd; }
        QTableView, QTreeView { selection-background-color:#35598a; selection-color:white; }
        QPlainTextEdit { font-family:monospace; background:#101820; color:#d7e3f0; }
        QScrollBar:vertical { background:#e4eaf2; width:16px; margin:0; }
        QScrollBar:horizontal { background:#e4eaf2; height:16px; margin:0; }
        QScrollBar::handle { background:#35598a; border-radius:6px; margin:2px; }
        QScrollBar::handle:vertical { min-height:30px; }
        QScrollBar::handle:horizontal { min-width:30px; }
        QScrollBar::handle:hover { background:#4f7ab5; }
        QScrollBar::handle:pressed { background:#3f8f5f; }
        QScrollBar::add-line, QScrollBar::sub-line { width:0; height:0; }
        QScrollBar::add-page, QScrollBar::sub-page { background:none; }
        QProgressBar { border:1px solid #8aa0bd; border-radius:4px; text-align:center; }
        QProgressBar::chunk { background:#3f8f5f; }
    )");
    MainWindow w;
    w.show();
    return app.exec();
}

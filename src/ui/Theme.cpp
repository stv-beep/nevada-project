#include "ui/Theme.h"
#include <QApplication>
#include <QPalette>
#include <QStyleFactory>

namespace Theme {
void apply(QApplication& app) {
    app.setStyle(QStyleFactory::create("Fusion"));
    QPalette p;
    p.setColor(QPalette::Window, QColor(0x2d, 0x2d, 0x2d));
    p.setColor(QPalette::WindowText, text());
    p.setColor(QPalette::Base, QColor(0x22, 0x22, 0x22));
    p.setColor(QPalette::AlternateBase, QColor(0x2a, 0x2a, 0x2a));
    p.setColor(QPalette::ToolTipBase, QColor(0x40, 0x40, 0x40));
    p.setColor(QPalette::ToolTipText, text());
    p.setColor(QPalette::Text, text());
    p.setColor(QPalette::Button, QColor(0x3a, 0x3a, 0x3a));
    p.setColor(QPalette::ButtonText, text());
    p.setColor(QPalette::BrightText, Qt::white);
    p.setColor(QPalette::Highlight, accent());
    p.setColor(QPalette::HighlightedText, Qt::white);
    p.setColor(QPalette::Link, accent());
    p.setColor(QPalette::Disabled, QPalette::Text, textDim());
    p.setColor(QPalette::Disabled, QPalette::ButtonText, textDim());
    p.setColor(QPalette::Disabled, QPalette::WindowText, textDim());
    app.setPalette(p);
    app.setStyleSheet(
        "QMainWindow::separator { background: #1e1e1e; width: 4px; height: 4px; }"
        "QDockWidget { color: #ddd; titlebar-close-icon: none; }"
        "QDockWidget::title { background: #383838; padding: 4px 6px; border-bottom: 1px solid #1e1e1e; }"
        "QMenuBar { background: #2d2d2d; } QMenuBar::item:selected { background: #444; }"
        "QMenu { background: #333; border: 1px solid #222; } QMenu::item:selected { background: #4d8fe8; }"
        "QMenu::separator { height: 1px; background: #444; margin: 3px 6px; }"
        "QToolBar { background: #2d2d2d; border: none; spacing: 2px; padding: 2px; }"
        "QToolButton { color: #ddd; background: transparent; border: 1px solid transparent; border-radius: 3px; padding: 3px 6px; }"
        "QToolButton:hover { background: #444; border-color: #555; }"
        "QToolButton:checked { background: #3d5f8f; border-color: #4d8fe8; }"
        "QListWidget { background: #222; border: none; }"
        "QStatusBar { background: #252525; color: #aaa; }"
        "QProgressBar { border: 1px solid #444; border-radius: 3px; background: #222; text-align: center; }"
        "QProgressBar::chunk { background: #4d8fe8; }"
        "QTabBar::tab { background: #333; padding: 5px 12px; border: 1px solid #222; }"
        "QTabBar::tab:selected { background: #444; }");
}
}  // namespace Theme

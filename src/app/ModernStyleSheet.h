// ============================================================================
// 文件位置: src/app/ModernStyleSheet.h & ModernStyleSheet.cpp (新增文件)
// 接入点:   在 src/app/MainWindow.cpp 的 MainWindow::applySettings() 末尾调用:
//             qApp->setStyleSheet(svedit::buildModernStyleSheet(activeTheme));
// 兼容基线: C++17 · Qt 5.15.2 (CentOS 7 manylinux2014) · Qt 6 (deepin 25)
// 护栏要求: 不修改 semanticColor() / semanticMarkColor()，保障 tst_theme_semantic 全绿
// ============================================================================

#pragma once
#include "app/Theme.h"
#include <QColor>
#include <QString>

namespace svedit
{

    struct ModernUiMetrics
    {
        int borderRadius = 4;
        int treeRowHeight = 26;
        int tabHeight = 32;
        int splitterWidth = 1;
        int editorFontSize = 13;
        bool compactToolbar = true;
        bool softScrollbars = true;
    };

    inline QString buildModernStyleSheet(const Theme &theme, const ModernUiMetrics &m = ModernUiMetrics())
    {
        // 基于当前主题 EditorThemeColors 与 QPalette 自动派生四层表面色，
        // 这样 9 套内置主题（浅色/深色/护眼米色/护眼绿/One Dark/Dracula 等）全部自动生效。
        const QColor editorBg = theme.editor.background;
        const bool isDark = editorBg.lightness() < 128;

        const QColor panelBg = theme.palette.color(QPalette::Window);
        const QColor activityBg = isDark ? panelBg.darker(118) : panelBg.darker(104);
        const QColor elevatedBg = isDark ? panelBg.lighter(115) : QColor("#ffffff");
        const QColor borderCol = isDark ? panelBg.lighter(135) : panelBg.darker(114);
        const QColor textPrimary = theme.palette.color(QPalette::WindowText);
        const QColor textMuted = mutedTextColor(theme.palette);
        const QColor accent = theme.palette.color(QPalette::Highlight);
        const QColor accentFg = theme.palette.color(QPalette::HighlightedText);
        const QColor selectionBg = theme.editor.selection;
        const QColor hoverBg = hoverFillColor(theme.palette);

        const int rSmall = qMax(0, m.borderRadius - 1);
        const int scrollW = m.softScrollbars ? 8 : 11;
        const int scrollR = m.softScrollbars ? 4 : 0;

        QString qss = QStringLiteral(R"QSS(
QMainWindow, QDialog { background-color: %1; color: %2; }
QMenuBar { background-color: %3; color: %2; border-bottom: 1px solid %4; padding: 2px 6px; }
QMenuBar::item { background: transparent; padding: 4px 8px; border-radius: %11px; }
QMenuBar::item:selected { background-color: %5; }
QMenu { background-color: %6; color: %2; border: 1px solid %4; padding: 4px; }
QMenu::item { padding: 5px 24px 5px 10px; border-radius: %11px; }
QMenu::item:selected { background-color: %5; }
QToolBar { background-color: %1; border: none; border-bottom: 1px solid %4; spacing: 2px; padding: 2px 6px; }
QToolButton { background: transparent; color: %2; border: 1px solid transparent; border-radius: %11px; padding: 3px 7px; }
QToolButton:hover { background-color: %5; }
QToolButton:checked { background-color: %5; border-color: %7; }
QWidget#sveditActivityBar { background-color: %3; border-right: 1px solid %4; min-width: 44px; max-width: 44px; }
QWidget#sveditActivityBar QToolButton { min-width: 34px; min-height: 34px; margin: 2px 4px; border-radius: %10px; color: %8; }
QWidget#sveditActivityBar QToolButton:hover { color: %2; background-color: %5; }
QWidget#sveditActivityBar QToolButton:checked { color: %9; background-color: %7; border-color: %7; }
QTabWidget::pane { border: none; border-top: 1px solid %4; background-color: %12; }
QTabBar { background-color: %1; qproperty-drawBase: 0; }
QTabBar::tab { background: transparent; color: %8; min-height: %13px; padding: 0 12px; border: none; border-right: 1px solid %4; border-bottom: 2px solid transparent; }
QTabBar::tab:hover { color: %2; background-color: %6; }
QTabBar::tab:selected { background-color: %12; color: %2; font-weight: 600; border-bottom: 2px solid %7; }
QSplitter::handle { background-color: %4; }
QSplitter::handle:horizontal { width: %14px; }
QSplitter::handle:vertical { height: %14px; }
QSplitter::handle:hover { background-color: %7; }
QTreeView, QListView, QTableView { background-color: %1; color: %2; border: none; outline: none; }
QTreeView::item, QListView::item { min-height: %15px; padding: 2px 6px; border-radius: %11px; }
QTreeView::item:hover, QListView::item:hover { background-color: %16; }
QTreeView::item:selected, QListView::item:selected { background-color: %5; color: %2; }
QLineEdit, QComboBox, QSpinBox { background-color: %12; color: %2; border: 1px solid %4; border-radius: %10px; padding: 4px 8px; }
QLineEdit:focus, QComboBox:focus, QSpinBox:focus { border-color: %7; }
QScrollBar:vertical { background: transparent; width: %17px; margin: 2px 1px; }
QScrollBar::handle:vertical { background: %4; min-height: 28px; border-radius: %18px; }
QScrollBar::handle:vertical:hover { background: %8; }
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0px; }
QScrollBar:horizontal { background: transparent; height: %17px; margin: 1px 2px; }
QScrollBar::handle:horizontal { background: %4; min-width: 28px; border-radius: %18px; }
QScrollBar::handle:horizontal:hover { background: %8; }
QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal { width: 0px; }
QStatusBar { background-color: %3; color: %8; border-top: 1px solid %4; min-height: 24px; }
QStatusBar::item { border: none; }
QPushButton { background-color: %6; color: %2; border: 1px solid %4; border-radius: %10px; padding: 5px 14px; min-height: 22px; }
QPushButton:hover { background-color: %5; }
QPushButton:default, QPushButton[primary="true"] { background-color: %7; color: %9; border-color: %7; font-weight: 600; }
QGroupBox { border: 1px solid %4; border-radius: %10px; margin-top: 10px; padding-top: 8px; font-weight: 600; }
QGroupBox::title { subcontrol-origin: margin; left: 10px; padding: 0 4px; color: %8; }
QHeaderView::section { background-color: %1; color: %8; border: none; border-right: 1px solid %4; border-bottom: 1px solid %4; padding: 5px 8px; font-weight: 600; }
QCheckBox, QRadioButton { spacing: 6px; color: %2; }
QCheckBox::indicator, QRadioButton::indicator { width: 14px; height: 14px; border: 1px solid %4; background-color: %12; }
QCheckBox::indicator { border-radius: %11px; }
QRadioButton::indicator { border-radius: 7px; }
QCheckBox::indicator:checked, QRadioButton::indicator:checked { background-color: %7; border-color: %7; }
QToolTip { background-color: %6; color: %2; border: 1px solid %4; border-radius: %10px; padding: 6px 10px; }
QListWidget#sveditSettingsNav { background-color: %1; border: none; border-right: 1px solid %4; padding: 6px; }
QListWidget#sveditSettingsNav::item { min-height: 28px; padding: 4px 10px; border-radius: %10px; }
QListWidget#sveditSettingsNav::item:selected { background-color: %5; color: %2; font-weight: 600; }
QDialog[sizeTier="standard"] { min-width: 600px; max-width: 600px; min-height: 360px; max-height: 360px; }
QDialog[sizeTier="palette"] { min-width: 540px; max-width: 540px; min-height: 330px; max-height: 330px; }
QFrame#sveditStickyHeader { background-color: %6; border-bottom: 1px solid %4; min-height: 24px; }
)QSS");

        return qss
            .arg(panelBg.name())     // %1
            .arg(textPrimary.name()) // %2
            .arg(activityBg.name())  // %3
            .arg(borderCol.name())   // %4
            .arg(selectionBg.name()) // %5
            .arg(elevatedBg.name())  // %6
            .arg(accent.name())      // %7
            .arg(textMuted.name())   // %8
            .arg(accentFg.name())    // %9
            .arg(m.borderRadius)     // %10
            .arg(rSmall)             // %11
            .arg(editorBg.name())    // %12
            .arg(m.tabHeight)        // %13
            .arg(m.splitterWidth)    // %14
            .arg(m.treeRowHeight)    // %15
            .arg(hoverBg.name())     // %16
            .arg(scrollW)            // %17
            .arg(scrollR);           // %18
    }

} // namespace svedit
// 当前导出预览基线主题: 浅色（现代升级） (light, 三面对比度 4.66–5.08:1)

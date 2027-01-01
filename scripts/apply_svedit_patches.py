#!/usr/bin/env python3
"""
SVEdit 自动源码打补丁脚本（配合 GitHub Actions / 本地一键构建）
用法: python3 scripts/apply_svedit_patches.py <svedit源码根目录>
功能: 自动完成全部 C++ 接入（ModernStyleSheet + QSS热重载 + 三档固定尺寸弹窗
      + Ctrl+双击跳驱动 + 持续顺滑自动补全），零手动改代码。
"""
import pathlib
import shutil
import sys


def replace_once(text: str, old: str, new: str, label: str) -> str:
    if old in text:
        print(f"  [ok]   已打补丁: {label}")
        return text.replace(old, new, 1)
    if new in text:
        print(f"  [skip] 已应用: {label}")
        return text
    raise RuntimeError(f"未找到目标代码锚点 ({label})，上游源码可能已变更")


def main() -> None:
    if len(sys.argv) < 2:
        print("用法: python3 scripts/apply_svedit_patches.py <upstream_svedit_dir>")
        sys.exit(2)

    patch_root = pathlib.Path(__file__).resolve().parent.parent
    repo = pathlib.Path(sys.argv[1]).resolve()

    print(f"==> [1/5] 复制头文件到 {repo / 'src/app'} ...")
    for header in ("ModernStyleSheet.h", "IconFactory.h", "DevQssHotReload.h"):
        src = patch_root / "src/app" / header
        if src.exists():
            shutil.copy2(src, repo / "src/app" / header)
            print(f"  [copy] src/app/{header}")

    # 2. src/main.cpp: 挂载 SVEDIT_DEV_QSS 热重载
    print("==> [2/5] 补丁 src/main.cpp ...")
    main_cpp = repo / "src/main.cpp"
    txt = main_cpp.read_text(encoding="utf-8")
    txt = replace_once(
        txt,
        '#include "app/MainWindow.h"',
        '#include "app/MainWindow.h"\n#include "app/DevQssHotReload.h"',
        "main.cpp include DevQssHotReload",
    )
    txt = replace_once(
        txt,
        "QApplication application(argc, argv);",
        "QApplication application(argc, argv);\n\tsvedit::installDevQssHotReload(&application);",
        "main.cpp installDevQssHotReload",
    )
    main_cpp.write_text(txt, encoding="utf-8")

    # 3. src/app/MainWindow.cpp: 现代 QSS + 固定弹窗尺寸 + 持续自动补全信号
    print("==> [3/5] 补丁 src/app/MainWindow.cpp ...")
    mw_cpp = repo / "src/app/MainWindow.cpp"
    txt = mw_cpp.read_text(encoding="utf-8")
    txt = replace_once(
        txt,
        '#include "app/SearchWindow.h"',
        '#include "app/SearchWindow.h"\n#include "app/ModernStyleSheet.h"',
        "MainWindow include ModernStyleSheet",
    )

    # 完整替换 applySettings() 中 4 行 qApp->setStyleSheet(...) 语句
    txt = replace_once(
        txt,
        '\tqApp->setStyleSheet(QStringLiteral(\n'
        '\t\t"QToolTip { background-color: %1; color: %2; border: 1px solid %3; padding: 2px 4px; }")\n'
        '\t\t.arg(uiTheme.editor.background.name(), uiTheme.editor.foreground.name(),\n'
        '\t\t\tuiTheme.palette.color(QPalette::Mid).name()));',
        '\tqApp->setStyleSheet(svedit::buildModernStyleSheet(uiTheme));',
        "MainWindow applySettings qApp->setStyleSheet",
    )

    txt = replace_once(
        txt,
        "setStyleSheet(mainWindowStyleSheet(palette));",
        "setStyleSheet(QString()); // svedit-modern: delegated to qApp QSS",
        "MainWindow clear legacy mainWindowStyleSheet",
    )

    # 统一标准弹窗尺寸 (600x360)
    txt = replace_once(
        txt,
        "m_tracePopup = new TracePopup(this);",
        'm_tracePopup = new TracePopup(this);\n\tm_tracePopup->setProperty("sizeTier", "standard");',
        "TracePopup fixed sizeTier",
    )
    txt = replace_once(
        txt,
        "\tSettingsDialog dialog(m_settings, shortcutSpecs(), this);\n"
        "\tdialog.setInputController(&m_input);",
        '\tSettingsDialog dialog(m_settings, shortcutSpecs(), this);\n'
        '\tdialog.setProperty("sizeTier", "standard");\n'
        "\tdialog.setInputController(&m_input);",
        "SettingsDialog fixed sizeTier",
    )
    txt = replace_once(
        txt,
        "ProjectWizard wizard(path, QFileInfo(path).absolutePath(), this);",
        'ProjectWizard wizard(path, QFileInfo(path).absolutePath(), this);\n\twizard.setProperty("sizeTier", "standard");',
        "ProjectWizard fixed sizeTier",
    )
    txt = replace_once(
        txt,
        "\tconnect(editor, &EditorView::signalAssignmentRequested, this,\n"
        "\t\t[this, editor](const QString &symbol, int position) {\n"
        "\t\t\tgotoAssignment(editor, symbol, position);\n"
        "\t\t});",
        "\tconnect(editor, &EditorView::signalAssignmentRequested, this,\n"
        "\t\t[this, editor](const QString &symbol, int position) {\n"
        "\t\t\tgotoAssignment(editor, symbol, position);\n"
        "\t\t});\n"
        "\tconnect(editor, &EditorView::autoCompletionRequested, this,\n"
        "\t\t&MainWindow::requestCompletion);",
        "MainWindow connect autoCompletionRequested",
    )
    mw_cpp.write_text(txt, encoding="utf-8")

    # 4. src/editor/EditorView.h: 新增 autoCompletionRequested 信号
    print("==> [4/5] 补丁 src/editor/EditorView.h ...")
    ev_h = repo / "src/editor/EditorView.h"
    txt = ev_h.read_text(encoding="utf-8")
    txt = replace_once(
        txt,
        "void signalAssignmentRequested(const QString &symbol, int position);",
        "void signalAssignmentRequested(const QString &symbol, int position);\n"
        "\tvoid autoCompletionRequested();",
        "EditorView.h add autoCompletionRequested signal",
    )
    ev_h.write_text(txt, encoding="utf-8")

    # 5. src/editor/EditorView.cpp: Ctrl+双击跳驱动 + 顺滑持续自动补全
    print("==> [5/5] 补丁 src/editor/EditorView.cpp ...")
    ev_cpp = repo / "src/editor/EditorView.cpp"
    txt = ev_cpp.read_text(encoding="utf-8")

    # 避免 Ctrl+单击与 Ctrl+双击冲突：将原 Ctrl+单击跳定义改为 Ctrl+Shift+单击（F3 不变）
    txt = replace_once(
        txt,
        "\tif (event->button() == Qt::LeftButton\n"
        "\t\t&& (event->modifiers() & Qt::ControlModifier)\n"
        "\t\t&& !(event->modifiers() & (Qt::ShiftModifier | Qt::AltModifier\n"
        "\t\t\t| Qt::MetaModifier))\n"
        "\t\t&& !m_dumpStyled) {",
        "\tif (event->button() == Qt::LeftButton\n"
        "\t\t&& (event->modifiers() & Qt::ControlModifier)\n"
        "\t\t&& (event->modifiers() & Qt::ShiftModifier)\n"
        "\t\t&& !(event->modifiers() & (Qt::AltModifier | Qt::MetaModifier))\n"
        "\t\t&& !m_dumpStyled) {",
        "EditorView move Ctrl+Click def jump to Ctrl+Shift+Click",
    )

    # Ctrl+左键双击直接跳信号驱动/赋值处
    txt = replace_once(
        txt,
        "void EditorView::mouseDoubleClickEvent(QMouseEvent *event) {\n"
        "\tcancelPreeditForEdit();\n"
        "\tScintillaEditBase::mouseDoubleClickEvent(event);",
        "void EditorView::mouseDoubleClickEvent(QMouseEvent *event) {\n"
        "\tcancelPreeditForEdit();\n"
        "\tif (event->button() == Qt::LeftButton\n"
        "\t\t&& (event->modifiers() & Qt::ControlModifier)\n"
        "\t\t&& !(event->modifiers() & (Qt::ShiftModifier | Qt::AltModifier | Qt::MetaModifier))\n"
        "\t\t&& !m_dumpStyled) {\n"
        "\t\tconst int position = positionFromPoint(event->pos());\n"
        "\t\tif (position >= 0) {\n"
        "\t\t\tint symbolStart = -1;\n"
        "\t\t\tbool macro = false;\n"
        "\t\t\tconst QString symbol = symbolAt(position, &symbolStart, &macro);\n"
        "\t\t\tif (!symbol.isEmpty() && symbolStart >= 0) {\n"
        "\t\t\t\temit signalAssignmentRequested(symbol, symbolStart);\n"
        "\t\t\t\tevent->accept();\n"
        "\t\t\t\treturn;\n"
        "\t\t\t}\n"
        "\t\t}\n"
        "\t}\n"
        "\tScintillaEditBase::mouseDoubleClickEvent(event);",
        "EditorView Ctrl+DoubleClick driver jump",
    )

    # 补全仅用 Tab 确认，Enter 直接收起并换行不抢焦点
    txt = replace_once(
        txt,
        "if ((key == Qt::Key_Return || key == Qt::Key_Enter || key == Qt::Key_Tab)\n"
        "\t\t\t&& event->modifiers() == Qt::NoModifier) {",
        "if (key == Qt::Key_Tab && event->modifiers() == Qt::NoModifier) { // svedit-modern: tab-only commit",
        "EditorView Tab-only completion commit",
    )

    # 连续敲字自动触发补全（仅 HDL 且非只读文件触发，避免对普通文本/只读大日志产生多余提示）
    txt = replace_once(
        txt,
        "\tScintillaEditBase::keyPressEvent(event);\n"
        "\tif (m_columnSelectionMode) {",
        "\tScintillaEditBase::keyPressEvent(event);\n"
        "\tif ((!m_completion || !m_completion->isActive()) && !m_dumpStyled && !m_writeProtected\n"
        "\t\t&& (m_languageKey == QLatin1String(\"verilog\") || m_languageKey == QLatin1String(\"systemverilog\"))\n"
        "\t\t&& event->modifiers() == Qt::NoModifier) {\n"
        "\t\tconst QString typed = event->text();\n"
        "\t\tif (typed.size() == 1 && (typed.at(0).isLetterOrNumber()\n"
        "\t\t\t|| typed.at(0) == QLatin1Char('_') || typed.at(0) == QLatin1Char('.')\n"
        "\t\t\t|| typed.at(0) == QLatin1Char('`'))) {\n"
        "\t\t\tconst int pos = static_cast<int>(send(SCI_GETCURRENTPOS));\n"
        "\t\t\tint symStart = -1;\n"
        "\t\t\tconst QString prefix = symbolAt(pos > 0 ? pos - 1 : 0, &symStart, nullptr);\n"
        "\t\t\tif (prefix.size() >= 2 || typed.at(0) == QLatin1Char('.') || typed.at(0) == QLatin1Char('`')) {\n"
        "\t\t\t\temit autoCompletionRequested();\n"
        "\t\t\t}\n"
        "\t\t}\n"
        "\t}\n"
        "\tif (m_columnSelectionMode) {",
        "EditorView always-on smooth auto-complete",
    )
    ev_cpp.write_text(txt, encoding="utf-8")
    print("[SUCCESS] 全部补丁已自动合入，可直接开始 CentOS 7 构建！")


if __name__ == "__main__":
    main()

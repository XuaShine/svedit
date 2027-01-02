// 悬停/预览片段的代码着色：复用编辑器同一 Lexilla 词法器、同一关键字表与同一张「样式→主题色」映射，
// 使弹窗里的源码片段与编辑器实际渲染同色，避免出现第二套上色真相。
// 只吸收词法着色，不做语义命名配色（类名/实例/例程名在编辑器里靠 indicator，弹窗不复制那套）。
#pragma once

#include <QColor>
#include <QString>
#include <QStringList>
#include <QVector>

namespace svedit {

struct EditorThemeColors;

/// 词法样式 → 主题色条目（编辑器 SCI_STYLESETFORE 与悬停片段共用同一份定义）。
struct LexerStyleEntry {
	int style;
	QColor color;
	bool bold = false;
	bool italic = false;
};

/// HDL（Lexilla `verilog` 词法器）样式表。EditorView::applyTheme 与悬停片段都从这里取色。
QVector<LexerStyleEntry> hdlLexerStyleEntries(const EditorThemeColors &colors);

/// 各 Lexilla 语言（Verilog/SystemVerilog/UVM、Python、Tcl、Shell、YAML）的样式→主题色表；
/// EditorView::applyTheme 与行片段/大文件可见行着色共用，避免两套真相。
QVector<LexerStyleEntry> languageLexerStyleEntries(const QString &languageKey,
	const EditorThemeColors &colors);

/// 一行内一个按词法样式合并后的连续区段（UTF-16 下标，与 QString 对齐）。
struct StyledSpan {
	int start = 0;
	int length = 0;
	QColor color;
	bool bold = false;
	bool italic = false;
};

/// 用与编辑器相同的 Lexilla 词法器、选项、关键字表和主题色，对 lines 做词法着色；
/// lines 可包含前导预热行（用于恢复块注释/多行字符串状态），只返回
/// [firstRequested, lastRequested] 范围内的逐行样式区段（索引对应传入的 lines）。
/// 非 Lexilla 语言或纯文本返回空。
QVector<QVector<StyledSpan>> highlightStyledLines(const QStringList &lines,
	const QString &languageKey, const EditorThemeColors &colors,
	int firstRequested, int lastRequested);

/// 把源码 text 的 [firstLine, lastLine]（0 基闭区间）渲染成逐行 HTML：
/// token 按主题着色，空格/Tab 转为不换行空格，行内容已做 HTML 转义；不含行号与外层字体设置。
/// languageKey 为空或属于 HDL 时走 verilog 词法器；其他语言返回纯文本转义行。
/// warmupLines 决定从 firstLine 往前预热多少行，用来恢复块注释/续行等跨行状态。
QStringList highlightSnippetHtml(const QString &text, const QString &languageKey,
	int firstLine, int lastLine, const EditorThemeColors &colors, int warmupLines = 120);

/// 单行代码片段（声明签名、返回类型等）着色；无法词法时返回转义后的原文。
QString highlightCodeFragmentHtml(const QString &code, const QString &languageKey,
	const EditorThemeColors &colors);

} // namespace svedit

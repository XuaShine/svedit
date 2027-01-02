#include "editor/SnippetHighlight.h"

#include "app/Theme.h"
#include "resources/BundledFont.h"
#include "editor/Language.h"
#include "hdl/HdlKeywordSets.h"
#include "python/PythonKeywordSets.h"

#include <Scintilla.h>
#include <SciLexer.h>
#include <ILexer.h>
#include <Lexilla.h>

#include <QByteArray>
#include <QHash>
#include <QStringList>

#include <algorithm>

namespace svedit {

QVector<LexerStyleEntry> hdlLexerStyleEntries(const EditorThemeColors &c) {
	// 这张表是编辑器与悬停片段唯一的 HDL 取色来源：改这里等于同时改两处，不会出现两套真相。
	// portstyling 会把 input/output 后的整段声明标成方向样式；这里统一回关键字色，
	// 方向在编辑器里由端口名上的指示器表达，片段里没有指示器，保持关键字色即可。
	return {
		{ SCE_V_DEFAULT, c.foreground, false, false },
		{ SCE_V_COMMENT, c.comment, false, true },
		{ SCE_V_COMMENTLINE, c.comment, false, true },
		{ SCE_V_COMMENTLINEBANG, c.comment.darker(110), false, true },
		{ SCE_V_COMMENT_WORD, c.commentDoc, false, true },
		{ SCE_V_NUMBER, c.number, false, false },
		{ SCE_V_WORD, c.keyword, true, false },
		{ SCE_V_WORD2, c.keyword2, true, false },
		{ SCE_V_WORD3, c.keyword3, false, false },
		{ SCE_V_STRING, c.string, false, false },
		{ SCE_V_STRINGEOL, c.stringEol, false, false },
		{ SCE_V_PREPROCESSOR, c.preprocessor, false, false },
		{ SCE_V_OPERATOR, c.operatorColor, false, false },
		{ SCE_V_IDENTIFIER, c.identifier, false, false },
		{ SCE_V_USER, c.user, false, false },
		{ SCE_V_INPUT, c.keyword, false, false },
		{ SCE_V_OUTPUT, c.keyword, false, false },
		{ SCE_V_INOUT, c.keyword, false, false },
		{ SCE_V_PORT_CONNECT, c.portConnect, false, false },
	};
}

QVector<LexerStyleEntry> languageLexerStyleEntries(const QString &languageKey,
	const EditorThemeColors &c) {
	if (languageKey.isEmpty() || lang::isHdl(languageKey))
		return hdlLexerStyleEntries(c);
	if (languageKey == QLatin1String("python")) {
		return {
			{ SCE_P_DEFAULT, c.foreground, false, false },
			{ SCE_P_COMMENTLINE, c.comment, false, true },
			{ SCE_P_COMMENTBLOCK, c.comment, false, true },
			{ SCE_P_NUMBER, c.number, false, false },
			{ SCE_P_STRING, c.string, false, false },
			{ SCE_P_CHARACTER, c.string, false, false },
			{ SCE_P_TRIPLE, c.string, false, false },
			{ SCE_P_TRIPLEDOUBLE, c.string, false, false },
			{ SCE_P_FSTRING, c.string, false, false },
			{ SCE_P_FCHARACTER, c.string, false, false },
			{ SCE_P_FTRIPLE, c.string, false, false },
			{ SCE_P_FTRIPLEDOUBLE, c.string, false, false },
			{ SCE_P_WORD, c.keyword, true, false },
			{ SCE_P_WORD2, c.keyword2, false, false },
			{ SCE_P_CLASSNAME, c.keyword2, true, false },
			{ SCE_P_DEFNAME, c.keyword3, true, false },
			{ SCE_P_OPERATOR, c.operatorColor, false, false },
			{ SCE_P_IDENTIFIER, c.identifier, false, false },
			{ SCE_P_DECORATOR, c.preprocessor, false, false },
			{ SCE_P_ATTRIBUTE, c.user, false, false },
			{ SCE_P_STRINGEOL, c.stringEol, false, false },
		};
	}
	if (languageKey == QLatin1String("tcl")) {
		return {
			{ SCE_TCL_DEFAULT, c.foreground, false, false },
			{ SCE_TCL_COMMENT, c.comment, false, true },
			{ SCE_TCL_COMMENTLINE, c.comment, false, true },
			{ SCE_TCL_COMMENT_BOX, c.commentDoc, false, true },
			{ SCE_TCL_BLOCK_COMMENT, c.comment, false, true },
			{ SCE_TCL_NUMBER, c.number, false, false },
			{ SCE_TCL_WORD, c.keyword, true, false },
			{ SCE_TCL_WORD2, c.keyword2, false, false },
			{ SCE_TCL_WORD3, c.keyword3, false, false },
			{ SCE_TCL_WORD4, c.keyword3, false, false },
			{ SCE_TCL_WORD5, c.keyword3, false, false },
			{ SCE_TCL_WORD6, c.keyword3, false, false },
			{ SCE_TCL_WORD7, c.keyword3, false, false },
			{ SCE_TCL_WORD8, c.keyword3, false, false },
			{ SCE_TCL_IN_QUOTE, c.string, false, false },
			{ SCE_TCL_WORD_IN_QUOTE, c.keyword2, false, false },
			{ SCE_TCL_OPERATOR, c.operatorColor, false, false },
			{ SCE_TCL_IDENTIFIER, c.identifier, false, false },
			{ SCE_TCL_SUBSTITUTION, c.user, false, false },
			{ SCE_TCL_MODIFIER, c.preprocessor, false, false },
			{ SCE_TCL_EXPAND, c.user, false, false },
		};
	}
	if (languageKey == QLatin1String("shell")) {
		return {
			{ SCE_SH_DEFAULT, c.foreground, false, false },
			{ SCE_SH_ERROR, c.braceBadFore, false, false },
			{ SCE_SH_COMMENTLINE, c.comment, false, true },
			{ SCE_SH_NUMBER, c.number, false, false },
			{ SCE_SH_WORD, c.keyword, true, false },
			{ SCE_SH_STRING, c.string, false, false },
			{ SCE_SH_CHARACTER, c.string, false, false },
			{ SCE_SH_OPERATOR, c.operatorColor, false, false },
			{ SCE_SH_IDENTIFIER, c.identifier, false, false },
			{ SCE_SH_SCALAR, c.user, false, false },
			{ SCE_SH_PARAM, c.user, false, false },
			{ SCE_SH_BACKTICKS, c.string, false, false },
			{ SCE_SH_HERE_DELIM, c.commentDoc, false, false },
			{ SCE_SH_HERE_Q, c.string, false, false },
		};
	}
	if (languageKey == QLatin1String("yaml")) {
		return {
			{ SCE_YAML_DEFAULT, c.foreground, false, false },
			{ SCE_YAML_COMMENT, c.comment, false, true },
			{ SCE_YAML_IDENTIFIER, c.input, true, false },
			{ SCE_YAML_KEYWORD, c.keyword, true, false },
			{ SCE_YAML_NUMBER, c.number, false, false },
			{ SCE_YAML_REFERENCE, c.user, true, false },
			{ SCE_YAML_DOCUMENT, c.keyword3, true, false },
			{ SCE_YAML_TEXT, c.string, false, false },
			{ SCE_YAML_ERROR, c.braceBadFore, false, false },
			{ SCE_YAML_OPERATOR, c.operatorColor, false, false },
		};
	}
	return {};
}

namespace {

constexpr int kMaxStyle = 64;

struct StyleRun {
	QColor color;
	bool bold = false;
	bool italic = false;
};

QVector<StyleRun> styleTable(const EditorThemeColors &colors) {
	QVector<StyleRun> table(kMaxStyle, StyleRun{colors.foreground, false, false});
	for (const LexerStyleEntry &entry : hdlLexerStyleEntries(colors)) {
		if (entry.style >= 0 && entry.style < kMaxStyle)
			table[entry.style] = StyleRun{entry.color, entry.bold, entry.italic};
	}
	return table;
}

/// 词法器需要一个 IDocument 才能跑；这里提供一个只读的内存文档，
/// 不引入 Scintilla 编辑控件，也不产生任何 UI 侧效果（悬停是只读行为）。
class SnippetDocument : public Scintilla::IDocument {
public:
	explicit SnippetDocument(const QByteArray &text)
		: m_text(text), m_styles(text.size() + 1, '\0') {
		m_lineStarts.append(0);
		for (int i = 0; i < m_text.size(); ++i) {
			if (m_text.at(i) == '\n')
				m_lineStarts.append(i + 1);
		}
	}

	const char *styleData() const { return m_styles.constData(); }

	int SCI_METHOD Version() const override { return 1; }
	void SCI_METHOD SetErrorStatus(int) override {}

	Sci_Position SCI_METHOD Length() const override { return m_text.size(); }

	void SCI_METHOD GetCharRange(char *buffer, Sci_Position position,
		Sci_Position lengthRetrieve) const override {
		if (!buffer)
			return;
		for (Sci_Position i = 0; i < lengthRetrieve; ++i) {
			const Sci_Position p = position + i;
			buffer[i] = (p >= 0 && p < m_text.size()) ? m_text.at(p) : '\0';
		}
	}

	char SCI_METHOD StyleAt(Sci_Position position) const override {
		if (position < 0 || position >= m_text.size())
			return '\0';
		return m_styles.at(int(position));
	}

	Sci_Position SCI_METHOD LineFromPosition(Sci_Position position) const override {
		if (position <= 0)
			return 0;
		Sci_Position low = 0;
		Sci_Position high = m_lineStarts.size() - 1;
		while (low < high) {
			const Sci_Position mid = (low + high + 1) / 2;
			if (m_lineStarts.at(int(mid)) <= position)
				low = mid;
			else
				high = mid - 1;
		}
		return low;
	}

	Sci_Position SCI_METHOD LineStart(Sci_Position line) const override {
		if (line < 0)
			return 0;
		if (line >= m_lineStarts.size())
			return m_text.size();
		return m_lineStarts.at(int(line));
	}

	int SCI_METHOD GetLevel(Sci_Position) const override { return 0; }
	int SCI_METHOD SetLevel(Sci_Position, int) override { return 0; }

	int SCI_METHOD GetLineState(Sci_Position line) const override {
		if (line < 0 || line >= m_lineStates.size())
			return 0;
		return m_lineStates.at(int(line));
	}

	int SCI_METHOD SetLineState(Sci_Position line, int state) override {
		if (line < 0)
			return 0;
		while (m_lineStates.size() <= line)
			m_lineStates.append(0);
		m_lineStates[int(line)] = state;
		return 0;
	}

	void SCI_METHOD StartStyling(Sci_Position position) override {
		m_styleCursor = std::max<Sci_Position>(0, position);
	}

	bool SCI_METHOD SetStyleFor(Sci_Position length, char style) override {
		for (Sci_Position i = 0; i < length; ++i) {
			const Sci_Position p = m_styleCursor + i;
			if (p >= m_text.size())
				break;
			m_styles[int(p)] = style;
		}
		m_styleCursor += length;
		return true;
	}

	bool SCI_METHOD SetStyles(Sci_Position length, const char *styles) override {
		if (!styles)
			return true;
		for (Sci_Position i = 0; i < length; ++i) {
			const Sci_Position p = m_styleCursor + i;
			if (p < m_text.size())
				m_styles[int(p)] = styles[i];
		}
		m_styleCursor += length;
		return true;
	}

	void SCI_METHOD DecorationSetCurrentIndicator(int) override {}
	void SCI_METHOD DecorationFillRange(Sci_Position, int, Sci_Position) override {}
	void SCI_METHOD ChangeLexerState(Sci_Position, Sci_Position) override {}

	int SCI_METHOD CodePage() const override { return SC_CP_UTF8; }
	bool SCI_METHOD IsDBCSLeadByte(char) const override { return false; }

	const char *SCI_METHOD BufferPointer() override { return m_text.constData(); }

	int SCI_METHOD GetLineIndentation(Sci_Position line) override {
		const Sci_Position start = LineStart(line);
		const Sci_Position end = LineEnd(line);
		int width = 0;
		for (Sci_Position p = start; p <= end && p < m_text.size(); ++p) {
			const char ch = m_text.at(int(p));
			if (ch == ' ')
				++width;
			else if (ch == '\t')
				width += 8 - (width % 8);
			else
				break;
		}
		return width;
	}

	Sci_Position SCI_METHOD LineEnd(Sci_Position line) const override {
		const Sci_Position start = LineStart(line);
		Sci_Position p = start;
		while (p < m_text.size() && m_text.at(int(p)) != '\n')
			++p;
		return p;
	}

	Sci_Position SCI_METHOD GetRelativePosition(Sci_Position positionStart,
		Sci_Position characterOffset) const override {
		Sci_Position p = std::max<Sci_Position>(0, positionStart);
		Sci_Position steps = characterOffset;
		if (steps >= 0) {
			while (steps > 0 && p < m_text.size()) {
				p += utf8Width(static_cast<unsigned char>(m_text.at(int(p))));
				--steps;
			}
			return std::min<Sci_Position>(p, m_text.size());
		}
		while (steps < 0 && p > 0) {
			Sci_Position back = p - 1;
			while (back > 0 && isUtf8Continuation(static_cast<unsigned char>(m_text.at(int(back)))))
				--back;
			p = back;
			++steps;
		}
		return p;
	}

	int SCI_METHOD GetCharacterAndWidth(Sci_Position position, Sci_Position *pWidth) const override {
		// 越界时按 Scintilla 的语义返回「NUL，宽度 1」：宽度绝不能是 0，
		// 否则 StyleContext::Forward() 不再推进 currentPos，词法器会原地死循环。
		if (position < 0 || position >= m_text.size()) {
			if (pWidth)
				*pWidth = 1;
			return 0;
		}
		const unsigned char lead = static_cast<unsigned char>(m_text.at(int(position)));
		const int width = std::min(utf8Width(lead), int(m_text.size() - position));
		if (width <= 1) {
			if (pWidth)
				*pWidth = 1;
			return lead;
		}
		const QString ch = QString::fromUtf8(m_text.constData() + position, width);
		if (pWidth)
			*pWidth = width;
		return ch.isEmpty() ? int(lead) : int(ch.at(0).unicode());
	}

	static int utf8Width(unsigned char lead) {
		if (lead < 0x80)
			return 1;
		if ((lead & 0xE0) == 0xC0)
			return 2;
		if ((lead & 0xF0) == 0xE0)
			return 3;
		if ((lead & 0xF8) == 0xF0)
			return 4;
		return 1;
	}

	static bool isUtf8Continuation(unsigned char ch) { return (ch & 0xC0) == 0x80; }

private:
	QByteArray m_text;
	QByteArray m_styles;
	QVector<int> m_lineStarts;
	QVector<int> m_lineStates;
	Sci_Position m_styleCursor = 0;
};

/// 进程内复用的 verilog 词法器：关键字表与选项和 EditorView::setLanguage 完全一致。
class HdlLexer {
public:
	static ILexer5 *get() {
		static HdlLexer instance;
		return instance.m_lexer;
	}

private:
	HdlLexer() {
		m_lexer = CreateLexer("verilog");
		if (!m_lexer)
			return;
		m_lexer->PropertySet("lexer.verilog.portstyling", "1");
		m_lexer->WordListSet(0, hdl::kVerilogKeywords);
		m_lexer->WordListSet(1, hdl::kSystemVerilogKeywords);
		m_lexer->WordListSet(2, hdl::kSystemTasks);
		// 表 3（SCE_V_USER）：UVM 宏与全局任务共用，与编辑器同一份合并表。
		m_uvmWords = QByteArray(hdl::kUvmMacros) + ' ' + QByteArray(hdl::kUvmFunctions);
		m_lexer->WordListSet(3, m_uvmWords.constData());
		m_lexer->WordListSet(4, hdl::kDocKeywords);
	}

	~HdlLexer() {
		if (m_lexer)
			m_lexer->Release();
	}

	ILexer5 *m_lexer = nullptr;
	QByteArray m_uvmWords;
};

/// 进程内复用各语言的 Lexilla 词法器；选项与关键字表与 EditorView::setLanguage 一致。
ILexer5 *lexerForLanguage(const QString &languageKey) {
	if (languageKey.isEmpty() || lang::isHdl(languageKey))
		return HdlLexer::get();
	const lang::Language &language = lang::languageByKey(languageKey);
	if (language.lexer.isEmpty())
		return nullptr;
	struct LexerCache {
		QHash<QByteArray, ILexer5 *> lexers;
		~LexerCache() {
			for (ILexer5 *lexer : lexers) {
				if (lexer)
					lexer->Release();
			}
		}
	};
	static LexerCache cache;
	const QByteArray name = language.lexer.toLatin1();
	auto existing = cache.lexers.constFind(name);
	if (existing != cache.lexers.constEnd())
		return existing.value();
	ILexer5 *lexer = CreateLexer(name.constData());
	if (!lexer) {
		cache.lexers.insert(name, nullptr);
		return nullptr;
	}
	auto setProperty = [lexer](const char *key, const char *value) {
		lexer->PropertySet(key, value);
	};
	if (languageKey == QLatin1String("yaml")) {
		setProperty("fold", "1");
		setProperty("fold.comment.yaml", "1");
		lexer->WordListSet(0, "true false null yes no on off");
	} else if (languageKey == QLatin1String("python")) {
		setProperty("fold", "1");
		setProperty("fold.quotes.python", "1");
		setProperty("lexer.python.keywords2.no.sub.identifiers", "1");
		setProperty("lexer.python.decorator.attributes", "1");
		lexer->WordListSet(0, python::kPythonKeywords);
		lexer->WordListSet(1, python::kPythonBuiltins);
	}
	cache.lexers.insert(name, lexer);
	return lexer;
}

QString escapedFragment(const QByteArray &bytes) {
	QString part = QString::fromUtf8(bytes.constData(), bytes.size());
	part = part.toHtmlEscaped();
	part.replace(QLatin1Char(' '), QStringLiteral("&nbsp;"));
	part.replace(QLatin1Char('\t'), QStringLiteral("&nbsp;&nbsp;&nbsp;&nbsp;"));
	return part;
}

QString plainLineHtml(const QString &line) {
	return escapedFragment(line.toUtf8());
}

/// 一行源码 → 带样式的 HTML：按 UTF-8 字符边界切分样式游程，避免把一个汉字的字节拆开。
QString styledLineHtml(const QByteArray &lineBytes, Sci_Position lineOffset,
	const SnippetDocument &document, const QVector<StyleRun> &table) {
	QString out;
	int cursor = 0;
	int runStyle = -1;
	int runBegin = 0;
	const auto flush = [&](int end) {
		if (end <= runBegin || runStyle < 0)
			return;
		const QString text = escapedFragment(lineBytes.mid(runBegin, end - runBegin));
		if (text.isEmpty())
			return;
		const StyleRun &run = table.value(std::clamp(runStyle, 0, kMaxStyle - 1));
		QString css = QStringLiteral("font-family:%1;color:%2")
			.arg(BundledFont::cssFamily(), run.color.name());
		if (run.bold)
			css += QStringLiteral(";font-weight:bold");
		if (run.italic)
			css += QStringLiteral(";font-style:italic");
		out += QStringLiteral("<span style=\"%1\">%2</span>").arg(css, text);
	};
	while (cursor < lineBytes.size()) {
		const unsigned char lead = static_cast<unsigned char>(lineBytes.at(cursor));
		const int width = SnippetDocument::utf8Width(lead);
		const int style = int(document.StyleAt(lineOffset + cursor));
		if (style != runStyle) {
			flush(cursor);
			runStyle = style;
			runBegin = cursor;
		}
		cursor += std::max(1, width);
	}
	flush(lineBytes.size());
	if (out.isEmpty())
		out = escapedFragment(lineBytes);
	return out;
}

QStringList plainLines(const QStringList &lines, int firstLine, int lastLine) {
	QStringList out;
	for (int i = firstLine; i <= lastLine && i < lines.size(); ++i)
		out << plainLineHtml(lines.at(i));
	return out;
}

} // namespace

QStringList highlightSnippetHtml(const QString &text, const QString &languageKey,
	int firstLine, int lastLine, const EditorThemeColors &colors, int warmupLines) {
	if (text.isEmpty() || lastLine < firstLine)
		return {};
	const QStringList lines = text.split(QLatin1Char('\n'), Qt::KeepEmptyParts);
	if (lines.isEmpty())
		return {};
	const int lineCount = int(lines.size());
	const int clampedFirst = std::clamp(firstLine, 0, lineCount - 1);
	const int clampedLast = std::clamp(lastLine, 0, lineCount - 1);

	const bool hdl = languageKey.isEmpty() || lang::isHdl(languageKey);
	ILexer5 *lexer = hdl ? HdlLexer::get() : nullptr;
	if (!lexer)
		return plainLines(lines, clampedFirst, clampedLast);

	const int windowStart = std::max(0, clampedFirst - std::max(0, warmupLines));
	QByteArray window;
	QVector<Sci_Position> lineOffsets;
	for (int i = windowStart; i <= clampedLast; ++i) {
		lineOffsets.append(window.size());
		QString line = lines.at(i);
		while (line.endsWith(QLatin1Char('\r')))
			line.chop(1);
		window += line.toUtf8();
		if (i < clampedLast)
			window += '\n';
	}

	SnippetDocument document(window);
	lexer->Lex(0, Sci_Position(window.size()), SCE_V_DEFAULT, &document);

	const QVector<StyleRun> table = styleTable(colors);
	QStringList out;
	for (int i = clampedFirst; i <= clampedLast; ++i) {
		const int rel = i - windowStart;
		const Sci_Position begin = lineOffsets.at(rel);
		const Sci_Position end = (rel + 1 < lineOffsets.size())
			? lineOffsets.at(rel + 1) - 1
			: Sci_Position(window.size());
		out << styledLineHtml(window.mid(int(begin), int(end - begin)), begin, document, table);
	}
	return out;
}

QString highlightCodeFragmentHtml(const QString &code, const QString &languageKey,
	const EditorThemeColors &colors) {
	if (code.isEmpty())
		return {};
	const QStringList rendered = highlightSnippetHtml(code, languageKey, 0, 0, colors, 0);
	return rendered.isEmpty() ? plainLineHtml(code) : rendered.first();
}

QVector<QVector<StyledSpan>> highlightStyledLines(const QStringList &lines,
	const QString &languageKey, const EditorThemeColors &colors,
	int firstRequested, int lastRequested) {
	if (lines.isEmpty() || lastRequested < firstRequested)
		return {};
	const int lineCount = static_cast<int>(lines.size());
	const int first = std::clamp(firstRequested, 0, lineCount - 1);
	const int last = std::clamp(lastRequested, 0, lineCount - 1);
	if (last < first)
		return {};
	ILexer5 *lexer = lexerForLanguage(languageKey);
	if (!lexer)
		return {};
	QByteArray window;
	QVector<Sci_Position> lineOffsets;
	lineOffsets.reserve(lineCount);
	for (int i = 0; i < lineCount; ++i) {
		lineOffsets.append(window.size());
		QString line = lines.at(i);
		while (line.endsWith(QLatin1Char('\r')))
			line.chop(1);
		window += line.toUtf8();
		if (i + 1 < lineCount)
			window += '\n';
	}
	SnippetDocument document(window);
	lexer->Lex(0, Sci_Position(window.size()), 0, &document);

	const QVector<LexerStyleEntry> entries = languageLexerStyleEntries(languageKey, colors);
	QHash<int, LexerStyleEntry> styleMap;
	styleMap.reserve(entries.size() + 1);
	for (const LexerStyleEntry &entry : entries)
		styleMap.insert(entry.style, entry);
	QVector<QVector<StyledSpan>> result(last - first + 1);
	for (int i = first; i <= last; ++i) {
		const Sci_Position begin = lineOffsets.at(i);
		const Sci_Position end = (i + 1 < lineCount)
			? lineOffsets.at(i + 1) - 1 : Sci_Position(window.size());
		const QByteArray lineBytes = window.mid(static_cast<int>(begin),
			static_cast<int>(end - begin));
		int cursor = 0;
		int utf16 = 0;
		while (cursor < lineBytes.size()) {
			const int style = static_cast<int>(document.StyleAt(begin + cursor));
			const int runStart = cursor;
			while (cursor < lineBytes.size()
				&& static_cast<int>(document.StyleAt(begin + cursor)) == style) {
				const unsigned char lead = static_cast<unsigned char>(lineBytes.at(cursor));
				const int width = std::clamp(SnippetDocument::utf8Width(lead), 1,
					static_cast<int>(lineBytes.size()) - cursor);
				cursor += width;
			}
			const QString text = QString::fromUtf8(lineBytes.constData() + runStart,
				cursor - runStart);
			const int runLength = static_cast<int>(text.size());
			if (style != 0 && runLength > 0) {
				LexerStyleEntry entry{ style, colors.foreground, false, false };
				auto it = styleMap.constFind(style);
				if (it != styleMap.constEnd())
					entry = it.value();
				if (entry.color != colors.foreground || entry.bold || entry.italic) {
					StyledSpan span;
					span.start = utf16;
					span.length = runLength;
					span.color = entry.color;
					span.bold = entry.bold;
					span.italic = entry.italic;
					result[i - first].append(span);
				}
			}
			utf16 += runLength;
		}
	}
	return result;
}

} // namespace svedit

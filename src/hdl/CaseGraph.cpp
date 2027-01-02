#include "hdl/CaseGraph.h"

#include <QHash>
#include <QMap>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>
#include <functional>
#include <limits>

namespace svedit::hdl {

namespace {

QString maskLine(const QString &line, bool *inBlockComment)
{
	QString masked = line;
	for (int i = 0; i < line.size();) {
		const QChar ch = line.at(i);
		if (*inBlockComment) {
			masked[i] = QLatin1Char(' ');
			if (ch == QLatin1Char('*') && i + 1 < line.size()
				&& line.at(i + 1) == QLatin1Char('/')) {
				masked[i + 1] = QLatin1Char(' ');
				*inBlockComment = false;
				i += 2;
			} else {
				++i;
			}
			continue;
		}
		if (ch == QLatin1Char('/') && i + 1 < line.size()
			&& line.at(i + 1) == QLatin1Char('/')) {
			for (int k = i; k < line.size(); ++k)
				masked[k] = QLatin1Char(' ');
			break;
		}
		if (ch == QLatin1Char('/') && i + 1 < line.size()
			&& line.at(i + 1) == QLatin1Char('*')) {
			masked[i] = QLatin1Char(' ');
			masked[i + 1] = QLatin1Char(' ');
			*inBlockComment = true;
			i += 2;
			continue;
		}
		if (ch == QLatin1Char('"')) {
			masked[i] = QLatin1Char(' ');
			++i;
			while (i < line.size()) {
				const QChar inner = line.at(i);
				if (inner == QLatin1Char('\\') && i + 1 < line.size()) {
					masked[i] = QLatin1Char(' ');
					masked[i + 1] = QLatin1Char(' ');
					i += 2;
					continue;
				}
				masked[i] = QLatin1Char(' ');
				++i;
				if (inner == QLatin1Char('"'))
					break;
			}
			continue;
		}
		++i;
	}
	return masked;
}

QStringList maskDocument(const QString &text, QStringList *rawLines)
{
	QString normalized = text;
	normalized.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
	normalized.replace(QLatin1Char('\r'), QLatin1Char('\n'));
	*rawLines = normalized.split(QLatin1Char('\n'));
	QStringList code;
	code.reserve(rawLines->size());
	bool inBlock = false;
	for (const QString &line : *rawLines)
		code << maskLine(line, &inBlock);
	return code;
}

struct BlockScan {
	QVector<CaseBlock> blocks;
	QVector<int> parents;
};

QString firstWord(const QString &text)
{
	int i = 0;
	while (i < text.size() && text.at(i).isSpace())
		++i;
	int end = i;
	while (end < text.size() && (text.at(end).isLetterOrNumber()
		|| text.at(end) == QLatin1Char('_') || text.at(end) == QLatin1Char('$')))
		++end;
	return text.mid(i, end - i).toLower();
}

/// 从 code 的某个 '(' 起找到匹配的 ')'，跨行。返回 false 表示没闭合。
bool matchParenForward(const QStringList &code, int line, int column, int *endLine,
	int *endColumn)
{
	int depth = 0;
	bool inString = false;
	for (int l = line; l < code.size(); ++l) {
		const QString &text = code.at(l);
		for (int i = l == line ? column : 0; i < text.size(); ++i) {
			const QChar ch = text.at(i);
			if (inString) {
				if (ch == QLatin1Char('\\'))
					++i;
				else if (ch == QLatin1Char('"'))
					inString = false;
				continue;
			}
			if (ch == QLatin1Char('"')) {
				inString = true;
				continue;
			}
			if (ch == QLatin1Char('(')) {
				++depth;
			} else if (ch == QLatin1Char(')')) {
				if (--depth == 0) {
					*endLine = l;
					*endColumn = i;
					return true;
				}
			}
		}
	}
	return false;
}

BlockScan scanCases(const QStringList &codeLines, const QStringList &rawLines)
{
	BlockScan scan;
	QVector<int> stack;
	static const QRegularExpression keyword(QStringLiteral(
		"\\b(casex|casez|case|endcase)\\b"));
	for (int line = 0; line < codeLines.size(); ++line) {
		const QString &code = codeLines.at(line);
		QRegularExpressionMatchIterator it = keyword.globalMatch(code);
		while (it.hasNext()) {
			const QRegularExpressionMatch match = it.next();
			const QString word = match.captured(1);
			if (word == QLatin1String("endcase")) {
				if (!stack.isEmpty()) {
					const int index = stack.takeLast();
					scan.blocks[index].endLine = line;
				}
				continue;
			}
			CaseBlock block;
			block.headerLine = line;
			block.headerColumn = match.capturedStart(1);
			block.endLine = line;
			const int open = code.indexOf(QLatin1Char('('), match.capturedEnd(1));
			if (open >= 0) {
				int endLine = line;
				int endColumn = open;
				if (matchParenForward(codeLines, line, open, &endLine, &endColumn)) {
					QString selector;
					if (endLine == line)
						selector = rawLines.at(line).mid(open + 1, endColumn - open - 1);
					else {
						selector = rawLines.at(line).mid(open + 1);
						for (int l = line + 1; l < endLine; ++l)
							selector += QLatin1Char('\n') + rawLines.at(l);
						selector += QLatin1Char('\n') + rawLines.at(endLine).left(endColumn);
					}
					block.selector = selector.trimmed();
				}
			}
			const int parent = stack.isEmpty() ? -1 : stack.last();
			const int index = scan.blocks.size();
			scan.blocks.append(block);
			scan.parents.append(parent);
			stack.append(index);
		}
	}
	for (int index : stack)
		scan.blocks[index].endLine = std::max(scan.blocks[index].headerLine,
			static_cast<int>(codeLines.size()) - 1);
	return scan;
}

bool insideNestedCase(int line, int blockIndex, const BlockScan &scan)
{
	const CaseBlock &outer = scan.blocks.at(blockIndex);
	for (int i = 0; i < scan.blocks.size(); ++i) {
		if (i == blockIndex)
			continue;
		const CaseBlock &inner = scan.blocks.at(i);
		if (inner.headerLine > outer.headerLine && inner.endLine <= outer.endLine
			&& line >= inner.headerLine && line <= inner.endLine)
			return true;
	}
	return false;
}

bool isLabelKeyword(const QString &word)
{
	static const QSet<QString> words{
		QStringLiteral("begin"), QStringLiteral("end"), QStringLiteral("if"),
		QStringLiteral("else"), QStringLiteral("for"), QStringLiteral("foreach"),
		QStringLiteral("while"), QStringLiteral("repeat"), QStringLiteral("forever"),
		QStringLiteral("case"), QStringLiteral("casex"), QStringLiteral("casez"),
		QStringLiteral("endcase"), QStringLiteral("return"), QStringLiteral("assign"),
		QStringLiteral("always"), QStringLiteral("always_comb"), QStringLiteral("always_ff"),
		QStringLiteral("always_latch"), QStringLiteral("initial"), QStringLiteral("final"),
		QStringLiteral("task"), QStringLiteral("function")
	};
	return words.contains(word);
}

/// 行内顶层冒号：跳过 (? 三元)/赋值/分号；`::` 跳过。
bool labelColon(const QString &code, int *colon)
{
	int depth = 0;
	bool hasQuestion = false;
	for (int i = 0; i < code.size(); ++i) {
		const QChar ch = code.at(i);
		if (ch == QLatin1Char('(') || ch == QLatin1Char('[') || ch == QLatin1Char('{')) {
			++depth;
			continue;
		}
		if (ch == QLatin1Char(')') || ch == QLatin1Char(']') || ch == QLatin1Char('}')) {
			depth = std::max(0, depth - 1);
			continue;
		}
		if (depth != 0)
			continue;
		if (ch == QLatin1Char('?')) {
			hasQuestion = true;
			continue;
		}
		if (ch == QLatin1Char(';'))
			return false;
		if (ch == QLatin1Char(':')) {
			if (i + 1 < code.size() && code.at(i + 1) == QLatin1Char(':')) {
				++i;
				continue;
			}
			if (i > 0 && code.at(i - 1) == QLatin1Char(':'))
				continue;
			if (hasQuestion)
				return false;
			*colon = i;
			return true;
		}
		if (ch == QLatin1Char('=')) {
			const QChar prev = i > 0 ? code.at(i - 1) : QChar();
			const QChar next = i + 1 < code.size() ? code.at(i + 1) : QChar();
			if (next != QLatin1Char('=') && prev != QLatin1Char('!')
				&& prev != QLatin1Char('<') && prev != QLatin1Char('>')
				&& prev != QLatin1Char('='))
				return false;
		}
	}
	return false;
}

QStringList splitTopLevel(const QString &text)
{
	QStringList parts;
	int depth = 0;
	int start = 0;
	for (int i = 0; i < text.size(); ++i) {
		const QChar ch = text.at(i);
		if (ch == QLatin1Char('(') || ch == QLatin1Char('[') || ch == QLatin1Char('{'))
			++depth;
		else if (ch == QLatin1Char(')') || ch == QLatin1Char(']')
			|| ch == QLatin1Char('}'))
			depth = std::max(0, depth - 1);
		else if (ch == QLatin1Char(',') && depth == 0) {
			parts << text.mid(start, i - start).trimmed();
			start = i + 1;
		}
	}
	parts << text.mid(start).trimmed();
	parts.removeAll(QString());
	return parts;
}

void parseItems(const QStringList &codeLines, const QStringList &rawLines,
	int blockIndex, const BlockScan &scan, CaseBlock *block)
{
	const CaseBlock &header = scan.blocks.at(blockIndex);
	const int lastLine = header.endLine;
	for (int line = header.headerLine + 1; line < lastLine; ++line) {
		if (insideNestedCase(line, blockIndex, scan))
			continue;
		const QString &code = codeLines.at(line);
		const QString trimmed = code.trimmed();
		if (trimmed.isEmpty())
			continue;
		const QString word = firstWord(trimmed);
		if (isLabelKeyword(word))
			continue;
		int colon = -1;
		if (!labelColon(code, &colon))
			continue;
		const QString raw = rawLines.at(line);
		QString label = raw.left(colon).trimmed();
		if (label.isEmpty())
			continue;
		// "begin : label" / 其它带块的写法不是 case 项。
		if (label.endsWith(QLatin1String("begin")))
			continue;
		CaseItem item;
		item.label = label;
		item.labels = splitTopLevel(label);
		item.isDefault = !item.labels.isEmpty()
			&& item.labels.first().compare(QLatin1String("default"), Qt::CaseInsensitive) == 0;
		int first = 0;
		while (first < raw.size() && raw.at(first).isSpace())
			++first;
		item.line = line;
		item.column = first;
		item.colonColumn = colon;
		block->items.append(item);
	}
	for (int i = 0; i < block->items.size(); ++i) {
		block->items[i].endLine = i + 1 < block->items.size()
			? block->items.at(i + 1).line - 1 : std::max(block->items.at(i).line,
				lastLine - 1);
	}
}

struct Token {
	QString text;
	int start = 0;
	int end = 0;
	int line = 0;
	bool ident = false;
};

bool identStart(QChar ch)
{
	return ch.isLetter() || ch == QLatin1Char('_') || ch == QLatin1Char('$');
}

bool identChar(QChar ch)
{
	return ch.isLetterOrNumber() || ch == QLatin1Char('_') || ch == QLatin1Char('$');
}

QVector<Token> tokenize(const QString &text, int baseLine)
{
	QVector<Token> tokens;
	int line = baseLine;
	for (int i = 0; i < text.size();) {
		const QChar ch = text.at(i);
		if (ch == QLatin1Char('\n')) {
			++line;
			++i;
			continue;
		}
		if (ch.isSpace()) {
			++i;
			continue;
		}
		Token token;
		token.start = i;
		token.line = line;
		if (identStart(ch)) {
			int end = i + 1;
			while (end < text.size() && identChar(text.at(end)))
				++end;
			token.text = text.mid(i, end - i);
			token.ident = true;
			token.end = end;
			i = end;
		} else if (ch.isDigit() || ch == QLatin1Char('\'')) {
			int end = i + 1;
			while (end < text.size() && (identChar(text.at(end))
				|| text.at(end) == QLatin1Char('\'')))
				++end;
			token.text = text.mid(i, end - i);
			token.end = end;
			i = end;
		} else {
			int length = 1;
			const QString two = text.mid(i, 2);
			static const QSet<QString> ops{QStringLiteral("<="), QStringLiteral(">="),
				QStringLiteral("=="), QStringLiteral("!="), QStringLiteral("&&"),
				QStringLiteral("||"), QStringLiteral("<<"), QStringLiteral(">>"),
				QStringLiteral("->"), QStringLiteral("::"), QStringLiteral("+:"),
				QStringLiteral("-:"), QStringLiteral("+="), QStringLiteral("-="),
				QStringLiteral("*="), QStringLiteral("/="), QStringLiteral("&="),
				QStringLiteral("|="), QStringLiteral("^=")};
			if (two.size() == 2 && ops.contains(two))
				length = 2;
			token.text = text.mid(i, length);
			token.end = i + length;
			i += length;
		}
		tokens.append(token);
	}
	return tokens;
}

QString combine(const QString &left, const QString &right)
{
	if (left.isEmpty())
		return right;
	if (right.isEmpty())
		return left;
	return left + QStringLiteral(" & ") + right;
}

QString negate(const QString &condition)
{
	QString text = condition.trimmed();
	if (text.isEmpty())
		return text;
	bool simple = true;
	for (const QChar ch : text) {
		if (!(ch.isLetterOrNumber() || ch == QLatin1Char('_') || ch == QLatin1Char('$'))) {
			simple = false;
			break;
		}
	}
	return simple ? QStringLiteral("!") + text : QStringLiteral("!(") + text + QLatin1Char(')');
}

class BodyParser {
public:
	BodyParser(QString body, int baseLine, QString variable, QVector<QPair<QString, QString>> *out,
		QVector<int> *lines)
		: m_body(std::move(body)), m_variable(std::move(variable)),
		  m_out(out), m_lines(lines), m_tokens(tokenize(m_body, baseLine)) {}

	void run()
	{
		parseStatements(QString());
	}

private:
	const Token &cur() const
	{
		static const Token empty;
		return m_pos < m_tokens.size() ? m_tokens.at(m_pos) : empty;
	}
	bool at(const char *text) const
	{
		return m_pos < m_tokens.size() && m_tokens.at(m_pos).text == QLatin1String(text);
	}
	void advance()
	{
		if (m_pos < m_tokens.size())
			++m_pos;
	}
	QString textBetween(int startToken, int endToken) const
	{
		if (startToken >= endToken || startToken < 0 || endToken > m_tokens.size())
			return QString();
		const int start = m_tokens.at(startToken).start;
		const int end = m_tokens.at(endToken - 1).end;
		return m_body.mid(start, end - start).simplified();
	}
	int matchingParen(int openPos) const
	{
		int depth = 0;
		for (int i = openPos; i < m_tokens.size(); ++i) {
			if (m_tokens.at(i).text == QLatin1String("("))
				++depth;
			else if (m_tokens.at(i).text == QLatin1String(")")
				&& --depth == 0)
				return i;
		}
		return -1;
	}
	QString readParens()
	{
		if (!at("("))
			return QString();
		const int close = matchingParen(m_pos);
		if (close < 0) {
			m_pos = m_tokens.size();
			return QString();
		}
		const QString inner = textBetween(m_pos + 1, close);
		m_pos = close + 1;
		return inner;
	}
	void parseStatements(const QString &condition)
	{
		while (m_pos < m_tokens.size()) {
			if (at("end") || at("endcase") || at("else"))
				return;
			parseStatement(condition);
		}
	}
	void parseStatement(const QString &condition)
	{
		if (at(";")) {
			advance();
			return;
		}
		if (at("begin")) {
			advance();
			parseStatements(condition);
			if (at("end"))
				advance();
			return;
		}
		if (at("if")) {
			parseIf(condition);
			return;
		}
		if (at("case") || at("casex") || at("casez")) {
			skipCase();
			return;
		}
		if (at("for") || at("while") || at("repeat") || at("forever")) {
			skipStatement();
			return;
		}
		parseSimple(condition);
	}
	void parseIf(const QString &condition)
	{
		advance(); // if
		const QString inner = readParens();
		parseStatement(combine(condition, inner));
		if (at("else")) {
			advance();
			const QString elseCondition = combine(condition, negate(inner));
			if (at("if"))
				parseIf(elseCondition);
			else
				parseStatement(elseCondition);
		}
	}
	void parseSimple(const QString &condition)
	{
		bool progressed = false;
		while (m_pos < m_tokens.size()) {
			if (at(";")) {
				advance();
				return;
			}
			if (at("begin") || at("end") || at("if") || at("else")
				|| at("case") || at("casex") || at("casez") || at("endcase")) {
				if (progressed)
					return;
				parseStatement(condition);
				return;
			}
			if (cur().ident && m_pos + 1 < m_tokens.size()
				&& (m_tokens.at(m_pos + 1).text == QLatin1String("=")
					|| m_tokens.at(m_pos + 1).text == QLatin1String("<="))) {
				const bool assigned = cur().text == m_variable;
				advance();
				advance();
				const int start = m_pos;
				int depth = 0;
				while (m_pos < m_tokens.size()) {
					const QString &text = cur().text;
					if (text == QLatin1String("(") || text == QLatin1String("[")
						|| text == QLatin1String("{"))
						++depth;
					else if (text == QLatin1String(")") || text == QLatin1String("]")
						|| text == QLatin1String("}"))
						depth = std::max(0, depth - 1);
					else if (text == QLatin1String(";") && depth == 0)
						break;
					advance();
				}
				if (assigned)
					collectExpr(start, m_pos, condition);
				if (at(";"))
					advance();
				return;
			}
			advance();
			progressed = true;
		}
	}
	void skipCase()
	{
		advance(); // case/casex/casez
		if (at("("))
			readParens();
		int depth = 1;
		while (m_pos < m_tokens.size()) {
			if (at("case") || at("casex") || at("casez"))
				++depth;
			else if (at("endcase") && --depth == 0) {
				advance();
				return;
			}
			advance();
		}
	}
	void skipStatement()
	{
		if (at("begin")) {
			advance();
			int depth = 1;
			while (m_pos < m_tokens.size() && depth > 0) {
				if (at("begin"))
					++depth;
				else if (at("end"))
					--depth;
				advance();
			}
			return;
		}
		if (at("if")) {
			advance();
			if (at("("))
				readParens();
			skipStatement();
			if (at("else"))
				skipStatement();
			return;
		}
		if (at("case") || at("casex") || at("casez")) {
			skipCase();
			return;
		}
		if (at("for") || at("while") || at("repeat") || at("forever")) {
			advance();
			if (at("("))
				readParens();
			skipStatement();
			return;
		}
		int depth = 0;
		while (m_pos < m_tokens.size()) {
			if (cur().text == QLatin1String("(") || cur().text == QLatin1String("["))
				++depth;
			else if (cur().text == QLatin1String(")") || cur().text == QLatin1String("]"))
				depth = std::max(0, depth - 1);
			else if (cur().text == QLatin1String(";") && depth == 0) {
				advance();
				return;
			}
			advance();
		}
	}
	bool wrapsParens(int start, int end) const
	{
		if (end - start < 2 || m_tokens.at(start).text != QLatin1String("(")
			|| m_tokens.at(end - 1).text != QLatin1String(")"))
			return false;
		int depth = 0;
		for (int i = start; i < end; ++i) {
			if (m_tokens.at(i).text == QLatin1String("("))
				++depth;
			else if (m_tokens.at(i).text == QLatin1String(")")
				&& --depth == 0)
				return i == end - 1;
		}
		return false;
	}
	void collectExpr(int start, int end, const QString &condition)
	{
		while (wrapsParens(start, end)) {
			++start;
			--end;
		}
		if (start >= end)
			return;
		int depth = 0;
		int question = -1;
		for (int i = start; i < end; ++i) {
			const QString &text = m_tokens.at(i).text;
			if (text == QLatin1String("(") || text == QLatin1String("[")
				|| text == QLatin1String("{"))
				++depth;
			else if (text == QLatin1String(")") || text == QLatin1String("]")
				|| text == QLatin1String("}"))
				depth = std::max(0, depth - 1);
			else if (text == QLatin1String("?") && depth == 0) {
				question = i;
				break;
			}
		}
		if (question >= 0) {
			depth = 0;
			int nested = 0;
			int colon = -1;
			for (int i = question + 1; i < end; ++i) {
				const QString &text = m_tokens.at(i).text;
				if (text == QLatin1String("(") || text == QLatin1String("[")
					|| text == QLatin1String("{"))
					++depth;
				else if (text == QLatin1String(")") || text == QLatin1String("]")
					|| text == QLatin1String("}"))
					depth = std::max(0, depth - 1);
				else if (text == QLatin1String("?") && depth == 0)
					++nested;
				else if (text == QLatin1String(":") && depth == 0) {
					if (nested > 0)
						--nested;
					else {
						colon = i;
						break;
					}
				}
			}
			if (colon < 0)
				return;
			const QString cond = textBetween(start, question);
			collectExpr(question + 1, colon, combine(condition, cond));
			collectExpr(colon + 1, end, combine(condition, negate(cond)));
			return;
		}
		if (end - start == 1 && m_tokens.at(start).ident) {
			m_out->append({m_tokens.at(start).text, condition});
			m_lines->append(m_tokens.at(start).line);
		}
	}

	QString m_body;
	QString m_variable;
	QVector<QPair<QString, QString>> *m_out = nullptr;
	QVector<int> *m_lines = nullptr;
	QVector<Token> m_tokens;
	int m_pos = 0;
};

QStringList splitTopLevelCommas(const QString &text)
{
	QStringList parts;
	int depth = 0;
	int start = 0;
	for (int i = 0; i < text.size(); ++i) {
		const QChar ch = text.at(i);
		if (ch == QLatin1Char('(') || ch == QLatin1Char('[')
			|| ch == QLatin1Char('{'))
			++depth;
		else if (ch == QLatin1Char(')') || ch == QLatin1Char(']')
			|| ch == QLatin1Char('}'))
			depth = std::max(0, depth - 1);
		else if (ch == QLatin1Char(',') && depth == 0) {
			parts << text.mid(start, i - start);
			start = i + 1;
		}
	}
	parts << text.mid(start);
	return parts;
}

bool parseVerilogDigits(QString digits, int base, quint64 *out)
{
	digits.remove(QLatin1Char('_'));
	if (digits.isEmpty())
		return false;
	quint64 result = 0;
	for (const QChar ch : digits) {
		int digit = -1;
		if (ch >= QLatin1Char('0') && ch <= QLatin1Char('9'))
			digit = ch.unicode() - '0';
		else if (ch >= QLatin1Char('a') && ch <= QLatin1Char('f'))
			digit = ch.unicode() - 'a' + 10;
		else if (ch >= QLatin1Char('A') && ch <= QLatin1Char('F'))
			digit = ch.unicode() - 'A' + 10;
		if (digit < 0 || digit >= base)
			return false;
		if (result > (std::numeric_limits<quint64>::max() - quint64(digit))
			/ quint64(base))
			return false;
		result = result * quint64(base) + quint64(digit);
	}
	*out = result;
	return true;
}

QString compactStateValue(const QString &raw)
{
	QString value = raw.trimmed();
	while (value.size() >= 2 && value.startsWith(QLatin1Char('('))
		&& value.endsWith(QLatin1Char(')')))
		value = value.mid(1, value.size() - 2).trimmed();
	if (value.isEmpty())
		return QString();
	static const QRegularExpression sized(QStringLiteral(
		"^(\\d*)'([sS])?([bBoOdDhH])([0-9a-fA-F_xXzZ?]+)$"));
	QRegularExpressionMatch match = sized.match(value);
	if (match.hasMatch()) {
		const QString digits = match.captured(4);
		if (digits.contains(QLatin1Char('x'), Qt::CaseInsensitive)
			|| digits.contains(QLatin1Char('z'), Qt::CaseInsensitive)
			|| digits.contains(QLatin1Char('?')))
			return value;
		const QChar baseChar = match.captured(3).at(0).toLower();
		const int base = baseChar == QLatin1Char('b') ? 2
			: baseChar == QLatin1Char('o') ? 8
			: baseChar == QLatin1Char('d') ? 10 : 16;
		quint64 number = 0;
		if (parseVerilogDigits(digits, base, &number))
			return QString::number(number);
		return value;
	}
	if (value == QStringLiteral("'0"))
		return QStringLiteral("0");
	static const QRegularExpression cHex(QStringLiteral("^0[xX]([0-9a-fA-F_]+)$"));
	match = cHex.match(value);
	if (match.hasMatch()) {
		quint64 number = 0;
		if (parseVerilogDigits(match.captured(1), 16, &number))
			return QString::number(number);
		return value;
	}
	static const QRegularExpression decimal(QStringLiteral("^([+-]?)(\\d[\\d_]*)$"));
	match = decimal.match(value);
	if (match.hasMatch()) {
		QString digits = match.captured(2);
		digits.remove(QLatin1Char('_'));
		const bool negative = match.captured(1) == QLatin1String("-");
		quint64 number = 0;
		if (!parseVerilogDigits(digits, 10, &number))
			return value;
		if (negative) {
			if (number == 0)
				return QStringLiteral("0");
			if (number <= quint64(std::numeric_limits<qint64>::max()))
				return QString::number(-qint64(number));
			return value;
		}
		return QString::number(number);
	}
	return value.simplified();
}

/// 状态参数值里的常量表达式求值：支持 sized/未 sized 进制字面量、十进制/0x、
/// 标识符（引用同一文件里更早声明的状态参数）与常见算术/位运算。
class StateConstEvaluator {
public:
	StateConstEvaluator(QString text,
		std::function<bool(const QString &, qint64 *)> resolve)
		: m_text(std::move(text)), m_resolve(std::move(resolve)) {
	}

	bool evaluate(qint64 *out) {
		if (!out)
			return false;
		m_pos = 0;
		qint64 value = 0;
		if (!parseOr(&value))
			return false;
		skipSpaces();
		if (m_pos != m_text.size())
			return false;
		*out = value;
		return true;
	}

private:
	void skipSpaces() {
		while (m_pos < m_text.size() && m_text.at(m_pos).isSpace())
			++m_pos;
	}
	bool parseOr(qint64 *out) {
		if (!parseXor(out))
			return false;
		for (;;) {
			skipSpaces();
			if (m_pos < m_text.size() && m_text.at(m_pos) == QLatin1Char('|')) {
				++m_pos;
				qint64 rhs = 0;
				if (!parseXor(&rhs))
					return false;
				*out |= rhs;
			} else {
				return true;
			}
		}
	}
	bool parseXor(qint64 *out) {
		if (!parseAnd(out))
			return false;
		for (;;) {
			skipSpaces();
			if (m_pos < m_text.size() && m_text.at(m_pos) == QLatin1Char('^')) {
				++m_pos;
				qint64 rhs = 0;
				if (!parseAnd(&rhs))
					return false;
				*out ^= rhs;
			} else {
				return true;
			}
		}
	}
	bool parseAnd(qint64 *out) {
		if (!parseShift(out))
			return false;
		for (;;) {
			skipSpaces();
			if (m_pos < m_text.size() && m_text.at(m_pos) == QLatin1Char('&')) {
				++m_pos;
				qint64 rhs = 0;
				if (!parseShift(&rhs))
					return false;
				*out &= rhs;
			} else {
				return true;
			}
		}
	}
	bool parseShift(qint64 *out) {
		if (!parseAdd(out))
			return false;
		for (;;) {
			skipSpaces();
			if (m_pos + 1 < m_text.size() && m_text.at(m_pos) == QLatin1Char('<')
				&& m_text.at(m_pos + 1) == QLatin1Char('<')) {
				m_pos += 2;
				qint64 rhs = 0;
				if (!parseAdd(&rhs))
					return false;
				*out = (*out << std::clamp<qint64>(rhs, 0, 63));
			} else if (m_pos + 1 < m_text.size()
				&& m_text.at(m_pos) == QLatin1Char('>')
				&& m_text.at(m_pos + 1) == QLatin1Char('>')) {
				m_pos += 2;
				qint64 rhs = 0;
				if (!parseAdd(&rhs))
					return false;
				*out = (*out >> std::clamp<qint64>(rhs, 0, 63));
			} else {
				return true;
			}
		}
	}
	bool parseAdd(qint64 *out) {
		if (!parseMul(out))
			return false;
		for (;;) {
			skipSpaces();
			if (m_pos >= m_text.size())
				return true;
			const QChar ch = m_text.at(m_pos);
			if (ch != QLatin1Char('+') && ch != QLatin1Char('-'))
				return true;
			++m_pos;
			qint64 rhs = 0;
			if (!parseMul(&rhs))
				return false;
			if (ch == QLatin1Char('+'))
				*out = qint64(quint64(*out) + quint64(rhs));
			else
				*out = qint64(quint64(*out) - quint64(rhs));
		}
	}
	bool parseMul(qint64 *out) {
		if (!parseUnary(out))
			return false;
		for (;;) {
			skipSpaces();
			if (m_pos >= m_text.size())
				return true;
			const QChar ch = m_text.at(m_pos);
			if (ch != QLatin1Char('*') && ch != QLatin1Char('/')
				&& ch != QLatin1Char('%'))
				return true;
			++m_pos;
			qint64 rhs = 0;
			if (!parseUnary(&rhs))
				return false;
			if (ch == QLatin1Char('*')) {
				*out = qint64(quint64(*out) * quint64(rhs));
			} else {
				if (rhs == 0)
					return false;
				*out = ch == QLatin1Char('/') ? *out / rhs : *out % rhs;
			}
		}
	}
	bool parseUnary(qint64 *out) {
		skipSpaces();
		if (m_pos >= m_text.size())
			return false;
		const QChar ch = m_text.at(m_pos);
		if (ch == QLatin1Char('+')) {
			++m_pos;
			return parseUnary(out);
		}
		if (ch == QLatin1Char('-')) {
			++m_pos;
			if (!parseUnary(out))
				return false;
			*out = -*out;
			return true;
		}
		if (ch == QLatin1Char('~') || ch == QLatin1Char('!')) {
			++m_pos;
			if (!parseUnary(out))
				return false;
			*out = ch == QLatin1Char('~') ? ~*out : !*out;
			return true;
		}
		return parsePrimary(out);
	}
	bool parsePrimary(qint64 *out) {
		skipSpaces();
		if (m_pos >= m_text.size())
			return false;
		if (m_text.at(m_pos) == QLatin1Char('(')) {
			++m_pos;
			if (!parseOr(out))
				return false;
			skipSpaces();
			if (m_pos >= m_text.size() || m_text.at(m_pos) != QLatin1Char(')'))
				return false;
			++m_pos;
			return true;
		}
		const int start = m_pos;
		if (m_text.at(m_pos).isDigit()) {
			// 先看是不是 sized 字面量：<width>'[s]<base><digits>
			int probe = m_pos;
			while (probe < m_text.size()
				&& (m_text.at(probe).isDigit() || m_text.at(probe) == QLatin1Char('_')))
				++probe;
			if (probe < m_text.size() && m_text.at(probe) == QLatin1Char('\'')) {
				const QString widthText = m_text.mid(m_pos, probe - m_pos);
				int p = probe + 1;
				bool isSigned = false;
				if (p < m_text.size() && (m_text.at(p) == QLatin1Char('s')
					|| m_text.at(p) == QLatin1Char('S'))) {
					isSigned = true;
					++p;
				}
				if (p >= m_text.size())
					return false;
				const QChar baseChar = m_text.at(p).toLower();
				const int base = baseChar == QLatin1Char('b') ? 2
					: baseChar == QLatin1Char('o') ? 8
					: baseChar == QLatin1Char('d') ? 10
					: baseChar == QLatin1Char('h') ? 16 : 0;
				if (base == 0)
					return false;
				++p;
				const int digitsStart = p;
				while (p < m_text.size() && (m_text.at(p).isLetterOrNumber()
					|| m_text.at(p) == QLatin1Char('_') || m_text.at(p) == QLatin1Char('?')))
					++p;
				QString digits = m_text.mid(digitsStart, p - digitsStart);
				if (digits.contains(QLatin1Char('x'), Qt::CaseInsensitive)
					|| digits.contains(QLatin1Char('z'), Qt::CaseInsensitive)
					|| digits.contains(QLatin1Char('?')))
					return false;
				quint64 number = 0;
				if (!parseVerilogDigits(digits, base, &number))
					return false;
				bool widthOk = false;
				const int width = widthText.toInt(&widthOk);
				if (widthOk && width > 0 && width < 64) {
					const quint64 mask = (quint64(1) << width) - 1;
					number &= mask;
					if (isSigned && (number & (quint64(1) << (width - 1))))
						number |= ~mask;
				}
				m_pos = p;
				*out = qint64(number);
				return true;
			}
			// 0x/0X 十六进制。
			if (m_text.at(m_pos) == QLatin1Char('0') && m_pos + 1 < m_text.size()
				&& (m_text.at(m_pos + 1) == QLatin1Char('x')
					|| m_text.at(m_pos + 1) == QLatin1Char('X'))) {
				int p = m_pos + 2;
				while (p < m_text.size() && (m_text.at(p).isLetterOrNumber()
					|| m_text.at(p) == QLatin1Char('_')))
					++p;
				quint64 number = 0;
				if (!parseVerilogDigits(m_text.mid(m_pos + 2, p - m_pos - 2), 16,
						&number))
					return false;
				m_pos = p;
				*out = qint64(number);
				return true;
			}
			// 十进制（支持下划线）。
			int p = m_pos;
			while (p < m_text.size() && (m_text.at(p).isDigit()
				|| m_text.at(p) == QLatin1Char('_')))
				++p;
			quint64 number = 0;
			if (!parseVerilogDigits(m_text.mid(m_pos, p - m_pos), 10, &number))
				return false;
			m_pos = p;
			*out = qint64(number);
			return true;
		}
		if (m_text.at(m_pos).isLetter() || m_text.at(m_pos) == QLatin1Char('_')) {
			int p = m_pos + 1;
			while (p < m_text.size()
				&& (m_text.at(p).isLetterOrNumber() || m_text.at(p) == QLatin1Char('_')
					|| m_text.at(p) == QLatin1Char('$')))
				++p;
			const QString name = m_text.mid(m_pos, p - m_pos);
			m_pos = p;
			if (!m_resolve || !m_resolve(name, out))
				return false;
			return true;
		}
		m_pos = start;
		return false;
	}

	QString m_text;
	std::function<bool(const QString &, qint64 *)> m_resolve;
	int m_pos = 0;
};

struct StateParamValue {
	int line = 0;
	int order = 0; ///< 同一行多个声明时的源码先后
	QString value;
};

/// 把可求值的参数表达式统一成十进制数值；引用更早声明的同名/其他参数时递归求值。
/// 求值失败（含未知标识符、带 x/z、用了不支持的语法）保留原表达式文本。
void resolveStateParameterValues(QMap<QString, QVector<StateParamValue>> *values)
{
	if (!values)
		return;
	const auto keyFor = [](const QString &name, const StateParamValue &item) {
		return name + QLatin1Char('\x1f') + QString::number(item.line)
			+ QLatin1Char('\x1f') + QString::number(item.order);
	};
	QHash<QString, QString> memo; // key -> numeric text; 缺失 = 失败
	QSet<QString> visiting;
	std::function<bool(const QString &, int, int, qint64 *)> resolveName;
	std::function<qint64(const QString &, const StateParamValue &, bool *)> evalItem;

	resolveName = [&](const QString &name, int refLine, int refOrder, qint64 *out) {
		const auto it = values->constFind(name);
		if (it == values->constEnd() || it->isEmpty())
			return false;
		const StateParamValue *chosen = nullptr;
		for (const StateParamValue &candidate : it.value()) {
			const bool before = candidate.line < refLine
				|| (candidate.line == refLine && candidate.order < refOrder);
			if (!before)
				continue;
			if (!chosen || candidate.line > chosen->line
				|| (candidate.line == chosen->line && candidate.order > chosen->order))
				chosen = &candidate;
		}
		if (!chosen) {
			// 允许向后引用（少数写法把参数放在文件末尾）；取最近的候选。
			for (const StateParamValue &candidate : it.value()) {
				if (!chosen || candidate.line < chosen->line
					|| (candidate.line == chosen->line && candidate.order < chosen->order))
					chosen = &candidate;
			}
		}
		if (!chosen)
			return false;
		bool ok = false;
		const qint64 value = evalItem(name, *chosen, &ok);
		if (!ok)
			return false;
		*out = value;
		return true;
	};

	evalItem = [&](const QString &name, const StateParamValue &item, bool *ok) {
		*ok = false;
		const QString key = keyFor(name, item);
		const auto cached = memo.constFind(key);
		if (cached != memo.constEnd()) {
			bool parsed = false;
			const qint64 value = cached.value().toLongLong(&parsed);
			if (parsed) {
				*ok = true;
				return value;
			}
			return qint64(0);
		}
		if (visiting.contains(key))
			return qint64(0);
		visiting.insert(key);
		qint64 value = 0;
		StateConstEvaluator evaluator(item.value,
			[&](const QString &ref, qint64 *resolved) {
				return resolveName(ref, item.line, item.order, resolved);
			});
		const bool success = evaluator.evaluate(&value);
		visiting.remove(key);
		if (success) {
			memo.insert(key, QString::number(value));
			*ok = true;
			return value;
		}
		memo.insert(key, QString());
		return qint64(0);
	};

	for (auto it = values->begin(); it != values->end(); ++it) {
		for (StateParamValue &item : it.value()) {
			bool ok = false;
			const qint64 value = evalItem(it.key(), item, &ok);
			if (ok)
				item.value = QString::number(value);
		}
	}
}

QMap<QString, QVector<StateParamValue>> collectStateParameters(const QStringList &codeLines)
{
	QMap<QString, QVector<StateParamValue>> values;
	int nextOrder = 0;
	const QString text = codeLines.join(QLatin1Char('\n'));
	const auto lineAt = [&text](int offset) {
		return text.left(offset).count(QLatin1Char('\n'));
	};
	static const QRegularExpression keyword(QStringLiteral("\\b(?:parameter|localparam)\\b"));
	QRegularExpressionMatchIterator it = keyword.globalMatch(text);
	while (it.hasNext()) {
		const QRegularExpressionMatch match = it.next();
		int end = text.indexOf(QLatin1Char(';'), match.capturedEnd());
		if (end < 0)
			end = text.size();
		const QString declaration = text.mid(match.capturedEnd(),
			end - match.capturedEnd());
		const int line = lineAt(match.capturedStart());
		for (const QString &part : splitTopLevelCommas(declaration)) {
			const int equal = part.indexOf(QLatin1Char('='));
			if (equal <= 0)
				continue;
			const QString lhs = part.left(equal).trimmed();
			const QString rhs = part.mid(equal + 1).trimmed();
			if (rhs.isEmpty())
				continue;
			static const QRegularExpression nameAtEnd(QStringLiteral(
				"([A-Za-z_][A-Za-z0-9_$]*)\\s*$"));
			const QRegularExpressionMatch nameMatch = nameAtEnd.match(lhs);
			if (!nameMatch.hasMatch())
				continue;
			const QString value = compactStateValue(rhs);
			if (!value.isEmpty()) {
				StateParamValue item;
				item.line = line;
				item.order = nextOrder++;
				item.value = value;
				values[nameMatch.captured(1)].append(item);
			}
		}
	}
	static const QRegularExpression enumDef(QStringLiteral(
		"\\btypedef\\s+enum\\b[^{;]*\\{([^}]*)\\}"));
	QRegularExpressionMatchIterator enumIt = enumDef.globalMatch(text);
	while (enumIt.hasNext()) {
		const QRegularExpressionMatch match = enumIt.next();
		const int line = lineAt(match.capturedStart());
		qint64 nextValue = 0;
		bool haveNext = true;
		for (const QString &part : splitTopLevelCommas(match.captured(1))) {
			const QString trimmed = part.trimmed();
			if (trimmed.isEmpty())
				continue;
			static const QRegularExpression item(QStringLiteral(
				"^([A-Za-z_][A-Za-z0-9_$]*)\\s*(?:=\\s*(.+))?$"));
			const QRegularExpressionMatch itemMatch = item.match(trimmed);
			if (!itemMatch.hasMatch())
				continue;
			const QString name = itemMatch.captured(1);
			QString value;
			if (itemMatch.captured(2).trimmed().isEmpty()) {
				if (haveNext)
					value = QString::number(nextValue++);
				else
					haveNext = false;
			} else {
				value = compactStateValue(itemMatch.captured(2));
				bool ok = false;
				const qint64 parsed = value.toLongLong(&ok);
				if (ok) {
					nextValue = parsed + 1;
					haveNext = true;
				} else {
					haveNext = false;
				}
			}
			if (!value.isEmpty()) {
				StateParamValue item;
				item.line = line;
				item.order = nextOrder++;
				item.value = value;
				values[name].append(item);
			}
		}
	}
	static const QRegularExpression defineLine(QStringLiteral(
		"(?m)^\\s*`define\\s+([A-Za-z_][A-Za-z0-9_$]*)\\s+([^\\n]+)$"));
	QRegularExpressionMatchIterator defineIt = defineLine.globalMatch(text);
	while (defineIt.hasNext()) {
		const QRegularExpressionMatch match = defineIt.next();
		const QString value = compactStateValue(match.captured(2));
		if (!value.isEmpty()) {
			StateParamValue item;
			item.line = lineAt(match.capturedStart());
			item.order = nextOrder++;
			item.value = value;
			values[match.captured(1)].append(item);
		}
	}
	resolveStateParameterValues(&values);
	return values;
}

QString nearestStateValue(const QMap<QString, QVector<StateParamValue>> &values,
	const QString &name, int line)
{
	const auto it = values.constFind(name);
	if (it == values.constEnd() || it->isEmpty())
		return QString();
	int bestDistance = std::numeric_limits<int>::max();
	QString best;
	for (const StateParamValue &item : it.value()) {
		const int distance = std::abs(item.line - line);
		if (distance < bestDistance) {
			bestDistance = distance;
			best = item.value;
		}
	}
	return best;
}

QString itemBody(const QStringList &codeLines, const CaseItem &item)
{
	QString body;
	if (item.colonColumn >= 0 && item.colonColumn + 1 <= codeLines.at(item.line).size())
		body = codeLines.at(item.line).mid(item.colonColumn + 1);
	for (int line = item.line + 1; line <= item.endLine && line < codeLines.size(); ++line)
		body += QLatin1Char('\n') + codeLines.at(line);
	return body;
}

QString chooseStateVariable(const QStringList &codeLines, const CaseBlock &block)
{
	QHash<QString, int> counts;
	static const QRegularExpression assignment(QStringLiteral(
		"\\b([A-Za-z_$][A-Za-z0-9_$]*)\\s*(<=|=)(?![=>])\\s*"));
	for (const CaseItem &item : block.items) {
		for (int line = item.line; line <= item.endLine && line < codeLines.size(); ++line) {
			const QString &code = codeLines.at(line);
			QRegularExpressionMatchIterator it = assignment.globalMatch(code);
			while (it.hasNext()) {
				const QRegularExpressionMatch match = it.next();
				const int pos = match.capturedStart(1);
				int d = 0;
				for (int i = 0; i < pos; ++i) {
					const QChar ch = code.at(i);
					if (ch == QLatin1Char('(') || ch == QLatin1Char('[')
						|| ch == QLatin1Char('{'))
						++d;
					else if (ch == QLatin1Char(')') || ch == QLatin1Char(']')
						|| ch == QLatin1Char('}'))
						d = std::max(0, d - 1);
				}
				if (d != 0)
					continue;
				++counts[match.captured(1)];
			}
		}
	}
	const auto preferredName = [](const QString &name) {
		return name.endsWith(QLatin1String("_n"))
			|| name.endsWith(QLatin1String("_next")) || name.endsWith(QLatin1String("next"));
	};
	QStringList preferred;
	for (auto it = counts.constBegin(); it != counts.constEnd(); ++it) {
		if (preferredName(it.key()))
			preferred << it.key();
	}
	QString best;
	int bestCount = 0;
	for (auto it = counts.constBegin(); it != counts.constEnd(); ++it) {
		const QString &name = it.key();
		if (!preferred.isEmpty() && !preferred.contains(name))
			continue;
		if (it.value() > bestCount) {
			best = name;
			bestCount = it.value();
		}
	}
	if (best == block.selector && counts.size() > 1) {
		QString alternative;
		int alternativeCount = 0;
		for (auto it = counts.constBegin(); it != counts.constEnd(); ++it) {
			if (it.key() == block.selector)
				continue;
			if (it.value() > alternativeCount) {
				alternative = it.key();
				alternativeCount = it.value();
			}
		}
		if (!alternative.isEmpty())
			best = alternative;
	}
	return best;
}

bool selectorIsSimple(const QString &selector)
{
	static const QRegularExpression re(QStringLiteral(
		"^[A-Za-z_$][A-Za-z0-9_$]*(?:\\s*\\[[^\\]]*\\])?$"));
	return re.match(selector.trimmed()).hasMatch();
}

QString selectorBaseName(const QString &selector)
{
	QString s = selector.trimmed();
	const int bracket = s.indexOf(QLatin1Char('['));
	if (bracket > 0)
		s = s.left(bracket).trimmed();
	return s;
}

bool stateLikeSignalName(const QString &name)
{
	const QString n = name.trimmed().toLower();
	if (n.isEmpty())
		return false;
	if (n.contains(QStringLiteral("state")))
		return true;
	if (n.startsWith(QStringLiteral("next")) || n.startsWith(QStringLiteral("nxt"))
		|| n.startsWith(QStringLiteral("n_")))
		return true;
	return n.endsWith(QStringLiteral("_next"))
		|| n.endsWith(QStringLiteral("_nxt"))
		|| n.endsWith(QStringLiteral("_n"));
}

bool containsIdentifierToken(const QString &text, const QString &identifier)
{
	if (identifier.isEmpty())
		return false;
	for (int i = 0; i < text.size();) {
		if (!identStart(text.at(i))) {
			++i;
			continue;
		}
		int end = i;
		while (end < text.size() && identChar(text.at(end)))
			++end;
		if (text.mid(i, end - i) == identifier)
			return true;
		i = end;
	}
	return false;
}

QString scrubRhsForLiteralCheck(QString rhs)
{
	rhs = rhs.trimmed();
	while (rhs.startsWith(QLatin1Char('#'))) {
		rhs = rhs.mid(1).trimmed();
		if (rhs.startsWith(QLatin1Char('('))) {
			int depth = 0;
			int end = 0;
			for (; end < rhs.size(); ++end) {
				if (rhs.at(end) == QLatin1Char('('))
					++depth;
				else if (rhs.at(end) == QLatin1Char(')')
					&& --depth == 0) {
					++end;
					break;
				}
			}
			rhs = rhs.mid(end).trimmed();
		} else if (rhs.startsWith(QLatin1Char('`'))) {
			int end = 1;
			while (end < rhs.size() && identChar(rhs.at(end)))
				++end;
			rhs = rhs.mid(end).trimmed();
		} else {
			int end = 0;
			while (end < rhs.size()
				&& (identChar(rhs.at(end)) || rhs.at(end) == QLatin1Char('\'')))
				++end;
			rhs = rhs.mid(end).trimmed();
		}
	}
	QString out;
	out.reserve(rhs.size());
	for (int i = 0; i < rhs.size();) {
		if (rhs.at(i) == QLatin1Char('`')) {
			++i;
			while (i < rhs.size() && identChar(rhs.at(i)))
				++i;
			out += QLatin1Char(' ');
			continue;
		}
		out += rhs.at(i++);
	}
	static const QRegularExpression sizedLiteral(QStringLiteral(
		"\\b\\d+\\s*'[sS]?[bBoOdDhH][0-9a-fA-FxXzZ_?]+"));
	out.remove(sizedLiteral);
	return out;
}

bool hasAnyIdentifierToken(const QString &text)
{
	for (int i = 0; i < text.size();) {
		if (!identStart(text.at(i))) {
			++i;
			continue;
		}
		return true;
	}
	return false;
}

int findCurrentStateAssignmentLine(const QStringList &codeLines, const CaseBlock &block,
	const QString &nextSignal)
{
	const QString base = selectorBaseName(block.selector);
	if (base.isEmpty())
		return -1;
	const QRegularExpression assign(QStringLiteral("%1\\s*(<=|=)(?![=>])")
		.arg(QRegularExpression::escape(base)));
	const auto skippedKeyword = [](const QString &word) {
		static const QSet<QString> words{
			QStringLiteral("parameter"), QStringLiteral("localparam"),
			QStringLiteral("wire"), QStringLiteral("logic"), QStringLiteral("reg"),
			QStringLiteral("input"), QStringLiteral("output"), QStringLiteral("inout"),
			QStringLiteral("typedef"), QStringLiteral("enum"), QStringLiteral("genvar"),
			QStringLiteral("function"), QStringLiteral("task")
		};
		return words.contains(word);
	};
	int bestLine = -1;
	int bestTier = 0;
	int bestDistance = std::numeric_limits<int>::max();
	for (int line = 0; line < codeLines.size(); ++line) {
		const QString &code = codeLines.at(line);
		const QString trimmed = code.trimmed();
		if (trimmed.isEmpty() || skippedKeyword(firstWord(trimmed)))
			continue;
		QRegularExpressionMatchIterator it = assign.globalMatch(code);
		while (it.hasNext()) {
			const QRegularExpressionMatch match = it.next();
			const int pos = match.capturedStart(0);
			if (pos > 0 && (code.at(pos - 1) == QLatin1Char('.')
				|| identChar(code.at(pos - 1))))
				continue;
			const int baseEnd = pos + base.size();
			if (baseEnd < code.size() && identChar(code.at(baseEnd)))
				continue;
			const QString rhs = code.mid(match.capturedEnd(0)).trimmed();
			const QString scrubbed = scrubRhsForLiteralCheck(rhs);
			int tier = 1;
			if (!nextSignal.isEmpty() && containsIdentifierToken(rhs, nextSignal))
				tier = 3;
			else if (hasAnyIdentifierToken(scrubbed))
				tier = 2;
			const int distance = std::abs(line - block.endLine);
			if (tier > bestTier
				|| (tier == bestTier && distance < bestDistance)
				|| (tier == bestTier && distance == bestDistance
					&& (bestLine < 0 || line < bestLine))) {
				bestTier = tier;
				bestDistance = distance;
				bestLine = line;
			}
		}
	}
	return bestLine;
}

bool buildStateGraphFromBlock(const QStringList &codeLines, const CaseBlock &block,
	StateGraph *graph,
	const QMap<QString, QVector<StateParamValue>> *precomputedParams = nullptr,
	const QString *precomputedVariable = nullptr)
{
	if (!graph || block.items.isEmpty())
		return false;
	QMap<QString, QVector<StateParamValue>> localParams;
	const QMap<QString, QVector<StateParamValue>> *paramsPtr = precomputedParams;
	if (!paramsPtr) {
		localParams = collectStateParameters(codeLines);
		paramsPtr = &localParams;
	}
	const QString variable = precomputedVariable ? *precomputedVariable
		: chooseStateVariable(codeLines, block);
	if (variable.isEmpty())
		return false;

	struct ItemTransitions {
		QVector<QPair<QString, QString>> transitions;
		QVector<int> lines;
	};
	QVector<ItemTransitions> itemTransitions(block.items.size());
	for (int i = 0; i < block.items.size(); ++i) {
		const CaseItem &item = block.items.at(i);
		const QString body = itemBody(codeLines, item);
		BodyParser parser(body, item.line, variable,
			&itemTransitions[i].transitions, &itemTransitions[i].lines);
		parser.run();
	}

	QVector<StateNode> nodes;
	QMap<QString, int> nodeIndex;
	const auto addNode = [&nodes, &nodeIndex, paramsPtr, &block](const QString &name,
		int line, const QString &tag, bool explicitItem) {
		if (name.isEmpty())
			return -1;
		auto it = nodeIndex.constFind(name);
		if (it != nodeIndex.constEnd()) {
			if (explicitItem && !nodes[it.value()].explicitItem) {
				nodes[it.value()].line = line;
				nodes[it.value()].tag = tag;
				nodes[it.value()].explicitItem = true;
			}
			if (nodes[it.value()].value.isEmpty())
				nodes[it.value()].value = nearestStateValue(*paramsPtr, name,
					block.headerLine);
			return it.value();
		}
		StateNode node;
		node.name = name;
		node.line = line;
		node.tag = tag;
		node.value = nearestStateValue(*paramsPtr, name, block.headerLine);
		node.explicitItem = explicitItem;
		const int index = nodes.size();
		nodes.append(node);
		nodeIndex.insert(name, index);
		return index;
	};

	QStringList explicitNames;
	int defaultItem = -1;
	for (int i = 0; i < block.items.size(); ++i) {
		const CaseItem &item = block.items.at(i);
		if (item.isDefault) {
			defaultItem = i;
			continue;
		}
		for (const QString &label : item.labels) {
			explicitNames << label;
			addNode(label, item.line, QString(), true);
		}
	}

	QString defaultSource;
	QString defaultTag;
	if (defaultItem >= 0) {
		QSet<QString> candidates;
		for (const auto &transition : itemTransitions.at(defaultItem).transitions) {
			if (transition.first == block.selector)
				continue;
			if (!explicitNames.contains(transition.first))
				candidates.insert(transition.first);
		}
		if (candidates.isEmpty()) {
			// default 分支自己的目标都是显式标签时，若其它分支恰好引用了唯一一个未列在
			// case 标签里的目标状态，它只能是 default 所代表的状态（如注释里的 ST_WAIT_FWD）。
			for (int i = 0; i < block.items.size(); ++i) {
				if (block.items.at(i).isDefault)
					continue;
				for (const auto &transition : itemTransitions.at(i).transitions) {
					if (transition.first == block.selector)
						continue;
					if (!explicitNames.contains(transition.first))
						candidates.insert(transition.first);
				}
			}
		}
		if (candidates.size() == 1) {
			defaultSource = *candidates.constBegin();
			defaultTag = QStringLiteral("default");
		} else {
			defaultSource = QStringLiteral("default");
			defaultTag = QStringLiteral("其他状态");
		}
		addNode(defaultSource, block.items.at(defaultItem).line, defaultTag, true);
	}

	QVector<StateEdge> edges;
	const auto addEdge = [&](int from, int to, const QString &condition, int line) {
		if (from < 0 || to < 0 || from == to)
			return;
		for (const StateEdge &edge : edges) {
			if (edge.from == from && edge.to == to && edge.condition == condition)
				return;
		}
		StateEdge edge;
		edge.from = from;
		edge.to = to;
		edge.condition = condition;
		edge.line = line;
		edges.append(edge);
	};
	for (int i = 0; i < block.items.size(); ++i) {
		const CaseItem &item = block.items.at(i);
		if (item.isDefault)
			continue;
		for (const QString &label : item.labels) {
			const int from = nodeIndex.value(label, -1);
			for (int t = 0; t < itemTransitions.at(i).transitions.size(); ++t) {
				const QString &target = itemTransitions.at(i).transitions.at(t).first;
				// N_STATE = STATE 是保持当前状态的自环，不建伪状态节点。
				if (target == block.selector)
					continue;
				const QString &condition = itemTransitions.at(i).transitions.at(t).second;
				int to = nodeIndex.value(target, -1);
				if (to < 0)
					to = addNode(target, itemTransitions.at(i).lines.value(t, item.line),
						QString(), false);
				addEdge(from, to, condition, itemTransitions.at(i).lines.value(t, item.line));
			}
		}
	}
	if (defaultItem >= 0) {
		const int from = nodeIndex.value(defaultSource, -1);
		for (int t = 0; t < itemTransitions.at(defaultItem).transitions.size(); ++t) {
			const QString &target = itemTransitions.at(defaultItem).transitions.at(t).first;
			if (target == block.selector)
				continue;
			const QString &condition = itemTransitions.at(defaultItem).transitions.at(t).second;
			int to = nodeIndex.value(target, -1);
			if (to < 0)
				to = addNode(target, itemTransitions.at(defaultItem).lines.value(t,
					block.items.at(defaultItem).line), QString(), false);
			addEdge(from, to, condition,
				itemTransitions.at(defaultItem).lines.value(t, block.items.at(defaultItem).line));
		}
	}

	if (edges.isEmpty())
		return false;
	graph->selector = block.selector;
	graph->headerLine = block.headerLine;
	graph->signal = variable;
	graph->nodes = nodes;
	graph->edges = edges;
	return true;
}

} // namespace

bool findCaseAt(const QString &text, int line, CaseBlock *block)
{
	if (!block || line < 0)
		return false;
	QStringList rawLines;
	const QStringList codeLines = maskDocument(text, &rawLines);
	if (line >= codeLines.size())
		return false;
	const BlockScan scan = scanCases(codeLines, rawLines);
	int chosen = -1;
	for (int i = 0; i < scan.blocks.size(); ++i) {
		const CaseBlock &candidate = scan.blocks.at(i);
		if (line < candidate.headerLine || line > candidate.endLine)
			continue;
		if (chosen < 0 || candidate.headerLine > scan.blocks.at(chosen).headerLine)
			chosen = i;
	}
	if (chosen < 0)
		return false;
	*block = scan.blocks.at(chosen);
	block->items.clear();
	parseItems(codeLines, rawLines, chosen, scan, block);
	return true;
}

bool buildStateGraph(const QString &text, int line, StateGraph *graph)
{
	if (!graph)
		return false;
	CaseBlock block;
	if (!findCaseAt(text, line, &block) || block.items.isEmpty())
		return false;
	QStringList rawLines;
	const QStringList codeLines = maskDocument(text, &rawLines);
	return buildStateGraphFromBlock(codeLines, block, graph);
}

QVector<StateMachineInfo> detectStateMachines(const QString &text)
{
	QVector<StateMachineInfo> result;
	if (text.isEmpty())
		return result;
	QStringList rawLines;
	const QStringList codeLines = maskDocument(text, &rawLines);
	const BlockScan scan = scanCases(codeLines, rawLines);
	const QMap<QString, QVector<StateParamValue>> paramValues =
		collectStateParameters(codeLines);
	for (int i = 0; i < scan.blocks.size(); ++i) {
		const CaseBlock &scanned = scan.blocks.at(i);
		if (!selectorIsSimple(scanned.selector))
			continue;
		CaseBlock block = scanned;
		parseItems(codeLines, rawLines, i, scan, &block);
		if (block.items.isEmpty())
			continue;
		const QString variable = chooseStateVariable(codeLines, block);
		if (variable.isEmpty())
			continue;
		if (!stateLikeSignalName(variable)
			&& !stateLikeSignalName(selectorBaseName(block.selector)))
			continue;
		StateGraph graph;
		if (!buildStateGraphFromBlock(codeLines, block, &graph, &paramValues, &variable))
			continue;
		StateMachineInfo info;
		info.selector = block.selector.trimmed();
		info.signal = graph.signal;
		info.headerLine = block.headerLine;
		info.endLine = block.endLine;
		info.stateCount = int(graph.nodes.size());
		info.edgeCount = int(graph.edges.size());
		info.currentStateLine = findCurrentStateAssignmentLine(codeLines, block,
			graph.signal);
		for (const CaseItem &item : block.items)
			info.branches.append(qMakePair(item.label, item.line));
		result.append(info);
	}
	return result;
}

} // namespace svedit::hdl

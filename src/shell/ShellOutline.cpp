#include "shell/ShellOutline.h"

#include <QSet>
#include <QStringView>

#include <algorithm>

namespace svedit::shell {
namespace {

QString stripComment(QStringView line) {
	bool single = false;
	bool doubleQuote = false;
	for (int i = 0; i < line.size(); ++i) {
		const QChar ch = line.at(i);
		if (single) {
			if (ch == QLatin1Char('\''))
				single = false;
			continue;
		}
		if (doubleQuote) {
			if (ch == QLatin1Char('\\'))
				++i;
			else if (ch == QLatin1Char('"'))
				doubleQuote = false;
			continue;
		}
		if (ch == QLatin1Char('\\')) {
			++i;
			continue;
		}
		if (ch == QLatin1Char('\'')) {
			single = true;
			continue;
		}
		if (ch == QLatin1Char('"')) {
			doubleQuote = true;
			continue;
		}
		if (ch == QLatin1Char('#') && (i == 0 || line.at(i - 1).isSpace()))
			return line.left(i).toString();
	}
	return line.toString();
}

int braceDelta(QStringView line) {
	int delta = 0;
	bool single = false;
	bool doubleQuote = false;
	for (int i = 0; i < line.size(); ++i) {
		const QChar ch = line.at(i);
		if (single) {
			if (ch == QLatin1Char('\''))
				single = false;
			continue;
		}
		if (doubleQuote) {
			if (ch == QLatin1Char('\\'))
				++i;
			else if (ch == QLatin1Char('"'))
				doubleQuote = false;
			continue;
		}
		if (ch == QLatin1Char('\\')) {
			++i;
			continue;
		}
		if (ch == QLatin1Char('\'')) {
			single = true;
			continue;
		}
		if (ch == QLatin1Char('"')) {
			doubleQuote = true;
			continue;
		}
		if (ch == QLatin1Char('{'))
			++delta;
		else if (ch == QLatin1Char('}'))
			--delta;
	}
	return delta;
}

bool isIdentStart(QChar ch) {
	return (ch >= QLatin1Char('A') && ch <= QLatin1Char('Z'))
		|| (ch >= QLatin1Char('a') && ch <= QLatin1Char('z'))
		|| ch == QLatin1Char('_');
}

bool isIdentChar(QChar ch) {
	return isIdentStart(ch) || (ch >= QLatin1Char('0') && ch <= QLatin1Char('9'));
}

QString identifierAt(QStringView text, int start, int *end) {
	if (start >= text.size() || !isIdentStart(text.at(start)))
		return QString();
	int i = start + 1;
	while (i < text.size() && isIdentChar(text.at(i)))
		++i;
	if (end)
		*end = i;
	return text.mid(start, i - start).toString();
}

bool functionName(const QString &code, QString *name) {
	const QStringView t = QStringView(code).trimmed();
	if (t.startsWith(QLatin1String("function"))
		&& (t.size() == 8 || t.at(8).isSpace())) {
		const QStringView rest = t.mid(8).trimmed();
		const QString candidate = identifierAt(rest, 0, nullptr);
		if (!candidate.isEmpty()) {
			*name = candidate;
			return true;
		}
		return false;
	}
	int end = 0;
	const QString candidate = identifierAt(t, 0, &end);
	if (candidate.isEmpty())
		return false;
	int i = end;
	while (i < t.size() && t.at(i).isSpace())
		++i;
	if (i + 1 < t.size() && t.at(i) == QLatin1Char('(')
		&& t.at(i + 1) == QLatin1Char(')')) {
		*name = candidate;
		return true;
	}
	return false;
}

QString hereDocumentDelimiter(QStringView line) {
	bool single = false;
	bool doubleQuote = false;
	for (int i = 0; i + 1 < line.size(); ++i) {
		const QChar ch = line.at(i);
		if (single) {
			if (ch == QLatin1Char('\''))
				single = false;
			continue;
		}
		if (doubleQuote) {
			if (ch == QLatin1Char('\\'))
				++i;
			else if (ch == QLatin1Char('"'))
				doubleQuote = false;
			continue;
		}
		if (ch == QLatin1Char('\\')) {
			++i;
			continue;
		}
		if (ch == QLatin1Char('\'')) {
			single = true;
			continue;
		}
		if (ch == QLatin1Char('"')) {
			doubleQuote = true;
			continue;
		}
		if (ch == QLatin1Char('<') && line.at(i + 1) == QLatin1Char('<')) {
			int j = i + 2;
			if (j < line.size() && line.at(j) == QLatin1Char('<'))
				continue; // here-string <<<
			if (j < line.size() && line.at(j) == QLatin1Char('-'))
				++j;
			while (j < line.size() && line.at(j).isSpace())
				++j;
			if (j >= line.size())
				return QString();
			QChar quote(0);
			if (line.at(j) == QLatin1Char('\'') || line.at(j) == QLatin1Char('"')) {
				quote = line.at(j);
				++j;
			}
			const int start = j;
			while (j < line.size()) {
				const QChar c = line.at(j);
				if (quote != QChar(0)) {
					if (c == quote)
						break;
				} else if (c.isSpace() || c == QLatin1Char(';')
					|| c == QLatin1Char('|') || c == QLatin1Char('&')) {
					break;
				}
				++j;
			}
			if (j > start)
				return line.mid(start, j - start).toString();
		}
	}
	return QString();
}

QString declarationName(QStringView code) {
	QStringView rest = code.trimmed();
	for (;;) {
		bool stripped = false;
		for (const QLatin1String prefix : {QLatin1String("export"), QLatin1String("readonly"),
			QLatin1String("declare"), QLatin1String("typeset")}) {
			if (rest.startsWith(prefix)
				&& (rest.size() == prefix.size() || rest.at(prefix.size()).isSpace())) {
				rest = rest.mid(prefix.size()).trimmed();
				stripped = true;
				break;
			}
		}
		if (!stripped)
			break;
		// 跳过 declare -x / -a 这类选项。
		if (rest.startsWith(QLatin1Char('-')) && rest.size() > 1 && rest.at(1).isLetter()) {
			int p = 2;
			while (p < rest.size() && rest.at(p).isLetter())
				++p;
			if (p < rest.size() && rest.at(p).isSpace())
				rest = rest.mid(p).trimmed();
		}
	}
	int end = 0;
	const QString name = identifierAt(rest, 0, &end);
	if (name.isEmpty())
		return QString();
	if (end < rest.size() && rest.at(end) == QLatin1Char('='))
		return name;
	return QString();
}

QString sourceTarget(const QString &code) {
	const QStringView t = QStringView(code).trimmed();
	QStringView rest;
	if (t.startsWith(QLatin1String("source"))
		&& (t.size() == 6 || t.at(6).isSpace()))
		rest = t.mid(6).trimmed();
	else if (t.startsWith(QLatin1String(". "))
		|| t == QLatin1String("."))
		rest = t.mid(1).trimmed();
	else
		return QString();
	for (int i = 0; i < rest.size(); ++i) {
		if (rest.at(i).isSpace() || rest.at(i) == QLatin1Char(';'))
			rest = rest.left(i);
	}
	if (rest.size() >= 2 && (rest.at(0) == QLatin1Char('"') || rest.at(0) == QLatin1Char('\''))
		&& rest.at(rest.size() - 1) == rest.at(0))
		rest = rest.mid(1, rest.size() - 2);
	return rest.toString();
}

} // namespace

OutlineDocument parseOutline(const QString &text) {
	OutlineDocument document;
	const QStringList lines = text.split(QLatin1Char('\n'));
	QVector<outline::Entry> functions;
	QVector<outline::Entry> variables;
	QVector<outline::Entry> sources;
	QSet<QString> seenFunctions;
	QSet<QString> seenVariables;
	QSet<QString> seenSources;
	int braceDepth = 0;
	QString heredocDelimiter;

	for (int lineIndex = 0; lineIndex < lines.size(); ++lineIndex) {
		const QString &raw = lines.at(lineIndex);
		if (!heredocDelimiter.isEmpty()) {
			if (raw.trimmed() == heredocDelimiter)
				heredocDelimiter.clear();
			continue;
		}
		const QString code = stripComment(raw);
		const QStringView t = QStringView(code).trimmed();
		if (t.isEmpty()) {
			braceDepth = std::max(0, braceDepth + braceDelta(t));
			continue;
		}
		if (braceDepth == 0) {
			QString name;
			if (functionName(code, &name)) {
				if (!seenFunctions.contains(name)) {
					seenFunctions.insert(name);
					outline::Entry entry;
					entry.text = name + QStringLiteral("()");
					entry.name = name;
					entry.kind = QStringLiteral("shell-function");
					entry.line = lineIndex;
					entry.tooltip = t.toString();
					functions.append(entry);
				}
			} else if (const QString variable = declarationName(t); !variable.isEmpty()) {
				if (!seenVariables.contains(variable)) {
					seenVariables.insert(variable);
					outline::Entry entry;
					entry.text = variable;
					entry.name = variable;
					entry.kind = QStringLiteral("shell-variable");
					entry.line = lineIndex;
					entry.tooltip = t.toString();
					variables.append(entry);
				}
			} else if (const QString target = sourceTarget(code); !target.isEmpty()) {
				const QString text = t.startsWith(QLatin1String("source"))
					? QStringLiteral("source ") + target : QStringLiteral(". ") + target;
				if (!seenSources.contains(text)) {
					seenSources.insert(text);
					outline::Entry entry;
					entry.text = text;
					entry.name = target;
					entry.kind = QStringLiteral("shell-source");
					entry.line = lineIndex;
					entry.tooltip = t.toString();
					sources.append(entry);
				}
			}
		}
		heredocDelimiter = hereDocumentDelimiter(t);
		braceDepth = std::max(0, braceDepth + braceDelta(t));
	}

	QVector<outline::Entry> all;
	for (auto *pair : {&functions, &variables, &sources}) {
		if (pair->isEmpty())
			continue;
		outline::Entry group;
		const QString title = pair == &functions ? QStringLiteral("函数")
			: (pair == &variables ? QStringLiteral("变量") : QStringLiteral("引用"));
		group.text = QStringLiteral("%1 (%2)").arg(title).arg(pair->size());
		group.kind = QStringLiteral("group");
		group.line = pair->first().line;
		group.children = *pair;
		all.append(group);
	}
	document.entries = all;
	document.functionCount = functions.size();
	document.variableCount = variables.size();
	document.sourceCount = sources.size();
	if (all.isEmpty())
		document.notes << QStringLiteral("未识别到函数、变量或引用");
	return document;
}

} // namespace svedit::shell

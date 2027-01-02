#include "hierarchy/WarningLocator.h"

#include <QFileInfo>
#include <QRegularExpression>
#include <QVector>

namespace svedit::hierarchy {

namespace {

struct Token {
	QString text;
	int line = -1;
};

bool isSeparator(QChar c)
{
	static const QString separators = QStringLiteral(",;，；、：()（）[]{}<>|“”‘’");
	return c.isSpace() || separators.contains(c);
}

void flushToken(const QString &current, QVector<Token> *tokens)
{
	if (current.isEmpty())
		return;
	Token token;
	token.text = current;
	const int colon = current.lastIndexOf(QLatin1Char(':'));
	if (colon > 0) {
		bool ok = false;
		const int number = current.mid(colon + 1).toInt(&ok);
		if (ok) {
			token.text = current.left(colon);
			token.line = qMax(0, number - 1);
		}
	}
	while (!token.text.isEmpty() && QStringLiteral(".,;，。；、").contains(token.text.back()))
		token.text.chop(1);
	if (!token.text.isEmpty())
		tokens->append(token);
}

QVector<Token> splitTokens(const QString &text)
{
	QVector<Token> tokens;
	QString current;
	QChar quote;
	for (const QChar c : text) {
		if (!quote.isNull()) {
			if (c == quote) {
				quote = QChar();
				flushToken(current, &tokens);
				current.clear();
			} else {
				current.append(c);
			}
			continue;
		}
		if (c == QLatin1Char('"') || c == QLatin1Char('\'') || c == QLatin1Char('`')) {
			flushToken(current, &tokens);
			current.clear();
			quote = c;
			continue;
		}
		if (isSeparator(c)) {
			flushToken(current, &tokens);
			current.clear();
			continue;
		}
		current.append(c);
	}
	flushToken(current, &tokens);
	return tokens;
}

QStringList basenameCandidates(const QString &token)
{
	QStringList candidates;
	candidates.append(token);
	QString current;
	for (const QChar c : token) {
		if (c.isLetterOrNumber() || c == QLatin1Char('_') || c == QLatin1Char('.')) {
			current.append(c);
		} else {
			if (!current.isEmpty())
				candidates.append(current);
			current.clear();
		}
	}
	if (!current.isEmpty())
		candidates.append(current);
	return candidates;
}

} // namespace

int warningLineAfter(const QString &text, const QString &path)
{
	const QRegularExpression re(QRegularExpression::escape(path)
		+ QStringLiteral("\\s*:\\s*(\\d+)"));
	const QRegularExpressionMatch match = re.match(text);
	if (!match.hasMatch())
		return -1;
	return qMax(0, match.captured(1).toInt() - 1);
}

WarningLocator::WarningLocator(const QStringList &projectFiles)
{
	m_projectPaths.reserve(projectFiles.size());
	for (const QString &path : projectFiles) {
		if (path.isEmpty())
			continue;
		m_projectPaths.insert(path);
		const QString name = QFileInfo(path).fileName();
		if (name.isEmpty())
			continue;
		const auto existing = m_byName.constFind(name);
		if (existing == m_byName.constEnd())
			m_byName.insert(name, path);
		else if (existing.value() != path)
			m_ambiguousNames.insert(name);
	}
}

WarningLocator::Location WarningLocator::resolve(const QString &text) const
{
	if (text.isEmpty())
		return {};
	const auto cached = m_cache.constFind(text);
	if (cached != m_cache.constEnd())
		return cached.value();
	const Location result = resolveUncached(text);
	m_cache.insert(text, result);
	return result;
}

WarningLocator::Location WarningLocator::resolveUncached(const QString &text) const
{
	// 解析器写出的“文件:行：”前缀最精确；先按它取，路径含空格也不受影响。
	static const QRegularExpression prefixed(
		QStringLiteral(R"(^(.+?):(\d+)：[^\n]*$)"));
	const QRegularExpressionMatch prefixedMatch = prefixed.match(text);
	if (prefixedMatch.hasMatch()) {
		const QFileInfo candidate(prefixedMatch.captured(1));
		if (candidate.isFile()) {
			return {candidate.absoluteFilePath(),
				qMax(0, prefixedMatch.captured(2).toInt() - 1)};
		}
	}

	const QVector<Token> tokens = splitTokens(text);

	// 完整路径优先：文本里同时出现路径和文件名时，仍取最长的路径。
	QString bestPath;
	int bestPathLine = -1;
	for (const Token &token : tokens) {
		if (token.text.size() <= bestPath.size())
			continue;
		if (!m_projectPaths.contains(token.text))
			continue;
		bestPath = token.text;
		bestPathLine = token.line >= 0 ? token.line : warningLineAfter(text, token.text);
	}
	if (!bestPath.isEmpty())
		return {bestPath, bestPathLine};

	// 文件名：旧实现允许文件名前面是任意非单词字符或点；把 token 再按
	// 非文件名字符切开，同时保留整体 token 优先。
	for (const Token &token : tokens) {
		if (token.text.contains(QLatin1Char('/')))
			continue;
		for (const QString &candidate : basenameCandidates(token.text)) {
			const auto byName = m_byName.constFind(candidate);
			if (byName == m_byName.constEnd() || m_ambiguousNames.contains(candidate))
				continue;
			const QString path = byName.value();
			const int line = token.line >= 0 ? token.line : warningLineAfter(text, path);
			return {path, line};
		}
	}

	static const QRegularExpression absolutePath(
		QStringLiteral(R"((/[^\s:;,，；、"()（）\[\]{}<>]+))"));
	auto matches = absolutePath.globalMatch(text);
	while (matches.hasNext()) {
		const QRegularExpressionMatch match = matches.next();
		QString candidate = match.captured(1);
		while (!candidate.isEmpty() && QStringLiteral(".,;，。；、)").contains(candidate.back()))
			candidate.chop(1);
		const QFileInfo info(candidate);
		if (!info.isFile())
			continue;
		return {info.absoluteFilePath(), warningLineAfter(text, candidate)};
	}
	return {};
}

} // namespace svedit::hierarchy

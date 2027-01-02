#include "hdl/MacroHints.h"

#include "hdl/HdlSymbols.h"

namespace svedit::hdl {

namespace {

bool identChar(QChar ch) {
	return ch.isLetterOrNumber() || ch == QLatin1Char('_') || ch == QLatin1Char('$');
}

/// 宏体在行内的结束列：行尾 // 或 /* 注释不参与提示骨架。
int bodyEndColumn(const QString &line, int bodyColumn) {
	int end = line.size();
	for (int i = bodyColumn; i + 1 < line.size(); ++i) {
		if (line.at(i) != QLatin1Char('/'))
			continue;
		if (line.at(i + 1) == QLatin1Char('/') || line.at(i + 1) == QLatin1Char('*')) {
			end = i;
			break;
		}
	}
	while (end > bodyColumn && line.at(end - 1).isSpace())
		--end;
	return end;
}

QString decimalValue(const MacroEvalResult &result) {
	return formatMacroValue(result).section(QStringLiteral("（"), 0, 0);
}

} // namespace

QVector<MacroValueHint> buildMacroValueHints(const QString &text,
	const QVector<ConditionalLine> &lines, const MacroResolver &resolve) {
	QVector<MacroValueHint> hints;
	if (text.isEmpty() || !resolve)
		return hints;
	const QStringList lineTexts = text.split(QLatin1Char('\n'));

	for (const MacroDecl &decl : scanMacros(text)) {
		if (decl.functionLike || decl.value.trimmed().isEmpty())
			continue;
		if (!decl.value.contains(QLatin1Char('`')))
			continue;
		// 多行宏的宏体不在同一行，暂无稳定的“上方骨架”位置。
		if (decl.endLine != decl.line)
			continue;
		if (decl.line < 0 || decl.line >= lineTexts.size())
			continue;
		if (!lines.isEmpty()) {
			const ConditionalLine state = lines.value(decl.line);
			if (state.kind == ConditionalLineKind::Inactive)
				continue;
		}
		const MacroEvalResult result = evaluateMacroValue(decl.value, resolve, decl.name);
		if (!result.ok())
			continue;

		const QString &line = lineTexts.at(decl.line);
		const int defineAt = line.indexOf(QLatin1String("`define"));
		if (defineAt < 0)
			continue;
		int nameColumn = defineAt + 7;
		while (nameColumn < line.size() && line.at(nameColumn).isSpace())
			++nameColumn;
		if (line.mid(nameColumn, decl.name.size()) != decl.name)
			continue;
		int bodyColumn = nameColumn + decl.name.size();
		while (bodyColumn < line.size() && line.at(bodyColumn).isSpace())
			++bodyColumn;
		if (bodyColumn >= line.size())
			continue;
		const int endColumn = bodyEndColumn(line, bodyColumn);
		if (endColumn <= bodyColumn)
			continue;

		MacroValueHint hint;
		hint.line = decl.line;
		hint.name = decl.name;
		hint.nameColumn = nameColumn;
		hint.nameLength = decl.name.size();
		hint.bodyColumn = bodyColumn;
		hint.bodyEndColumn = endColumn;
		hint.lineText = line;
		hint.value = decimalValue(result);

		bool refsValid = true;
		for (int i = bodyColumn; i + 1 < endColumn; ++i) {
			if (line.at(i) != QLatin1Char('`'))
				continue;
			int j = i + 1;
			while (j < endColumn && identChar(line.at(j)))
				++j;
			if (j == i + 1)
				continue;
			const QString name = line.mid(i + 1, j - i - 1);
			MacroBody body;
			if (!resolve(name, &body) || body.functionLike) {
				refsValid = false;
				break;
			}
			const MacroEvalResult refResult = evaluateMacroValue(body.value, resolve, name);
			if (!refResult.ok()) {
				refsValid = false;
				break;
			}
			MacroValueHintRef ref;
			ref.column = i + 1;
			ref.length = name.size();
			ref.value = decimalValue(refResult);
			hint.refs.append(ref);
			i = j - 1;
		}
		if (!refsValid || hint.refs.isEmpty())
			continue;
		hints.append(hint);
	}
	return hints;
}

} // namespace svedit::hdl

#include "yaml/YamlOutline.h"

#include <QStringView>

#include <algorithm>
#include <functional>

namespace svedit::yaml {
namespace {

struct Node {
	int parent = -1;
	int line = -1;
	int indent = 0;
	bool isDocument = false;
	bool isSequence = false;
	bool emptyValue = false;
	QString key;
	QString text;
	QVector<int> children;
};

/// 在去掉行首缩进后的文本里找映射分隔冒号：跳过引号里的冒号，且冒号后必须是空白或行尾。
int findKeyColon(QStringView line) {
	bool single = false;
	bool doubleQuote = false;
	for (int i = 0; i < line.size(); ++i) {
		const QChar ch = line.at(i);
		if (single) {
			if (ch == QLatin1Char('\'')) {
				if (i + 1 < line.size() && line.at(i + 1) == QLatin1Char('\''))
					++i;
				else
					single = false;
			}
			continue;
		}
		if (doubleQuote) {
			if (ch == QLatin1Char('\\'))
				++i;
			else if (ch == QLatin1Char('"'))
				doubleQuote = false;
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
		if (ch == QLatin1Char('#'))
			break;
		if (ch == QLatin1Char(':')
			&& (i + 1 >= line.size() || line.at(i + 1).isSpace()))
			return i;
	}
	return -1;
}

QString truncated(const QString &text, int maxChars = 72) {
	if (text.size() <= maxChars)
		return text;
	return text.left(maxChars - 1) + QStringLiteral("…");
}

int markerLength(QStringView value) {
	int n = 1;
	if (value.size() > 1 && (value.at(1) == QLatin1Char('+') || value.at(1) == QLatin1Char('-')))
		++n;
	return n;
}

int tagLength(QStringView value) {
	int n = 1;
	while (n < value.size() && !value.at(n).isSpace()
		&& value.at(n) != QLatin1Char(',') && value.at(n) != QLatin1Char(']'))
		++n;
	return n;
}

} // namespace

OutlineDocument parseOutline(const QString &text) {
	OutlineDocument document;
	const QStringList lines = text.split(QLatin1Char('\n'));
	QVector<Node> nodes;
	QVector<int> documentRoots;
	QVector<int> stack; // 活动容器节点，不含文档节点
	int currentDocument = -1;
	int blockParentIndent = -1;
	bool forceNewDocument = false;

	auto beginDocument = [&](int line) {
		Node doc;
		doc.isDocument = true;
		doc.line = line;
		doc.text = QStringLiteral("文档");
		nodes.append(doc);
		currentDocument = nodes.size() - 1;
		documentRoots.append(currentDocument);
		stack.clear();
		forceNewDocument = false;
	};

	for (int lineIndex = 0; lineIndex < lines.size(); ++lineIndex) {
		const QString &rawLine = lines.at(lineIndex);
		int indent = 0;
		while (indent < rawLine.size() && rawLine.at(indent) == QLatin1Char(' '))
			++indent;
		const QStringView trimmed = QStringView(rawLine).mid(indent).trimmed();
		if (trimmed.isEmpty())
			continue;

		if (blockParentIndent >= 0) {
			if (indent > blockParentIndent)
				continue;
			blockParentIndent = -1;
		}
		if (trimmed.startsWith(QLatin1Char('#')))
			continue;

		if (trimmed == QLatin1String("---") || trimmed.startsWith(QLatin1String("--- "))
			|| trimmed == QLatin1String("...")) {
			if (trimmed == QLatin1String("...")) {
				stack.clear();
				forceNewDocument = true;
				continue;
			}
			if (currentDocument < 0
				|| (nodes.at(currentDocument).isDocument && !nodes.at(currentDocument).children.isEmpty())
				|| forceNewDocument)
				beginDocument(lineIndex);
			else
				stack.clear();
			continue;
		}
		if (currentDocument < 0 || forceNewDocument) {
			if (forceNewDocument && currentDocument >= 0
				&& !nodes.at(currentDocument).children.isEmpty())
				beginDocument(lineIndex);
			else if (currentDocument < 0)
				beginDocument(lineIndex);
			else
				forceNewDocument = false;
		}

		const bool isSequenceLine = trimmed == QLatin1String("-")
			|| trimmed.startsWith(QLatin1String("- "));
		// 允许零缩进序列挂在 `key:` 下面：只在这种情况下保留同缩进的空值键。
		while (!stack.isEmpty()) {
			const Node &top = nodes.at(stack.last());
			if (top.isDocument)
				break;
			if (top.indent < indent)
				break;
			if (isSequenceLine && top.indent == indent && !top.isSequence
				&& top.emptyValue && top.children.isEmpty())
				break;
			stack.removeLast();
		}
		const int parent = stack.isEmpty() ? currentDocument : stack.last();
		const int depth = stack.size();

		if (isSequenceLine) {
			int contentStart = 1;
			while (contentStart < trimmed.size() && trimmed.at(contentStart).isSpace())
				++contentStart;
			const QStringView content = trimmed.mid(contentStart).trimmed();
			Node item;
			item.parent = parent;
			item.line = lineIndex;
			item.indent = indent;
			item.isSequence = true;
			item.emptyValue = content.isEmpty();
			item.text = content.isEmpty() ? QStringLiteral("-")
				: QStringLiteral("- ") + truncated(content.toString());
			nodes.append(item);
			const int itemIndex = nodes.size() - 1;
			nodes[parent].children.append(itemIndex);
			if (!content.isEmpty()) {
				const int colon = findKeyColon(content);
				if (colon > 0) {
					const int keyStartInContent = 0;
					const QString key = content.left(colon).trimmed().toString();
					KeySpan span;
					span.line = lineIndex;
					span.column = indent + contentStart + keyStartInContent;
					span.length = colon;
					span.depth = depth;
					document.keys.append(span);
					Q_UNUSED(key);
					int valuePos = colon + 1;
					while (valuePos < content.size() && content.at(valuePos).isSpace())
						++valuePos;
					const QStringView value = content.mid(valuePos).trimmed();
					if (!value.isEmpty()) {
						const int valueColumn = indent + contentStart + valuePos;
						if (value.at(0) == QLatin1Char('!')) {
							MarkSpan tag;
							tag.line = lineIndex;
							tag.column = valueColumn;
							tag.length = tagLength(value);
							document.tags.append(tag);
						}
						if (value.at(0) == QLatin1Char('|') || value.at(0) == QLatin1Char('>')) {
							MarkSpan marker;
							marker.line = lineIndex;
							marker.column = valueColumn;
							marker.length = markerLength(value);
							document.blockMarkers.append(marker);
							blockParentIndent = indent;
						}
					}
				}
			}
			stack.append(itemIndex);
			continue;
		}

		const int colon = findKeyColon(trimmed);
		if (colon <= 0)
			continue;
		const QString key = trimmed.left(colon).trimmed().toString();
		if (key.isEmpty())
			continue;
		int valuePos = colon + 1;
		while (valuePos < trimmed.size() && trimmed.at(valuePos).isSpace())
			++valuePos;
		const QStringView value = trimmed.mid(valuePos).trimmed();

		Node node;
		node.parent = parent;
		node.line = lineIndex;
		node.indent = indent;
		node.key = key;
		node.text = key + QLatin1Char(':');
		node.emptyValue = value.isEmpty();
		nodes.append(node);
		const int nodeIndex = nodes.size() - 1;
		nodes[parent].children.append(nodeIndex);

		KeySpan span;
		span.line = lineIndex;
		span.column = indent;
		span.length = colon;
		span.depth = depth;
		document.keys.append(span);

		if (!value.isEmpty()) {
			const int valueColumn = indent + valuePos;
			if (value.at(0) == QLatin1Char('!')) {
				MarkSpan tag;
				tag.line = lineIndex;
				tag.column = valueColumn;
				tag.length = tagLength(value);
				document.tags.append(tag);
			}
			if (value.at(0) == QLatin1Char('|') || value.at(0) == QLatin1Char('>')) {
				MarkSpan marker;
				marker.line = lineIndex;
				marker.column = valueColumn;
				marker.length = markerLength(value);
				document.blockMarkers.append(marker);
				blockParentIndent = indent;
			}
		}
		if (value.isEmpty())
			stack.append(nodeIndex);
	}

	// 转换：叶子映射键不进大纲；有子项的键保留（即使子项全是叶子被剪掉），
	// 序列项保留，文档只在有可见子项时保留。
	int visibleDocuments = 0;
	QVector<outline::Entry> rootEntries;
	const std::function<QVector<outline::Entry>(int)> buildChildren =
		[&](int nodeIndex) -> QVector<outline::Entry> {
		QVector<outline::Entry> entries;
		for (int childIndex : nodes.at(nodeIndex).children) {
			const Node &child = nodes.at(childIndex);
			if (!child.isSequence && !child.isDocument && child.children.isEmpty())
				continue;
			outline::Entry entry;
			entry.line = child.line;
			entry.kind = child.isSequence ? QStringLiteral("yaml-seq")
				: (child.isDocument ? QStringLiteral("yaml-doc") : QStringLiteral("yaml-key"));
			entry.name = child.isSequence ? QString() : child.key;
			entry.text = child.text;
			entry.tooltip = lines.value(child.line).trimmed();
			if (child.isSequence)
				++document.sequenceCount;
			else if (!child.isDocument)
				++document.keyCount;
			entry.children = buildChildren(childIndex);
			entries.append(entry);
		}
		return entries;
	};

	struct VisibleRoot {
		int line = 0;
		QVector<outline::Entry> children;
	};
	QVector<VisibleRoot> visibleRoots;
	for (int rootIndex : documentRoots) {
		QVector<outline::Entry> children = buildChildren(rootIndex);
		if (children.isEmpty())
			continue;
		VisibleRoot root;
		root.line = nodes.at(rootIndex).line;
		root.children = children;
		visibleRoots.append(root);
	}
	visibleDocuments = visibleRoots.size();
	// 单文档不额外包一层「文档 1」，顶层键直接作为大纲根项；只有多文档才按文档分组。
	if (visibleRoots.size() == 1) {
		rootEntries = visibleRoots.first().children;
	} else {
		for (int i = 0; i < visibleRoots.size(); ++i) {
			outline::Entry entry;
			entry.line = visibleRoots.at(i).line;
			entry.kind = QStringLiteral("yaml-doc");
			entry.name = QString();
			entry.text = QStringLiteral("文档 %1").arg(i + 1);
			entry.children = visibleRoots.at(i).children;
			rootEntries.append(entry);
		}
	}
	document.documentCount = visibleDocuments;
	document.entries = rootEntries;
	if (rootEntries.isEmpty())
		document.notes << QStringLiteral("未识别到容器键");
	return document;
}

} // namespace svedit::yaml

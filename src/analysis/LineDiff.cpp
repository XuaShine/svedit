#include "analysis/LineDiff.h"

#include <QHash>
#include <QStringList>

#include <algorithm>
#include <cstdint>
#include <vector>

namespace svedit::analysis {
namespace {

constexpr qint64 kMaxCells = 8'000'000;

/// 比较用的归一化：忽略空白时抹掉行内所有空白字符（缩进、对齐、行尾多余空格都算相等）。
QString squeezed(const QString &line) {
	QString out;
	out.reserve(line.size());
	for (const QChar ch : line) {
		if (!ch.isSpace())
			out.append(ch);
	}
	return out;
}

struct CommentScan {
	QStringList code;     ///< 每行去掉注释后的代码
	QStringList comments; ///< 每行被去掉的注释文字（含注释符号）
};

/// 词法级去注释：识别行注释与块注释，字符串里的注释符号不算。
/// 行数与 QString::split('\n') 一致（每个换行都结束一行，末尾再补一行）。
CommentScan stripComments(const QString &text, CommentStyle style) {
	CommentScan out;
	const bool blockComments = style == CommentStyle::Slash || style == CommentStyle::FileList;
	const bool slashLine = blockComments;
	const bool hashLine = style == CommentStyle::Hash || style == CommentStyle::Tcl
		|| style == CommentStyle::FileList;
	// Shell / Python 的 '…' 也是字符串；Python 另有 '''…''' / """…"""。
	const bool singleQuotes = style == CommentStyle::Hash;
	QString code;
	QString comment;
	QChar quote(0);        ///< 0 = 不在字符串里
	bool inLineComment = false;
	bool inBlock = false;
	bool lineHasCode = false; ///< 当前行到此为止是否出现过非空白字符
	QChar previous(0);        ///< 正常态里的前一个字符
	auto push = [&] {
		out.code << code;
		out.comments << comment;
		code.clear();
		comment.clear();
		inLineComment = false;
		lineHasCode = false;
		previous = QChar(0);
	};
	const int size = text.size();
	for (int i = 0; i < size;) {
		const QChar ch = text.at(i);
		const QChar next = i + 1 < size ? text.at(i + 1) : QChar(0);
		if (inBlock) {
			if (ch == QLatin1Char('*') && next == QLatin1Char('/')) {
				comment += QStringLiteral("*/");
				inBlock = false;
				i += 2;
				continue;
			}
			if (ch == QLatin1Char('\n')) {
				push();
				++i;
				continue;
			}
			comment += ch;
			++i;
			continue;
		}
		if (inLineComment) {
			if (ch == QLatin1Char('\n')) {
				push();
				++i;
				continue;
			}
			comment += ch;
			++i;
			continue;
		}
		if (quote != QChar(0)) {
			// 字符串可以跨行（shell 的双引号串、Python 的三引号串靠引号个数的奇偶进出）。
			code += ch;
			if (ch == QLatin1Char('\\') && i + 1 < size) {
				code += next;
				i += 2;
				if (next == QLatin1Char('\n'))
					push();
				continue;
			}
			++i;
			if (ch == quote)
				quote = QChar(0);
			else if (ch == QLatin1Char('\n'))
				push();
			continue;
		}
		if (ch == QLatin1Char('"') || (singleQuotes && ch == QLatin1Char('\''))) {
			code += ch;
			quote = ch;
			lineHasCode = true;
			previous = ch;
			++i;
			continue;
		}
		if (slashLine && ch == QLatin1Char('/') && next == QLatin1Char('/')) {
			comment += QStringLiteral("//");
			inLineComment = true;
			i += 2;
			continue;
		}
		if (blockComments && ch == QLatin1Char('/') && next == QLatin1Char('*')) {
			comment += QStringLiteral("/*");
			inBlock = true;
			i += 2;
			continue;
		}
		if (hashLine && ch == QLatin1Char('#')) {
			// Shell / Python / YAML：行首或空白之后的 # 才是注释（${#a}、a#b 都不算）；
			// Tcl / 文件列表：只有行首（Tcl 另加分号之后）才算。
			bool startsComment = !lineHasCode;
			if (style == CommentStyle::Hash)
				startsComment = startsComment || previous.isSpace();
			else if (style == CommentStyle::Tcl)
				startsComment = startsComment || previous == QLatin1Char(';');
			if (startsComment) {
				comment += ch;
				inLineComment = true;
				++i;
				continue;
			}
		}
		code += ch;
		if (ch == QLatin1Char('\n'))
			push();
		else if (!ch.isSpace())
			lineHasCode = true;
		previous = ch;
		++i;
	}
	push();
	return out;
}

/// 两段行序列的区间 DP LCS（只用于小范围；调用方保证乘积不超过 kMaxCells）。
bool lcsDpRange(const QVector<int> &leftIds, const QVector<int> &rightIds,
	int leftStart, int leftEnd, int rightStart, int rightEnd,
	QVector<bool> &leftMatched, QVector<bool> &rightMatched) {
	const int n = leftEnd - leftStart;
	const int m = rightEnd - rightStart;
	if (n <= 0 || m <= 0)
		return true;
	std::vector<std::vector<uint16_t>> dp(static_cast<size_t>(n) + 1,
		std::vector<uint16_t>(static_cast<size_t>(m) + 1, 0));
	for (int i = n - 1; i >= 0; --i) {
		for (int j = m - 1; j >= 0; --j) {
			dp[static_cast<size_t>(i)][static_cast<size_t>(j)] =
				leftIds.at(leftStart + i) == rightIds.at(rightStart + j)
					? static_cast<uint16_t>(dp[static_cast<size_t>(i) + 1]
						[static_cast<size_t>(j) + 1] + 1)
					: std::max(dp[static_cast<size_t>(i) + 1][static_cast<size_t>(j)],
						dp[static_cast<size_t>(i)][static_cast<size_t>(j) + 1]);
		}
	}
	int i = 0;
	int j = 0;
	while (i < n && j < m) {
		if (leftIds.at(leftStart + i) == rightIds.at(rightStart + j)) {
			leftMatched[leftStart + i] = true;
			rightMatched[rightStart + j] = true;
			++i;
			++j;
		} else if (dp[static_cast<size_t>(i) + 1][static_cast<size_t>(j)]
			>= dp[static_cast<size_t>(i)][static_cast<size_t>(j) + 1]) {
			++i;
		} else {
			++j;
		}
	}
	return true;
}

/// 大文件不直接放弃对齐：先剪掉公共前后缀，再用唯一行锚点做 patience diff，
/// 缺口足够小时退回 DP。这样中间插入几十行不会把后半篇全部判成不同。
bool patienceLcs(const QVector<int> &leftIds, const QVector<int> &rightIds,
	int leftStart, int leftEnd, int rightStart, int rightEnd,
	QVector<bool> &leftMatched, QVector<bool> &rightMatched) {
	while (leftStart < leftEnd && rightStart < rightEnd
		&& leftIds.at(leftStart) == rightIds.at(rightStart)) {
		leftMatched[leftStart++] = true;
		rightMatched[rightStart++] = true;
	}
	while (leftEnd > leftStart && rightEnd > rightStart
		&& leftIds.at(leftEnd - 1) == rightIds.at(rightEnd - 1)) {
		--leftEnd;
		--rightEnd;
		leftMatched[leftEnd] = true;
		rightMatched[rightEnd] = true;
	}
	if (leftStart >= leftEnd || rightStart >= rightEnd)
		return true;
	const qint64 cells = static_cast<qint64>(leftEnd - leftStart)
		* static_cast<qint64>(rightEnd - rightStart);
	if (cells <= kMaxCells)
		return lcsDpRange(leftIds, rightIds, leftStart, leftEnd,
			rightStart, rightEnd, leftMatched, rightMatched);

	// 区间内两侧各只出现一次的行作为锚点，按左序取右序的 LIS。
	QHash<int, QPair<int, int>> leftSeen;
	QHash<int, QPair<int, int>> rightSeen;
	for (int i = leftStart; i < leftEnd; ++i) {
		auto &entry = leftSeen[leftIds.at(i)];
		++entry.first;
		entry.second = i;
	}
	for (int j = rightStart; j < rightEnd; ++j) {
		auto &entry = rightSeen[rightIds.at(j)];
		++entry.first;
		entry.second = j;
	}
	QVector<QPair<int, int>> anchors;
	anchors.reserve(std::min(leftSeen.size(), rightSeen.size()));
	for (auto it = leftSeen.constBegin(); it != leftSeen.constEnd(); ++it) {
		if (it.value().first != 1)
			continue;
		const auto right = rightSeen.constFind(it.key());
		if (right == rightSeen.constEnd() || right.value().first != 1)
			continue;
		anchors.append({it.value().second, right.value().second});
	}
	if (anchors.isEmpty())
		return false;
	std::sort(anchors.begin(), anchors.end());

	QVector<int> tailB;
	QVector<int> tailIndex;
	QVector<int> parent(anchors.size(), -1);
	for (int i = 0; i < anchors.size(); ++i) {
		const int b = anchors.at(i).second;
		const auto posIt = std::lower_bound(tailB.begin(), tailB.end(), b);
		const int pos = static_cast<int>(posIt - tailB.begin());
		if (pos == tailB.size()) {
			tailB.append(b);
			tailIndex.append(i);
		} else {
			tailB[pos] = b;
			tailIndex[pos] = i;
		}
		parent[i] = pos > 0 ? tailIndex.at(pos - 1) : -1;
	}
	QVector<int> chain;
	for (int at = tailIndex.last(); at >= 0; at = parent.at(at))
		chain.append(at);
	std::reverse(chain.begin(), chain.end());

	int previousLeft = leftStart;
	int previousRight = rightStart;
	for (int index : chain) {
		const QPair<int, int> anchor = anchors.at(index);
		if (!patienceLcs(leftIds, rightIds, previousLeft, anchor.first,
			previousRight, anchor.second, leftMatched, rightMatched))
			return false;
		leftMatched[anchor.first] = true;
		rightMatched[anchor.second] = true;
		previousLeft = anchor.first + 1;
		previousRight = anchor.second + 1;
	}
	return patienceLcs(leftIds, rightIds, previousLeft, leftEnd,
		previousRight, rightEnd, leftMatched, rightMatched);
}

/// 两段行序列的最长公共子序列：返回每个位置是否与对侧配对。
/// 小范围用 DP；乘积超过 kMaxCells 时走 patience 锚点，完全找不到锚点才返回 false。
bool longestCommonSubsequence(const QVector<int> &leftIds, const QVector<int> &rightIds,
	QVector<bool> &leftMatched, QVector<bool> &rightMatched) {
	const int n = leftIds.size();
	const int m = rightIds.size();
	leftMatched.fill(false, n);
	rightMatched.fill(false, m);
	if (n == 0 || m == 0)
		return true;
	const bool matched = patienceLcs(leftIds, rightIds, 0, n, 0, m,
		leftMatched, rightMatched);
	if (!matched) {
		leftMatched.fill(false, n);
		rightMatched.fill(false, m);
	}
	return matched;
}

/// 差异块内两侧被跳过的注释行互相对齐：文字相同的注释不算差异，
/// 其余记为「已忽略的注释差异」。
void matchSkippedComments(const QVector<QString> &leftRaw, int leftStart, int leftEnd,
	const QVector<bool> &leftSkipped, QVector<bool> &leftIgnored,
	const QVector<QString> &rightRaw, int rightStart, int rightEnd,
	const QVector<bool> &rightSkipped, QVector<bool> &rightIgnored) {
	QHash<QString, int> intern;
	auto internId = [&](const QString &text) {
		auto it = intern.find(text);
		if (it == intern.end()) {
			const int id = int(intern.size());
			it = intern.insert(text, id);
		}
		return it.value();
	};
	QVector<int> leftIndexes;
	QVector<int> leftIds;
	QVector<int> rightIndexes;
	QVector<int> rightIds;
	for (int i = leftStart; i < leftEnd; ++i) {
		if (leftSkipped.at(i)) {
			leftIndexes.append(i);
			leftIds.append(internId(leftRaw.at(i)));
		}
	}
	for (int j = rightStart; j < rightEnd; ++j) {
		if (rightSkipped.at(j)) {
			rightIndexes.append(j);
			rightIds.append(internId(rightRaw.at(j)));
		}
	}
	QVector<bool> leftMatched;
	QVector<bool> rightMatched;
	longestCommonSubsequence(leftIds, rightIds, leftMatched, rightMatched);
	for (int k = 0; k < leftIndexes.size(); ++k) {
		if (!leftMatched.at(k))
			leftIgnored[leftIndexes.at(k)] = true;
	}
	for (int k = 0; k < rightIndexes.size(); ++k) {
		if (!rightMatched.at(k))
			rightIgnored[rightIndexes.at(k)] = true;
	}
}

} // namespace

LineDiffResult diffLines(const QString &leftText, const QString &rightText,
	const DiffOptions &options) {
	const QStringList leftLines = leftText.split(QLatin1Char('\n'));
	const QStringList rightLines = rightText.split(QLatin1Char('\n'));
	const int n = leftLines.size();
	const int m = rightLines.size();

	LineDiffResult result;
	result.left.fill(DiffLineKind::Unchanged, n);
	result.right.fill(DiffLineKind::Unchanged, m);
	result.leftSkipped.fill(false, n);
	result.rightSkipped.fill(false, m);
	result.leftIgnored.fill(false, n);
	result.rightIgnored.fill(false, m);

	const bool wantsComments = options.commentMode != CommentMode::Keep
		&& options.commentStyle != CommentStyle::None;
	CommentScan leftScan;
	CommentScan rightScan;
	if (wantsComments) {
		leftScan = stripComments(leftText, options.commentStyle);
		rightScan = stripComments(rightText, options.commentStyle);
	}
	// 扫描出的行数必须与切分一致，否则当作没有注释信息（只按原文比较）。
	const bool leftScanned = !leftScan.code.isEmpty() && leftScan.code.size() == n;
	const bool rightScanned = !rightScan.code.isEmpty() && rightScan.code.size() == m;

	// 每行两个文本：key 是参与比较的（归一化 + 按模式去注释），raw 是归一化后的原文，
	// 用来对齐被跳过的注释行。
	QVector<QString> leftKey(n);
	QVector<QString> rightKey(m);
	QVector<QString> leftRaw(n);
	QVector<QString> rightRaw(m);
	// 注释模式作用域内的纯空白行（既没有代码也没有注释）：可与对侧没配上的注释行配对。
	QVector<bool> leftBlank;
	QVector<bool> rightBlank;
	leftBlank.fill(false, n);
	rightBlank.fill(false, m);
	for (int i = 0; i < n; ++i)
		leftRaw[i] = options.ignoreWhitespace ? squeezed(leftLines.at(i)) : leftLines.at(i);
	for (int j = 0; j < m; ++j)
		rightRaw[j] = options.ignoreWhitespace ? squeezed(rightLines.at(j)) : rightLines.at(j);

	auto prepareSide = [&](const QStringList &lines, bool scanned, const CommentScan &scan,
		const QVector<QString> &raw, QVector<QString> &keys, QVector<bool> &skipped,
		QVector<bool> &blank) {
		int headerEnd = lines.size();
		if (scanned && options.commentMode == CommentMode::HeaderOnly) {
			// 文件头 = 第一段代码之前的全部行。
			for (int i = 0; i < lines.size(); ++i) {
				if (!squeezed(scan.code.at(i)).isEmpty()) {
					headerEnd = i;
					break;
				}
			}
		}
		for (int i = 0; i < lines.size(); ++i) {
			const bool inScope = scanned
				&& (options.commentMode == CommentMode::All
					|| (options.commentMode == CommentMode::HeaderOnly && i < headerEnd));
			if (!inScope) {
				keys[i] = raw.at(i);
				continue;
			}
			const bool noCode = squeezed(scan.code.at(i)).isEmpty();
			if (noCode && !scan.comments.at(i).isEmpty())
				skipped[i] = true; // 整行都是注释：不参与行比较
			else
				keys[i] = options.ignoreWhitespace ? squeezed(scan.code.at(i)) : scan.code.at(i);
			blank[i] = noCode && scan.comments.at(i).isEmpty();
		}
	};
	prepareSide(leftLines, leftScanned, leftScan, leftRaw, leftKey, result.leftSkipped, leftBlank);
	prepareSide(rightLines, rightScanned, rightScan, rightRaw, rightKey, result.rightSkipped, rightBlank);

	// 参与比较的行 intern 成整数后做 LCS。
	QHash<QString, int> intern;
	auto internId = [&](const QString &text) {
		auto it = intern.find(text);
		if (it == intern.end()) {
			const int id = int(intern.size());
			it = intern.insert(text, id);
		}
		return it.value();
	};
	QVector<int> leftKept;
	QVector<int> leftIds;
	QVector<int> rightKept;
	QVector<int> rightIds;
	for (int i = 0; i < n; ++i) {
		if (!result.leftSkipped.at(i)) {
			leftKept.append(i);
			leftIds.append(internId(leftKey.at(i)));
		}
	}
	for (int j = 0; j < m; ++j) {
		if (!result.rightSkipped.at(j)) {
			rightKept.append(j);
			rightIds.append(internId(rightKey.at(j)));
		}
	}
	QVector<bool> leftMatched;
	QVector<bool> rightMatched;
	if (!longestCommonSubsequence(leftIds, rightIds, leftMatched, rightMatched)) {
		// 文件过大：只按同位置比较。
		const int common = std::min(leftKept.size(), rightKept.size());
		for (int k = 0; k < common; ++k) {
			if (leftIds.at(k) != rightIds.at(k)) {
				result.left[leftKept.at(k)] = DiffLineKind::LeftOnly;
				result.right[rightKept.at(k)] = DiffLineKind::RightOnly;
			}
		}
		for (int k = common; k < leftKept.size(); ++k)
			result.left[leftKept.at(k)] = DiffLineKind::LeftOnly;
		for (int k = common; k < rightKept.size(); ++k)
			result.right[rightKept.at(k)] = DiffLineKind::RightOnly;
		result.limited = true;
	} else {
		for (int k = 0; k < leftKept.size(); ++k) {
			if (!leftMatched.at(k))
				result.left[leftKept.at(k)] = DiffLineKind::LeftOnly;
		}
		for (int k = 0; k < rightKept.size(); ++k) {
			if (!rightMatched.at(k))
				result.right[rightKept.at(k)] = DiffLineKind::RightOnly;
		}
	}

	// 相邻两对配对行之间的全部行是一个差异块：含真实改动 → 普通块；
	// 只含被注释模式忽略的差异 → ignored 块（参与滚动对齐，不计入处数）。
	const auto inGap = [](const QVector<DiffLineKind> &kinds, const QVector<bool> &skipped, int line) {
		return skipped.at(line) || kinds.at(line) != DiffLineKind::Unchanged;
	};
	// 忽略注释时「这里空了一行」与「这里多了一行注释」是同一件事：把差异块里的纯空白行与
	// 对侧没配上的注释行按出现顺序配对，两边都只标「已忽略」，不算差异，也不计入处数。
	// 空白行与空白行、空白行与代码行仍照常算差异。
	const bool pairBlanks = wantsComments && leftScanned && rightScanned;
	const auto pairBlanksWithComments = [&](int leftStart, int leftEnd, int rightStart, int rightEnd) {
		QVector<int> leftComments;
		QVector<int> leftBlanks;
		QVector<int> rightComments;
		QVector<int> rightBlanks;
		for (int i = leftStart; i < leftEnd; ++i) {
			if (result.leftSkipped.at(i) && result.leftIgnored.at(i))
				leftComments.append(i);
			else if (leftBlank.at(i) && !result.leftSkipped.at(i))
				leftBlanks.append(i);
		}
		for (int j = rightStart; j < rightEnd; ++j) {
			if (result.rightSkipped.at(j) && result.rightIgnored.at(j))
				rightComments.append(j);
			else if (rightBlank.at(j) && !result.rightSkipped.at(j))
				rightBlanks.append(j);
		}
		// 两侧各自的空白行只会出现在一个方向里，不会被重复配对。
		const int leftPairs = std::min(leftBlanks.size(), rightComments.size());
		for (int k = 0; k < leftPairs; ++k) {
			const int line = leftBlanks.at(k);
			result.leftSkipped[line] = true;
			result.leftIgnored[line] = true;
			result.left[line] = DiffLineKind::Unchanged;
		}
		const int rightPairs = std::min(rightBlanks.size(), leftComments.size());
		for (int k = 0; k < rightPairs; ++k) {
			const int line = rightBlanks.at(k);
			result.rightSkipped[line] = true;
			result.rightIgnored[line] = true;
			result.right[line] = DiffLineKind::Unchanged;
		}
	};
	int leftLine = 0;
	int rightLine = 0;
	while (true) {
		const int leftGapStart = leftLine;
		const int rightGapStart = rightLine;
		while (leftLine < n && inGap(result.left, result.leftSkipped, leftLine))
			++leftLine;
		while (rightLine < m && inGap(result.right, result.rightSkipped, rightLine))
			++rightLine;
		if (leftLine > leftGapStart || rightLine > rightGapStart) {
			matchSkippedComments(leftRaw, leftGapStart, leftLine, result.leftSkipped, result.leftIgnored,
				rightRaw, rightGapStart, rightLine, result.rightSkipped, result.rightIgnored);
			if (pairBlanks)
				pairBlanksWithComments(leftGapStart, leftLine, rightGapStart, rightLine);
			// 配对之后才算「有没有真实改动」：被配对的空白行此时已经算作跳过的行。
			bool hasChange = false;
			for (int i = leftGapStart; i < leftLine; ++i)
				hasChange = hasChange || !result.leftSkipped.at(i);
			for (int j = rightGapStart; j < rightLine; ++j)
				hasChange = hasChange || !result.rightSkipped.at(j);
			bool hasIgnored = false;
			for (int i = leftGapStart; i < leftLine && !hasIgnored; ++i)
				hasIgnored = result.leftIgnored.at(i);
			for (int j = rightGapStart; j < rightLine && !hasIgnored; ++j)
				hasIgnored = result.rightIgnored.at(j);
			if (hasChange || hasIgnored) {
				DiffHunk hunk;
				hunk.leftStart = leftGapStart;
				hunk.leftCount = leftLine - leftGapStart;
				hunk.rightStart = rightGapStart;
				hunk.rightCount = rightLine - rightGapStart;
				hunk.ignored = !hasChange;
				result.hunks.append(hunk);
			}
		}
		if (leftLine >= n || rightLine >= m)
			break;
		// 配对的未变更行：代码相同、只是行内注释不同 → 已忽略的注释差异。
		if (leftScanned && rightScanned && options.commentMode == CommentMode::All
			&& squeezed(leftScan.comments.at(leftLine)) != squeezed(rightScan.comments.at(rightLine))) {
			result.leftIgnored[leftLine] = true;
			result.rightIgnored[rightLine] = true;
		}
		++leftLine;
		++rightLine;
	}

	for (int i = 0; i < n; ++i) {
		if (!result.leftSkipped.at(i) && result.left.at(i) != DiffLineKind::Unchanged)
			++result.leftOnly;
		if (result.leftIgnored.at(i))
			++result.ignoredLines;
	}
	for (int j = 0; j < m; ++j) {
		if (!result.rightSkipped.at(j) && result.right.at(j) != DiffLineKind::Unchanged)
			++result.rightOnly;
		if (result.rightIgnored.at(j))
			++result.ignoredLines;
	}
	return result;
}

} // namespace svedit::analysis

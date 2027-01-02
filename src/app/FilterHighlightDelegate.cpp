#include "app/FilterHighlightDelegate.h"
#include "app/Theme.h"

#include <QApplication>
#include <QFontMetrics>
#include <QPainter>
#include <QPointF>
#include <QRect>
#include <QStyle>
#include <QStyleOptionViewItem>

#include <algorithm>

namespace svedit {

QVector<FilterMatchSpan> filterMatchSpans(const QString &text, const QString &needle) {
	QVector<FilterMatchSpan> spans;
	if (needle.isEmpty() || text.isEmpty() || needle.size() > text.size())
		return spans;
	const int step = std::max(1, static_cast<int>(needle.size()));
	for (int from = 0; from <= text.size() - step;) {
		const int at = text.indexOf(needle, from, Qt::CaseInsensitive);
		if (at < 0)
			break;
		spans.append({at, static_cast<int>(needle.size())});
		from = at + step;
	}
	return spans;
}

QColor filterMatchColor() {
	return currentTheme().editor.keyword;
}

bool filterNeedleHasPath(const QString &needle) {
	return needle.contains(QLatin1Char('/')) || needle.contains(QLatin1Char('\\'));
}

bool filterMatchesFileRow(const QString &displayName, const QString &path, const QString &needle) {
	if (needle.isEmpty())
		return true;
	if (!filterNeedleHasPath(needle))
		return displayName.contains(needle, Qt::CaseInsensitive);
	// 显式写了路径：正反斜杠都当分隔符，按整条路径命中。
	QString wanted = needle;
	wanted.replace(QLatin1Char('\\'), QLatin1Char('/'));
	QString candidate = path;
	candidate.replace(QLatin1Char('\\'), QLatin1Char('/'));
	return candidate.contains(wanted, Qt::CaseInsensitive);
}

void paintFilterHighlightedText(QPainter *painter, const QStyleOptionViewItem &opt,
	const QRect &textRect, const QString &text, const QString &needle) {
	const QRect rect = textRect;
	if (!painter || rect.isEmpty() || text.isEmpty())
		return;
	const QFont normalFont = opt.font;
	const QFontMetrics normalMetrics(normalFont);
	const QVector<FilterMatchSpan> spans = filterMatchSpans(text, needle);
	const bool selected = opt.state & QStyle::State_Selected;
	const QColor normalColor = opt.palette.color(
		selected ? QPalette::HighlightedText : QPalette::Text);
	const QColor matchColor = selected ? normalColor : filterMatchColor();

	QFont boldFont(normalFont);
	boldFont.setBold(true);
	const QFontMetrics boldMetrics(boldFont);

	const bool iconTop = opt.decorationPosition == QStyleOptionViewItem::Top;
	// 单行/图标网格：逐字宽度按是否命中选粗体，用来折行。
	const auto charWidth = [&](QChar ch) {
		return normalMetrics.horizontalAdvance(ch);
	};
	const auto isMatchedAt = [&spans](int index) {
		for (const FilterMatchSpan &span : spans) {
			if (index >= span.start && index < span.start + span.length)
				return true;
			if (span.start > index)
				break;
		}
		return false;
	};

	if (!iconTop) {
		// 与默认委托同口径的单行右省略；先按正常字重省略，命中段加粗后可能略宽，
		// 由下面的裁切保证不压到行界。
		const QString shown = normalMetrics.horizontalAdvance(text) > rect.width()
			? normalMetrics.elidedText(text, opt.textElideMode, rect.width()) : text;
		const QVector<FilterMatchSpan> shownSpans = filterMatchSpans(shown, needle);
		int x = rect.left();
		if (opt.displayAlignment & Qt::AlignRight)
			x = rect.right() - normalMetrics.horizontalAdvance(shown) - 1;
		else if (opt.displayAlignment & Qt::AlignHCenter)
			x = rect.center().x() - normalMetrics.horizontalAdvance(shown) / 2;
		const int y = rect.top() + (rect.height() - normalMetrics.height()) / 2
			+ normalMetrics.ascent();

		painter->save();
		painter->setClipRect(rect);
		auto drawChunk = [&](int start, int length, bool matched) {
			if (length <= 0)
				return;
			const QString chunk = shown.mid(start, length);
			painter->setFont(matched ? boldFont : normalFont);
			painter->setPen(matched ? matchColor : normalColor);
			painter->drawText(QPoint(x, y), chunk);
			x += (matched ? boldMetrics : normalMetrics).horizontalAdvance(chunk);
		};
		int cursor = 0;
		for (const FilterMatchSpan &span : shownSpans) {
			drawChunk(cursor, span.start - cursor, false);
			drawChunk(span.start, span.length, true);
			cursor = span.start + span.length;
		}
		drawChunk(cursor, shown.size() - cursor, false);
		painter->restore();
		return;
	}

	// 图标网格（装饰在上）：名字居中显示在图标下方，超宽时按字折行。
	// 这里不能沿用单行右省略：网格项里名字通常需要多行/居中。
	QVector<QPair<int, int>> lines; // (start, length) in text (UTF-16)
	int pos = 0;
	while (pos < text.size()) {
		while (pos < text.size() && text.at(pos).isSpace())
			++pos;
		if (pos >= text.size())
			break;
		int end = pos;
		int width = 0;
		int lastBreak = -1;
		while (end < text.size()) {
			const QChar ch = text.at(end);
			const bool matched = isMatchedAt(end);
			const int cw = matched ? boldMetrics.horizontalAdvance(ch) : charWidth(ch);
			if (width + cw > rect.width() && end > pos)
				break;
			width += cw;
			if (ch.isSpace() || ch == QLatin1Char('_') || ch == QLatin1Char('-')
				|| ch == QLatin1Char('.'))
				lastBreak = end + 1;
			++end;
		}
		if (end < text.size() && lastBreak > pos)
			end = lastBreak;
		int trimmed = end;
		while (trimmed > pos && text.at(trimmed - 1).isSpace())
			--trimmed;
		if (trimmed > pos)
			lines.append({ pos, trimmed - pos });
		pos = end;
	}
	if (lines.isEmpty())
		return;
	const int lineHeight = normalMetrics.height();
	const int totalHeight = lineHeight * lines.size();
	// 与 Qt 默认图标视图一致：文字区里垂直居中，整体水平居中。
	int y = rect.top() + std::max(0, (rect.height() - totalHeight) / 2);
	painter->save();
	painter->setClipRect(rect);
	for (const QPair<int, int> &range : lines) {
		const int start = range.first;
		const int end = start + range.second;
		int width = 0;
		for (int i = start; i < end; ++i) {
			width += isMatchedAt(i) ? boldMetrics.horizontalAdvance(text.at(i))
				: charWidth(text.at(i));
		}
		int x = rect.left() + std::max(0, (rect.width() - width) / 2);
		const int baseline = y + normalMetrics.ascent();
		int i = start;
		while (i < end) {
			bool matched = isMatchedAt(i);
			int j = i + 1;
			while (j < end && isMatchedAt(j) == matched)
				++j;
			const QString chunk = text.mid(i, j - i);
			painter->setFont(matched ? boldFont : normalFont);
			painter->setPen(matched ? matchColor : normalColor);
			painter->drawText(QPoint(x, baseline), chunk);
			x += (matched ? boldMetrics : normalMetrics).horizontalAdvance(chunk);
			i = j;
		}
		y += lineHeight;
	}
	painter->restore();
}

FilterHighlightDelegate::FilterHighlightDelegate(QObject *parent)
	: QStyledItemDelegate(parent) {
}

void FilterHighlightDelegate::setNeedle(const QString &needle) {
	m_needle = needle;
}

void FilterHighlightDelegate::setTailElideColumn(int column) {
	m_tailElideColumn = column;
}

void FilterHighlightDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option,
	const QModelIndex &index) const {
	if (m_needle.isEmpty()) {
		QStyledItemDelegate::paint(painter, option, index);
		return;
	}
	QStyleOptionViewItem opt(option);
	initStyleOption(&opt, index);
	if (index.column() == m_tailElideColumn)
		opt.textElideMode = Qt::ElideLeft;
	const QString text = opt.text;
	const QWidget *widget = opt.widget;
	QStyle *style = widget ? widget->style() : QApplication::style();
	// 文字区要在清空 opt.text 之前算：图标网格下样式按文本存在与否给文字区。
	const QRect textRect = style->subElementRect(QStyle::SE_ItemViewItemText, &opt, widget);
	// 先按空文本走一遍默认绘制：行底色、图标、焦点框一次画好，文字由分段绘制接手。
	opt.text.clear();
	style->drawControl(QStyle::CE_ItemViewItem, &opt, painter, widget);
	if (!text.isEmpty())
		paintFilterHighlightedText(painter, opt, textRect, text, m_needle);
}

} // namespace svedit
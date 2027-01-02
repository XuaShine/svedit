// 筛选命中高亮：各面板的筛选框把关键字打进结果里，命中的子串加粗并换成主题关键字色。
// 只高亮命中的子串，不改行底色、不新增配色；过滤框为空时与默认绘制完全一致。
#pragma once

#include <QColor>
#include <QRect>
#include <QString>
#include <QStyledItemDelegate>
#include <QVector>

class QPainter;
class QStyleOptionViewItem;

namespace svedit {

struct FilterMatchSpan {
	int start = 0;   ///< UTF-16 下标
	int length = 0;
};

/// 按 needle 把 text 切成命中段（不区分大小写、不重叠、从左到右依次推进）。
QVector<FilterMatchSpan> filterMatchSpans(const QString &text, const QString &needle);

/// 文件类行的过滤口径（项目层次「文件」视图 / UVM 文件模式 / 文件树共用）：
/// needle 不含路径分隔符时只匹配行上显示的文件名（含后缀），目录路径不参与；
/// 含 '/' 或 '\' 时按整条路径匹配——`code/top` 这种写法就是显式指定了 code 这层目录。
bool filterNeedleHasPath(const QString &needle);
bool filterMatchesFileRow(const QString &displayName, const QString &path, const QString &needle);

/// 命中段的强调色：当前主题的关键字色；主题切换后下一次绘制即跟随。
QColor filterMatchColor();

/// 在 textRect 里把 text 按命中段绘制：命中段加粗 + 强调色。
/// 选中行改用高亮文字色（强调色压在选区底上不可读），字重仍加粗。
/// 传入的 textRect 必须在 opt.text 被清空之前用样式算好（图标网格的文字区依赖非空文本）。
void paintFilterHighlightedText(QPainter *painter, const QStyleOptionViewItem &opt,
	const QRect &textRect, const QString &text, const QString &needle);

/// 树/列表通用委托：needle 非空时走「默认底色/图标 + 分段文字」；空串走默认实现。
class FilterHighlightDelegate : public QStyledItemDelegate {
	Q_OBJECT

public:
	explicit FilterHighlightDelegate(QObject *parent = nullptr);
	void setNeedle(const QString &needle);
	QString needle() const { return m_needle; }
	/// 指定列文本过长时从左侧省略（保留尾部，如文件名/行号）；默认 -1 = 跟随视图右省略。
	void setTailElideColumn(int column);
	int tailElideColumn() const { return m_tailElideColumn; }

	void paint(QPainter *painter, const QStyleOptionViewItem &option,
		const QModelIndex &index) const override;

private:
	QString m_needle;
	int m_tailElideColumn = -1;
};

} // namespace svedit
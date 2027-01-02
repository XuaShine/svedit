// YAML 轻量结构扫描：供大纲与按键层级高亮共用。
// 只按行缩进、引号/块标量状态识别键与序列项，不是完整 YAML AST。
#pragma once

#include "outline/OutlineModel.h"

#include <QString>
#include <QStringList>
#include <QVector>

namespace svedit::yaml {

/// 一个映射键在原文中的位置与层级（column/length 为 QString 字符口径，depth 0 起）。
struct KeySpan {
	int line = 0;
	int column = 0;
	int length = 0;
	int depth = 0;
};

/// 标签（!tag）或块标量标记（| / >）的短区间。
struct MarkSpan {
	int line = 0;
	int column = 0;
	int length = 0;
};

struct OutlineDocument {
	QVector<outline::Entry> entries;
	QVector<KeySpan> keys;
	QVector<MarkSpan> tags;
	QVector<MarkSpan> blockMarkers;
	int documentCount = 0;
	int keyCount = 0;      ///< 大纲里显示的容器键数量（叶子标量键不显示）
	int sequenceCount = 0; ///< 大纲里显示的序列项数量
	QStringList notes;
};

/// 生成 YAML 大纲：只列有子项的容器键；同时返回所有键/标签/块标量标记区间。
OutlineDocument parseOutline(const QString &text);

} // namespace svedit::yaml

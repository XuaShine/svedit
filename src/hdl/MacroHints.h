// `define 行上方的宏值提示：按字符列记录要画的骨架与值，绘制交给编辑器。
// 只处理单行、对象式、至少引用一个其它宏且能求值的定义。
#pragma once

#include "hdl/MacroEval.h"
#include "hdl/Preprocessor.h"

#include <QString>
#include <QVector>

namespace svedit::hdl {

struct MacroValueHintRef {
	int column = 0; ///< 引用宏名首字母在行内的列（不含反引号）
	int length = 0; ///< 引用宏名长度
	QString value;  ///< 该宏的十进制值
};

struct MacroValueHint {
	int line = -1;
	QString name;
	int nameColumn = 0; ///< define 宏名首字母列
	int nameLength = 0;
	int bodyColumn = 0; ///< 宏体首列（名字后的第一个非空白）
	int bodyEndColumn = 0; ///< 宏体结束列（不含行尾注释）
	QString lineText;   ///< 原始行文本（用于取骨架字符）
	QString value;      ///< 最终值的十进制文本
	QVector<MacroValueHintRef> refs;
};

/// 生成当前文件的宏值提示；lines 为空表示不按条件编译过滤（全部启用）。
QVector<MacroValueHint> buildMacroValueHints(const QString &text,
	const QVector<ConditionalLine> &lines, const MacroResolver &resolve);

} // namespace svedit::hdl

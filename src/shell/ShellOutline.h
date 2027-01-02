// Shell 轻量大纲：函数、顶层变量、source/. 引用；不把 if/for/case 控制流铺成树。
#pragma once

#include "outline/OutlineModel.h"

#include <QString>
#include <QStringList>
#include <QVector>

namespace svedit::shell {

struct OutlineDocument {
	QVector<outline::Entry> entries;
	int functionCount = 0;
	int variableCount = 0;
	int sourceCount = 0;
	QStringList notes;
};

OutlineDocument parseOutline(const QString &text);

} // namespace svedit::shell

// 标准 UVM 任务/函数/宏的中文说明表（悬停提示用）。
// 只放标准库公开 API/常用宏；用户自定义方法不在此列，回退到源码注释。
#pragma once

#include <QString>
#include <QVector>

namespace svedit::uvm {

struct DocEntry {
	QString name;        ///< 方法/任务/宏名（宏不带反引号）
	QString owner;       ///< 所属类/作用域；宏或通用名可为空
	QString kind;        ///< function / task / macro
	QString summary;     ///< 功能一句话
	QString returnNote;  ///< 返回值/边界含义；无返回值时为空
	QString description; ///< 详细说明（可含换行）
};

/// 按名字查说明：优先 owner+name 精确匹配，其次任意 owner 的 name 匹配。
/// kind 非空时只接受相同 kind。
const DocEntry *findDoc(const QString &name, const QString &owner = QString(),
	const QString &kind = QString());

const QVector<DocEntry> &docs();

} // namespace svedit::uvm

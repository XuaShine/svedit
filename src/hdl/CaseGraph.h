// case 分支扫描与状态机推导：给右键「跳转到分支」与状态跳转图共用。
// 只做语法级识别（case 头、分支标签、state_n 赋值/三元/if-else），不做求值。
#pragma once

#include <QString>
#include <QStringList>
#include <QPair>
#include <QVector>

namespace svedit::hdl {

struct CaseItem {
	QString label;        ///< 冒号前原文（行内标签整体）
	QStringList labels;   ///< 顶层逗号拆开的标签；default 为 "default"
	int line = 0;         ///< 标签首行（0 基）
	int column = 0;       ///< 标签首字符（0 基字符列）
	int colonColumn = -1; ///< 冒号位置（字符列）
	int endLine = 0;      ///< 本分支最后一行（含）；0 基
	bool isDefault = false;
};

struct CaseBlock {
	QString selector;   ///< case(...) 括号内原文（已去首尾空白）
	int headerLine = 0; ///< case 关键字所在行（0 基）
	int headerColumn = 0;
	int endLine = 0;    ///< endcase 所在行（0 基）
	QVector<CaseItem> items;
};

/// 行号 0 基。line 落在 case 头或 case 体内时返回最内层 case。
bool findCaseAt(const QString &text, int line, CaseBlock *block);

struct StateNode {
	QString name;
	int line = 0;
	QString tag; ///< "default" / "其他状态" / 空
	QString value; ///< 参数/枚举值（尽量转十进制短串）；未找到为空
	bool explicitItem = false;
};

struct StateEdge {
	int from = -1;
	int to = -1;
	QString condition; ///< 源码条件原文；无条件为空
	int line = 0;      ///< 赋值所在行（0 基）
};

struct StateGraph {
	QString selector;
	int headerLine = 0;
	QString signal; ///< 被赋值的 next-state 变量
	QVector<StateNode> nodes;
	QVector<StateEdge> edges;
};

/// 从 text 的 line（0 基）处最内层 case 推导状态跳转图。
bool buildStateGraph(const QString &text, int line, StateGraph *graph);

/// 自动扫描文件里可推导状态转移的 case，供大纲「状态机」分类列条目。
/// 只收选择子为简单标识符/位选、且赋值目标是状态样式信号（含 state / NEXT_ / N_ 等）的
/// 状态机；组合赋值 case（如只算一个输出表达式）不计入。按 headerLine 源码顺序返回。
struct StateMachineInfo {
	QString selector;             ///< case 选择子（如 MAIN_STATE / MBSEQ_CTU[3:0]）
	QString signal;               ///< case 内被赋值的次态信号
	int headerLine = 0;           ///< case 头行（0 基）
	int endLine = 0;              ///< endcase 行
	int stateCount = 0;           ///< 推导出的状态节点数
	int edgeCount = 0;            ///< 推导出的转移数（含条件合并前）
	int currentStateLine = -1;    ///< 当前态信号（selector 基名）被赋值的行；-1 未找到
	QVector<QPair<QString, int>> branches; ///< 分支标签、标签所在行（0 基），按源码顺序
};
QVector<StateMachineInfo> detectStateMachines(const QString &text);

} // namespace svedit::hdl

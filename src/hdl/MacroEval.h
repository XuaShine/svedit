// `define 宏体的整型常量表达式求值（悬停“计算值”用）：只处理对象式宏，
// 引用其它 `NAME 时经 resolver 递归展开。不模拟 Verilog 按使用上下文的位宽
// 截断/扩展（宏本身没有固定位宽），也不展开函数式宏、拼接、字符串与参数。
#pragma once

#include <QString>

#include <functional>

namespace svedit::hdl {

struct MacroBody {
	QString value;           ///< 宏体原文（续行已拼接）
	bool functionLike = false;
};

/// name → 宏体；查不到返回 false。同名多份定义由调用方按 F3 同一口径选一条。
using MacroResolver = std::function<bool(const QString &name, MacroBody *body)>;

struct MacroEvalResult {
	enum class Status {
		Ok,
		Unevaluable,   ///< 字符串/参数/拼接等非常量整数表达式：悬停静默，不给提示
		UnknownMacro,  ///< 引用了查不到的宏（unknownName）
		Cycle,         ///< 宏引用成环（unknownName 是环上遇到的名字）
		TooDeep,       ///< 展开层数超过上限
		TooLarge,      ///< 数值或中间结果超过 128 位
		DivideByZero,
	};
	Status status = Status::Unevaluable;
	unsigned __int128 value = 0;
	bool isSigned = false;
	QString unknownName; ///< UnknownMacro / Cycle 时的宏名

	bool ok() const { return status == Status::Ok; }
};

/// 求值宏体中的整型常量表达式：十进制/带位宽字面量、算术/位运算/移位/比较/逻辑、
/// 三元、括号、`$clog2` 与 `宏引用。无法求值时返回非 Ok 状态而不是猜一个数。
/// subjectName 是 body 所属宏名，先压进展开栈，让自引用/成环能当场发现。
MacroEvalResult evaluateMacroValue(const QString &body, const MacroResolver &resolve,
	const QString &subjectName = QString(), int maxDepth = 24);

/// 成功值的显示文本：十进制，非负时附“（0x…）”。
QString formatMacroValue(const MacroEvalResult &result);

} // namespace svedit::hdl

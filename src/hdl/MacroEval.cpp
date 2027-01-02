#include "hdl/MacroEval.h"

#include "editor/NumberLiteral.h"

#include <QStringList>
#include <QVector>

namespace svedit::hdl {

namespace {

using U128 = unsigned __int128;
constexpr U128 kU128Max = ~static_cast<U128>(0);

struct Value {
	U128 bits = 0;
	bool isSigned = false;
};

bool isNegative(const Value &value) {
	return value.isSigned && (value.bits >> 127) != 0;
}

bool isIdentChar(QChar ch) {
	return ch.isLetterOrNumber() || ch == QLatin1Char('_') || ch == QLatin1Char('$');
}

enum class TokenKind {
	End,
	Number,
	Macro,
	Ident,
	Punct,
};

struct Token {
	TokenKind kind = TokenKind::End;
	QString text;
	num::NumberInfo number;
};

/// 数字扫描：十进制/带下划线，以及 [width]'[s]b|o|d|h 字面量。
/// 不认识的字符（引号、{ }、裸标识符）让整段视为不可求值，而不是截断后半段硬算。
bool lex(const QString &text, QVector<Token> *tokens) {
	static const char *const puncts[] = {"<<<", ">>>", "===", "!==", "~^", "^~", "**",
		"==", "!=", "<=", ">=", "&&", "||", "<<", ">>", "+", "-", "*", "/", "%",
		"!", "~", "&", "|", "^", "?", ":", "(", ")", "<", ">"};
	const int n = text.size();
	int i = 0;
	while (i < n) {
		const QChar ch = text.at(i);
		if (ch.isSpace()) {
			++i;
			continue;
		}
		// 行尾/块注释：宏体常把说明写在值后面。
		if (ch == QLatin1Char('/') && i + 1 < n && text.at(i + 1) == QLatin1Char('/'))
			break;
		if (ch == QLatin1Char('/') && i + 1 < n && text.at(i + 1) == QLatin1Char('*')) {
			const int close = text.indexOf(QLatin1String("*/"), i + 2);
			if (close < 0)
				return false;
			i = close + 2;
			continue;
		}
		if (ch == QLatin1Char('`')) {
			int j = i + 1;
			while (j < n && isIdentChar(text.at(j)))
				++j;
			if (j == i + 1)
				return false; // `" 字符串化等
			Token token;
			token.kind = TokenKind::Macro;
			token.text = text.mid(i + 1, j - i - 1);
			tokens->append(token);
			i = j;
			continue;
		}
		if (ch.isDigit() || ch == QLatin1Char('\'')) {
			int j = i;
			if (text.at(j) == QLatin1Char('\'')) {
				++j;
				if (j < n && (text.at(j) == QLatin1Char('s') || text.at(j) == QLatin1Char('S')))
					++j;
			} else {
				while (j < n && (text.at(j).isDigit() || text.at(j) == QLatin1Char('_')))
					++j;
				if (j < n && text.at(j) == QLatin1Char('\'')) {
					++j;
					if (j < n
						&& (text.at(j) == QLatin1Char('s') || text.at(j) == QLatin1Char('S')))
						++j;
				}
			}
			if (j < n) {
				const QChar base = text.at(j).toLower();
				if (base == QLatin1Char('h') || base == QLatin1Char('o')
					|| base == QLatin1Char('b') || base == QLatin1Char('d')) {
					++j;
					while (j < n && (text.at(j).isLetterOrNumber()
							|| text.at(j) == QLatin1Char('_') || text.at(j) == QLatin1Char('?')))
						++j;
				}
			}
			Token token;
			token.kind = TokenKind::Number;
			token.text = text.mid(i, j - i);
			token.number = num::parseVerilogNumber(token.text);
			if (!token.number.valid)
				return false;
			tokens->append(token);
			i = j;
			continue;
		}
		if (ch.isLetter() || ch == QLatin1Char('_') || ch == QLatin1Char('$')) {
			int j = i;
			while (j < n && isIdentChar(text.at(j)))
				++j;
			Token token;
			token.kind = TokenKind::Ident;
			token.text = text.mid(i, j - i);
			tokens->append(token);
			i = j;
			continue;
		}
		bool matched = false;
		for (const char *punct : puncts) {
			const QString candidate = QLatin1String(punct);
			if (text.mid(i, candidate.size()) == candidate) {
				Token token;
				token.kind = TokenKind::Punct;
				token.text = candidate;
				tokens->append(token);
				i += candidate.size();
				matched = true;
				break;
			}
		}
		if (!matched)
			return false;
	}
	Token end;
	end.kind = TokenKind::End;
	tokens->append(end);
	return true;
}

int binaryPrecedence(const QString &op) {
	if (op == QLatin1String("||"))
		return 1;
	if (op == QLatin1String("&&"))
		return 2;
	if (op == QLatin1String("|"))
		return 3;
	if (op == QLatin1String("^") || op == QLatin1String("~^") || op == QLatin1String("^~"))
		return 4;
	if (op == QLatin1String("&"))
		return 5;
	if (op == QLatin1String("==") || op == QLatin1String("!=")
		|| op == QLatin1String("===") || op == QLatin1String("!=="))
		return 6;
	if (op == QLatin1String("<") || op == QLatin1String("<=") || op == QLatin1String(">")
		|| op == QLatin1String(">="))
		return 7;
	if (op == QLatin1String("<<") || op == QLatin1String(">>") || op == QLatin1String("<<<")
		|| op == QLatin1String(">>>"))
		return 8;
	if (op == QLatin1String("+") || op == QLatin1String("-"))
		return 9;
	if (op == QLatin1String("*") || op == QLatin1String("/") || op == QLatin1String("%"))
		return 10;
	if (op == QLatin1String("**"))
		return 11;
	return 0;
}

class Parser {
public:
	Parser(const QVector<Token> &tokens, const MacroResolver &resolve, QStringList &stack,
		int depth)
		: m_tokens(tokens)
		, m_resolve(resolve)
		, m_stack(stack)
		, m_depth(depth)
	{
	}

	bool run(Value *out) {
		if (!parseTernary(out))
			return false;
		if (peek().kind != TokenKind::End)
			return fail(MacroEvalResult::Status::Unevaluable);
		return true;
	}

	MacroEvalResult::Status status() const { return m_status; }
	QString unknownName() const { return m_unknownName; }

private:
	const Token &peek() const { return m_tokens.at(m_pos); }

	bool atPunct(const char *text) const {
		const Token &token = peek();
		return token.kind == TokenKind::Punct && token.text == QLatin1String(text);
	}

	bool expectPunct(const char *text) {
		if (!atPunct(text))
			return fail(MacroEvalResult::Status::Unevaluable);
		++m_pos;
		return true;
	}

	bool fail(MacroEvalResult::Status status) {
		if (m_status == MacroEvalResult::Status::Ok)
			m_status = status;
		return false;
	}

	bool parseTernary(Value *out) {
		Value condition;
		if (!parseBinary(1, &condition))
			return false;
		if (!atPunct("?")) {
			*out = condition;
			return true;
		}
		++m_pos;
		Value whenTrue;
		if (!parseTernary(&whenTrue))
			return false;
		if (!expectPunct(":"))
			return false;
		Value whenFalse;
		if (!parseTernary(&whenFalse))
			return false;
		out->bits = condition.bits != 0 ? whenTrue.bits : whenFalse.bits;
		out->isSigned = whenTrue.isSigned && whenFalse.isSigned;
		return true;
	}

	bool parseBinary(int minPrecedence, Value *out) {
		Value left;
		if (!parseUnary(&left))
			return false;
		while (true) {
			const Token &token = peek();
			if (token.kind != TokenKind::Punct)
				break;
			const int precedence = binaryPrecedence(token.text);
			if (precedence == 0 || precedence < minPrecedence)
				break;
			const QString op = token.text;
			++m_pos;
			const bool rightAssociative = op == QLatin1String("**");
			Value right;
			if (!parseBinary(rightAssociative ? precedence : precedence + 1, &right))
				return false;
			if (!applyBinary(op, left, right, &left))
				return false;
		}
		*out = left;
		return true;
	}

	bool parseUnary(Value *out) {
		const Token &token = peek();
		if (token.kind == TokenKind::Punct
			&& (token.text == QLatin1String("+") || token.text == QLatin1String("-")
				|| token.text == QLatin1String("~") || token.text == QLatin1String("!"))) {
			const QString op = token.text;
			++m_pos;
			Value operand;
			if (!parseUnary(&operand))
				return false;
			if (op == QLatin1String("+")) {
				*out = operand;
			} else if (op == QLatin1String("-")) {
				out->bits = static_cast<U128>(0) - operand.bits;
				out->isSigned = operand.isSigned;
			} else if (op == QLatin1String("~")) {
				out->bits = ~operand.bits;
				out->isSigned = operand.isSigned;
			} else {
				out->bits = operand.bits == 0 ? 1 : 0;
				out->isSigned = false;
			}
			return true;
		}
		return parsePrimary(out);
	}

	bool parsePrimary(Value *out) {
		const Token &token = peek();
		if (token.kind == TokenKind::Number) {
			++m_pos;
			const num::NumberInfo &info = token.number;
			if (info.hasUnknown)
				return fail(MacroEvalResult::Status::Unevaluable);
			if (info.tooLarge)
				return fail(MacroEvalResult::Status::TooLarge);
			U128 bits = info.value;
			// Verilog：无位宽的十进制常量是有符号的，带进制的无符号（除非写了 's）。
			const bool plainDecimal = !token.text.contains(QLatin1Char('\''));
			const bool isSigned = info.signedLiteral || plainDecimal;
			if (info.width > 128) {
				// 显式位宽超过 128：宏值没有可信的截断口径，宁可不显示。
				return fail(MacroEvalResult::Status::Unevaluable);
			}
			if (info.width > 0 && info.width < 128) {
				const U128 mask = (static_cast<U128>(1) << info.width) - 1;
				bits &= mask;
				if (isSigned && ((bits >> (info.width - 1)) & 1))
					bits |= ~mask;
			}
			out->bits = bits;
			out->isSigned = isSigned;
			return true;
		}
		if (token.kind == TokenKind::Macro) {
			const QString name = token.text;
			++m_pos;
			return expandMacro(name, out);
		}
		if (token.kind == TokenKind::Ident) {
			if (token.text.compare(QLatin1String("$clog2"), Qt::CaseInsensitive) != 0)
				return fail(MacroEvalResult::Status::Unevaluable);
			++m_pos;
			if (!expectPunct("("))
				return false;
			Value argument;
			if (!parseTernary(&argument))
				return false;
			if (!expectPunct(")"))
				return false;
			// ceil(log2(n))：n<=1 为 0，其余对 n-1 取位宽。负数按 128 位补码的位宽算。
			U128 shifted = argument.bits > 1 ? argument.bits - 1 : 0;
			U128 result = 0;
			while (shifted > 0) {
				++result;
				shifted >>= 1;
			}
			out->bits = result;
			out->isSigned = false;
			return true;
		}
		if (token.kind == TokenKind::Punct && token.text == QLatin1String("(")) {
			++m_pos;
			Value inner;
			if (!parseTernary(&inner))
				return false;
			if (!expectPunct(")"))
				return false;
			*out = inner;
			return true;
		}
		return fail(MacroEvalResult::Status::Unevaluable);
	}

	bool expandMacro(const QString &name, Value *out) {
		if (m_depth <= 0)
			return fail(MacroEvalResult::Status::TooDeep);
		if (m_stack.contains(name)) {
			m_status = MacroEvalResult::Status::Cycle;
			m_unknownName = name;
			return false;
		}
		MacroBody body;
		if (!m_resolve || !m_resolve(name, &body)) {
			m_status = MacroEvalResult::Status::UnknownMacro;
			m_unknownName = name;
			return false;
		}
		if (body.functionLike || body.value.trimmed().isEmpty())
			return fail(MacroEvalResult::Status::Unevaluable);
		QVector<Token> tokens;
		if (!lex(body.value, &tokens))
			return fail(MacroEvalResult::Status::Unevaluable);
		m_stack.append(name);
		Parser nested(tokens, m_resolve, m_stack, m_depth - 1);
		Value value;
		const bool ok = nested.run(&value);
		m_stack.removeLast();
		if (!ok) {
			m_status = nested.m_status;
			m_unknownName = nested.m_unknownName;
			return false;
		}
		*out = value;
		return true;
	}

	bool applyBinary(const QString &op, const Value &left, const Value &right, Value *out) {
		const bool bothSigned = left.isSigned && right.isSigned;
		if (op == QLatin1String("+")) {
			out->bits = left.bits + right.bits;
			out->isSigned = bothSigned;
			return true;
		}
		if (op == QLatin1String("-")) {
			out->bits = left.bits - right.bits;
			out->isSigned = bothSigned;
			return true;
		}
		if (op == QLatin1String("*")) {
			out->bits = left.bits * right.bits;
			out->isSigned = bothSigned;
			return true;
		}
		if (op == QLatin1String("/") || op == QLatin1String("%")) {
			if (right.bits == 0)
				return fail(MacroEvalResult::Status::DivideByZero);
			// 有符号除法按补码转幅度再除，避免 __int128 最小值 / -1 的未定义行为。
			U128 dividend = left.bits;
			U128 divisor = right.bits;
			bool negative = false;
			if (bothSigned) {
				const bool leftNegative = isNegative(left);
				const bool rightNegative = isNegative(right);
				if (leftNegative)
					dividend = ~dividend + 1;
				if (rightNegative)
					divisor = ~divisor + 1;
				negative = leftNegative != rightNegative;
			}
			if (op == QLatin1String("/")) {
				const U128 quotient = dividend / divisor;
				out->bits = negative ? ~quotient + 1 : quotient;
			} else {
				const U128 remainder = dividend % divisor;
				out->bits = (bothSigned && isNegative(left)) ? ~remainder + 1 : remainder;
			}
			out->isSigned = bothSigned;
			return true;
		}
		if (op == QLatin1String("**")) {
			if (isNegative(right) || right.bits > 128)
				return fail(MacroEvalResult::Status::TooLarge);
			U128 exponent = right.bits;
			U128 base = left.bits;
			U128 result = 1;
			bool overflow = false;
			while (exponent > 0) {
				if (exponent & 1) {
					if (base != 0 && result > kU128Max / base)
						overflow = true;
					result *= base;
				}
				exponent >>= 1;
				if (exponent > 0) {
					if (base != 0 && base > kU128Max / base)
						overflow = true;
					base *= base;
				}
			}
			if (overflow)
				return fail(MacroEvalResult::Status::TooLarge);
			out->bits = result;
			out->isSigned = bothSigned;
			return true;
		}
		if (op == QLatin1String("&") || op == QLatin1String("|") || op == QLatin1String("^")
			|| op == QLatin1String("~^") || op == QLatin1String("^~")) {
			if (op == QLatin1String("&"))
				out->bits = left.bits & right.bits;
			else if (op == QLatin1String("|"))
				out->bits = left.bits | right.bits;
			else if (op == QLatin1String("^"))
				out->bits = left.bits ^ right.bits;
			else
				out->bits = ~(left.bits ^ right.bits);
			out->isSigned = bothSigned;
			return true;
		}
		if (op == QLatin1String("&&") || op == QLatin1String("||")) {
			const bool result = op == QLatin1String("&&")
				? (left.bits != 0 && right.bits != 0)
				: (left.bits != 0 || right.bits != 0);
			out->bits = result ? 1 : 0;
			out->isSigned = false;
			return true;
		}
		if (op == QLatin1String("==") || op == QLatin1String("!=")
			|| op == QLatin1String("===") || op == QLatin1String("!==")) {
			const bool equal = left.bits == right.bits;
			const bool wantEqual = !op.startsWith(QLatin1Char('!'));
			out->bits = equal == wantEqual ? 1 : 0;
			out->isSigned = false;
			return true;
		}
		if (op == QLatin1String("<") || op == QLatin1String("<=") || op == QLatin1String(">")
			|| op == QLatin1String(">=")) {
			bool less = false;
			if (bothSigned)
				less = static_cast<__int128>(left.bits) < static_cast<__int128>(right.bits);
			else
				less = left.bits < right.bits;
			const bool equal = left.bits == right.bits;
			bool result = false;
			if (op == QLatin1String("<"))
				result = less;
			else if (op == QLatin1String("<="))
				result = less || equal;
			else if (op == QLatin1String(">"))
				result = !less && !equal;
			else
				result = !less;
			out->bits = result ? 1 : 0;
			out->isSigned = false;
			return true;
		}
		if (op == QLatin1String("<<") || op == QLatin1String(">>")
			|| op == QLatin1String("<<<") || op == QLatin1String(">>>")) {
			const U128 count = right.bits;
			if (op == QLatin1String("<<") || op == QLatin1String("<<<")) {
				out->bits = count >= 128 ? 0 : (left.bits << count);
			} else if (count >= 128) {
				out->bits = isNegative(left) ? kU128Max : 0;
			} else if (op == QLatin1String(">>>") && count > 0 && isNegative(left)) {
				out->bits = (left.bits >> count) | (kU128Max << (128 - count));
			} else {
				out->bits = count == 0 ? left.bits : (left.bits >> count);
			}
			out->isSigned = left.isSigned;
			return true;
		}
		return fail(MacroEvalResult::Status::Unevaluable);
	}

	const QVector<Token> &m_tokens;
	const MacroResolver &m_resolve;
	QStringList &m_stack;
	int m_depth = 0;
	int m_pos = 0;
	MacroEvalResult::Status m_status = MacroEvalResult::Status::Ok;
	QString m_unknownName;
};

} // namespace

MacroEvalResult evaluateMacroValue(const QString &body, const MacroResolver &resolve,
	const QString &subjectName, int maxDepth) {
	MacroEvalResult result;
	QVector<Token> tokens;
	if (!lex(body, &tokens) || tokens.size() <= 1)
		return result;
	QStringList stack;
	if (!subjectName.isEmpty())
		stack.append(subjectName);
	Parser parser(tokens, resolve, stack, maxDepth);
	Value value;
	if (!parser.run(&value)) {
		result.status = parser.status();
		result.unknownName = parser.unknownName();
		return result;
	}
	result.status = MacroEvalResult::Status::Ok;
	result.value = value.bits;
	result.isSigned = value.isSigned;
	return result;
}

QString formatMacroValue(const MacroEvalResult &result) {
	if (!result.ok())
		return QString();
	if (result.isSigned && (result.value >> 127) != 0)
		return QStringLiteral("-%1").arg(
			num::formatUnsigned(~result.value + 1, 10));
	if (result.value == 0)
		return QStringLiteral("0");
	return QStringLiteral("%1（0x%2）")
		.arg(num::formatUnsigned(result.value, 10),
			num::formatUnsigned(result.value, 16));
}

} // namespace svedit::hdl

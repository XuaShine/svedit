// `define 宏体常量表达式求值：链式引用、进制/位宽、优先级、三元与无法求值的边界。
#include "hdl/MacroEval.h"

#include <QHash>
#include <QtTest>

using namespace svedit::hdl;

namespace {

MacroBody body(const QString &value, bool functionLike = false) {
	MacroBody result;
	result.value = value;
	result.functionLike = functionLike;
	return result;
}

MacroResolver resolverFor(const QHash<QString, MacroBody> &table) {
	return [&table](const QString &name, MacroBody *out) {
		const auto it = table.constFind(name);
		if (it == table.constEnd())
			return false;
		*out = it.value();
		return true;
	};
}

QString formatted(const QString &value, const QHash<QString, MacroBody> &table,
	const QString &subject = QString()) {
	const MacroEvalResult result = evaluateMacroValue(value, resolverFor(table), subject);
	return result.ok() ? formatMacroValue(result) : QString();
}

MacroEvalResult::Status statusOf(const QString &value,
	const QHash<QString, MacroBody> &table) {
	return evaluateMacroValue(value, resolverFor(table)).status;
}

} // namespace

class TestMacroEval : public QObject {
	Q_OBJECT

private slots:
	void evaluatesChainedOffsetDefines() {
		QHash<QString, MacroBody> table;
		table.insert(QStringLiteral("START"), body(QStringLiteral("0")));
		table.insert(QStringLiteral("W"), body(QStringLiteral("15")));
		table.insert(QStringLiteral("END"), body(QStringLiteral("(`START + `W)")));
		table.insert(QStringLiteral("NEXT"), body(QStringLiteral("`END")));
		QCOMPARE(formatted(QStringLiteral("(`START + `W)"), table), QStringLiteral("15（0xF）"));
		QCOMPARE(formatted(QStringLiteral("`END"), table), QStringLiteral("15（0xF）"));
		QCOMPARE(formatted(QStringLiteral("`NEXT"), table), QStringLiteral("15（0xF）"));
	}

	void understandsVerilogLiterals() {
		QHash<QString, MacroBody> table;
		QCOMPARE(formatted(QStringLiteral("8'hFF"), table), QStringLiteral("255（0xFF）"));
		QCOMPARE(formatted(QStringLiteral("8'h1FF"), table), QStringLiteral("255（0xFF）"));
		QCOMPARE(formatted(QStringLiteral("128'h1"), table), QStringLiteral("1（0x1）"));
		QCOMPARE(formatted(QStringLiteral("8'shFF"), table), QStringLiteral("-1"));
		QCOMPARE(formatted(QStringLiteral("16'sd255"), table), QStringLiteral("255（0xFF）"));
		QCOMPARE(formatted(QStringLiteral("4'b1010"), table), QStringLiteral("10（0xA）"));
		QCOMPARE(formatted(QStringLiteral("'h1F"), table), QStringLiteral("31（0x1F）"));
		QCOMPARE(formatted(QStringLiteral("3_000_000"), table), QStringLiteral("3000000（0x2DC6C0）"));
		QCOMPARE(formatted(QStringLiteral("32'hFFFF_FFFF"), table),
			QStringLiteral("4294967295（0xFFFFFFFF）"));
	}

	void respectsPrecedenceAndParentheses() {
		QHash<QString, MacroBody> table;
		QCOMPARE(formatted(QStringLiteral("1 << 4 | 3"), table), QStringLiteral("19（0x13）"));
		QCOMPARE(formatted(QStringLiteral("3 + 4 * 2"), table), QStringLiteral("11（0xB）"));
		QCOMPARE(formatted(QStringLiteral("(3 + 2) * 2"), table), QStringLiteral("10（0xA）"));
		QCOMPARE(formatted(QStringLiteral("1 ? 2 : 3 + 4"), table), QStringLiteral("2（0x2）"));
	}

	void evaluatesComparisonsAndTernaries() {
		QHash<QString, MacroBody> table;
		QCOMPARE(formatted(QStringLiteral("(3 > 2) ? 10 : 20"), table), QStringLiteral("10（0xA）"));
		QCOMPARE(formatted(QStringLiteral("5 == 5 && 2 < 3"), table), QStringLiteral("1（0x1）"));
		QCOMPARE(formatted(QStringLiteral("~0 & 8'hFF"), table), QStringLiteral("255（0xFF）"));
	}

	void evaluatesClog2OfDefines() {
		QHash<QString, MacroBody> table;
		table.insert(QStringLiteral("DEPTH"), body(QStringLiteral("1025")));
		QCOMPARE(formatted(QStringLiteral("$clog2(1024)"), table), QStringLiteral("10（0xA）"));
		QCOMPARE(formatted(QStringLiteral("$clog2(1)"), table), QStringLiteral("0"));
		QCOMPARE(formatted(QStringLiteral("$clog2(`DEPTH)"), table), QStringLiteral("11（0xB）"));
	}

	void evaluatesHeaderStyleTernaryAndDivision() {
		QHash<QString, MacroBody> table;
		table.insert(QStringLiteral("CORENUM"), body(QStringLiteral("4")));
		table.insert(QStringLiteral("DATADW"), body(QStringLiteral("512")));
		table.insert(QStringLiteral("TAGDW"), body(QStringLiteral("8")));
		QCOMPARE(formatted(QStringLiteral("((`CORENUM > 1) ? $clog2(`CORENUM) : 1 )"),
			table), QStringLiteral("2（0x2）"));
		QCOMPARE(formatted(QStringLiteral("((`DATADW == 512) ? `TAGDW : `TAGDW)"), table),
			QStringLiteral("8（0x8）"));
		QCOMPARE(formatted(QStringLiteral("(`DATADW / 8)"), table), QStringLiteral("64（0x40）"));
	}

	void stripsTrailingComments() {
		QHash<QString, MacroBody> table;
		QCOMPARE(formatted(QStringLiteral("8 // byte width"), table), QStringLiteral("8（0x8）"));
		QCOMPARE(formatted(QStringLiteral("1 + 2 /* 三项 */"), table), QStringLiteral("3（0x3）"));
	}

	void unknownMacroReportsItsName() {
		QHash<QString, MacroBody> table;
		const MacroEvalResult result = evaluateMacroValue(QStringLiteral("`MISSING + 1"),
			resolverFor(table));
		QCOMPARE(int(result.status), int(MacroEvalResult::Status::UnknownMacro));
		QCOMPARE(result.unknownName, QStringLiteral("MISSING"));
	}

	void selfReferenceIsCycle() {
		QHash<QString, MacroBody> table;
		table.insert(QStringLiteral("A"), body(QStringLiteral("`A + 1")));
		const MacroEvalResult result = evaluateMacroValue(QStringLiteral("`A + 1"),
			resolverFor(table), QStringLiteral("A"));
		QCOMPARE(int(result.status), int(MacroEvalResult::Status::Cycle));
		QCOMPARE(result.unknownName, QStringLiteral("A"));
	}

	void mutualReferenceIsCycle() {
		QHash<QString, MacroBody> table;
		table.insert(QStringLiteral("A"), body(QStringLiteral("`B")));
		table.insert(QStringLiteral("B"), body(QStringLiteral("`A")));
		const MacroEvalResult result = evaluateMacroValue(QStringLiteral("`B"),
			resolverFor(table), QStringLiteral("A"));
		QCOMPARE(int(result.status), int(MacroEvalResult::Status::Cycle));
		QVERIFY(!result.unknownName.isEmpty());
	}

	void functionLikeMacroStaysQuiet() {
		QHash<QString, MacroBody> table;
		table.insert(QStringLiteral("ADD"),
			body(QStringLiteral("((a) + (b))"), true));
		QCOMPARE(int(statusOf(QStringLiteral("`ADD(1, 2)"), table)),
			int(MacroEvalResult::Status::Unevaluable));
	}

	void nonNumericBodiesStayQuiet() {
		QHash<QString, MacroBody> table;
		QCOMPARE(int(statusOf(QStringLiteral("module_name"), table)),
			int(MacroEvalResult::Status::Unevaluable));
		QCOMPARE(int(statusOf(QStringLiteral("\"text\""), table)),
			int(MacroEvalResult::Status::Unevaluable));
		QCOMPARE(int(statusOf(QStringLiteral("{1'b0, 1'b1}"), table)),
			int(MacroEvalResult::Status::Unevaluable));
		QCOMPARE(int(statusOf(QStringLiteral("8'hx"), table)),
			int(MacroEvalResult::Status::Unevaluable));
	}

	void reportsDivideByZero() {
		QHash<QString, MacroBody> table;
		QCOMPARE(int(statusOf(QStringLiteral("1 / 0"), table)),
			int(MacroEvalResult::Status::DivideByZero));
		QCOMPARE(int(statusOf(QStringLiteral("5 % 0"), table)),
			int(MacroEvalResult::Status::DivideByZero));
	}

	void reportsValuesTooLargeFor128Bits() {
		QHash<QString, MacroBody> table;
		QCOMPARE(int(statusOf(QStringLiteral("2 ** 200"), table)),
			int(MacroEvalResult::Status::TooLarge));
	}

	void signedDivisionTruncatesTowardZero() {
		QHash<QString, MacroBody> table;
		QCOMPARE(formatted(QStringLiteral("-7 / 2"), table), QStringLiteral("-3"));
		QCOMPARE(formatted(QStringLiteral("-7 % 2"), table), QStringLiteral("-1"));
	}
};

QTEST_MAIN(TestMacroEval)
#include "tst_macro_eval.moc"

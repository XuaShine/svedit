// `define 行上方的宏值提示：列、值、引用值与过滤条件。
#include "hdl/HdlSymbols.h"
#include "hdl/MacroHints.h"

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

const MacroValueHint *hintNamed(const QVector<MacroValueHint> &hints, const QString &name) {
	for (const MacroValueHint &hint : hints) {
		if (hint.name == name)
			return &hint;
	}
	return nullptr;
}

} // namespace

class TestMacroHints : public QObject {
	Q_OBJECT

private slots:
	void buildsHintsForReferencedExpressions() {
		const QString text = QStringLiteral(
			"`define A 3\n"
			"`define B 4\n"
			"`define SUM (`A + `B)\n"
			"`define NEXT `SUM\n"
			"`define STR \"x\"\n"
			"`define FN(x) ((x) + 1)\n");
		QHash<QString, MacroBody> table;
		table.insert(QStringLiteral("A"), body(QStringLiteral("3")));
		table.insert(QStringLiteral("B"), body(QStringLiteral("4")));
		table.insert(QStringLiteral("SUM"), body(QStringLiteral("(`A + `B)")));
		table.insert(QStringLiteral("NEXT"), body(QStringLiteral("`SUM")));
		table.insert(QStringLiteral("STR"), body(QStringLiteral("\"x\"")));
		table.insert(QStringLiteral("FN"), body(QStringLiteral("((x) + 1)"), true));

		const QVector<MacroValueHint> hints = buildMacroValueHints(text, {}, resolverFor(table));
		QCOMPARE(hints.size(), 2);
		const MacroValueHint *sum = hintNamed(hints, QStringLiteral("SUM"));
		QVERIFY(sum != nullptr);
		QCOMPARE(sum->line, 2);
		QCOMPARE(sum->value, QStringLiteral("7"));
		QCOMPARE(sum->lineText.mid(sum->nameColumn, sum->nameLength), QStringLiteral("SUM"));
		QCOMPARE(sum->lineText.mid(sum->bodyColumn, 1), QStringLiteral("("));
		QCOMPARE(sum->refs.size(), 2);
		QCOMPARE(sum->lineText.mid(sum->refs.at(0).column, sum->refs.at(0).length),
			QStringLiteral("A"));
		QCOMPARE(sum->refs.at(0).value, QStringLiteral("3"));
		QCOMPARE(sum->lineText.mid(sum->refs.at(1).column, sum->refs.at(1).length),
			QStringLiteral("B"));
		QCOMPARE(sum->refs.at(1).value, QStringLiteral("4"));

		const MacroValueHint *next = hintNamed(hints, QStringLiteral("NEXT"));
		QVERIFY(next != nullptr);
		QCOMPARE(next->value, QStringLiteral("7"));
		QCOMPARE(next->refs.size(), 1);
		QCOMPARE(next->lineText.mid(next->refs.at(0).column, next->refs.at(0).length),
			QStringLiteral("SUM"));
		QCOMPARE(next->refs.at(0).value, QStringLiteral("7"));
	}

	void skipsInactiveBranchInLiteralsAndMultiLine() {
		const QString text = QStringLiteral(
			"`define A 3\n"
			"`define INACTIVE (`A + 1)\n"
			"`define LITERAL 5\n"
			"`define MULTI (`A + \\\n"
			"  1)\n");
		QHash<QString, MacroBody> table;
		table.insert(QStringLiteral("A"), body(QStringLiteral("3")));
		table.insert(QStringLiteral("INACTIVE"), body(QStringLiteral("(`A + 1)")));
		table.insert(QStringLiteral("MULTI"), body(QStringLiteral("(`A + 1)")));
		QVector<ConditionalLine> lines(5);
		lines[1].kind = ConditionalLineKind::Inactive;
		const QVector<MacroValueHint> hints = buildMacroValueHints(text, lines,
			resolverFor(table));
		QVERIFY(hintNamed(hints, QStringLiteral("INACTIVE")) == nullptr);
		QVERIFY(hintNamed(hints, QStringLiteral("LITERAL")) == nullptr);
		QVERIFY(hintNamed(hints, QStringLiteral("MULTI")) == nullptr);
	}

	void stripsTrailingCommentFromSkeleton() {
		const QString text = QStringLiteral(
			"`define A 3\n"
			"`define B 4\n"
			"`define SUM (`A + `B) // note\n");
		QHash<QString, MacroBody> table;
		table.insert(QStringLiteral("A"), body(QStringLiteral("3")));
		table.insert(QStringLiteral("B"), body(QStringLiteral("4")));
		table.insert(QStringLiteral("SUM"), body(QStringLiteral("(`A + `B)")));
		const QVector<MacroValueHint> hints = buildMacroValueHints(text, {},
			resolverFor(table));
		const MacroValueHint *sum = hintNamed(hints, QStringLiteral("SUM"));
		QVERIFY(sum != nullptr);
		QVERIFY2(sum->bodyEndColumn < sum->lineText.indexOf(QStringLiteral("//")),
			qPrintable(QString::number(sum->bodyEndColumn)));
	}

	void unresolvedReferenceHidesHint() {
		const QString text = QStringLiteral(
			"`define A 3\n"
			"`define SUM (`A + `MISSING)\n");
		QHash<QString, MacroBody> table;
		table.insert(QStringLiteral("A"), body(QStringLiteral("3")));
		const QVector<MacroValueHint> hints = buildMacroValueHints(text, {},
			resolverFor(table));
		QVERIFY(hintNamed(hints, QStringLiteral("SUM")) == nullptr);
	}
};

QTEST_MAIN(TestMacroHints)
#include "tst_macro_hints.moc"

#include "shell/ShellOutline.h"

#include <QtTest>

using svedit::shell::OutlineDocument;
using svedit::shell::parseOutline;

class TestShellOutline : public QObject {
	Q_OBJECT

private slots:
	void functionsVariablesAndSources() {
		const QString text = QStringLiteral(
			"#!/usr/bin/env bash\n"
			"set -euo pipefail\n"
			"\n"
			"ROOT=\"$(cd \"$(dirname \"$0\")\" && pwd)\"\n"
			"BUILD_DIR=\"$ROOT/build\"\n"
			"source \"$ROOT/scripts/common.sh\"\n"
			". ./env.sh\n"
			"\n"
			"# 编译 RTL 仿真\n"
			"build() {\n"
			"  local jobs=\"${JOBS:-8}\"\n"
			"  echo \"$jobs\"\n"
			"}\n"
			"\n"
			"test_rtl() {\n"
			"  ./run_test.sh --regression smoke\n"
			"}\n"
			"\n"
			"function deploy {\n"
			"  rsync -av \"$BUILD_DIR/\" \"$REMOTE:/opt/svedit/\"\n"
			"}\n");
		const OutlineDocument doc = parseOutline(text);
		QCOMPARE(doc.functionCount, 3);
		QCOMPARE(doc.variableCount, 2);
		QCOMPARE(doc.sourceCount, 2);
		QCOMPARE(doc.entries.size(), 3);
		QCOMPARE(doc.entries.at(0).text, QStringLiteral("函数 (3)"));
		QCOMPARE(doc.entries.at(0).children.at(0).text, QStringLiteral("build()"));
		QCOMPARE(doc.entries.at(0).children.at(0).line, 9);
		QCOMPARE(doc.entries.at(0).children.at(1).text, QStringLiteral("test_rtl()"));
		QCOMPARE(doc.entries.at(0).children.at(2).text, QStringLiteral("deploy()"));
		QCOMPARE(doc.entries.at(1).text, QStringLiteral("变量 (2)"));
		QCOMPARE(doc.entries.at(1).children.at(0).text, QStringLiteral("ROOT"));
		QCOMPARE(doc.entries.at(1).children.at(1).text, QStringLiteral("BUILD_DIR"));
		QCOMPARE(doc.entries.at(2).text, QStringLiteral("引用 (2)"));
		QCOMPARE(doc.entries.at(2).children.at(0).text,
			QStringLiteral("source $ROOT/scripts/common.sh"));
		QCOMPARE(doc.entries.at(2).children.at(1).text, QStringLiteral(". ./env.sh"));
	}

	void commentsStringsAndHeredocsAreIgnored() {
		const QString text = QStringLiteral(
			"# fake() { function nope {}\n"
			"say() {\n"
			"  cat <<'EOF'\n"
			"fake_var=1\n"
			"}\n"
			"EOF\n"
			"  echo \"comment # not\"\n"
			"}\n"
			"declare -x TOP_VAR=1\n"
			"export EXPORTED=2\n");
		const OutlineDocument doc = parseOutline(text);
		QCOMPARE(doc.functionCount, 1);
		QCOMPARE(doc.entries.first().children.first().text, QStringLiteral("say()"));
		QCOMPARE(doc.variableCount, 2);
		const auto &vars = doc.entries.at(1).children;
		QCOMPARE(vars.at(0).text, QStringLiteral("TOP_VAR"));
		QCOMPARE(vars.at(1).text, QStringLiteral("EXPORTED"));
	}

	void emptyOrCommentsOnly() {
		const OutlineDocument doc = parseOutline(QStringLiteral("# nothing\n\n"));
		QVERIFY(doc.entries.isEmpty());
		QVERIFY(!doc.notes.isEmpty());
	}
};

QTEST_MAIN(TestShellOutline)
#include "tst_shell_outline.moc"

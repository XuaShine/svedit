// 警告文本定位：项目文件只索引一次，按 token 查路径/文件名，行为与原全量扫描一致。
#include "hierarchy/WarningLocator.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QtTest>

using svedit::hierarchy::WarningLocator;

namespace {

void writeFile(const QString &path, const QString &text = QStringLiteral("module m; endmodule\n"))
{
	QDir().mkpath(QFileInfo(path).absolutePath());
	QFile file(path);
	QVERIFY2(file.open(QIODevice::WriteOnly), qPrintable(path));
	file.write(text.toUtf8());
}

} // namespace

class TestWarningLocator : public QObject {
	Q_OBJECT

private slots:
	void resolvesPrefixedPathWithLine()
	{
		QTemporaryDir dir;
		QVERIFY(dir.isValid());
		const QString file = dir.filePath(QStringLiteral("top.sv"));
		writeFile(file);
		const WarningLocator locator({file});
		const WarningLocator::Location location =
			locator.resolve(file + QStringLiteral(":12：模块未找到"));
		QCOMPARE(location.file, file);
		QCOMPARE(location.line, 11);
	}

	void resolvesFullPathWithLine()
	{
		QTemporaryDir dir;
		QVERIFY(dir.isValid());
		const QString file = dir.filePath(QStringLiteral("top.sv"));
		writeFile(file);
		const WarningLocator locator({file});
		const WarningLocator::Location location =
			locator.resolve(QStringLiteral("找不到 %1:7").arg(file));
		QCOMPARE(location.file, file);
		QCOMPARE(location.line, 6);
	}

	void resolvesQuotedPathWithSpaces()
	{
		QTemporaryDir dir;
		QVERIFY(dir.isValid());
		const QString file = dir.filePath(QStringLiteral("a b/x.sv"));
		writeFile(file);
		const WarningLocator locator({file});
		const WarningLocator::Location location =
			locator.resolve(QStringLiteral("找不到 \"%1\"").arg(file));
		QCOMPARE(location.file, file);
		QCOMPARE(location.line, -1);
	}

	void resolvesPrefixedSpacedPathWithLine()
	{
		QTemporaryDir dir;
		QVERIFY(dir.isValid());
		const QString file = dir.filePath(QStringLiteral("a b/x.sv"));
		writeFile(file);
		const WarningLocator locator({file});
		const WarningLocator::Location location =
			locator.resolve(file + QStringLiteral(":3：说明"));
		QCOMPARE(location.file, file);
		QCOMPARE(location.line, 2);
	}

	void resolvesUniqueBasenameWithLine()
	{
		QTemporaryDir dir;
		QVERIFY(dir.isValid());
		const QString file = dir.filePath(QStringLiteral("defs.svh"));
		writeFile(file);
		const WarningLocator locator({file});
		const WarningLocator::Location location =
			locator.resolve(QStringLiteral("宏 WIDTH 在 defs.svh:12 中重复定义"));
		QCOMPARE(location.file, file);
		QCOMPARE(location.line, 11);
	}

	void matchesNameAfterSeparator()
	{
		QTemporaryDir dir;
		QVERIFY(dir.isValid());
		const QString file = dir.filePath(QStringLiteral("defs.svh"));
		writeFile(file);
		const WarningLocator locator({file});
		const WarningLocator::Location location =
			locator.resolve(QStringLiteral("-DX=defs.svh"));
		QCOMPARE(location.file, file);
	}

	void skipsAmbiguousBasename()
	{
		QTemporaryDir dir;
		QVERIFY(dir.isValid());
		const QString first = dir.filePath(QStringLiteral("a/dup.svh"));
		const QString second = dir.filePath(QStringLiteral("b/dup.svh"));
		writeFile(first);
		writeFile(second);
		const WarningLocator locator({first, second});
		const WarningLocator::Location location =
			locator.resolve(QStringLiteral("dup.svh 未找到"));
		QVERIFY(location.file.isEmpty());
	}

	void prefersFullPathOverBasename()
	{
		QTemporaryDir dir;
		QVERIFY(dir.isValid());
		const QString defs = dir.filePath(QStringLiteral("defs.svh"));
		const QString top = dir.filePath(QStringLiteral("top.sv"));
		writeFile(defs);
		writeFile(top);
		const WarningLocator locator({defs, top});
		const WarningLocator::Location location =
			locator.resolve(QStringLiteral("defs.svh 与 %1 冲突").arg(top));
		QCOMPARE(location.file, top);
	}

	void picksFirstBasenameInTextOrder()
	{
		QTemporaryDir dir;
		QVERIFY(dir.isValid());
		const QString a = dir.filePath(QStringLiteral("a.sv"));
		const QString b = dir.filePath(QStringLiteral("b.sv"));
		writeFile(a);
		writeFile(b);
		const WarningLocator locator({a, b});
		const WarningLocator::Location location =
			locator.resolve(QStringLiteral("先 b.sv 后 a.sv"));
		QCOMPARE(location.file, b);
	}

	void doesNotMatchBasenameAfterSlash()
	{
		QTemporaryDir dir;
		QVERIFY(dir.isValid());
		const QString file = dir.filePath(QStringLiteral("a.sv"));
		writeFile(file);
		const WarningLocator locator({file});
		const WarningLocator::Location location =
			locator.resolve(QStringLiteral("rtl/a.sv"));
		QVERIFY(location.file.isEmpty());
	}

	void ignoresUnrelatedText()
	{
		QTemporaryDir dir;
		QVERIFY(dir.isValid());
		const QString file = dir.filePath(QStringLiteral("top.sv"));
		writeFile(file);
		const WarningLocator locator({file});
		const WarningLocator::Location location =
			locator.resolve(QStringLiteral("忽略未识别的文件列表选项：+foo+"));
		QVERIFY(location.file.isEmpty());
	}
};

QTEST_MAIN(TestWarningLocator)
#include "tst_warning_locator.moc"

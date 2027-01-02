// 标准 UVM 任务/函数/宏说明表：按 owner 精确匹配与宏回退。
#include "uvm/UvmDocs.h"

#include <QSet>
#include <QtTest>

using namespace svedit::uvm;

class TestUvmDocs : public QObject {
	Q_OBJECT

private slots:
	void looksUpByOwnerAndName() {
		const DocEntry *objection = findDoc(QStringLiteral("raise_objection"),
			QStringLiteral("uvm_component"));
		QVERIFY(objection);
		QCOMPARE(objection->owner, QStringLiteral("uvm_component"));
		QVERIFY2(objection->summary.contains(QStringLiteral("objection")),
			qPrintable(objection->summary));
		QVERIFY(!objection->returnNote.isEmpty());

		const DocEntry *configGet = findDoc(QStringLiteral("get"),
			QStringLiteral("uvm_config_db"));
		QVERIFY(configGet);
		QVERIFY2(configGet->returnNote.contains(QStringLiteral("1=")), qPrintable(configGet->returnNote));
		// 指定 owner 时必须精确匹配，不能把用户类里的同名方法套上 UVM 说明。
		QVERIFY(findDoc(QStringLiteral("get"), QStringLiteral("my_user_class")) == nullptr);
	}

	void macroLookupByKind() {
		const DocEntry *info = findDoc(QStringLiteral("uvm_info"), QString(),
			QStringLiteral("macro"));
		QVERIFY(info);
		QVERIFY2(info->description.contains(QStringLiteral("uvm_report_info")),
			qPrintable(info->description));
		QVERIFY(findDoc(QStringLiteral("uvm_info"), QString(), QStringLiteral("function"))
			== nullptr);
		QVERIFY(findDoc(QStringLiteral("uvm_object_utils"), QString(), QStringLiteral("macro")));
		// 未逐条列出的字段宏类型走统一说明。
		QVERIFY(findDoc(QStringLiteral("uvm_field_queue_object"), QString(),
			QStringLiteral("macro")));
		QVERIFY(findDoc(QStringLiteral("not_a_uvm_api")) == nullptr);
	}

	void tableEntriesAreCompleteAndUnique() {
		QVERIFY(docs().size() >= 100);
		QSet<QString> keys;
		for (const DocEntry &entry : docs()) {
			QVERIFY2(!entry.name.isEmpty(), qPrintable(entry.owner));
			QVERIFY2(!entry.summary.isEmpty(), qPrintable(entry.name));
			QVERIFY2(entry.kind == QLatin1String("function")
				|| entry.kind == QLatin1String("task")
				|| entry.kind == QLatin1String("macro"), qPrintable(entry.kind));
			const QString key = entry.owner + QLatin1Char('|') + entry.name + QLatin1Char('|')
				+ entry.kind;
			QVERIFY2(!keys.contains(key), qPrintable(key));
			keys.insert(key);
		}
	}
};

QTEST_MAIN(TestUvmDocs)
#include "tst_uvm_docs.moc"

#include "yaml/YamlOutline.h"

#include <QtTest>

using svedit::yaml::OutlineDocument;
using svedit::yaml::parseOutline;

class TestYamlOutline : public QObject {
	Q_OBJECT

private slots:
	void containerKeysOnlyForSnippet() {
		const QString text = QStringLiteral(
			"tpram:\n"
			"    # tpram qtm top start\n"
			"    32x256_pg_mw1_clk1_10:\n"
			"        bist: \"off\"\n"
			"        max_freq: 1200\n"
			"        splitad: 0\n"
			"        splitda: 128\n"
			"        voltage: '0.75'\n"
			"        wrapper_sense: high\n"
			"        clk_num: 1\n"
			"        ulvt: \"off\"\n"
			"    256x160_pg_mw16_clk1_100:\n"
			"        bist: \"off\"\n"
			"        max_freq: 1200\n"
			"        splitad: 0\n"
			"        splitda: 80\n"
			"        voltage: '0.75'\n");
		const OutlineDocument doc = parseOutline(text);
		QCOMPARE(doc.documentCount, 1);
		QCOMPARE(doc.entries.size(), 1);
		const auto &tpram = doc.entries.first();
		QCOMPARE(tpram.text, QStringLiteral("tpram:"));
		QCOMPARE(tpram.children.size(), 2);
		QCOMPARE(tpram.children.at(0).text, QStringLiteral("32x256_pg_mw1_clk1_10:"));
		QCOMPARE(tpram.children.at(1).text, QStringLiteral("256x160_pg_mw16_clk1_100:"));
		QVERIFY(tpram.children.at(0).children.isEmpty());
		QCOMPARE(doc.keyCount, 3);
		QCOMPARE(doc.sequenceCount, 0);
		// 高亮仍需要所有键（含叶子子键），深度 0/1/2。
		QCOMPARE(doc.keys.size(), 16);
		QCOMPARE(doc.keys.first().line, 0);
		QCOMPARE(doc.keys.first().depth, 0);
		QCOMPARE(doc.keys.at(1).line, 2);
		QCOMPARE(doc.keys.at(1).depth, 1);
		QCOMPARE(doc.keys.at(2).line, 3);
		QCOMPARE(doc.keys.at(2).depth, 2);
	}

	void sequencesAndBlockScalars() {
		const QString text = QStringLiteral(
			"root:\n"
			"  list:\n"
			"    - name: a\n"
			"      script: |\n"
			"        fake: x\n"
			"        nested:\n"
			"    - name: b\n"
			"  leaf: value\n");
		const OutlineDocument doc = parseOutline(text);
		QCOMPARE(doc.documentCount, 1);
		const auto &root = doc.entries.first(); // root（单文档不再包「文档 1」）
		QCOMPARE(root.text, QStringLiteral("root:"));
		QCOMPARE(root.children.size(), 1); // list; leaf 不显示
		const auto &list = root.children.first();
		QCOMPARE(list.text, QStringLiteral("list:"));
		QCOMPARE(list.children.size(), 2);
		QCOMPARE(list.children.at(0).text, QStringLiteral("- name: a"));
		QCOMPARE(list.children.at(1).text, QStringLiteral("- name: b"));
		QCOMPARE(doc.sequenceCount, 2);
		QVERIFY(!doc.blockMarkers.isEmpty());
	}

	void multipleDocumentsAndMarkers() {
		const QString text = QStringLiteral(
			"a:\n"
			"  b: !str \"x\"\n"
			"---\n"
			"c:\n"
			"  d: 2\n");
		const OutlineDocument doc = parseOutline(text);
		QCOMPARE(doc.documentCount, 2);
		QCOMPARE(doc.entries.size(), 2);
		QCOMPARE(doc.entries.at(0).text, QStringLiteral("文档 1"));
		QCOMPARE(doc.entries.at(1).text, QStringLiteral("文档 2"));
		QCOMPARE(doc.entries.at(0).children.size(), 1);
		QCOMPARE(doc.entries.at(1).children.size(), 1);
		QCOMPARE(doc.entries.at(0).children.first().text, QStringLiteral("a:"));
		QCOMPARE(doc.entries.at(1).children.first().text, QStringLiteral("c:"));
		QVERIFY(!doc.tags.isEmpty());
		QCOMPARE(doc.tags.first().line, 1);
		QCOMPARE(doc.keys.size(), 4);
	}

	void emptyFileHasNote() {
		const OutlineDocument doc = parseOutline(QStringLiteral("# only comment\n"));
		QVERIFY(doc.entries.isEmpty());
		QVERIFY(!doc.notes.isEmpty());
	}
};

QTEST_MAIN(TestYamlOutline)
#include "tst_yaml_outline.moc"

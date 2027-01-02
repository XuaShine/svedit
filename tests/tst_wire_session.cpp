// 跨模块接线新流程：源码起点 + 目标模块终点 + 右下角浮窗。
#include "app/MainWindow.h"
#include "diagram/WireSessionPanel.h"
#include "editor/EditorView.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTextBrowser>
#include <QToolButton>
#include <QtTest>

using namespace svedit;

namespace {

void writeFile(const QString &path, const QString &text) {
	QFile file(path);
	QVERIFY2(file.open(QIODevice::WriteOnly | QIODevice::Truncate), qPrintable(path));
	file.write(text.toUtf8());
}

int bytePositionOf(EditorView *editor, const QString &needle) {
	const QString text = editor->documentText();
	const int index = text.indexOf(needle);
	return index < 0 ? -1 : static_cast<int>(text.left(index).toUtf8().size());
}

void writeProject(const QString &root) {
	writeFile(QDir(root).filePath(QStringLiteral("top.sv")), QStringLiteral(
		"module top;\n"
		"  tx u_tx(.clk(clk));\n"
		"  rx u_rx(.clk(clk));\n"
		"endmodule\n"));
	writeFile(QDir(root).filePath(QStringLiteral("tx.sv")), QStringLiteral(
		"module tx;\n"
		"  logic [31:0] data_valid;\n"
		"  always_ff @(posedge clk) data_valid <= data_in;\n"
		"endmodule\n"));
	writeFile(QDir(root).filePath(QStringLiteral("rx.sv")), QStringLiteral(
		"module rx;\n"
		"  core u_core();\n"
		"endmodule\n"));
	writeFile(QDir(root).filePath(QStringLiteral("core.sv")), QStringLiteral(
		"module core;\n"
		"endmodule\n"));
	writeFile(QDir(root).filePath(QStringLiteral("demo.svedit-project")), QStringLiteral(
		"-name demo\n"
		"-base .\n"
		"-workspace .\n"
		"-file top.sv\n"
		"-file tx.sv\n"
		"-file rx.sv\n"
		"-file core.sv\n"
		"-top top\n"));
}

} // namespace

class TestWireSession : public QObject {
	Q_OBJECT
private slots:
	void panelShowsPendingPreviewAndFinishRequest() {
		diagram::WireSessionPanel panel;
		panel.setSession(QStringLiteral("data_valid"), QStringLiteral("tx"),
			QStringLiteral("u_tx"),
			{{QStringLiteral("u_rx.data_valid"), QStringLiteral("u_rx"), QString(), 0, true},
			 {QStringLiteral("u_core.data_valid"), QStringLiteral("u_core"), QString(), 0, false}}, 0);
		diagram::WireSessionPanel::PreviewView preview;
		preview.sourceLabel = QStringLiteral("tx.data_valid");
		preview.targetLabel = QStringLiteral("u_rx.data_valid");
		preview.pathRows << QStringLiteral("公共父层 top") << QStringLiteral("  u_rx : rx");
		preview.directionText = QStringLiteral("目标新增 input");
		preview.edits << diagram::WireEdit{QStringLiteral("/tmp/a.sv"), 0,
			QStringLiteral("wire data_valid;"), QStringLiteral("声明 wire"), 0, 0};
		panel.setPreview(preview, true, false);
		panel.show();
		QVERIFY(QTest::qWaitForWindowExposed(&panel));
		auto *list = panel.findChild<QListWidget *>(QStringLiteral("wirePanelEndpoints"));
		QVERIFY(list);
		QCOMPARE(list->count(), 2);
		auto *location = panel.findChild<QLabel *>(QStringLiteral("wirePanelLocation"));
		QVERIFY(location);
		QCOMPARE(location->text(), QStringLiteral("tx · u_tx"));
		QVERIFY(!location->text().contains(QStringLiteral("内部信号")));
		auto *fontButton = panel.findChild<QToolButton *>(
			QStringLiteral("wirePanelFontButton"));
		QVERIFY(fontButton);
		QCOMPARE(panel.fontPointSize(), 12);
		QCOMPARE(list->font().pointSize(), 12);
		QSignalSpy fontSpy(&panel, &diagram::WireSessionPanel::fontSizeChanged);
		panel.setFontPointSize(14);
		QCOMPARE(fontSpy.count(), 1);
		QCOMPARE(fontSpy.at(0).at(0).toInt(), 14);
		QCOMPARE(panel.fontPointSize(), 14);
		QCOMPARE(list->font().pointSize(), 14);
		auto *diff = panel.findChild<QTextBrowser *>(QStringLiteral("wirePanelDiff"));
		QVERIFY(diff);
		QCOMPARE(diff->document()->defaultFont().pointSize(), 14);
		auto *confirm = panel.findChild<QPushButton *>(QStringLiteral("wirePanelConfirm"));
		QVERIFY(confirm);
		QVERIFY(confirm->isVisible());
		QVERIFY(confirm->isEnabled());
		QSignalSpy confirmed(&panel, &diagram::WireSessionPanel::confirmRequested);
		confirm->click();
		QCOMPARE(confirmed.count(), 1);
		QCOMPARE(confirmed.first().at(0).toInt(), 0);
		QSignalSpy finish(&panel, &diagram::WireSessionPanel::finishRequested);
		for (QPushButton *button : panel.findChildren<QPushButton *>()) {
			if (button->text() == QStringLiteral("完成")) {
				button->click();
				break;
			}
		}
		QCOMPARE(finish.count(), 1);
	}

	void sourceStartTargetConfirmWritesPlan() {
		QTemporaryDir dir;
		QVERIFY(dir.isValid());
		qputenv("SVEDIT_STATE_DIR",
			QDir(dir.path()).filePath(QStringLiteral("state")).toLocal8Bit());
		const QString root = dir.path();
		writeProject(root);
		const QString projectPath = QDir(root).filePath(QStringLiteral("demo.svedit-project"));
		const QString txFile = QDir(root).filePath(QStringLiteral("tx.sv"));
		const QString coreFile = QDir(root).filePath(QStringLiteral("core.sv"));

		MainWindow window;
		window.setRestoreOnStartup(false);
		window.resize(1200, 800);
		window.show();
		QString error;
		QVERIFY2(window.openProject(projectPath, &error), qPrintable(error));
		QVERIFY(window.openPath(txFile));
		EditorView *txEditor = window.currentEditor();
		QVERIFY(txEditor);
		QCoreApplication::processEvents();
		const int txPos = bytePositionOf(txEditor, QStringLiteral("data_valid"));
		QVERIFY(txPos >= 0);
		window.startWireSession(txEditor, QStringLiteral("data_valid"), txPos);
		QVERIFY(window.openPath(coreFile));
		EditorView *coreEditor = window.currentEditor();
		QVERIFY(coreEditor);
		QCoreApplication::processEvents();
		const int corePos = bytePositionOf(coreEditor, QStringLiteral("module"));
		QVERIFY(corePos >= 0);
		window.connectWireTarget(coreEditor, corePos);
		auto *panel = window.findChild<diagram::WireSessionPanel *>();
		QVERIFY(panel);
		QTRY_VERIFY(panel->isVisible());
		auto *panelList = panel->findChild<QListWidget *>(QStringLiteral("wirePanelEndpoints"));
		QVERIFY(panelList);
		QCOMPARE(panelList->count(), 1);
		QVERIFY(panelList->item(0)->text().contains(QStringLiteral("待确认")));
		auto *startLocation = panel->findChild<QLabel *>(QStringLiteral("wirePanelLocation"));
		QVERIFY(startLocation);
		QCOMPARE(startLocation->text(), QStringLiteral("tx · u_tx"));
		QVERIFY(!startLocation->text().contains(QStringLiteral("内部信号")));
		auto *pathLabel = panel->findChild<QLabel *>(
			QStringLiteral("wirePanelPreviewPath"));
		QVERIFY(pathLabel);
		const QStringList pathLines = pathLabel->text().split(QLatin1Char('\n'));
		QCOMPARE(pathLines.size(), 3);
		QVERIFY2(pathLabel->text().contains(QStringLiteral("u_tx.data_valid")),
			qPrintable(pathLabel->text()));
		QVERIFY2(pathLabel->text().contains(QStringLiteral("u_rx.u_core.data_valid")),
			qPrintable(pathLabel->text()));
		QVERIFY2(!pathLabel->text().contains(QStringLiteral(".sv")),
			qPrintable(pathLabel->text()));
		auto *confirm = panel->findChild<QPushButton *>(QStringLiteral("wirePanelConfirm"));
		QVERIFY(confirm);
		QVERIFY(confirm->isVisible());
		QVERIFY(confirm->isEnabled());
		confirm->click();
		QCoreApplication::processEvents();

		// 接线只改内存缓冲；重新激活标签后检查内容。
		QVERIFY(window.openPath(txFile));
		QVERIFY2(window.currentEditor()->documentText().contains(
			QStringLiteral("output logic [31:0] data_valid")),
			qPrintable(window.currentEditor()->documentText()));
		QVERIFY(window.openPath(QDir(root).filePath(QStringLiteral("top.sv"))));
		QVERIFY2(window.currentEditor()->documentText().contains(
			QStringLiteral("wire [31:0] data_valid;")),
			qPrintable(window.currentEditor()->documentText()));
		QVERIFY2(window.currentEditor()->documentText().contains(
			QStringLiteral(".data_valid (data_valid)")),
			qPrintable(window.currentEditor()->documentText()));
		QVERIFY(window.openPath(QDir(root).filePath(QStringLiteral("rx.sv"))));
		QVERIFY2(window.currentEditor()->documentText().contains(
			QStringLiteral("input logic [31:0] data_valid")),
			qPrintable(window.currentEditor()->documentText()));
		QVERIFY2(window.currentEditor()->documentText().contains(
			QStringLiteral(".data_valid (data_valid)")),
			qPrintable(window.currentEditor()->documentText()));
		QVERIFY(window.openPath(coreFile));
		QVERIFY2(window.currentEditor()->documentText().contains(
			QStringLiteral("input logic [31:0] data_valid")),
			qPrintable(window.currentEditor()->documentText()));

		QVERIFY(panelList->item(0)->text().contains(QStringLiteral("已应用")));
		window.finishWireSession();
		QVERIFY(!panel->isVisible());
	}

	void nestedSourceClimbsThroughParentPorts() {
		QTemporaryDir dir;
		QVERIFY(dir.isValid());
		qputenv("SVEDIT_STATE_DIR",
			QDir(dir.path()).filePath(QStringLiteral("state-nested")).toLocal8Bit());
		const QString root = dir.path();
		writeFile(QDir(root).filePath(QStringLiteral("top.sv")), QStringLiteral(
			"module top;\n"
			"  wrap u_wrap(.clk(clk));\n"
			"  rx u_rx(.clk(clk));\n"
			"endmodule\n"));
		writeFile(QDir(root).filePath(QStringLiteral("wrap.sv")), QStringLiteral(
			"module wrap(input logic clk);\n"
			"  tx u_tx();\n"
			"endmodule\n"));
		writeFile(QDir(root).filePath(QStringLiteral("tx.sv")), QStringLiteral(
			"module tx;\n"
			"  logic [31:0] data_valid;\n"
			"  always_ff @(posedge clk) data_valid <= data_in;\n"
			"endmodule\n"));
		writeFile(QDir(root).filePath(QStringLiteral("rx.sv")), QStringLiteral(
			"module rx;\n"
			"  core u_core();\n"
			"endmodule\n"));
		writeFile(QDir(root).filePath(QStringLiteral("core.sv")), QStringLiteral(
			"module core;\n"
			"endmodule\n"));
		writeFile(QDir(root).filePath(QStringLiteral("nested.svedit-project")), QStringLiteral(
			"-name nested\n-base .\n-workspace .\n-file top.sv\n-file wrap.sv\n"
			"-file tx.sv\n-file rx.sv\n-file core.sv\n-top top\n"));
		MainWindow window;
		window.setRestoreOnStartup(false);
		window.resize(1200, 800);
		window.show();
		QString error;
		QVERIFY2(window.openProject(QDir(root).filePath(QStringLiteral("nested.svedit-project")),
			&error), qPrintable(error));
		const QString txFile = QDir(root).filePath(QStringLiteral("tx.sv"));
		const QString coreFile = QDir(root).filePath(QStringLiteral("core.sv"));
		QVERIFY(window.openPath(txFile));
		EditorView *txEditor = window.currentEditor();
		QVERIFY(txEditor);
		QCoreApplication::processEvents();
		const int txPos = bytePositionOf(txEditor, QStringLiteral("data_valid"));
		QVERIFY(txPos >= 0);
		window.startWireSession(txEditor, QStringLiteral("data_valid"), txPos);
		QVERIFY(window.openPath(coreFile));
		EditorView *coreEditor = window.currentEditor();
		QVERIFY(coreEditor);
		QCoreApplication::processEvents();
		const int corePos = bytePositionOf(coreEditor, QStringLiteral("module"));
		QVERIFY(corePos >= 0);
		window.connectWireTarget(coreEditor, corePos);
		auto *panel = window.findChild<diagram::WireSessionPanel *>();
		QVERIFY(panel);
		auto *nestedPath = panel->findChild<QLabel *>(
			QStringLiteral("wirePanelPreviewPath"));
		QVERIFY(nestedPath);
		QVERIFY2(nestedPath->text().contains(QStringLiteral("u_wrap.u_tx.data_valid")),
			qPrintable(nestedPath->text()));
		QVERIFY2(nestedPath->text().contains(QStringLiteral("u_rx.u_core.data_valid")),
			qPrintable(nestedPath->text()));
		auto *confirm = panel->findChild<QPushButton *>(QStringLiteral("wirePanelConfirm"));
		QVERIFY(confirm);
		QVERIFY(confirm->isEnabled());
		confirm->click();
		QCoreApplication::processEvents();
		QVERIFY(window.openPath(QDir(root).filePath(QStringLiteral("wrap.sv"))));
		QVERIFY2(window.currentEditor()->documentText().contains(
			QStringLiteral("output logic [31:0] data_valid")),
			qPrintable(window.currentEditor()->documentText()));
		QVERIFY2(window.currentEditor()->documentText().contains(
			QStringLiteral(".data_valid (data_valid)")),
			qPrintable(window.currentEditor()->documentText()));
		QVERIFY(window.openPath(QDir(root).filePath(QStringLiteral("top.sv"))));
		QVERIFY2(window.currentEditor()->documentText().contains(
			QStringLiteral("wire [31:0] data_valid;")),
			qPrintable(window.currentEditor()->documentText()));
		QVERIFY2(window.currentEditor()->documentText().contains(
			QStringLiteral(".data_valid (data_valid)")),
			qPrintable(window.currentEditor()->documentText()));
		QVERIFY(window.openPath(coreFile));
		QVERIFY2(window.currentEditor()->documentText().contains(
			QStringLiteral("input logic [31:0] data_valid")),
			qPrintable(window.currentEditor()->documentText()));
	}

	void panelDisablesConfirmForPendingErrors() {
		diagram::WireSessionPanel panel;
		panel.setSession(QStringLiteral("a"), QStringLiteral("m"), QStringLiteral("u_m"),
			{{QStringLiteral("x"), QStringLiteral("u_x"), QString(), 0, true}}, 0);
		diagram::WireSessionPanel::PreviewView preview;
		preview.errors << QStringLiteral("没有公共层次");
		panel.setPreview(preview, true, false);
		auto *confirm = panel.findChild<QPushButton *>(QStringLiteral("wirePanelConfirm"));
		QVERIFY(confirm);
		QVERIFY(!confirm->isEnabled());
	}

};

QTEST_MAIN(TestWireSession)
#include "tst_wire_session.moc"

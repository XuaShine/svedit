// 追踪弹窗异步首屏：外壳先出现、行内容随后填入；空结果仍走位置菜单。
#include "app/MainWindow.h"
#include "app/TracePopup.h"
#include "editor/EditorView.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QMenu>
#include <QTemporaryDir>
#include <QtTest>

#include <Scintilla.h>

using svedit::EditorView;
using svedit::MainWindow;
using svedit::TracePopup;

namespace {

bool writeFile(const QString &path, const QString &text)
{
	QDir().mkpath(QFileInfo(path).absolutePath());
	QFile file(path);
	if (!file.open(QIODevice::WriteOnly))
		return false;
	file.write(text.toUtf8());
	return true;
}

QStringList rowTexts(TracePopup *popup)
{
	QStringList texts;
	for (QWidget *row : popup->findChildren<QWidget *>(QStringLiteral("tracePopupRow"))) {
		QStringList parts;
		for (QLabel *label : row->findChildren<QLabel *>())
			parts << label->text();
		texts << parts.join(QLatin1Char('|'));
	}
	return texts;
}

struct Fixture {
	QTemporaryDir dir;
	QString project;
	QString top;

	bool create()
	{
		if (!dir.isValid())
			return false;
		const QString root = dir.path();
		top = QDir(root).filePath(QStringLiteral("top.sv"));
		project = QDir(root).filePath(QStringLiteral("trace.svedit-project"));
		if (!writeFile(top, QStringLiteral(
				"module top(input logic sig, output logic o);\n"
				"  logic c;\n"
				"  assign c = sig;\n"
				"  assign o = sig | c;\n"
				"endmodule\n")))
			return false;
		return writeFile(project, QStringLiteral(
			"-name trace-async\n-base .\n-workspace .\n-file top.sv\n"));
	}
};

} // namespace

class TestTraceAsync : public QObject {
	Q_OBJECT

private slots:
	void treePopupShowsShellThenFillsRows()
	{
		qputenv("SVEDIT_TESTS", "1");
		Fixture fixture;
		QVERIFY(fixture.create());
		qputenv("SVEDIT_STATE_DIR", fixture.dir.path().toUtf8());

		MainWindow window;
		window.setRestoreOnStartup(false);
		window.resize(1000, 700);
		window.show();
		QVERIFY(QTest::qWaitForWindowExposed(&window));
		QString error;
		QVERIFY2(window.openProject(fixture.project, &error), qPrintable(error));
		QVERIFY(window.openPath(fixture.top));

		EditorView *editor = window.currentEditor();
		QVERIFY(editor);
		const int offset = editor->documentText().indexOf(QStringLiteral("sig"));
		QVERIFY(offset >= 0);
		editor->send(SCI_GOTOPOS, offset);
		const int position = static_cast<int>(editor->send(SCI_GETCURRENTPOS));

		window.handleTraceContextMenuRequest(QStringLiteral("sig"), position, false);
		TracePopup *popup = window.findChild<TracePopup *>();
		QVERIFY(popup);
		QVERIFY(popup->isVisible());
		const QString shell = rowTexts(popup).join(QLatin1Char('\n'));
		QVERIFY2(shell.contains(QStringLiteral("正在分析…")), qPrintable(shell));

		QTRY_VERIFY_WITH_TIMEOUT(([&] {
			return rowTexts(popup).join(QLatin1Char('\n')).contains(QStringLiteral("top.sv:"));
		})(), 3000);
	}

	void emptyResultStillShowsMenuWithoutPopup()
	{
		qputenv("SVEDIT_TESTS", "1");
		Fixture fixture;
		QVERIFY(fixture.create());
		qputenv("SVEDIT_STATE_DIR", fixture.dir.path().toUtf8());

		MainWindow window;
		window.setRestoreOnStartup(false);
		window.resize(1000, 700);
		window.show();
		QVERIFY(QTest::qWaitForWindowExposed(&window));
		QString error;
		QVERIFY2(window.openProject(fixture.project, &error), qPrintable(error));
		QVERIFY(window.openPath(fixture.top));

		EditorView *editor = window.currentEditor();
		QVERIFY(editor);
		const int offset = editor->documentText().indexOf(QStringLiteral("sig"));
		QVERIFY(offset >= 0);
		editor->send(SCI_GOTOPOS, offset);
		const int position = static_cast<int>(editor->send(SCI_GETCURRENTPOS));

		// 输入端口在本模块没有驱动，也没有父层实例连接：结果为空，沿用位置菜单。
		window.handleTraceContextMenuRequest(QStringLiteral("sig"), position, true);
		QTRY_VERIFY_WITH_TIMEOUT(([&] {
			QWidget *active = QApplication::activePopupWidget();
			return qobject_cast<QMenu *>(active) != nullptr;
		})(), 3000);
		auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
		QVERIFY(menu);
		bool found = false;
		for (QAction *action : menu->actions()) {
			if (action->text().contains(QStringLiteral("没有找到驱动位置")))
				found = true;
		}
		QVERIFY(found);
		TracePopup *popup = window.findChild<TracePopup *>();
		QVERIFY(!popup || !popup->isVisible());
		menu->close();
	}
};

QTEST_MAIN(TestTraceAsync)
#include "tst_trace_async.moc"

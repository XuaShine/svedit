#include "doc/LargeFileView.h"
#include "app/MainWindow.h"
#include "app/Theme.h"
#include "dump/DumpStructure.h"
#include "editor/DumpColumnRuler.h"
#include "editor/EditorView.h"
#include "editor/Minimap.h"

#include <QAction>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QImage>
#include <QScrollBar>
#include <QSet>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

using svedit::EditorView;
using svedit::LargeFileView;
using svedit::MainWindow;

namespace {

bool writeLargeTextFile(const QString &path, int *lineCountOut)
{
	QFile file(path);
	if (!file.open(QIODevice::WriteOnly))
		return false;
	const QByteArray line("0123456789abcdef\n");
	QByteArray block;
	block.reserve(line.size() * 2048);
	for (int i = 0; i < 2048; ++i)
		block.append(line);
	const int blocks = 500; // 500 * 2048 * 17 = 17,408,000 字节 > 16 MiB
	for (int i = 0; i < blocks; ++i) {
		if (file.write(block) != block.size())
			return false;
	}
	file.close();
	if (lineCountOut)
		*lineCountOut = blocks * 2048 + 1; // 末尾换行后的空行
	return true;
}

bool writeDumpFile(const QString &path, qint64 minBytes, int *lineCountOut)
{
	QFile file(path);
	if (!file.open(QIODevice::WriteOnly))
		return false;
	const QByteArray header(
		"// Struct : Dump_Big_Tag\n"
		"//   Field 0 : Frameidx : HHHHHHHH (32-bits)\n"
		"//   Field 1 : Cmdtype : H (1-bit)\n"
		"//   Field 2 : Wxdata (unsigned short int) :\n"
		"//     Field 0 : Wxdata[0] : HHHHHHHH (16-bits)\n"
		"//     Field 1 : Wxdata[1] : HHHHHHHH (16-bits)\n"
		"\n");
	const QByteArray line("00000001 0 01f2 01f3 @00000016 Codec: AV1Dec, FrameIdx: 0;\n");
	QByteArray block;
	block.reserve(line.size() * 2048);
	for (int i = 0; i < 2048; ++i)
		block.append(line);
	if (file.write(header) != header.size())
		return false;
	int blocks = 0;
	do {
		if (file.write(block) != block.size())
			return false;
		++blocks;
	} while (file.pos() < minBytes);
	file.close();
	if (lineCountOut)
		*lineCountOut = 7 + blocks * 2048 + 1; // 末尾换行后的空行
	return true;
}

} // namespace

class TestLargeFile : public QObject {
	Q_OBJECT

private slots:
	void thresholdBoundary() {
		QTemporaryDir dir;
		QVERIFY(dir.isValid());
		const QString path = dir.filePath(QStringLiteral("exact.bin"));
		QFile file(path);
		QVERIFY(file.open(QIODevice::ReadWrite));
		QVERIFY(file.resize(LargeFileView::kLargeFileThresholdBytes));
		file.close();
		QVERIFY(!LargeFileView::shouldUseLargeFileMode(path));
		QVERIFY(file.open(QIODevice::ReadWrite));
		QVERIFY(file.resize(LargeFileView::kLargeFileThresholdBytes + 1));
		file.close();
		QVERIFY(LargeFileView::shouldUseLargeFileMode(path));
		const QString small = dir.filePath(QStringLiteral("small.txt"));
		QFile smallFile(small);
		QVERIFY(smallFile.open(QIODevice::WriteOnly));
		smallFile.write("hello\n");
		smallFile.close();
		QVERIFY(!LargeFileView::shouldUseLargeFileMode(small));
	}

	void virtualViewReadsVisibleLinesAndReleasesFile() {
		QTemporaryDir dir;
		QVERIFY(dir.isValid());
		const QString path = dir.filePath(QStringLiteral("large.txt"));
		int expectedLines = 0;
		QVERIFY(writeLargeTextFile(path, &expectedLines));

		const svedit::EditorThemeColors colors = svedit::themeById(QStringLiteral("light")).editor;
		QFont font;
		font.setFamily(QStringLiteral("monospace"));
		font.setPointSize(11);
		QElapsedTimer openTimer;
		openTimer.start();
		LargeFileView view(path, font, colors);
		view.resize(900, 640);
		view.show();
		const qint64 openMs = openTimer.elapsed();
		QVERIFY2(view.isValid(), qPrintable(view.errorString()));
		QVERIFY2(openMs < 1500, qPrintable(QStringLiteral("open took %1 ms").arg(openMs)));
		QVERIFY(view.lineCount() >= 1);
		QVERIFY(view.lineCount() < expectedLines); // 初始只扫描前 256 KiB，不整篇读入

		// 索引尚未完成时跳行应挂起，并在扫描到该行后生效。
		view.goToLine(900000);
		QTRY_VERIFY_WITH_TIMEOUT(view.indexingComplete(), 15000);
		QCOMPARE(view.lineCount(), expectedLines);
		QCOMPARE(view.currentLine(), 900000);
		QCOMPARE(view.lineTextAt(0), QStringLiteral("0123456789abcdef"));
		QCOMPARE(view.lineTextAt(500000), QStringLiteral("0123456789abcdef"));
		QCOMPARE(view.lineTextAt(expectedLines - 1), QString());
		const QImage rendered = view.grab().toImage();
		QVERIFY(!rendered.isNull());
		QSet<QRgb> sampledColors;
		for (int y = 0; y < rendered.height(); y += 4) {
			for (int x = 0; x < rendered.width(); x += 4)
				sampledColors.insert(rendered.pixel(x, y));
		}
		QVERIFY2(sampledColors.size() > 3, "large view must paint gutter and visible line text");
		QVERIFY(view.verticalScrollBar()->maximum() > 0);
		QVERIFY(view.verticalScrollBar()->isVisible());

		view.goToLine(500000);
		QCOMPARE(view.currentLine(), 500000);
		QCOMPARE(view.selectedLinesText(), QStringLiteral("0123456789abcdef"));
		view.centerLine(500000);
		QVERIFY(view.firstVisibleLine() < 500000);

		view.cancelIndexing();
		QVERIFY(!view.isFileOpen());
	}

	void bomAndCrLfLines() {
		QTemporaryDir dir;
		QVERIFY(dir.isValid());
		const QString path = dir.filePath(QStringLiteral("bom.txt"));
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write("\xEF\xBB\xBF" "alpha\r\nbeta\r\ngamma");
		file.close();
		const svedit::EditorThemeColors colors = svedit::themeById(QStringLiteral("light")).editor;
		LargeFileView view(path, QFont(QStringLiteral("monospace")), colors);
		QVERIFY(view.isValid());
		QCOMPARE(view.lineCount(), 3);
		QCOMPARE(view.lineTextAt(0), QStringLiteral("alpha"));
		QCOMPARE(view.lineTextAt(1), QStringLiteral("beta"));
		QCOMPARE(view.lineTextAt(2), QStringLiteral("gamma"));
		view.cancelIndexing();
		QVERIFY(!view.isFileOpen());
	}

	void dumpStylingRulerAndHoverSignals() {
		QTemporaryDir dir;
		QVERIFY(dir.isValid());
		const QString path = dir.filePath(QStringLiteral("demo.dump"));
		int expectedLines = 0;
		QVERIFY(writeDumpFile(path, 0, &expectedLines));
		const svedit::EditorThemeColors colors = svedit::themeById(QStringLiteral("light")).editor;
		QFont font;
		font.setFamily(QStringLiteral("monospace"));
		font.setPointSize(11);
		LargeFileView view(path, font, colors);
		view.resize(1000, 700);
		view.setDumpColumnBase(1);
		view.setDumpStylingEnabled(true);
		QVERIFY(view.dumpStylingEnabled());
		QCOMPARE(view.dumpStructure().name, QStringLiteral("Dump_Big_Tag"));
		QCOMPARE(view.dumpStructure().headerEndLine, 5);
		view.show();
		QVERIFY(QTest::qWaitForWindowExposed(&view));
		view.grab();

		auto *ruler = view.findChild<svedit::DumpColumnRuler *>();
		QVERIFY(ruler != nullptr);
		QVERIFY(ruler->isVisible());
		QVERIFY(ruler->height() > 0);
		QVERIFY(!ruler->columns().isEmpty());
		QCOMPARE(static_cast<int>(ruler->columns().size()), 4);
		QCOMPARE(ruler->numberBase(), 1);
		view.setDumpColumnBase(0);
		QCOMPARE(ruler->numberBase(), 0);
		view.setDumpColumnBase(1);

		const QString dataLine = view.lineTextAt(7);
		QVERIFY(dataLine.startsWith(QStringLiteral("00000001 0 01f2 01f3")));
		const int token = dataLine.indexOf(QStringLiteral("01f3"));
		QVERIFY(token >= 0);
		const svedit::dump::Description description = svedit::dump::describeLine(
			dataLine, 7, view.dumpStructure(), token + 1, {});
		QVERIFY(description.valid);
		QCOMPARE(description.kind, svedit::dump::Description::DataValue);
		QCOMPARE(description.path, QStringLiteral("Wxdata › Wxdata[1]"));

		const int lineHeight = QFontMetrics(font).height();
		const int y = ruler->height() + 7 * lineHeight + lineHeight / 2;
		const int x = ruler->columns().first().start + 2;
		QVERIFY(x > 0 && x < view.viewport()->width());
		QVERIFY(y > ruler->height() && y < view.viewport()->height());
		QSignalSpy clicked(&view, &LargeFileView::dumpFieldClicked);
		QTest::mouseClick(view.viewport(), Qt::LeftButton, Qt::NoModifier, QPoint(x, y));
		QCOMPARE(clicked.count(), 1);
		QCOMPARE(clicked.at(0).at(0).toInt(), 7);
		const int clickChar = clicked.at(0).at(1).toInt();
		QVERIFY(clickChar >= 0 && clickChar < 8);

		QSignalSpy hover(&view, &LargeFileView::dumpFieldHoverRequested);
		QTest::mouseMove(view.viewport(), QPoint(2, 2));
		QTest::qWait(10);
		QTest::mouseMove(view.viewport(), QPoint(x, y));
		QTRY_COMPARE_WITH_TIMEOUT(hover.count(), 1, 1800);
		QCOMPARE(hover.at(0).at(0).toInt(), 7);
		const int hoverChar = hover.at(0).at(1).toInt();
		QVERIFY(hoverChar >= 0 && hoverChar < 8);
		view.cancelIndexing();
	}

	void visibleLineSyntaxHighlighting() {
		const svedit::EditorThemeColors colors = svedit::themeById(QStringLiteral("light")).editor;
		auto hasColor = [](const QVector<svedit::StyledSpan> &spans, const QColor &color) {
			for (const svedit::StyledSpan &span : spans) {
				if (span.color == color)
					return true;
			}
			return false;
		};
		const QStringList hdl{
			QStringLiteral("module m;"),
			QStringLiteral("// note"),
			QStringLiteral("logic [7:0] x;"),
		};
		QVector<QVector<svedit::StyledSpan>> spans = svedit::highlightStyledLines(
			hdl, QStringLiteral("systemverilog"), colors, 0, 2);
		QCOMPARE(static_cast<int>(spans.size()), 3);
		QVERIFY(hasColor(spans.at(0), colors.keyword));
		QVERIFY(hasColor(spans.at(1), colors.comment));
		QVERIFY(hasColor(spans.at(2), colors.keyword2));

		const QStringList python{
			QStringLiteral("def f():"),
			QStringLiteral("    # note"),
			QStringLiteral("    return 1"),
		};
		spans = svedit::highlightStyledLines(python, QStringLiteral("python"), colors, 0, 2);
		QCOMPARE(static_cast<int>(spans.size()), 3);
		QVERIFY(hasColor(spans.at(0), colors.keyword));
		QVERIFY(hasColor(spans.at(1), colors.comment));

		const QStringList shell{
			QStringLiteral("#!/bin/sh"),
			QStringLiteral("echo \"x\""),
		};
		spans = svedit::highlightStyledLines(shell, QStringLiteral("shell"), colors, 0, 1);
		QCOMPARE(static_cast<int>(spans.size()), 2);
		QVERIFY(hasColor(spans.at(0), colors.comment));

		const QStringList yaml{
			QStringLiteral("key: value"),
			QStringLiteral("# note"),
		};
		spans = svedit::highlightStyledLines(yaml, QStringLiteral("yaml"), colors, 0, 1);
		QCOMPARE(static_cast<int>(spans.size()), 2);
		QVERIFY(hasColor(spans.at(1), colors.comment));
		QVERIFY(!spans.at(0).isEmpty());

		// 可见窗口前面的预热行负责恢复跨行块注释状态。
		const QStringList blockComment{
			QStringLiteral("/* comment start"),
			QStringLiteral("still comment"),
			QStringLiteral("end */"),
			QStringLiteral("module m;"),
		};
		spans = svedit::highlightStyledLines(blockComment, QStringLiteral("systemverilog"),
			colors, 2, 3);
		QCOMPARE(static_cast<int>(spans.size()), 2);
		QVERIFY(hasColor(spans.at(0), colors.comment));
		QVERIFY(hasColor(spans.at(1), colors.keyword));
	}

	void manualDumpStructWithoutHeaderShowsRulerOnly() {
		QTemporaryDir dir;
		QVERIFY(dir.isValid());
		const QString path = dir.filePath(QStringLiteral("rows.txt"));
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write("FF 0000 00000000 @00000000 K: V;\n"
			"AA 1111 22222222 @00000004 K: W;\n");
		file.close();
		const svedit::EditorThemeColors colors = svedit::themeById(QStringLiteral("light")).editor;
		QFont font;
		font.setFamily(QStringLiteral("monospace"));
		font.setPointSize(11);
		LargeFileView view(path, font, colors);
		view.resize(800, 500);
		view.setLanguageKey(QStringLiteral("dumpstruct"));
		view.show();
		QVERIFY(QTest::qWaitForWindowExposed(&view));
		view.grab();
		QVERIFY(!view.dumpStylingEnabled());
		auto *ruler = view.findChild<svedit::DumpColumnRuler *>();
		QVERIFY(ruler != nullptr);
		QVERIFY(ruler->isVisible());
		QTRY_COMPARE(static_cast<int>(ruler->columns().size()), 3);

		QSignalSpy clicked(&view, &LargeFileView::dumpFieldClicked);
		QSignalSpy hover(&view, &LargeFileView::dumpFieldHoverRequested);
		const int lineHeight = QFontMetrics(font).height();
		const int y = ruler->height() + lineHeight / 2;
		const int x = ruler->columns().first().start + 2;
		QTest::mouseClick(view.viewport(), Qt::LeftButton, Qt::NoModifier, QPoint(x, y));
		QTest::mouseMove(view.viewport(), QPoint(2, 2));
		QTest::qWait(10);
		QTest::mouseMove(view.viewport(), QPoint(x, y));
		QTest::qWait(1100);
		QCOMPARE(clicked.count(), 0);
		QCOMPARE(hover.count(), 0);
		view.cancelIndexing();
	}

	void largeTabDisablesMinimapWithoutTouchingNormalTabs() {
		QTemporaryDir dir;
		QVERIFY(dir.isValid());
		qputenv("SVEDIT_STATE_DIR",
			QDir(dir.path()).filePath(QStringLiteral("state")).toLocal8Bit());
		const QString large = dir.filePath(QStringLiteral("large.txt"));
		int expectedLines = 0;
		QVERIFY(writeLargeTextFile(large, &expectedLines));
		const QString normalPath = dir.filePath(QStringLiteral("normal.sv"));
		QFile normalFile(normalPath);
		QVERIFY(normalFile.open(QIODevice::WriteOnly));
		normalFile.write("module n;\nendmodule\n");
		normalFile.close();

		MainWindow window;
		window.setRestoreOnStartup(false);
		window.resize(1000, 700);
		window.show();
		QTest::qWait(50);
		QAction *map = window.findChild<QAction *>(QStringLiteral("actionMinimapMap"));
		QAction *ruler = window.findChild<QAction *>(QStringLiteral("actionMinimapRuler"));
		QAction *off = window.findChild<QAction *>(QStringLiteral("actionMinimapOff"));
		QVERIFY(map && ruler && off);
		map->trigger();
		QTest::qWait(30);
		QVERIFY(map->isChecked());

		QVERIFY(window.openPath(normalPath));
		EditorView *normalEditor = window.currentEditor();
		QVERIFY(normalEditor != nullptr);
		QCOMPARE(normalEditor->minimapMode(), svedit::MinimapMode::Map);
		auto *normalMinimap = normalEditor->findChild<svedit::MinimapWidget *>(
			QStringLiteral("editorMinimap"));
		QVERIFY(normalMinimap != nullptr);
		QVERIFY(normalMinimap->isVisible());

		QVERIFY(window.openPath(large));
		EditorView *largeEditor = window.currentEditor();
		QVERIFY(largeEditor != nullptr);
		QVERIFY(largeEditor->isLargeFileMode());
		QCOMPARE(largeEditor->minimapMode(), svedit::MinimapMode::Off);
		auto *largeMinimap = largeEditor->findChild<svedit::MinimapWidget *>(
			QStringLiteral("editorMinimap"));
		QVERIFY(largeMinimap != nullptr);
		QVERIFY(largeMinimap->isHidden());
		QCOMPARE(static_cast<int>(largeEditor->send(SCI_GETMARGINRIGHT)), 1);
		// 全局设置与普通标签页都保持原档位。
		QVERIFY(map->isChecked());
		QVERIFY(!ruler->isChecked());
		QVERIFY(!off->isChecked());
		QCOMPARE(normalEditor->minimapMode(), svedit::MinimapMode::Map);

		// 在大文件标签上切换全局代码地图档位：普通标签跟随，大文件标签仍保持 Off。
		ruler->trigger();
		QTest::qWait(30);
		QCOMPARE(normalEditor->minimapMode(), svedit::MinimapMode::Ruler);
		QCOMPARE(largeEditor->minimapMode(), svedit::MinimapMode::Off);
		QVERIFY(ruler->isChecked());

		QVERIFY(window.openPath(normalPath));
		QCOMPARE(window.currentEditor(), normalEditor);
		QCOMPARE(normalEditor->minimapMode(), svedit::MinimapMode::Ruler);
		QVERIFY(normalMinimap->isVisible());
		window.close();
	}

	void mainWindowRoutesLargeFileToVirtualView() {
		QTemporaryDir dir;
		QVERIFY(dir.isValid());
		qputenv("SVEDIT_STATE_DIR",
			QDir(dir.path()).filePath(QStringLiteral("state")).toLocal8Bit());
		const QString large = dir.filePath(QStringLiteral("plain.sv"));
		int expectedLines = 0;
		QVERIFY(writeLargeTextFile(large, &expectedLines));

		MainWindow window;
		window.setRestoreOnStartup(false);
		window.resize(1000, 700);
		window.show();
		QVERIFY(window.openPath(large));
		EditorView *editor = window.currentEditor();
		QVERIFY(editor != nullptr);
		QVERIFY(editor->isLargeFileMode());
		LargeFileView *view = editor->largeFileView();
		QVERIFY(view != nullptr);
		QVERIFY(view->isValid());
		QCOMPARE(view->languageKey(), QStringLiteral("systemverilog"));
		QVERIFY(editor->documentText().isEmpty()); // 不走整篇 QString/Scintilla
		QCOMPARE(editor->lineTextAt(0), QStringLiteral("0123456789abcdef"));
		QAction *save = window.findChild<QAction *>(QStringLiteral("actionSave"));
		QVERIFY(save != nullptr);
		QVERIFY(!save->isEnabled());

		// 同尺寸阈值下的普通文本文件仍走原有编辑路径。
		const QString small = dir.filePath(QStringLiteral("small.sv"));
		QFile smallFile(small);
		QVERIFY(smallFile.open(QIODevice::WriteOnly));
		smallFile.write("module m;\nendmodule\n");
		smallFile.close();
		QVERIFY(window.openPath(small));
		EditorView *smallEditor = window.currentEditor();
		QVERIFY(smallEditor != nullptr);
		QVERIFY(!smallEditor->isLargeFileMode());
		QVERIFY(!smallEditor->documentText().isEmpty());
		window.close();
	}

	void mainWindowRoutesLargeDumpToStyledVirtualView() {
		QTemporaryDir dir;
		QVERIFY(dir.isValid());
		qputenv("SVEDIT_STATE_DIR",
			QDir(dir.path()).filePath(QStringLiteral("state")).toLocal8Bit());
		const QString path = dir.filePath(QStringLiteral("large.dump"));
		int expectedLines = 0;
		QVERIFY(writeDumpFile(path, 16 * 1024 * 1024 + 65536, &expectedLines));

		MainWindow window;
		window.setRestoreOnStartup(false);
		window.resize(1000, 700);
		window.show();
		QVERIFY(window.openPath(path));
		EditorView *editor = window.currentEditor();
		QVERIFY(editor != nullptr);
		QVERIFY(editor->isLargeFileMode());
		LargeFileView *view = editor->largeFileView();
		QVERIFY(view != nullptr);
		QVERIFY2(view->dumpStylingEnabled(), "超过 16 MiB 的结构体转储也应保留分列着色");
		QCOMPARE(view->dumpStructure().name, QStringLiteral("Dump_Big_Tag"));
		QTRY_VERIFY_WITH_TIMEOUT(view->indexingComplete(), 15000);
		QCOMPARE(view->lineCount(), expectedLines);
		const QString dataLine = view->lineTextAt(7);
		QVERIFY(dataLine.startsWith(QStringLiteral("00000001 0 01f2 01f3")));
		auto *ruler = view->findChild<svedit::DumpColumnRuler *>();
		QTRY_VERIFY_WITH_TIMEOUT(ruler != nullptr && ruler->isVisible()
			&& !ruler->columns().isEmpty(), 2000);
		QCOMPARE(static_cast<int>(ruler->columns().size()), 4);
		window.close();
	}
};

QTEST_MAIN(TestLargeFile)
#include "tst_large_file.moc"

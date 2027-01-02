// 宏悬停“计算值”：对象式宏的常量表达式（含跨宏引用）求值并显示，
// 函数式宏/字符串不显示，引用查不到时给出提示；定义行与使用处同一口径。
#include "app/HoverTooltip.h"
#include "app/MainWindow.h"
#include "editor/EditorView.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTextBrowser>
#include <QtTest>

#include <Scintilla.h>

using svedit::EditorView;
using svedit::HoverTooltip;
using svedit::MainWindow;

namespace {

void writeText(const QString &path, const QString &text) {
	QDir().mkpath(QFileInfo(path).absolutePath());
	QFile file(path);
	QVERIFY2(file.open(QIODevice::WriteOnly), qPrintable(path));
	file.write(text.toUtf8());
	file.close();
}

void writeProject(const QString &path, const QStringList &files) {
	QStringList lines{QStringLiteral("-name demo"), QStringLiteral("-base ."),
		QStringLiteral("-workspace .")};
	for (const QString &file : files)
		lines << QStringLiteral("-file %1").arg(file);
	writeText(path, lines.join(QLatin1Char('\n')) + QLatin1Char('\n'));
}

/// 悬停 needle 首次出现的位置，返回提示窗与纯文本；失败返回 nullptr。
HoverTooltip *hoverSymbol(MainWindow &window, EditorView *editor, const QString &needle,
	QString *plainOut) {
	const QString text = editor->documentText();
	const int charIndex = text.indexOf(needle);
	if (charIndex < 0)
		return nullptr;
	const int pos = static_cast<int>(text.left(charIndex).toUtf8().size());
	const int x = static_cast<int>(editor->send(SCI_POINTXFROMPOSITION, 0, pos)) + 2;
	const int y = static_cast<int>(editor->send(SCI_POINTYFROMPOSITION, 0, pos)) + 2;
	QTest::mouseMove(editor->viewport(), QPoint(2, 2));
	QTest::qWait(20);
	QTest::mouseMove(editor->viewport(), QPoint(x, y));
	QTest::qWait(1300);
	HoverTooltip *tip = window.findChild<HoverTooltip *>();
	if (!tip || !tip->isVisible())
		return nullptr;
	if (plainOut) {
		auto *browser = tip->findChild<QTextBrowser *>(QStringLiteral("hoverTooltipBrowser"));
		*plainOut = browser ? browser->toPlainText() : QString();
	}
	return tip;
}

void saveShot(HoverTooltip *tip, const QString &name) {
	const QString path = QDir::temp().filePath(name);
	if (tip->grab().save(path))
		qInfo() << "宏悬停渲染图:" << path << "尺寸" << tip->size();
}

} // namespace

class TestMacroValueHover : public QObject {
	Q_OBJECT

private slots:
	void tooltipShowsComputedMacroValues() {
		QTemporaryDir dir;
		QVERIFY(dir.isValid());
		const QString stateDir = QDir(dir.path()).filePath(QStringLiteral("state"));
		QVERIFY(QDir().mkpath(stateDir));
		qputenv("SVEDIT_STATE_DIR", stateDir.toLocal8Bit());
		const QString root = dir.path();
		writeText(QDir(root).filePath(QStringLiteral("pic_defs.vh")), QStringLiteral(
			"`define PIC_START 0\n"
			"`define PIC_W 15\n"
			"`define PIC_END (`PIC_START + `PIC_W)\n"
			"`define PIC_NEXT `PIC_END\n"
			"`define PIC_ADDR (32'h4000_0000 | (`PIC_NEXT << 16))\n"
			"`define PIC_STR \"hello\"\n"
			"`define PIC_FN(x) ((x) + 1)\n"
			"`define PIC_BAD (`PIC_NOT_DEFINED + 1)\n"));
		writeText(QDir(root).filePath(QStringLiteral("top.sv")), QStringLiteral(
			"module top;\n"
			"  localparam int A = `PIC_NEXT;\n"
			"  localparam int B = `PIC_ADDR;\n"
			"  localparam int C = `PIC_STR;\n"
			"  localparam int D = `PIC_BAD;\n"
			"endmodule\n"));
		const QString projectPath = QDir(root).filePath(QStringLiteral("demo.svedit-project"));
		writeProject(projectPath, {QStringLiteral("pic_defs.vh"), QStringLiteral("top.sv")});

		MainWindow window;
		window.setRestoreOnStartup(false);
		window.resize(1200, 800);
		window.show();
		QString error;
		QVERIFY2(window.openProject(projectPath, &error), qPrintable(error));
		QVERIFY(window.openPath(QDir(root).filePath(QStringLiteral("top.sv"))));
		EditorView *editor = window.currentEditor();
		QVERIFY(editor != nullptr);
		editor->setFocus();
		QTest::qWait(30);

		// 使用处：跨文件链式引用按 F3 同一口径展开。
		QString plain;
		HoverTooltip *tip = hoverSymbol(window, editor, QStringLiteral("`PIC_NEXT"), &plain);
		QVERIFY(tip != nullptr);
		QVERIFY2(plain.contains(QStringLiteral("计算值：15（0xF）")), qPrintable(plain));

		tip = hoverSymbol(window, editor, QStringLiteral("`PIC_ADDR"), &plain);
		QVERIFY(tip != nullptr);
		QVERIFY2(plain.contains(QStringLiteral("计算值：1074724864（0x400F0000）")),
			qPrintable(plain));

		// 字符串宏：仍显示宏值，但不硬凑一个数。
		tip = hoverSymbol(window, editor, QStringLiteral("`PIC_STR"), &plain);
		QVERIFY(tip != nullptr);
		QVERIFY2(plain.contains(QStringLiteral("值：")), qPrintable(plain));
		QVERIFY2(!plain.contains(QStringLiteral("计算值")), qPrintable(plain));

		// 引用查找不到：明确说哪个宏没找到，而不是沉默或猜值。
		tip = hoverSymbol(window, editor, QStringLiteral("`PIC_BAD"), &plain);
		QVERIFY(tip != nullptr);
		QVERIFY2(plain.contains(QStringLiteral("无法展开")), qPrintable(plain));
		QVERIFY2(plain.contains(QStringLiteral("PIC_NOT_DEFINED")), qPrintable(plain));

		// 定义行：不依赖反引号，同样按文件内宏链求值。
		QVERIFY(window.openPath(QDir(root).filePath(QStringLiteral("pic_defs.vh"))));
		editor = window.currentEditor();
		QVERIFY(editor != nullptr);
		editor->setFocus();
		QTest::qWait(30);
		tip = hoverSymbol(window, editor, QStringLiteral("PIC_END"), &plain);
		QVERIFY(tip != nullptr);
		QVERIFY2(plain.contains(QStringLiteral("计算值：15（0xF）")), qPrintable(plain));
		saveShot(tip, QStringLiteral("svedit-macro-value-hover.png"));

		// 函数式宏不展开：不显示计算值，也不把它当对象式宏求值。
		tip = hoverSymbol(window, editor, QStringLiteral("PIC_FN"), &plain);
		QVERIFY(tip != nullptr);
		QVERIFY2(!plain.contains(QStringLiteral("计算值")), qPrintable(plain));

		// define 行上方的宏值提示：大纲刷新（300ms）后推送到编辑器。
		QTest::qWait(450);
		const auto hints = editor->macroValueHints();
		QVERIFY2(!hints.isEmpty(), "应在 define 行上方生成宏值提示");
		bool foundEnd = false;
		for (const auto &hint : hints) {
			if (hint.name != QStringLiteral("PIC_END"))
				continue;
			foundEnd = true;
			QCOMPARE(hint.line, 2);
			QCOMPARE(hint.value, QStringLiteral("15"));
			QCOMPARE(hint.refs.size(), 2);
			QCOMPARE(hint.refs.at(0).value, QStringLiteral("0"));
			QCOMPARE(hint.refs.at(1).value, QStringLiteral("15"));
		}
		QVERIFY2(foundEnd, "PIC_END 应有提示");
		auto *overlay = editor->findChild<QWidget *>(QStringLiteral("conditionalOverlay"));
		QVERIFY(overlay && overlay->isVisible());
		const int heightWithHints = static_cast<int>(editor->send(SCI_TEXTHEIGHT, 0));
		editor->setMacroValueHints({});
		QTest::qWait(20);
		const int heightWithoutHints = static_cast<int>(editor->send(SCI_TEXTHEIGHT, 0));
		QVERIFY2(heightWithHints > heightWithoutHints,
			qPrintable(QStringLiteral("%1 vs %2").arg(heightWithHints).arg(heightWithoutHints)));
	}

	void standaloneHeaderDeclarationShowsComputedValue() {
		// 不打开项目时文件不在索引里，悬停 define 行仍要能按本文件宏表求值。
		QTemporaryDir dir;
		QVERIFY(dir.isValid());
		const QString stateDir = QDir(dir.path()).filePath(QStringLiteral("state"));
		QVERIFY(QDir().mkpath(stateDir));
		qputenv("SVEDIT_STATE_DIR", stateDir.toLocal8Bit());
		const QString path = QDir(dir.path()).filePath(QStringLiteral("solo_defs.vh"));
		writeText(path, QStringLiteral(
			"`ifdef SOLO_NEVER\n"
			"`define SOLO_A 99\n"
			"`else\n"
			"`define SOLO_A 3\n"
			"`endif\n"
			"`define SOLO_B 4\n"
			"`define SOLO_END (`SOLO_A + `SOLO_B)\n"
			"localparam int X = `SOLO_END;\n"));

		MainWindow window;
		window.setRestoreOnStartup(false);
		window.resize(1000, 700);
		window.show();
		QVERIFY(window.openPath(path));
		EditorView *editor = window.currentEditor();
		QVERIFY(editor != nullptr);
		editor->setFocus();
		QTest::qWait(30);

		QString plain;
		HoverTooltip *tip = hoverSymbol(window, editor, QStringLiteral("SOLO_END"), &plain);
		QVERIFY(tip != nullptr);
		QVERIFY2(plain.contains(QStringLiteral("计算值：7（0x7）")), qPrintable(plain));

		// 同一文件里的反引号引用同样可解析（没有工程索引兜底）。
		tip = hoverSymbol(window, editor, QStringLiteral("`SOLO_END"), &plain);
		QVERIFY(tip != nullptr);
		QVERIFY2(plain.contains(QStringLiteral("计算值：7（0x7）")), qPrintable(plain));
	}
};

QTEST_MAIN(TestMacroValueHover)
#include "tst_macro_value_hover.moc"

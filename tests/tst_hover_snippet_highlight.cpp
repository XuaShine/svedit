// 主窗口悬停弹窗里的代码行（签名/detail 行）与编辑器同源着色。
#include "app/HoverTooltip.h"
#include "app/MainWindow.h"
#include "app/Theme.h"
#include "editor/EditorView.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTextBrowser>
#include <QtTest>

using namespace svedit;

namespace {

void writeText(const QString &path, const QString &text) {
	QFile file(path);
	QVERIFY2(file.open(QIODevice::WriteOnly | QIODevice::Truncate), qPrintable(path));
	file.write(text.toUtf8());
}

/// 把光标移到 needle 上并等悬停计时器出窗（沿用 tst_duplicate_module_notice 的做法）。
HoverTooltip *hoverSymbol(MainWindow &window, EditorView *editor, const QString &needle,
	QString *plainOut, QString *htmlOut, int occurrence = 0) {
	const QString text = editor->documentText();
	int charIndex = -1;
	for (int i = 0; i <= occurrence; ++i) {
		charIndex = text.indexOf(needle, charIndex + 1);
		if (charIndex < 0)
			return nullptr;
	}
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
	auto *browser = tip->findChild<QTextBrowser *>(QStringLiteral("hoverTooltipBrowser"));
	if (plainOut)
		*plainOut = browser ? browser->toPlainText() : QString();
	if (htmlOut)
		*htmlOut = browser ? browser->toHtml() : QString();
	return tip;
}

} // namespace

class TestHoverSnippetHighlight : public QObject {
	Q_OBJECT
private slots:

	/// 悬停 function 名：签名行里的 function/input 必须是关键字色，而不是整行正文色。
	void routineHoverSignatureUsesLexerColors() {
		QTemporaryDir dir;
		QVERIFY(dir.isValid());
		qputenv("SVEDIT_STATE_DIR", QDir(dir.path()).filePath(QStringLiteral("state")).toLocal8Bit());
		const QString root = dir.path();
		writeText(QDir(root).filePath(QStringLiteral("demo.sv")), QStringLiteral(
			"module demo;\n"
			"  // 计算函数\n"
			"  function automatic int add_one(input int value);\n"
			"    add_one = value + 1;\n"
			"  endfunction\n"
			"endmodule\n"));

		MainWindow window;
		window.setRestoreOnStartup(false);
		window.resize(1200, 800);
		window.show();
		QVERIFY(window.openPath(QDir(root).filePath(QStringLiteral("demo.sv"))));
		EditorView *editor = window.currentEditor();
		QVERIFY(editor != nullptr);
		editor->setFocus();
		QTest::qWait(30);

		QString plain;
		QString html;
		HoverTooltip *tip = hoverSymbol(window, editor, QStringLiteral("add_one"), &plain, &html);
		QVERIFY2(tip != nullptr, "悬停应弹出例程签名提示");
		QVERIFY2(plain.contains(QStringLiteral("function")), qPrintable(plain));

		const EditorThemeColors &colors = themeById(QStringLiteral("light")).editor;
		const QString keywordHex = colors.keyword.name();
		QVERIFY2(!keywordHex.isEmpty(), qPrintable(keywordHex));
		QVERIFY2(html.contains(keywordHex, Qt::CaseInsensitive),
			qPrintable(QStringLiteral("签名行缺少关键字色 %1：%2").arg(keywordHex, html)));
		// 注释行仍走注释色（上一行注释也会带进弹窗）。
		QVERIFY2(html.contains(colors.comment.name(), Qt::CaseInsensitive)
			|| html.contains(colors.commentDoc.name(), Qt::CaseInsensitive),
			qPrintable(html));
	}

	/// 悬停信号使用处：注释取自定义行（上方与行尾），而不是使用处旁边的注释。
	void signalHoverCommentComesFromDefinitionNotUsageLine() {
		QTemporaryDir dir;
		QVERIFY(dir.isValid());
		qputenv("SVEDIT_STATE_DIR", QDir(dir.path()).filePath(QStringLiteral("state3")).toLocal8Bit());
		const QString root = dir.path();
		writeText(QDir(root).filePath(QStringLiteral("sig.sv")), QStringLiteral(
			"module sig;\n"
			"  // 定义处注释：数据有效\n"
			"  wire data_valid; // 定义行尾说明\n"
			"  // 使用处无关注释\n"
			"  assign q = data_valid;\n"
			"endmodule\n"));

		MainWindow window;
		window.setRestoreOnStartup(false);
		window.resize(1200, 800);
		window.show();
		QVERIFY(window.openPath(QDir(root).filePath(QStringLiteral("sig.sv"))));
		EditorView *editor = window.currentEditor();
		QVERIFY(editor != nullptr);
		editor->setFocus();
		QTest::qWait(30);

		QString plain;
		QString html;
		HoverTooltip *tip = hoverSymbol(window, editor, QStringLiteral("data_valid"),
			&plain, &html, 1);
		QVERIFY2(tip != nullptr, "使用处悬停应弹出信号定义提示");
		QVERIFY2(plain.contains(QStringLiteral("定义处注释：数据有效")),
			qPrintable(plain));
		QVERIFY2(plain.contains(QStringLiteral("定义行尾说明")), qPrintable(plain));
		QVERIFY2(!plain.contains(QStringLiteral("使用处无关注释")), qPrintable(plain));
	}

	/// 连续多行 // 注释属于同一段定义说明，悬停要全部显示且注释前不留空白。
	void consecutiveLineCommentsAboveDefinitionAllShown() {
		QTemporaryDir dir;
		QVERIFY(dir.isValid());
		qputenv("SVEDIT_STATE_DIR",
			QDir(dir.path()).filePath(QStringLiteral("state4")).toLocal8Bit());
		const QString root = dir.path();
		writeText(QDir(root).filePath(QStringLiteral("sig2.sv")), QStringLiteral(
			"module sig2;\n"
			"  // 第一行说明：数据有效\n"
			"  // 第二行说明：低位在低位\n"
			"  input [4:0] idx;\n"
			"endmodule\n"));

		MainWindow window;
		window.setRestoreOnStartup(false);
		window.resize(1200, 800);
		window.show();
		QVERIFY(window.openPath(QDir(root).filePath(QStringLiteral("sig2.sv"))));
		EditorView *editor = window.currentEditor();
		QVERIFY(editor != nullptr);
		editor->setFocus();
		QTest::qWait(30);

		QString plain;
		QString html;
		HoverTooltip *tip = hoverSymbol(window, editor, QStringLiteral("idx"),
			&plain, &html);
		QVERIFY2(tip != nullptr, "悬停应弹出端口定义提示");
		QVERIFY2(plain.contains(QStringLiteral("第一行说明：数据有效")), qPrintable(plain));
		QVERIFY2(plain.contains(QStringLiteral("第二行说明：低位在低位")), qPrintable(plain));
		QVERIFY2(!plain.contains(QStringLiteral("\n\n")), qPrintable(plain));
		QVERIFY2(!html.contains(QStringLiteral("<hr"), Qt::CaseInsensitive), qPrintable(html));
	}

	/// 非 HDL 文档的悬停内容保持纯文本，不被半截高亮。
	void nonHdlHoverStaysPlainText() {
		QTemporaryDir dir;
		QVERIFY(dir.isValid());
		qputenv("SVEDIT_STATE_DIR", QDir(dir.path()).filePath(QStringLiteral("state2")).toLocal8Bit());
		const QString root = dir.path();
		const QString listPath = QDir(root).filePath(QStringLiteral("demo.f"));
		writeText(listPath, QStringLiteral("+incdir+./rtl\n./rtl/top.v\n"));

		MainWindow window;
		window.setRestoreOnStartup(false);
		window.resize(1200, 800);
		window.show();
		QVERIFY(window.openPath(listPath));
		EditorView *editor = window.currentEditor();
		QVERIFY(editor != nullptr);
		editor->setFocus();
		QTest::qWait(30);

		QString plain;
		QString html;
		HoverTooltip *tip = hoverSymbol(window, editor, QStringLiteral("top"), &plain, &html);
		if (!tip)
			QSKIP("文件列表项没有悬停弹窗，本用例只验证出现弹窗时不着色");
		const EditorThemeColors &colors = themeById(QStringLiteral("light")).editor;
		QVERIFY2(!html.contains(colors.keyword.name(), Qt::CaseInsensitive), qPrintable(html));
	}
};

QTEST_MAIN(TestHoverSnippetHighlight)

#include "tst_hover_snippet_highlight.moc"

// 状态跳转图视窗：默认环路布局、默认序号模式、三档切换、信息窗、弹窗→标签页。
#include "app/Theme.h"
#include "diagram/StateGraphView.h"
#include "diagram/StateMachinePanel.h"
#include "hdl/CaseGraph.h"

#include <QCheckBox>
#include <QElapsedTimer>
#include <QComboBox>
#include <QHash>
#include <QLabel>
#include <QPushButton>
#include <QSignalSpy>
#include <QToolButton>
#include <QTreeWidget>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>
#include <QtTest>

using namespace svedit;

namespace {

const QString kFsm = QStringLiteral(
	"module m;\n"
	"always_comb begin\n"
	"  case (state)\n"
	"    IDLE: state_n = en ? RUN : IDLE;\n"
	"    RUN: if (done) state_n = IDLE;\n"
	"    default: state_n = RUN;\n"
	"  endcase\n"
	"end\n"
	"endmodule\n");

hdl::StateGraph loopGraph()
{
	hdl::StateGraph graph;
	graph.selector = QStringLiteral("state");
	graph.headerLine = 3;
	graph.signal = QStringLiteral("state_n");
	const auto node = [&](const QString &name, int line, const QString &tag = QString()) {
		hdl::StateNode item;
		item.name = name;
		item.line = line;
		item.tag = tag;
		item.explicitItem = true;
		graph.nodes.append(item);
	};
	node(QStringLiteral("SB_IDLE"), 4);
	node(QStringLiteral("SB_PREP"), 7);
	node(QStringLiteral("SB_MBSTART"), 10);
	node(QStringLiteral("SB_WAITMBDONE"), 13);
	node(QStringLiteral("SB_MBLP2START"), 22);
	node(QStringLiteral("SB_WAITMBLP2DONE"), 25);
	node(QStringLiteral("SB_CLEAN"), 30, QStringLiteral("default"));
	const auto edge = [&](int from, int to, const QString &condition, int line) {
		hdl::StateEdge item;
		item.from = from;
		item.to = to;
		item.condition = condition;
		item.line = line;
		graph.edges.append(item);
	};
	edge(0, 1, QStringLiteral("RX0C08_EN"), 5);
	edge(1, 2, QStringLiteral("SB_PREP_rdy"), 8);
	edge(2, 3, QStringLiteral("(~mbfifo_empty)&(~MBstart_stall)"), 11);
	edge(3, 4, QStringLiteral("MBLOOP_Done & need_loop_inPicBot"), 15);
	edge(3, 6, QStringLiteral("MBLOOP_Done & !need_loop_inPicBot & MB_islastInSB"), 17);
	edge(3, 2, QStringLiteral("MBLOOP_Done & !need_loop_inPicBot & !MB_islastInSB"), 19);
	edge(4, 5, QStringLiteral("(~MBstart_stall)"), 23);
	edge(5, 6, QStringLiteral("MBLOOP_Done & MB_islastInSB"), 27);
	edge(5, 2, QStringLiteral("MBLOOP_Done & !MB_islastInSB"), 28);
	edge(6, 0, QStringLiteral("SB_cleanDone"), 31);
	return graph;
}

hdl::StateGraph denseGraph(bool withSelfLoop, bool withValues = false)
{
	hdl::StateGraph graph;
	graph.selector = QStringLiteral("state");
	graph.headerLine = 2;
	graph.signal = QStringLiteral("state_n");
	const int count = 12;
	for (int i = 0; i < count; ++i) {
		hdl::StateNode item;
		item.name = QStringLiteral("S%1").arg(i);
		item.line = 3 + i;
		item.explicitItem = true;
		if (withValues)
			item.value = QString::number(i * 2);
		graph.nodes.append(item);
	}
	const auto edge = [&](int from, int to, const QString &condition) {
		hdl::StateEdge item;
		item.from = from;
		item.to = to;
		item.condition = condition;
		item.line = 20 + int(graph.edges.size());
		graph.edges.append(item);
	};
	for (int i = 0; i < count; ++i) {
		edge(i, (i + 1) % count, QStringLiteral("next_%1").arg(i));
		edge(i, (i + 2) % count, QStringLiteral("skip_%1").arg(i));
	}
	edge(0, 3, QStringLiteral("out_extra"));
	edge(5, 0, QStringLiteral("in_extra_a"));
	edge(6, 0, QStringLiteral("in_extra_b"));
	if (withSelfLoop)
		edge(0, 0, QStringLiteral("hold"));
	return graph;
}

hdl::StateGraph parallelGraph()
{
	hdl::StateGraph graph;
	graph.selector = QStringLiteral("state");
	graph.headerLine = 2;
	graph.signal = QStringLiteral("state_n");
	const QString names[] = {
		QStringLiteral("IDLE"), QStringLiteral("RUN"), QStringLiteral("WAIT"),
		QStringLiteral("DONE"), QStringLiteral("ERR"), QStringLiteral("HOLD")};
	for (int i = 0; i < 6; ++i) {
		hdl::StateNode item;
		item.name = names[i];
		item.value = QString::number(i);
		item.line = 3 + i;
		item.explicitItem = true;
		graph.nodes.append(item);
	}
	const auto edge = [&](int from, int to, const QString &condition) {
		hdl::StateEdge item;
		item.from = from;
		item.to = to;
		item.condition = condition;
		item.line = 20 + int(graph.edges.size());
		graph.edges.append(item);
	};
	edge(0, 1, QStringLiteral("par_alpha"));
	edge(0, 1, QStringLiteral("par_beta"));
	edge(0, 1, QStringLiteral("par_gamma"));
	edge(0, 1, QStringLiteral("par_delta"));
	edge(1, 0, QStringLiteral("back_one"));
	edge(0, 2, QStringLiteral("two_a"));
	edge(0, 2, QStringLiteral("two_b"));
	edge(0, 3, QStringLiteral("three_a"));
	edge(4, 0, QStringLiteral("in_alpha"));
	edge(4, 0, QStringLiteral("in_beta"));
	edge(4, 0, QStringLiteral("in_gamma"));
	edge(1, 2, QStringLiteral("chain_12"));
	edge(2, 5, QStringLiteral("chain_25"));
	edge(3, 5, QStringLiteral("chain_35"));
	return graph;
}

hdl::StateGraph loopGraphWithParallel()
{
	hdl::StateGraph graph = loopGraph();
	const auto edge = [&](int from, int to, const QString &condition, int line) {
		hdl::StateEdge item;
		item.from = from;
		item.to = to;
		item.condition = condition;
		item.line = line;
		graph.edges.append(item);
	};
	edge(0, 1, QStringLiteral("ALT_A"), 40);
	edge(0, 1, QStringLiteral("ALT_B"), 41);
	edge(0, 1, QStringLiteral("ALT_C"), 42);
	return graph;
}

QVector<QVector<int>> visualEdgeGroups(const hdl::StateGraph &graph)
{
	QVector<QVector<int>> groups;
	QHash<QPair<int, int>, int> position;
	const int nodeCount = int(graph.nodes.size());
	for (int i = 0; i < graph.edges.size(); ++i) {
		const hdl::StateEdge &edge = graph.edges.at(i);
		if (edge.from < 0 || edge.from >= nodeCount || edge.to < 0
			|| edge.to >= nodeCount || edge.from == edge.to)
			continue;
		const QPair<int, int> key(edge.from, edge.to);
		const auto it = position.constFind(key);
		if (it == position.constEnd()) {
			position.insert(key, groups.size());
			groups.append(QVector<int>{i});
		} else {
			groups[it.value()].append(i);
		}
	}
	return groups;
}

hdl::StateGraph simpleOverlapGraph()
{
	hdl::StateGraph graph;
	graph.selector = QStringLiteral("state");
	graph.headerLine = 2;
	graph.signal = QStringLiteral("state_n");
	for (int i = 0; i < 8; ++i) {
		hdl::StateNode item;
		item.name = QStringLiteral("N%1").arg(i);
		item.line = 3 + i;
		item.explicitItem = true;
		graph.nodes.append(item);
	}
	const auto edge = [&](int from, int to, const QString &condition) {
		hdl::StateEdge item;
		item.from = from;
		item.to = to;
		item.condition = condition;
		item.line = 20 + int(graph.edges.size());
		graph.edges.append(item);
	};
	for (int i = 0; i < 7; ++i)
		edge(i, i + 1, QStringLiteral("chain_%1").arg(i));
	edge(0, 2, QStringLiteral("top_skip_a"));
	edge(0, 3, QStringLiteral("top_skip_b"));
	edge(0, 5, QStringLiteral("cross_a"));
	edge(4, 1, QStringLiteral("cross_b"));
	edge(4, 6, QStringLiteral("bottom_skip_a"));
	edge(7, 5, QStringLiteral("bottom_skip_b"));
	return graph;
}

hdl::StateGraph sccChainGraph()
{
	hdl::StateGraph graph;
	graph.selector = QStringLiteral("state");
	graph.headerLine = 2;
	graph.signal = QStringLiteral("state_n");
	for (int i = 0; i < 8; ++i) {
		hdl::StateNode item;
		item.name = QStringLiteral("STEP%1").arg(i);
		item.line = 3 + i;
		item.explicitItem = true;
		graph.nodes.append(item);
	}
	const auto edge = [&](int from, int to, const QString &condition) {
		hdl::StateEdge item;
		item.from = from;
		item.to = to;
		item.condition = condition;
		item.line = 20 + int(graph.edges.size());
		graph.edges.append(item);
	};
	for (int i = 0; i + 1 < 8; ++i)
		edge(i, i + 1, QStringLiteral("go_%1").arg(i));
	edge(0, 2, QStringLiteral("skip_a"));
	edge(2, 5, QStringLiteral("skip_b"));
	edge(5, 7, QStringLiteral("skip_c"));
	return graph;
}

hdl::StateGraph sccFocusCrossingGraph()
{
	hdl::StateGraph graph;
	graph.selector = QStringLiteral("FETCH_ST");
	graph.headerLine = 235;
	graph.signal = QStringLiteral("FETCH_ST_NXT");
	const QStringList names = {
		QStringLiteral("ST_IDLE"), QStringLiteral("ST_PF_F0"), QStringLiteral("ST_PF_F1"),
		QStringLiteral("ST_PF_F2"), QStringLiteral("ST_PF_F4"), QStringLiteral("ST_WAIT_FWD")};
	for (int i = 0; i < names.size(); ++i) {
		hdl::StateNode item;
		item.name = names.at(i);
		item.line = 236 + i;
		item.explicitItem = true;
		if (i == 5)
			item.tag = QStringLiteral("default");
		graph.nodes.append(item);
	}
	const auto edge = [&](int from, int to, const QString &condition) {
		hdl::StateEdge item;
		item.from = from;
		item.to = to;
		item.condition = condition;
		item.line = 240 + int(graph.edges.size());
		graph.edges.append(item);
	};
	edge(0, 5, QStringLiteral("left_chroma"));
	edge(0, 4, QStringLiteral("lefttop_luma"));
	edge(0, 1, QStringLiteral("left_luma"));
	edge(0, 2, QStringLiteral("col2_chroma"));
	edge(0, 3, QStringLiteral("right_hit"));
	edge(5, 0, QStringLiteral("fwd_done"));
	return graph;
}

hdl::StateGraph densePhaseGraph()
{
	hdl::StateGraph graph;
	graph.selector = QStringLiteral("state");
	graph.headerLine = 2;
	graph.signal = QStringLiteral("state_n");
	const QStringList names = {
		QStringLiteral("WAIT_L"), QStringLiteral("DB_TOP_L"), QStringLiteral("W1_L"),
		QStringLiteral("W2_L"), QStringLiteral("DB_BOT_L"), QStringLiteral("W3_L"),
		QStringLiteral("W4_L"), QStringLiteral("WAIT_R"), QStringLiteral("DB_TOP_R"),
		QStringLiteral("W1_R"), QStringLiteral("W2_R"), QStringLiteral("DB_BOT_R"),
		QStringLiteral("W3_R"), QStringLiteral("W4_R"), QStringLiteral("TOP0"),
		QStringLiteral("TOP1"), QStringLiteral("TOP2")};
	for (int i = 0; i < names.size(); ++i) {
		hdl::StateNode item;
		item.name = names.at(i);
		item.line = 3 + i;
		item.explicitItem = true;
		graph.nodes.append(item);
	}
	const auto edge = [&](int from, int to, const QString &condition) {
		hdl::StateEdge item;
		item.from = from;
		item.to = to;
		item.condition = condition;
		item.line = 30 + int(graph.edges.size());
		graph.edges.append(item);
	};
	const int count = int(names.size());
	for (int step = 1; step <= 6; ++step) {
		for (int i = 0; i < count; ++i)
			edge(i, (i + step * 3) % count, QStringLiteral("cond_%1_%2").arg(i).arg(step));
	}
	return graph;
}

qreal relativeLuminance(const QColor &color)
{
	const auto linear = [](qreal channel) {
		return channel <= 0.04045 ? channel / 12.92
			: std::pow((channel + 0.055) / 1.055, 2.4);
	};
	return 0.2126 * linear(color.redF()) + 0.7152 * linear(color.greenF())
		+ 0.0722 * linear(color.blueF());
}

qreal contrastRatio(const QColor &a, const QColor &b)
{
	const qreal la = relativeLuminance(a);
	const qreal lb = relativeLuminance(b);
	return la > lb ? (la + 0.05) / (lb + 0.05) : (lb + 0.05) / (la + 0.05);
}

} // namespace

class TestStateGraph : public QObject {
	Q_OBJECT

private slots:
	void defaultLayoutIsLoopAndComboSitsLeftOfCondition() {
		const hdl::StateGraph graph = loopGraph();
		diagram::StateGraphView view(graph, QStringLiteral("m.sv"),
			QStringLiteral("sepia"));
		QCOMPARE(view.layoutMode(), static_cast<int>(diagram::StateGraphView::LoopLayout));
		QVERIFY(view.loopLayoutActive());
		auto *layoutCombo = view.findChild<QComboBox *>(QStringLiteral("stateGraphLayout"));
		auto *modeCombo = view.findChild<QComboBox *>(QStringLiteral("stateGraphMode"));
		QVERIFY(layoutCombo && modeCombo);
		QCOMPARE(layoutCombo->currentIndex(), 1);
		QCOMPARE(layoutCombo->itemText(0), QStringLiteral("简单布局"));
		QCOMPARE(layoutCombo->itemText(1), QStringLiteral("环路布局"));
		QCOMPARE(layoutCombo->itemText(2), QStringLiteral("SCC 布局"));
		QCOMPARE(layoutCombo->count(), 3);
		view.resize(1000, 660);
		view.show();
		QTest::qWait(30);
		QVERIFY(layoutCombo->mapTo(&view, QPoint(0, 0)).x()
			< modeCombo->mapTo(&view, QPoint(0, 0)).x());
		view.setLayoutMode(diagram::StateGraphView::SimpleLayout);
		QCOMPARE(view.layoutMode(), static_cast<int>(diagram::StateGraphView::SimpleLayout));
		QVERIFY(!view.loopLayoutActive());
		QVERIFY(!view.sccLayoutActive());
		QVERIFY(!view.grab().isNull());
		view.setLayoutMode(diagram::StateGraphView::LoopLayout);
		QVERIFY(view.loopLayoutActive());
		view.setLayoutMode(diagram::StateGraphView::SccLayout);
		QCOMPARE(view.layoutMode(), static_cast<int>(diagram::StateGraphView::SccLayout));
		QVERIFY(view.sccLayoutActive());
		QVERIFY(!view.loopLayoutActive());
		QVERIFY(!view.grab().isNull());
	}

	/// 深色主题的 palette(Mid) 与画布/面板底色几乎同色（One Dark 对比度 1.0），
	/// 状态框和阶段框线框会直接消失；边线必须按对比度推导，且直接启动与运行时切主题都成立。
	void borderColorKeepsBoxesVisibleInAllThemes() {
		const hdl::StateGraph graph = loopGraph();
		diagram::StateGraphView view(graph, QStringLiteral("m.sv"),
			QStringLiteral("light"));
		view.resize(900, 560);
		view.show();
		QTest::qWait(30);
		for (const Theme &theme : themes()) {
			view.applyTheme(theme.id);
			const QColor border = view.borderColor();
			QVERIFY(border.isValid());
			const QColor background = theme.editor.background;
			const QColor panel = theme.palette.color(QPalette::Base);
			const bool dark = relativeLuminance(background) < 0.5;
			const qreal minContrast = dark ? 1.95 : 1.35;
			const qreal onBackground = contrastRatio(border, background);
			const qreal onPanel = contrastRatio(border, panel);
			QVERIFY2(onBackground >= minContrast && onPanel >= minContrast,
				qPrintable(QStringLiteral(
					"主题 %1 框线 %2 对比度不足：画布底 %3、面板底 %4（需要 >= %5）")
					.arg(theme.id, border.name())
					.arg(onBackground, 0, 'f', 2)
					.arg(onPanel, 0, 'f', 2)
					.arg(minContrast, 0, 'f', 2)));
		}
		const Theme &oneDark = themeById(QStringLiteral("one-dark"));
		diagram::StateGraphView direct(graph, QStringLiteral("m.sv"), oneDark.id);
		direct.resize(900, 560);
		direct.show();
		QTest::qWait(30);
		const QColor directBorder = direct.borderColor();
		QVERIFY(contrastRatio(directBorder, oneDark.editor.background) >= 1.95);
		QVERIFY(contrastRatio(directBorder,
			oneDark.palette.color(QPalette::Base)) >= 1.95);
	}

	void denseGraphAutoSelectsSccAndSkipsSelfLoops() {
		const hdl::StateGraph graph = denseGraph(true);
		const int selfEdge = int(graph.edges.size()) - 1;
		diagram::StateGraphView view(graph, QStringLiteral("dense.sv"),
			QStringLiteral("sepia"));
		QCOMPARE(view.layoutMode(), static_cast<int>(diagram::StateGraphView::SccLayout));
		QVERIFY(view.sccLayoutActive());
		QVERIFY(!view.loopLayoutActive());
		auto *layoutCombo = view.findChild<QComboBox *>(QStringLiteral("stateGraphLayout"));
		QVERIFY(layoutCombo);
		QCOMPARE(layoutCombo->currentIndex(), 2);
		QCOMPARE(view.visibleEdgeCount(), int(graph.edges.size()) - 1);
		QVERIFY(!view.edgeVisible(selfEdge));
		view.resize(1200, 800);
		view.show();
		QTest::qWait(30);
		QVector<QRectF> rects;
		for (int i = 0; i < graph.nodes.size(); ++i) {
			const QRectF rect = view.nodeRect(i);
			QVERIFY(rect.isValid());
			QVERIFY(rect.width() > 0 && rect.height() > 0);
			for (const QRectF &other : rects)
				QVERIFY(!rect.intersects(other));
			rects.append(rect);
		}
		QVERIFY(!view.grab().isNull());
	}

	void focusSingleClickCyclesDirectionsAndKeepsFocusOnEdgeClick() {
		const hdl::StateGraph graph = denseGraph(true);
		const QVector<QVector<int>> groups = visualEdgeGroups(graph);
		int expectedVisible = 0;
		int inEdge = -1;
		int outEdge = -1;
		int hiddenEdge = -1;
		for (const QVector<int> &group : groups) {
			const int rep = group.first();
			const hdl::StateEdge &edge = graph.edges.at(rep);
			if (edge.from != 0 && edge.to != 0) {
				if (hiddenEdge < 0)
					hiddenEdge = rep;
				continue;
			}
			++expectedVisible;
			if (edge.to == 0 && inEdge < 0)
				inEdge = rep;
			if (edge.from == 0
				&& (outEdge < 0 || edge.condition == QStringLiteral("out_extra")))
				outEdge = rep;
		}
		QVERIFY(inEdge >= 0 && outEdge >= 0 && hiddenEdge >= 0);
		diagram::StateGraphView view(graph, QStringLiteral("dense.sv"),
			QStringLiteral("sepia"));
		view.setTabMode(true);
		view.resize(1200, 800);
		view.show();
		QTest::qWait(30);
		auto *canvas = view.findChild<QWidget *>(QStringLiteral("stateGraphCanvas"));
		QVERIFY(canvas);
		QSignalSpy branchSpy(&view, SIGNAL(branchActivated(int)));
		const auto nodePoint = [&](int node) {
			return canvas->mapFrom(&view, view.nodeCenterInView(node));
		};
		// 单击状态框即进入唯一的聚焦模式，默认进出线同时显示。
		QTest::mouseClick(canvas, Qt::LeftButton, Qt::NoModifier, nodePoint(0));
		QCOMPARE(branchSpy.count(), 0);
		QCOMPARE(view.focusedNode(), 0);
		QCOMPARE(view.focusStep(), 3);
		QVERIFY(view.focusModeActive());
		QCOMPARE(view.visibleEdgeCount(), expectedVisible);
		QVERIFY(view.edgeVisible(inEdge));
		QVERIFY(view.edgeVisible(outEdge));
		QVERIFY(!view.edgeVisible(hiddenEdge));

		// 再点聚焦框只切高亮方向，不影响哪些相关线可见。
		QTest::mouseClick(canvas, Qt::LeftButton, Qt::NoModifier, nodePoint(0));
		QCOMPARE(view.focusStep(), 1);
		QCOMPARE(view.visibleEdgeCount(), expectedVisible);
		QVERIFY(view.edgeVisible(inEdge));
		QVERIFY(view.edgeVisible(outEdge));
		QTest::mouseClick(canvas, Qt::LeftButton, Qt::NoModifier, nodePoint(0));
		QCOMPARE(view.focusStep(), 2);
		QCOMPARE(view.visibleEdgeCount(), expectedVisible);
		QVERIFY(view.edgeVisible(inEdge));
		QVERIFY(view.edgeVisible(outEdge));
		QTest::mouseClick(canvas, Qt::LeftButton, Qt::NoModifier, nodePoint(0));
		QCOMPARE(view.focusStep(), 3);
		QCOMPARE(view.visibleEdgeCount(), expectedVisible);

		// 点连线只选中条件，不清除状态聚焦。
		const QPoint badgePoint = canvas->mapFrom(&view,
			view.badgeCenterInView(outEdge));
		QTest::mouseClick(canvas, Qt::LeftButton, Qt::NoModifier, badgePoint);
		QCOMPARE(view.selectedCondition(), outEdge);
		QVERIFY(view.conditionText(view.selectedCondition())
			.contains(QStringLiteral("out_extra")));
		QCOMPARE(view.focusedNode(), 0);
		QCOMPARE(view.focusStep(), 3);
		QVERIFY(view.focusModeActive());
		QCOMPARE(view.visibleEdgeCount(), expectedVisible);

		// 单击其他状态框直接切换聚焦到新状态。
		QTest::mouseClick(canvas, Qt::LeftButton, Qt::NoModifier, nodePoint(1));
		QCOMPARE(branchSpy.count(), 0);
		QCOMPARE(view.focusedNode(), 1);
		QCOMPARE(view.focusStep(), 3);

		// Esc 清除聚焦后恢复完整图。
		QTest::keyClick(&view, Qt::Key_Escape);
		QVERIFY(!view.focusModeActive());
		QCOMPARE(view.focusedNode(), -1);
		QCOMPARE(view.visibleEdgeCount(), int(groups.size()));

		// 双击状态框跳转到分支行（与双击左栏状态行一致）。
		QTest::mouseDClick(canvas, Qt::LeftButton, Qt::NoModifier, nodePoint(2));
		QCOMPARE(branchSpy.count(), 1);
		QCOMPARE(branchSpy.at(0).at(0).toInt(), graph.nodes.at(2).line);
		QCOMPARE(view.focusedNode(), 2);
		QVERIFY(view.isVisible());
		QTest::keyClick(&view, Qt::Key_Escape);
		QCOMPARE(view.focusedNode(), -1);

		// 双击连线跳转到赋值行（与双击左栏条件行一致）。
		const QPoint lineBadge = canvas->mapFrom(&view,
			view.badgeCenterInView(outEdge));
		QTest::mouseDClick(canvas, Qt::LeftButton, Qt::NoModifier, lineBadge);
		QCOMPARE(branchSpy.count(), 2);
		QCOMPARE(branchSpy.at(1).at(0).toInt(), graph.edges.at(outEdge).line);
		QCOMPARE(view.selectedCondition(), outEdge);
		QCOMPARE(view.focusedNode(), -1);
		QVERIFY(view.isVisible());
	}

	void focusWorksInAllLayoutsWithVisibilityByRelayout() {
		for (bool relayout : {true, false}) {
			verifyFocusLayout(parallelGraph(),
				int(diagram::StateGraphView::SimpleLayout), false, false, 0,
				relayout);
			verifyFocusLayout(loopGraphWithParallel(),
				int(diagram::StateGraphView::LoopLayout), true, false, 0,
				relayout);
			verifyFocusLayout(parallelGraph(),
				int(diagram::StateGraphView::SccLayout), false, true, 0,
				relayout);
		}
	}

	/// 聚焦后默认进出线同时高亮；勾选「聚焦重绘」时只保留相连子图并重新排布放大，
	/// 入/出线切换不抖动布局，退出聚焦恢复完整布局。关闭选项则保持完整图几何。
	void focusRelayoutOptionRebuildsAndRestoresGeometry() {
		const hdl::StateGraph graph = denseGraph(false);
		diagram::StateGraphView view(graph, QStringLiteral("focus-relayout.sv"),
			QStringLiteral("sepia"));
		QCOMPARE(view.layoutMode(), static_cast<int>(diagram::StateGraphView::SccLayout));
		auto *check = view.findChild<QCheckBox *>(QStringLiteral("stateGraphFocusRelayout"));
		QVERIFY(check);
		QVERIFY(check->isChecked());
		QVERIFY(view.focusRelayoutEnabled());
		view.resize(1200, 800);
		view.show();
		QTest::qWait(30);
		const QRectF fullRect5 = view.nodeRect(5);
		const QRectF fullRect10 = view.nodeRect(10);
		QVERIFY(fullRect5.isValid() && fullRect10.isValid());
		const qreal fullNeighborDistance =
			QLineF(view.nodeCenterInView(5), view.nodeCenterInView(6)).length();

		// 默认单击即进出线同时聚焦，并触发聚焦重绘。
		view.focusStateNode(5);
		QCOMPARE(view.focusedNode(), 5);
		QCOMPARE(view.focusStep(), 3);
		QVERIFY(view.nodeRect(5).isValid());
		QVERIFY(view.nodeRect(6).isValid());
		QVERIFY(!view.nodeRect(10).isValid());
		const qreal focusedNeighborDistance =
			QLineF(view.nodeCenterInView(5), view.nodeCenterInView(6)).length();
		QVERIFY2(focusedNeighborDistance > fullNeighborDistance + 1.0,
			qPrintable(QStringLiteral("focus layout did not enlarge: %1 -> %2")
				.arg(fullNeighborDistance).arg(focusedNeighborDistance)));

		// 点击状态框切换入/出/双向：只改高亮方向，不改节点几何。
		const QRectF focusedRect5 = view.nodeRect(5);
		view.focusStateNode(5);
		QCOMPARE(view.focusStep(), 1);
		QCOMPARE(view.nodeRect(5), focusedRect5);
		view.focusStateNode(5);
		QCOMPARE(view.focusStep(), 2);
		QCOMPARE(view.nodeRect(5), focusedRect5);
		view.focusStateNode(5);
		QCOMPARE(view.focusStep(), 3);
		QCOMPARE(view.nodeRect(5), focusedRect5);

		// 关闭选项：立刻恢复完整布局，保持聚焦状态；无关连线淡显但可点。
		view.setFocusRelayoutEnabled(false);
		QVERIFY(!view.focusRelayoutEnabled());
		QVERIFY(!check->isChecked());
		QCOMPARE(view.focusedNode(), 5);
		QCOMPARE(view.focusStep(), 3);
		QCOMPARE(view.nodeRect(5), fullRect5);
		QCOMPARE(view.nodeRect(10), fullRect10);
		QCOMPARE(view.visibleEdgeCount(), int(graph.edges.size()));
		QVERIFY(view.edgeVisible(0));
		auto *canvas = view.findChild<QWidget *>(QStringLiteral("stateGraphCanvas"));
		QVERIFY(canvas);
		const QPoint unrelatedBadge = canvas->mapFrom(&view,
			view.badgeCenterInView(0));
		QTest::mouseClick(canvas, Qt::LeftButton, Qt::NoModifier, unrelatedBadge);
		QCOMPARE(view.selectedCondition(), 0);
		QCOMPARE(view.focusedNode(), 5);
		QCOMPARE(view.focusStep(), 3);
		QVERIFY(view.focusModeActive());
		view.selectEdge(-1);
		// 再打开选项：重新构建聚焦子图。
		check->setChecked(true);
		QVERIFY(view.focusRelayoutEnabled());
		QVERIFY(view.nodeRect(5).isValid());
		QVERIFY(!view.nodeRect(10).isValid());
		QCOMPARE(view.focusedNode(), 5);
		QCOMPARE(view.focusStep(), 3);
		QVERIFY(!view.edgeVisible(0));
		// 退出聚焦：完整布局原样恢复。
		view.clearNodeFocus();
		QCOMPARE(view.focusedNode(), -1);
		QCOMPARE(view.nodeRect(5), fullRect5);
		QCOMPARE(view.nodeRect(10), fullRect10);
		QCOMPARE(view.visibleEdgeCount(), int(graph.edges.size()));
		QVERIFY(!view.grab().isNull());
	}

	/// 聚焦 SCC 子图：同一 SCC 的聚焦状态和等待状态并排同层，下一层按邻接顺序展开，
	/// 避免等待状态挡在中间逼出绕行交叉；聚焦、旋转方向都不重新引入交叉。
	void focusSccKeepsComponentSameLayerAndAvoidsCrossings() {
		const hdl::StateGraph graph = sccFocusCrossingGraph();
		diagram::StateGraphView view(graph, QStringLiteral("focus-scc.sv"),
			QStringLiteral("sepia"));
		view.setLayoutMode(diagram::StateGraphView::SccLayout);
		QCOMPARE(view.layoutMode(), static_cast<int>(diagram::StateGraphView::SccLayout));
		view.setFocusRelayoutEnabled(true);
		view.resize(1200, 800);
		view.show();
		QTest::qWait(30);
		view.focusStateNode(0);
		QCOMPARE(view.focusedNode(), 0);
		QCOMPARE(view.focusStep(), 3);
		QCOMPARE(view.edgeCrossingCount(), 0);
		QCOMPARE(view.edgeNodeOverlapCount(), 0);
		const QRectF idle = view.nodeRect(0);
		const QRectF wait = view.nodeRect(5);
		QVERIFY(idle.isValid() && wait.isValid());
		QVERIFY2(std::abs(idle.center().y() - wait.center().y()) < 0.5,
			"同一 SCC 的 ST_IDLE 与 ST_WAIT_FWD 应并排同层");
		const qreal x0 = view.nodeRect(1).center().x();
		const qreal x1 = view.nodeRect(2).center().x();
		const qreal x2 = view.nodeRect(3).center().x();
		const qreal x4 = view.nodeRect(4).center().x();
		QVERIFY(x0 < x1 && x1 < x2 && x2 < x4);
		QCOMPARE(view.edgeVisible(5), true);
		view.focusStateNode(0);
		QCOMPARE(view.focusStep(), 1);
		QCOMPARE(view.edgeCrossingCount(), 0);
		view.focusStateNode(0);
		QCOMPARE(view.focusStep(), 2);
		QCOMPARE(view.edgeCrossingCount(), 0);
		view.clearNodeFocus();
		QVERIFY(!view.grab().isNull());
	}

	/// SCC 兜底分层遇到纵向单列长链时转置成横向排列，适配宽屏。
	void sccFallbackTallChainIsLaidOutHorizontally() {
		const hdl::StateGraph graph = sccChainGraph();
		diagram::StateGraphView view(graph, QStringLiteral("chain.sv"),
			QStringLiteral("sepia"));
		view.setLayoutMode(diagram::StateGraphView::SccLayout);
		QCOMPARE(view.layoutMode(), static_cast<int>(diagram::StateGraphView::SccLayout));
		QVERIFY(view.sccLayoutActive());
		qreal minX = 1e9, maxX = -1e9, minY = 1e9, maxY = -1e9;
		QVector<QRectF> rects;
		for (int i = 0; i < graph.nodes.size(); ++i) {
			const QRectF rect = view.nodeRect(i);
			QVERIFY(rect.isValid());
			for (const QRectF &other : rects)
				QVERIFY(!rect.intersects(other));
			rects.append(rect);
			minX = std::min(minX, rect.center().x());
			maxX = std::max(maxX, rect.center().x());
			minY = std::min(minY, rect.center().y());
			maxY = std::max(maxY, rect.center().y());
		}
		QVERIFY2(maxX - minX > (maxY - minY) * 4.0,
			qPrintable(QStringLiteral("expected horizontal SCC chain, span x=%1 y=%2")
				.arg(maxX - minX).arg(maxY - minY)));
		QVERIFY(view.nodeRect(7).center().x() > view.nodeRect(0).center().x());
		QCOMPARE(view.edgeNodeOverlapCount(), 0);
		view.resize(1200, 700);
		view.show();
		QTest::qWait(30);
		QVERIFY(!view.grab().isNull());
	}

	void parallelConditionsGroupIntoOneLineAndPanelRowsJump() {
		for (int layout : {int(diagram::StateGraphView::SimpleLayout),
				int(diagram::StateGraphView::LoopLayout),
				int(diagram::StateGraphView::SccLayout)}) {
			const hdl::StateGraph graph = loopGraphWithParallel();
			const QVector<QVector<int>> groups = visualEdgeGroups(graph);
			QCOMPARE(groups.size(), 10);
			const QVector<int> group = groups.first();
			QCOMPARE(group.size(), 4);
			diagram::StateGraphView view(graph, QStringLiteral("parallel.sv"),
				QStringLiteral("sepia"));
			view.setLayoutMode(layout);
			QCOMPARE(view.layoutMode(), layout);
			view.setPinned(true);
			view.resize(1200, 800);
			view.show();
			diagram::StateMachinePanel panel;
			panel.resize(340, 620);
			panel.show();
			panel.setView(&view);
			QTest::qWait(30);
			auto *canvas = view.findChild<QWidget *>(QStringLiteral("stateGraphCanvas"));
			QVERIFY(canvas);
			auto *conditionTree = panel.findChild<QTreeWidget *>(
				QStringLiteral("stateMachineConditionTree"));
			QVERIFY(conditionTree);
			QCOMPARE(conditionTree->topLevelItemCount(), graph.edges.size());
			QSignalSpy branchSpy(&view, SIGNAL(branchActivated(int)));
			QCOMPARE(view.visibleEdgeCount(), 10);
			for (int member : group)
				QVERIFY(view.edgeVisible(member));
			QCOMPARE(view.badgeCenter(group.at(1)), view.badgeCenter(group.first()));

			QTreeWidgetItem *memberTwo = nullptr;
			QTreeWidgetItem *memberOne = nullptr;
			for (int i = 0; i < conditionTree->topLevelItemCount(); ++i) {
				QTreeWidgetItem *item = conditionTree->topLevelItem(i);
				const int edgeIndex = item->data(0, Qt::UserRole).toInt();
				const hdl::StateEdge &edge = graph.edges.at(edgeIndex);
				QCOMPARE(item->text(0), QString::number(edgeIndex + 1));
				QCOMPARE(item->text(1), QString::number(edge.line + 1));
				QCOMPARE(item->text(2), edge.condition);
				if (edgeIndex == group.at(1))
					memberOne = item;
				if (edgeIndex == group.at(2))
					memberTwo = item;
			}
			QVERIFY(memberOne && memberTwo);

			view.selectEdge(group.at(1));
			QVERIFY(conditionTree->currentItem());
			QCOMPARE(conditionTree->currentItem()->data(0, Qt::UserRole).toInt(),
				group.at(1));

			const QPoint badgePoint = canvas->mapFrom(&view,
				view.badgeCenterInView(group.first()));
			QTest::mouseClick(canvas, Qt::LeftButton, Qt::NoModifier, badgePoint);
			QCOMPARE(branchSpy.count(), 0);
			QCOMPARE(view.selectedCondition(), group.first());
			QVERIFY(conditionTree->currentItem());
			QCOMPARE(conditionTree->currentItem()->data(0, Qt::UserRole).toInt(),
				group.first());

			QTest::mouseClick(conditionTree->viewport(), Qt::LeftButton,
				Qt::NoModifier, conditionTree->visualItemRect(memberTwo).center());
			QCOMPARE(branchSpy.count(), 0);
			QCOMPARE(view.selectedCondition(), group.at(2));
			QCOMPARE(conditionTree->currentItem()->data(0, Qt::UserRole).toInt(),
				group.at(2));
			QVERIFY(conditionTree->currentItem()->isSelected());

			QTest::mouseClick(conditionTree->viewport(), Qt::LeftButton,
				Qt::NoModifier, conditionTree->visualItemRect(memberOne).center());
			QCOMPARE(view.selectedCondition(), group.at(1));
			QTest::mouseDClick(conditionTree->viewport(), Qt::LeftButton,
				Qt::NoModifier, conditionTree->visualItemRect(memberOne).center());
			QCOMPARE(branchSpy.count(), 1);
			QCOMPARE(branchSpy.at(0).at(0).toInt(),
				graph.edges.at(group.at(1)).line);
			QVERIFY(view.isVisible());
		}
	}

	void stateMachinePanelRowsFocusHighlightAndJump() {
		const hdl::StateGraph graph = parallelGraph();
		diagram::StateGraphView view(graph, QStringLiteral("fsm.sv"),
			QStringLiteral("dark"));
		view.setTabMode(true);
		view.resize(1000, 700);
		view.show();
		diagram::StateMachinePanel panel;
		panel.resize(340, 620);
		panel.show();
		panel.setView(&view);
		QTest::qWait(30);
		auto *stateTree = panel.findChild<QTreeWidget *>(
			QStringLiteral("stateMachineStateTree"));
		auto *conditionTree = panel.findChild<QTreeWidget *>(
			QStringLiteral("stateMachineConditionTree"));
		QVERIFY(stateTree && conditionTree);
		QCOMPARE(stateTree->topLevelItemCount(), graph.nodes.size());
		QCOMPARE(conditionTree->topLevelItemCount(), graph.edges.size());
		for (int i = 0; i < stateTree->topLevelItemCount(); ++i) {
			QTreeWidgetItem *item = stateTree->topLevelItem(i);
			QCOMPARE(item->text(0), graph.nodes.at(i).value);
			QCOMPARE(item->text(1), graph.nodes.at(i).name);
			QCOMPARE(item->text(2), QString::number(graph.nodes.at(i).line + 1));
		}
		QSignalSpy branchSpy(&view, SIGNAL(branchActivated(int)));
		QTreeWidgetItem *stateItem = stateTree->topLevelItem(2);
		QTest::mouseClick(stateTree->viewport(), Qt::LeftButton, Qt::NoModifier,
			stateTree->visualItemRect(stateItem).center());
		QCOMPARE(branchSpy.count(), 0);
		QCOMPARE(view.focusedNode(), 2);
		QCOMPARE(view.focusStep(), 3);
		QVERIFY(stateTree->currentItem());
		QCOMPARE(stateTree->currentItem()->data(0, Qt::UserRole).toInt(), 2);

		QTest::mouseClick(stateTree->viewport(), Qt::LeftButton, Qt::NoModifier,
			stateTree->visualItemRect(stateItem).center());
		QCOMPARE(view.focusedNode(), 2);
		QCOMPARE(view.focusStep(), 3);

		QTreeWidgetItem *conditionItem = conditionTree->topLevelItem(4);
		QTest::mouseClick(conditionTree->viewport(), Qt::LeftButton, Qt::NoModifier,
			conditionTree->visualItemRect(conditionItem).center());
		QCOMPARE(branchSpy.count(), 0);
		// 点条件行只高亮条件，不清除状态聚焦。
		QCOMPARE(view.focusedNode(), 2);
		QCOMPARE(view.focusStep(), 3);
		QCOMPARE(view.selectedCondition(), 4);
		QCOMPARE(conditionTree->currentItem()->data(0, Qt::UserRole).toInt(), 4);
		QVERIFY(stateTree->currentItem()
			&& stateTree->currentItem()->isSelected());

		QTest::mouseDClick(stateTree->viewport(), Qt::LeftButton, Qt::NoModifier,
			stateTree->visualItemRect(stateItem).center());
		QCOMPARE(branchSpy.count(), 1);
		QCOMPARE(branchSpy.at(0).at(0).toInt(), graph.nodes.at(2).line);
		QCOMPARE(view.focusedNode(), 2);
		QVERIFY(view.isVisible());

		QTest::mouseDClick(conditionTree->viewport(), Qt::LeftButton, Qt::NoModifier,
			conditionTree->visualItemRect(conditionItem).center());
		QCOMPARE(branchSpy.count(), 2);
		QCOMPARE(branchSpy.at(1).at(0).toInt(), graph.edges.at(4).line);
		QCOMPARE(view.focusedNode(), 2);
		QVERIFY(view.isVisible());
	}

	/// 双击图上的状态框/连线与双击左栏状态行/条件行一致：跳转到分支行/赋值行。
	void graphDoubleClickJumpsToStateBranchAndConditionLine() {
		const hdl::StateGraph graph = loopGraph();
		int jumpEdge = -1;
		for (int i = 0; i < graph.edges.size(); ++i) {
			const hdl::StateEdge &edge = graph.edges.at(i);
			if (edge.from == 2 && edge.to != 2) {
				jumpEdge = i;
				break;
			}
		}
		QVERIFY(jumpEdge >= 0);
		for (int layout : {int(diagram::StateGraphView::SimpleLayout),
				int(diagram::StateGraphView::LoopLayout),
				int(diagram::StateGraphView::SccLayout)}) {
			diagram::StateGraphView view(graph, QStringLiteral("jump.sv"),
				QStringLiteral("sepia"));
			view.setLayoutMode(layout);
			view.setTabMode(true);
			view.resize(1200, 800);
			view.show();
			QTest::qWait(20);
			auto *canvas = view.findChild<QWidget *>(QStringLiteral("stateGraphCanvas"));
			QVERIFY(canvas);
			QSignalSpy branchSpy(&view, SIGNAL(branchActivated(int)));
			const auto nodePoint = [&](int node) {
				return canvas->mapFrom(&view, view.nodeCenterInView(node));
			};
			QTest::mouseDClick(canvas, Qt::LeftButton, Qt::NoModifier, nodePoint(2));
			QCOMPARE(branchSpy.count(), 1);
			QCOMPARE(branchSpy.at(0).at(0).toInt(), graph.nodes.at(2).line);
			QCOMPARE(view.focusedNode(), 2);
			QCOMPARE(view.focusStep(), 3);
			QVERIFY(view.isVisible());

			const QPoint badgePoint = canvas->mapFrom(&view,
				view.badgeCenterInView(jumpEdge));
			QTest::mouseClick(canvas, Qt::LeftButton, Qt::NoModifier, badgePoint);
			QCOMPARE(branchSpy.count(), 1);
			QCOMPARE(view.selectedCondition(), jumpEdge);
			QCOMPARE(view.focusedNode(), 2);
			QCOMPARE(view.focusStep(), 3);
			QTest::mouseDClick(canvas, Qt::LeftButton, Qt::NoModifier, badgePoint);
			QCOMPARE(branchSpy.count(), 2);
			QCOMPARE(branchSpy.at(1).at(0).toInt(), graph.edges.at(jumpEdge).line);
			QCOMPARE(view.selectedCondition(), jumpEdge);
			QCOMPARE(view.focusedNode(), 2);
			QCOMPARE(view.focusStep(), 3);
			QVERIFY(view.isVisible());

			QTest::keyClick(&view, Qt::Key_Escape);
			QCOMPARE(view.focusedNode(), -1);
		}
	}

	void stateValuesToggleChangesNodeWidthInAllLayouts() {
		const hdl::StateGraph graph = denseGraph(false, true);
		diagram::StateGraphView view(graph, QStringLiteral("dense.sv"),
			QStringLiteral("sepia"));
		auto *check = view.findChild<QCheckBox *>(QStringLiteral("stateGraphValues"));
		QVERIFY(check);
		QVERIFY(check->isChecked());
		QVERIFY(view.showStateValues());
		for (int mode : {int(diagram::StateGraphView::SimpleLayout),
				int(diagram::StateGraphView::LoopLayout),
				int(diagram::StateGraphView::SccLayout)}) {
			view.setLayoutMode(mode);
			const QRectF withValues = view.nodeRect(0);
			view.setShowStateValues(false);
			QVERIFY(!view.showStateValues());
			const QRectF withoutValues = view.nodeRect(0);
			QVERIFY(withValues.width() > withoutValues.width());
			view.setShowStateValues(true);
			QVERIFY(view.showStateValues());
		}
		check->setChecked(false);
		QVERIFY(!view.showStateValues());
		QVERIFY(!view.grab().isNull());
	}

	void loopLayoutKeepsNumberedBadgesOnTheirEdgesAndClearOfOtherLines() {
		const hdl::StateGraph graph = loopGraph();
		diagram::StateGraphView view(graph, QStringLiteral("m.sv"),
			QStringLiteral("sepia"));
		QVERIFY(view.loopLayoutActive());
		QCOMPARE(view.conditionMode(), static_cast<int>(diagram::StateGraphView::Indexed));
		const int waistEdge = 2;
		const int chordEdge = 7;
		QVERIFY(view.badgeCenter(waistEdge) != QPointF());
		QVERIFY(view.badgeOwnLineDistance(waistEdge) >= 0.0);
		QVERIFY(view.badgeOwnLineDistance(waistEdge) < 0.8);
		QVERIFY(view.badgeOwnLineDistance(chordEdge) >= 0.0);
		QVERIFY(view.badgeOwnLineDistance(chordEdge) < 0.8);
		QVERIFY(view.badgeOtherLineClearance(waistEdge) > 18.0);
		QVERIFY(view.badgeOtherLineClearance(chordEdge) > 25.0);
		QVERIFY(!view.grab().isNull());
	}

	void edgeColorsFollowSourceStateAndFocusToggles() {
		const hdl::StateGraph graph = loopGraph();
		diagram::StateGraphView view(graph, QStringLiteral("m.sv"),
			QStringLiteral("sepia"));
		QCOMPARE(view.edgeColor(3), view.edgeColor(4));
		QCOMPARE(view.edgeColor(3), view.edgeColor(5));
		QVERIFY(view.edgeColor(3) != view.edgeColor(2));
		QCOMPARE(view.focusedNode(), -1);
		view.focusStateNode(3);
		QCOMPARE(view.focusedNode(), 3);
		QCOMPARE(view.focusStep(), 3);
		view.focusStateNode(3);
		QCOMPARE(view.focusStep(), 1);
		view.focusStateNode(3);
		QCOMPARE(view.focusStep(), 2);
		view.focusStateNode(3);
		QCOMPARE(view.focusStep(), 3);
		view.focusStateNode(4);
		QCOMPARE(view.focusedNode(), 4);
		QCOMPARE(view.focusStep(), 3);
		QVERIFY(view.edgeColor(3).isValid());
		QVERIFY(view.edgeColor(2).isValid());
		view.clearNodeFocus();
		QCOMPARE(view.focusedNode(), -1);
		QVERIFY(!view.grab().isNull());
	}

	void simpleLayoutMinimizesCrossings() {
		const hdl::StateGraph graph = loopGraph();
		diagram::StateGraphView view(graph, QStringLiteral("m.sv"),
			QStringLiteral("sepia"));
		view.setLayoutMode(diagram::StateGraphView::SimpleLayout);
		QCOMPARE(view.simpleLayoutCrossingCount(), 0);
		QVERIFY(view.simpleLayoutBridgeCount() >= 1);
		QVERIFY(!view.grab().isNull());
	}

	void loopLayoutFallsBackToCircularRingWhenNoFigureEight() {
		const hdl::StateGraph graph = simpleOverlapGraph();
		diagram::StateGraphView view(graph, QStringLiteral("ring.sv"),
			QStringLiteral("sepia"));
		view.setLayoutMode(diagram::StateGraphView::LoopLayout);
		view.resize(1200, 900);
		view.show();
		QTest::qWait(30);
		QVERIFY(view.loopLayoutActive());
		QVERIFY(!view.sccLayoutActive());
		QCOMPARE(view.visibleEdgeCount(), int(graph.edges.size()));
		QCOMPARE(view.edgeNodeOverlapCount(), 0);
		QVector<QPointF> centers;
		for (int i = 0; i < graph.edges.size(); ++i) {
			QVERIFY(view.badgeOwnLineDistance(i) >= 0.0);
			QVERIFY(view.badgeOwnLineDistance(i) < 0.8);
			const QPointF center = view.badgeCenter(i);
			QVERIFY(!center.isNull());
			for (const QPointF &other : centers)
				QVERIFY(QLineF(center, other).length() > 15.0);
			centers.append(center);
		}
		QVERIFY(!view.grab().isNull());
	}

	void sccLayoutRoutesOutsideStateBoxes() {
		const hdl::StateGraph graph = denseGraph(true);
		diagram::StateGraphView view(graph, QStringLiteral("scc.sv"),
			QStringLiteral("sepia"));
		QVERIFY(view.sccLayoutActive());
		QCOMPARE(view.edgeNodeOverlapCount(), 0);
		QVERIFY(!view.grab().isNull());
		view.setLayoutMode(diagram::StateGraphView::SimpleLayout);
		view.setLayoutMode(diagram::StateGraphView::SccLayout);
		QCOMPARE(view.edgeNodeOverlapCount(), 0);
	}

	void wheelZoomWorksInAllLayoutsAndPreservesCursorAnchor() {
		const hdl::StateGraph graph = loopGraph();
		diagram::StateGraphView view(graph, QStringLiteral("zoom.sv"),
			QStringLiteral("sepia"));
		view.resize(1000, 700);
		view.show();
		QTest::qWait(20);
		auto *canvas = view.findChild<QWidget *>(QStringLiteral("stateGraphCanvas"));
		QVERIFY(canvas);
		for (int mode : {int(diagram::StateGraphView::SimpleLayout),
				int(diagram::StateGraphView::LoopLayout),
				int(diagram::StateGraphView::SccLayout)}) {
			view.setLayoutMode(mode);
			QTest::qWait(10);
			const QPointF before0 = view.nodeCenterInView(0);
			const QPointF beforeLast = view.nodeCenterInView(int(graph.nodes.size()) - 1);
			const qreal spanBefore = QLineF(before0, beforeLast).length();
			const QPoint anchorCanvas = canvas->mapFrom(&view, before0.toPoint());
			QVERIFY(!anchorCanvas.isNull() || before0.toPoint().isNull());
			QWheelEvent wheel(QPointF(anchorCanvas),
				canvas->mapToGlobal(anchorCanvas), QPoint(0, 0), QPoint(0, 120),
				Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
			QApplication::sendEvent(canvas, &wheel);
			QCoreApplication::processEvents();
			const QPointF after0 = view.nodeCenterInView(0);
			const QPointF afterLast = view.nodeCenterInView(int(graph.nodes.size()) - 1);
			QVERIFY2(QLineF(after0, before0).length() < 1.5,
				qPrintable(QStringLiteral("layout %1 anchor moved %2")
					.arg(mode).arg(QLineF(after0, before0).length())));
			QVERIFY2(QLineF(after0, afterLast).length() > spanBefore * 1.08,
				qPrintable(QStringLiteral("layout %1 did not zoom in: %2 -> %3")
					.arg(mode).arg(spanBefore)
					.arg(QLineF(after0, afterLast).length())));
			QWheelEvent out(QPointF(anchorCanvas),
				canvas->mapToGlobal(anchorCanvas), QPoint(0, 0), QPoint(0, -120),
				Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
			QApplication::sendEvent(canvas, &out);
			QCoreApplication::processEvents();
			QVERIFY(QLineF(view.nodeCenterInView(0), before0).length() < 1.5);
		}
	}

	void legendStaysAtViewportBottomLeftDuringZoomAndPan() {
		const hdl::StateGraph graph = loopGraph();
		diagram::StateGraphView view(graph, QStringLiteral("legend.sv"),
			QStringLiteral("sepia"));
		view.resize(1000, 700);
		view.show();
		QTest::qWait(30);
		auto *canvas = view.findChild<QWidget *>(QStringLiteral("stateGraphCanvas"));
		QVERIFY(canvas);
		const QPoint legend = view.legendOriginInView();
		QVERIFY(legend.x() >= 8 && legend.y() > view.height() - 90);
		const QPoint anchor = canvas->rect().center();
		QWheelEvent wheel(QPointF(anchor), canvas->mapToGlobal(anchor),
			QPoint(0, 0), QPoint(0, 120), Qt::NoButton, Qt::NoModifier,
			Qt::NoScrollPhase, false);
		QApplication::sendEvent(canvas, &wheel);
		QCoreApplication::processEvents();
		QCOMPARE(view.legendOriginInView(), legend);
		const QPoint dragStart(30, canvas->height() - 36);
		const QPoint dragEnd = dragStart + QPoint(60, 40);
		QTest::mousePress(canvas, Qt::LeftButton, Qt::NoModifier, dragStart);
		QMouseEvent move(QEvent::MouseMove, QPointF(dragEnd),
			QPointF(canvas->mapToGlobal(dragEnd)), Qt::NoButton, Qt::LeftButton,
			Qt::NoModifier);
		QApplication::sendEvent(canvas, &move);
		QTest::mouseRelease(canvas, Qt::LeftButton, Qt::NoModifier, dragEnd);
		QCoreApplication::processEvents();
		QCOMPARE(view.legendOriginInView(), legend);
		QVERIFY(!view.grab().isNull());
	}

	void leftDragPansAndRightClickRestoresZoomAndPosition() {
		const hdl::StateGraph graph = loopGraph();
		diagram::StateGraphView view(graph, QStringLiteral("pan.sv"),
			QStringLiteral("sepia"));
		view.resize(1000, 700);
		view.show();
		QTest::qWait(20);
		auto *canvas = view.findChild<QWidget *>(QStringLiteral("stateGraphCanvas"));
		QVERIFY(canvas);
		for (int mode : {int(diagram::StateGraphView::SimpleLayout),
				int(diagram::StateGraphView::LoopLayout),
				int(diagram::StateGraphView::SccLayout)}) {
			view.setLayoutMode(mode);
			QTest::qWait(10);
			const QPointF base0 = view.nodeCenterInView(0);
			const QPointF baseLast = view.nodeCenterInView(int(graph.nodes.size()) - 1);
			const QPoint anchor = canvas->rect().center();
			QWheelEvent wheel(QPointF(anchor), canvas->mapToGlobal(anchor),
				QPoint(0, 0), QPoint(0, 120), Qt::NoButton, Qt::NoModifier,
				Qt::NoScrollPhase, false);
			QApplication::sendEvent(canvas, &wheel);
			QCoreApplication::processEvents();
			const QPointF zoomed0 = view.nodeCenterInView(0);
			const QPointF zoomedLast = view.nodeCenterInView(int(graph.nodes.size()) - 1);
			QVERIFY(QLineF(zoomed0, zoomedLast).length()
				> QLineF(base0, baseLast).length() * 1.08);

			const QPoint dragStart(30, canvas->height() - 36);
			const QPoint dragEnd = dragStart + QPoint(64, 42);
			QTest::mousePress(canvas, Qt::LeftButton, Qt::NoModifier, dragStart);
			QMouseEvent move(QEvent::MouseMove, QPointF(dragEnd),
				QPointF(canvas->mapToGlobal(dragEnd)), Qt::NoButton,
				Qt::LeftButton, Qt::NoModifier);
			QApplication::sendEvent(canvas, &move);
			QTest::mouseRelease(canvas, Qt::LeftButton, Qt::NoModifier, dragEnd);
			QCoreApplication::processEvents();
			const QPointF panned0 = view.nodeCenterInView(0);
			QVERIFY2(QLineF(panned0, zoomed0 + QPointF(64, 42)).length() < 2.5,
				qPrintable(QStringLiteral("layout %1 pan offset mismatch: %2")
					.arg(mode).arg(QLineF(panned0, zoomed0 + QPointF(64, 42)).length())));
			QCOMPARE(view.focusedNode(), -1);
			QCOMPARE(view.selectedCondition(), -1);

			QTest::mouseClick(canvas, Qt::RightButton, Qt::NoModifier, anchor);
			QCoreApplication::processEvents();
			const QPointF reset0 = view.nodeCenterInView(0);
			const QPointF resetLast = view.nodeCenterInView(int(graph.nodes.size()) - 1);
			QVERIFY2(QLineF(reset0, base0).length() < 1.5,
				qPrintable(QStringLiteral("layout %1 right click did not restore position: %2")
					.arg(mode).arg(QLineF(reset0, base0).length())));
			QVERIFY(QLineF(reset0, resetLast).length()
				< QLineF(base0, baseLast).length() + 1.5);
		}

		view.setLayoutMode(diagram::StateGraphView::LoopLayout);
		QTest::qWait(10);
		const QPointF node0 = view.nodeCenterInView(0);
		const QPoint nodePoint = canvas->mapFrom(&view, node0.toPoint());
		const QPoint dragEnd = nodePoint + QPoint(50, 30);
		QTest::mousePress(canvas, Qt::LeftButton, Qt::NoModifier, nodePoint);
		QMouseEvent move(QEvent::MouseMove, QPointF(dragEnd),
			QPointF(canvas->mapToGlobal(dragEnd)), Qt::NoButton,
			Qt::LeftButton, Qt::NoModifier);
		QApplication::sendEvent(canvas, &move);
		QTest::mouseRelease(canvas, Qt::LeftButton, Qt::NoModifier, dragEnd);
		QCoreApplication::processEvents();
		QCOMPARE(view.focusedNode(), -1);
		QVERIFY(QLineF(view.nodeCenterInView(0), node0 + QPointF(50, 30)).length() < 2.5);
	}

	void densePhaseGraphAutoSccAvoidsBoxesWithoutFreezing() {
		const hdl::StateGraph graph = densePhaseGraph();
		QVERIFY(graph.nodes.size() >= 17);
		QVERIFY(graph.edges.size() >= 100);
		QElapsedTimer timer;
		timer.start();
		diagram::StateGraphView view(graph, QStringLiteral("phase.sv"),
			QStringLiteral("sepia"));
		QVERIFY(view.sccLayoutActive());
		QCOMPARE(view.edgeNodeOverlapCount(), 0);
		QVERIFY(timer.elapsed() < 8000);
		view.setLayoutMode(diagram::StateGraphView::SimpleLayout);
		QVERIFY(timer.elapsed() < 8000);
		view.setLayoutMode(diagram::StateGraphView::LoopLayout);
		QVERIFY(timer.elapsed() < 8000);
		view.setLayoutMode(diagram::StateGraphView::SccLayout);
		QVERIFY(view.sccLayoutActive());
		QCOMPARE(view.edgeNodeOverlapCount(), 0);
		QVERIFY(timer.elapsed() < 8000);
	}

	void simpleLayoutSeparatesOverlappingLanesAndKeepsBadgesOnLines() {
		const hdl::StateGraph graph = simpleOverlapGraph();
		diagram::StateGraphView view(graph, QStringLiteral("lanes.sv"),
			QStringLiteral("sepia"));
		view.setLayoutMode(diagram::StateGraphView::SimpleLayout);
		QCOMPARE(view.visibleEdgeCount(), int(graph.edges.size()));
		QCOMPARE(view.simpleLayoutOverlapPairCount(), 0);
		view.resize(1200, 800);
		view.show();
		QTest::qWait(30);
		QVector<QPointF> centers;
		for (int i = 0; i < graph.edges.size(); ++i) {
			QVERIFY(view.badgeOwnLineDistance(i) >= 0.0);
			QVERIFY2(view.badgeOwnLineDistance(i) < 0.8,
				qPrintable(QStringLiteral("edge %1 dist %2")
					.arg(i).arg(view.badgeOwnLineDistance(i))));
			const QPointF center = view.badgeCenter(i);
			QVERIFY(!center.isNull());
			for (const QPointF &other : centers)
				QVERIFY(QLineF(center, other).length() > 18.0);
			centers.append(center);
		}
		QVERIFY(!view.grab().isNull());
	}

	void smallGraphFallsBackToSimpleUnderLoopMode() {
		hdl::StateGraph graph;
		QVERIFY(hdl::buildStateGraph(kFsm, 3, &graph));
		diagram::StateGraphView view(graph, QStringLiteral("m.sv"),
			QStringLiteral("sepia"));
		QCOMPARE(view.layoutMode(), static_cast<int>(diagram::StateGraphView::LoopLayout));
		QVERIFY(!view.loopLayoutActive());
		QVERIFY(!view.grab().isNull());
	}

	void defaultsToIndexedAndSelectsCondition() {
		hdl::StateGraph graph;
		QVERIFY(hdl::buildStateGraph(kFsm, 3, &graph));
		diagram::StateGraphView view(graph, QStringLiteral("m.sv"), QStringLiteral("sepia"));
		QCOMPARE(view.conditionMode(), static_cast<int>(diagram::StateGraphView::Indexed));
		QCOMPARE(view.selectedCondition(), -1);
		QVERIFY(!view.findChild<QFrame *>(QStringLiteral("stateGraphInfo")));
		QSignalSpy selectedSpy(&view, &diagram::StateGraphView::conditionSelected);
		view.selectEdge(0);
		QCOMPARE(view.selectedCondition(), 0);
		QVERIFY(selectedSpy.count() >= 1);
		QCOMPARE(selectedSpy.last().at(0).toInt(), 0);
		QVERIFY(view.conditionText(0).contains(QStringLiteral("en")));
		QCOMPARE(graph.edges.at(0).line + 1, 4);
		auto *combo = view.findChild<QComboBox *>(QStringLiteral("stateGraphMode"));
		QVERIFY(combo);
		QCOMPARE(combo->currentIndex(), 1);
		combo->setCurrentIndex(diagram::StateGraphView::FullConditions);
		QCOMPARE(view.conditionMode(), static_cast<int>(diagram::StateGraphView::FullConditions));
		QCOMPARE(view.selectedCondition(), -1);
		view.setConditionMode(diagram::StateGraphView::Smart);
		QCOMPARE(view.conditionMode(), static_cast<int>(diagram::StateGraphView::Smart));
		QVERIFY(!view.grab().isNull());
	}

	void tabModeHidesPopupButtons() {
		hdl::StateGraph graph;
		QVERIFY(hdl::buildStateGraph(kFsm, 3, &graph));
		diagram::StateGraphView view(graph, QStringLiteral("m.sv"), QStringLiteral("sepia"));
		auto *pin = view.findChild<QToolButton *>(QStringLiteral("stateGraphPin"));
		auto *expand = view.findChild<QToolButton *>(QStringLiteral("stateGraphExpand"));
		auto *close = view.findChild<QToolButton *>(QStringLiteral("stateGraphClose"));
		QVERIFY(pin && expand && close);
		QVERIFY(pin->isVisibleTo(&view));
		view.setTabMode(true);
		QVERIFY(view.tabMode());
		QVERIFY(!pin->isVisibleTo(&view));
		QVERIFY(!expand->isVisibleTo(&view));
		QVERIFY(!close->isVisibleTo(&view));
		QVERIFY(view.minimumWidth() <= 360);
	}

	void unpinnedClosesOnOutsideClickAndPinnedStays() {
		hdl::StateGraph graph;
		QVERIFY(hdl::buildStateGraph(kFsm, 3, &graph));
		QPushButton outside;
		outside.resize(80, 30);
		outside.move(20, 20);
		outside.show();
		QTest::qWait(30);
		{
			diagram::StateGraphView view(graph, QStringLiteral("m.sv"),
				QStringLiteral("sepia"));
			view.showAt(QPoint(400, 300));
			QTest::qWait(30);
			QVERIFY(view.isVisible());
			QTest::mouseClick(&outside, Qt::LeftButton);
			QTest::qWait(30);
			QVERIFY(!view.isVisible());
		}
		{
			diagram::StateGraphView view(graph, QStringLiteral("m.sv"),
				QStringLiteral("sepia"));
			view.showAt(QPoint(400, 300));
			view.setPinned(true);
			QTest::qWait(30);
			QTest::mouseClick(&outside, Qt::LeftButton);
			QTest::qWait(30);
			QVERIFY(view.isVisible());
		}
	}

	void pinStateUpdatesButton() {
		hdl::StateGraph graph;
		QVERIFY(hdl::buildStateGraph(kFsm, 3, &graph));
		diagram::StateGraphView view(graph, QStringLiteral("m.sv"), QStringLiteral("sepia"));
		auto *pin = view.findChild<QToolButton *>(QStringLiteral("stateGraphPin"));
		QVERIFY(pin);
		view.setPinned(true);
		QVERIFY(view.pinned());
		QCOMPARE(pin->text(), QStringLiteral("已固定"));
		view.setPinned(false);
		QCOMPARE(pin->text(), QStringLiteral("固定"));
	}

private:
	void verifyFocusLayout(const hdl::StateGraph &graph, int layout,
		bool expectLoop, bool expectScc, int focusNode, bool relayout)
	{
		diagram::StateGraphView view(graph, QStringLiteral("focus.sv"),
			QStringLiteral("sepia"));
		view.setLayoutMode(layout);
		view.setFocusRelayoutEnabled(relayout);
		QCOMPARE(view.layoutMode(), layout);
		QCOMPARE(view.focusRelayoutEnabled(), relayout);
		QCOMPARE(view.loopLayoutActive(), expectLoop);
		QCOMPARE(view.sccLayoutActive(), expectScc);
		view.resize(1200, 800);
		view.show();
		QTest::qWait(30);
		QVector<QRectF> fullRects;
		for (int i = 0; i < graph.nodes.size(); ++i)
			fullRects.append(view.nodeRect(i));
		auto *canvas = view.findChild<QWidget *>(QStringLiteral("stateGraphCanvas"));
		QVERIFY(canvas);
		QSignalSpy branchSpy(&view, SIGNAL(branchActivated(int)));
		const QVector<QVector<int>> groups = visualEdgeGroups(graph);
		int expectedIn = 0;
		int expectedOut = 0;
		int totalEdges = 0;
		int inEdge = -1;
		int outEdge = -1;
		int hiddenEdge = -1;
		QVector<QVector<int>> activeGroups;
		for (const QVector<int> &group : groups) {
			const int rep = group.first();
			const hdl::StateEdge &edge = graph.edges.at(rep);
			++totalEdges;
			if (edge.from != focusNode && edge.to != focusNode) {
				if (hiddenEdge < 0)
					hiddenEdge = rep;
				continue;
			}
			activeGroups.append(group);
			if (edge.to == focusNode) {
				++expectedIn;
				if (inEdge < 0)
					inEdge = rep;
			}
			if (edge.from == focusNode) {
				++expectedOut;
				if (outEdge < 0)
					outEdge = rep;
			}
		}
		QVERIFY(expectedIn > 0 && expectedOut > 0 && hiddenEdge >= 0);
		const auto nodePoint = [&](int node) {
			return canvas->mapFrom(&view, view.nodeCenterInView(node));
		};
		int neighbor = -1;
		for (const QVector<int> &group : activeGroups) {
			const hdl::StateEdge &edge = graph.edges.at(group.first());
			neighbor = edge.from == focusNode ? edge.to : edge.from;
			if (neighbor >= 0 && neighbor != focusNode)
				break;
		}
		// 单击状态框进入统一聚焦模式。
		QTest::mouseClick(canvas, Qt::LeftButton, Qt::NoModifier, nodePoint(focusNode));
		QCOMPARE(branchSpy.count(), 0);
		QCOMPARE(view.focusedNode(), focusNode);
		QCOMPARE(view.focusStep(), 3);
		QVERIFY(view.focusModeActive());
		const int relatedGroups = int(activeGroups.size());
		QCOMPARE(view.visibleEdgeCount(), relayout ? relatedGroups : totalEdges);
		if (relayout) {
			QVERIFY(!view.edgeVisible(hiddenEdge));
			QCOMPARE(view.focusOverlapPairCount(), 0);
			bool foundUnrelatedNode = false;
			for (int i = 0; i < graph.nodes.size(); ++i) {
				if (i == focusNode)
					continue;
				bool incident = false;
				for (const hdl::StateEdge &edge : graph.edges) {
					if (edge.from == edge.to)
						continue;
					if ((edge.from == i && edge.to == focusNode)
						|| (edge.from == focusNode && edge.to == i)) {
						incident = true;
						break;
					}
				}
				if (!incident) {
					QVERIFY(!view.nodeRect(i).isValid());
					foundUnrelatedNode = true;
					break;
				}
			}
			if (foundUnrelatedNode)
				QVERIFY(view.nodeRect(focusNode).isValid());
		} else {
			QVERIFY(view.edgeVisible(hiddenEdge));
			for (int i = 0; i < graph.nodes.size(); ++i)
				QCOMPARE(view.nodeRect(i), fullRects.at(i));
		}
		for (const QVector<int> &group : activeGroups) {
			for (int member : group)
				QVERIFY(view.edgeVisible(member));
			const int rep = group.first();
			const QPoint badgePoint = canvas->mapFrom(&view,
				view.badgeCenterInView(rep));
			QTest::mouseClick(canvas, Qt::LeftButton, Qt::NoModifier, badgePoint);
			QCOMPARE(view.selectedCondition(), rep);
			for (int member : group) {
				const QString condition = graph.edges.at(member).condition;
				QVERIFY2(view.conditionText(member).contains(condition),
					qPrintable(QStringLiteral("layout %1 edge %2 expected %3 got %4")
						.arg(layout).arg(member).arg(condition,
							view.conditionText(member))));
			}
			QVERIFY(view.focusModeActive());
			QCOMPARE(view.focusedNode(), focusNode);
			QCOMPARE(view.focusStep(), 3);
		}
		if (!relayout) {
			const QPoint hiddenBadge = canvas->mapFrom(&view,
				view.badgeCenterInView(hiddenEdge));
			QTest::mouseClick(canvas, Qt::LeftButton, Qt::NoModifier,
				hiddenBadge);
			QCOMPARE(view.selectedCondition(), hiddenEdge);
			QCOMPARE(view.focusedNode(), focusNode);
			QCOMPARE(view.focusStep(), 3);
		}
		// 再点聚焦框切换高亮方向：可见线集合不变，只改高亮。
		QTest::mouseClick(canvas, Qt::LeftButton, Qt::NoModifier, nodePoint(focusNode));
		QCOMPARE(view.focusStep(), 1);
		QCOMPARE(view.visibleEdgeCount(), relayout ? relatedGroups : totalEdges);
		QVERIFY(view.edgeVisible(inEdge));
		QVERIFY(view.edgeVisible(outEdge));
		QTest::mouseClick(canvas, Qt::LeftButton, Qt::NoModifier, nodePoint(focusNode));
		QCOMPARE(view.focusStep(), 2);
		QCOMPARE(view.visibleEdgeCount(), relayout ? relatedGroups : totalEdges);
		QVERIFY(view.edgeVisible(inEdge));
		QVERIFY(view.edgeVisible(outEdge));
		QTest::mouseClick(canvas, Qt::LeftButton, Qt::NoModifier, nodePoint(focusNode));
		QCOMPARE(view.focusStep(), 3);
		QCOMPARE(view.visibleEdgeCount(), relayout ? relatedGroups : totalEdges);
		// 单击其他状态框直接切换聚焦，再点回原状态。
		QVERIFY(neighbor >= 0);
		QTest::mouseClick(canvas, Qt::LeftButton, Qt::NoModifier, nodePoint(neighbor));
		QCOMPARE(view.focusedNode(), neighbor);
		QCOMPARE(view.focusStep(), 3);
		QTest::mouseClick(canvas, Qt::LeftButton, Qt::NoModifier, nodePoint(focusNode));
		QCOMPARE(view.focusedNode(), focusNode);
		QCOMPARE(view.focusStep(), 3);
		// Esc 退出聚焦并恢复完整图几何。
		QTest::keyClick(&view, Qt::Key_Escape);
		QVERIFY(!view.focusModeActive());
		QCOMPARE(view.focusedNode(), -1);
		QCOMPARE(view.visibleEdgeCount(), totalEdges);
		for (int i = 0; i < graph.nodes.size(); ++i)
			QCOMPARE(view.nodeRect(i), fullRects.at(i));
		QVERIFY(!view.grab().isNull());
	}
};

QTEST_MAIN(TestStateGraph)
#include "tst_state_graph.moc"

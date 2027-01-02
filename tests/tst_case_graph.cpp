// case 分支扫描 / 状态跳转图推导：标签行、嵌套 case、三目与 if-else 条件、default 归属。
#include "hdl/CaseGraph.h"

#include <QString>
#include <QtTest>

using namespace svedit::hdl;

namespace {

const QString kFsm = QStringLiteral(
	"module fsm_demo;\n"
	"    always @(*) begin\n"
	"        state_n = state;\n"
	"        case (state)\n"
	"            SB_IDLE: begin\n"
	"                state_n = RX0C08_EN ? SB_PREP : SB_IDLE;\n"
	"            end\n"
	"            SB_PREP: begin\n"
	"                state_n = SB_PREP_rdy ? SB_MBSTART : SB_PREP;\n"
	"            end\n"
	"            SB_MBSTART: begin\n"
	"                state_n = (~mbfifo_empty)&(~MBstart_stall) ? SB_WAITMBDONE : SB_MBSTART;\n"
	"            end\n"
	"            SB_WAITMBDONE: begin\n"
	"                if (MBLOOP_Done)\n"
	"                    if (need_loop_inPicBot)\n"
	"                        state_n = SB_MBLP2START;\n"
	"                    else if (MB_islastInSB)\n"
	"                        state_n = SB_CLEAN;\n"
	"                    else\n"
	"                        state_n = SB_MBSTART;\n"
	"                else\n"
	"                    state_n = SB_WAITMBDONE;\n"
	"            end\n"
	"            SB_MBLP2START: begin\n"
	"                state_n = (~MBstart_stall) ? SB_WAITMBLP2DONE : SB_MBLP2START;\n"
	"            end\n"
	"            SB_WAITMBLP2DONE: begin\n"
	"                state_n = MBLOOP_Done? (MB_islastInSB ? SB_CLEAN : SB_MBSTART) : SB_WAITMBLP2DONE;\n"
	"            end\n"
	"            default: begin\n"
	"                state_n = SB_cleanDone ? SB_IDLE : SB_CLEAN;\n"
	"            end\n"
	"        endcase\n"
	"    end\n"
	"endmodule\n");

} // namespace

class TestCaseGraph : public QObject {
	Q_OBJECT

private slots:
	void findsCaseAtHeaderBranchAndEndcase() {
		CaseBlock block;
		QVERIFY(findCaseAt(kFsm, 3, &block));
		QCOMPARE(block.selector, QStringLiteral("state"));
		QCOMPARE(block.headerLine, 3);
		QCOMPARE(block.endLine, 33);
		QCOMPARE(block.items.size(), 7);
		QCOMPARE(block.items.at(0).label, QStringLiteral("SB_IDLE"));
		QCOMPARE(block.items.at(0).line, 4);
		QCOMPARE(block.items.at(0).labels, QStringList{QStringLiteral("SB_IDLE")});
		QVERIFY(block.items.at(6).isDefault);
		QCOMPARE(block.items.at(6).line, 30);
		// case 体内任意一行都属于最近的分支。
		QVERIFY(findCaseAt(kFsm, 16, &block));
		QCOMPARE(block.items.at(3).label, QStringLiteral("SB_WAITMBDONE"));
		QVERIFY(16 >= block.items.at(3).line && 16 <= block.items.at(3).endLine);
		// endcase 仍能找到 case，但不属于任何分支。
		QVERIFY(findCaseAt(kFsm, 33, &block));
		QVERIFY(33 > block.items.last().endLine);
	}

	void nestedCasePicksInnermostAndSkipsInnerItems() {
		const QString text = QStringLiteral(
			"module m;\n"
			"always_comb begin\n"
			"  case (op)\n"
			"    2'b00: begin : named\n"
			"      x = a ? b : c;\n"
			"    end\n"
			"    2'b01: begin\n"
			"      case (sel)\n"
			"        A: z = 0;\n"
			"        default: z = 1;\n"
			"      endcase\n"
			"    end\n"
			"    default: z = 2;\n"
			"  endcase\n"
			"end\n"
			"endmodule\n");
		CaseBlock outer;
		QVERIFY(findCaseAt(text, 3, &outer));
		QCOMPARE(outer.selector, QStringLiteral("op"));
		QCOMPARE(outer.items.size(), 3);
		QCOMPARE(outer.items.at(0).labels, QStringList{QStringLiteral("2'b00")});
		QCOMPARE(outer.items.at(1).labels, QStringList{QStringLiteral("2'b01")});
		QVERIFY(outer.items.at(2).isDefault);
		CaseBlock inner;
		QVERIFY(findCaseAt(text, 9, &inner));
		QCOMPARE(inner.selector, QStringLiteral("sel"));
		QCOMPARE(inner.items.size(), 2);
		QCOMPARE(inner.items.at(0).label, QStringLiteral("A"));
	}

	void buildsGraphFromTernariesAndIfElse() {
		StateGraph graph;
		QVERIFY(buildStateGraph(kFsm, 16, &graph));
		QCOMPARE(graph.selector, QStringLiteral("state"));
		QCOMPARE(graph.signal, QStringLiteral("state_n"));
		QCOMPARE(graph.nodes.size(), 7);
		QCOMPARE(graph.edges.size(), 10);
		QCOMPARE(graph.nodes.last().name, QStringLiteral("SB_CLEAN"));
		QCOMPARE(graph.nodes.last().tag, QStringLiteral("default"));
		const auto edge = [&graph](const QString &from, const QString &to) {
			for (const StateEdge &item : graph.edges) {
				if (graph.nodes.at(item.from).name == from
					&& graph.nodes.at(item.to).name == to)
					return item;
			}
			return StateEdge();
		};
		QCOMPARE(edge(QStringLiteral("SB_WAITMBDONE"), QStringLiteral("SB_MBLP2START")).condition,
			QStringLiteral("MBLOOP_Done & need_loop_inPicBot"));
		QCOMPARE(edge(QStringLiteral("SB_WAITMBDONE"), QStringLiteral("SB_MBSTART")).condition,
			QStringLiteral("MBLOOP_Done & !need_loop_inPicBot & !MB_islastInSB"));
		QCOMPARE(edge(QStringLiteral("SB_WAITMBLP2DONE"), QStringLiteral("SB_CLEAN")).condition,
			QStringLiteral("MBLOOP_Done & MB_islastInSB"));
		// 源码里没有空格的条件保持原样。
		QCOMPARE(edge(QStringLiteral("SB_MBSTART"), QStringLiteral("SB_WAITMBDONE")).condition,
			QStringLiteral("(~mbfifo_empty)&(~MBstart_stall)"));
	}

	void nonBlockingAndMultipleLabelsShareEdges() {
		const QString text = QStringLiteral(
			"module m;\n"
			"always_ff @(posedge clk)\n"
			"  case (state)\n"
			"    IDLE, WAIT: state_n <= en ? RUN : IDLE;\n"
			"    RUN: if (done) state_n <= IDLE;\n"
			"    default: state_n <= RUN;\n"
			"  endcase\n"
			"endmodule\n");
		StateGraph graph;
		QVERIFY(buildStateGraph(text, 3, &graph));
		QCOMPARE(graph.signal, QStringLiteral("state_n"));
		QCOMPARE(graph.nodes.size(), 4);
		QCOMPARE(graph.edges.size(), 5);
		QCOMPARE(graph.nodes.at(3).name, QStringLiteral("default"));
		QCOMPARE(graph.nodes.at(3).tag, QStringLiteral("其他状态"));
	}

	void noGraphWithoutStateAssignment() {
		const QString text = QStringLiteral(
			"module m;\n"
			"always_comb begin\n"
			"  case (sel)\n"
			"    A: y = 1;\n"
			"    default: y = 0;\n"
			"  endcase\n"
			"end\n"
			"endmodule\n");
		StateGraph graph;
		QVERIFY(!buildStateGraph(text, 4, &graph));
	}

	void defaultClaimsUniqueUnlistedTargetFromOtherBranches() {
		const QString text = QStringLiteral(
			"module m;\n"
			"always_comb begin\n"
			"  case (state)\n"
			"    A: state_n = en ? B : WAIT_FWD;\n"
			"    B: state_n = A;\n"
			"    default: state_n = A;\n"
			"  endcase\n"
			"end\n"
			"endmodule\n");
		StateGraph graph;
		QVERIFY(buildStateGraph(text, 3, &graph));
		QCOMPARE(graph.nodes.size(), 3);
		int waitNode = -1;
		int idleNode = -1;
		for (int i = 0; i < graph.nodes.size(); ++i) {
			if (graph.nodes.at(i).name == QStringLiteral("WAIT_FWD")) {
				waitNode = i;
				QCOMPARE(graph.nodes.at(i).tag, QStringLiteral("default"));
				QCOMPARE(graph.nodes.at(i).line, 5);
			}
			if (graph.nodes.at(i).name == QStringLiteral("A"))
				idleNode = i;
			QVERIFY(graph.nodes.at(i).name != QStringLiteral("default"));
		}
		QVERIFY(waitNode >= 0 && idleNode >= 0);
		bool defaultReturn = false;
		for (const StateEdge &edge : graph.edges) {
			if (edge.from == waitNode && edge.to == idleNode)
				defaultReturn = true;
		}
		QVERIFY(defaultReturn);
	}

	void handlesCrLfAndComments() {
		QString text = kFsm;
		text.replace(QStringLiteral("\n"), QStringLiteral("\r\n"));
		text.replace(QStringLiteral("            default:"),
			QStringLiteral("            // endcase in comment\n            default:"));
		StateGraph graph;
		QVERIFY(buildStateGraph(text, 16, &graph));
		QCOMPARE(graph.edges.size(), 10);
		QCOMPARE(graph.nodes.last().name, QStringLiteral("SB_CLEAN"));
	}

	void extractsStateParameterValues() {
		const QString text = QStringLiteral(
			"module m;\n"
			"  parameter IDLE = 4'b0000,\n"
			"            RUN = 4'd1;\n"
			"  localparam logic [3:0] WAIT = 4'hA, DONE = 10;\n"
			"  `define EXTRA 12\n"
			"  always_comb begin\n"
			"    case (state)\n"
			"      IDLE: state_n = en ? RUN : IDLE;\n"
			"      RUN: state_n = WAIT;\n"
			"      WAIT: state_n = DONE;\n"
			"      DONE: state_n = EXTRA;\n"
			"      EXTRA: state_n = IDLE;\n"
			"    endcase\n"
			"  end\n"
			"endmodule\n");
		StateGraph graph;
		QVERIFY(buildStateGraph(text, 8, &graph));
		QMap<QString, QString> values;
		for (const StateNode &node : graph.nodes)
			values.insert(node.name, node.value);
		QCOMPARE(values.value(QStringLiteral("IDLE")), QStringLiteral("0"));
		QCOMPARE(values.value(QStringLiteral("RUN")), QStringLiteral("1"));
		QCOMPARE(values.value(QStringLiteral("WAIT")), QStringLiteral("10"));
		QCOMPARE(values.value(QStringLiteral("DONE")), QStringLiteral("10"));
		QCOMPARE(values.value(QStringLiteral("EXTRA")), QStringLiteral("12"));
	}

	void extractsEnumValues() {
		const QString text = QStringLiteral(
			"module m;\n"
			"  typedef enum logic [1:0] { A = 2'd0, B, C = 2'd3 } state_t;\n"
			"  always_comb begin\n"
			"    case (state)\n"
			"      A: state_n = B;\n"
			"      B: state_n = C;\n"
			"      C: state_n = A;\n"
			"    endcase\n"
			"  end\n"
			"endmodule\n");
		StateGraph graph;
		QVERIFY(buildStateGraph(text, 4, &graph));
		QMap<QString, QString> values;
		for (const StateNode &node : graph.nodes)
			values.insert(node.name, node.value);
		QCOMPARE(values.value(QStringLiteral("A")), QStringLiteral("0"));
		QCOMPARE(values.value(QStringLiteral("B")), QStringLiteral("1"));
		QCOMPARE(values.value(QStringLiteral("C")), QStringLiteral("3"));
	}

	// 状态参数写成相对前一个状态的表达式（SB_PREP = SB_IDLE + 1'b1）：
	// 图里显示求值后的十进制数，链式引用逐项算出；无法求值的表达式保留原文。
	void evaluatesStateParameterExpressions() {
		const QString text = QStringLiteral(
			"module m;\n"
			"  localparam [2:0] SB_IDLE = 'd0,\n"
			"    SB_PREP = SB_IDLE + 1'b1,\n"
			"    SB_MBSTART = SB_PREP + 1'b1,\n"
			"    SB_WAIT = SB_MBSTART + 1'b1,\n"
			"    SB_CLEAN = SB_WAIT + 1'b1;\n"
			"  localparam [3:0] MYSTERY = SOME_UNKNOWN + 1'b1;\n"
			"  always_comb begin\n"
			"    case (state)\n"
			"      SB_IDLE: state_n = SB_PREP;\n"
			"      SB_PREP: state_n = SB_MBSTART;\n"
			"      SB_MBSTART: state_n = SB_WAIT;\n"
			"      SB_WAIT: state_n = SB_CLEAN;\n"
			"      SB_CLEAN: state_n = SB_IDLE;\n"
			"      MYSTERY: state_n = SB_IDLE;\n"
			"    endcase\n"
			"  end\n"
			"endmodule\n");
		StateGraph graph;
		QVERIFY(buildStateGraph(text, 8, &graph));
		QMap<QString, QString> values;
		for (const StateNode &node : graph.nodes)
			values.insert(node.name, node.value);
		QCOMPARE(values.value(QStringLiteral("SB_IDLE")), QStringLiteral("0"));
		QCOMPARE(values.value(QStringLiteral("SB_PREP")), QStringLiteral("1"));
		QCOMPARE(values.value(QStringLiteral("SB_MBSTART")), QStringLiteral("2"));
		QCOMPARE(values.value(QStringLiteral("SB_WAIT")), QStringLiteral("3"));
		QCOMPARE(values.value(QStringLiteral("SB_CLEAN")), QStringLiteral("4"));
		QCOMPARE(values.value(QStringLiteral("MYSTERY")), QStringLiteral("SOME_UNKNOWN + 1'b1"));
	}

	void detectStateMachinesFindsStateLikeCasesAndFiltersCombinational() {
		const QString text = QStringLiteral(
			"module m;\n"
			"  always_ff @(posedge clk) begin\n"
			"    if (!rst_n) state <= IDLE;\n"
			"    else state <= state_n;\n"
			"  end\n"
			"  always_comb begin\n"
			"    case (state)\n"
			"      IDLE: state_n = en ? RUN : IDLE;\n"
			"      RUN: state_n = IDLE;\n"
			"      default: state_n = RUN;\n"
			"    endcase\n"
			"  end\n"
			"  always_comb begin\n"
			"    case (sel)\n"
			"      A: y = 1;\n"
			"      default: y = 0;\n"
			"    endcase\n"
			"  end\n"
			"  always_comb begin\n"
			"    case ({a, b})\n"
			"      2'b00: next_state = IDLE;\n"
			"      default: next_state = RUN;\n"
			"    endcase\n"
			"  end\n"
			"  always_comb begin\n"
			"    case (op)\n"
			"      OP_A: next_state = IDLE;\n"
			"      default: next_state = RUN;\n"
			"    endcase\n"
			"  end\n"
			"endmodule\n");
		const QVector<StateMachineInfo> machines = detectStateMachines(text);
		QCOMPARE(machines.size(), 2);
		const StateMachineInfo &state = machines.at(0);
		QCOMPARE(state.selector, QStringLiteral("state"));
		QCOMPARE(state.signal, QStringLiteral("state_n"));
		QCOMPARE(state.headerLine, 6);
		QCOMPARE(state.endLine, 10);
		QCOMPARE(state.currentStateLine, 3); // state <= state_n，而不是复位常量
		QVERIFY(state.stateCount > 0);
		QVERIFY(state.edgeCount > 0);
		QCOMPARE(state.branches.size(), 3);
		QCOMPARE(state.branches.at(0).first, QStringLiteral("IDLE"));
		QCOMPARE(state.branches.at(0).second, 7);
		QCOMPARE(state.branches.at(2).first, QStringLiteral("default"));
		QCOMPARE(state.branches.at(2).second, 9);
		const StateMachineInfo &next = machines.at(1);
		QCOMPARE(next.selector, QStringLiteral("op"));
		QCOMPARE(next.signal, QStringLiteral("next_state"));
		QCOMPARE(next.currentStateLine, -1); // op 没被赋值
		QCOMPARE(next.headerLine, 25);
	}

	void detectStateMachinesEmptyAndNoAssignment() {
		QVERIFY(detectStateMachines(QString()).isEmpty());
		const QString text = QStringLiteral(
			"module m;\n"
			"  always_comb begin\n"
			"    case (op)\n"
			"      A: next_state = B;\n"
			"      B: next_state = A;\n"
			"    endcase\n"
			"  end\n"
			"endmodule\n");
		const QVector<StateMachineInfo> machines = detectStateMachines(text);
		QCOMPARE(machines.size(), 1);
		QCOMPARE(machines.at(0).currentStateLine, -1);
	}

	void selectorHoldIsOmittedAsSelfLoop() {
		const QString text = QStringLiteral(
			"module m;\n"
			"  always_comb begin\n"
			"    case (state)\n"
			"      IDLE: state_n = en ? RUN : state;\n"
			"      RUN: state_n = state;\n"
			"    endcase\n"
			"  end\n"
			"endmodule\n");
		StateGraph graph;
		QVERIFY(buildStateGraph(text, 4, &graph));
		QCOMPARE(graph.nodes.size(), 2);
		QCOMPARE(graph.nodes.at(0).name, QStringLiteral("IDLE"));
		QCOMPARE(graph.nodes.at(1).name, QStringLiteral("RUN"));
		QCOMPARE(graph.edges.size(), 1);
		QCOMPARE(graph.edges.at(0).from, 0);
		QCOMPARE(graph.edges.at(0).to, 1);
	}
};

QTEST_MAIN(TestCaseGraph)
#include "tst_case_graph.moc"

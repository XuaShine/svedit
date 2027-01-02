// 状态跳转图：弹窗/标签页两种形态，模块图配色，布局支持简单/环路/SCC，条件支持具体/序号/智能三档。
#pragma once

#include <QColor>
#include <QPointF>
#include <QVector>
#include <QWidget>

#include "hdl/CaseGraph.h"

class QComboBox;
class QCheckBox;
class QFrame;
class QLabel;
class QSizeGrip;
class QToolButton;

namespace svedit::diagram {

class StateGraphCanvas;

class StateGraphView : public QWidget {
	Q_OBJECT

public:
	enum ConditionMode {
		FullConditions = 0,
		Indexed = 1,
		Smart = 2,
	};

	enum LayoutMode {
		SimpleLayout = 0,
		LoopLayout = 1,
		SccLayout = 2,
	};

	StateGraphView(const hdl::StateGraph &graph, const QString &filePath,
		const QString &themeId, QWidget *parent = nullptr);
	~StateGraphView() override;

	/// 弹窗 → 标签页：隐藏固定/放大/关闭按钮，去掉外部点击关闭。
	void setTabMode(bool tabMode);
	bool tabMode() const { return m_tabMode; }
	void applyTheme(const QString &themeId);

	int conditionMode() const;
	void setConditionMode(int mode);

	int layoutMode() const;
	void setLayoutMode(int mode);
	bool loopLayoutActive() const;
	bool sccLayoutActive() const;
	/// 统一聚焦模式：只要存在聚焦状态即为真（不再区分单击/双击两套模式）。
	bool focusModeActive() const;
	int visibleEdgeCount() const;
	bool edgeVisible(int edgeIndex) const;
	int focusOverlapPairCount() const;
	int edgeNodeOverlapCount() const;
	bool showStateValues() const;
	void setShowStateValues(bool show);
	bool focusRelayoutEnabled() const;
	void setFocusRelayoutEnabled(bool enabled);
	/// 当前绘制连线两两之间的几何交叉次数（忽略共同端点附近的出发/到达段）。
	int edgeCrossingCount() const;
	/// 图例左上角在视图坐标中的位置（固定在画布左下角，不随缩放/平移变化）。
	QPoint legendOriginInView() const;
	void enterFocusMode(int node);
	int simpleLayoutCrossingCount() const;
	int simpleLayoutBridgeCount() const;
	int simpleLayoutOverlapPairCount() const;
	QColor edgeColor(int edgeIndex) const;
	/// 状态框/阶段框边线色：深色主题由 canvasBorderColor() 增强对比度。
	QColor borderColor() const;
	int focusedNode() const;
	int focusStep() const;
	void focusStateNode(int node);
	/// 左栏状态列表单击：聚焦该状态（同时高亮进出线，不进入 SCC 隐藏模式）。
	void focusStateFromPanel(int node);
	void clearNodeFocus();
	QPointF badgeCenter(int edgeIndex) const;
	QRectF nodeRect(int graphIndex) const;
	QPoint nodeCenterInView(int graphIndex) const;
	QPoint badgeCenterInView(int edgeIndex) const;
	qreal badgeOwnLineDistance(int edgeIndex) const;
	qreal badgeOtherLineClearance(int edgeIndex) const;

	void showAt(const QPoint &globalPos);
	bool pinned() const { return m_pinned; }
	void setPinned(bool pinned);

	/// 程序化选中某条条件边（只记在视图状态里，不创建额外信息窗）；测试与左栏用。
	void selectEdge(int index);
	/// 左栏条件列表单击：高亮该条件所在合并线，不清除状态聚焦。
	void highlightCondition(int edgeIndex);
	int selectedCondition() const { return m_selectedCondition; }
	int edgeCount() const;
	QString conditionText(int edgeIndex) const;
	const hdl::StateGraph &graph() const { return m_graph; }
	/// 双击左栏状态/条件：跳转到对应分支/赋值行。
	void activateNode(int node);
	void activateCondition(int edgeIndex);
	QString selector() const { return m_graph.selector; }
	QString filePath() const { return m_filePath; }
	int headerLine() const { return m_graph.headerLine; }

signals:
	void branchActivated(int line);
	void expandRequested();
	void closeRequested();
	/// 状态聚焦变化（-1 表示无聚焦）与条件选中变化（-1 表示取消高亮），供左侧状态机栏同步。
	void stateFocusChanged(int node);
	void conditionSelected(int edgeIndex);

protected:
	bool eventFilter(QObject *watched, QEvent *event) override;
	void keyPressEvent(QKeyEvent *event) override;
	void resizeEvent(QResizeEvent *event) override;
	void closeEvent(QCloseEvent *event) override;

private:
	void buildUi();
	void updateColors();
	void updateTitle();
	void updatePinButton();
	void clearConditionSelection();
	void clearInteractionSelection();
	void installDismissFilter(bool install);

	hdl::StateGraph m_graph;
	QString m_filePath;
	QString m_themeId;
	bool m_tabMode = false;
	bool m_pinned = false;
	bool m_dismissFilter = false;
	bool m_dragging = false;
	QPoint m_dragOffset;

	QFrame *m_header = nullptr;
	QWidget *m_titleRow = nullptr;
	QWidget *m_metaRow = nullptr;
	QLabel *m_title = nullptr;
	QLabel *m_subtitle = nullptr;
	QComboBox *m_layoutCombo = nullptr;
	QComboBox *m_modeCombo = nullptr;
	QCheckBox *m_valuesCheck = nullptr;
	QCheckBox *m_focusRelayoutCheck = nullptr;
	QToolButton *m_pinButton = nullptr;
	QToolButton *m_expandButton = nullptr;
	QToolButton *m_closeButton = nullptr;
	int m_selectedCondition = -1;
	StateGraphCanvas *m_canvas = nullptr;
	QSizeGrip *m_sizeGrip = nullptr;
};

} // namespace svedit::diagram

// 左栏「状态机」面板：跟随当前激活的状态跳转图标签页，上方状态列表、下方条件编号列表。
#pragma once

#include <QMetaObject>
#include <QPointer>
#include <QVector>
#include <QWidget>

class QDockWidget;
class QLabel;
class QTreeWidget;
class QTreeWidgetItem;

namespace svedit {
class PanelMenuButton;
}

namespace svedit::diagram {

class StateGraphView;

class StateMachinePanel : public QWidget {
	Q_OBJECT

public:
	explicit StateMachinePanel(QWidget *parent = nullptr);

	/// 绑定左栏 dock（头行「⋯」菜单接管浮动/关闭，停靠时隐藏默认标题栏）。
	void setPanelDock(QDockWidget *dock);
	/// 绑定当前激活的状态跳转图；nullptr 清空列表。
	void setView(StateGraphView *view);
	StateGraphView *view() const { return m_view.data(); }

	/// 主题切换后刷新数值/行号/条件编号的列前景色。
	void refreshColors();

private:
	void rebuild();
	void clearViewConnections();
	void syncStateFocus(int node);
	void syncConditionSelection(int edgeIndex);
	QTreeWidgetItem *itemForNode(int node) const;
	QTreeWidgetItem *itemForEdge(int edgeIndex) const;

	QPointer<StateGraphView> m_view;
	QVector<QMetaObject::Connection> m_viewConnections;
	QTreeWidget *m_stateTree = nullptr;
	QTreeWidget *m_conditionTree = nullptr;
	QLabel *m_stateCount = nullptr;
	QLabel *m_conditionCount = nullptr;
	PanelMenuButton *m_panelMenu = nullptr;
};

} // namespace svedit::diagram

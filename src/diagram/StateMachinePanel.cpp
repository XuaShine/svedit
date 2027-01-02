#include "diagram/StateMachinePanel.h"

#include "app/PanelMenuButton.h"
#include "diagram/StateGraphView.h"

#include <QBrush>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPalette>
#include <QSplitter>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>

namespace svedit::diagram {

namespace {

QWidget *makeSection(QWidget *parent, const QString &title, QTreeWidget *tree,
	QLabel **countLabel, PanelMenuButton **menuButton = nullptr)
{
	auto *section = new QWidget(parent);
	auto *layout = new QVBoxLayout(section);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);

	auto *header = new QWidget(section);
	header->setAutoFillBackground(true);
	header->setBackgroundRole(QPalette::Button);
	header->setFixedHeight(28);
	auto *headerLayout = new QHBoxLayout(header);
	headerLayout->setContentsMargins(8, 0, 8, 0);
	headerLayout->setSpacing(6);

	auto *titleLabel = new QLabel(title, header);
	QFont titleFont = titleLabel->font();
	titleFont.setBold(true);
	titleLabel->setFont(titleFont);
	headerLayout->addWidget(titleLabel);
	headerLayout->addStretch(1);
	auto *count = new QLabel(header);
	count->setObjectName(QStringLiteral("stateMachineSectionCount"));
	QFont countFont = count->font();
	countFont.setPointSizeF(std::max(7.0, countFont.pointSizeF() - 1.0));
	count->setFont(countFont);
	headerLayout->addWidget(count);
	*countLabel = count;
	if (menuButton) {
		auto *menu = new PanelMenuButton(header);
		headerLayout->addWidget(menu);
		*menuButton = menu;
	}
	layout->addWidget(header);

	tree->setParent(section);
	layout->addWidget(tree, 1);
	return section;
}

void configureTree(QTreeWidget *tree, const QString &objectName,
	const QStringList &headers)
{
	tree->setObjectName(objectName);
	tree->setColumnCount(headers.size());
	tree->setHeaderLabels(headers);
	tree->setRootIsDecorated(false);
	tree->setUniformRowHeights(true);
	tree->setAllColumnsShowFocus(true);
	tree->setSelectionBehavior(QAbstractItemView::SelectRows);
	tree->setSelectionMode(QAbstractItemView::SingleSelection);
	tree->setEditTriggers(QAbstractItemView::NoEditTriggers);
	tree->setIndentation(0);
	tree->setMinimumHeight(80);
	QHeaderView *header = tree->header();
	header->setMinimumSectionSize(24);
	header->setStretchLastSection(false);
}

QColor lineNumberColor(const QWidget *widget)
{
	return widget->palette().color(QPalette::PlaceholderText);
}

} // namespace

StateMachinePanel::StateMachinePanel(QWidget *parent)
	: QWidget(parent)
{
	setObjectName(QStringLiteral("stateMachinePanel"));
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);

	auto *splitter = new QSplitter(Qt::Vertical, this);
	splitter->setObjectName(QStringLiteral("stateMachineSplitter"));
	splitter->setChildrenCollapsible(false);
	splitter->setHandleWidth(5);

	m_stateTree = new QTreeWidget;
	m_stateTree->setObjectName(QStringLiteral("stateMachineStateTree"));
	configureTree(m_stateTree, QStringLiteral("stateMachineStateTree"),
		{QStringLiteral("值"), QStringLiteral("状态"), QStringLiteral("行")});
	m_stateTree->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
	m_stateTree->header()->setSectionResizeMode(1, QHeaderView::Stretch);
	m_stateTree->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
	m_stateTree->headerItem()->setTextAlignment(2, Qt::AlignRight | Qt::AlignVCenter);
	connect(m_stateTree, &QTreeWidget::itemClicked, this,
		[this](QTreeWidgetItem *item, int) {
			if (!m_view || !item)
				return;
			m_view->focusStateFromPanel(item->data(0, Qt::UserRole).toInt());
		});
	connect(m_stateTree, &QTreeWidget::itemDoubleClicked, this,
		[this](QTreeWidgetItem *item, int) {
			if (!m_view || !item)
				return;
			const int node = item->data(0, Qt::UserRole).toInt();
			m_view->focusStateFromPanel(node);
			m_view->activateNode(node);
		});

	m_conditionTree = new QTreeWidget;
	m_conditionTree->setObjectName(QStringLiteral("stateMachineConditionTree"));
	configureTree(m_conditionTree, QStringLiteral("stateMachineConditionTree"),
		{QStringLiteral("#"), QStringLiteral("行"), QStringLiteral("条件")});
	m_conditionTree->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
	m_conditionTree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
	m_conditionTree->header()->setSectionResizeMode(2, QHeaderView::Stretch);
	m_conditionTree->headerItem()->setTextAlignment(0, Qt::AlignCenter);
	m_conditionTree->headerItem()->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
	connect(m_conditionTree, &QTreeWidget::itemClicked, this,
		[this](QTreeWidgetItem *item, int) {
			if (!m_view || !item)
				return;
			m_view->highlightCondition(item->data(0, Qt::UserRole).toInt());
		});
	connect(m_conditionTree, &QTreeWidget::itemDoubleClicked, this,
		[this](QTreeWidgetItem *item, int) {
			if (!m_view || !item)
				return;
			const int edgeIndex = item->data(0, Qt::UserRole).toInt();
			m_view->highlightCondition(edgeIndex);
			m_view->activateCondition(edgeIndex);
		});

	splitter->addWidget(makeSection(splitter, QStringLiteral("状态"), m_stateTree,
		&m_stateCount, &m_panelMenu));
	splitter->addWidget(makeSection(splitter, QStringLiteral("条件"), m_conditionTree,
		&m_conditionCount));
	splitter->setStretchFactor(0, 1);
	splitter->setStretchFactor(1, 1);
	splitter->setSizes({300, 460});
	layout->addWidget(splitter, 1);

	clearViewConnections();
	rebuild();
}

void StateMachinePanel::setPanelDock(QDockWidget *dock)
{
	if (m_panelMenu)
		m_panelMenu->setDock(dock);
}

void StateMachinePanel::clearViewConnections()
{
	for (const QMetaObject::Connection &connection : m_viewConnections)
		disconnect(connection);
	m_viewConnections.clear();
}

void StateMachinePanel::setView(StateGraphView *view)
{
	if (m_view.data() == view)
		return;
	clearViewConnections();
	m_view = view;
	if (m_view) {
		m_viewConnections << connect(m_view, &StateGraphView::stateFocusChanged,
			this, &StateMachinePanel::syncStateFocus);
		m_viewConnections << connect(m_view, &StateGraphView::conditionSelected,
			this, &StateMachinePanel::syncConditionSelection);
	}
	rebuild();
}

void StateMachinePanel::refreshColors()
{
	if (!m_view) {
		m_stateTree->viewport()->update();
		m_conditionTree->viewport()->update();
		return;
	}
	const QColor valueColor = palette().color(QPalette::Link);
	const QColor lineColor = lineNumberColor(this);
	for (int i = 0; i < m_stateTree->topLevelItemCount(); ++i) {
		QTreeWidgetItem *item = m_stateTree->topLevelItem(i);
		item->setForeground(0, QBrush(valueColor));
		item->setForeground(2, QBrush(lineColor));
	}
	for (int i = 0; i < m_conditionTree->topLevelItemCount(); ++i) {
		QTreeWidgetItem *item = m_conditionTree->topLevelItem(i);
		const int edgeIndex = item->data(0, Qt::UserRole).toInt();
		QColor numberColor = m_view->edgeColor(edgeIndex);
		if (!numberColor.isValid())
			numberColor = palette().color(QPalette::Text);
		item->setForeground(0, QBrush(numberColor));
		item->setForeground(1, QBrush(lineColor));
	}
	m_stateTree->viewport()->update();
	m_conditionTree->viewport()->update();
}

void StateMachinePanel::rebuild()
{
	m_stateTree->clear();
	m_conditionTree->clear();
	if (!m_view) {
		m_stateCount->setText(QStringLiteral("0 个状态"));
		m_conditionCount->setText(QStringLiteral("0 条条件"));
		return;
	}
	const hdl::StateGraph &graph = m_view->graph();
	for (int i = 0; i < graph.nodes.size(); ++i) {
		const hdl::StateNode &node = graph.nodes.at(i);
		auto *item = new QTreeWidgetItem(m_stateTree);
		item->setText(0, node.value.isEmpty() ? QStringLiteral("—") : node.value);
		item->setText(1, node.name);
		item->setText(2, QString::number(node.line + 1));
		item->setData(0, Qt::UserRole, i);
		item->setTextAlignment(2, Qt::AlignRight | Qt::AlignVCenter);
		item->setToolTip(1, QStringLiteral("%1 · 分支第 %2 行")
			.arg(node.name).arg(node.line + 1));
	}
	int conditionCount = 0;
	for (int i = 0; i < graph.edges.size(); ++i) {
		const hdl::StateEdge &edge = graph.edges.at(i);
		if (edge.from < 0 || edge.from >= graph.nodes.size() || edge.to < 0
			|| edge.to >= graph.nodes.size() || edge.from == edge.to)
			continue;
		auto *item = new QTreeWidgetItem(m_conditionTree);
		item->setText(0, QString::number(i + 1));
		item->setText(1, QString::number(edge.line + 1));
		item->setText(2, m_view->conditionText(i));
		item->setData(0, Qt::UserRole, i);
		item->setTextAlignment(0, Qt::AlignCenter);
		item->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
		item->setToolTip(2, QStringLiteral("%1 → %2 · 第 %3 行：%4")
			.arg(graph.nodes.at(edge.from).name, graph.nodes.at(edge.to).name)
			.arg(edge.line + 1).arg(m_view->conditionText(i)));
		++conditionCount;
	}
	m_stateCount->setText(QStringLiteral("%1 个状态").arg(graph.nodes.size()));
	m_conditionCount->setText(QStringLiteral("%1 条条件").arg(conditionCount));
	refreshColors();
	syncStateFocus(m_view->focusedNode());
	syncConditionSelection(m_view->selectedCondition());
}

QTreeWidgetItem *StateMachinePanel::itemForNode(int node) const
{
	for (int i = 0; i < m_stateTree->topLevelItemCount(); ++i) {
		QTreeWidgetItem *item = m_stateTree->topLevelItem(i);
		if (item->data(0, Qt::UserRole).toInt() == node)
			return item;
	}
	return nullptr;
}

QTreeWidgetItem *StateMachinePanel::itemForEdge(int edgeIndex) const
{
	for (int i = 0; i < m_conditionTree->topLevelItemCount(); ++i) {
		QTreeWidgetItem *item = m_conditionTree->topLevelItem(i);
		if (item->data(0, Qt::UserRole).toInt() == edgeIndex)
			return item;
	}
	return nullptr;
}

void StateMachinePanel::syncStateFocus(int node)
{
	if (!m_view || node < 0) {
		m_stateTree->clearSelection();
		return;
	}
	QTreeWidgetItem *item = itemForNode(node);
	if (!item) {
		m_stateTree->clearSelection();
		return;
	}
	m_stateTree->setCurrentItem(item);
	m_stateTree->scrollToItem(item);
}

void StateMachinePanel::syncConditionSelection(int edgeIndex)
{
	if (!m_view || edgeIndex < 0) {
		m_conditionTree->clearSelection();
		return;
	}
	QTreeWidgetItem *item = itemForEdge(edgeIndex);
	if (!item) {
		m_conditionTree->clearSelection();
		return;
	}
	m_conditionTree->setCurrentItem(item);
	m_conditionTree->scrollToItem(item);
}

} // namespace svedit::diagram

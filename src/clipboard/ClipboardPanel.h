// 剪贴板历史左栏面板：搜索、滚轮/键盘选择、固定（跨会话落盘）、插入可撤销。
#pragma once

#include "clipboard/ClipboardHistory.h"
#include "settings/AppSettings.h"

#include <QFont>
#include <QWidget>

class QDockWidget;
class QLabel;
class QLineEdit;
class QToolButton;

namespace svedit {
class PanelMenuButton;
}

namespace svedit::clipboard {

class ClipboardListArea;

/// 面板内部内容区（搜索/计数/列表/底部提示）；由主窗口放进左侧 dock。
class ClipboardPanel : public QWidget {
	Q_OBJECT

public:
	explicit ClipboardPanel(ClipboardHistory *history, QWidget *parent = nullptr);

	/// 绑定所在 dock：头行末尾出现「⋯」面板菜单，dock 标题栏被摘掉。
	void setPanelDock(QDockWidget *dock);
	void setSettings(const AppSettings &settings);
	/// 历史变化、或面板重新显示时刷新列表（尽量保持原选中条目）。
	void refreshFromHistory();
	/// 跳到搜索框并全选，便于直接键入新过滤词。
	void focusSearch();
	/// 供测试/状态查询：当前可见条目数、选中历史下标。
	int visibleEntryCount() const { return m_visible.size(); }
	/// 当前列表高度能完整显示的行数（翻页步长）。
	int visibleRowCount() const;
	int selectedHistoryIndex() const;

signals:
	void pasteRequested(const QString &text, bool copyOnly);
	/// 用户在面板内按 Esc（搜索框无内容时）请求关闭/隐藏左栏。
	void closeRequested();
	/// 在设置菜单里改条目字体/字号后发出；主窗口写入设置。
	void fontSettingsChanged(const QString &family, int pointSize);

protected:
	bool eventFilter(QObject *watched, QEvent *event) override;
	void changeEvent(QEvent *event) override;

private:
	friend class ClipboardListArea;

	static constexpr int kMinRowHeight = 44;
	static constexpr int kDividerHeight = 12;

	QFont entryFont() const;
	QFont metaFont() const;
	int rowHeight() const;
	void applyEntryFont(const QString &family, int pointSize);
	void applySearchStyle() const;
	void applyLabelColors() const;
	void showSettingsMenu();
	void showRowMenu(const QPoint &localPos, const QPoint &globalPos);

	int visibleRows() const;
	int pinnedInVisible() const;
	bool showDivider() const;
	int rowOffset(int visibleIndex) const;
	QRect rowRect(int visibleIndex) const;
	QRect starRect(int visibleIndex) const;
	int visibleIndexAt(const QPoint &pos) const;
	void rebuildFilter(bool keepSelection);
	void ensureSelectionVisible();
	void moveSelection(int delta, bool page = false);
	void togglePin(int visibleIndex);
	void removeEntry(int visibleIndex);
	void activate(int visibleIndex, bool copyOnly);
	void handleKey(QKeyEvent *event);
	void updateCountLabel();
	void paintList(QWidget *target, QPaintEvent *event);
	void wheelList(QWheelEvent *event);
	void mousePressList(QMouseEvent *event);
	void mouseDoubleClickList(QMouseEvent *event);
	void contextMenuList(QContextMenuEvent *event);

	ClipboardHistory *m_history = nullptr;
	QLineEdit *m_search = nullptr;
	QLabel *m_countLabel = nullptr;
	QLabel *m_hintLabel = nullptr;
	QToolButton *m_settingsButton = nullptr;
	PanelMenuButton *m_panelMenu = nullptr;
	ClipboardListArea *m_listArea = nullptr;
	AppSettings m_settings;
	QVector<int> m_visible;
	int m_selected = 0;
	int m_firstVisible = 0;
	int m_wheelAccum = 0;
	bool m_suppressContextMenuOnce = false;
};

} // namespace svedit::clipboard

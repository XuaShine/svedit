#include "clipboard/ClipboardPanel.h"

#include "app/PanelMenuButton.h"
#include "app/Theme.h"
#include "resources/BundledFont.h"

#include <QAction>
#include <QApplication>
#include <QContextMenuEvent>
#include <QCursor>
#include <QDateTime>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QSet>
#include <QTimer>
#include <QToolButton>
#include <QToolTip>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <algorithm>

namespace svedit::clipboard {

/// 列表绘制区：填满面板剩余高度，行高随条目字号变化；没有为底部提示预留死空白。
class ClipboardListArea : public QWidget {
public:
	explicit ClipboardListArea(ClipboardPanel *owner)
		: QWidget(owner), m_owner(owner) {
		setObjectName(QStringLiteral("clipboardList"));
		setFocusPolicy(Qt::StrongFocus);
		setMouseTracking(true);
		setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
		setMinimumHeight(80);
		setAttribute(Qt::WA_OpaquePaintEvent, false);
	}

protected:
	void paintEvent(QPaintEvent *event) override { m_owner->paintList(this, event); }
	void keyPressEvent(QKeyEvent *event) override { m_owner->handleKey(event); }
	void wheelEvent(QWheelEvent *event) override { m_owner->wheelList(event); }
	void mousePressEvent(QMouseEvent *event) override { m_owner->mousePressList(event); }
	void mouseDoubleClickEvent(QMouseEvent *event) override
	{
		m_owner->mouseDoubleClickList(event);
	}
	void contextMenuEvent(QContextMenuEvent *event) override
	{
		m_owner->contextMenuList(event);
	}

private:
	ClipboardPanel *m_owner = nullptr;
};

ClipboardPanel::ClipboardPanel(ClipboardHistory *history, QWidget *parent)
	: QWidget(parent), m_history(history) {
	setObjectName(QStringLiteral("clipboardPanel"));
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(4, 4, 4, 4);
	layout->setSpacing(4);

	auto *header = new QHBoxLayout();
	header->setSpacing(4);
	auto *title = new QLabel(QStringLiteral("剪切板历史"), this);
	QFont titleFont = title->font();
	titleFont.setBold(true);
	title->setFont(titleFont);
	header->addWidget(title);
	m_countLabel = new QLabel(this);
	m_countLabel->setObjectName(QStringLiteral("clipboardCountLabel"));
	QFont meta = QApplication::font();
	meta.setPointSizeF(9.0);
	m_countLabel->setFont(meta);
	header->addWidget(m_countLabel);
	header->addStretch(1);
	m_settingsButton = new QToolButton(this);
	m_settingsButton->setObjectName(QStringLiteral("clipboardSettingsButton"));
	m_settingsButton->setText(QStringLiteral("设置"));
	m_settingsButton->setAutoRaise(true);
	m_settingsButton->setFocusPolicy(Qt::NoFocus);
	m_settingsButton->setToolTip(QStringLiteral("设置剪贴板条目的字体与字号"));
	QFont buttonFont = QApplication::font();
	buttonFont.setPointSizeF(9.0);
	m_settingsButton->setFont(buttonFont);
	connect(m_settingsButton, &QToolButton::clicked, this,
		&ClipboardPanel::showSettingsMenu);
	header->addWidget(m_settingsButton);
	m_panelMenu = new PanelMenuButton(this);
	header->addWidget(m_panelMenu);
	layout->addLayout(header);

	m_search = new QLineEdit(this);
	m_search->setObjectName(QStringLiteral("clipboardSearch"));
	m_search->setPlaceholderText(QStringLiteral("输入以筛选…"));
	m_search->setClearButtonEnabled(true);
	m_search->setFrame(false);
	m_search->setFixedHeight(28);
	m_search->installEventFilter(this);
	connect(m_search, &QLineEdit::textChanged, this, [this] {
		rebuildFilter(false);
		updateCountLabel();
	});
	layout->addWidget(m_search);

	m_listArea = new ClipboardListArea(this);
	layout->addWidget(m_listArea, 1);

	m_hintLabel = new QLabel(QStringLiteral(
		"↑↓/滚轮 选择 · Enter 粘贴 · Ctrl+Enter 仅复制\n"
		"F2 / Ctrl+P 固定 · Del 删除 · 右键条目：更多"), this);
	m_hintLabel->setObjectName(QStringLiteral("clipboardHintLabel"));
	m_hintLabel->setTextFormat(Qt::PlainText);
	m_hintLabel->setWordWrap(true);
	QFont hintFont = QApplication::font();
	hintFont.setPointSizeF(8.0);
	m_hintLabel->setFont(hintFont);
	applyLabelColors();
	m_hintLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
	layout->addWidget(m_hintLabel);

	rebuildFilter(false);
	updateCountLabel();
}

void ClipboardPanel::setPanelDock(QDockWidget *dock) {
	if (m_panelMenu)
		m_panelMenu->setDock(dock);
}

void ClipboardPanel::setSettings(const AppSettings &settings) {
	m_settings = settings;
	applySearchStyle();
	applyLabelColors();
	ensureSelectionVisible();
	updateCountLabel();
	if (m_listArea)
		m_listArea->update();
}

void ClipboardPanel::applyLabelColors() const {
	const QString color = mutedTextColor(palette()).name();
	if (m_countLabel)
		m_countLabel->setStyleSheet(QStringLiteral("color: %1;").arg(color));
	if (m_hintLabel)
		m_hintLabel->setStyleSheet(QStringLiteral("color: %1;").arg(color));
}

void ClipboardPanel::changeEvent(QEvent *event) {
	QWidget::changeEvent(event);
	if (event->type() == QEvent::PaletteChange || event->type() == QEvent::StyleChange) {
		applySearchStyle();
		applyLabelColors();
		if (m_listArea)
			m_listArea->update();
	}
}

QFont ClipboardPanel::entryFont() const {
	const qreal pointSize = m_settings.clipboardFontSize > 0
		? qreal(m_settings.clipboardFontSize)
		: std::max(8.0, qreal(m_settings.pointSize) - 1.0);
	const QString family = m_settings.clipboardFontFamily.trimmed();
	if (family.isEmpty()) {
		QFont font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
		font.setPointSizeF(pointSize);
		font.setStyleHint(QFont::Monospace);
		font.setKerning(false);
		return font;
	}
	if (family == QLatin1String("svedit-bundled-mono"))
		return svedit::BundledFont::codeFont(pointSize);
	QFont font(family);
	font.setPointSizeF(pointSize);
	font.setFixedPitch(true);
	font.setStyleHint(QFont::Monospace);
	font.setKerning(false);
	return font;
}

QFont ClipboardPanel::metaFont() const {
	QFont font = QApplication::font();
	font.setPointSizeF(9.0);
	return font;
}

int ClipboardPanel::rowHeight() const {
	const int entryHeight = std::max(18, QFontMetrics(entryFont()).height());
	const int metaHeight = std::max(15, QFontMetrics(metaFont()).height());
	return std::max(kMinRowHeight, 4 + entryHeight + 2 + metaHeight + 4);
}

void ClipboardPanel::applyEntryFont(const QString &family, int pointSize) {
	if (m_settings.clipboardFontFamily == family
		&& m_settings.clipboardFontSize == pointSize)
		return;
	m_settings.clipboardFontFamily = family;
	m_settings.clipboardFontSize = pointSize;
	ensureSelectionVisible();
	if (m_listArea)
		m_listArea->update();
	emit fontSettingsChanged(family, pointSize);
}

void ClipboardPanel::applySearchStyle() const {
	if (!m_search)
		return;
	const QPalette pal = palette();
	const QColor border = pal.color(QPalette::Mid);
	const QColor base = pal.color(QPalette::Base);
	const QColor text = pal.color(QPalette::Text);
	const QColor selection = pal.color(QPalette::Highlight);
	m_search->setStyleSheet(QStringLiteral(
		"QLineEdit { border: 1px solid %1; border-radius: 6px; padding: 2px 8px;"
		" background: %2; color: %3; selection-background-color: %4;"
		" selection-color: %5; }")
		.arg(border.name(), base.name(), text.name(), selection.name(),
			pal.color(QPalette::HighlightedText).name()));
	QFont font = QApplication::font();
	font.setPointSizeF(9.5);
	m_search->setFont(font);
}

void ClipboardPanel::showSettingsMenu() {
	QMenu menu(this);
	menu.setObjectName(QStringLiteral("clipboardSettingsMenu"));
	QMenu *fontMenu = menu.addMenu(QStringLiteral("条目字体"));
	QSet<QString> listedData;
	const auto addFont = [&](const QString &label, const QString &value) {
		const QString key = value.isEmpty() ? QStringLiteral("<system>")
			: value.toCaseFolded();
		if (listedData.contains(key))
			return;
		listedData.insert(key);
		QAction *action = fontMenu->addAction(label);
		action->setCheckable(true);
		action->setChecked(m_settings.clipboardFontFamily == value);
		action->setData(value);
		connect(action, &QAction::triggered, this, [this, value] {
			applyEntryFont(value, m_settings.clipboardFontSize);
		});
	};
	addFont(QStringLiteral("随包：霞鹜文楷等宽"),
		QStringLiteral("svedit-bundled-mono"));
	addFont(QStringLiteral("跟随系统等宽"), QString());
	const BundledFontReport &report = svedit::BundledFont::install();
	for (const BundledFontEntry &entry : report.entries) {
		if (entry.family.isEmpty() || entry.defaultFont)
			continue;
		addFont(QStringLiteral("随包：%1").arg(entry.displayName), entry.family);
	}
	QFontDatabase database;
	for (const QString &family : database.families()) {
		if (database.isFixedPitch(family))
			addFont(family, family);
	}
	if (!m_settings.clipboardFontFamily.isEmpty()
		&& !listedData.contains(m_settings.clipboardFontFamily.toCaseFolded())) {
		addFont(QStringLiteral("%1（当前）").arg(m_settings.clipboardFontFamily),
			m_settings.clipboardFontFamily);
	}

	QMenu *sizeMenu = menu.addMenu(QStringLiteral("条目字号"));
	const auto addSize = [&](const QString &label, int value) {
		QAction *action = sizeMenu->addAction(label);
		action->setCheckable(true);
		action->setChecked(m_settings.clipboardFontSize == value);
		action->setData(value);
		connect(action, &QAction::triggered, this, [this, value] {
			applyEntryFont(m_settings.clipboardFontFamily, value);
		});
	};
	addSize(QStringLiteral("跟随默认（代码字号-1）"), 0);
	for (int size = 8; size <= 24; ++size)
		addSize(QStringLiteral("%1 磅").arg(size), size);
	for (int size : {26, 28, 32})
		addSize(QStringLiteral("%1 磅").arg(size), size);

	if (m_settingsButton)
		menu.exec(m_settingsButton->mapToGlobal(
			QPoint(0, m_settingsButton->height() + 2)));
}

void ClipboardPanel::updateCountLabel() {
	if (!m_countLabel)
		return;
	const QString needle = m_search ? m_search->text().trimmed() : QString();
	if (!needle.isEmpty()) {
		m_countLabel->setText(QStringLiteral("匹配 %1 条").arg(m_visible.size()));
		return;
	}
	m_countLabel->setText(QStringLiteral("固定 %1 · 最近 %2")
		.arg(m_history->pinnedCount()).arg(m_history->recentCount()));
}

int ClipboardPanel::visibleRows() const {
	if (!m_listArea)
		return 1;
	const int available = std::max(1, m_listArea->height());
	return std::max(1, available / rowHeight());
}

int ClipboardPanel::visibleRowCount() const {
	return visibleRows();
}

int ClipboardPanel::pinnedInVisible() const {
	int count = 0;
	for (int index : m_visible) {
		if (index >= 0 && index < m_history->entries().size()
			&& m_history->entries().at(index).pinned)
			++count;
	}
	return count;
}

bool ClipboardPanel::showDivider() const {
	if (m_search && !m_search->text().trimmed().isEmpty())
		return false;
	const int pinned = pinnedInVisible();
	return pinned > 0 && pinned < m_visible.size();
}

int ClipboardPanel::rowOffset(int visibleIndex) const {
	int offset = 0;
	const int pinned = pinnedInVisible();
	const int rowH = rowHeight();
	for (int i = 0; i < visibleIndex && i < m_visible.size(); ++i) {
		offset += rowH;
		if (showDivider() && i == pinned - 1)
			offset += kDividerHeight;
	}
	return offset;
}

QRect ClipboardPanel::rowRect(int visibleIndex) const {
	const int top = rowOffset(m_firstVisible + visibleIndex)
		- rowOffset(m_firstVisible);
	const int w = m_listArea ? m_listArea->width() : width();
	return QRect(0, top, w, rowHeight());
}

QRect ClipboardPanel::starRect(int visibleIndex) const {
	const QRect row = rowRect(visibleIndex);
	return QRect(row.right() - 46,
		row.top() + std::max(4, (rowHeight() - 24) / 2), 32, 24);
}

int ClipboardPanel::visibleIndexAt(const QPoint &pos) const {
	if (!m_listArea || pos.y() < 0 || pos.y() >= m_listArea->height())
		return -1;
	for (int row = 0; m_firstVisible + row < m_visible.size(); ++row) {
		const QRect rect = rowRect(row);
		if (rect.top() >= m_listArea->height())
			break;
		if (rect.contains(pos))
			return m_firstVisible + row;
	}
	return -1;
}

int ClipboardPanel::selectedHistoryIndex() const {
	if (m_selected < 0 || m_selected >= m_visible.size())
		return -1;
	return m_visible.at(m_selected);
}

void ClipboardPanel::rebuildFilter(bool keepSelection) {
	const int keep = keepSelection ? selectedHistoryIndex() : -1;
	const QString needle = m_search ? m_search->text() : QString();
	m_visible = m_history->filtered(needle);
	m_selected = 0;
	m_firstVisible = 0;
	if (keep >= 0) {
		const int position = m_visible.indexOf(keep);
		if (position >= 0)
			m_selected = position;
	}
	ensureSelectionVisible();
	updateCountLabel();
	if (m_listArea)
		m_listArea->update();
}

void ClipboardPanel::refreshFromHistory() {
	// 历史新增条目会插到最前；按“选中条目的文本”跟住它，避免刷新后选中跳到别人。
	const int selectedIndex = selectedHistoryIndex();
	const QString keepText = selectedIndex >= 0
		? m_history->entries().at(selectedIndex).text : QString();
	rebuildFilter(false);
	if (!keepText.isEmpty()) {
		for (int i = 0; i < m_visible.size(); ++i) {
			const int historyIndex = m_visible.at(i);
			if (historyIndex >= 0 && historyIndex < m_history->entries().size()
				&& m_history->entries().at(historyIndex).text == keepText) {
				m_selected = i;
				break;
			}
		}
		ensureSelectionVisible();
		if (m_listArea)
			m_listArea->update();
	}
}

void ClipboardPanel::focusSearch() {
	if (!m_search)
		return;
	m_search->setFocus(Qt::OtherFocusReason);
	m_search->selectAll();
}

void ClipboardPanel::ensureSelectionVisible() {
	if (m_visible.isEmpty()) {
		m_selected = 0;
		m_firstVisible = 0;
		return;
	}
	m_selected = std::clamp(m_selected, 0, int(m_visible.size()) - 1);
	if (m_selected < m_firstVisible)
		m_firstVisible = m_selected;
	const int rows = visibleRows();
	if (m_selected >= m_firstVisible + rows)
		m_firstVisible = m_selected - rows + 1;
	m_firstVisible = std::clamp(m_firstVisible, 0,
		std::max(0, int(m_visible.size()) - rows));
}

void ClipboardPanel::activate(int visibleIndex, bool copyOnly) {
	if (visibleIndex < 0 || visibleIndex >= m_visible.size())
		return;
	const int historyIndex = m_visible.at(visibleIndex);
	const Entry entry = m_history->entries().at(historyIndex);
	m_history->addText(entry.text, entry.file, entry.line);
	emit pasteRequested(entry.text, copyOnly);
	refreshFromHistory();
}

void ClipboardPanel::togglePin(int visibleIndex) {
	if (visibleIndex < 0 || visibleIndex >= m_visible.size())
		return;
	const int historyIndex = m_visible.at(visibleIndex);
	const Entry entry = m_history->entries().at(historyIndex);
	if (!m_history->setPinned(historyIndex, !entry.pinned)) {
		const QRect row = rowRect(visibleIndex - m_firstVisible);
		QToolTip::showText(m_listArea ? m_listArea->mapToGlobal(
			QPoint(row.center().x(), row.top())) : QCursor::pos(),
			QStringLiteral("最多固定 %1 条；请先取消一条").arg(ClipboardHistory::kMaxPinned),
			this);
		return;
	}
	// 固定后条目会换位置：按文本在新顺序里找回它，保持选中不跳。
	rebuildFilter(false);
	for (int i = 0; i < m_visible.size(); ++i) {
		const int index = m_visible.at(i);
		if (m_history->entries().at(index).text == entry.text) {
			m_selected = i;
			break;
		}
	}
	ensureSelectionVisible();
	if (m_listArea)
		m_listArea->update();
}

void ClipboardPanel::removeEntry(int visibleIndex) {
	if (visibleIndex < 0 || visibleIndex >= m_visible.size())
		return;
	const int historyIndex = m_visible.at(visibleIndex);
	const int position = m_selected;
	m_history->remove(historyIndex);
	rebuildFilter(false);
	m_selected = std::min(position, std::max(0, int(m_visible.size()) - 1));
	ensureSelectionVisible();
	if (m_listArea)
		m_listArea->update();
}

void ClipboardPanel::moveSelection(int delta, bool page) {
	if (m_visible.isEmpty())
		return;
	const int step = page ? visibleRows() : 1;
	m_selected = std::clamp(m_selected + delta * step, 0, int(m_visible.size()) - 1);
	ensureSelectionVisible();
	if (m_listArea)
		m_listArea->update();
}

void ClipboardPanel::handleKey(QKeyEvent *event) {
	switch (event->key()) {
	case Qt::Key_Escape:
		if (m_search && !m_search->text().isEmpty()) {
			m_search->clear();
			event->accept();
			return;
		}
		emit closeRequested();
		event->accept();
		return;
	case Qt::Key_Up:
		moveSelection(-1);
		event->accept();
		return;
	case Qt::Key_Down:
		moveSelection(1);
		event->accept();
		return;
	case Qt::Key_PageUp:
		moveSelection(-1, true);
		event->accept();
		return;
	case Qt::Key_PageDown:
		moveSelection(1, true);
		event->accept();
		return;
	case Qt::Key_Home:
		moveSelection(-m_visible.size());
		event->accept();
		return;
	case Qt::Key_End:
		moveSelection(m_visible.size());
		event->accept();
		return;
	case Qt::Key_Return:
	case Qt::Key_Enter:
		activate(m_selected, event->modifiers() & Qt::ControlModifier);
		event->accept();
		return;
	case Qt::Key_Delete:
		removeEntry(m_selected);
		event->accept();
		return;
	case Qt::Key_F2:
		togglePin(m_selected);
		event->accept();
		return;
	case Qt::Key_P:
		if (event->modifiers() & Qt::ControlModifier) {
			togglePin(m_selected);
			event->accept();
			return;
		}
		break;
	default:
		break;
	}
	event->ignore();
}

bool ClipboardPanel::eventFilter(QObject *watched, QEvent *event) {
	if (watched == m_search && event->type() == QEvent::KeyPress) {
		auto *keyEvent = static_cast<QKeyEvent *>(event);
		const int key = keyEvent->key();
		if (key == Qt::Key_Up || key == Qt::Key_Down || key == Qt::Key_PageUp
			|| key == Qt::Key_PageDown || key == Qt::Key_Home || key == Qt::Key_End
			|| key == Qt::Key_Return || key == Qt::Key_Enter || key == Qt::Key_Escape
			|| key == Qt::Key_Delete || key == Qt::Key_F2
			|| (key == Qt::Key_P && (keyEvent->modifiers() & Qt::ControlModifier) != 0)) {
			handleKey(keyEvent);
			return true;
		}
	}
	return QWidget::eventFilter(watched, event);
}

void ClipboardPanel::wheelList(QWheelEvent *event) {
	const int angle = event->angleDelta().y();
	if (angle != 0) {
		const int steps = angle / 120;
		if (steps != 0)
			moveSelection(-steps);
		event->accept();
		return;
	}
	const int rowH = rowHeight();
	m_wheelAccum += event->pixelDelta().y();
	while (m_wheelAccum >= rowH / 2) {
		moveSelection(-1);
		m_wheelAccum -= rowH;
	}
	while (m_wheelAccum <= -rowH / 2) {
		moveSelection(1);
		m_wheelAccum += rowH;
	}
	event->accept();
}

void ClipboardPanel::mousePressList(QMouseEvent *event) {
	if (event->button() == Qt::RightButton) {
		m_suppressContextMenuOnce = true;
		showRowMenu(event->pos(), event->globalPos());
		QTimer::singleShot(250, this, [this] { m_suppressContextMenuOnce = false; });
		event->accept();
		return;
	}
	if (event->button() != Qt::LeftButton) {
		event->ignore();
		return;
	}
	if (m_listArea)
		m_listArea->setFocus(Qt::MouseFocusReason);
	const int visibleIndex = visibleIndexAt(event->pos());
	if (visibleIndex < 0)
		return;
	if (starRect(visibleIndex - m_firstVisible).contains(event->pos())) {
		m_selected = visibleIndex;
		togglePin(visibleIndex);
	} else {
		m_selected = visibleIndex;
		ensureSelectionVisible();
		if (m_listArea)
			m_listArea->update();
	}
	event->accept();
}

void ClipboardPanel::mouseDoubleClickList(QMouseEvent *event) {
	if (event->button() != Qt::LeftButton)
		return;
	const int visibleIndex = visibleIndexAt(event->pos());
	if (visibleIndex >= 0) {
		activate(visibleIndex, false);
		event->accept();
	}
}

void ClipboardPanel::contextMenuList(QContextMenuEvent *event) {
	if (m_suppressContextMenuOnce) {
		m_suppressContextMenuOnce = false;
		event->accept();
		return;
	}
	showRowMenu(event->pos(), event->globalPos());
	event->accept();
}

void ClipboardPanel::showRowMenu(const QPoint &localPos, const QPoint &globalPos) {
	const int visibleIndex = visibleIndexAt(localPos);
	if (visibleIndex < 0)
		return;
	m_selected = visibleIndex;
	ensureSelectionVisible();
	if (m_listArea)
		m_listArea->update();
	const int historyIndex = m_visible.at(visibleIndex);
	const bool pinned = m_history->entries().at(historyIndex).pinned;
	QMenu menu(this);
	QAction *pinAction = menu.addAction(pinned ? QStringLiteral("取消固定")
		: QStringLiteral("固定到顶部"));
	QAction *deleteAction = menu.addAction(QStringLiteral("删除这一条"));
	menu.addSeparator();
	QAction *clearAction = menu.addAction(QStringLiteral("清空最近（保留固定）"));
	QAction *chosen = menu.exec(globalPos);
	if (chosen == pinAction)
		togglePin(visibleIndex);
	else if (chosen == deleteAction)
		removeEntry(visibleIndex);
	else if (chosen == clearAction) {
		m_history->clearRecent();
		rebuildFilter(false);
	}
}

void ClipboardPanel::paintList(QWidget *target, QPaintEvent *) {
	QPainter painter(target);
	painter.setRenderHint(QPainter::Antialiasing, true);
	const QPalette pal = target->palette();
	const QColor muted = svedit::mutedTextColor(pal);
	const QColor highlight = pal.color(QPalette::Highlight);
	const QColor highlightedText = pal.color(QPalette::HighlightedText);
	const QRect area = target->rect();
	painter.fillRect(area, pal.color(QPalette::Base));
	painter.setPen(QPen(pal.color(QPalette::Mid), 1));
	painter.drawRect(area.adjusted(0, 0, -1, -1));

	const QFont mono = entryFont();
	const QFont entryMeta = metaFont();
	const int rowH = rowHeight();
	const int entryHeight = std::max(12, rowH - 26);
	if (m_visible.isEmpty()) {
		painter.setPen(muted);
		painter.drawText(area, Qt::AlignCenter,
			m_search && !m_search->text().trimmed().isEmpty()
				? QStringLiteral("没有匹配的条目")
				: QStringLiteral("还没有复制过内容"));
		return;
	}

	painter.save();
	painter.setClipRect(area.adjusted(1, 1, -1, -1));
	const int rowsToShow = std::max(visibleRows(),
		std::min(int(m_visible.size()) - m_firstVisible + 1, visibleRows() + 1));
	const int pinnedVisible = pinnedInVisible();
	for (int row = 0; row < rowsToShow; ++row) {
		const int visibleIndex = m_firstVisible + row;
		if (visibleIndex >= m_visible.size())
			break;
		const QRect rectRow = rowRect(row);
		if (rectRow.top() >= area.height())
			break;
		const int historyIndex = m_visible.at(visibleIndex);
		const Entry &entry = m_history->entries().at(historyIndex);
		const bool selected = visibleIndex == m_selected;
		if (selected) {
			QPainterPath selection;
			selection.addRoundedRect(QRectF(rectRow.adjusted(4, 2, -4, -2)), 5, 5);
			painter.fillPath(selection, highlight);
		}
		const QColor textColor = selected ? highlightedText : pal.color(QPalette::Text);
		painter.setFont(mono);
		painter.setPen(textColor);
		const QString flat = entry.text.split(QLatin1Char('\n')).first();
		const int textWidth = std::max(20, rectRow.width() - 116);
		painter.drawText(QRect(rectRow.left() + 12, rectRow.top() + 4,
				textWidth, entryHeight),
			Qt::AlignLeft | Qt::AlignVCenter,
			QFontMetrics(mono).elidedText(flat, Qt::ElideRight, textWidth));
		painter.setFont(entryMeta);
		painter.setPen(selected ? highlightedText : muted);
		QString source = entry.file.isEmpty() ? QStringLiteral("系统")
			: QFileInfo(entry.file).fileName()
				+ (entry.line >= 0 ? QStringLiteral(":%1").arg(entry.line + 1) : QString());
		if (entry.truncated)
			source += QStringLiteral(" · 已截断");
		painter.drawText(QRect(rectRow.left() + 12,
				rectRow.top() + 4 + entryHeight + 2, textWidth, 16),
			Qt::AlignLeft | Qt::AlignVCenter,
			QStringLiteral("%1 · %2").arg(source, entry.time.toString(
				QStringLiteral("HH:mm"))));
		QFont starFont = mono;
		starFont.setPointSizeF(std::clamp(mono.pointSizeF(), 10.0, 14.0));
		painter.setFont(starFont);
		painter.setPen(selected ? highlightedText
			: (entry.pinned ? highlight : muted));
		painter.drawText(starRect(row), Qt::AlignRight | Qt::AlignVCenter,
			entry.pinned ? QStringLiteral("★") : QStringLiteral("☆"));
		if (showDivider() && pinnedVisible > 0 && visibleIndex == pinnedVisible - 1) {
			const int dividerTop = rectRow.bottom() + 1;
			const int dividerBottom = dividerTop + kDividerHeight;
			if (dividerBottom > area.top() && dividerTop < area.bottom()) {
				QColor dividerColor = pal.color(QPalette::Mid);
				dividerColor.setAlpha(150);
				painter.setPen(QPen(dividerColor, 1));
				painter.drawLine(12, dividerTop, area.width() - 12, dividerTop);
				QFont tiny = QApplication::font();
				tiny.setPointSizeF(8);
				painter.setFont(tiny);
				painter.setPen(muted);
				painter.drawText(QRect(0, dividerTop, area.width(), kDividerHeight),
					Qt::AlignCenter, QStringLiteral("最近"));
			}
		}
	}
	painter.restore();

	if (m_visible.size() > visibleRows()) {
		const QRect track(area.width() - 11, 4, 5, std::max(8, area.height() - 8));
		QPainterPath trackPath;
		trackPath.addRoundedRect(QRectF(track), 2.5, 2.5);
		QColor trackColor = pal.color(QPalette::Shadow);
		trackColor.setAlpha(26);
		painter.fillPath(trackPath, trackColor);
		const int rows = visibleRows();
		const int thumbHeight = std::max(24,
			int(track.height() * rows / int(m_visible.size())));
		const int maxFirst = std::max(1, int(m_visible.size()) - rows);
		const int thumbTop = track.top()
			+ (track.height() - thumbHeight) * m_firstVisible / maxFirst;
		QPainterPath thumb;
		thumb.addRoundedRect(QRectF(track.left(), thumbTop, track.width(), thumbHeight),
			2.5, 2.5);
		QColor thumbColor = muted;
		thumbColor.setAlpha(170);
		painter.fillPath(thumb, thumbColor);
	}
}

} // namespace svedit::clipboard

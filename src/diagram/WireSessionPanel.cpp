#include "diagram/WireSessionPanel.h"
#include "resources/BundledFont.h"

#include <QFileInfo>
#include <QColor>
#include <QAction>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSplitter>
#include <QTextBrowser>
#include <QTextDocument>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

namespace svedit::diagram {
namespace {

QString escapedLines(const QStringList &lines) {
	QStringList out;
	for (const QString &line : lines)
		out << line.toHtmlEscaped();
	return out.join(QStringLiteral("<br>"));
}

} // namespace

WireSessionPanel::WireSessionPanel(QWidget *parent) : QWidget(parent) {
	setObjectName(QStringLiteral("wireSessionPanel"));
	setMinimumWidth(320);
	setStyleSheet(QStringLiteral(
		"QWidget#wireSessionPanel { background: palette(window); }"
		"QGroupBox { color: palette(text); border: 1px solid palette(mid);"
		" border-radius: 5px; margin-top: 9px; padding-top: 5px; }"
		"QGroupBox::title { subcontrol-origin: margin; left: 9px; padding: 0 3px; }"
		"QLabel { color: palette(text); }"
		"QLabel#wirePanelMuted { color: palette(window-text); font-size: 11px; }"
		"QLabel#wirePanelLocation { color: palette(window-text); font-size: 12px; }"
		"QLabel#wirePanelSignal { font-size: 18px; font-weight: 700; }"
		"QListWidget { background: palette(base); border: 1px solid palette(mid);"
		" border-radius: 4px; }"
		"QTextBrowser { background: palette(base); border: 1px solid palette(mid);"
		" border-radius: 4px; }"
		"QPushButton { border: 1px solid palette(mid); border-radius: 4px;"
		" padding: 3px 10px; background: transparent; color: palette(text); }"
		"QPushButton#wirePanelConfirm { background: #2b5f8a; border-color: #2b5f8a;"
		" color: white; font-weight: 700; }"));

	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(8, 7, 8, 7);
	layout->setSpacing(6);

	auto *head = new QHBoxLayout;
	auto *title = new QLabel(QStringLiteral("接线"), this);
	title->setStyleSheet(QStringLiteral("font-size: 14px; font-weight: 700;"));
	head->addWidget(title);
	auto *hint = new QLabel(QStringLiteral("源码起点 · 目标模块终点"), this);
	hint->setObjectName(QStringLiteral("wirePanelMuted"));
	head->addWidget(hint);
	head->addStretch(1);
	m_fontButton = new QToolButton(this);
	m_fontButton->setObjectName(QStringLiteral("wirePanelFontButton"));
	m_fontButton->setText(QStringLiteral("字号"));
	m_fontButton->setAutoRaise(true);
	m_fontButton->setPopupMode(QToolButton::InstantPopup);
	m_fontButton->setToolTip(QStringLiteral("预览 diff、路径行与终点列表的共用字号"));
	m_fontMenu = new QMenu(m_fontButton);
	for (int size : {9, 10, 11, 12, 13, 14, 15, 16}) {
		QAction *action = m_fontMenu->addAction(QString::number(size));
		action->setCheckable(true);
		action->setData(size);
		connect(action, &QAction::triggered, this,
			[this, size] { setFontPointSize(size); });
	}
	m_fontButton->setMenu(m_fontMenu);
	head->addWidget(m_fontButton);
	auto *close = new QPushButton(QStringLiteral("×"), this);
	close->setToolTip(QStringLiteral("收起接线起点（已应用编辑不撤销）"));
	head->addWidget(close);
	layout->addLayout(head);
	m_splitter = new QSplitter(Qt::Vertical, this);
	m_splitter->setObjectName(QStringLiteral("wirePanelSplitter"));
	m_splitter->setChildrenCollapsible(false);
	m_splitter->setStretchFactor(0, 0);
	m_splitter->setStretchFactor(1, 1);
	m_splitter->setStretchFactor(2, 0);
	layout->addWidget(m_splitter, 1);

	auto *startBox = new QGroupBox(QStringLiteral("起点"), this);
	auto *startLayout = new QVBoxLayout(startBox);
	startLayout->setContentsMargins(8, 4, 8, 6);
	startLayout->setSpacing(3);
	auto *startHead = new QHBoxLayout;
	startHead->setContentsMargins(0, 0, 0, 0);
	startHead->setSpacing(8);
	m_signalLabel = new QLabel(this);
	m_signalLabel->setObjectName(QStringLiteral("wirePanelSignal"));
	m_signalLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
	m_signalLabel->setMinimumWidth(0);
	m_signalLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
	startHead->addWidget(m_signalLabel, 1);
	auto *finish = new QPushButton(QStringLiteral("完成"), startBox);
	finish->setToolTip(QStringLiteral("收起起点；已应用的编辑保留"));
	startHead->addWidget(finish, 0, Qt::AlignRight | Qt::AlignVCenter);
	startLayout->addLayout(startHead);
	m_location = new QLabel(this);
	m_location->setObjectName(QStringLiteral("wirePanelLocation"));
	m_location->setWordWrap(true);
	m_location->setMinimumWidth(0);
	m_location->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
	startLayout->addWidget(m_location);
	m_splitter->addWidget(startBox);

	auto *previewBox = new QGroupBox(QStringLiteral("终点预览"), this);
	auto *previewLayout = new QVBoxLayout(previewBox);
	previewLayout->setContentsMargins(8, 5, 8, 7);
	m_previewTitle = new QLabel(this);
	m_previewTitle->setTextFormat(Qt::RichText);
	m_previewTitle->setWordWrap(true);
	m_previewTitle->setMinimumWidth(0);
	m_previewTitle->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Maximum);
	previewLayout->addWidget(m_previewTitle);
	m_previewPath = new QLabel(this);
	m_previewPath->setObjectName(QStringLiteral("wirePanelPreviewPath"));
	m_previewPath->setTextFormat(Qt::PlainText);
	m_previewPath->setTextInteractionFlags(Qt::TextSelectableByMouse);
	m_previewPath->setWordWrap(true);
	m_previewPath->setMinimumWidth(0);
	m_previewPath->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Maximum);
	previewLayout->addWidget(m_previewPath);
	m_previewDirection = new QLabel(this);
	m_previewDirection->setObjectName(QStringLiteral("wirePanelMuted"));
	m_previewDirection->setWordWrap(true);
	m_previewDirection->setMinimumWidth(0);
	m_previewDirection->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Maximum);
	previewLayout->addWidget(m_previewDirection);
	m_previewWarnings = new QLabel(this);
	m_previewWarnings->setObjectName(QStringLiteral("wirePanelMuted"));
	m_previewWarnings->setWordWrap(true);
	m_previewWarnings->setMinimumWidth(0);
	m_previewWarnings->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Maximum);
	m_previewWarnings->hide();
	previewLayout->addWidget(m_previewWarnings);
	m_previewDiff = new QTextBrowser(this);
	m_previewDiff->setObjectName(QStringLiteral("wirePanelDiff"));
	m_previewDiff->setMinimumHeight(140);
	m_previewDiff->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	m_previewDiff->setMinimumWidth(0);
	m_previewDiff->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
	m_previewDiff->setLineWrapMode(QTextEdit::WidgetWidth);
	m_previewDiff->hide();
	previewLayout->addWidget(m_previewDiff, 1);
	auto *buttons = new QHBoxLayout;
	buttons->addStretch(1);
	m_cancel = new QPushButton(QStringLiteral("取消"), previewBox);
	m_confirm = new QPushButton(QStringLiteral("确认接线"), previewBox);
	m_confirm->setObjectName(QStringLiteral("wirePanelConfirm"));
	buttons->addWidget(m_cancel);
	buttons->addWidget(m_confirm);
	previewLayout->addLayout(buttons);
	m_splitter->addWidget(previewBox);

	auto *endpointBox = new QGroupBox(QStringLiteral("终点"), this);
	auto *endpointLayout = new QVBoxLayout(endpointBox);
	endpointLayout->setContentsMargins(8, 5, 8, 7);
	m_list = new QListWidget(endpointBox);
	m_list->setObjectName(QStringLiteral("wirePanelEndpoints"));
	m_list->setMinimumHeight(64);
	endpointLayout->addWidget(m_list, 1);
	m_emptyHint = new QLabel(QStringLiteral("打开目标模块，右键“连接到此模块…”"), endpointBox);
	m_emptyHint->setObjectName(QStringLiteral("wirePanelMuted"));
	m_emptyHint->setWordWrap(true);
	endpointLayout->addWidget(m_emptyHint);
	m_splitter->addWidget(endpointBox);

	m_splitter->setSizes({startBox->sizeHint().height(), 380, 110});
	m_sizeSaveTimer = new QTimer(this);
	m_sizeSaveTimer->setSingleShot(true);
	m_sizeSaveTimer->setInterval(250);
	connect(m_sizeSaveTimer, &QTimer::timeout, this, [this] {
		const QList<int> sizes = sectionSizes();
		if (sizes.size() == 3)
			emit sectionSizesChanged(sizes);
	});
	connect(m_splitter, &QSplitter::splitterMoved, this,
		[this](int, int) { m_sizeSaveTimer->start(); });

	connect(close, &QPushButton::clicked, this, &WireSessionPanel::finishRequested);
	connect(finish, &QPushButton::clicked, this, &WireSessionPanel::finishRequested);
	connect(m_confirm, &QPushButton::clicked, this, [this] {
		if (m_selected >= 0)
			emit confirmRequested(m_selected);
	});
	connect(m_cancel, &QPushButton::clicked, this, [this] {
		if (m_selected >= 0)
			emit cancelRequested(m_selected);
	});
	connect(m_list, &QListWidget::currentRowChanged, this, [this](int row) {
		if (row >= 0)
			emit endpointSelected(row);
	});
	connect(m_list, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *item) {
		if (!item)
			return;
		const QString file = item->data(Qt::UserRole).toString();
		const int line = item->data(Qt::UserRole + 1).toInt();
		if (!file.isEmpty())
			emit endpointActivated(file, std::max(0, line));
	});
	applyCodeFont();
	updateFontMenu();
}

void WireSessionPanel::setSession(const QString &signal, const QString &module,
	const QString &path, const QVector<EndpointView> &endpoints, int selected) {
	m_signal = signal;
	m_module = module;
	m_path = path;
	m_endpoints = endpoints;
	m_selected = selected;
	m_signalLabel->setText(signal.isEmpty() ? QStringLiteral("（未命名信号）") : signal);
	m_signalLabel->setToolTip(signal);
	QString location = module;
	if (!path.isEmpty() && path != module)
		location += QStringLiteral(" · ") + path;
	m_location->setText(location);
	m_location->setToolTip(location);
	rebuildEndpoints();
}

void WireSessionPanel::setPreview(const PreviewView &preview, bool pending, bool applied) {
	m_pending = pending;
	m_applied = applied;
	m_hasErrors = !preview.errors.isEmpty();
	m_previewTitle->setText(QStringLiteral("<b>%1</b> → <b>%2</b>")
		.arg(preview.sourceLabel.toHtmlEscaped(), preview.targetLabel.toHtmlEscaped()));
	m_previewPath->setText(preview.pathRows.join(QLatin1Char('\n')));
	m_previewPath->setVisible(!preview.pathRows.isEmpty());
	m_previewDirection->setText(preview.directionText);
	QStringList notice = preview.warnings;
	notice += preview.errors;
	m_previewWarnings->setText(notice.join(QLatin1Char('\n')));
	m_previewWarnings->setVisible(!notice.isEmpty());
	QString diff;
	for (int i = 0; i < preview.edits.size(); ++i) {
		const WireEdit &edit = preview.edits.at(i);
		if (i == 0 || preview.edits.at(i - 1).file != edit.file)
			diff += QStringLiteral("<div><b>%1</b></div>")
				.arg(QFileInfo(edit.file).fileName().toHtmlEscaped());
		QString line = edit.text;
		line.replace(QLatin1Char('\n'), QStringLiteral("⏎"));
		diff += QStringLiteral("<div style=\"color:#2e6b3a\">+ %1：%2</div>")
			.arg(edit.label.toHtmlEscaped(), line.toHtmlEscaped());
	}
	m_previewDiff->setHtml(diff.isEmpty() ? QStringLiteral("<i>没有文本改动</i>") : diff);
	m_previewDiff->setVisible(!preview.edits.isEmpty());
	updatePreviewButtons();
}

void WireSessionPanel::setMutedColor(const QColor &color) {
	const QString style = QStringLiteral("color:%1;font-size:12px;")
		.arg(color.name());
	for (QLabel *label : {m_location, m_previewDirection,
		m_previewWarnings, m_emptyHint}) {
		if (label)
			label->setStyleSheet(style);
	}
	// 路径行跟随共用等宽字号，这里只染颜色，不再用 QSS 覆盖字号。
	if (m_previewPath)
		m_previewPath->setStyleSheet(QStringLiteral("color:%1;").arg(color.name()));
}

void WireSessionPanel::setFontPointSize(int pointSize) {
	pointSize = std::clamp(pointSize, 8, 24);
	if (pointSize != m_fontPointSize) {
		m_fontPointSize = pointSize;
		applyCodeFont();
		emit fontSizeChanged(pointSize);
	}
	updateFontMenu();
}

void WireSessionPanel::applyCodeFont() {
	const QFont font = BundledFont::codeFont(m_fontPointSize);
	if (m_previewPath)
		m_previewPath->setFont(font);
	if (m_previewDiff) {
		m_previewDiff->setFont(font);
		if (m_previewDiff->document())
			m_previewDiff->document()->setDefaultFont(font);
	}
	if (m_list)
		m_list->setFont(font);
}

void WireSessionPanel::updateFontMenu() {
	if (!m_fontMenu)
		return;
	for (QAction *action : m_fontMenu->actions())
		action->setChecked(action->data().toInt() == m_fontPointSize);
}

void WireSessionPanel::clearPreview() {
	m_pending = false;
	m_applied = false;
	m_hasErrors = false;
	m_previewTitle->clear();
	m_previewPath->clear();
	m_previewPath->hide();
	m_previewDirection->clear();
	m_previewWarnings->clear();
	m_previewWarnings->hide();
	m_previewDiff->clear();
	m_previewDiff->hide();
	m_confirm->setVisible(false);
	m_cancel->setVisible(false);
}

void WireSessionPanel::clearSession() {
	m_signal.clear();
	m_module.clear();
	m_path.clear();
	m_endpoints.clear();
	m_selected = -1;
	m_pending = false;
	m_applied = false;
	m_list->clear();
	clearPreview();
	m_emptyHint->show();
}

void WireSessionPanel::rebuildEndpoints() {
	const QSignalBlocker blocker(m_list);
	m_list->clear();
	for (int i = 0; i < m_endpoints.size(); ++i) {
		const EndpointView &endpoint = m_endpoints.at(i);
		QString text = endpoint.label;
		if (!endpoint.path.isEmpty())
			text += QStringLiteral("   ") + endpoint.path;
		text += endpoint.pending ? QStringLiteral("   [待确认]") : QStringLiteral("   [已应用]");
		auto *item = new QListWidgetItem(text, m_list);
		item->setData(Qt::UserRole, endpoint.file);
		item->setData(Qt::UserRole + 1, endpoint.line);
		if (endpoint.pending)
			item->setForeground(QColor(0x9a, 0x5b, 0x00));
	}
	m_emptyHint->setVisible(m_endpoints.isEmpty());
	if (m_selected >= 0 && m_selected < m_list->count())
		m_list->setCurrentRow(m_selected);
}

QList<int> WireSessionPanel::sectionSizes() const {
	return m_splitter ? m_splitter->sizes() : QList<int>();
}

void WireSessionPanel::setSectionSizes(const QList<int> &sizes) {
	if (!m_splitter || sizes.size() != 3)
		return;
	QList<int> clamped;
	for (int size : sizes)
		clamped.append(std::clamp(size, 64, 10000));
	m_splitter->setSizes(clamped);
}

void WireSessionPanel::updatePreviewButtons() {
	const bool pending = m_pending && m_selected >= 0;
	m_confirm->setVisible(pending);
	m_cancel->setVisible(pending);
	m_confirm->setEnabled(pending && !m_hasErrors);
}

} // namespace svedit::diagram

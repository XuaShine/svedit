// 左栏「接线」页：上起点、中终点预览/确认、下终点列表。
#pragma once

#include "diagram/WireUpPlan.h"

#include <QList>
#include <QStringList>
#include <QVector>
#include <QColor>
#include <QWidget>

class QLabel;
class QListWidget;
class QMenu;
class QPushButton;
class QTextBrowser;
class QSplitter;
class QTimer;
class QToolButton;

namespace svedit::diagram {

class WireSessionPanel : public QWidget {
	Q_OBJECT

public:
	struct EndpointView {
		QString label;
		QString path;
		QString file;
		int line = -1;
		bool pending = false;
	};
	struct PreviewView {
		QString sourceLabel;
		QString targetLabel;
		QStringList pathRows;
		QString directionText;
		QStringList warnings;
		QStringList errors;
		QVector<WireEdit> edits;
	};

	explicit WireSessionPanel(QWidget *parent = nullptr);

	void setSession(const QString &signal, const QString &module, const QString &path,
		const QVector<EndpointView> &endpoints, int selected);
	void setPreview(const PreviewView &preview, bool pending, bool applied);
	void clearPreview();
	/// 预览 diff、路径行与终点列表共用的等宽字号（pt）。
	void setFontPointSize(int pointSize);
	int fontPointSize() const { return m_fontPointSize; }
	/// 上/中/下三段高度；空 = 使用默认比例。
	QList<int> sectionSizes() const;
	void setSectionSizes(const QList<int> &sizes);
	void clearSession();
	void setMutedColor(const QColor &color);

signals:
	void finishRequested();
	void endpointSelected(int index);
	void endpointActivated(const QString &file, int line);
	void confirmRequested(int index);
	void cancelRequested(int index);
	void sectionSizesChanged(const QList<int> &sizes);
	void fontSizeChanged(int pointSize);

private:
	void rebuildEndpoints();
	void updatePreviewButtons();
	void applyCodeFont();
	void updateFontMenu();

	QString m_signal;
	QString m_module;
	QString m_path;
	QVector<EndpointView> m_endpoints;
	int m_selected = -1;
	bool m_pending = false;
	bool m_applied = false;
	bool m_hasErrors = false;
	QLabel *m_signalLabel = nullptr;
	QLabel *m_location = nullptr;
	QLabel *m_previewTitle = nullptr;
	QLabel *m_previewPath = nullptr;
	QLabel *m_previewDirection = nullptr;
	QLabel *m_previewWarnings = nullptr;
	QTextBrowser *m_previewDiff = nullptr;
	QSplitter *m_splitter = nullptr;
	QTimer *m_sizeSaveTimer = nullptr;
	QListWidget *m_list = nullptr;
	QLabel *m_emptyHint = nullptr;
	QPushButton *m_confirm = nullptr;
	QPushButton *m_cancel = nullptr;
	QToolButton *m_fontButton = nullptr;
	QMenu *m_fontMenu = nullptr;
	int m_fontPointSize = 12;
};

} // namespace svedit::diagram

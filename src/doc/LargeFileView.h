// 超大文件只读虚拟视图：不把整篇内容读入内存，按可见行从文件读取并绘制。
// 供任何超过阈值（默认 16 MiB）的文本文件使用；关闭标签即停止索引并释放缓存。
#pragma once

#include "app/Theme.h"
#include "dump/DumpStructure.h"
#include "editor/SnippetHighlight.h"

#include <QAbstractScrollArea>
#include <QByteArray>
#include <QColor>
#include <QFile>
#include <QFont>
#include <QMap>
#include <QPoint>
#include <QString>
#include <QTimer>
#include <QVector>

class QKeyEvent;
class QMouseEvent;
class QPainter;
class QPaintEvent;
class QResizeEvent;
class QShowEvent;
class QWheelEvent;

namespace svedit {

class DumpColumnRuler;

class LargeFileView : public QAbstractScrollArea {
	Q_OBJECT

public:
	/// 超过该字节数的文件进入大文件只读模式（16 MiB）。
	static constexpr qint64 kLargeFileThresholdBytes = 16LL * 1024 * 1024;

	static bool shouldUseLargeFileMode(const QString &path);

	explicit LargeFileView(const QString &path, const QFont &font,
		const EditorThemeColors &colors, QWidget *parent = nullptr);
	~LargeFileView() override;

	bool isValid() const { return m_valid; }
	QString errorString() const { return m_error; }
	QString filePath() const { return m_path; }
	qint64 fileSize() const { return m_fileSize; }

	/// 当前已知行数；索引尚未完成时会逐步增长。末尾换行后的空行与 Scintilla 口径一致。
	int lineCount() const { return m_lineCount; }
	bool indexingComplete() const { return m_complete; }
	int indexingProgressPercent() const;
	bool isFileOpen() const { return m_file.isOpen(); }

	int currentLine() const { return m_currentLine; }
	int currentColumn() const { return m_currentColumn; } // 0 基（大文件只读视图无横向光标）
	int firstVisibleLine() const;
	QString caretLineColumnText() const;
	QString indexStatusText() const;
	void goToLine(int zeroBasedLine);
	void centerLine(int zeroBasedLine);
	/// 直接读取指定行（测试与复制用）；行未索引到或越界返回空串。
	QString lineTextAt(int line);

	void setAppearance(const QFont &font, qreal lineSpacing, bool showLineNumbers,
		bool highlightCurrentLine, const EditorThemeColors &colors);
	void cancelIndexing();
	QString selectedLinesText();
	void copySelectionToClipboard();

	/// 设置可见行语法高亮使用的语言键（与 EditorView::setLanguage 同键）。
	void setLanguageKey(const QString &key);
	QString languageKey() const { return m_languageKey; }

	/// 结构体转储：按头部注释启用与普通编辑器相同的分列着色、列号标尺和悬停命中。
	void setDumpStylingEnabled(bool enabled);
	bool dumpStylingEnabled() const { return m_dumpStyled && m_dumpStructure.valid(); }
	const dump::Structure &dumpStructure() const { return m_dumpStructure; }
	const QMap<QString, QString> &dumpLearned() const { return m_dumpLearned; }
	void setDumpColumnBase(int base);
	int dumpColumnBase() const { return m_dumpColumnBase; }

signals:
	void cursorChanged();
	void indexProgress();
	void noticeRequested(const QString &message);
	void dumpFieldHoverRequested(int line, int charColumn, const QPoint &globalPos);
	void dumpFieldClicked(int line, int charColumn, const QPoint &globalPos);
	void dumpHoverCleared();
	void dumpColumnBaseChangeRequested(int base);

protected:
	bool eventFilter(QObject *watched, QEvent *event) override;
	bool viewportEvent(QEvent *event) override;
	void paintEvent(QPaintEvent *event) override;
	void resizeEvent(QResizeEvent *event) override;
	void showEvent(QShowEvent *event) override;
	void keyPressEvent(QKeyEvent *event) override;
	void wheelEvent(QWheelEvent *event) override;

private:
	struct Checkpoint {
		int line = 0;
		qint64 offset = 0;
	};

	void setupInitialScan();
	void scanMore(qint64 maxBytes);
	void finishIndexing();
	bool lineStartOffset(int line, qint64 *offset);
	QVector<QString> readLines(int firstLine, int count);
	QString decodeLine(const QByteArray &raw) const;
	static QString displayText(const QString &line);
	void ensureCache(int firstLine, int count);
	int visibleLineCount() const;
	int lineHeight() const { return m_lineHeight; }
	int lineAtY(int y) const;
	int gutterWidth() const;
	void updateScrollBars();
	void updateMetrics();
	void ensureLineVisible(int line);
	void moveCurrentLine(int line, bool extendSelection);
	void clearSelection();
	bool hasSelection() const;
	void updateDumpPalette();
	void updateDumpRulerAppearance();
	void updateDumpRulerGeometry();
	void refreshDumpRuler();
	int rulerHeight() const;
	void learnDumpFromLine(const QString &lineText, int line);
	QColor dumpForeground(int style) const;
	bool dumpBold(int style) const;
	bool dumpItalic(int style) const;
	void paintSyntaxLine(QPainter &painter, const QString &lineText,
		const QVector<StyledSpan> &spans, int textLeft, int y) const;
	const QVector<QVector<StyledSpan>> *ensureSyntaxSpans(int firstLine, int lastLine);
	void invalidateSyntaxCache();
	void clearDumpHover();
	void updateDumpHover(const QPoint &viewportPos);
	bool hitTestContent(const QPoint &viewportPos, int *line, int *charColumn);
	int charIndexAtX(const QString &lineText, int x) const;
	QString cachedLineText(int line) const;

	QFile m_file;
	QString m_path;
	QString m_error;
	qint64 m_fileSize = 0;
	qint64 m_dataStart = 0;
	bool m_valid = false;
	bool m_complete = false;

	QTimer *m_indexTimer = nullptr;
	qint64 m_scanOffset = 0;
	qint64 m_lastLineStart = 0;
	int m_scannedLines = 0; // 已扫描到的换行数（即下一行行号）
	int m_lineCount = 1;
	QVector<Checkpoint> m_checkpoints;
	int m_pendingGotoLine = -1;

	QFont m_font;
	qreal m_lineSpacing = 1.0;
	bool m_showLineNumbers = true;
	bool m_highlightCurrentLine = true;
	int m_lineHeight = 16;
	int m_lineAscent = 12;
	EditorThemeColors m_colors;

	int m_cacheFirst = -1;
	QVector<QString> m_cacheLines;
	int m_maxLineWidth = 0;
	int m_lastGutterWidth = -1;

	int m_currentLine = 0;
	int m_currentColumn = 0;
	int m_selAnchor = -1;
	int m_selEnd = -1;
	bool m_dragging = false;

	// ---- 可见行语法高亮（只对当前视口窗口做词法分析，不扫描全文）----
	QString m_languageKey = QStringLiteral("plain");
	int m_syntaxWindowFirst = -1;
	int m_syntaxWindowLast = -1;
	QVector<QVector<StyledSpan>> m_syntaxSpans;

	// ---- 结构体转储（按可见行 + 头部注释工作，不扫描全文）----
	bool m_dumpStyled = false;
	dump::Structure m_dumpStructure;
	QMap<QString, QString> m_dumpLearned;
	DumpColumnRuler *m_dumpRuler = nullptr;
	int m_dumpRulerHeight = 16;
	int m_dumpColumnBase = 1;
	QColor m_dumpEvenBack;
	QColor m_dumpOddBack;
	QFont m_boldFont;
	QFont m_italicFont;
	QTimer *m_dumpHoverTimer = nullptr;
	int m_dumpHoverLine = -1;
	int m_dumpHoverChar = -1;
	QPoint m_dumpHoverGlobalPos;
	bool m_dumpPressPending = false;
	QPoint m_dumpPressPos;
	int m_dumpPressLine = -1;
	int m_dumpPressChar = -1;
};

} // namespace svedit

#include "doc/LargeFileView.h"
#include "editor/ConfigSyntax.h"
#include "editor/DumpColumnRuler.h"
#include "editor/Language.h"
#include "log/LogSyntax.h"

#include <QClipboard>
#include <QFileInfo>
#include <QFontMetrics>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QResizeEvent>
#include <QScreen>
#include <QScrollBar>
#include <QShowEvent>
#include <QSignalBlocker>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

namespace svedit {
namespace {

constexpr int kLinesPerCheckpoint = 512;
constexpr int kCacheLines = 640;
constexpr int kWarmupLines = 120;
constexpr int kCacheMarginBefore = 132;
constexpr int kReadChunkBytes = 64 * 1024;
constexpr qint64 kInitialScanBytes = 256 * 1024;
constexpr qint64 kIndexTickBytes = 4 * 1024 * 1024;
constexpr int kMaxLineBytes = 1024 * 1024;
constexpr int kMaxCopyBytes = 4 * 1024 * 1024;

QPoint mouseEventPos(const QMouseEvent *event)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
	return event->position().toPoint();
#else
	return event->pos();
#endif
}

QColor blendColour(const QColor &base, const QColor &accent, qreal alpha)
{
	auto mix = [alpha](int from, int to) {
		return qBound(0, qRound(from + (to - from) * alpha), 255);
	};
	return QColor(mix(base.red(), accent.red()), mix(base.green(), accent.green()),
		mix(base.blue(), accent.blue()));
}

QColor logStyleColor(int style, const EditorThemeColors &c, bool *bold)
{
	*bold = false;
	switch (style) {
	case log::InfoPrefixStyle: return c.semanticInfo;
	case log::TimeStyle: return c.number;
	case log::IdStyle: return c.keyword3;
	case log::PromptStyle: return c.keyword2;
	case log::RuleStyle: return c.comment;
	case log::PathStyle: return c.input;
	case log::KeywordStyle: return c.keyword;
	case log::OptionStyle: return c.keyword2;
	case log::ArgPathStyle: return c.comment;
	case log::SuccessStyle: return c.string;
	case log::SuccessBoldStyle: *bold = true; return c.semanticSuccess;
	case log::WarningStyle: return c.semanticWarning;
	case log::WarningBoldStyle: *bold = true; return c.semanticWarning;
	case log::ErrorStyle: return c.semanticError;
	case log::ErrorBoldStyle: *bold = true; return c.semanticError;
	default: return c.foreground;
	}
}

QColor configStyleColor(int style, const EditorThemeColors &c, bool *bold, bool *italic)
{
	*bold = false;
	*italic = false;
	switch (style) {
	case config::CommentStyle: *italic = true; return c.comment;
	case config::OptionStyle: *bold = true; return c.keyword;
	case config::UnknownOptionStyle: *bold = true; return c.braceBadFore;
	case config::VariableStyle: return c.preprocessor;
	case config::UnknownVariableStyle: return c.braceBadFore;
	case config::StringStyle: return c.string;
	case config::ValueStyle: return c.identifier;
	default: return c.foreground;
	}
}

QVector<QVector<StyledSpan>> logStyledLines(const QStringList &lines,
	const EditorThemeColors &c, int firstRequested, int lastRequested)
{
	QVector<QVector<StyledSpan>> result(lastRequested - firstRequested + 1);
	if (lines.isEmpty())
		return result;
	QVector<int> lineStarts;
	lineStarts.reserve(lines.size());
	int offset = 0;
	for (const QString &line : lines) {
		lineStarts.append(offset);
		offset += static_cast<int>(line.size()) + 1;
	}
	const QString text = lines.join(QLatin1Char('\n'));
	const QVector<log::Span> spans = log::highlight(text);
	for (const log::Span &span : spans) {
		if (span.style == log::DefaultStyle || span.start < 0 || span.length <= 0)
			continue;
		const int lineIndex = static_cast<int>(
			std::upper_bound(lineStarts.begin(), lineStarts.end(), span.start)
			- lineStarts.begin()) - 1;
		if (lineIndex < firstRequested || lineIndex > lastRequested
			|| lineIndex < 0 || lineIndex >= lines.size())
			continue;
		const int lineStart = lineStarts.at(lineIndex);
		const int start = span.start - lineStart;
		const int length = std::min(span.length,
			static_cast<int>(lines.at(lineIndex).size()) - start);
		if (start < 0 || length <= 0)
			continue;
		bool bold = false;
		const QColor color = logStyleColor(span.style, c, &bold);
		if (color == c.foreground && !bold)
			continue;
		StyledSpan styled;
		styled.start = start;
		styled.length = length;
		styled.color = color;
		styled.bold = bold;
		result[lineIndex - firstRequested].append(styled);
	}
	return result;
}

QVector<QVector<StyledSpan>> configStyledLines(const QStringList &lines,
	const EditorThemeColors &c, bool fileList, int firstRequested, int lastRequested)
{
	QVector<QVector<StyledSpan>> result(lastRequested - firstRequested + 1);
	if (lines.isEmpty())
		return result;
	QVector<int> lineStarts;
	lineStarts.reserve(lines.size());
	int offset = 0;
	for (const QString &line : lines) {
		lineStarts.append(offset);
		offset += static_cast<int>(line.size()) + 1;
	}
	const QString text = lines.join(QLatin1Char('\n'));
	const QVector<config::Span> spans = config::highlight(text, fileList);
	for (const config::Span &span : spans) {
		if (span.style == config::DefaultStyle || span.start < 0 || span.length <= 0)
			continue;
		const int lineIndex = static_cast<int>(
			std::upper_bound(lineStarts.begin(), lineStarts.end(), span.start)
			- lineStarts.begin()) - 1;
		if (lineIndex < firstRequested || lineIndex > lastRequested
			|| lineIndex < 0 || lineIndex >= lines.size())
			continue;
		const int lineStart = lineStarts.at(lineIndex);
		const int start = span.start - lineStart;
		const int length = std::min(span.length,
			static_cast<int>(lines.at(lineIndex).size()) - start);
		if (start < 0 || length <= 0)
			continue;
		bool bold = false;
		bool italic = false;
		const QColor color = configStyleColor(span.style, c, &bold, &italic);
		if (color == c.foreground && !bold && !italic)
			continue;
		StyledSpan styled;
		styled.start = start;
		styled.length = length;
		styled.color = color;
		styled.bold = bold;
		styled.italic = italic;
		result[lineIndex - firstRequested].append(styled);
	}
	return result;
}

} // namespace

bool LargeFileView::shouldUseLargeFileMode(const QString &path)
{
	const QFileInfo info(path);
	return info.isFile() && info.size() > kLargeFileThresholdBytes;
}

LargeFileView::LargeFileView(const QString &path, const QFont &font,
	const EditorThemeColors &colors, QWidget *parent)
	: QAbstractScrollArea(parent)
	, m_file(path)
	, m_path(path)
	, m_font(font)
	, m_colors(colors) {
	setObjectName(QStringLiteral("largeFileView"));
	setFrameShape(QFrame::NoFrame);
	setFocusPolicy(Qt::StrongFocus);
	viewport()->setFocusPolicy(Qt::NoFocus);
	viewport()->setCursor(Qt::IBeamCursor);
	viewport()->setAutoFillBackground(false);
	viewport()->setMouseTracking(true);
	setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
	setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
	m_dumpRuler = new DumpColumnRuler(this);
	m_dumpRuler->setNumberBase(m_dumpColumnBase);
	m_dumpRuler->hide();
	connect(m_dumpRuler, &DumpColumnRuler::numberBaseRequested, this, [this](int base) {
		setDumpColumnBase(base);
		emit dumpColumnBaseChangeRequested(m_dumpColumnBase);
	});
	m_dumpHoverTimer = new QTimer(this);
	m_dumpHoverTimer->setSingleShot(true);
	m_dumpHoverTimer->setInterval(1000);
	connect(m_dumpHoverTimer, &QTimer::timeout, this, [this] {
		if (m_dumpStyled && m_dumpStructure.valid() && m_dumpHoverLine >= 0
			&& m_dumpHoverChar >= 0) {
			emit dumpFieldHoverRequested(m_dumpHoverLine, m_dumpHoverChar,
				m_dumpHoverGlobalPos);
		}
	});
	if (parent)
		parent->installEventFilter(this);
	connect(verticalScrollBar(), &QScrollBar::valueChanged, this, [this](int) {
		clearDumpHover();
		viewport()->update();
	});
	connect(horizontalScrollBar(), &QScrollBar::valueChanged, this, [this](int) {
		clearDumpHover();
		viewport()->update();
	});
	updateDumpPalette();
	updateMetrics();
	updateDumpRulerAppearance();

	if (!m_file.open(QIODevice::ReadOnly)) {
		m_error = m_file.errorString();
		return;
	}
	m_valid = true;
	m_fileSize = m_file.size();
	m_dataStart = 0;
	char bom[3] = { 0, 0, 0 };
	if (m_fileSize >= 3 && m_file.read(bom, 3) == 3
		&& static_cast<unsigned char>(bom[0]) == 0xEF
		&& static_cast<unsigned char>(bom[1]) == 0xBB
		&& static_cast<unsigned char>(bom[2]) == 0xBF) {
		m_dataStart = 3;
	}
	m_scanOffset = m_dataStart;
	m_lastLineStart = m_dataStart;
	m_checkpoints.append(Checkpoint{ 0, m_dataStart });
	m_indexTimer = new QTimer(this);
	m_indexTimer->setInterval(0);
	connect(m_indexTimer, &QTimer::timeout, this, [this] { scanMore(kIndexTickBytes); });
	setupInitialScan();
	if (!m_complete)
		m_indexTimer->start();
	setGeometry(parent ? parent->rect() : QRect(QPoint(0, 0), sizeHint()));
}

LargeFileView::~LargeFileView()
{
	cancelIndexing();
}

void LargeFileView::setupInitialScan()
{
	if (!m_valid) {
		m_lineCount = 1;
		m_complete = true;
		return;
	}
	m_lineCount = 1;
	m_complete = false;
	if (m_fileSize <= m_dataStart) {
		finishIndexing();
		return;
	}
	scanMore(kInitialScanBytes);
}

void LargeFileView::scanMore(qint64 maxBytes)
{
	if (!m_valid || m_complete || !m_file.isOpen())
		return;
	if (m_scanOffset >= m_fileSize) {
		finishIndexing();
		return;
	}
	if (!m_file.seek(m_scanOffset)) {
		finishIndexing();
		return;
	}
	const qint64 remaining = m_fileSize - m_scanOffset;
	const int toRead = static_cast<int>(std::min<qint64>(maxBytes,
		std::min<qint64>(remaining, kIndexTickBytes)));
	if (toRead <= 0) {
		finishIndexing();
		return;
	}
	const QByteArray chunk = m_file.read(toRead);
	const int got = static_cast<int>(chunk.size());
	if (got <= 0) {
		finishIndexing();
		return;
	}
	const qint64 base = m_scanOffset;
	const char *data = chunk.constData();
	for (int i = 0; i < got; ++i) {
		if (data[i] != '\n')
			continue;
		++m_scannedLines;
		const qint64 next = base + i + 1;
		m_lastLineStart = next;
		if (m_scannedLines % kLinesPerCheckpoint == 0
			&& m_checkpoints.size() == m_scannedLines / kLinesPerCheckpoint) {
			m_checkpoints.append(Checkpoint{ m_scannedLines, next });
		}
	}
	m_scanOffset = base + got;
	m_lineCount = m_scannedLines + 1;
	if (m_scanOffset >= m_fileSize || got < toRead) {
		finishIndexing();
		return;
	}
	if (m_pendingGotoLine >= 0 && m_pendingGotoLine <= m_lineCount - 1) {
		const int target = m_pendingGotoLine;
		m_pendingGotoLine = -1;
		goToLine(target);
	}
	updateScrollBars();
	emit indexProgress();
}

void LargeFileView::finishIndexing()
{
	if (m_complete)
		return;
	m_complete = true;
	if (m_indexTimer)
		m_indexTimer->stop();
	if (m_pendingGotoLine >= 0) {
		const int target = m_pendingGotoLine;
		m_pendingGotoLine = -1;
		goToLine(target);
	}
	updateScrollBars();
	viewport()->update();
	emit indexProgress();
}

void LargeFileView::cancelIndexing()
{
	if (m_indexTimer)
		m_indexTimer->stop();
	if (m_dumpHoverTimer)
		m_dumpHoverTimer->stop();
	if (m_file.isOpen())
		m_file.close();
	m_cacheLines.clear();
	m_cacheFirst = -1;
	m_checkpoints.clear();
	m_valid = false;
}

QString LargeFileView::decodeLine(const QByteArray &raw) const
{
	QByteArray line = raw;
	if (line.endsWith('\r'))
		line.chop(1);
	return QString::fromUtf8(line);
}

QString LargeFileView::displayText(const QString &line)
{
	if (!line.contains(QLatin1Char('\t')))
		return line;
	QString out;
	out.reserve(line.size() + 8);
	int column = 0;
	for (const QChar ch : line) {
		if (ch == QLatin1Char('\t')) {
			const int spaces = 8 - (column % 8);
			out.append(QString(spaces, QLatin1Char(' ')));
			column += spaces;
		} else {
			out.append(ch);
			++column;
		}
	}
	return out;
}

bool LargeFileView::lineStartOffset(int line, qint64 *offset)
{
	if (!m_valid || line < 0 || line >= m_lineCount || line >= m_scannedLines + 1)
		return false;
	if (line == 0) {
		if (offset)
			*offset = m_dataStart;
		return true;
	}
	if (!m_complete && line == m_lineCount - 1) {
		if (offset)
			*offset = m_lastLineStart;
		return true;
	}
	const int block = line / kLinesPerCheckpoint;
	if (block < 0 || block >= m_checkpoints.size())
		return false;
	const Checkpoint cp = m_checkpoints.at(block);
	if (cp.line == line) {
		if (offset)
			*offset = cp.offset;
		return true;
	}
	if (!m_file.isOpen() || !m_file.seek(cp.offset))
		return false;
	int currentLine = cp.line;
	qint64 pos = cp.offset;
	while (currentLine < line) {
		const QByteArray chunk = m_file.read(kReadChunkBytes);
		if (chunk.isEmpty())
			return false;
		for (int i = 0; i < chunk.size(); ++i) {
			if (chunk.at(i) != '\n')
				continue;
			++currentLine;
			if (currentLine == line) {
				if (offset)
					*offset = pos + i + 1;
				return true;
			}
		}
		pos += chunk.size();
	}
	if (offset)
		*offset = pos;
	return true;
}

QVector<QString> LargeFileView::readLines(int firstLine, int count)
{
	QVector<QString> out;
	if (!m_valid || !m_file.isOpen() || firstLine < 0 || count <= 0
		|| firstLine >= m_lineCount)
		return out;
	qint64 pos = 0;
	if (!lineStartOffset(firstLine, &pos))
		return out;
	if (!m_file.seek(pos))
		return out;

	QByteArray carry;
	bool atEof = false;
	bool skippingLongLine = false;
	while (out.size() < count) {
		if (skippingLongLine) {
			const QByteArray chunk = m_file.read(kReadChunkBytes);
			if (chunk.isEmpty()) {
				atEof = true;
				skippingLongLine = false;
				carry.clear();
				continue;
			}
			const int nl = chunk.indexOf('\n');
			if (nl >= 0) {
				skippingLongLine = false;
				carry = chunk.mid(nl + 1);
			}
			continue;
		}
		const int nl = carry.indexOf('\n');
		if (nl >= 0) {
			out.append(decodeLine(carry.left(nl)));
			carry.remove(0, nl + 1);
			continue;
		}
		if (carry.size() > kMaxLineBytes) {
			out.append(decodeLine(carry.left(kMaxLineBytes))
				+ QStringLiteral(" …（超长行已截断）"));
			carry.clear();
			skippingLongLine = true;
			continue;
		}
		if (atEof) {
			if (!carry.isEmpty()) {
				out.append(decodeLine(carry));
				carry.clear();
				continue;
			}
			if (firstLine + out.size() < m_lineCount)
				out.append(QString());
			break;
		}
		const QByteArray chunk = m_file.read(kReadChunkBytes);
		if (chunk.isEmpty()) {
			atEof = true;
			continue;
		}
		carry.append(chunk);
	}
	return out;
}

QString LargeFileView::lineTextAt(int line)
{
	const QString cached = cachedLineText(line);
	if (!cached.isEmpty() || (m_cacheFirst >= 0 && line >= m_cacheFirst
		&& line < m_cacheFirst + static_cast<int>(m_cacheLines.size())))
		return cached;
	const QVector<QString> lines = readLines(line, 1);
	return lines.isEmpty() ? QString() : lines.first();
}

QString LargeFileView::cachedLineText(int line) const
{
	if (m_cacheFirst >= 0 && line >= m_cacheFirst
		&& line < m_cacheFirst + static_cast<int>(m_cacheLines.size()))
		return m_cacheLines.at(line - m_cacheFirst);
	return QString();
}

void LargeFileView::updateDumpPalette()
{
	const bool dark = m_colors.background.lightness() < 128;
	m_dumpEvenBack = blendColour(m_colors.background, QColor(0x3b, 0x82, 0xf6),
		dark ? 0.20 : 0.07);
	m_dumpOddBack = blendColour(m_colors.background, QColor(0x8b, 0x5c, 0xf6),
		dark ? 0.24 : 0.09);
}

void LargeFileView::updateMetrics()
{
	m_lineSpacing = std::clamp<qreal>(m_lineSpacing, 1.0, 2.0);
	const QFontMetrics fm(m_font);
	const int base = std::max(1, fm.height());
	const int extra = std::max(0, static_cast<int>(std::lround(base * (m_lineSpacing - 1.0))));
	m_lineHeight = base + extra;
	m_lineAscent = fm.ascent() + extra * 4 / 10;
	m_boldFont = m_font;
	m_boldFont.setBold(true);
	m_italicFont = m_font;
	m_italicFont.setItalic(true);
}

void LargeFileView::invalidateSyntaxCache()
{
	m_syntaxWindowFirst = -1;
	m_syntaxWindowLast = -1;
	m_syntaxSpans.clear();
}

void LargeFileView::setLanguageKey(const QString &key)
{
	const QString normalized = key.trimmed().isEmpty()
		? QStringLiteral("plain") : key.trimmed();
	if (m_languageKey == normalized)
		return;
	m_languageKey = normalized;
	setDumpStylingEnabled(normalized == QLatin1String("dumpstruct"));
	invalidateSyntaxCache();
	viewport()->update();
}

const QVector<QVector<StyledSpan>> *LargeFileView::ensureSyntaxSpans(int firstLine,
	int lastLine)
{
	if (m_dumpStyled || m_languageKey.isEmpty()
		|| m_languageKey == QLatin1String("plain")) {
		return nullptr;
	}
	if (m_syntaxWindowFirst == firstLine && m_syntaxWindowLast == lastLine)
		return m_syntaxSpans.isEmpty() ? nullptr : &m_syntaxSpans;
	if (!m_valid || m_lineCount <= 0)
		return nullptr;
	const int windowStart = std::max(0, firstLine - kWarmupLines);
	const int last = std::min(m_lineCount - 1, lastLine);
	if (last < firstLine || m_cacheFirst < 0 || m_cacheFirst > windowStart
		|| m_cacheFirst + static_cast<int>(m_cacheLines.size()) <= last) {
		return nullptr;
	}
	QStringList lines;
	lines.reserve(last - windowStart + 1);
	for (int line = windowStart; line <= last; ++line)
		lines.append(lineTextAt(line));
	const int firstRequested = firstLine - windowStart;
	const int lastRequested = last - windowStart;
	if (m_languageKey == QLatin1String("log")) {
		m_syntaxSpans = logStyledLines(lines, m_colors, firstRequested, lastRequested);
	} else if (m_languageKey == QLatin1String("svedit-project")
		|| m_languageKey == QLatin1String("filelist")) {
		m_syntaxSpans = configStyledLines(lines, m_colors,
			m_languageKey == QLatin1String("filelist"), firstRequested, lastRequested);
	} else {
		m_syntaxSpans = highlightStyledLines(lines, m_languageKey, m_colors,
			firstRequested, lastRequested);
	}
	m_syntaxWindowFirst = firstLine;
	m_syntaxWindowLast = lastLine;
	return m_syntaxSpans.isEmpty() ? nullptr : &m_syntaxSpans;
}

void LargeFileView::paintSyntaxLine(QPainter &painter, const QString &lineText,
	const QVector<StyledSpan> &spans, int textLeft, int y) const
{
	const int length = static_cast<int>(lineText.size());
	if (length <= 0)
		return;
	QVector<QColor> colors(length, m_colors.foreground);
	QVector<quint8> flags(length, 0);
	for (const StyledSpan &span : spans) {
		if (span.length <= 0)
			continue;
		const int start = std::max(0, span.start);
		const int end = std::min(length, span.start + span.length);
		const quint8 flag = static_cast<quint8>((span.bold ? 1 : 0) | (span.italic ? 2 : 0));
		for (int i = start; i < end; ++i) {
			colors[i] = span.color;
			flags[i] = flag;
		}
	}
	QString display;
	display.reserve(length + 16);
	QVector<QColor> displayColors;
	displayColors.reserve(length + 16);
	QVector<quint8> displayFlags;
	displayFlags.reserve(length + 16);
	int column = 0;
	for (int i = 0; i < length; ++i) {
		const QChar ch = lineText.at(i);
		if (ch == QLatin1Char('\t')) {
			const int spaces = 8 - (column % 8);
			for (int s = 0; s < spaces; ++s) {
				display.append(QLatin1Char(' '));
				displayColors.append(colors.at(i));
				displayFlags.append(flags.at(i));
				++column;
			}
		} else {
			display.append(ch);
			displayColors.append(colors.at(i));
			displayFlags.append(flags.at(i));
			++column;
		}
	}
	const QFontMetrics fm(m_font);
	int pos = 0;
	const int displayLength = static_cast<int>(display.size());
	while (pos < displayLength) {
		const QColor color = displayColors.at(pos);
		const quint8 flag = displayFlags.at(pos);
		int end = pos + 1;
		while (end < displayLength && displayColors.at(end) == color
			&& displayFlags.at(end) == flag) {
			++end;
		}
		const int x = textLeft + fm.horizontalAdvance(display.left(pos));
		painter.setFont((flag & 1) ? m_boldFont : ((flag & 2) ? m_italicFont : m_font));
		painter.setPen(color);
		painter.drawText(x, y + m_lineAscent, display.mid(pos, end - pos));
		pos = end;
	}
}

void LargeFileView::setAppearance(const QFont &font, qreal lineSpacing,
	bool showLineNumbers, bool highlightCurrentLine, const EditorThemeColors &colors)
{
	m_font = font;
	m_lineSpacing = lineSpacing;
	m_showLineNumbers = showLineNumbers;
	m_highlightCurrentLine = highlightCurrentLine;
	m_colors = colors;
	invalidateSyntaxCache();
	updateDumpPalette();
	updateMetrics();
	updateDumpRulerAppearance();
	updateDumpRulerGeometry();
	updateScrollBars();
	viewport()->update();
}

int LargeFileView::rulerHeight() const
{
	return (m_dumpRuler && m_dumpStyled) ? m_dumpRulerHeight : 0;
}

void LargeFileView::setDumpStylingEnabled(bool enabled)
{
	if (m_dumpStyled == enabled)
		return;
	clearDumpHover();
	m_dumpPressPending = false;
	m_dumpStyled = enabled;
	m_dumpStructure = dump::Structure();
	m_dumpLearned.clear();
	invalidateSyntaxCache();
	if (enabled && m_valid && m_file.isOpen()) {
		const QString firstLine = lineTextAt(0);
		if (dump::looksLikeDump(firstLine)) {
			const int limit = std::min(2048, std::max(1, m_lineCount));
			const QVector<QString> lines = readLines(0, limit);
			QString headerText;
			for (int i = 0; i < lines.size(); ++i) {
				if (i > 0)
					headerText.append(QLatin1Char('\n'));
				headerText.append(lines.at(i));
			}
			m_dumpStructure = dump::parseStructure(headerText);
			if (!m_dumpStructure.valid())
				m_dumpStructure = dump::Structure();
		}
	}
	if (m_dumpRuler)
		m_dumpRuler->setColumns({}, 0);
	updateDumpRulerAppearance();
	updateDumpRulerGeometry();
	updateScrollBars();
	viewport()->update();
}

void LargeFileView::setDumpColumnBase(int base)
{
	m_dumpColumnBase = base == 0 ? 0 : 1;
	if (m_dumpRuler)
		m_dumpRuler->setNumberBase(m_dumpColumnBase);
}

void LargeFileView::updateDumpRulerAppearance()
{
	if (!m_dumpRuler)
		return;
	QFont rulerFont(m_font);
	const int pointSize = m_font.pointSize() > 0
		? std::max(7, m_font.pointSize() - 3) : 9;
	rulerFont.setPointSize(pointSize);
	m_dumpRuler->setFont(rulerFont);
	m_dumpRulerHeight = std::max(16, QFontMetrics(rulerFont).height() + 5);
	m_dumpRuler->setFixedHeight(m_dumpRulerHeight);
	m_dumpRuler->setColors(m_colors.background, m_dumpEvenBack, m_dumpOddBack,
		m_colors.lineNumberFore, m_colors.keyword);
	updateDumpRulerGeometry();
}

void LargeFileView::updateDumpRulerGeometry()
{
	if (!m_dumpRuler)
		return;
	if (!m_dumpStyled) {
		m_dumpRuler->hide();
		return;
	}
	const QRect area = viewport()->geometry();
	m_dumpRuler->setGeometry(area.left(), area.top(), area.width(), m_dumpRulerHeight);
	m_dumpRuler->show();
	m_dumpRuler->raise();
}

void LargeFileView::learnDumpFromLine(const QString &lineText, int line)
{
	if (!m_dumpStyled || !m_dumpStructure.valid()
		|| line <= m_dumpStructure.headerEndLine)
		return;
	const QString trimmed = lineText.trimmed();
	if (trimmed.isEmpty() || trimmed.startsWith(QLatin1String("//")))
		return;
	const dump::Row row = dump::parseRow(lineText);
	if (!row.valid)
		return;
	const dump::Resolution resolution = dump::resolveLayout(m_dumpStructure, row, m_dumpLearned);
	if (!resolution.matched)
		return;
	if (resolution.layoutIndex < 0 || resolution.layoutIndex >= m_dumpStructure.layouts.size())
		return;
	const dump::Layout &layout = m_dumpStructure.layouts.at(resolution.layoutIndex);
	if (layout.cmdLeaf < 0 || layout.cmdLeaf >= row.values.size() || layout.branch.isEmpty())
		return;
	const QString value = row.values.at(layout.cmdLeaf).text;
	if (!m_dumpLearned.contains(value))
		m_dumpLearned.insert(value, layout.branch);
}

void LargeFileView::refreshDumpRuler()
{
	if (!m_dumpRuler)
		return;
	if (!m_dumpStyled || rulerHeight() <= 0) {
		m_dumpRuler->setColumns({}, 0);
		return;
	}
	// 手动选「结构体转储」但首行不是 // Struct 时没有字段布局；仍按数据行 token 画标尺列。
	const bool structured = m_dumpStructure.valid();
	const int headerEnd = structured ? m_dumpStructure.headerEndLine : -1;
	const int first = verticalScrollBar()->value();
	const int visible = visibleLineCount();
	const int last = std::min(m_lineCount - 1, first + visible);
	auto dataRow = [this, structured, headerEnd](int line, QString *textOut) {
		if ((structured && line <= headerEnd) || line < 0 || line >= m_lineCount)
			return dump::Row();
		const QString text = lineTextAt(line);
		if (text.isEmpty() || text.contains(QLatin1Char('\t'))
			|| text.trimmed().startsWith(QLatin1String("//")))
			return dump::Row();
		const dump::Row row = dump::parseRow(text);
		if (!row.valid || row.values.size() < 2)
			return dump::Row();
		if (textOut)
			*textOut = text;
		return row;
	};
	dump::Row row;
	QString referenceText;
	int referenceLine = -1;
	if (m_currentLine >= first && m_currentLine <= last
		&& m_currentLine > headerEnd) {
		row = dataRow(m_currentLine, &referenceText);
		if (row.valid)
			referenceLine = m_currentLine;
	}
	if (referenceLine < 0) {
		const int begin = std::max(first, headerEnd + 1);
		for (int line = begin; line <= last; ++line) {
			row = dataRow(line, &referenceText);
			if (row.valid) {
				referenceLine = line;
				break;
			}
		}
	}
	if (referenceLine < 0) {
		m_dumpRuler->setColumns({}, 0);
		return;
	}
	const QFontMetrics fm(m_font);
	const int textLeft = (m_showLineNumbers ? gutterWidth() : 0) + 8
		- horizontalScrollBar()->value();
	QVector<DumpColumnRuler::Column> columns;
	columns.reserve(row.values.size());
	int highlighted = 0;
	for (int k = 0; k < row.values.size(); ++k) {
		const dump::RowToken &token = row.values.at(k);
		if (token.start < 0 || token.length <= 0
			|| token.start + token.length > referenceText.size())
			continue;
		DumpColumnRuler::Column column;
		column.start = textLeft + fm.horizontalAdvance(referenceText.left(token.start));
		column.end = textLeft
			+ fm.horizontalAdvance(referenceText.left(token.start + token.length));
		column.number = k + 1;
		column.even = (k % 2 == 0);
		columns.append(column);
		if (referenceLine == m_currentLine && m_currentColumn >= token.start
			&& m_currentColumn < token.start + token.length) {
			highlighted = k + 1;
		}
	}
	m_dumpRuler->setColumns(columns, highlighted);
}

QColor LargeFileView::dumpForeground(int style) const
{
	switch (style) {
	case dump::StyleComment: return m_colors.comment;
	case dump::StyleStructName: return m_colors.className;
	case dump::StyleFieldKeyword: return m_colors.keyword;
	case dump::StyleFieldIndex: return m_colors.number;
	case dump::StyleFieldName: return m_colors.identifier;
	case dump::StyleTypeHint: return m_colors.className;
	case dump::StyleBitToken: return m_colors.user;
	case dump::StyleBitWidth: return m_colors.number;
	case dump::StyleTokenEven:
	case dump::StyleTokenOdd: return m_colors.foreground;
	case dump::StyleUnknownEven:
	case dump::StyleUnknownOdd: return m_colors.comment;
	case dump::StyleAddr: return m_colors.preprocessor;
	case dump::StyleAnnoKey: return m_colors.keyword3;
	case dump::StyleAnnoValue: return m_colors.string;
	default: return m_colors.foreground;
	}
}

bool LargeFileView::dumpBold(int style) const
{
	return style == dump::StyleStructName || style == dump::StyleFieldKeyword;
}

bool LargeFileView::dumpItalic(int style) const
{
	return style == dump::StyleComment || style == dump::StyleTypeHint;
}

void LargeFileView::clearDumpHover()
{
	if (m_dumpHoverTimer)
		m_dumpHoverTimer->stop();
	const bool hadHover = m_dumpHoverLine >= 0 || m_dumpHoverChar >= 0;
	m_dumpHoverLine = -1;
	m_dumpHoverChar = -1;
	if (hadHover)
		emit dumpHoverCleared();
}

int LargeFileView::charIndexAtX(const QString &lineText, int x) const
{
	if (lineText.isEmpty())
		return 0;
	const QFontMetrics fm(m_font);
	const int textLeft = (m_showLineNumbers ? gutterWidth() : 0) + 8
		- horizontalScrollBar()->value();
	const int px = x - textLeft;
	if (px <= 0)
		return 0;
	const QString display = displayText(lineText);
	int accumulated = 0;
	for (int i = 0; i < display.size(); ++i) {
		const int width = fm.horizontalAdvance(QString(display.at(i)));
		if (px < accumulated + (width + 1) / 2)
			return std::min(i, static_cast<int>(lineText.size()));
		accumulated += width;
	}
	return static_cast<int>(lineText.size());
}

bool LargeFileView::hitTestContent(const QPoint &viewportPos, int *line, int *charColumn)
{
	if (!m_valid)
		return false;
	const int top = rulerHeight();
	if (viewportPos.y() < top)
		return false;
	const int row = (viewportPos.y() - top) / std::max(1, m_lineHeight);
	const int targetLine = verticalScrollBar()->value() + row;
	if (targetLine < 0 || targetLine >= m_lineCount)
		return false;
	const QString text = lineTextAt(targetLine);
	if (line)
		*line = targetLine;
	if (charColumn)
		*charColumn = charIndexAtX(text, viewportPos.x());
	return true;
}

void LargeFileView::updateDumpHover(const QPoint &viewportPos)
{
	if (!m_dumpStyled || !m_dumpStructure.valid()) {
		clearDumpHover();
		return;
	}
	int line = -1;
	int charColumn = -1;
	if (!hitTestContent(viewportPos, &line, &charColumn)) {
		clearDumpHover();
		return;
	}
	if (line == m_dumpHoverLine && charColumn == m_dumpHoverChar)
		return;
	const bool hadHover = m_dumpHoverLine >= 0 || m_dumpHoverChar >= 0;
	m_dumpHoverTimer->stop();
	m_dumpHoverLine = line;
	m_dumpHoverChar = charColumn;
	m_dumpHoverGlobalPos = viewport()->mapToGlobal(viewportPos);
	if (hadHover)
		emit dumpHoverCleared();
	m_dumpHoverTimer->start();
}

int LargeFileView::visibleLineCount() const
{
	const int available = std::max(1, viewport()->height() - rulerHeight());
	return std::max(1, available / std::max(1, m_lineHeight));
}

int LargeFileView::lineAtY(int y) const
{
	const int contentY = y - rulerHeight();
	return std::max(0, contentY / std::max(1, m_lineHeight));
}

int LargeFileView::gutterWidth() const
{
	if (!m_showLineNumbers)
		return 0;
	const QFontMetrics fm(m_font);
	const int digits = std::max(5,
		static_cast<int>(QString::number(std::max(1, m_lineCount)).size()));
	return digits * fm.horizontalAdvance(QLatin1Char('0')) + 14;
}

void LargeFileView::updateScrollBars()
{
	if (!m_valid)
		return;
	const int visible = visibleLineCount();
	const int maxFirst = std::max(0, m_lineCount - visible);
	QScrollBar *vbar = verticalScrollBar();
	const int oldValue = vbar->value();
	{
		QSignalBlocker blocker(vbar);
		vbar->setRange(0, maxFirst);
		vbar->setPageStep(visible);
		vbar->setSingleStep(1);
		if (vbar->value() != std::clamp(oldValue, 0, maxFirst))
			vbar->setValue(std::clamp(oldValue, 0, maxFirst));
	}
	const int gutter = gutterWidth();
	const int contentWidth = gutter + m_maxLineWidth + 16;
	const int maxH = std::max(0, contentWidth - viewport()->width());
	QScrollBar *hbar = horizontalScrollBar();
	{
		QSignalBlocker blocker(hbar);
		hbar->setRange(0, maxH);
		hbar->setPageStep(std::max(1, viewport()->width()));
		hbar->setSingleStep(std::max(1, QFontMetrics(m_font).horizontalAdvance(QLatin1Char('0')) * 4));
		if (hbar->value() > maxH)
			hbar->setValue(maxH);
	}
	updateDumpRulerGeometry();
	if (oldValue != vbar->value())
		viewport()->update();
}

void LargeFileView::ensureCache(int firstLine, int count)
{
	if (firstLine < 0)
		firstLine = 0;
	if (firstLine >= m_lineCount) {
		m_cacheFirst = -1;
		m_cacheLines.clear();
		m_maxLineWidth = 0;
		return;
	}
	const int wantedEnd = std::min(m_lineCount - 1, firstLine + count);
	const int warmWindowStart = std::max(0, firstLine - kWarmupLines);
	if (m_cacheFirst >= 0 && m_cacheFirst <= warmWindowStart
		&& wantedEnd < m_cacheFirst + static_cast<int>(m_cacheLines.size()))
		return;
	const int start = std::max(0, firstLine - kCacheMarginBefore);
	const int want = std::min(kCacheLines, m_lineCount - start);
	if (want <= 0)
		return;
	m_cacheLines = readLines(start, want);
	m_cacheFirst = start;
	invalidateSyntaxCache();
	if (m_dumpStyled && m_dumpStructure.valid()) {
		for (int i = 0; i < m_cacheLines.size(); ++i)
			learnDumpFromLine(m_cacheLines.at(i), start + i);
	}
	const QFontMetrics fm(m_font);
	int maxWidth = 0;
	for (const QString &line : m_cacheLines) {
		QString display = displayText(line);
		if (display.size() > 4096)
			display.truncate(4096);
		maxWidth = std::max(maxWidth, fm.horizontalAdvance(display));
	}
	if (maxWidth != m_maxLineWidth) {
		m_maxLineWidth = maxWidth;
		updateScrollBars();
	}
}

void LargeFileView::paintEvent(QPaintEvent *event)
{
	Q_UNUSED(event);
	if (!m_valid) {
		QPainter painter(viewport());
		painter.fillRect(viewport()->rect(), m_colors.background);
		return;
	}
	QPainter painter(viewport());
	painter.fillRect(viewport()->rect(), m_colors.background);
	const int top = rulerHeight();
	const int first = verticalScrollBar()->value();
	const int rows = visibleLineCount() + 2;
	ensureCache(first, rows);
	if (m_dumpStyled)
		refreshDumpRuler();
	const QVector<QVector<StyledSpan>> *syntaxSpans = m_dumpStyled ? nullptr
		: ensureSyntaxSpans(first, std::min(m_lineCount - 1, first + rows - 1));
	const int hOffset = horizontalScrollBar()->value();
	const int gutter = m_showLineNumbers ? gutterWidth() : 0;
	if (gutter > 0) {
		painter.fillRect(QRect(0, 0, gutter, viewport()->height()), m_colors.lineNumberBack);
		QColor separator = m_colors.lineNumberFore;
		separator.setAlpha(70);
		painter.setPen(separator);
		painter.drawLine(gutter - 1, 0, gutter - 1, viewport()->height());
	}
	const bool selection = hasSelection();
	const int selStart = selection ? std::min(m_selAnchor, m_selEnd) : -1;
	const int selEnd = selection ? std::max(m_selAnchor, m_selEnd) : -1;
	const QFontMetrics fm(m_font);
	const int textLeft = gutter + 8 - hOffset;
	const int textClipLeft = gutter + 2;
	const int textClipWidth = std::max(0, viewport()->width() - textClipLeft);
	for (int row = 0; row < rows; ++row) {
		const int line = first + row;
		if (line >= m_lineCount)
			break;
		const int y = top + row * m_lineHeight;
		const QRect contentRect(gutter, y, viewport()->width() - gutter, m_lineHeight);
		const bool lineSelected = selection && line >= selStart && line <= selEnd;
		if (lineSelected)
			painter.fillRect(contentRect, m_colors.selection);
		else if (m_highlightCurrentLine && line == m_currentLine)
			painter.fillRect(contentRect, m_colors.caretLine);

		if (gutter > 0) {
			painter.setPen(m_colors.lineNumberFore);
			painter.setFont(m_font);
			painter.drawText(QRect(4, y, gutter - 10, m_lineHeight),
				Qt::AlignRight | Qt::AlignVCenter, QString::number(line + 1));
		}
		const int cacheIndex = line - m_cacheFirst;
		if (cacheIndex < 0 || cacheIndex >= m_cacheLines.size())
			continue;
		const QString lineText = m_cacheLines.at(cacheIndex);
		const QRect clip(textClipLeft, y, textClipWidth, m_lineHeight);
		painter.setClipRect(clip);
		const bool styledDump = m_dumpStyled && m_dumpStructure.valid()
			&& !lineText.contains(QLatin1Char('\t'));
		const QVector<StyledSpan> *lineSyntax = nullptr;
		if (syntaxSpans && row < syntaxSpans->size()) {
			const QVector<StyledSpan> &candidate = syntaxSpans->at(row);
			if (!candidate.isEmpty())
				lineSyntax = &candidate;
		}
		if (!styledDump && lineSyntax) {
			paintSyntaxLine(painter, lineText, *lineSyntax, textLeft, y);
			painter.setClipping(false);
			continue;
		}
		if (!styledDump) {
			const QString display = displayText(lineText);
			painter.setFont(m_font);
			painter.setPen(m_colors.foreground);
			painter.drawText(textLeft, y + m_lineAscent, display);
			painter.setClipping(false);
			continue;
		}
		const int length = static_cast<int>(lineText.size());
		QVector<int> styleAt(static_cast<int>(length), -1);
		const QVector<dump::Span> spans = dump::highlight(lineText, m_dumpStructure);
		for (const dump::Span &span : spans) {
			if (span.start < 0 || span.length <= 0 || span.start + span.length > length)
				continue;
			const bool tokenBack = span.style == dump::StyleTokenEven
				|| span.style == dump::StyleTokenOdd
				|| span.style == dump::StyleUnknownEven
				|| span.style == dump::StyleUnknownOdd;
			if (tokenBack && !lineSelected) {
				const int x0 = textLeft + fm.horizontalAdvance(lineText.left(span.start));
				const int x1 = textLeft
					+ fm.horizontalAdvance(lineText.left(span.start + span.length));
				const int left = std::max(textClipLeft, x0);
				const int right = std::min(viewport()->width(), x1);
				if (right > left) {
					const bool even = span.style == dump::StyleTokenEven
						|| span.style == dump::StyleUnknownEven;
					painter.fillRect(QRect(left, y, right - left, m_lineHeight),
						even ? m_dumpEvenBack : m_dumpOddBack);
				}
			}
			for (int i = span.start; i < span.start + span.length; ++i)
				styleAt[i] = span.style;
		}
		int pos = 0;
		while (pos < length) {
			const int style = styleAt.at(pos);
			int end = pos + 1;
			while (end < length && styleAt.at(end) == style)
				++end;
			const int x = textLeft + fm.horizontalAdvance(lineText.left(pos));
			if (style >= 0) {
				painter.setFont(dumpBold(style) ? m_boldFont
					: (dumpItalic(style) ? m_italicFont : m_font));
				painter.setPen(dumpForeground(style));
			} else {
				painter.setFont(m_font);
				painter.setPen(m_colors.foreground);
			}
			painter.drawText(x, y + m_lineAscent, lineText.mid(pos, end - pos));
			pos = end;
		}
		painter.setClipping(false);
	}
}

void LargeFileView::resizeEvent(QResizeEvent *event)
{
	QAbstractScrollArea::resizeEvent(event);
	updateScrollBars();
}

void LargeFileView::showEvent(QShowEvent *event)
{
	QAbstractScrollArea::showEvent(event);
	if (parentWidget())
		setGeometry(parentWidget()->rect());
	raise();
	updateScrollBars();
}

bool LargeFileView::eventFilter(QObject *watched, QEvent *event)
{
	if (watched == parentWidget()
		&& (event->type() == QEvent::Resize || event->type() == QEvent::Show
			|| event->type() == QEvent::LayoutRequest)) {
		setGeometry(parentWidget()->rect());
		raise();
	}
	return QAbstractScrollArea::eventFilter(watched, event);
}

bool LargeFileView::viewportEvent(QEvent *event)
{
	const QEvent::Type type = event->type();
	if (type == QEvent::Leave) {
		clearDumpHover();
		return QAbstractScrollArea::viewportEvent(event);
	}
	if (type == QEvent::MouseButtonPress || type == QEvent::MouseButtonDblClick) {
		auto *mouse = static_cast<QMouseEvent *>(event);
		if (mouse->button() == Qt::LeftButton) {
			setFocus(Qt::MouseFocusReason);
			const QPoint pos = mouseEventPos(mouse);
			int line = 0;
			int charColumn = 0;
			if (!hitTestContent(pos, &line, &charColumn)) {
				line = std::clamp(verticalScrollBar()->value() + lineAtY(pos.y()),
					0, std::max(0, m_lineCount - 1));
				charColumn = 0;
			}
			clearDumpHover();
			m_currentLine = line;
			m_currentColumn = m_dumpStyled ? charColumn : 0;
			m_selAnchor = line;
			m_selEnd = line;
			m_dragging = true;
			if (m_dumpStyled && m_dumpStructure.valid()) {
				m_dumpPressPending = true;
				m_dumpPressPos = pos;
				m_dumpPressLine = line;
				m_dumpPressChar = charColumn;
			} else {
				m_dumpPressPending = false;
			}
			viewport()->update();
			emit cursorChanged();
		}
		return true;
	}
	if (type == QEvent::MouseMove) {
		auto *mouse = static_cast<QMouseEvent *>(event);
		const QPoint pos = mouseEventPos(mouse);
		if (m_dragging && (mouse->buttons() & Qt::LeftButton)) {
			const int first = verticalScrollBar()->value();
			int line = std::clamp(first + lineAtY(pos.y()),
				0, std::max(0, m_lineCount - 1));
			int charColumn = 0;
			if (m_dumpStyled) {
				int hitLine = line;
				if (hitTestContent(pos, &hitLine, &charColumn))
					line = hitLine;
			}
			if (line != m_currentLine || (m_dumpStyled && charColumn != m_currentColumn)) {
				m_currentLine = line;
				m_currentColumn = charColumn;
				m_selEnd = line;
				viewport()->update();
				emit cursorChanged();
			}
		} else if (m_dumpStyled && m_dumpStructure.valid()) {
			updateDumpHover(pos);
		}
		return true;
	}
	if (type == QEvent::MouseButtonRelease) {
		auto *mouse = static_cast<QMouseEvent *>(event);
		if (mouse->button() == Qt::LeftButton) {
			if (m_dumpStyled && m_dumpStructure.valid() && m_dumpPressPending
				&& m_dumpPressLine >= 0
				&& (mouseEventPos(mouse) - m_dumpPressPos).manhattanLength() <= 4) {
				emit dumpFieldClicked(m_dumpPressLine, m_dumpPressChar,
					viewport()->mapToGlobal(mouseEventPos(mouse)));
			}
			m_dumpPressPending = false;
			m_dragging = false;
		}
		return true;
	}
	if (type == QEvent::Wheel) {
		wheelEvent(static_cast<QWheelEvent *>(event));
		return true;
	}
	return QAbstractScrollArea::viewportEvent(event);
}

void LargeFileView::wheelEvent(QWheelEvent *event)
{
	clearDumpHover();
	int dy = event->angleDelta().y();
	int dx = event->angleDelta().x();
	if ((event->modifiers() & Qt::ShiftModifier) && dx == 0) {
		dx = dy;
		dy = 0;
	}
	if (dy != 0) {
		int lines = std::max(1, std::abs(dy) / 120);
		if (std::abs(dy) < 120)
			lines = 1;
		const int step = dy > 0 ? -lines : lines;
		verticalScrollBar()->setValue(verticalScrollBar()->value() + step * 3);
	}
	if (dx != 0)
		horizontalScrollBar()->setValue(horizontalScrollBar()->value() - dx / 2);
	event->accept();
}

void LargeFileView::keyPressEvent(QKeyEvent *event)
{
	clearDumpHover();
	const int visible = visibleLineCount();
	const bool extend = (event->modifiers() & Qt::ShiftModifier) != 0;
	switch (event->key()) {
	case Qt::Key_Up:
		moveCurrentLine(std::max(0, m_currentLine - 1), extend);
		event->accept();
		return;
	case Qt::Key_Down:
		moveCurrentLine(std::min(std::max(0, m_lineCount - 1), m_currentLine + 1), extend);
		event->accept();
		return;
	case Qt::Key_PageUp:
		moveCurrentLine(std::max(0, m_currentLine - visible), extend);
		event->accept();
		return;
	case Qt::Key_PageDown:
		moveCurrentLine(std::min(std::max(0, m_lineCount - 1), m_currentLine + visible), extend);
		event->accept();
		return;
	case Qt::Key_Home:
		moveCurrentLine(0, extend);
		event->accept();
		return;
	case Qt::Key_End:
		goToLine(std::max(0, m_lineCount - 1));
		event->accept();
		return;
	case Qt::Key_C:
		if (event->modifiers() & Qt::ControlModifier) {
			copySelectionToClipboard();
			event->accept();
			return;
		}
		break;
	case Qt::Key_Escape:
		clearSelection();
		m_currentLine = std::clamp(m_currentLine, 0, std::max(0, m_lineCount - 1));
		viewport()->update();
		emit cursorChanged();
		event->accept();
		return;
	default:
		break;
	}
	QAbstractScrollArea::keyPressEvent(event);
}

void LargeFileView::clearSelection()
{
	m_selAnchor = -1;
	m_selEnd = -1;
	m_dragging = false;
	viewport()->update();
}

bool LargeFileView::hasSelection() const
{
	return m_selAnchor >= 0 && m_selEnd >= 0 && m_selAnchor != m_selEnd;
}

void LargeFileView::ensureLineVisible(int line)
{
	const int visible = visibleLineCount();
	const int first = verticalScrollBar()->value();
	if (line < first)
		verticalScrollBar()->setValue(line);
	else if (line >= first + visible)
		verticalScrollBar()->setValue(line - visible + 1);
}

void LargeFileView::moveCurrentLine(int line, bool extendSelection)
{
	clearDumpHover();
	line = std::clamp(line, 0, std::max(0, m_lineCount - 1));
	if (extendSelection) {
		if (m_selAnchor < 0)
			m_selAnchor = m_currentLine;
		m_selEnd = line;
	} else {
		clearSelection();
	}
	m_currentLine = line;
	m_currentColumn = 0;
	ensureLineVisible(line);
	viewport()->update();
	emit cursorChanged();
}

void LargeFileView::goToLine(int zeroBasedLine)
{
	clearDumpHover();
	if (!m_valid) {
		m_currentLine = 0;
		return;
	}
	const int target = std::max(0, zeroBasedLine);
	if (!m_complete && target >= m_lineCount) {
		m_pendingGotoLine = target;
		return;
	}
	const int clamped = std::clamp(target, 0, std::max(0, m_lineCount - 1));
	m_currentLine = clamped;
	m_currentColumn = 0;
	m_selAnchor = -1;
	m_selEnd = -1;
	verticalScrollBar()->setValue(clamped);
	viewport()->update();
	emit cursorChanged();
}

void LargeFileView::centerLine(int zeroBasedLine)
{
	if (!m_valid)
		return;
	const int clamped = std::clamp(zeroBasedLine, 0, std::max(0, m_lineCount - 1));
	const int visible = visibleLineCount();
	const int first = std::max(0, clamped - visible / 2);
	verticalScrollBar()->setValue(first);
	viewport()->update();
}

int LargeFileView::firstVisibleLine() const
{
	return verticalScrollBar() ? verticalScrollBar()->value() : 0;
}

QString LargeFileView::caretLineColumnText() const
{
	return QStringLiteral("行 %1, 列 %2").arg(m_currentLine + 1).arg(m_currentColumn + 1);
}

int LargeFileView::indexingProgressPercent() const
{
	if (m_complete || m_fileSize <= 0)
		return 100;
	return static_cast<int>(std::clamp<qint64>(m_scanOffset * 100 / m_fileSize, 0, 99));
}

QString LargeFileView::indexStatusText() const
{
	if (!m_valid)
		return QStringLiteral("无法打开");
	if (!m_complete)
		return QStringLiteral("索引中 %1%").arg(indexingProgressPercent());
	return QStringLiteral("%1 行").arg(m_lineCount);
}

QString LargeFileView::selectedLinesText()
{
	if (!m_valid)
		return QString();
	int first = m_currentLine;
	int last = m_currentLine;
	if (hasSelection()) {
		first = std::min(m_selAnchor, m_selEnd);
		last = std::max(m_selAnchor, m_selEnd);
	}
	first = std::max(0, first);
	last = std::min(std::max(0, m_lineCount - 1), last);
	if (last - first + 1 > 100000) {
		last = first + 100000 - 1;
		emit noticeRequested(QStringLiteral("选择行数过多，复制已限制为前 100000 行"));
	}
	QStringList lines;
	qint64 bytes = 0;
	int nextLine = first;
	while (nextLine <= last) {
		const int take = std::min(1024, last - nextLine + 1);
		const QVector<QString> chunk = readLines(nextLine, take);
		if (chunk.isEmpty())
			break;
		bool truncated = false;
		for (const QString &text : chunk) {
			if (bytes + text.size() * 2 > kMaxCopyBytes) {
				emit noticeRequested(QStringLiteral("复制内容过大，已截断到大文件限制内"));
				truncated = true;
				break;
			}
			bytes += text.size() * 2;
			lines.append(text);
		}
		if (truncated)
			break;
		nextLine += chunk.size();
		if (chunk.size() < take)
			break;
	}
	return lines.join(QLatin1Char('\n'));
}

void LargeFileView::copySelectionToClipboard()
{
	const QString text = selectedLinesText();
	if (text.isEmpty())
		return;
	if (QClipboard *clipboard = QGuiApplication::clipboard())
		clipboard->setText(text);
}

} // namespace svedit

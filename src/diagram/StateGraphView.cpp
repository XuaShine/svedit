#include "diagram/StateGraphView.h"

#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QCursor>
#include <QFileInfo>
#include <QEvent>
#include <QFontMetricsF>
#include <QFrame>
#include <QGuiApplication>
#include <QHash>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineF>
#include <QMap>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QSet>
#include <QSizeGrip>
#include <QSizePolicy>
#include <QStyle>
#include <QToolButton>
#include <QVBoxLayout>
#include <QVector>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>

#include "app/Theme.h"
#include "diagram/ElkTargetStyle.h"

namespace svedit::diagram {

namespace {

class ElidedLabel : public QLabel {
public:
	explicit ElidedLabel(QWidget *parent = nullptr) : QLabel(parent) {}
	void setFullText(const QString &text)
	{
		m_full = text;
		QLabel::setText(text);
		updateGeometry();
		update();
	}
	QSize sizeHint() const override
	{
		QSize size = QLabel::sizeHint();
		const int textWidth = int(QFontMetricsF(font()).horizontalAdvance(m_full)) + 4;
		size.setWidth(std::min(std::min(size.width(), textWidth), 560));
		return size;
	}
	QSize minimumSizeHint() const override
	{
		QSize size = QLabel::minimumSizeHint();
		size.setWidth(0);
		return size;
	}

protected:
	void paintEvent(QPaintEvent *) override
	{
		QPainter painter(this);
		painter.setFont(font());
		painter.setPen(palette().color(foregroundRole()));
		const QString shown = QFontMetrics(font()).elidedText(m_full,
			Qt::ElideRight, width());
		painter.drawText(rect(), int(alignment()), shown);
	}

private:
	QString m_full;
};

constexpr qreal kStateBoxHeight = 40;
constexpr qreal kStateBoxGap = 40;
constexpr qreal kTopY = 100;
constexpr qreal kRowGap = 220;
constexpr qreal kLeft = 48;
constexpr int kSmartMaxWidth = 150;

struct CanvasColors {
	QColor background;
	QColor panel;
	QColor text;
	QColor muted;
	QColor faint;
	QColor border;
	QColor header;
	QColor blue;
	QColor green;
	QColor warm;
};

QColor blendColors(const QColor &a, const QColor &b, qreal t)
{
	const qreal k = std::max<qreal>(0.0, std::min<qreal>(1.0, t));
	return QColor(int(a.red() + (b.red() - a.red()) * k),
		int(a.green() + (b.green() - a.green()) * k),
		int(a.blue() + (b.blue() - a.blue()) * k));
}

qreal linearChannel(qreal channel)
{
	return channel <= 0.04045 ? channel / 12.92
		: std::pow((channel + 0.055) / 1.055, 2.4);
}

qreal relativeLuminance(const QColor &color)
{
	return 0.2126 * linearChannel(color.redF()) + 0.7152 * linearChannel(color.greenF())
		+ 0.0722 * linearChannel(color.blueF());
}

qreal contrastRatio(const QColor &a, const QColor &b)
{
	const qreal la = relativeLuminance(a);
	const qreal lb = relativeLuminance(b);
	return la > lb ? (la + 0.05) / (lb + 0.05) : (lb + 0.05) / (la + 0.05);
}

/// 状态框/阶段框的边线：palette(Mid) 在浅色主题够用，但深色主题常与面板或画布底色
/// 几乎同色（One Dark 对比度 1.0，框体直接消失）。深色底面朝线号色混合到对画布底、
/// 面板底都 ≥2:1；浅色保持原 Mid，不改已有观感。
QColor canvasBorderColor(const Theme &theme)
{
	const QColor background = theme.editor.background;
	const QColor panel = theme.palette.color(QPalette::Base);
	QColor border = theme.palette.color(QPalette::Mid);
	const qreal minContrast = relativeLuminance(background) < 0.5 ? 2.0 : 1.4;
	if (contrastRatio(border, background) >= minContrast
		&& contrastRatio(border, panel) >= minContrast)
		return border;
	const QColor toward = theme.editor.lineNumberFore;
	for (int i = 0; i < 24 && (contrastRatio(border, background) < minContrast
		|| contrastRatio(border, panel) < minContrast); ++i)
		border = blendColors(border, toward, 0.08);
	return border;
}

CanvasColors colorsFor(const QString &themeId)
{
	const Theme &theme = themeById(themeId);
	CanvasColors colors;
	colors.background = theme.editor.background;
	colors.panel = theme.palette.color(QPalette::Base);
	colors.text = theme.editor.foreground;
	colors.muted = theme.editor.comment;
	colors.faint = theme.editor.lineNumberFore;
	colors.border = canvasBorderColor(theme);
	colors.header = theme.palette.color(QPalette::AlternateBase);
	colors.blue = theme.editor.input;
	colors.green = theme.editor.output;
	colors.warm = theme.palette.color(QPalette::Active, QPalette::Link).isValid()
		? QColor(QStringLiteral("#a0522d")) : QColor(QStringLiteral("#a0522d"));
	return colors;
}

QFont uiFont(int pixelSize, bool bold = false)
{
	// 用应用统一字体：Qt5/CentOS 目标机上没有 Noto Sans CJK 时由启动入口的捆绑/系统字体兜底。
	QFont font = QApplication::font();
	font.setPixelSize(pixelSize);
	font.setBold(bold);
	return font;
}

bool isDenseStateGraph(const hdl::StateGraph &graph)
{
	const int nodes = int(graph.nodes.size());
	if (nodes < 10)
		return false;
	int edges = 0;
	for (const hdl::StateEdge &edge : graph.edges) {
		if (edge.from >= 0 && edge.from < nodes && edge.to >= 0 && edge.to < nodes
			&& edge.from != edge.to)
			++edges;
	}
	return edges * 2 >= nodes * 3;
}

QStringList wrapText(const QString &text, const QFont &font, qreal maxWidth)
{
	QFontMetricsF metrics(font);
	QStringList lines;
	QString current;
	const QStringList words = text.split(QLatin1Char(' '), Qt::SkipEmptyParts);
	for (const QString &word : words) {
		const QString candidate = current.isEmpty() ? word : current + QLatin1Char(' ') + word;
		if (!current.isEmpty() && metrics.horizontalAdvance(candidate) > maxWidth) {
			lines << current;
			current = word;
		} else {
			current = candidate;
		}
	}
	if (!current.isEmpty())
		lines << current;
	if (lines.isEmpty())
		lines << text;
	if (lines.size() > 3)
		lines = lines.mid(0, 3);
	return lines;
}

qreal distanceToSegment(const QPointF &p, const QPointF &a, const QPointF &b)
{
	const qreal vx = b.x() - a.x();
	const qreal vy = b.y() - a.y();
	const qreal wx = p.x() - a.x();
	const qreal wy = p.y() - a.y();
	const qreal l2 = vx * vx + vy * vy;
	qreal t = 0;
	if (l2 > 0)
		t = std::clamp((wx * vx + wy * vy) / l2, 0.0, 1.0);
	return QLineF(p, QPointF(a.x() + vx * t, a.y() + vy * t)).length();
}

QPointF rectBoundaryPoint(const QRectF &rect, const QPointF &center,
	const QPointF &toward)
{
	const qreal dx = toward.x() - center.x();
	const qreal dy = toward.y() - center.y();
	if (qFuzzyIsNull(dx) && qFuzzyIsNull(dy))
		return center;
	const qreal tx = qFuzzyIsNull(dx) ? 1e9 : (rect.width() / 2) / std::abs(dx);
	const qreal ty = qFuzzyIsNull(dy) ? 1e9 : (rect.height() / 2) / std::abs(dy);
	const qreal t = std::min(tx, ty);
	return center + QPointF(dx * t, dy * t);
}

void appendRoundedPolyline(QPainterPath &path, const QVector<QPointF> &points,
	qreal radius)
{
	if (points.size() < 2)
		return;
	path.moveTo(points.first());
	if (points.size() == 2) {
		path.lineTo(points.last());
		return;
	}
	for (int i = 1; i + 1 < points.size(); ++i) {
		const QPointF previous = points.at(i - 1);
		const QPointF current = points.at(i);
		const QPointF next = points.at(i + 1);
		const QLineF inLine(previous, current);
		const QLineF outLine(current, next);
		if (inLine.length() < 0.01 || outLine.length() < 0.01)
			continue;
		const qreal r = std::min(radius,
			std::min(inLine.length() / 2.0, outLine.length() / 2.0));
		const QPointF inUnit = (current - previous) / inLine.length();
		const QPointF outUnit = (next - current) / outLine.length();
		path.lineTo(current - inUnit * r);
		path.quadTo(current, current + outUnit * r);
	}
	path.lineTo(points.last());
}

constexpr qreal kArrowSize = 7.5;
constexpr qreal kArrowSpread = 0.5;
constexpr qreal kArrowBaseOffset = kArrowSize * 0.8775825618903728; // cos(kArrowSpread)

/// 截去路径末端 length 长度的弧段，保留原有直线/二次/三次曲线形状。
/// 箭头底边对准截断点后，线体与线帽就不会穿进箭头三角内部或探过箭尖。
QPainterPath trimPathEnd(const QPainterPath &path, qreal length)
{
	if (path.isEmpty() || length <= 0.0)
		return path;
	struct Segment {
		int kind = 0; // 0=line, 1=quad, 2=cubic
		QPointF p0;
		QPointF c1;
		QPointF c2;
		QPointF p1;
	};
	const auto lerp = [](const QPointF &a, const QPointF &b, qreal t) {
		return a + (b - a) * t;
	};
	const auto pointAt = [&](const Segment &seg, qreal t) {
		if (seg.kind == 0)
			return lerp(seg.p0, seg.p1, t);
		if (seg.kind == 1) {
			const QPointF a = lerp(seg.p0, seg.c1, t);
			const QPointF b = lerp(seg.c1, seg.p1, t);
			return lerp(a, b, t);
		}
		const QPointF a = lerp(seg.p0, seg.c1, t);
		const QPointF b = lerp(seg.c1, seg.c2, t);
		const QPointF c = lerp(seg.c2, seg.p1, t);
		return lerp(lerp(a, b, t), lerp(b, c, t), t);
	};
	const auto segmentLength = [&](const Segment &seg) {
		const int steps = seg.kind == 0 ? 1 : 24;
		qreal total = 0.0;
		QPointF previous = pointAt(seg, 0.0);
		for (int i = 1; i <= steps; ++i) {
			const QPointF current = pointAt(seg, qreal(i) / steps);
			total += QLineF(previous, current).length();
			previous = current;
		}
		return total;
	};
	QVector<Segment> segments;
	QPointF current;
	bool hasCurrent = false;
	const int count = path.elementCount();
	for (int i = 0; i < count;) {
		const QPainterPath::Element element = path.elementAt(i);
		if (element.type == QPainterPath::MoveToElement) {
			current = QPointF(element.x, element.y);
			hasCurrent = true;
			++i;
			continue;
		}
		if (!hasCurrent) {
			++i;
			continue;
		}
		if (element.type == QPainterPath::LineToElement) {
			Segment seg;
			seg.kind = 0;
			seg.p0 = current;
			seg.p1 = QPointF(element.x, element.y);
			segments.append(seg);
			current = seg.p1;
			++i;
			continue;
		}
		if (element.type == QPainterPath::CurveToElement && i + 1 < count
			&& path.elementAt(i + 1).type == QPainterPath::CurveToDataElement) {
			Segment seg;
			seg.p0 = current;
			if (i + 2 < count
				&& path.elementAt(i + 2).type == QPainterPath::CurveToDataElement) {
				seg.kind = 2;
				seg.c1 = QPointF(element.x, element.y);
				seg.c2 = QPointF(path.elementAt(i + 1).x,
					path.elementAt(i + 1).y);
				seg.p1 = QPointF(path.elementAt(i + 2).x,
					path.elementAt(i + 2).y);
				i += 3;
			} else {
				seg.kind = 1;
				seg.c1 = QPointF(element.x, element.y);
				seg.p1 = QPointF(path.elementAt(i + 1).x,
					path.elementAt(i + 1).y);
				i += 2;
			}
			segments.append(seg);
			current = seg.p1;
			continue;
		}
		++i;
	}
	if (segments.isEmpty())
		return path;
	qreal totalLength = 0.0;
	for (const Segment &seg : segments)
		totalLength += segmentLength(seg);
	const qreal keep = totalLength - length;
	QPainterPath result;
	result.moveTo(segments.first().p0);
	if (keep <= 1e-4)
		return result;
	qreal remaining = keep;
	for (const Segment &seg : segments) {
		const qreal segLength = segmentLength(seg);
		if (remaining >= segLength - 1e-4) {
			if (seg.kind == 0)
				result.lineTo(seg.p1);
			else if (seg.kind == 1)
				result.quadTo(seg.c1, seg.p1);
			else
				result.cubicTo(seg.c1, seg.c2, seg.p1);
			remaining -= segLength;
			continue;
		}
		qreal t = 0.0;
		if (seg.kind == 0) {
			t = segLength > 1e-9 ? remaining / segLength : 0.0;
		} else {
			const int steps = 48;
			qreal walked = 0.0;
			QPointF previous = pointAt(seg, 0.0);
			for (int k = 1; k <= steps; ++k) {
				const QPointF nextPoint = pointAt(seg, qreal(k) / steps);
				const qreal stepLength = QLineF(previous, nextPoint).length();
				if (walked + stepLength >= remaining) {
					const qreal fraction = stepLength > 1e-9
						? (remaining - walked) / stepLength : 0.0;
					t = (qreal(k - 1) + fraction) / steps;
					break;
				}
				walked += stepLength;
				previous = nextPoint;
			}
		}
		t = std::clamp(t, 0.0, 1.0);
		if (seg.kind == 0) {
			result.lineTo(lerp(seg.p0, seg.p1, t));
		} else if (seg.kind == 1) {
			const QPointF q1 = lerp(seg.p0, seg.c1, t);
			const QPointF q2 = lerp(seg.c1, seg.p1, t);
			result.quadTo(q1, lerp(q1, q2, t));
		} else {
			const QPointF a = lerp(seg.p0, seg.c1, t);
			const QPointF b = lerp(seg.c1, seg.c2, t);
			const QPointF c = lerp(seg.c2, seg.p1, t);
			const QPointF ab = lerp(a, b, t);
			const QPointF bc = lerp(b, c, t);
			result.cubicTo(a, ab, lerp(ab, bc, t));
		}
		break;
	}
	return result;
}

QPolygonF arrowHeadPolygon(const QPainterPath &path)
{
	if (path.isEmpty())
		return QPolygonF();
	const QPointF tip = path.pointAtPercent(1.0);
	const QPointF back = path.pointAtPercent(0.985);
	const qreal angle = std::atan2(tip.y() - back.y(), tip.x() - back.x());
	QPolygonF head;
	head << tip
		<< tip + QPointF(-kArrowSize * std::cos(angle - kArrowSpread),
			-kArrowSize * std::sin(angle - kArrowSpread))
		<< tip + QPointF(-kArrowSize * std::cos(angle + kArrowSpread),
			-kArrowSize * std::sin(angle + kArrowSpread));
	return head;
}

/// 高亮光晕必须沿完整箭头形状铺开（线体 + 箭头三角轮廓），不能只描线身。
void drawArrowHalo(QPainter &painter, const QPainterPath &path, const QColor &color,
	qreal haloWidth)
{
	const QPainterPath body = trimPathEnd(path, kArrowBaseOffset);
	painter.setBrush(Qt::NoBrush);
	painter.setPen(QPen(color, haloWidth, Qt::SolidLine, Qt::FlatCap,
		Qt::RoundJoin));
	if (!body.isEmpty())
		painter.drawPath(body);
	const QPolygonF head = arrowHeadPolygon(path);
	if (!head.isEmpty()) {
		// 箭头光晕本身也是三角形：按光晕宽度等比放大同一个箭头三角形，
		// 不再用粗描边去“糊”出圆角/斜角多边形。
		QPointF center;
		for (const QPointF &point : head)
			center += point;
		center /= head.size();
		const qreal scale = 1.0 + haloWidth * 0.09;
		QPolygonF haloHead;
		for (const QPointF &point : head)
			haloHead << center + (point - center) * scale;
		painter.setPen(Qt::NoPen);
		painter.setBrush(color);
		painter.drawPolygon(haloHead);
	}
}

void drawArrow(QPainter &painter, const QPainterPath &path, const QColor &color, qreal width)
{
	// 线体只画到箭头三角形底边，箭尖保持尖锐且不再被线头盖住。
	const QPainterPath body = trimPathEnd(path, kArrowBaseOffset);
	painter.setBrush(Qt::NoBrush);
	painter.setPen(QPen(color, width, Qt::SolidLine, Qt::FlatCap, Qt::RoundJoin));
	if (!body.isEmpty())
		painter.drawPath(body);
	const QPolygonF head = arrowHeadPolygon(path);
	if (head.isEmpty())
		return;
	painter.setPen(Qt::NoPen);
	painter.setBrush(color);
	painter.drawPolygon(head);
}

} // namespace

class StateGraphCanvas : public QWidget {
public:
	StateGraphCanvas(const hdl::StateGraph &graph, const QString &themeId,
		QWidget *parent)
		: QWidget(parent), m_graph(graph), m_themeId(themeId)
	{
		setObjectName(QStringLiteral("stateGraphCanvas"));
		setMouseTracking(true);
		setFocusPolicy(Qt::NoFocus);
		m_colors = colorsFor(themeId);
		if (isDenseStateGraph(m_graph))
			m_layoutMode = StateGraphView::SccLayout;
		rebuild();
	}

	std::function<void(int)> edgeActivated;
	std::function<void(int)> nodeDoubleClicked;
	std::function<void(int)> edgeDoubleClicked;
	std::function<void()> focusChanged;

	void setShowValues(bool show)
	{
		if (m_showValues == show)
			return;
		m_showValues = show;
		rebuild();
		update();
	}
	bool showValues() const { return m_showValues; }

	bool focusRelayout() const { return m_focusRelayout; }
	void setFocusRelayout(bool enabled)
	{
		if (m_focusRelayout == enabled)
			return;
		m_focusRelayout = enabled;
		if (enabled) {
			if (focusActive()) {
				if (m_savedLayoutValid)
					restoreFullLayoutSnapshot(false);
				saveFullLayoutSnapshot();
				if (buildFocusLayoutGeometry()) {
					m_focusLayoutActive = true;
					m_zoom = 1.0;
					m_pan = QPointF();
					fitTransform();
				} else {
					restoreFullLayoutSnapshot(false);
				}
			}
		} else if (m_focusLayoutActive || m_savedLayoutValid) {
			deactivateFocusLayout(true);
		}
		update();
	}

	void setConditionMode(int mode)
	{
		if (m_conditionMode == mode)
			return;
		m_conditionMode = mode;
		rebuild();
		update();
	}
	int conditionMode() const { return m_conditionMode; }

	void setLayoutMode(int mode)
	{
		if (m_layoutMode == mode)
			return;
		m_layoutMode = mode;
		m_focusNode = -1;
		m_focusStep = 0;
		m_selected = -1;
		rebuild();
		update();
	}
	int layoutMode() const { return m_layoutMode; }
	bool loopLayoutActive() const { return m_loopActive; }
	bool sccActive() const { return m_sccActive; }
	/// 统一聚焦模式：只要存在聚焦状态即为真（不再区分单击/双击两套模式）。
	bool focusModeActive() const { return focusActive(); }
	int simpleLayoutCrossingCount() const { return m_simpleCrossings; }
	int simpleLayoutBridgeCount() const { return m_simpleBridges; }
	int simpleLayoutOverlapPairCount() const { return m_simpleOverlaps; }
	int edgeCrossingCount() const
	{
		const auto cross = [](const QPointF &p, const QPointF &q, const QPointF &r) {
			return (q.x() - p.x()) * (r.y() - p.y())
				- (q.y() - p.y()) * (r.x() - p.x());
		};
		const auto properCross = [&](const QPointF &a, const QPointF &b,
			const QPointF &c, const QPointF &d) {
			const qreal o1 = cross(a, b, c);
			const qreal o2 = cross(a, b, d);
			const qreal o3 = cross(c, d, a);
			const qreal o4 = cross(c, d, b);
			constexpr qreal eps = 1e-6;
			return ((o1 > eps && o2 < -eps) || (o1 < -eps && o2 > eps))
				&& ((o3 > eps && o4 < -eps) || (o3 < -eps && o4 > eps));
		};
		int count = 0;
		for (int i = 0; i < m_edges.size(); ++i) {
			const QPainterPath &a = m_edges.at(i).path;
			if (a.isEmpty())
				continue;
			QVector<QPointF> sa;
			sa.reserve(33);
			for (int s = 0; s <= 32; ++s)
				sa.append(a.pointAtPercent(s / 32.0));
			for (int j = i + 1; j < m_edges.size(); ++j) {
				const QPainterPath &b = m_edges.at(j).path;
				if (b.isEmpty())
					continue;
				QVector<QPointF> sb;
				sb.reserve(33);
				for (int s = 0; s <= 32; ++s)
					sb.append(b.pointAtPercent(s / 32.0));
				for (int si = 1; si + 1 < sa.size(); ++si) {
					for (int sj = 1; sj + 1 < sb.size(); ++sj) {
						if (properCross(sa.at(si), sa.at(si + 1),
								sb.at(sj), sb.at(sj + 1)))
							++count;
					}
				}
			}
		}
		return count;
	}

	int edgeNodeOverlapCount() const
	{
		int count = 0;
		for (const EdgeGeom &edge : m_edges) {
			bool hit = false;
			for (int s = 2; s < 31 && !hit; ++s) {
				const QPointF point = edge.path.pointAtPercent(s / 32.0);
				for (const NodeGeom &node : m_nodes) {
					if (node.rect.adjusted(1, 1, -1, -1).contains(point)) {
						hit = true;
						break;
					}
				}
			}
			if (hit)
				++count;
		}
		return count;
	}

	/// 当前图中可见的合并线数量：聚焦重绘开时只含相连子图，关时保留完整图（无关项淡化）。
	int visibleEdgeCount() const { return int(m_edges.size()); }

	bool edgeVisible(int edgeIndex) const
	{
		return edgeGeomFor(edgeIndex) != nullptr;
	}

	int focusOverlapPairCount() const
	{
		if (!focusActive())
			return 0;
		QVector<const EdgeGeom *> active;
		for (const EdgeGeom &edge : m_edges) {
			if (edgeActive(edge.index))
				active.append(&edge);
		}
		int overlaps = 0;
		for (int i = 0; i < active.size(); ++i) {
			for (int j = i + 1; j < active.size(); ++j) {
				const QPainterPath &a = active.at(i)->path;
				const QPainterPath &b = active.at(j)->path;
				if (a.isEmpty() || b.isEmpty())
					continue;
				QVector<QPointF> bSamples;
				bSamples.reserve(33);
				for (int s = 0; s <= 32; ++s)
					bSamples.append(b.pointAtPercent(s / 32.0));
				int close = 0;
				const int total = 13;
				for (int k = 0; k < total; ++k) {
					const QPointF point = a.pointAtPercent(0.15 + 0.7 * k / (total - 1.0));
					qreal best = 1e9;
					for (int s = 0; s + 1 < bSamples.size(); ++s) {
						best = std::min(best,
							distanceToSegment(point, bSamples.at(s),
								bSamples.at(s + 1)));
					}
					if (best < 2.0)
						++close;
				}
				if (close * 100 >= total * 35)
					++overlaps;
			}
		}
		return overlaps;
	}

	QColor edgeColor(int edgeIndex) const
	{
		const EdgeGeom *geom = edgeGeomFor(edgeIndex);
		if (geom)
			return geom->color;
		if (edgeIndex >= 0 && edgeIndex < m_graph.edges.size()) {
			const int from = m_graph.edges.at(edgeIndex).from;
			if (from >= 0 && from < m_graph.nodes.size())
				return moduleLineColorAt(from);
		}
		return QColor();
	}

	QColor borderColor() const { return m_colors.border; }

	int focusNode() const { return m_focusNode; }
	int focusStep() const { return m_focusStep; }

	void saveFullLayoutSnapshot()
	{
		m_savedNodes = m_nodes;
		m_savedEdges = m_edges;
		m_savedGroupBoxes = m_groupBoxes;
		m_savedBounds = m_bounds;
		m_savedLegendTop = m_legendTop;
		m_savedLayoutValid = true;
	}

	void restoreFullLayoutSnapshot(bool keepSnapshot)
	{
		if (!m_savedLayoutValid)
			return;
		m_nodes = m_savedNodes;
		m_edges = m_savedEdges;
		m_groupBoxes = m_savedGroupBoxes;
		m_bounds = m_savedBounds;
		m_legendTop = m_savedLegendTop;
		m_focusLayoutActive = false;
		if (!keepSnapshot) {
			m_savedNodes.clear();
			m_savedEdges.clear();
			m_savedGroupBoxes.clear();
			m_savedBounds = QRectF();
			m_savedLegendTop = 0;
			m_savedLayoutValid = false;
		}
	}

	void clearFocusLayoutSnapshot()
	{
		m_savedNodes.clear();
		m_savedEdges.clear();
		m_savedGroupBoxes.clear();
		m_savedBounds = QRectF();
		m_savedLegendTop = 0;
		m_savedLayoutValid = false;
		m_focusLayoutActive = false;
	}

	void deactivateFocusLayout(bool resetView)
	{
		if (m_savedLayoutValid)
			restoreFullLayoutSnapshot(false);
		m_focusLayoutActive = false;
		if (resetView) {
			m_zoom = 1.0;
			m_pan = QPointF();
			fitTransform();
		}
	}

	/// 聚焦重绘：只用聚焦状态与所有相连状态/连线组成子图按当前布局重新排布，
	/// 再把节点、连线索引映射回原图；入/出线切换只影响高亮，不抖动布局。
	bool buildFocusLayoutGeometry()
	{
		if (!focusActive() || m_focusNode < 0
			|| m_focusNode >= m_graph.nodes.size())
			return false;
		const int nodeCount = int(m_graph.nodes.size());
		QVector<int> others;
		QVector<int> edgeOldIndices;
		for (int i = 0; i < m_graph.edges.size(); ++i) {
			const hdl::StateEdge &edge = m_graph.edges.at(i);
			if (edge.from < 0 || edge.from >= nodeCount || edge.to < 0
				|| edge.to >= nodeCount || edge.from == edge.to)
				continue;
			if (edge.from != m_focusNode && edge.to != m_focusNode)
				continue;
			if (edge.from != m_focusNode && !others.contains(edge.from))
				others.append(edge.from);
			if (edge.to != m_focusNode && !others.contains(edge.to))
				others.append(edge.to);
			edgeOldIndices.append(i);
		}
		std::sort(others.begin(), others.end());
		QVector<int> kept;
		kept.append(m_focusNode);
		kept += others;
		QVector<int> oldToNew(nodeCount, -1);
		for (int k = 0; k < kept.size(); ++k)
			oldToNew[kept.at(k)] = k;
		hdl::StateGraph sub;
		sub.selector = m_graph.selector;
		sub.headerLine = m_graph.headerLine;
		sub.signal = m_graph.signal;
		for (int oldNode : kept)
			sub.nodes.append(m_graph.nodes.at(oldNode));
		QVector<int> newToOldEdge;
		for (int oldEdge : edgeOldIndices) {
			hdl::StateEdge edge = m_graph.edges.at(oldEdge);
			edge.from = oldToNew.value(edge.from, -1);
			edge.to = oldToNew.value(edge.to, -1);
			if (edge.from < 0 || edge.to < 0)
				continue;
			sub.edges.append(edge);
			newToOldEdge.append(oldEdge);
		}
		StateGraphCanvas temp(sub, m_themeId, nullptr);
		temp.m_layoutMode = m_layoutMode;
		temp.m_conditionMode = m_conditionMode;
		temp.m_showValues = m_showValues;
		temp.m_focusRelayout = false;
		temp.m_focusNode = -1;
		temp.m_focusStep = 0;
		temp.m_focusChildLayout = true;
		temp.rebuild();
		if (temp.m_nodes.isEmpty())
			return false;
		m_nodes = temp.m_nodes;
		m_edges = temp.m_edges;
		m_groupBoxes = temp.m_groupBoxes;
		m_bounds = temp.m_bounds;
		m_legendTop = temp.m_legendTop;
		for (NodeGeom &node : m_nodes)
			node.graphIndex = kept.value(node.graphIndex, -1);
		for (EdgeGeom &edge : m_edges) {
			edge.index = newToOldEdge.value(edge.index, edge.index);
			for (int &member : edge.members)
				member = newToOldEdge.value(member, member);
			edge.number = edge.index + 1;
			if (edge.numbered)
				edge.lines = QStringList{QString::number(edge.number)};
		}
		return true;
	}

	void activateFocusLayout()
	{
		if (!focusActive())
			return;
		if (!m_savedLayoutValid)
			saveFullLayoutSnapshot();
		else
			restoreFullLayoutSnapshot(true);
		if (!buildFocusLayoutGeometry()) {
			restoreFullLayoutSnapshot(false);
			return;
		}
		m_focusLayoutActive = true;
		m_zoom = 1.0;
		m_pan = QPointF();
		fitTransform();
	}

	void advanceNodeFocus(int node)
	{
		if (node < 0 || node >= m_graph.nodes.size())
			return;
		const int oldNode = m_focusNode;
		const int oldStep = m_focusStep;
		if (m_focusNode != node || m_focusStep == 0)
			m_focusStep = 3;
		else
			m_focusStep = m_focusStep == 3 ? 1 : (m_focusStep == 1 ? 2 : 3);
		m_focusNode = node;
		if (m_focusRelayout && oldNode != m_focusNode)
			activateFocusLayout();
		update();
		if ((oldNode != m_focusNode || oldStep != m_focusStep) && focusChanged)
			focusChanged();
	}

	/// 左栏状态列表单击：只聚焦该状态并同时高亮进出线，不切换入/出/关闭循环。
	void focusNodeFromPanel(int node)
	{
		if (node < 0 || node >= m_graph.nodes.size())
			return;
		const int oldNode = m_focusNode;
		const int oldStep = m_focusStep;
		const bool nodeChanged = oldNode != node;
		m_selected = -1;
		m_focusNode = node;
		m_focusStep = 3;
		if (m_focusRelayout && nodeChanged)
			activateFocusLayout();
		update();
		if ((oldNode != m_focusNode || oldStep != m_focusStep) && focusChanged)
			focusChanged();
	}

	void resetNodeFocus()
	{
		const int oldNode = m_focusNode;
		const int oldStep = m_focusStep;
		if (m_focusStep == 0 && m_focusNode < 0)
			return;
		m_focusStep = 0;
		m_focusNode = -1;
		if (m_focusLayoutActive || m_savedLayoutValid)
			deactivateFocusLayout(true);
		update();
		if ((oldNode != m_focusNode || oldStep != m_focusStep) && focusChanged)
			focusChanged();
	}

	QPointF nodeWidgetPoint(int graphIndex) const
	{
		const NodeGeom *node = nodeForGraphIndex(graphIndex);
		return node ? node->rect.center() * m_scale + m_offset : QPointF();
	}

	QRectF nodeRect(int graphIndex) const
	{
		const NodeGeom *node = nodeForGraphIndex(graphIndex);
		return node ? node->rect : QRectF();
	}

	QPointF badgeWidgetPoint(int edgeIndex) const
	{
		const EdgeGeom *geom = edgeGeomFor(edgeIndex);
		if (geom && geom->numbered)
			return geom->labelRect.center() * m_scale + m_offset;
		return QPointF();
	}

	QPointF badgeCenter(int edgeIndex) const
	{
		const EdgeGeom *geom = edgeGeomFor(edgeIndex);
		return geom ? (geom->numbered ? geom->labelRect.center() : QPointF())
			: QPointF();
	}

	qreal badgeOwnLineDistance(int edgeIndex) const
	{
		const EdgeGeom *geom = edgeGeomFor(edgeIndex);
		if (!geom || !geom->numbered)
			return -1;
		return pathDistance(geom->path, geom->labelRect.center());
	}

	qreal badgeOtherLineClearance(int edgeIndex) const
	{
		const EdgeGeom *geom = edgeGeomFor(edgeIndex);
		if (!geom || !geom->numbered)
			return -1;
		qreal best = 1e9;
		for (const EdgeGeom &other : m_edges) {
			if (&other == geom)
				continue;
			best = std::min(best, pathDistance(other.path, geom->labelRect.center()));
		}
		return best;
	}

	void applyTheme(const QString &themeId)
	{
		m_themeId = themeId;
		m_colors = colorsFor(themeId);
		rebuild();
		update();
	}

	void setSelectedEdge(int index)
	{
		int target = -1;
		if (index >= 0) {
			const EdgeGeom *geom = edgeGeomFor(index);
			if (geom)
				target = geom->index;
		}
		if (m_selected == target)
			return;
		m_selected = target;
		update();
	}
	int selectedEdge() const { return m_selected; }
	QPoint legendOriginInView() const
	{
		const QFontMetricsF metrics(uiFont(10));
		return QPoint(12, qRound(height() - 10.0 - metrics.height()));
	}

	QSize minimumSizeHint() const override { return QSize(320, 220); }

protected:
	void paintEvent(QPaintEvent *) override
	{
		QPainter painter(this);
		painter.setRenderHint(QPainter::Antialiasing, true);
		painter.setRenderHint(QPainter::TextAntialiasing, true);
		painter.fillRect(rect(), m_colors.background);
		fitTransform();
		painter.save();
		painter.translate(m_offset);
		painter.scale(m_scale, m_scale);

		for (const GroupBox &box : m_groupBoxes) {
			QColor fill = m_colors.panel;
			fill.setAlpha(150);
			painter.setBrush(fill);
			painter.setPen(QPen(m_colors.border, 1.0));
			painter.drawRoundedRect(box.rect, 12, 12);
			painter.setFont(uiFont(12, true));
			painter.setPen(m_colors.muted);
			painter.drawText(QRectF(box.rect.left() + 14, box.rect.top() + 6,
				box.rect.width() - 28, 22), Qt::AlignLeft | Qt::AlignVCenter,
				box.title);
		}

		// 聚焦状态的光晕先画在连线之下，避免半透明光晕盖住指向/离开聚焦框的箭头。
		if (focusActive()) {
			for (const NodeGeom &node : m_nodes) {
				if (node.graphIndex != m_focusNode)
					continue;
				QColor color = moduleLineColorAt(m_focusNode);
				QColor halo = color;
				// 与节点框同心圆角：外扩 d 的圆角半径同步加 d，四角光晕才等宽无缝。
				constexpr qreal kNodeRadius = 16.0;
				halo.setAlpha(30);
				painter.setBrush(Qt::NoBrush);
				painter.setPen(QPen(halo, 18.0, Qt::SolidLine, Qt::RoundCap,
					Qt::RoundJoin));
				painter.drawRoundedRect(node.rect.adjusted(-5, -5, 5, 5),
					kNodeRadius + 5.0, kNodeRadius + 5.0);
				halo.setAlpha(52);
				painter.setPen(QPen(halo, 9.0, Qt::SolidLine, Qt::RoundCap,
					Qt::RoundJoin));
				painter.drawRoundedRect(node.rect.adjusted(-2.5, -2.5, 2.5, 2.5),
					kNodeRadius + 2.5, kNodeRadius + 2.5);
				break;
			}
		}

		const auto drawEdge = [&](const EdgeGeom &edge) {
			const bool active = !focusActive() || edgeActive(edge.index);
			const bool selected = edge.index == m_selected;
			painter.setOpacity(active ? 1.0 : 0.18);
			if (active && focusActive()) {
				QColor halo = edge.color;
				halo.setAlpha(34);
				drawArrowHalo(painter, edge.path, halo, 9.0);
			}
			if (selected) {
				QColor halo = edge.color;
				halo.setAlpha(48);
				drawArrowHalo(painter, edge.path, halo, 7.0);
			}
			const qreal width = active && focusActive() ? 2.2
				: (selected ? 2.8 : 1.7);
			drawArrow(painter, edge.path, edge.color, width);
			painter.setOpacity(1.0);
		};
		// 先画普通线，桥接线最后画，保证跨桥在竖线之上。
		for (const EdgeGeom &edge : m_edges) {
			if (!edge.drawOnTop)
				drawEdge(edge);
		}
		for (const EdgeGeom &edge : m_edges) {
			if (edge.drawOnTop)
				drawEdge(edge);
		}
		for (const EdgeGeom &edge : m_edges) {
			const bool active = !focusActive() || edgeActive(edge.index);
			painter.setOpacity(active ? 1.0 : 0.18);
			drawEdgeLabel(painter, edge);
			painter.setOpacity(1.0);
		}
		for (const NodeGeom &node : m_nodes) {
			painter.setOpacity(nodeKeep(node.graphIndex) ? 1.0 : 0.22);
			drawNode(painter, node);
			painter.setOpacity(1.0);
		}
		painter.restore();
		drawLegend(painter);
	}

	void resizeEvent(QResizeEvent *event) override
	{
		QWidget::resizeEvent(event);
		fitTransform();
	}

	void wheelEvent(QWheelEvent *event) override
	{
		const int dy = event->angleDelta().y();
		if (dy == 0) {
			QWidget::wheelEvent(event);
			return;
		}
		fitTransform();
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
		const QPointF cursor = event->position();
#else
		const QPointF cursor = event->posF();
#endif
		const QPointF logical = (cursor - m_offset) / m_scale;
		const qreal factor = std::pow(1.12, dy / 120.0);
		const qreal next = std::clamp(m_zoom * factor, 0.35, 3.0);
		if (qFuzzyCompare(next, m_zoom)) {
			event->accept();
			return;
		}
		m_zoom = next;
		m_scale = m_fitScale * m_zoom;
		m_offset = cursor - logical * m_scale;
		m_pan = m_offset - m_fitOffset;
		update();
		event->accept();
	}

	void handleLeftClick(const QPoint &pos)
	{
		fitTransform();
		const QPointF logical = (pos - m_offset) / m_scale;
		const int node = nodeAt(logical);
		if (node >= 0) {
			m_lastClickNode = node;
			advanceNodeFocus(node);
			return;
		}
		const int edge = edgeAt(logical);
		if (edge >= 0) {
			m_lastClickNode = -1;
			setSelectedEdge(edge);
			if (edgeActivated)
				edgeActivated(edge);
			return;
		}
		m_lastClickNode = -1;
		resetNodeFocus();
		setSelectedEdge(-1);
		if (edgeActivated)
			edgeActivated(-1);
	}

	void mouseMoveEvent(QMouseEvent *event) override
	{
		fitTransform();
		if (m_panning) {
			m_pan = m_panStart + (event->globalPos() - m_panStartGlobal);
			m_offset = m_fitOffset + m_pan;
			update();
			return;
		}
		if (m_leftPressed) {
			if (!m_leftDragging
				&& (event->globalPos() - m_leftPressGlobal).manhattanLength()
					> QApplication::startDragDistance()) {
				m_leftDragging = true;
				setCursor(Qt::ClosedHandCursor);
			}
			if (m_leftDragging) {
				m_pan = m_leftPressPan + (event->globalPos() - m_leftPressGlobal);
				m_offset = m_fitOffset + m_pan;
				update();
				return;
			}
		}
		const QPointF logical = (event->pos() - m_offset) / m_scale;
		const int node = nodeAt(logical);
		const int edge = edgeAt(logical);
		setCursor(node >= 0 || edge >= 0 ? Qt::PointingHandCursor
			: Qt::ArrowCursor);
		if (node >= 0) {
			setToolTip(QStringLiteral(
				"单击：聚焦状态（默认同时高亮进出线，再点切换 入线/出线/双向）；"
				"双击：跳转到分支行"));
		} else if (edge >= 0) {
			setToolTip(QStringLiteral("单击：高亮该条件；双击：跳转到赋值行"));
		} else {
			setToolTip(QStringLiteral("单击空白或 Esc：清除聚焦"));
		}
	}

	void mousePressEvent(QMouseEvent *event) override
	{
		if (event->button() == Qt::RightButton) {
			fitTransform();
			m_zoom = 1.0;
			m_pan = QPointF();
			fitTransform();
			update();
			event->accept();
			return;
		}
		if (event->button() == Qt::MiddleButton) {
			fitTransform();
			m_panning = true;
			m_panStartGlobal = event->globalPos();
			m_panStart = m_pan;
			setCursor(Qt::ClosedHandCursor);
			event->accept();
			return;
		}
		if (event->button() != Qt::LeftButton) {
			QWidget::mousePressEvent(event);
			return;
		}
		fitTransform();
		m_leftPressed = true;
		m_leftDragging = false;
		m_leftPressPos = event->pos();
		m_leftPressGlobal = event->globalPos();
		m_leftPressPan = m_pan;
		event->accept();
	}

	void mouseReleaseEvent(QMouseEvent *event) override
	{
		if (event->button() == Qt::MiddleButton && m_panning) {
			m_panning = false;
			setCursor(Qt::ArrowCursor);
			event->accept();
			return;
		}
		if (event->button() == Qt::RightButton) {
			event->accept();
			return;
		}
		if (event->button() == Qt::LeftButton && m_leftPressed) {
			const bool dragged = m_leftDragging;
			m_leftPressed = false;
			m_leftDragging = false;
			if (!dragged)
				handleLeftClick(m_leftPressPos);
			setCursor(Qt::ArrowCursor);
			event->accept();
			return;
		}
		QWidget::mouseReleaseEvent(event);
	}

	void mouseDoubleClickEvent(QMouseEvent *event) override
	{
		if (event->button() != Qt::LeftButton)
			return;
		fitTransform();
		const QPointF logical = (event->pos() - m_offset) / m_scale;
		int node = nodeAt(logical);
		if (node < 0 && m_lastClickNode >= 0 && m_focusNode == m_lastClickNode)
			node = m_lastClickNode;
		if (node >= 0) {
			focusNodeFromPanel(node);
			if (nodeDoubleClicked)
				nodeDoubleClicked(node);
			return;
		}
		const int edge = edgeAt(logical);
		if (edge >= 0) {
			m_lastClickNode = -1;
			setSelectedEdge(edge);
			if (edgeActivated)
				edgeActivated(edge);
			if (edgeDoubleClicked)
				edgeDoubleClicked(edge);
		}
	}

	void leaveEvent(QEvent *event) override
	{
		setCursor(Qt::ArrowCursor);
		QWidget::leaveEvent(event);
	}

private:
	struct GroupBox {
		QRectF rect;
		QString title;
	};

	struct NodeGeom {
		int graphIndex = -1;
		QRectF rect;
		int orderPos = -1;
		int column = -1;
		bool top = true;
	};

	struct EdgeGeom {
		int index = -1;
		QPainterPath path;
		QColor color;
		QRectF labelRect;
		QPointF labelPoint;
		QStringList lines;
		bool numbered = false;
		bool drawOnTop = false;
		int number = 0;
		QVector<int> members; ///< 同一 (from,to) 合并到这条线的原始边索引
	};

	struct EdgeGroup {
		int from = -1;
		int to = -1;
		QVector<int> members;
	};

	const EdgeGeom *edgeGeomFor(int edgeIndex) const
	{
		for (const EdgeGeom &edge : m_edges) {
			if (edge.index == edgeIndex || edge.members.contains(edgeIndex))
				return &edge;
		}
		return nullptr;
	}

	QVector<EdgeGroup> visualEdgeGroups() const
	{
		QVector<EdgeGroup> groups;
		QHash<QPair<int, int>, int> position;
		const int nodeCount = int(m_graph.nodes.size());
		for (int i = 0; i < m_graph.edges.size(); ++i) {
			const hdl::StateEdge &edge = m_graph.edges.at(i);
			if (edge.from < 0 || edge.from >= nodeCount || edge.to < 0
				|| edge.to >= nodeCount || edge.from == edge.to)
				continue;
			const QPair<int, int> key(edge.from, edge.to);
			const auto it = position.constFind(key);
			if (it == position.constEnd()) {
				EdgeGroup group;
				group.from = edge.from;
				group.to = edge.to;
				group.members.append(i);
				position.insert(key, groups.size());
				groups.append(group);
			} else {
				groups[it.value()].members.append(i);
			}
		}
		return groups;
	}

	QString groupConditionText(const EdgeGroup &group) const
	{
		if (group.members.size() == 1) {
			const QString condition = m_graph.edges.at(group.members.first())
				.condition.trimmed();
			return condition.isEmpty() ? QStringLiteral("—") : condition;
		}
		return QStringLiteral("%1 条条件").arg(group.members.size());
	}

	bool groupNumbered(const EdgeGroup &group) const
	{
		if (m_conditionMode == StateGraphView::Indexed)
			return true;
		if (m_conditionMode == StateGraphView::FullConditions)
			return false;
		if (group.members.size() > 1)
			return true;
		const QString condition = m_graph.edges.at(group.members.first())
			.condition.trimmed();
		const bool fits = !condition.isEmpty()
			&& QFontMetricsF(uiFont(11)).horizontalAdvance(condition)
				<= kSmartMaxWidth;
		return !fits;
	}

	bool focusActive() const
	{
		return m_focusStep > 0 && m_focusNode >= 0;
	}

	bool edgeIncoming(int edgeIndex) const
	{
		return m_focusNode >= 0 && edgeIndex >= 0
			&& edgeIndex < m_graph.edges.size()
			&& m_graph.edges.at(edgeIndex).to == m_focusNode;
	}

	bool edgeOutgoing(int edgeIndex) const
	{
		return m_focusNode >= 0 && edgeIndex >= 0
			&& edgeIndex < m_graph.edges.size()
			&& m_graph.edges.at(edgeIndex).from == m_focusNode;
	}

	bool edgeActive(int edgeIndex) const
	{
		if (!focusActive())
			return true;
		const bool incoming = edgeIncoming(edgeIndex);
		const bool outgoing = edgeOutgoing(edgeIndex);
		if (m_focusStep == 1)
			return incoming;
		if (m_focusStep == 2)
			return outgoing;
		return incoming || outgoing;
	}

	bool nodeKeep(int node) const
	{
		if (!focusActive() || node < 0)
			return true;
		if (node == m_focusNode)
			return true;
		for (int i = 0; i < m_graph.edges.size(); ++i) {
			if (!edgeActive(i))
				continue;
			const hdl::StateEdge &edge = m_graph.edges.at(i);
			if (edge.from == node || edge.to == node)
				return true;
		}
		return false;
	}

	void rebuild()
	{
		m_nodes.clear();
		m_edges.clear();
		m_groupBoxes.clear();
		m_loopActive = false;
		m_sccActive = false;
		m_simpleCrossings = 0;
		m_simpleBridges = 0;
		m_simpleOverlaps = 0;
		m_bounds = QRectF();
		m_legendTop = 0;
		clearFocusLayoutSnapshot();
		m_zoom = 1.0;
		m_pan = QPointF();
		if (m_graph.nodes.isEmpty())
			return;
		bool built = false;
		if (m_layoutMode == StateGraphView::SccLayout)
			built = buildSccLayout();
		else if (m_layoutMode == StateGraphView::LoopLayout) {
			built = buildLoopLayout();
			if (!built) {
				m_nodes.clear();
				m_edges.clear();
				m_groupBoxes.clear();
				built = buildRingLayout();
			}
		}
		if (!built) {
			m_nodes.clear();
			m_edges.clear();
			m_groupBoxes.clear();
			rebuildSimple();
		}
		if (m_focusRelayout && focusActive()) {
			saveFullLayoutSnapshot();
			if (buildFocusLayoutGeometry())
				m_focusLayoutActive = true;
			else
				restoreFullLayoutSnapshot(false);
		}
		fitTransform();
	}

	qreal stateBoxWidth(int graphIndex) const
	{
		const hdl::StateNode &node = m_graph.nodes.at(graphIndex);
		const QFont nameFont = uiFont(15, true);
		const QFont valueFont = uiFont(12);
		const QFont smallFont = uiFont(10);
		const QFontMetricsF nameMetrics(nameFont);
		const QFontMetricsF valueMetrics(valueFont);
		const QFontMetricsF smallMetrics(smallFont);
		qreal width = std::max<qreal>(80.0,
			nameMetrics.horizontalAdvance(node.name) + 28.0);
		if (m_showValues && !node.value.isEmpty())
			width += valueMetrics.horizontalAdvance(node.value) + 6.0;
		if (!node.tag.isEmpty())
			width += smallMetrics.horizontalAdvance(node.tag) + 12.0;
		return std::min<qreal>(320.0, width);
	}

	void rebuildSimple()
	{
		m_nodes.clear();
		m_edges.clear();
		const int count = int(m_graph.nodes.size());
		if (count <= 0)
			return;
		QVector<int> order;
		QSet<int> used;
		int cur = 0;
		for (int i = 0; i < count; ++i) {
			bool incoming = false;
			for (const hdl::StateEdge &edge : m_graph.edges) {
				if (edge.to == i) {
					incoming = true;
					break;
				}
			}
			if (!incoming) {
				cur = i;
				break;
			}
		}
		while (order.size() < count) {
			if (!used.contains(cur)) {
				order << cur;
				used << cur;
			}
			int next = -1;
			for (const hdl::StateEdge &edge : m_graph.edges) {
				if (edge.from == cur && !used.contains(edge.to)) {
					next = edge.to;
					break;
				}
			}
			if (next < 0) {
				for (int i = 0; i < count; ++i) {
					if (!used.contains(i)) {
						next = i;
						break;
					}
				}
			}
			if (next < 0)
				break;
			cur = next;
		}
		QVector<int> orderPos(count, -1);
		for (int i = 0; i < order.size(); ++i)
			orderPos[order.at(i)] = i;
		const int topCount = std::max(1, (count + 1) / 2);
		const qreal bottomY = kTopY + kRowGap;

		QVector<qreal> widths(count, 120.0);
		qreal maxWidth = 120.0;
		for (int i = 0; i < count; ++i) {
			widths[i] = stateBoxWidth(i);
			maxWidth = std::max(maxWidth, widths.at(i));
		}
		const qreal pitch = maxWidth + kStateBoxGap;
		auto columnX = [&](int column) {
			return kLeft + maxWidth / 2.0 + column * pitch;
		};

		QVector<int> topColumnOf(count, -1);
		for (int pos = 0; pos < topCount; ++pos)
			topColumnOf[order.at(pos)] = pos;

		QVector<int> bottomRing;
		for (int pos = topCount; pos < order.size(); ++pos)
			bottomRing.append(order.at(pos));
		QVector<int> bottomVisual;
		for (int i = int(bottomRing.size()) - 1; i >= 0; --i)
			bottomVisual.append(bottomRing.at(i));

		const auto topNeighborColumns = [&](int node) {
			QVector<QPair<int, int>> candidates;
			for (const hdl::StateEdge &edge : m_graph.edges) {
				int other = -1;
				if (edge.from == node)
					other = edge.to;
				else if (edge.to == node)
					other = edge.from;
				else
					continue;
				const int column = topColumnOf.value(other, -1);
				if (column < 0)
					continue;
				const int nodePos = orderPos.value(node, 0);
				const int otherPos = orderPos.value(other, 0);
				const bool ring = std::abs(nodePos - otherPos) == 1
					|| (nodePos == 0 && otherPos == count - 1)
					|| (otherPos == 0 && nodePos == count - 1);
				candidates.append(qMakePair(ring ? 0 : 1, column));
			}
			std::sort(candidates.begin(), candidates.end(),
				[](const QPair<int, int> &a, const QPair<int, int> &b) {
					if (a.first != b.first)
						return a.first < b.first;
					return a.second < b.second;
				});
			QVector<int> columns;
			for (const QPair<int, int> &candidate : candidates) {
				if (!columns.contains(candidate.second))
					columns.append(candidate.second);
			}
			return columns;
		};

		QSet<int> usedColumns;
		QVector<QPair<int, int>> assigned;
		for (int node : bottomVisual) {
			int chosen = -1;
			for (int column : topNeighborColumns(node)) {
				if (!usedColumns.contains(column)) {
					chosen = column;
					break;
				}
			}
			if (chosen < 0) {
				for (int column = 0; column < topCount; ++column) {
					if (!usedColumns.contains(column)) {
						chosen = column;
						break;
					}
				}
			}
			if (chosen < 0)
				chosen = 0;
			usedColumns.insert(chosen);
			assigned.append(qMakePair(chosen, node));
		}
		std::sort(assigned.begin(), assigned.end(),
			[](const QPair<int, int> &a, const QPair<int, int> &b) {
				return a.first < b.first;
			});

		for (int pos = 0; pos < topCount; ++pos) {
			const int nodeIndex = order.at(pos);
			NodeGeom node;
			node.graphIndex = nodeIndex;
			node.orderPos = pos;
			node.column = pos;
			node.top = true;
			node.rect = QRectF(columnX(pos) - widths.at(nodeIndex) / 2.0,
				kTopY, widths.at(nodeIndex), kStateBoxHeight);
			m_nodes.append(node);
		}
		for (const QPair<int, int> &item : assigned) {
			const int nodeIndex = item.second;
			NodeGeom node;
			node.graphIndex = nodeIndex;
			node.orderPos = orderPos.value(nodeIndex, -1);
			node.column = item.first;
			node.top = false;
			node.rect = QRectF(columnX(item.first) - widths.at(nodeIndex) / 2.0,
				bottomY, widths.at(nodeIndex), kStateBoxHeight);
			m_nodes.append(node);
		}

		const QVector<EdgeGroup> groups = visualEdgeGroups();
		QMap<QPair<int, int>, QVector<int>> pairEdges;
		for (int i = 0; i < groups.size(); ++i) {
			const EdgeGroup &group = groups.at(i);
			const QPair<int, int> key(qMin(group.from, group.to),
				qMax(group.from, group.to));
			pairEdges[key].append(i);
		}
		const auto laneOffset = [&](int groupIndex) {
			const EdgeGroup &group = groups.at(groupIndex);
			const QPair<int, int> key(qMin(group.from, group.to),
				qMax(group.from, group.to));
			const QVector<int> list = pairEdges.value(key);
			const int n = int(list.size());
			if (n <= 1)
				return 0.0;
			const int pos = int(list.indexOf(groupIndex));
			return (pos - (n - 1) / 2.0) * 20.0;
		};

		const int edgeCount = int(groups.size());
		enum RouteKind {
			InvalidRoute = 0,
			SameRowDirect,
			SameRowLongTop,
			SameRowLongBottom,
			CrossDirect,
			CrossBent,
		};
		QVector<int> routeKind(edgeCount, InvalidRoute);
		QVector<const NodeGeom *> routeFrom(edgeCount, nullptr);
		QVector<const NodeGeom *> routeTo(edgeCount, nullptr);
		QVector<QColor> edgeColors(edgeCount);
		for (int i = 0; i < edgeCount; ++i) {
			const EdgeGroup &group = groups.at(i);
			const NodeGeom *fromNode = nodeForGraphIndex(group.from);
			const NodeGeom *toNode = nodeForGraphIndex(group.to);
			if (!fromNode || !toNode)
				continue;
			routeFrom[i] = fromNode;
			routeTo[i] = toNode;
			edgeColors[i] = moduleLineColorAt(group.from);
			if (fromNode->top == toNode->top) {
				const int c1 = fromNode->column;
				const int c2 = toNode->column;
				if (c1 == c2)
					continue;
				bool intermediate = false;
				for (const NodeGeom &node : m_nodes) {
					if (node.top == fromNode->top
						&& node.column > qMin(c1, c2)
						&& node.column < qMax(c1, c2)) {
						intermediate = true;
						break;
					}
				}
				if (std::abs(c1 - c2) == 1 || !intermediate)
					routeKind[i] = SameRowDirect;
				else
					routeKind[i] = fromNode->top ? SameRowLongTop : SameRowLongBottom;
			} else if (fromNode->column == toNode->column) {
				routeKind[i] = CrossDirect;
			} else {
				routeKind[i] = CrossBent;
			}
		}

		// 竖直线/折线在节点上下边的落点：同一条边聚集多个端点时分散端口，避免竖段重叠。
		struct EndpointRef {
			int edgeIndex = -1;
			bool atFrom = false;
		};
		QHash<int, QVector<EndpointRef>> sidePorts;
		const auto addSidePort = [&](int edgeIndex, bool atFrom,
			const NodeGeom *node, int side) {
			EndpointRef ref;
			ref.edgeIndex = edgeIndex;
			ref.atFrom = atFrom;
			sidePorts[node->graphIndex * 2 + side].append(ref);
		};
		for (int i = 0; i < edgeCount; ++i) {
			const NodeGeom *fromNode = routeFrom.at(i);
			const NodeGeom *toNode = routeTo.at(i);
			switch (routeKind.at(i)) {
			case SameRowLongTop:
				addSidePort(i, true, fromNode, 0);
				addSidePort(i, false, toNode, 0);
				break;
			case SameRowLongBottom:
				addSidePort(i, true, fromNode, 1);
				addSidePort(i, false, toNode, 1);
				break;
			case CrossBent:
			case CrossDirect:
				addSidePort(i, true, fromNode, fromNode->top ? 1 : 0);
				addSidePort(i, false, toNode, toNode->top ? 1 : 0);
				break;
			default:
				break;
			}
		}
		QVector<qreal> portX(edgeCount * 2, 0.0);
		for (auto it = sidePorts.begin(); it != sidePorts.end(); ++it) {
			QVector<EndpointRef> list = it.value();
			const int graphIndex = it.key() / 2;
			const NodeGeom *node = nodeForGraphIndex(graphIndex);
			if (!node)
				continue;
			std::sort(list.begin(), list.end(),
				[&](const EndpointRef &a, const EndpointRef &b) {
					const NodeGeom *otherA = a.atFrom
						? routeTo.at(a.edgeIndex) : routeFrom.at(a.edgeIndex);
					const NodeGeom *otherB = b.atFrom
						? routeTo.at(b.edgeIndex) : routeFrom.at(b.edgeIndex);
					const qreal ax = otherA ? otherA->rect.center().x() : 0.0;
					const qreal bx = otherB ? otherB->rect.center().x() : 0.0;
					if (!qFuzzyCompare(ax + 1.0, bx + 1.0))
						return ax < bx;
					if (a.edgeIndex != b.edgeIndex)
						return a.edgeIndex < b.edgeIndex;
					return a.atFrom && !b.atFrom;
				});
			const int count = int(list.size());
			const qreal usable = std::max<qreal>(12.0, node->rect.width() - 30.0);
			for (int rank = 0; rank < count; ++rank) {
				const EndpointRef &ref = list.at(rank);
				const qreal offset = count == 1 ? 0.0
					: -usable / 2.0 + usable * rank / qreal(count - 1);
				portX[ref.edgeIndex * 2 + (ref.atFrom ? 0 : 1)] =
					node->rect.center().x() + offset;
			}
		}

		QVector<qreal> laneY(edgeCount, 0.0);
		QVector<int> trackFor(edgeCount, -1);
		const auto assignTracks = [&](const QVector<int> &list) {
			QVector<int> order = list;
			std::sort(order.begin(), order.end(), [&](int a, int b) {
				const qreal aLeft = std::min(portX.at(a * 2), portX.at(a * 2 + 1));
				const qreal bLeft = std::min(portX.at(b * 2), portX.at(b * 2 + 1));
				if (!qFuzzyCompare(aLeft + 1.0, bLeft + 1.0))
					return aLeft < bLeft;
				const qreal aRight = std::max(portX.at(a * 2), portX.at(a * 2 + 1));
				const qreal bRight = std::max(portX.at(b * 2), portX.at(b * 2 + 1));
				if (!qFuzzyCompare(aRight + 1.0, bRight + 1.0))
					return aRight < bRight;
				return a < b;
			});
			QVector<qreal> ends;
			for (int edgeIndex : order) {
				const qreal left = std::min(portX.at(edgeIndex * 2),
					portX.at(edgeIndex * 2 + 1));
				const qreal right = std::max(portX.at(edgeIndex * 2),
					portX.at(edgeIndex * 2 + 1));
				int chosen = -1;
				for (int track = 0; track < ends.size(); ++track) {
					if (left > ends.at(track) + 12.0) {
						chosen = track;
						break;
					}
				}
				if (chosen < 0) {
					chosen = int(ends.size());
					ends.append(right);
				} else {
					ends[chosen] = right;
				}
				trackFor[edgeIndex] = chosen;
			}
			return int(ends.size());
		};
		QVector<int> longTopEdges;
		QVector<int> longBottomEdges;
		QVector<int> crossBentEdges;
		for (int i = 0; i < edgeCount; ++i) {
			if (routeKind.at(i) == SameRowLongTop)
				longTopEdges.append(i);
			else if (routeKind.at(i) == SameRowLongBottom)
				longBottomEdges.append(i);
			else if (routeKind.at(i) == CrossBent)
				crossBentEdges.append(i);
		}
		if (!longTopEdges.isEmpty()) {
			assignTracks(longTopEdges);
			for (int edgeIndex : longTopEdges)
				laneY[edgeIndex] = kTopY - 32.0 - trackFor.at(edgeIndex) * 18.0;
		}
		if (!longBottomEdges.isEmpty()) {
			assignTracks(longBottomEdges);
			for (int edgeIndex : longBottomEdges)
				laneY[edgeIndex] = bottomY + kStateBoxHeight + 32.0
					+ trackFor.at(edgeIndex) * 18.0;
		}
		if (!crossBentEdges.isEmpty()) {
			const int tracks = assignTracks(crossBentEdges);
			const qreal topEdge = kTopY + kStateBoxHeight;
			const qreal bottomEdge = bottomY;
			const qreal center = (topEdge + bottomEdge) / 2.0;
			const qreal usable = std::max<qreal>(1.0, bottomEdge - topEdge - 48.0);
			qreal spacing = tracks <= 1 ? 0.0
				: std::min<qreal>(18.0, usable / (tracks - 1));
			for (int edgeIndex : crossBentEdges)
				laneY[edgeIndex] = center + (trackFor.at(edgeIndex) - (tracks - 1) / 2.0)
					* spacing;
		}

		QVector<QVector<QPointF>> ways(edgeCount);
		QVector<QVector<QPointF>> bridges(edgeCount);
		for (int i = 0; i < edgeCount; ++i) {
			const NodeGeom *fromNode = routeFrom.at(i);
			const NodeGeom *toNode = routeTo.at(i);
			if (!fromNode || !toNode)
				continue;
			QVector<QPointF> points;
			switch (routeKind.at(i)) {
			case SameRowDirect: {
				const bool topRow = fromNode->top;
				const int c1 = fromNode->column;
				const int c2 = toNode->column;
				const qreal rowCenter = (topRow ? kTopY : bottomY)
					+ kStateBoxHeight / 2.0 + laneOffset(i);
				QPointF start;
				QPointF end;
				if (c2 > c1) {
					start = QPointF(fromNode->rect.right(), rowCenter);
					end = QPointF(toNode->rect.left(), rowCenter);
				} else {
					start = QPointF(fromNode->rect.left(), rowCenter);
					end = QPointF(toNode->rect.right(), rowCenter);
				}
				points << start << end;
				break;
			}
			case SameRowLongTop:
			case SameRowLongBottom: {
				const bool topRow = routeKind.at(i) == SameRowLongTop;
				const qreal y = laneY.at(i);
				const qreal startX = portX.at(i * 2);
				const qreal endX = portX.at(i * 2 + 1);
				const QPointF start(startX, topRow ? fromNode->rect.top()
					: fromNode->rect.bottom());
				const QPointF end(endX, topRow ? toNode->rect.top()
					: toNode->rect.bottom());
				points << start << QPointF(startX, y) << QPointF(endX, y) << end;
				break;
			}
			case CrossDirect: {
				const QPointF start(portX.at(i * 2),
					fromNode->top ? fromNode->rect.bottom() : fromNode->rect.top());
				const QPointF end(portX.at(i * 2 + 1),
					toNode->top ? toNode->rect.bottom() : toNode->rect.top());
				points << start << end;
				break;
			}
			case CrossBent: {
				const qreal y = laneY.at(i);
				const QPointF start(portX.at(i * 2),
					fromNode->top ? fromNode->rect.bottom() : fromNode->rect.top());
				const QPointF end(portX.at(i * 2 + 1),
					toNode->top ? toNode->rect.bottom() : toNode->rect.top());
				points << start << QPointF(start.x(), y)
					<< QPointF(end.x(), y) << end;
				break;
			}
			default:
				break;
			}
			ways[i] = points;
		}

		QVector<QPointF> labelAnchors(edgeCount);
		for (int i = 0; i < edgeCount; ++i) {
			const QVector<QPointF> &points = ways.at(i);
			qreal longest = -1.0;
			for (int k = 0; k + 1 < points.size(); ++k) {
				const qreal length = QLineF(points.at(k), points.at(k + 1)).length();
				if (length > longest) {
					longest = length;
					labelAnchors[i] = (points.at(k) + points.at(k + 1)) / 2.0;
				}
			}
		}

		const auto sharesNodes = [&](int first, int second) {
			const EdgeGroup &a = groups.at(first);
			const EdgeGroup &b = groups.at(second);
			return a.from == b.from || a.from == b.to || a.to == b.from
				|| a.to == b.to;
		};
		for (int i = 0; i < edgeCount; ++i) {
			for (int j = i + 1; j < edgeCount; ++j) {
				if (sharesNodes(i, j))
					continue;
				for (int a = 0; a + 1 < ways.at(i).size(); ++a) {
					const QPointF p1 = ways.at(i).at(a);
					const QPointF p2 = ways.at(i).at(a + 1);
					const bool horizontal = std::abs(p1.y() - p2.y()) < 0.01;
					const bool vertical = std::abs(p1.x() - p2.x()) < 0.01;
					for (int b = 0; b + 1 < ways.at(j).size(); ++b) {
						const QPointF q1 = ways.at(j).at(b);
						const QPointF q2 = ways.at(j).at(b + 1);
						const bool otherHorizontal = std::abs(q1.y() - q2.y()) < 0.01;
						const bool otherVertical = std::abs(q1.x() - q2.x()) < 0.01;
						if (horizontal && otherVertical) {
							const qreal x = q1.x();
							const qreal y = p1.y();
							if (x > qMin(p1.x(), p2.x()) + 0.5
								&& x < qMax(p1.x(), p2.x()) - 0.5
								&& y > qMin(q1.y(), q2.y()) + 0.5
								&& y < qMax(q1.y(), q2.y()) - 0.5) {
								bridges[i].append(QPointF(x, y));
							}
						} else if (vertical && otherHorizontal) {
							const qreal x = p1.x();
							const qreal y = q1.y();
							if (y > qMin(p1.y(), p2.y()) + 0.5
								&& y < qMax(p1.y(), p2.y()) - 0.5
								&& x > qMin(q1.x(), q2.x()) + 0.5
								&& x < qMax(q1.x(), q2.x()) - 0.5) {
								bridges[j].append(QPointF(x, y));
							}
						}
					}
				}
			}
		}

		m_simpleBridges = 0;
		for (int i = 0; i < edgeCount; ++i)
			m_simpleBridges += int(bridges.at(i).size());

		m_simpleOverlaps = 0;
		for (int i = 0; i < edgeCount; ++i) {
			for (int j = i + 1; j < edgeCount; ++j) {
				bool overlapped = false;
				for (int a = 0; a + 1 < ways.at(i).size() && !overlapped; ++a) {
					const QPointF p1 = ways.at(i).at(a);
					const QPointF p2 = ways.at(i).at(a + 1);
					const bool h1 = std::abs(p1.y() - p2.y()) < 0.01;
					const bool v1 = std::abs(p1.x() - p2.x()) < 0.01;
					if (!h1 && !v1)
						continue;
					for (int b = 0; b + 1 < ways.at(j).size(); ++b) {
						const QPointF q1 = ways.at(j).at(b);
						const QPointF q2 = ways.at(j).at(b + 1);
						const bool h2 = std::abs(q1.y() - q2.y()) < 0.01;
						const bool v2 = std::abs(q1.x() - q2.x()) < 0.01;
						if (h1 && h2 && std::abs(p1.y() - q1.y()) < 0.5) {
							const qreal overlap = std::min(std::max(p1.x(), p2.x()),
								std::max(q1.x(), q2.x()))
								- std::max(std::min(p1.x(), p2.x()),
									std::min(q1.x(), q2.x()));
							if (overlap > 0.5)
								overlapped = true;
						} else if (v1 && v2 && std::abs(p1.x() - q1.x()) < 0.5) {
							const qreal overlap = std::min(std::max(p1.y(), p2.y()),
								std::max(q1.y(), q2.y()))
								- std::max(std::min(p1.y(), p2.y()),
									std::min(q1.y(), q2.y()));
							if (overlap > 0.5)
								overlapped = true;
						}
						if (overlapped)
							break;
					}
				}
				if (overlapped)
					++m_simpleOverlaps;
			}
		}

		constexpr qreal bridgeHalfWidth = 14.0;
		constexpr qreal bridgeHeight = 9.0;
		constexpr qreal cornerRadius = 8.0;
		const auto buildPath = [&](int edgeIndex) {
			QPainterPath path;
			const QVector<QPointF> &base = ways.at(edgeIndex);
			if (base.size() < 2)
				return path;
			QVector<QPointF> part;
			part.append(base.first());
			const auto flushPart = [&]() {
				if (part.size() >= 2)
					appendRoundedPolyline(path, part, cornerRadius);
				part.clear();
			};
			for (int k = 0; k + 1 < base.size(); ++k) {
				const QPointF a = base.at(k);
				const QPointF b = base.at(k + 1);
				const bool horizontal = std::abs(a.y() - b.y()) < 0.01;
				if (horizontal) {
					QVector<QPair<qreal, QPointF>> marks;
					for (const QPointF &point : bridges.at(edgeIndex)) {
						if (std::abs(point.y() - a.y()) < 0.01
							&& point.x() >= qMin(a.x(), b.x())
							&& point.x() <= qMax(a.x(), b.x())) {
							marks.append(qMakePair(QLineF(a, point).length(), point));
						}
					}
					std::sort(marks.begin(), marks.end(),
						[](const QPair<qreal, QPointF> &x,
							const QPair<qreal, QPointF> &y) {
							return x.first < y.first;
						});
					const qreal direction = b.x() > a.x() ? 1.0 : -1.0;
					for (const QPair<qreal, QPointF> &mark : marks) {
						const QPointF point = mark.second;
						const QPointF start(point.x() - direction * bridgeHalfWidth,
							point.y());
						const QPointF end(point.x() + direction * bridgeHalfWidth,
							point.y());
						if (start.x() < qMin(a.x(), b.x())
							|| start.x() > qMax(a.x(), b.x())
							|| end.x() < qMin(a.x(), b.x())
							|| end.x() > qMax(a.x(), b.x())) {
							continue;
						}
						part.append(start);
						flushPart();
						path.moveTo(start);
						path.quadTo(QPointF(point.x(),
							point.y() - bridgeHeight * 2.0), end);
						part.append(end);
					}
				}
				part.append(b);
			}
			flushPart();
			return path;
		};


		QRectF bounds;
		for (const NodeGeom &node : m_nodes)
			bounds = bounds.isNull() ? node.rect : bounds.united(node.rect);
		QVector<int> geomGroupIndex;
		for (int i = 0; i < edgeCount; ++i) {
			if (ways.at(i).size() < 2)
				continue;
			const EdgeGroup &group = groups.at(i);
			EdgeGeom geom;
			geom.index = group.members.first();
			geom.members = group.members;
			geom.path = buildPath(i);
			geom.color = edgeColors.at(i);
			geom.number = geom.index + 1;
			geom.drawOnTop = !bridges.at(i).isEmpty();
			m_edges.append(geom);
			geomGroupIndex.append(i);
			bounds = bounds.united(geom.path.controlPointRect());
		}

		QVector<QRectF> occupied;
		for (const NodeGeom &node : m_nodes)
			occupied << node.rect.adjusted(-5, -5, 5, 5);
		for (int i = 0; i < edgeCount; ++i) {
			for (const QPointF &point : bridges.at(i))
				occupied << QRectF(point.x() - 18, point.y() - 18, 36, 36);
		}
		QVector<QVector<QPointF>> simpleSamples(m_edges.size());
		for (int pos = 0; pos < m_edges.size(); ++pos) {
			QVector<QPointF> points;
			points.reserve(17);
			for (int s = 0; s <= 16; ++s)
				points.append(m_edges.at(pos).path.pointAtPercent(s / 16.0));
			simpleSamples[pos] = points;
		}
		for (int geomPos = 0; geomPos < m_edges.size(); ++geomPos) {
			EdgeGeom &geom = m_edges[geomPos];
			const int groupIndex = geomGroupIndex.at(geomPos);
			const EdgeGroup &group = groups.at(groupIndex);
			const NodeGeom *fromNode = nodeForGraphIndex(group.from);
			const NodeGeom *toNode = nodeForGraphIndex(group.to);
			if (!fromNode || !toNode)
				continue;
			const int fromPos = fromNode->orderPos;
			const int toPos = toNode->orderPos;
			const QString condition = groupConditionText(group);
			QFont labelFont = uiFont(11);
			const bool numbered = groupNumbered(group);
			geom.numbered = numbered;
			QVector<QRectF> candidates;
			const bool sameRowAdjacent = fromNode->top == toNode->top
				&& toPos == fromPos + 1;
			if (numbered) {
				const qreal radius = 9.5;
				const auto addPoint = [&](const QPointF &point) {
					candidates << QRectF(point.x() - radius, point.y() - radius,
						radius * 2, radius * 2);
				};
				if (!labelAnchors.at(groupIndex).isNull())
					addPoint(labelAnchors.at(groupIndex));
				if (sameRowAdjacent)
					addPoint(geom.path.pointAtPercent(0.5));
				for (qreal t : {0.38, 0.62, 0.28, 0.72})
					addPoint(geom.path.pointAtPercent(t));
				geom.lines = QStringList{QString::number(geom.number)};
			} else {
				geom.lines = wrapText(condition, labelFont, 210);
				QFontMetricsF metrics(labelFont);
				qreal width = 0;
				for (const QString &line : geom.lines)
					width = std::max(width, metrics.horizontalAdvance(line));
				const qreal height = geom.lines.size() * metrics.height() + 6;
				const auto addCenter = [&](const QPointF &center) {
					candidates << QRectF(center.x() - width / 2 - 6,
						center.y() - height / 2, width + 12, height);
				};
				if (sameRowAdjacent) {
					const qreal midX = (fromNode->rect.center().x()
						+ toNode->rect.center().x()) / 2;
					addCenter(QPointF(midX, fromNode->top
						? fromNode->rect.top() - height / 2 - 8
						: fromNode->rect.bottom() + height / 2 + 8));
				}
				for (qreal t : {0.5, 0.38, 0.62, 0.28, 0.72})
					addCenter(geom.path.pointAtPercent(t));
			}
			bool placedOnPath = false;
			if (numbered) {
				constexpr qreal radius = 9.5;
				QPointF bestPoint;
				QRectF bestRect;
				qreal bestScore = -1e9;
				for (int step = 2; step <= 30; ++step) {
					const qreal percent = step / 32.0;
					const QPointF point = geom.path.pointAtPercent(percent);
					const QRectF rect(point.x() - radius, point.y() - radius,
						radius * 2, radius * 2);
					bool blocked = false;
					for (const QRectF &obstacle : occupied) {
						if (rect.intersects(obstacle)) {
							blocked = true;
							break;
						}
					}
					if (blocked)
						continue;
					qreal clearance = 1e9;
					for (int otherPos = 0; otherPos < simpleSamples.size();
						++otherPos) {
						if (otherPos == geomPos)
							continue;
						const QVector<QPointF> &points =
							simpleSamples.at(otherPos);
						for (int k = 0; k + 1 < points.size(); ++k) {
							clearance = std::min(clearance,
								distanceToSegment(point, points.at(k),
									points.at(k + 1)));
						}
						if (clearance <= 0.01)
							break;
					}
					const qreal score = std::min<qreal>(clearance, 24.0) * 10.0
						- std::abs(percent - 0.5) * 4.0;
					if (!placedOnPath || score > bestScore) {
						placedOnPath = true;
						bestScore = score;
						bestPoint = point;
						bestRect = rect;
					}
				}
				if (placedOnPath) {
					geom.labelRect = bestRect;
					geom.labelPoint = bestPoint;
				}
			}
			if (!placedOnPath) {
				geom.labelRect = freeLabelRect(candidates, occupied);
				geom.labelPoint = geom.labelRect.center();
			}
			occupied << geom.labelRect.adjusted(-3, -3, 3, 3);
			bounds = bounds.united(geom.labelRect);
			bounds = bounds.united(geom.path.controlPointRect());
		}

		bounds = bounds.adjusted(-24, -24, 24, 24);
		m_legendTop = bounds.bottom() + 22;
		bounds.setBottom(m_legendTop + 22);
		m_bounds = withLegendHintWidth(bounds);
		m_simpleCrossings = 0;
	}

	bool buildLoopLayout()
	{
		struct Cycle {
			QVector<int> nodes;
			QVector<int> edges;
		};

		const int nodeCount = int(m_graph.nodes.size());
		const QVector<EdgeGroup> groups = visualEdgeGroups();
		const int edgeCount = int(groups.size());
		if (nodeCount < 4 || edgeCount < 4 || nodeCount > 100 || edgeCount > 300)
			return false;

		QVector<QVector<QPair<int, int>>> adjacency(nodeCount);
		for (int i = 0; i < edgeCount; ++i) {
			const EdgeGroup &group = groups.at(i);
			if (group.from >= 0 && group.from < nodeCount && group.to >= 0
				&& group.to < nodeCount && group.from != group.to) {
				adjacency[group.from].append(qMakePair(group.to, i));
			}
		}

		QVector<Cycle> cycles;
		constexpr int kMaxCycles = 200;
		constexpr int kMaxDfsSteps = 200000;
		int dfsSteps = 0;
		bool aborted = false;
		std::function<void(int, int, QVector<int> &, QVector<int> &, QVector<bool> &)> dfs;
		dfs = [&](int start, int current, QVector<int> &nodes, QVector<int> &edges,
			QVector<bool> &onPath) {
			if (aborted || cycles.size() >= kMaxCycles)
				return;
			if (++dfsSteps > kMaxDfsSteps) {
				aborted = true;
				return;
			}
			for (const QPair<int, int> &nextInfo : adjacency.at(current)) {
				const int next = nextInfo.first;
				const int edgeIndex = nextInfo.second;
				if (next == start) {
					if (edges.size() >= 2) {
						Cycle cycle;
						cycle.nodes = nodes;
						cycle.edges = edges;
						cycle.edges.append(edgeIndex);
						cycles.append(cycle);
					}
					continue;
				}
				if (next < start || onPath.at(next) || nodes.size() >= nodeCount)
					continue;
				onPath[next] = true;
				nodes.append(next);
				edges.append(edgeIndex);
				dfs(start, next, nodes, edges, onPath);
				edges.removeLast();
				nodes.removeLast();
				onPath[next] = false;
			}
		};
		for (int start = 0; start < nodeCount && cycles.size() < kMaxCycles; ++start) {
			QVector<int> nodes;
			nodes.append(start);
			QVector<int> edges;
			QVector<bool> onPath(nodeCount, false);
			onPath[start] = true;
			dfs(start, start, nodes, edges, onPath);
		}
		if (aborted)
			return false;

		int bestA = -1;
		int bestB = -1;
		int bestShared = -1;
		int bestScore = -1;
		for (int i = 0; i < cycles.size(); ++i) {
			const Cycle &a = cycles.at(i);
			if (a.edges.size() < 3)
				continue;
			for (int j = i + 1; j < cycles.size(); ++j) {
				const Cycle &b = cycles.at(j);
				if (b.edges.size() < 3)
					continue;
				int shared = -1;
				int sharedCount = 0;
				for (int edgeIndex : a.edges) {
					if (b.edges.contains(edgeIndex)) {
						shared = edgeIndex;
						++sharedCount;
						if (sharedCount > 1)
							break;
					}
				}
				if (sharedCount != 1)
					continue;
				const int score = int(a.edges.size() + b.edges.size());
				if (score > bestScore) {
					bestScore = score;
					bestA = i;
					bestB = j;
					bestShared = shared;
				}
			}
		}
		if (bestA < 0 || bestB < 0 || bestShared < 0)
			return false;

		const Cycle &cycleA = cycles.at(bestA);
		const Cycle &cycleB = cycles.at(bestB);
		const bool aIsMain = cycleA.edges.size() >= cycleB.edges.size();
		const Cycle &mainCycle = aIsMain ? cycleA : cycleB;
		const Cycle &smallCycle = aIsMain ? cycleB : cycleA;
		const EdgeGroup &sharedGroup = groups.at(bestShared);
		const int mainStart = sharedGroup.from;
		const int sharedTo = sharedGroup.to;

		auto chainNodes = [&](const Cycle &cycle, QVector<int> *chain) {
			const int sharedPos = cycle.edges.indexOf(bestShared);
			if (sharedPos < 0)
				return false;
			const int count = int(cycle.nodes.size());
			chain->clear();
			for (int k = 2; k < count; ++k)
				chain->append(cycle.nodes.at((sharedPos + k) % count));
			return true;
		};
		QVector<int> topChain;
		QVector<int> bottomChain;
		if (!chainNodes(mainCycle, &topChain)
			|| !chainNodes(smallCycle, &bottomChain))
			return false;
		if (topChain.isEmpty() || bottomChain.isEmpty())
			return false;

		QSet<int> topSet;
		for (int node : topChain)
			topSet.insert(node);
		QSet<int> covered;
		covered.insert(mainStart);
		covered.insert(sharedTo);
		for (int node : topChain) {
			if (node == mainStart || node == sharedTo)
				return false;
			covered.insert(node);
		}
		for (int node : bottomChain) {
			if (node == mainStart || node == sharedTo || topSet.contains(node))
				return false;
			covered.insert(node);
		}
		if (covered.size() != nodeCount)
			return false;

		QVector<qreal> widths(nodeCount, 120.0);
		qreal maxWidth = 120.0;
		for (int i = 0; i < nodeCount; ++i) {
			widths[i] = stateBoxWidth(i);
			maxWidth = std::max(maxWidth, widths.at(i));
		}

		constexpr qreal kMargin = 40.0;
		constexpr qreal kTopRowY = 70.0;
		constexpr qreal kMiddleRowY = 180.0;
		constexpr qreal kBottomRowY = 290.0;
		const qreal pitch = maxWidth + kStateBoxGap;
		const int columns = std::max(2, std::max(int(topChain.size()),
			int(bottomChain.size())));
		const qreal left = kMargin + maxWidth / 2.0;
		auto columnX = [&](qreal column) { return left + column * pitch; };
		auto addNode = [&](int graphIndex, qreal column, qreal y) {
			NodeGeom node;
			node.graphIndex = graphIndex;
			node.rect = QRectF(columnX(column) - widths.at(graphIndex) / 2.0,
				y - kStateBoxHeight / 2.0, widths.at(graphIndex),
				kStateBoxHeight);
			node.top = qFuzzyCompare(y, kTopRowY);
			m_nodes.append(node);
		};
		auto placeChain = [&](const QVector<int> &chain, qreal y) {
			const int count = int(chain.size());
			for (int i = 0; i < count; ++i) {
				const qreal column = count == 1 ? (columns - 1) / 2.0
					: i * (columns - 1) / qreal(count - 1);
				addNode(chain.at(i), column, y);
			}
		};
		placeChain(topChain, kTopRowY);
		placeChain(bottomChain, kBottomRowY);
		addNode(mainStart, columns - 1, kMiddleRowY);
		addNode(sharedTo, 0, kMiddleRowY);

		QSet<int> topEdges;
		QSet<int> bottomEdges;
		auto collectChainEdges = [&](const Cycle &cycle, QSet<int> *set) {
			const int sharedPos = cycle.edges.indexOf(bestShared);
			if (sharedPos < 0)
				return;
			const int count = int(cycle.edges.size());
			for (int k = 1; k < count; ++k)
				set->insert(cycle.edges.at((sharedPos + k) % count));
		};
		collectChainEdges(mainCycle, &topEdges);
		collectChainEdges(smallCycle, &bottomEdges);


		QRectF bounds;
		for (const NodeGeom &node : m_nodes)
			bounds = bounds.isNull() ? node.rect : bounds.united(node.rect);

		auto nodeHits = [&](const QPainterPath &path) {
			int hits = 0;
			for (int i = 0; i <= 32; ++i) {
				const QPointF point = path.pointAtPercent(i / 32.0);
				for (const NodeGeom &node : m_nodes) {
					if (node.rect.adjusted(-4, -4, 4, 4).contains(point)) {
						++hits;
						break;
					}
				}
			}
			return hits;
		};

		int reverseCount = 0;
		for (int i = 0; i < edgeCount; ++i) {
			const EdgeGroup &group = groups.at(i);
			const int edgeFrom = group.from;
			const int edgeTo = group.to;
			const NodeGeom *fromNode = nodeForGraphIndex(edgeFrom);
			const NodeGeom *toNode = nodeForGraphIndex(edgeTo);
			if (!fromNode || !toNode)
				continue;
			const QPointF start = rectBoundaryPoint(fromNode->rect,
				fromNode->rect.center(), toNode->rect.center());
			const QPointF end = rectBoundaryPoint(toNode->rect,
				toNode->rect.center(), fromNode->rect.center());
			const QPointF middle((start.x() + end.x()) / 2.0,
				(start.y() + end.y()) / 2.0);
			QPainterPath path;
			path.moveTo(start);
			if (i == bestShared) {
				path.quadTo(middle + QPointF(0, 4), end);
			} else if (edgeFrom == sharedTo && edgeTo == mainStart) {
				path.quadTo(middle + QPointF(0, -45 - 12 * reverseCount), end);
				++reverseCount;
			} else if (topEdges.contains(i)) {
				const bool fromTop = topSet.contains(edgeFrom);
				const bool toTop = topSet.contains(edgeTo);
				QPointF control = middle;
				if (fromTop && toTop)
					control += QPointF(0, -14);
				else if (edgeFrom == sharedTo || edgeTo == sharedTo)
					control += QPointF(-14, 0);
				else
					control += QPointF(14, 0);
				path.quadTo(control, end);
			} else if (bottomEdges.contains(i)) {
				const bool fromBottom = !topSet.contains(edgeFrom)
					&& edgeFrom != mainStart && edgeFrom != sharedTo;
				const bool toBottom = !topSet.contains(edgeTo)
					&& edgeTo != mainStart && edgeTo != sharedTo;
				QPointF control = middle;
				if (fromBottom && toBottom)
					control += QPointF(0, 14);
				else if (edgeFrom == sharedTo || edgeTo == sharedTo)
					control += QPointF(-14, 0);
				else
					control += QPointF(14, 0);
				path.quadTo(control, end);
			} else {
				const QLineF line(start, end);
				const qreal length = line.length();
				const QPointF perpendicular = length > 0
					? QPointF(-(end.y() - start.y()) / length,
						(end.x() - start.x()) / length)
					: QPointF();
				QPainterPath first;
				first.moveTo(start);
				first.quadTo(middle + perpendicular * 26.0, end);
				QPainterPath second;
				second.moveTo(start);
				second.quadTo(middle - perpendicular * 26.0, end);
				path = nodeHits(first) <= nodeHits(second) ? first : second;
			}

			EdgeGeom geom;
			geom.index = group.members.first();
			geom.members = group.members;
			geom.path = path;
			geom.color = moduleLineColorAt(edgeFrom);
			geom.number = geom.index + 1;
			m_edges.append(geom);
			bounds = bounds.united(path.controlPointRect());
		}

		QVector<QRectF> nodeObstacles;
		for (const NodeGeom &node : m_nodes)
			nodeObstacles << node.rect.adjusted(-6, -6, 6, 6);
		QVector<QRectF> occupied = nodeObstacles;
		QVector<QRectF> badgeRects;

		for (EdgeGeom &edge : m_edges) {
			EdgeGroup group;
			group.members = edge.members;
			const QFont labelFont = uiFont(11);
			const QString condition = groupConditionText(group);
			const bool numbered = groupNumbered(group);
			edge.numbered = numbered;
			if (numbered) {
				constexpr qreal kRadius = 9.5;
				constexpr qreal kLineTarget = 28.0;
				QPointF bestPoint;
				qreal bestClearance = -1;
				qreal bestMidDistance = 1e9;
				for (int pass = 0; pass < 2 && bestClearance < 0; ++pass) {
					for (int step = 4; step <= 28; ++step) {
						const qreal percent = step / 32.0;
						const QPointF point = edge.path.pointAtPercent(percent);
						const QRectF rect(point.x() - kRadius, point.y() - kRadius,
							kRadius * 2, kRadius * 2);
						bool blocked = false;
						for (const QRectF &obstacle : nodeObstacles) {
							if (rect.intersects(obstacle)) {
								blocked = true;
								break;
							}
						}
						if (blocked)
							continue;
						if (pass == 0) {
							for (const QRectF &badge : badgeRects) {
								if (rect.adjusted(-16, -16, 16, 16).intersects(badge)) {
									blocked = true;
									break;
								}
							}
						}
						if (blocked)
							continue;
						qreal clearance = 1e9;
						for (const EdgeGeom &other : m_edges) {
							if (other.index == edge.index)
								continue;
							clearance = std::min(clearance,
								pathDistance(other.path, point));
						}
						const qreal midDistance = std::abs(percent - 0.5);
						const bool better = bestClearance < 0
							|| (clearance >= kLineTarget
								&& (bestClearance < kLineTarget
									|| midDistance < bestMidDistance))
							|| (clearance < kLineTarget && bestClearance < kLineTarget
								&& clearance > bestClearance);
						if (better) {
							bestPoint = point;
							bestClearance = clearance;
							bestMidDistance = midDistance;
						}
					}
				}
				if (bestClearance < 0)
					bestPoint = edge.path.pointAtPercent(0.5);
				edge.labelRect = QRectF(bestPoint.x() - kRadius,
					bestPoint.y() - kRadius, kRadius * 2, kRadius * 2);
				edge.labelPoint = bestPoint;
				edge.lines = QStringList{QString::number(edge.number)};
				badgeRects << edge.labelRect;
				occupied << edge.labelRect.adjusted(-16, -16, 16, 16);
			} else {
				edge.lines = wrapText(condition, labelFont, 210);
				const QFontMetricsF metrics(labelFont);
				qreal width = 0;
				for (const QString &line : edge.lines)
					width = std::max(width, metrics.horizontalAdvance(line));
				const qreal height = edge.lines.size() * metrics.height() + 6;
				QVector<QRectF> candidates;
				for (qreal t : {0.5, 0.38, 0.62, 0.28, 0.72}) {
					const QPointF center = edge.path.pointAtPercent(t);
					candidates << QRectF(center.x() - width / 2 - 6,
						center.y() - height / 2, width + 12, height);
				}
				edge.labelRect = freeLabelRect(candidates, occupied);
				edge.labelPoint = edge.labelRect.center();
				occupied << edge.labelRect.adjusted(-3, -3, 3, 3);
			}
			bounds = bounds.united(edge.labelRect);
		}

		bounds = bounds.adjusted(-24, -24, 24, 24);
		m_legendTop = bounds.bottom() + 22;
		bounds.setBottom(m_legendTop + 22);
		m_bounds = withLegendHintWidth(bounds);
		m_loopActive = true;
		return true;
	}

	bool buildRingLayout()
	{
		const int nodeCount = int(m_graph.nodes.size());
		const QVector<EdgeGroup> groups = visualEdgeGroups();
		const int edgeCount = int(groups.size());
		if (nodeCount < 4 || nodeCount > 30 || edgeCount < 4
			|| edgeCount > nodeCount * 4)
			return false;
		m_nodes.clear();
		m_edges.clear();
		m_groupBoxes.clear();
		m_loopActive = false;
		m_sccActive = false;

		QVector<QVector<int>> adj(nodeCount);
		for (const EdgeGroup &group : groups) {
			if (group.from < 0 || group.from >= nodeCount || group.to < 0
				|| group.to >= nodeCount || group.from == group.to)
				continue;
			if (!adj[group.from].contains(group.to))
				adj[group.from].append(group.to);
		}
		for (int i = 0; i < nodeCount; ++i)
			std::sort(adj[i].begin(), adj[i].end());

		// 找一个尽量长的简单环作为圆环顺序；有哈密顿环时直接使用。
		QVector<int> bestCycle;
		QVector<int> path;
		QVector<bool> visited(nodeCount, false);
		int steps = 0;
		constexpr int kMaxSteps = 60000;
		bool aborted = false;
		std::function<void(int, int)> dfs = [&](int start, int current) {
			if (aborted || bestCycle.size() == nodeCount)
				return;
			if (++steps > kMaxSteps) {
				aborted = true;
				return;
			}
			for (int next : adj.at(current)) {
				if (aborted || bestCycle.size() == nodeCount)
					return;
				if (next == start) {
					if (path.size() >= 3 && path.size() > bestCycle.size())
						bestCycle = path;
					continue;
				}
				if (visited.at(next))
					continue;
				visited[next] = true;
				path.append(next);
				dfs(start, next);
				path.removeLast();
				visited[next] = false;
			}
		};
		for (int start = 0; start < nodeCount && !aborted
			&& bestCycle.size() < nodeCount; ++start) {
			path.clear();
			path.append(start);
			visited.fill(false);
			visited[start] = true;
			dfs(start, start);
		}

		QVector<int> order;
		QSet<int> seen;
		order = bestCycle;
		for (int node : order)
			seen.insert(node);
		if (order.isEmpty()) {
			QVector<int> indegree(nodeCount, 0);
			for (const EdgeGroup &group : groups) {
				if (group.from >= 0 && group.from < nodeCount && group.to >= 0
					&& group.to < nodeCount && group.from != group.to)
					++indegree[group.to];
			}
			int cur = 0;
			for (int i = 0; i < nodeCount; ++i) {
				if (indegree.at(i) == 0) {
					cur = i;
					break;
				}
			}
			while (order.size() < nodeCount) {
				if (!seen.contains(cur)) {
					order.append(cur);
					seen.insert(cur);
				}
				int next = -1;
				for (int candidate : adj.at(cur)) {
					if (!seen.contains(candidate)) {
						next = candidate;
						break;
					}
				}
				if (next < 0) {
					for (int i = 0; i < nodeCount; ++i) {
						if (!seen.contains(i)) {
							next = i;
							break;
						}
					}
				}
				if (next < 0)
					break;
				cur = next;
			}
		} else {
			for (int node = 0; node < nodeCount; ++node) {
				if (seen.contains(node))
					continue;
				int insertPos = order.size();
				int after = -1;
				for (int k = 0; k < order.size(); ++k) {
					if (adj.at(order.at(k)).contains(node)) {
						after = k;
						break;
					}
				}
				if (after >= 0) {
					insertPos = after + 1;
				} else {
					for (int k = 0; k < order.size(); ++k) {
						if (adj.at(node).contains(order.at(k))) {
							insertPos = k;
							break;
						}
					}
				}
				order.insert(insertPos, node);
				seen.insert(node);
			}
		}

		QVector<qreal> widths(nodeCount, 120.0);
		qreal maxWidth = 120.0;
		for (int i = 0; i < nodeCount; ++i) {
			widths[i] = stateBoxWidth(i);
			maxWidth = std::max(maxWidth, widths.at(i));
		}
		constexpr qreal kPi = 3.14159265358979323846;
		constexpr qreal kMargin = 44.0;
		qreal base = std::max<qreal>(170.0,
			nodeCount * (maxWidth + 54.0) / (2.0 * kPi));
		qreal rx = base * 1.35;
		qreal ry = base;
		for (int attempt = 0; attempt < 24; ++attempt) {
			m_nodes.clear();
			const QPointF ringCenter(rx + kMargin, ry + kMargin);
			for (int i = 0; i < order.size(); ++i) {
				const qreal angle = -kPi / 2.0 + 2.0 * kPi * i / order.size();
				const int graphIndex = order.at(i);
				const QPointF center(ringCenter.x() + rx * std::cos(angle),
					ringCenter.y() + ry * std::sin(angle));
				NodeGeom node;
				node.graphIndex = graphIndex;
				node.column = i;
				node.orderPos = i;
				node.top = center.y() < ringCenter.y();
				node.rect = QRectF(center.x() - widths.at(graphIndex) / 2.0,
					center.y() - kStateBoxHeight / 2.0, widths.at(graphIndex),
					kStateBoxHeight);
				m_nodes.append(node);
			}
			bool clash = false;
			for (int i = 0; i < m_nodes.size() && !clash; ++i) {
				const QRectF a = m_nodes.at(i).rect.adjusted(-14, -14, 14, 14);
				for (int j = i + 1; j < m_nodes.size(); ++j) {
					if (a.intersects(m_nodes.at(j).rect)) {
						clash = true;
						break;
					}
				}
			}
			if (!clash)
				break;
			rx *= 1.08;
			ry *= 1.08;
		}

		QPointF graphCenter;
		QRectF bounds;
		for (const NodeGeom &node : m_nodes) {
			graphCenter += node.rect.center();
			bounds = bounds.isNull() ? node.rect : bounds.united(node.rect);
		}
		if (!m_nodes.isEmpty())
			graphCenter /= qreal(m_nodes.size());

		QVector<int> ringDist(edgeCount, 0);
		QVector<const NodeGeom *> fromNodes(edgeCount, nullptr);
		QVector<const NodeGeom *> toNodes(edgeCount, nullptr);
		QMap<QPair<int, int>, QVector<int>> pairEdges;
		for (int i = 0; i < edgeCount; ++i) {
			const EdgeGroup &group = groups.at(i);
			const NodeGeom *fromNode = nodeForGraphIndex(group.from);
			const NodeGeom *toNode = nodeForGraphIndex(group.to);
			if (!fromNode || !toNode)
				continue;
			fromNodes[i] = fromNode;
			toNodes[i] = toNode;
			const int diff = std::abs(fromNode->orderPos - toNode->orderPos);
			ringDist[i] = std::min(diff, int(order.size()) - diff);
			const QPair<int, int> key(qMin(group.from, group.to),
				qMax(group.from, group.to));
			pairEdges[key].append(i);
		}
		QVector<int> processing;
		for (int i = 0; i < edgeCount; ++i) {
			if (fromNodes.at(i) && toNodes.at(i))
				processing.append(i);
		}
		std::sort(processing.begin(), processing.end(), [&](int a, int b) {
			if (ringDist.at(a) != ringDist.at(b))
				return ringDist.at(a) < ringDist.at(b);
			return a < b;
		});

		QVector<QVector<QPointF>> placedSamples;
		const auto appendSamples = [](const QPainterPath &path) {
			QVector<QPointF> samples;
			samples.reserve(33);
			for (int s = 0; s <= 32; ++s)
				samples.append(path.pointAtPercent(s / 32.0));
			return samples;
		};
		for (int groupIndex : processing) {
			const EdgeGroup &group = groups.at(groupIndex);
			const NodeGeom *fromNode = fromNodes.at(groupIndex);
			const NodeGeom *toNode = toNodes.at(groupIndex);
			const QPointF start = rectBoundaryPoint(fromNode->rect,
				fromNode->rect.center(), toNode->rect.center());
			const QPointF end = rectBoundaryPoint(toNode->rect,
				toNode->rect.center(), fromNode->rect.center());
			const QLineF chord(start, end);
			const qreal length = chord.length();
			if (length < 0.01)
				continue;
			QPointF perp(-(end.y() - start.y()) / length,
				(end.x() - start.x()) / length);
			const QPointF middle((start.x() + end.x()) / 2.0,
				(start.y() + end.y()) / 2.0);
			const QPointF outwardVec = middle - graphCenter;
			if (perp.x() * outwardVec.x() + perp.y() * outwardVec.y() < 0)
				perp = -perp;

			const QPair<int, int> key(qMin(group.from, group.to),
				qMax(group.from, group.to));
			const QVector<int> pairList = pairEdges.value(key);
			const int pairPos = int(pairList.indexOf(groupIndex));
			const int pairCount = int(pairList.size());
			QVector<qreal> bows;
			if (ringDist.at(groupIndex) <= 1) {
				qreal baseBow = 16.0;
				if (pairCount >= 2) {
					baseBow = pairCount == 2
						? (pairPos == 0 ? -14.0 : 22.0)
						: (pairPos - (pairCount - 1) / 2.0) * 24.0;
				}
				bows << baseBow << baseBow + 24.0 << baseBow - 24.0 << 0.0;
			} else {
				const qreal span = ringDist.at(groupIndex);
				const qreal inward = 32.0 + 10.0 * span;
				const qreal outward = 24.0 + 8.0 * span;
				const qreal shift = pairCount > 1
					? (pairPos - (pairCount - 1) / 2.0) * 26.0 : 0.0;
				bows << -inward + shift << -(inward * 0.55) + shift
					<< shift << outward + shift << outward * 1.6 + shift;
			}
			QPainterPath bestPath;
			QVector<QPointF> bestSamples;
			double bestScore = 1e18;
			for (int candidate = 0; candidate < bows.size(); ++candidate) {
				QPainterPath path;
				path.moveTo(start);
				const qreal bow = bows.at(candidate);
				if (std::abs(bow) < 0.01)
					path.lineTo(end);
				else
					path.quadTo(middle + perp * bow, end);
				QVector<QPointF> samples;
				samples.reserve(33);
				int nodeHits = 0;
				for (int s = 0; s <= 32; ++s) {
					const QPointF point = path.pointAtPercent(s / 32.0);
					samples.append(point);
					if (s == 0 || s == 32)
						continue;
					for (const NodeGeom &node : m_nodes) {
						if (node.rect.adjusted(-3, -3, 3, 3).contains(point)) {
							++nodeHits;
							break;
						}
					}
				}
				int closeSamples = 0;
				for (const QVector<QPointF> &placed : placedSamples) {
					for (int s = 2; s < 31; s += 2) {
						qreal bestDist = 1e9;
						for (int k = 0; k + 1 < placed.size(); ++k) {
							bestDist = std::min(bestDist,
								distanceToSegment(samples.at(s), placed.at(k),
									placed.at(k + 1)));
							if (bestDist < 6.0)
								break;
						}
						if (bestDist < 6.0)
							++closeSamples;
					}
				}
				const double score = nodeHits * 1.0e9 + closeSamples * 400.0
					+ candidate * 6.0 + std::abs(bow) * 0.2;
				if (bestSamples.isEmpty() || score < bestScore) {
					bestScore = score;
					bestPath = path;
					bestSamples = samples;
				}
			}
			if (bestSamples.isEmpty())
				continue;
			placedSamples.append(bestSamples);
			EdgeGeom geom;
			geom.index = group.members.first();
			geom.members = group.members;
			geom.path = bestPath;
			geom.color = moduleLineColorAt(group.from);
			geom.number = geom.index + 1;
			m_edges.append(geom);
			bounds = bounds.united(bestPath.controlPointRect());
		}

		QVector<QRectF> nodeObstacles;
		for (const NodeGeom &node : m_nodes)
			nodeObstacles << node.rect.adjusted(-6, -6, 6, 6);
		QVector<QRectF> occupied = nodeObstacles;
		QVector<QRectF> badgeRects;
		QHash<int, QVector<QPointF>> edgeSamples;
		for (const EdgeGeom &edge : m_edges) {
			QVector<QPointF> points;
			points.reserve(33);
			for (int s = 0; s <= 32; ++s)
				points.append(edge.path.pointAtPercent(s / 32.0));
			edgeSamples.insert(edge.index, points);
		}
		for (EdgeGeom &edge : m_edges) {
			EdgeGroup group;
			group.members = edge.members;
			const QFont labelFont = uiFont(11);
			const QString condition = groupConditionText(group);
			const bool numbered = groupNumbered(group);
			edge.numbered = numbered;
			if (numbered) {
				constexpr qreal kRadius = 9.5;
				constexpr qreal kLineTarget = 28.0;
				QPointF bestPoint;
				qreal bestClearance = -1;
				qreal bestMidDistance = 1e9;
				for (int pass = 0; pass < 2 && bestClearance < 0; ++pass) {
					for (int step = 4; step <= 28; ++step) {
						const qreal percent = step / 32.0;
						const QPointF point = edge.path.pointAtPercent(percent);
						const QRectF rect(point.x() - kRadius, point.y() - kRadius,
							kRadius * 2, kRadius * 2);
						bool blocked = false;
						for (const QRectF &obstacle : nodeObstacles) {
							if (rect.intersects(obstacle)) {
								blocked = true;
								break;
							}
						}
						if (blocked)
							continue;
						if (pass == 0) {
							for (const QRectF &badge : badgeRects) {
								if (rect.adjusted(-16, -16, 16, 16).intersects(badge)) {
									blocked = true;
									break;
								}
							}
						}
						if (blocked)
							continue;
						qreal clearance = 1e9;
						for (const EdgeGeom &other : m_edges) {
							if (other.index == edge.index)
								continue;
							const QVector<QPointF> &points =
								edgeSamples.value(other.index);
							for (int k = 0; k + 2 < points.size(); k += 2) {
								clearance = std::min(clearance,
									distanceToSegment(point, points.at(k),
										points.at(k + 2)));
							}
						}
						const qreal midDistance = std::abs(percent - 0.5);
						const bool better = bestClearance < 0
							|| (clearance >= kLineTarget
								&& (bestClearance < kLineTarget
									|| midDistance < bestMidDistance))
							|| (clearance < kLineTarget && bestClearance < kLineTarget
								&& clearance > bestClearance);
						if (better) {
							bestPoint = point;
							bestClearance = clearance;
							bestMidDistance = midDistance;
						}
					}
				}
				if (bestClearance < 0)
					bestPoint = edgeSamples.value(edge.index).at(16);
				edge.labelRect = QRectF(bestPoint.x() - kRadius,
					bestPoint.y() - kRadius, kRadius * 2, kRadius * 2);
				edge.labelPoint = bestPoint;
				edge.lines = QStringList{QString::number(edge.number)};
				badgeRects << edge.labelRect;
				occupied << edge.labelRect.adjusted(-16, -16, 16, 16);
			} else {
				edge.lines = wrapText(condition, labelFont, 210);
				const QFontMetricsF metrics(labelFont);
				qreal width = 0;
				for (const QString &line : edge.lines)
					width = std::max(width, metrics.horizontalAdvance(line));
				const qreal height = edge.lines.size() * metrics.height() + 6;
				QVector<QRectF> candidates;
				for (int step : {16, 12, 20, 9, 23}) {
					const QPointF center = edgeSamples.value(edge.index).at(step);
					candidates << QRectF(center.x() - width / 2 - 6,
						center.y() - height / 2, width + 12, height);
				}
				edge.labelRect = freeLabelRect(candidates, occupied);
				edge.labelPoint = edge.labelRect.center();
				occupied << edge.labelRect.adjusted(-3, -3, 3, 3);
			}
			bounds = bounds.united(edge.labelRect);
		}

		bounds = bounds.adjusted(-24, -24, 24, 24);
		m_legendTop = bounds.bottom() + 22;
		bounds.setBottom(m_legendTop + 22);
		m_bounds = withLegendHintWidth(bounds);
		m_loopActive = true;
		return true;
	}

	/// 聚焦子图的 SCC 兜底层序：按邻接重心排序并做少量相邻交换，降低跨层连线交叉。
	void optimizeSccLayerOrder(QVector<QVector<int>> &rows,
		const QVector<EdgeGroup> &groups, int nodeCount) const
	{
		if (rows.size() < 2)
			return;
		QVector<QVector<int>> neighbors(nodeCount);
		for (const EdgeGroup &group : groups) {
			if (group.from < 0 || group.from >= nodeCount || group.to < 0
				|| group.to >= nodeCount || group.from == group.to)
				continue;
			if (!neighbors[group.from].contains(group.to))
				neighbors[group.from].append(group.to);
			if (!neighbors[group.to].contains(group.from))
				neighbors[group.to].append(group.from);
		}
		QVector<int> rowOf(nodeCount, -1);
		QVector<qreal> xOf(nodeCount, 0.0);
		const auto rebuildPositions = [&]() {
			for (int r = 0; r < rows.size(); ++r) {
				const qreal mid = (rows.at(r).size() - 1) / 2.0;
				for (int c = 0; c < rows.at(r).size(); ++c) {
					const int node = rows.at(r).at(c);
					rowOf[node] = r;
					xOf[node] = c - mid;
				}
			}
		};
		const auto crossingScore = [&]() -> int {
			struct Segment {
				int topNode = -1;
				int bottomNode = -1;
				qreal topX = 0.0;
				qreal bottomX = 0.0;
			};
			QVector<Segment> segments;
			for (const EdgeGroup &group : groups) {
				if (group.from < 0 || group.from >= nodeCount || group.to < 0
					|| group.to >= nodeCount || group.from == group.to)
					continue;
				const int ra = rowOf.at(group.from);
				const int rb = rowOf.at(group.to);
				if (ra < 0 || rb < 0 || ra == rb)
					continue;
				Segment segment;
				if (ra < rb) {
					segment.topNode = group.from;
					segment.bottomNode = group.to;
					segment.topX = xOf.at(group.from);
					segment.bottomX = xOf.at(group.to);
				} else {
					segment.topNode = group.to;
					segment.bottomNode = group.from;
					segment.topX = xOf.at(group.to);
					segment.bottomX = xOf.at(group.from);
				}
				segments.append(segment);
			}
			int crossings = 0;
			for (int i = 0; i < segments.size(); ++i) {
				for (int j = i + 1; j < segments.size(); ++j) {
					const Segment &a = segments.at(i);
					const Segment &b = segments.at(j);
					if (a.topNode == b.topNode || a.bottomNode == b.bottomNode)
						continue;
					const bool topLess = a.topX < b.topX - 1e-6;
					const bool topGreater = a.topX > b.topX + 1e-6;
					const bool bottomLess = a.bottomX < b.bottomX - 1e-6;
					const bool bottomGreater = a.bottomX > b.bottomX + 1e-6;
					if ((topLess && bottomGreater) || (topGreater && bottomLess))
						++crossings;
				}
			}
			return crossings;
		};
		rebuildPositions();
		for (int pass = 0; pass < 4; ++pass) {
			const bool down = pass % 2 == 0;
			for (int step = 0; step < int(rows.size()); ++step) {
				const int r = down ? step : int(rows.size()) - 1 - step;
				if (down && r == 0)
					continue;
				if (!down && r == int(rows.size()) - 1)
					continue;
				QVector<int> &row = rows[r];
				if (row.size() < 2)
					continue;
				const QVector<int> oldRow = row;
				QVector<QPair<qreal, int>> keyed;
				keyed.reserve(oldRow.size());
				for (int col = 0; col < oldRow.size(); ++col) {
					const int node = oldRow.at(col);
					qreal sum = 0.0;
					int count = 0;
					for (int neighbor : neighbors.at(node)) {
						if (rowOf.at(neighbor) == r)
							continue;
						sum += xOf.at(neighbor);
						++count;
					}
					keyed.append({count > 0 ? sum / count : xOf.at(node), col});
				}
				std::sort(keyed.begin(), keyed.end(),
					[](const QPair<qreal, int> &a, const QPair<qreal, int> &b) {
						if (!qFuzzyCompare(a.first + 1.0, b.first + 1.0))
							return a.first < b.first;
						return a.second < b.second;
					});
				for (int col = 0; col < row.size(); ++col)
					row[col] = oldRow.at(keyed.at(col).second);
				rebuildPositions();
			}
		}
		if (nodeCount <= 48) {
			int best = crossingScore();
			for (int iter = 0; iter < 64 && best > 0; ++iter) {
				bool improved = false;
				for (int r = 0; r < rows.size(); ++r) {
					for (int c = 0; c + 1 < rows.at(r).size(); ++c) {
						std::swap(rows[r][c], rows[r][c + 1]);
						rebuildPositions();
						const int score = crossingScore();
						if (score < best) {
							best = score;
							improved = true;
						} else {
							std::swap(rows[r][c], rows[r][c + 1]);
							rebuildPositions();
						}
					}
				}
				if (!improved)
					break;
			}
		}
	}

	bool buildSccLayout()
	{
		const int nodeCount = int(m_graph.nodes.size());
		if (nodeCount <= 0 || nodeCount > 400)
			return false;
		m_nodes.clear();
		m_edges.clear();
		m_groupBoxes.clear();
		m_sccActive = false;
		m_loopActive = false;

		QVector<qreal> widths(nodeCount, 120.0);
		qreal maxWidth = 120.0;
		for (int i = 0; i < nodeCount; ++i) {
			widths[i] = stateBoxWidth(i);
			maxWidth = std::max(maxWidth, widths.at(i));
		}
		const qreal boxHeight = kStateBoxHeight;
		const qreal boxGap = 44.0;
		const qreal rowStep = boxHeight + 74.0;
		const qreal margin = 40.0;
		const qreal blockPad = 22.0;
		const qreal blockHeader = 36.0;
		const qreal blockGap = 64.0;
		const qreal topBlockGap = 84.0;
		const qreal pitch = maxWidth + boxGap;

		QVector<QVector<int>> adj(nodeCount);
		const QVector<EdgeGroup> groups = visualEdgeGroups();
		for (const EdgeGroup &group : groups) {
			if (group.from < 0 || group.from >= nodeCount || group.to < 0
				|| group.to >= nodeCount || group.from == group.to)
				continue;
			if (!adj[group.from].contains(group.to))
				adj[group.from].append(group.to);
		}
		for (int i = 0; i < nodeCount; ++i)
			std::sort(adj[i].begin(), adj[i].end());

		// 共享后缀名（如 _LUMA / _CHROMA）作为密集图里的阶段分组线索。
		QVector<QString> nodeLastTokens(nodeCount);
		QHash<QString, int> tokenCount;
		QStringList tokenOrder;
		for (int i = 0; i < nodeCount; ++i) {
			const QStringList parts = m_graph.nodes.at(i).name.split(QLatin1Char('_'),
				Qt::SkipEmptyParts);
			if (parts.size() < 2)
				continue;
			const QString token = parts.last();
			nodeLastTokens[i] = token;
			if (!tokenCount.contains(token))
				tokenOrder.append(token);
			++tokenCount[token];
		}
		QSet<QString> candidates;
		for (const QString &token : tokenOrder) {
			const int count = tokenCount.value(token);
			if (count >= 2 && count < nodeCount)
				candidates.insert(token);
		}
		QVector<QVector<int>> phaseNodes;
		QStringList phaseTokens;
		QVector<int> otherNodes;
		for (int i = 0; i < nodeCount; ++i) {
			const QString token = nodeLastTokens.value(i);
			if (!token.isEmpty() && candidates.contains(token)) {
				int idx = phaseTokens.indexOf(token);
				if (idx < 0) {
					phaseTokens.append(token);
					phaseNodes.append(QVector<int>());
					idx = phaseNodes.size() - 1;
				}
				phaseNodes[idx].append(i);
			} else {
				otherNodes.append(i);
			}
		}
		QStringList keptTokens;
		QVector<QVector<int>> keptGroups;
		for (int g = 0; g < phaseNodes.size(); ++g) {
			if (phaseNodes.at(g).size() >= 2) {
				keptTokens.append(phaseTokens.at(g));
				keptGroups.append(phaseNodes.at(g));
			} else {
				otherNodes += phaseNodes.at(g);
			}
		}
		std::sort(otherNodes.begin(), otherNodes.end());
		int groupedCount = 0;
		for (const QVector<int> &group : keptGroups)
			groupedCount += group.size();
		const bool usePhaseBlocks = keptGroups.size() >= 2
			&& groupedCount * 5 >= nodeCount * 3;

		QVector<QVector<int>> topRows;
		QVector<QVector<QVector<int>>> blockRows;
		QVector<QString> blockTitles;

		if (usePhaseBlocks) {
			const int otherCount = int(otherNodes.size());
			const int topCols = otherCount <= 6 ? std::max(1, otherCount)
				: std::max(4, int(std::ceil(std::sqrt(double(otherCount) * 2.0))));
			for (int start = 0; start < otherCount; start += topCols) {
				QVector<int> row;
				for (int k = start; k < otherCount && k < start + topCols; ++k)
					row.append(otherNodes.at(k));
				topRows.append(row);
			}
			for (int g = 0; g < keptGroups.size(); ++g) {
				const QVector<int> &nodes = keptGroups.at(g);
				const QString token = keptTokens.at(g);
				QStringList roleOrder;
				QHash<QString, QVector<int>> roleNodes;
				for (int nodeIndex : nodes) {
					QStringList parts = m_graph.nodes.at(nodeIndex).name.split(
						QLatin1Char('_'), Qt::SkipEmptyParts);
					if (parts.size() > 1 && parts.last() == token)
						parts.removeLast();
					const QString role = parts.isEmpty() ? QString() : parts.first();
					if (!roleNodes.contains(role))
						roleOrder.append(role);
					roleNodes[role].append(nodeIndex);
				}
				for (const QString &role : roleOrder) {
					QVector<int> &list = roleNodes[role];
					std::sort(list.begin(), list.end());
				}
				const int cols = std::max(2,
					int(std::ceil(std::sqrt(double(nodes.size())))));
				QVector<QVector<int>> rows;
				for (const QString &role : roleOrder) {
					const QVector<int> list = roleNodes.value(role);
					for (int start = 0; start < list.size(); start += cols) {
						QVector<int> row;
						for (int k = start; k < list.size() && k < start + cols; ++k)
							row.append(list.at(k));
						rows.append(row);
					}
				}
				blockRows.append(rows);
				blockTitles.append(token);
			}
		} else {
			// 兜底：Tarjan 缩并 + 分量内去环分层 + 分量 DAG 最长路径。
			QVector<int> disc(nodeCount, -1);
			QVector<int> low(nodeCount, 0);
			QVector<int> stack;
			QVector<bool> onStack(nodeCount, false);
			QVector<int> compOf(nodeCount, -1);
			QVector<QVector<int>> comps;
			int timer = 0;
			std::function<void(int)> strong = [&](int v) {
				disc[v] = low[v] = timer++;
				stack.append(v);
				onStack[v] = true;
				for (int w : adj.at(v)) {
					if (disc.at(w) < 0) {
						strong(w);
						low[v] = std::min(low[v], low.at(w));
					} else if (onStack.at(w)) {
						low[v] = std::min(low[v], disc.at(w));
					}
				}
				if (low.at(v) == disc.at(v)) {
					QVector<int> comp;
					while (!stack.isEmpty()) {
						const int w = stack.takeLast();
						onStack[w] = false;
						compOf[w] = comps.size();
						comp.append(w);
						if (w == v)
							break;
					}
					std::sort(comp.begin(), comp.end());
					comps.append(comp);
				}
			};
			for (int v = 0; v < nodeCount; ++v) {
				if (disc.at(v) < 0)
					strong(v);
			}
			QVector<int> internalRank(nodeCount, 0);
			QVector<int> compHeight(comps.size(), 1);
			for (int ci = 0; ci < comps.size(); ++ci) {
				const QVector<int> comp = comps.at(ci);
				if (comp.size() <= 1)
					continue;
				if (m_focusChildLayout) {
					// 聚焦重绘子图：同一 SCC 的成员并排放在同一层，避免把环内后继
					// 垫在聚焦状态与下一层分支之间挡住连线、逼出绕行交叉。
					for (int v : comp)
						internalRank[v] = 0;
					compHeight[ci] = 1;
					continue;
				}
				const int m = int(comp.size());
				QHash<int, int> local;
				for (int i = 0; i < m; ++i)
					local.insert(comp.at(i), i);
				QVector<QVector<int>> cadj(m);
				for (int i = 0; i < m; ++i) {
					for (int w : adj.at(comp.at(i))) {
						const auto it = local.constFind(w);
						if (it != local.constEnd())
							cadj[i].append(it.value());
					}
					std::sort(cadj[i].begin(), cadj[i].end());
				}
				QVector<int> color(m, 0);
				QVector<QSet<int>> backEdges(m);
				std::function<void(int)> dfs = [&](int v) {
					color[v] = 1;
					for (int w : cadj.at(v)) {
						if (color.at(w) == 0) {
							dfs(w);
						} else if (color.at(w) == 1) {
							backEdges[v].insert(w);
						}
					}
					color[v] = 2;
				};
				for (int i = 0; i < m; ++i) {
					if (color.at(i) == 0)
						dfs(i);
				}
				QVector<QVector<int>> out(m);
				QVector<int> indeg(m, 0);
				for (int i = 0; i < m; ++i) {
					for (int w : cadj.at(i)) {
						if (backEdges.at(i).contains(w) || out.at(i).contains(w))
							continue;
						out[i].append(w);
						++indeg[w];
					}
				}
				QVector<int> queue;
				for (int i = 0; i < m; ++i) {
					if (indeg.at(i) == 0)
						queue.append(i);
				}
				QVector<int> rank(m, 0);
				for (int head = 0; head < queue.size(); ++head) {
					const int v = queue.at(head);
					for (int w : out.at(v)) {
						rank[w] = std::max(rank.at(w), rank.at(v) + 1);
						if (--indeg[w] == 0)
							queue.append(w);
					}
				}
				int maxRank = 0;
				for (int i = 0; i < m; ++i) {
					internalRank[comp.at(i)] = rank.at(i);
					maxRank = std::max(maxRank, rank.at(i));
				}
				compHeight[ci] = maxRank + 1;
			}
			QVector<QSet<int>> compOut(comps.size());
			QVector<int> compIndeg(comps.size(), 0);
			for (const EdgeGroup &group : groups) {
				if (group.from < 0 || group.from >= nodeCount || group.to < 0
					|| group.to >= nodeCount || group.from == group.to)
					continue;
				const int ca = compOf.at(group.from);
				const int cb = compOf.at(group.to);
				if (ca == cb || compOut[ca].contains(cb))
					continue;
				compOut[ca].insert(cb);
				++compIndeg[cb];
			}
			QVector<int> cq;
			for (int i = 0; i < comps.size(); ++i) {
				if (compIndeg.at(i) == 0)
					cq.append(i);
			}
			QVector<int> compBase(comps.size(), 0);
			for (int head = 0; head < cq.size(); ++head) {
				const int v = cq.at(head);
				for (int w : compOut.at(v)) {
					compBase[w] = std::max(compBase.at(w),
						compBase.at(v) + compHeight.at(v));
					if (--compIndeg[w] == 0)
						cq.append(w);
				}
			}
			QVector<int> layer(nodeCount, 0);
			int maxLayer = 0;
			for (int v = 0; v < nodeCount; ++v) {
				layer[v] = compBase.at(compOf.at(v)) + internalRank.at(v);
				maxLayer = std::max(maxLayer, layer.at(v));
			}
			topRows = QVector<QVector<int>>(maxLayer + 1);
			for (int v = 0; v < nodeCount; ++v)
				topRows[layer.at(v)].append(v);
			topRows.erase(std::remove_if(topRows.begin(), topRows.end(),
				[](const QVector<int> &row) { return row.isEmpty(); }), topRows.end());
		}

		// 去掉空行，保证顶层行宽计算稳定。
		topRows.erase(std::remove_if(topRows.begin(), topRows.end(),
			[](const QVector<int> &row) { return row.isEmpty(); }), topRows.end());
		if (m_focusChildLayout)
			optimizeSccLayerOrder(topRows, groups, nodeCount);

		const qreal contentTop = margin;
		qreal blocksWidth = 0.0;
		QVector<qreal> blockWidths(blockRows.size(), 0.0);
		QVector<int> blockCols(blockRows.size(), 0);
		QVector<qreal> blockHeights(blockRows.size(), 0.0);
		if (usePhaseBlocks) {
			for (int g = 0; g < blockRows.size(); ++g) {
				int cols = 1;
				for (const QVector<int> &row : blockRows.at(g))
					cols = std::max(cols, int(row.size()));
				blockCols[g] = cols;
				const qreal inner = cols * maxWidth + (cols - 1) * boxGap;
				blockWidths[g] = inner + 2 * blockPad;
				const int rowCount = std::max(1, int(blockRows.at(g).size()));
				blockHeights[g] = blockHeader + (rowCount - 1) * rowStep
					+ boxHeight + 22.0;
				blocksWidth += blockWidths.at(g);
				if (g > 0)
					blocksWidth += blockGap;
			}
		}
		int maxTopRowCount = 0;
		for (const QVector<int> &row : topRows)
			maxTopRowCount = std::max(maxTopRowCount, int(row.size()));
		// 兜底层级天然偏竖时（尤其单列长链）转置成横向列，适配宽屏；
		// 阶段框布局仍把少量顶层节点放在阶段框上方。
		const bool transposeTopRows = !usePhaseBlocks && !topRows.isEmpty()
			&& int(topRows.size()) > maxTopRowCount;
		qreal maxTopWidth = 0.0;
		qreal maxTopHeight = 0.0;
		if (transposeTopRows) {
			maxTopWidth = int(topRows.size()) * maxWidth
				+ (int(topRows.size()) - 1) * boxGap;
			maxTopHeight = (maxTopRowCount - 1) * rowStep + boxHeight;
		} else {
			for (const QVector<int> &row : topRows) {
				const int count = int(row.size());
				if (count <= 0)
					continue;
				maxTopWidth = std::max(maxTopWidth,
					count * maxWidth + (count - 1) * boxGap);
			}
			if (!topRows.isEmpty())
				maxTopHeight = (int(topRows.size()) - 1) * rowStep + boxHeight;
		}
		const qreal contentWidth = std::max(blocksWidth, maxTopWidth);
		qreal topSinkY = contentTop;
		if (!topRows.isEmpty())
			topSinkY = contentTop + maxTopHeight;
		const qreal boxesTop = topRows.isEmpty() ? contentTop
			: (topSinkY + topBlockGap);

		// place top rows (other nodes or fallback layers)
		if (transposeTopRows) {
			const qreal topLeft = margin + (contentWidth - maxTopWidth) / 2.0;
			for (int r = 0; r < topRows.size(); ++r) {
				const QVector<int> &column = topRows.at(r);
				const int count = int(column.size());
				if (count <= 0)
					continue;
				const qreal columnHeight = (count - 1) * rowStep + boxHeight;
				const qreal yStart = contentTop + (maxTopHeight - columnHeight) / 2.0;
				for (int c = 0; c < count; ++c) {
					const int nodeIndex = column.at(c);
					NodeGeom node;
					node.graphIndex = nodeIndex;
					node.top = c == 0;
					node.column = r;
					node.rect = QRectF(
						topLeft + r * pitch + (maxWidth - widths.at(nodeIndex)) / 2.0,
						yStart + c * rowStep, widths.at(nodeIndex), boxHeight);
					m_nodes.append(node);
				}
			}
		} else {
			for (int r = 0; r < topRows.size(); ++r) {
				const QVector<int> &row = topRows.at(r);
				const int count = int(row.size());
				if (count <= 0)
					continue;
				const qreal rowWidth = count * maxWidth + (count - 1) * boxGap;
				const qreal rowLeft = margin + (contentWidth - rowWidth) / 2.0;
				const qreal y = contentTop + r * rowStep;
				for (int c = 0; c < count; ++c) {
					const int nodeIndex = row.at(c);
					NodeGeom node;
					node.graphIndex = nodeIndex;
					node.top = r == 0;
					node.column = c;
					node.rect = QRectF(rowLeft + c * pitch
						+ (maxWidth - widths.at(nodeIndex)) / 2.0,
						y, widths.at(nodeIndex), boxHeight);
					m_nodes.append(node);
				}
			}
		}

		if (usePhaseBlocks) {
			qreal blockLeft = margin + (contentWidth - blocksWidth) / 2.0;
			for (int g = 0; g < blockRows.size(); ++g) {
				const qreal inner = blockCols.at(g) * maxWidth
					+ (blockCols.at(g) - 1) * boxGap;
				for (int r = 0; r < blockRows.at(g).size(); ++r) {
					const QVector<int> &row = blockRows.at(g).at(r);
					const int count = int(row.size());
					if (count <= 0)
						continue;
					const qreal rowWidth = count * maxWidth + (count - 1) * boxGap;
					const qreal rowLeft = blockLeft + blockPad + (inner - rowWidth) / 2.0;
					const qreal y = boxesTop + blockHeader + r * rowStep;
					for (int c = 0; c < count; ++c) {
						const int nodeIndex = row.at(c);
						NodeGeom node;
						node.graphIndex = nodeIndex;
						node.top = false;
						node.column = c;
						node.rect = QRectF(rowLeft + c * pitch
							+ (maxWidth - widths.at(nodeIndex)) / 2.0,
							y, widths.at(nodeIndex), boxHeight);
						m_nodes.append(node);
					}
				}
				GroupBox box;
				box.rect = QRectF(blockLeft, boxesTop, blockWidths.at(g),
					blockHeights.at(g));
				box.title = blockTitles.at(g);
				m_groupBoxes.append(box);
				blockLeft += blockWidths.at(g) + blockGap;
			}
		}

		if (m_nodes.isEmpty())
			return false;

		QRectF bounds;
		for (const NodeGeom &node : m_nodes)
			bounds = bounds.isNull() ? node.rect : bounds.united(node.rect);
		for (const GroupBox &box : m_groupBoxes)
			bounds = bounds.isNull() ? box.rect : bounds.united(box.rect);

		// 边路由：自环直接跳过（SCC 布局不画自环）；同一 (from,to) 的多个条件合并成一条线。
		QMap<QPair<int, int>, QVector<int>> pairEdges;
		for (int i = 0; i < groups.size(); ++i) {
			const EdgeGroup &group = groups.at(i);
			if (group.from < 0 || group.from >= nodeCount || group.to < 0
				|| group.to >= nodeCount || group.from == group.to)
				continue;
			const QPair<int, int> key(qMin(group.from, group.to), qMax(group.from, group.to));
			pairEdges[key].append(i);
		}
		const auto pairPosition = [&](int groupIndex, int *count) {
			const EdgeGroup &group = groups.at(groupIndex);
			const QPair<int, int> key(qMin(group.from, group.to), qMax(group.from, group.to));
			const QVector<int> list = pairEdges.value(key);
			if (count)
				*count = int(list.size());
			return int(list.indexOf(groupIndex));
		};
		const auto laneOffset = [&](int groupIndex) {
			int count = 0;
			const int pos = pairPosition(groupIndex, &count);
			if (count <= 1)
				return 0.0;
			return (pos - (count - 1) / 2.0) * 10.0;
		};
		const auto appendPathSamples = [](const QPainterPath &path) {
			QVector<QPointF> samples;
			samples.reserve(33);
			for (int s = 0; s <= 32; ++s)
				samples.append(path.pointAtPercent(s / 32.0));
			return samples;
		};
		const auto countNodeHits = [&](const QVector<QPointF> &samples) {
			int hits = 0;
			for (int s = 1; s < 31; ++s) {
				const QPointF point = samples.at(s);
				for (const NodeGeom &node : m_nodes) {
					if (node.rect.adjusted(1, 1, -1, -1).contains(point)) {
						++hits;
						break;
					}
				}
			}
			return hits;
		};
		const auto closeSampleCount = [&](const QVector<QPointF> &samples,
			const QVector<QVector<QPointF>> &placed) {
			int close = 0;
			for (const QVector<QPointF> &other : placed) {
				for (int s = 2; s < 31; s += 2) {
					qreal best = 1e9;
					for (int k = 0; k + 1 < other.size(); ++k) {
						best = std::min(best,
							distanceToSegment(samples.at(s), other.at(k),
								other.at(k + 1)));
						if (best < 6.0)
							break;
					}
					if (best < 6.0)
						++close;
				}
			}
			return close;
		};
		const auto crossingSampleCount = [](const QVector<QPointF> &samples,
			const QVector<QVector<QPointF>> &placed) {
			const auto cross = [](const QPointF &p, const QPointF &q,
				const QPointF &r) {
				return (q.x() - p.x()) * (r.y() - p.y())
					- (q.y() - p.y()) * (r.x() - p.x());
			};
			const auto properCross = [&](const QPointF &a, const QPointF &b,
				const QPointF &c, const QPointF &d) {
				const qreal o1 = cross(a, b, c);
				const qreal o2 = cross(a, b, d);
				const qreal o3 = cross(c, d, a);
				const qreal o4 = cross(c, d, b);
				constexpr qreal eps = 1e-6;
				return ((o1 > eps && o2 < -eps) || (o1 < -eps && o2 > eps))
					&& ((o3 > eps && o4 < -eps) || (o3 < -eps && o4 > eps));
			};
			int count = 0;
			for (const QVector<QPointF> &other : placed) {
				for (int i = 1; i + 2 < samples.size(); ++i) {
					for (int k = 1; k + 2 < other.size(); ++k) {
						if (properCross(samples.at(i), samples.at(i + 1),
								other.at(k), other.at(k + 1)))
							++count;
					}
				}
			}
			return count;
		};

		bool singleColumn = true;
		if (!m_nodes.isEmpty()) {
			const qreal firstX = m_nodes.first().rect.center().x();
			for (const NodeGeom &node : m_nodes) {
				if (std::abs(node.rect.center().x() - firstX) > 2.0) {
					singleColumn = false;
					break;
				}
			}
		}

		if (singleColumn) {
			qreal globalLeft = 1e9;
			qreal globalRight = -1e9;
			for (const NodeGeom &node : m_nodes) {
				globalLeft = std::min(globalLeft, node.rect.left());
				globalRight = std::max(globalRight, node.rect.right());
			}
			QVector<bool> isDetour(groups.size(), false);
			QVector<int> detourList;
			for (int i = 0; i < groups.size(); ++i) {
				const EdgeGroup &group = groups.at(i);
				if (group.from < 0 || group.from >= nodeCount || group.to < 0
					|| group.to >= nodeCount || group.from == group.to)
					continue;
				const NodeGeom *fromNode = nodeForGraphIndex(group.from);
				const NodeGeom *toNode = nodeForGraphIndex(group.to);
				if (!fromNode || !toNode)
					continue;
				bool crossesNode = false;
				for (int s = 1; s < 32 && !crossesNode; ++s) {
					const QPointF point = fromNode->rect.center()
						+ (toNode->rect.center() - fromNode->rect.center())
							* (s / 32.0);
					for (const NodeGeom &node : m_nodes) {
						if (node.graphIndex == group.from || node.graphIndex == group.to)
							continue;
						if (node.rect.adjusted(1, 1, -1, -1).contains(point)) {
							crossesNode = true;
							break;
						}
					}
				}
				if (crossesNode) {
					isDetour[i] = true;
					detourList.append(i);
				}
			}

			std::sort(detourList.begin(), detourList.end(), [&](int a, int b) {
				const EdgeGroup &ga = groups.at(a);
				const EdgeGroup &gb = groups.at(b);
				const NodeGeom *fa = nodeForGraphIndex(ga.from);
				const NodeGeom *ta = nodeForGraphIndex(ga.to);
				const NodeGeom *fb = nodeForGraphIndex(gb.from);
				const NodeGeom *tb = nodeForGraphIndex(gb.to);
				const qreal da = fa && ta ? std::abs(fa->rect.center().y()
					- ta->rect.center().y()) : 0.0;
				const qreal db = fb && tb ? std::abs(fb->rect.center().y()
					- tb->rect.center().y()) : 0.0;
				if (!qFuzzyCompare(da + 1.0, db + 1.0))
					return da > db;
				return a < b;
			});
			QVector<int> detourSide(groups.size(), -1);
			QVector<QVector<QPair<qreal, qreal>>> sideIntervals(2);
			for (int i : detourList) {
				const EdgeGroup &group = groups.at(i);
				const NodeGeom *fromNode = nodeForGraphIndex(group.from);
				const NodeGeom *toNode = nodeForGraphIndex(group.to);
				const qreal lo = std::min(fromNode->rect.center().y(),
					toNode->rect.center().y());
				const qreal hi = std::max(fromNode->rect.center().y(),
					toNode->rect.center().y());
				int conflicts[2] = {0, 0};
				for (int side = 0; side < 2; ++side) {
					for (const auto &interval : sideIntervals.at(side)) {
						if (lo <= interval.second + 12.0 && hi >= interval.first - 12.0)
							++conflicts[side];
					}
				}
				const int side = conflicts[0] <= conflicts[1] ? 0 : 1;
				detourSide[i] = side;
				sideIntervals[side].append(qMakePair(lo, hi));
			}
			QVector<qreal> railX(groups.size(), 0.0);
			for (int side = 0; side < 2; ++side) {
				QVector<int> edges;
				for (int i : detourList) {
					if (detourSide.at(i) == side)
						edges.append(i);
				}
				std::sort(edges.begin(), edges.end(), [&](int a, int b) {
					const EdgeGroup &ga = groups.at(a);
					const EdgeGroup &gb = groups.at(b);
					const NodeGeom *fa = nodeForGraphIndex(ga.from);
					const NodeGeom *ta = nodeForGraphIndex(ga.to);
					const NodeGeom *fb = nodeForGraphIndex(gb.from);
					const NodeGeom *tb = nodeForGraphIndex(gb.to);
					const qreal la = std::min(fa->rect.center().y(), ta->rect.center().y());
					const qreal lb = std::min(fb->rect.center().y(), tb->rect.center().y());
					if (!qFuzzyCompare(la + 1.0, lb + 1.0))
						return la < lb;
					return a < b;
				});
				QVector<qreal> trackEnds;
				for (int i : edges) {
					const EdgeGroup &group = groups.at(i);
					const NodeGeom *fromNode = nodeForGraphIndex(group.from);
					const NodeGeom *toNode = nodeForGraphIndex(group.to);
					const qreal lo = std::min(fromNode->rect.center().y(),
						toNode->rect.center().y());
					const qreal hi = std::max(fromNode->rect.center().y(),
						toNode->rect.center().y());
					int chosen = -1;
					for (int t = 0; t < trackEnds.size(); ++t) {
						if (lo > trackEnds.at(t) + 16.0) {
							chosen = t;
							break;
						}
					}
					if (chosen < 0) {
						chosen = int(trackEnds.size());
						trackEnds.append(hi);
					} else {
						trackEnds[chosen] = hi;
					}
					railX[i] = side == 0
						? globalLeft - 28.0 - chosen * 16.0
						: globalRight + 28.0 + chosen * 16.0;
				}
			}

			struct SideEndpoint {
				int edgeIndex = -1;
				bool atFrom = false;
			};
			QHash<int, QVector<SideEndpoint>> sidePorts;
			for (int i : detourList) {
				const EdgeGroup &group = groups.at(i);
				const int side = detourSide.at(i);
				const NodeGeom *fromNode = nodeForGraphIndex(group.from);
				const NodeGeom *toNode = nodeForGraphIndex(group.to);
				SideEndpoint fromRef;
				fromRef.edgeIndex = i;
				fromRef.atFrom = true;
				sidePorts[fromNode->graphIndex * 2 + side].append(fromRef);
				SideEndpoint toRef;
				toRef.edgeIndex = i;
				toRef.atFrom = false;
				sidePorts[toNode->graphIndex * 2 + side].append(toRef);
			}
			QVector<qreal> portY(groups.size() * 2, 0.0);
			for (auto it = sidePorts.begin(); it != sidePorts.end(); ++it) {
				QVector<SideEndpoint> list = it.value();
				const int graphIndex = it.key() / 2;
				const NodeGeom *node = nodeForGraphIndex(graphIndex);
				if (!node)
					continue;
				std::sort(list.begin(), list.end(),
					[&](const SideEndpoint &a, const SideEndpoint &b) {
						const EdgeGroup &ga = groups.at(a.edgeIndex);
						const EdgeGroup &gb = groups.at(b.edgeIndex);
						const NodeGeom *oa = a.atFrom ? nodeForGraphIndex(ga.to)
							: nodeForGraphIndex(ga.from);
						const NodeGeom *ob = b.atFrom ? nodeForGraphIndex(gb.to)
							: nodeForGraphIndex(gb.from);
						const qreal ay = oa ? oa->rect.center().y() : 0.0;
						const qreal by = ob ? ob->rect.center().y() : 0.0;
						if (!qFuzzyCompare(ay + 1.0, by + 1.0))
							return ay < by;
						if (a.edgeIndex != b.edgeIndex)
							return a.edgeIndex < b.edgeIndex;
						return a.atFrom && !b.atFrom;
					});
				const int count = int(list.size());
				const qreal usable = std::max<qreal>(12.0, node->rect.height() - 16.0);
				for (int rank = 0; rank < count; ++rank) {
					const SideEndpoint &ref = list.at(rank);
					const qreal offset = count == 1 ? 0.0
						: -usable / 2.0 + usable * rank / qreal(count - 1);
					portY[ref.edgeIndex * 2 + (ref.atFrom ? 0 : 1)] =
						node->rect.center().y() + offset;
				}
			}

			for (int i = 0; i < groups.size(); ++i) {
				const EdgeGroup &group = groups.at(i);
				if (group.from < 0 || group.from >= nodeCount || group.to < 0
					|| group.to >= nodeCount || group.from == group.to)
					continue;
				const NodeGeom *fromNode = nodeForGraphIndex(group.from);
				const NodeGeom *toNode = nodeForGraphIndex(group.to);
				if (!fromNode || !toNode)
					continue;
				QPainterPath path;
				if (isDetour.at(i)) {
					const int side = detourSide.at(i);
					const qreal x = railX.at(i);
					const QPointF start(side == 0 ? fromNode->rect.left()
							: fromNode->rect.right(),
						portY.at(i * 2));
					const QPointF end(side == 0 ? toNode->rect.left()
							: toNode->rect.right(),
						portY.at(i * 2 + 1));
					QVector<QPointF> points;
					points << start << QPointF(x, start.y())
						<< QPointF(x, end.y()) << end;
					appendRoundedPolyline(path, points, 8.0);
				} else {
					int pairCount = 0;
					const int pairPos = pairPosition(i, &pairCount);
					const qreal offset = pairCount > 1
						? (pairPos - (pairCount - 1) / 2.0) * 20.0 : 0.0;
					const QPointF start = rectBoundaryPoint(fromNode->rect,
						fromNode->rect.center(), toNode->rect.center()) + QPointF(offset, 0);
					const QPointF end = rectBoundaryPoint(toNode->rect,
						toNode->rect.center(), fromNode->rect.center()) + QPointF(offset, 0);
					path.moveTo(start);
					path.lineTo(end);
				}
				EdgeGeom geom;
				geom.index = group.members.first();
				geom.members = group.members;
				geom.path = path;
				geom.color = moduleLineColorAt(group.from);
				geom.number = geom.index + 1;
				m_edges.append(geom);
				bounds = bounds.united(path.controlPointRect());
			}
		} else {
			QVector<QVector<QPointF>> placedSamples;
			for (int i = 0; i < groups.size(); ++i) {
				const EdgeGroup &group = groups.at(i);
				if (group.from < 0 || group.from >= nodeCount || group.to < 0
					|| group.to >= nodeCount || group.from == group.to)
					continue;
				const NodeGeom *fromNode = nodeForGraphIndex(group.from);
				const NodeGeom *toNode = nodeForGraphIndex(group.to);
				if (!fromNode || !toNode)
					continue;
				const QPointF centerA = fromNode->rect.center();
				const QPointF centerB = toNode->rect.center();
				const QLineF centerLine(centerA, centerB);
				const qreal length = centerLine.length();
				QPointF perpendicular = length > 0
					? QPointF(-(centerB.y() - centerA.y()) / length,
						(centerB.x() - centerA.x()) / length)
					: QPointF(0, 1);
				const QPointF centerMiddle = (centerA + centerB) / 2.0;
				const QPointF straightStart = rectBoundaryPoint(fromNode->rect,
					centerA, centerB);
				const QPointF straightEnd = rectBoundaryPoint(toNode->rect,
					centerB, centerA);
				const qreal lane = laneOffset(i);
				const qreal baseBow = 54.0 + std::abs(lane) * 1.2;
				QVector<qreal> bows;
				bows << 0.0 << baseBow << -baseBow << baseBow + 44.0
					<< -(baseBow + 44.0) << baseBow + 98.0 << -(baseBow + 98.0)
					<< baseBow + 168.0 << -(baseBow + 168.0)
					<< baseBow + 250.0 << -(baseBow + 250.0)
					<< baseBow + 380.0 << -(baseBow + 380.0)
					<< baseBow + 560.0 << -(baseBow + 560.0)
					<< baseBow + 760.0 << -(baseBow + 760.0);
				QPainterPath bestPath;
				QVector<QPointF> bestSamples;
				double bestScore = 1e18;
				int bestHits = std::numeric_limits<int>::max();
				for (int candidate = 0; candidate < bows.size(); ++candidate) {
					const qreal bow = bows.at(candidate) + lane * 2.0;
					QPointF start = straightStart;
					QPointF end = straightEnd;
					QPointF control = centerMiddle;
					if (std::abs(bow) < 0.01) {
						control = centerMiddle;
					} else {
						control = centerMiddle + perpendicular * bow;
						// 端点朝向控制点出框，避免大弧度曲线一离开边界又切回源/目标框。
						start = rectBoundaryPoint(fromNode->rect, centerA, control);
						end = rectBoundaryPoint(toNode->rect, centerB, control);
					}
					QPainterPath path;
					path.moveTo(start);
					if (std::abs(bow) < 0.01)
						path.lineTo(end);
					else
						path.quadTo(control, end);
					const QVector<QPointF> samples = appendPathSamples(path);
					const int hits = countNodeHits(samples);
					if (hits > bestHits)
						continue;
					const int close = closeSampleCount(samples, placedSamples);
					const int crossings = m_focusChildLayout
						? crossingSampleCount(samples, placedSamples) : 0;
					// 穿框必须绝对优先于避让其他线，否则密集图里接近 penalties 累积会盖过 box hits；
					// 聚焦重绘子图的选线再把与已布线的真实交叉作为高优先级惩罚。
					const double score = hits * 1.0e9 + crossings * 12000.0
						+ close * 300.0 + candidate * 4.0
						+ std::abs(bows.at(candidate)) * 0.2;
					if (bestSamples.isEmpty() || score < bestScore) {
						bestScore = score;
						bestHits = hits;
						bestPath = path;
						bestSamples = samples;
					}
				}
				if (bestPath.isEmpty()) {
					bestPath.moveTo(straightStart);
					bestPath.lineTo(straightEnd);
					bestSamples = appendPathSamples(bestPath);
				}
				placedSamples.append(bestSamples);
				EdgeGeom geom;
				geom.index = group.members.first();
				geom.members = group.members;
				geom.path = bestPath;
				geom.color = moduleLineColorAt(group.from);
				geom.number = geom.index + 1;
				m_edges.append(geom);
				bounds = bounds.united(bestPath.controlPointRect());
			}
		}

		QVector<QRectF> nodeObstacles;
		for (const NodeGeom &node : m_nodes)
			nodeObstacles << node.rect.adjusted(-6, -6, 6, 6);
		QVector<QRectF> occupied = nodeObstacles;
		QVector<QRectF> badgeRects;
		QHash<int, QVector<QPointF>> edgeSamples;
		for (const EdgeGeom &edge : m_edges) {
			QVector<QPointF> points;
			points.reserve(33);
			for (int s = 0; s <= 32; ++s)
				points.append(edge.path.pointAtPercent(s / 32.0));
			edgeSamples.insert(edge.index, points);
		}
		for (EdgeGeom &edge : m_edges) {
			EdgeGroup group;
			group.members = edge.members;
			const QFont labelFont = uiFont(11);
			const QString condition = groupConditionText(group);
			const bool numbered = groupNumbered(group);
			edge.numbered = numbered;
			if (numbered) {
				constexpr qreal kRadius = 9.5;
				constexpr qreal kLineTarget = 28.0;
				QPointF bestPoint;
				qreal bestClearance = -1;
				qreal bestMidDistance = 1e9;
				for (int pass = 0; pass < 2 && bestClearance < 0; ++pass) {
					for (int step = 4; step <= 28; ++step) {
						const qreal percent = step / 32.0;
						const QPointF point = edgeSamples.value(edge.index).at(step);
						const QRectF rect(point.x() - kRadius, point.y() - kRadius,
							kRadius * 2, kRadius * 2);
						bool blocked = false;
						for (const QRectF &obstacle : nodeObstacles) {
							if (rect.intersects(obstacle)) {
								blocked = true;
								break;
							}
						}
						if (blocked)
							continue;
						if (pass == 0) {
							for (const QRectF &badge : badgeRects) {
								if (rect.adjusted(-16, -16, 16, 16).intersects(badge)) {
									blocked = true;
									break;
								}
							}
						}
						if (blocked)
							continue;
						qreal clearance = 1e9;
						for (const EdgeGeom &other : m_edges) {
							if (other.index == edge.index)
								continue;
							const QVector<QPointF> &points =
								edgeSamples.value(other.index);
							for (int k = 0; k + 2 < points.size(); k += 2) {
								clearance = std::min(clearance,
									distanceToSegment(point, points.at(k),
										points.at(k + 2)));
							}
						}
						const qreal midDistance = std::abs(percent - 0.5);
						const bool better = bestClearance < 0
							|| (clearance >= kLineTarget
								&& (bestClearance < kLineTarget
									|| midDistance < bestMidDistance))
							|| (clearance < kLineTarget && bestClearance < kLineTarget
								&& clearance > bestClearance);
						if (better) {
							bestPoint = point;
							bestClearance = clearance;
							bestMidDistance = midDistance;
						}
					}
				}
				if (bestClearance < 0)
					bestPoint = edgeSamples.value(edge.index).at(16);
				edge.labelRect = QRectF(bestPoint.x() - kRadius,
					bestPoint.y() - kRadius, kRadius * 2, kRadius * 2);
				edge.labelPoint = bestPoint;
				edge.lines = QStringList{QString::number(edge.number)};
				badgeRects << edge.labelRect;
				occupied << edge.labelRect.adjusted(-16, -16, 16, 16);
			} else {
				edge.lines = wrapText(condition, labelFont, 210);
				const QFontMetricsF metrics(labelFont);
				qreal width = 0;
				for (const QString &line : edge.lines)
					width = std::max(width, metrics.horizontalAdvance(line));
				const qreal height = edge.lines.size() * metrics.height() + 6;
				QVector<QRectF> candidates;
				for (int step : {16, 12, 20, 9, 23}) {
					const QPointF center = edgeSamples.value(edge.index).at(step);
					candidates << QRectF(center.x() - width / 2 - 6,
						center.y() - height / 2, width + 12, height);
				}
				edge.labelRect = freeLabelRect(candidates, occupied);
				edge.labelPoint = edge.labelRect.center();
				occupied << edge.labelRect.adjusted(-3, -3, 3, 3);
			}
			bounds = bounds.united(edge.labelRect);
			bounds = bounds.united(edge.path.controlPointRect());
		}

		bounds = bounds.adjusted(-24, -24, 24, 24);
		m_legendTop = bounds.bottom() + 22;
		bounds.setBottom(m_legendTop + 22);
		m_bounds = withLegendHintWidth(bounds);
		m_sccActive = true;
		return true;
	}

	void fitTransform()
	{
		m_fitScale = 1.0;
		m_fitOffset = QPointF();
		if (!m_bounds.isNull() && width() > 0 && height() > 0) {
			const qreal sx = width() / m_bounds.width();
			const qreal sy = height() / m_bounds.height();
			m_fitScale = std::clamp(std::min(sx, sy), 0.25, 1.25);
			m_fitOffset = QPointF(width() / 2.0 - m_bounds.center().x() * m_fitScale,
				height() / 2.0 - m_bounds.center().y() * m_fitScale);
		}
		m_scale = m_fitScale * m_zoom;
		m_offset = m_fitOffset + m_pan;
	}

	QRectF freeLabelRect(const QVector<QRectF> &bases, const QVector<QRectF> &occupied) const
	{
		static const QPointF offsets[] = {
			QPointF(0, 0), QPointF(0, -22), QPointF(0, 22),
			QPointF(0, -42), QPointF(0, 42), QPointF(-70, 0), QPointF(70, 0),
			QPointF(0, -64), QPointF(0, 64), QPointF(-96, 0), QPointF(96, 0),
			QPointF(-64, -32), QPointF(64, 32), QPointF(-64, 32), QPointF(64, -32)
		};
		for (const QRectF &base : bases) {
			for (const QPointF &offset : offsets) {
				const QRectF candidate = base.translated(offset);
				bool clash = false;
				for (const QRectF &rect : occupied) {
					if (candidate.intersects(rect)) {
						clash = true;
						break;
					}
				}
				if (!clash)
					return candidate;
			}
		}
		return bases.isEmpty() ? QRectF() : bases.first();
	}

	qreal pathDistance(const QPainterPath &path, const QPointF &point) const
	{
		if (path.isEmpty())
			return 1e9;
		qreal best = 1e9;
		QPointF previous = path.pointAtPercent(0.0);
		constexpr int kSamples = 48;
		for (int i = 1; i <= kSamples; ++i) {
			const QPointF current = path.pointAtPercent(i / qreal(kSamples));
			best = std::min(best, distanceToSegment(point, previous, current));
			previous = current;
		}
		return best;
	}

	const NodeGeom *nodeForGraphIndex(int graphIndex) const
	{
		for (const NodeGeom &node : m_nodes) {
			if (node.graphIndex == graphIndex)
				return &node;
		}
		return nullptr;
	}

	void drawNode(QPainter &painter, const NodeGeom &node) const
	{
		const hdl::StateNode &state = m_graph.nodes.at(node.graphIndex);
		painter.setPen(QPen(m_colors.border, 1.1));
		painter.setBrush(m_colors.panel);
		painter.drawRoundedRect(node.rect, 16, 16);
		// 聚焦光晕的圆角半径按 16 + 外扩距离计算，保持同心。
		const QFont nameFont = uiFont(15, true);
		const QFont valueFont = uiFont(12);
		const QFont smallFont = uiFont(10);
		const QFontMetricsF nameMetrics(nameFont);
		const QFontMetricsF valueMetrics(valueFont);
		const QFontMetricsF smallMetrics(smallFont);
		qreal right = node.rect.right() - 12;
		if (!state.tag.isEmpty()) {
			const qreal tagWidth = smallMetrics.horizontalAdvance(state.tag);
			painter.setFont(smallFont);
			painter.setPen(m_colors.muted);
			painter.drawText(QRectF(node.rect.right() - 12 - tagWidth,
				node.rect.top(), tagWidth, node.rect.height()),
				Qt::AlignRight | Qt::AlignVCenter, state.tag);
			right -= tagWidth + 8;
		}
		const bool showValue = m_showValues && !state.value.isEmpty();
		const qreal left = node.rect.left() + 12;
		const qreal lineWidth = std::max<qreal>(0.0, right - left);
		const qreal gap = showValue ? 6.0 : 0.0;
		const qreal valueWidth = showValue
			? valueMetrics.horizontalAdvance(state.value) : 0.0;
		const qreal nameLimit = std::max<qreal>(0.0,
			lineWidth - (showValue ? valueWidth + gap : 0.0));
		QString shown = state.name;
		if (nameMetrics.horizontalAdvance(shown) > nameLimit)
			shown = nameMetrics.elidedText(shown, Qt::ElideRight, nameLimit);
		const qreal nameWidth = nameMetrics.horizontalAdvance(shown);
		painter.setFont(nameFont);
		painter.setPen(m_colors.text);
		painter.drawText(QRectF(left, node.rect.top(), nameWidth,
			node.rect.height()), Qt::AlignLeft | Qt::AlignVCenter, shown);
		if (showValue) {
			const qreal valueX = left + nameWidth + gap;
			const qreal available = std::max<qreal>(0.0, right - valueX);
			QString shownValue = state.value;
			if (valueMetrics.horizontalAdvance(shownValue) > available)
				shownValue = valueMetrics.elidedText(shownValue, Qt::ElideRight,
					available);
			painter.setFont(valueFont);
			painter.setPen(m_colors.blue);
			painter.drawText(QRectF(valueX, node.rect.top(), available,
				node.rect.height()), Qt::AlignLeft | Qt::AlignVCenter,
				shownValue);
		}
	}

	void drawEdgeLabel(QPainter &painter, const EdgeGeom &edge) const
	{
		if (edge.numbered) {
			const bool selected = edge.index == m_selected;
			const QPointF center = edge.labelRect.center();
			const qreal radius = edge.labelRect.width() / 2;
			painter.setPen(QPen(edge.color, 1.4));
			painter.setBrush(selected ? edge.color : m_colors.panel);
			painter.drawEllipse(center, radius, radius);
			painter.setPen(selected ? m_colors.panel : edge.color);
			painter.setFont(uiFont(10, true));
			painter.drawText(edge.labelRect, Qt::AlignCenter,
				QString::number(edge.number));
			return;
		}
		painter.setPen(Qt::NoPen);
		painter.setBrush(m_colors.background);
		painter.drawRoundedRect(edge.labelRect, 3, 3);
		painter.setFont(uiFont(11));
		painter.setPen(edge.color);
		QFontMetricsF metrics(painter.font());
		const qreal lineHeight = metrics.height();
		qreal y = edge.labelRect.top() + 3;
		for (const QString &line : edge.lines) {
			painter.drawText(QRectF(edge.labelRect.left() + 6, y,
				edge.labelRect.width() - 12, lineHeight),
				Qt::AlignCenter, line);
			y += lineHeight;
		}
	}

	QRectF withLegendHintWidth(const QRectF &bounds) const
	{
		const QFontMetricsF metrics(uiFont(10));
		qreal width = 8.0;
		width += 32.0 + metrics.horizontalAdvance(QStringLiteral("线色 = 源状态")) + 22.0;
		width += 32.0 + metrics.horizontalAdvance(QStringLiteral("同一状态同色")) + 22.0;
		width += metrics.horizontalAdvance(QStringLiteral("左键拖动平移 · 滚轮缩放 · 右键复原"));
		QRectF result = bounds;
		if (result.width() < width + 12.0)
			result.setWidth(width + 12.0);
		return result;
	}

	void drawLegend(QPainter &painter) const
	{
		painter.save();
		painter.setFont(uiFont(10));
		const QFontMetricsF metrics(painter.font());
		const qreal baseline = height() - 10.0 - metrics.descent();
		const qreal lineY = baseline - metrics.ascent() / 2.0;
		qreal x = 12.0;
		const auto sample = [&](const QColor &color, const QString &text) {
			painter.setPen(QPen(color, 2));
			painter.drawLine(QPointF(x, lineY), QPointF(x + 26, lineY));
			painter.setPen(m_colors.muted);
			painter.drawText(QPointF(x + 32, baseline), text);
			x += 32 + metrics.horizontalAdvance(text) + 22;
		};
		sample(moduleLineColorAt(0), QStringLiteral("线色 = 源状态"));
		sample(moduleLineColorAt(1), QStringLiteral("同一状态同色"));
		const QString hint = QStringLiteral("左键拖动平移 · 滚轮缩放 · 右键复原");
		const qreal available = width() - 12.0 - x;
		if (available > 0.0) {
			painter.setPen(m_colors.muted);
			painter.drawText(QPointF(x, baseline),
				metrics.elidedText(hint, Qt::ElideRight, available));
		}
		painter.restore();
	}

	int nodeAt(const QPointF &logical) const
	{
		for (const NodeGeom &node : m_nodes) {
			if (node.rect.contains(logical))
				return node.graphIndex;
		}
		return -1;
	}

	int edgeAt(const QPointF &logical) const
	{
		for (const EdgeGeom &edge : m_edges) {
			if (edge.labelRect.contains(logical))
				return edge.index;
		}
		qreal bestDistance = 1e9;
		int bestEdge = -1;
		for (const EdgeGeom &edge : m_edges) {
			qreal distance = 1e9;
			for (int i = 0; i <= 48; ++i) {
				const QPointF point = edge.path.pointAtPercent(i / 48.0);
				distance = std::min(distance, QLineF(point, logical).length());
			}
			if (distance <= 8.0 / std::max(0.3, m_scale)
				&& distance < bestDistance) {
				bestDistance = distance;
				bestEdge = edge.index;
			}
		}
		return bestEdge;
	}

	int hitTest(const QPoint &pos)
	{
		fitTransform();
		const QPointF logical = (pos - m_offset) / m_scale;
		if (nodeAt(logical) >= 0)
			return 1;
		if (edgeAt(logical) >= 0)
			return 2;
		return -1;
	}

	hdl::StateGraph m_graph;
	QString m_themeId;
	CanvasColors m_colors;
	int m_conditionMode = StateGraphView::Indexed;
	int m_layoutMode = StateGraphView::LoopLayout;
	bool m_loopActive = false;
	int m_simpleCrossings = 0;
	int m_simpleBridges = 0;
	int m_simpleOverlaps = 0;
	int m_focusNode = -1;
	int m_focusStep = 0;
	bool m_focusRelayout = true;
	bool m_focusLayoutActive = false;
	bool m_savedLayoutValid = false;
	/// 聚焦重绘的临时子图布局：SCC 兜底同分量并排、层内抗交叉排序、选线惩罚交叉。
	bool m_focusChildLayout = false;
	int m_sccActive = false;
	bool m_showValues = true;
	int m_selected = -1;
	int m_lastClickNode = -1;
	QVector<NodeGeom> m_savedNodes;
	QVector<EdgeGeom> m_savedEdges;
	QVector<GroupBox> m_savedGroupBoxes;
	QRectF m_savedBounds;
	qreal m_savedLegendTop = 0;
	qreal m_scale = 1.0;
	qreal m_fitScale = 1.0;
	qreal m_zoom = 1.0;
	QPointF m_offset;
	QPointF m_fitOffset;
	QPointF m_pan;
	bool m_panning = false;
	QPointF m_panStart;
	QPointF m_panStartGlobal;
	bool m_leftPressed = false;
	bool m_leftDragging = false;
	QPoint m_leftPressPos;
	QPoint m_leftPressGlobal;
	QPointF m_leftPressPan;
	QRectF m_bounds;
	qreal m_legendTop = 0;
	QVector<GroupBox> m_groupBoxes;
	QVector<NodeGeom> m_nodes;
	QVector<EdgeGeom> m_edges;
};

StateGraphView::StateGraphView(const hdl::StateGraph &graph, const QString &filePath,
	const QString &themeId, QWidget *parent)
	: QWidget(parent), m_graph(graph), m_filePath(filePath), m_themeId(themeId)
{
	setObjectName(QStringLiteral("stateGraphView"));
	setWindowFlags(Qt::Tool | Qt::FramelessWindowHint);
	setMinimumSize(760, 400);
	setFocusPolicy(Qt::StrongFocus);
	setAttribute(Qt::WA_DeleteOnClose, false);
	buildUi();
	updateColors();
	updateTitle();
	if (isDenseStateGraph(m_graph))
		m_layoutCombo->setCurrentIndex(SccLayout);
	if (QScreen *screen = QGuiApplication::screenAt(QCursor::pos()))
		resize(std::min(1080, screen->availableGeometry().width() - 80),
			std::min(700, screen->availableGeometry().height() - 80));
	else
		resize(1000, 660);
}

StateGraphView::~StateGraphView()
{
	installDismissFilter(false);
}

void StateGraphView::buildUi()
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);

	m_header = new QFrame(this);
	m_header->setObjectName(QStringLiteral("stateGraphHeader"));
	m_header->installEventFilter(this);
	auto *headerLayout = new QVBoxLayout(m_header);
	headerLayout->setContentsMargins(12, 5, 8, 5);
	headerLayout->setSpacing(2);

	m_titleRow = new QWidget(m_header);
	m_titleRow->installEventFilter(this);
	auto *titleLayout = new QHBoxLayout(m_titleRow);
	titleLayout->setContentsMargins(0, 0, 0, 0);
	titleLayout->setSpacing(8);
	m_title = new QLabel(m_titleRow);
	m_title->setObjectName(QStringLiteral("stateGraphTitle"));
	QFont titleFont = m_title->font();
	titleFont.setBold(true);
	m_title->setFont(titleFont);
	m_title->setAttribute(Qt::WA_TransparentForMouseEvents, true);
	titleLayout->addWidget(m_title);
	titleLayout->addStretch(1);

	m_pinButton = new QToolButton(m_titleRow);
	m_pinButton->setObjectName(QStringLiteral("stateGraphPin"));
	m_pinButton->setText(QStringLiteral("固定"));
	m_pinButton->setCheckable(true);
	m_pinButton->setAutoRaise(true);
	m_pinButton->setToolTip(QStringLiteral("F2 固定窗口（固定后点击其他位置不关闭）"));
	titleLayout->addWidget(m_pinButton);

	m_expandButton = new QToolButton(m_titleRow);
	m_expandButton->setObjectName(QStringLiteral("stateGraphExpand"));
	m_expandButton->setText(QStringLiteral("放大"));
	m_expandButton->setAutoRaise(true);
	m_expandButton->setToolTip(QStringLiteral("在标签页中打开"));
	titleLayout->addWidget(m_expandButton);

	m_closeButton = new QToolButton(m_titleRow);
	m_closeButton->setObjectName(QStringLiteral("stateGraphClose"));
	m_closeButton->setText(QStringLiteral("×"));
	m_closeButton->setAutoRaise(true);
	m_closeButton->setToolTip(QStringLiteral("关闭（Esc）"));
	titleLayout->addWidget(m_closeButton);

	m_metaRow = new QWidget(m_header);
	m_metaRow->installEventFilter(this);
	auto *metaLayout = new QHBoxLayout(m_metaRow);
	metaLayout->setContentsMargins(0, 0, 0, 0);
	metaLayout->setSpacing(6);
	m_subtitle = new ElidedLabel(m_metaRow);
	m_subtitle->setObjectName(QStringLiteral("stateGraphSubtitle"));
	QFont subtitleFont = m_subtitle->font();
	subtitleFont.setPointSizeF(std::max(7.0, subtitleFont.pointSizeF() - 1.5));
	m_subtitle->setFont(subtitleFont);
	m_subtitle->setAttribute(Qt::WA_TransparentForMouseEvents, true);
	metaLayout->addWidget(m_subtitle);
	metaLayout->addStretch(1);

	auto *layoutLabel = new QLabel(QStringLiteral("布局"), m_metaRow);
	metaLayout->addWidget(layoutLabel);
	m_layoutCombo = new QComboBox(m_metaRow);
	m_layoutCombo->setObjectName(QStringLiteral("stateGraphLayout"));
	m_layoutCombo->addItem(QStringLiteral("简单布局"));
	m_layoutCombo->addItem(QStringLiteral("环路布局"));
	m_layoutCombo->addItem(QStringLiteral("SCC 布局"));
	m_layoutCombo->setCurrentIndex(LoopLayout);
	m_layoutCombo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
	m_layoutCombo->setMinimumWidth(m_layoutCombo->sizeHint().width() + 8);
	m_layoutCombo->setToolTip(QStringLiteral(
		"布局：简单布局 / 环路布局（双环 8 字，无共享边时回退圆环或简单布局） / "
		"SCC 布局（状态多线多时自动采用）；三种布局单击状态框均可聚焦；"
		"画布左键拖动平移、滚轮缩放、右键复原"));
	metaLayout->addWidget(m_layoutCombo);

	m_valuesCheck = new QCheckBox(QStringLiteral("状态值"), m_metaRow);
	m_valuesCheck->setObjectName(QStringLiteral("stateGraphValues"));
	m_valuesCheck->setToolTip(QStringLiteral(
		"在状态名后显示状态参数值（如 IDLE 0），数值用独立颜色；未找到参数定义时不显示"));
	m_valuesCheck->setChecked(true);
	metaLayout->addWidget(m_valuesCheck);

	m_focusRelayoutCheck = new QCheckBox(QStringLiteral("聚焦重绘"), m_metaRow);
	m_focusRelayoutCheck->setObjectName(QStringLiteral("stateGraphFocusRelayout"));
	m_focusRelayoutCheck->setToolTip(QStringLiteral(
		"聚焦时只保留聚焦状态及相连状态与连线，按当前布局重新排布并放大到自适应视图；"
		"关闭则保持原布局只淡化无关项"));
	m_focusRelayoutCheck->setChecked(true);
	metaLayout->addWidget(m_focusRelayoutCheck);

	auto *modeLabel = new QLabel(QStringLiteral("条件"), m_metaRow);
	metaLayout->addWidget(modeLabel);
	m_modeCombo = new QComboBox(m_metaRow);
	m_modeCombo->setObjectName(QStringLiteral("stateGraphMode"));
	m_modeCombo->addItem(QStringLiteral("具体条件"));
	m_modeCombo->addItem(QStringLiteral("序号"));
	m_modeCombo->addItem(QStringLiteral("智能"));
	m_modeCombo->setCurrentIndex(Indexed);
	m_modeCombo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
	m_modeCombo->setMinimumWidth(m_modeCombo->sizeHint().width() + 8);
	m_modeCombo->setToolTip(QStringLiteral(
		"条件显示：具体条件 / 序号 / 智能（短条件写原文，长的用序号）"));
	metaLayout->addWidget(m_modeCombo);

	headerLayout->addWidget(m_titleRow);
	headerLayout->addWidget(m_metaRow);
	layout->addWidget(m_header);

	m_canvas = new StateGraphCanvas(m_graph, m_themeId, this);
	m_canvas->edgeActivated = [this](int edge) {
		if (!m_canvas)
			return;
		if (edge < 0) {
			if (m_selectedCondition != -1) {
				m_selectedCondition = -1;
				emit conditionSelected(-1);
			}
			return;
		}
		m_selectedCondition = edge;
		emit conditionSelected(edge);
	};
	m_canvas->nodeDoubleClicked = [this](int node) {
		if (!m_canvas)
			return;
		clearConditionSelection();
		activateNode(node);
	};
	m_canvas->edgeDoubleClicked = [this](int edge) {
		if (!m_canvas)
			return;
		activateCondition(edge);
	};
	m_canvas->focusChanged = [this] {
		if (!m_canvas)
			return;
		if (m_selectedCondition != -1) {
			m_selectedCondition = -1;
			emit conditionSelected(-1);
		}
		m_canvas->setSelectedEdge(-1);
		emit stateFocusChanged(m_canvas->focusStep() > 0 ? m_canvas->focusNode() : -1);
	};
	layout->addWidget(m_canvas, 1);

	m_sizeGrip = new QSizeGrip(this);
	m_sizeGrip->resize(14, 14);
	m_sizeGrip->raise();

	connect(m_layoutCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
		this, [this](int index) {
			clearInteractionSelection();
			if (m_canvas)
				m_canvas->setLayoutMode(index);
		});
	connect(m_valuesCheck, &QCheckBox::toggled, this, [this](bool checked) {
		if (m_canvas)
			m_canvas->setShowValues(checked);
	});
	connect(m_focusRelayoutCheck, &QCheckBox::toggled, this, [this](bool checked) {
		if (m_canvas)
			m_canvas->setFocusRelayout(checked);
	});
	connect(m_modeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
		this, [this](int index) {
			clearInteractionSelection();
			if (m_canvas)
				m_canvas->setConditionMode(index);
		});
	connect(m_pinButton, &QToolButton::toggled, this, &StateGraphView::setPinned);
	connect(m_expandButton, &QToolButton::clicked, this,
		&StateGraphView::expandRequested);
	connect(m_closeButton, &QToolButton::clicked, this, &QWidget::close);
	updatePinButton();
}

void StateGraphView::updateColors()
{
	const CanvasColors colors = colorsFor(m_themeId);
	const bool border = !m_tabMode;
	setStyleSheet(QStringLiteral(
		"QWidget#stateGraphView { background: %1; color: %2;%3 }"
		"QFrame#stateGraphHeader { background: %4; border-bottom: 1px solid %5; }"
		"QLabel#stateGraphSubtitle { color: %6; }")
		.arg(colors.background.name(), colors.text.name(),
			border ? QStringLiteral(" border: 1px solid %1;").arg(colors.border.name())
				: QString(),
			colors.header.name(), colors.border.name(), colors.muted.name()));
	if (m_canvas)
		m_canvas->applyTheme(m_themeId);
}

void StateGraphView::applyTheme(const QString &themeId)
{
	m_themeId = themeId;
	updateColors();
}

void StateGraphView::updateTitle()
{
	const QString file = m_filePath.isEmpty()
		? QString() : QFileInfo(m_filePath).fileName();
	const QString location = file.isEmpty() ? QString()
		: QStringLiteral("%1:%2").arg(file).arg(m_graph.headerLine + 1);
	const QString fullTitle = QStringLiteral("状态跳转图 · case (%1)")
		.arg(m_graph.selector.isEmpty() ? QStringLiteral("…") : m_graph.selector);
	const QString fullSubtitle = location.isEmpty()
		? QStringLiteral("%1 个状态 / %2 条转移 · 自环省略")
			.arg(m_graph.nodes.size()).arg(m_graph.edges.size())
		: QStringLiteral("%1 · %2 个状态 / %3 条转移 · 自环省略")
			.arg(location).arg(m_graph.nodes.size()).arg(m_graph.edges.size());
	m_title->setToolTip(fullTitle);
	m_subtitle->setToolTip(fullSubtitle);
	m_title->setText(QFontMetricsF(m_title->font()).elidedText(fullTitle,
		Qt::ElideRight, 420));
	if (auto *subtitle = static_cast<ElidedLabel *>(m_subtitle))
		subtitle->setFullText(fullSubtitle);
}

int StateGraphView::conditionMode() const
{
	return m_canvas ? m_canvas->conditionMode() : m_modeCombo->currentIndex();
}

void StateGraphView::setConditionMode(int mode)
{
	if (mode < FullConditions || mode > Smart)
		return;
	m_modeCombo->setCurrentIndex(mode);
}

int StateGraphView::layoutMode() const
{
	return m_canvas ? m_canvas->layoutMode() : m_layoutCombo->currentIndex();
}

void StateGraphView::setLayoutMode(int mode)
{
	if (mode < SimpleLayout || mode > SccLayout)
		return;
	m_layoutCombo->setCurrentIndex(mode);
}

bool StateGraphView::loopLayoutActive() const
{
	return m_canvas && m_canvas->loopLayoutActive();
}

bool StateGraphView::sccLayoutActive() const
{
	return m_canvas && m_canvas->sccActive();
}

bool StateGraphView::focusModeActive() const
{
	return m_canvas && m_canvas->focusModeActive();
}

int StateGraphView::visibleEdgeCount() const
{
	return m_canvas ? m_canvas->visibleEdgeCount() : 0;
}

bool StateGraphView::edgeVisible(int edgeIndex) const
{
	return m_canvas && m_canvas->edgeVisible(edgeIndex);
}

int StateGraphView::focusOverlapPairCount() const
{
	return m_canvas ? m_canvas->focusOverlapPairCount() : 0;
}

bool StateGraphView::showStateValues() const
{
	return m_valuesCheck ? m_valuesCheck->isChecked() : true;
}

void StateGraphView::setShowStateValues(bool show)
{
	if (m_valuesCheck)
		m_valuesCheck->setChecked(show);
}

bool StateGraphView::focusRelayoutEnabled() const
{
	return m_focusRelayoutCheck ? m_focusRelayoutCheck->isChecked() : true;
}

void StateGraphView::setFocusRelayoutEnabled(bool enabled)
{
	if (m_focusRelayoutCheck)
		m_focusRelayoutCheck->setChecked(enabled);
}

void StateGraphView::enterFocusMode(int node)
{
	if (m_canvas)
		m_canvas->focusNodeFromPanel(node);
}

int StateGraphView::edgeCrossingCount() const
{
	return m_canvas ? m_canvas->edgeCrossingCount() : 0;
}

QPoint StateGraphView::legendOriginInView() const
{
	if (!m_canvas)
		return QPoint();
	return m_canvas->mapTo(this, m_canvas->legendOriginInView());
}

int StateGraphView::simpleLayoutCrossingCount() const
{
	return m_canvas ? m_canvas->simpleLayoutCrossingCount() : 0;
}

int StateGraphView::simpleLayoutBridgeCount() const
{
	return m_canvas ? m_canvas->simpleLayoutBridgeCount() : 0;
}

int StateGraphView::simpleLayoutOverlapPairCount() const
{
	return m_canvas ? m_canvas->simpleLayoutOverlapPairCount() : 0;
}

int StateGraphView::edgeNodeOverlapCount() const
{
	return m_canvas ? m_canvas->edgeNodeOverlapCount() : 0;
}

QColor StateGraphView::edgeColor(int edgeIndex) const
{
	return m_canvas ? m_canvas->edgeColor(edgeIndex) : QColor();
}

QColor StateGraphView::borderColor() const
{
	return m_canvas ? m_canvas->borderColor() : QColor();
}

int StateGraphView::focusedNode() const
{
	return m_canvas ? m_canvas->focusNode() : -1;
}

int StateGraphView::focusStep() const
{
	return m_canvas ? m_canvas->focusStep() : 0;
}

void StateGraphView::focusStateNode(int node)
{
	if (m_canvas)
		m_canvas->advanceNodeFocus(node);
}

void StateGraphView::clearNodeFocus()
{
	if (m_canvas)
		m_canvas->resetNodeFocus();
}

QPointF StateGraphView::badgeCenter(int edgeIndex) const
{
	return m_canvas ? m_canvas->badgeCenter(edgeIndex) : QPointF();
}

QRectF StateGraphView::nodeRect(int graphIndex) const
{
	return m_canvas ? m_canvas->nodeRect(graphIndex) : QRectF();
}

QPoint StateGraphView::nodeCenterInView(int graphIndex) const
{
	if (!m_canvas)
		return QPoint();
	return m_canvas->mapTo(this, m_canvas->nodeWidgetPoint(graphIndex).toPoint());
}

QPoint StateGraphView::badgeCenterInView(int edgeIndex) const
{
	if (!m_canvas)
		return QPoint();
	return m_canvas->mapTo(this, m_canvas->badgeWidgetPoint(edgeIndex).toPoint());
}

qreal StateGraphView::badgeOwnLineDistance(int edgeIndex) const
{
	return m_canvas ? m_canvas->badgeOwnLineDistance(edgeIndex) : -1;
}

qreal StateGraphView::badgeOtherLineClearance(int edgeIndex) const
{
	return m_canvas ? m_canvas->badgeOtherLineClearance(edgeIndex) : -1;
}

void StateGraphView::showAt(const QPoint &globalPos)
{
	QScreen *screen = QGuiApplication::screenAt(globalPos);
	const QRect available = screen ? screen->availableGeometry()
		: QGuiApplication::primaryScreen()->availableGeometry();
	QSize target = size();
	if (target.width() > available.width() - 40)
		target.setWidth(available.width() - 40);
	if (target.height() > available.height() - 40)
		target.setHeight(available.height() - 40);
	resize(target);
	QPoint pos = globalPos + QPoint(10, 10);
	if (pos.x() + width() > available.right())
		pos.setX(available.right() - width());
	if (pos.y() + height() > available.bottom())
		pos.setY(available.bottom() - height());
	pos.setX(std::max(available.left(), pos.x()));
	pos.setY(std::max(available.top(), pos.y()));
	move(pos);
	show();
	raise();
	activateWindow();
	setFocus();
	installDismissFilter(true);
}

void StateGraphView::setPinned(bool pinned)
{
	m_pinned = pinned;
	updatePinButton();
}

void StateGraphView::updatePinButton()
{
	if (!m_pinButton)
		return;
	m_pinButton->setChecked(m_pinned);
	m_pinButton->setText(m_pinned ? QStringLiteral("已固定") : QStringLiteral("固定"));
}

void StateGraphView::selectEdge(int index)
{
	if (!m_canvas)
		return;
	if (index < 0 || index >= m_graph.edges.size()) {
		m_canvas->setSelectedEdge(-1);
		if (m_selectedCondition != -1) {
			m_selectedCondition = -1;
			emit conditionSelected(-1);
		}
		return;
	}
	m_selectedCondition = index;
	m_canvas->setSelectedEdge(index);
	emit conditionSelected(index);
}

void StateGraphView::highlightCondition(int edgeIndex)
{
	if (!m_canvas)
		return;
	if (edgeIndex < 0 || edgeIndex >= m_graph.edges.size()) {
		selectEdge(-1);
		return;
	}
	selectEdge(edgeIndex);
}

void StateGraphView::focusStateFromPanel(int node)
{
	if (!m_canvas || node < 0 || node >= m_graph.nodes.size())
		return;
	const int oldNode = focusedNode();
	const int oldStep = focusStep();
	clearConditionSelection();
	m_canvas->focusNodeFromPanel(node);
	if (oldNode == node && oldStep == 3)
		emit stateFocusChanged(node);
}

void StateGraphView::clearConditionSelection()
{
	if (m_canvas)
		m_canvas->setSelectedEdge(-1);
	if (m_selectedCondition != -1) {
		m_selectedCondition = -1;
		emit conditionSelected(-1);
	}
}

void StateGraphView::clearInteractionSelection()
{
	if (!m_canvas)
		return;
	const bool hadFocus = m_canvas->focusStep() > 0 || m_canvas->focusNode() >= 0;
	if (m_canvas->selectedEdge() >= 0)
		m_canvas->setSelectedEdge(-1);
	if (m_selectedCondition != -1) {
		m_selectedCondition = -1;
		emit conditionSelected(-1);
	}
	if (hadFocus)
		m_canvas->resetNodeFocus();
}

int StateGraphView::edgeCount() const
{
	return m_graph.edges.size();
}

QString StateGraphView::conditionText(int edgeIndex) const
{
	if (edgeIndex < 0 || edgeIndex >= m_graph.edges.size())
		return QString();
	const QString condition = m_graph.edges.at(edgeIndex).condition;
	return condition.isEmpty() ? QStringLiteral("无条件（分支赋值）") : condition;
}

void StateGraphView::activateNode(int node)
{
	if (node < 0 || node >= m_graph.nodes.size())
		return;
	emit branchActivated(m_graph.nodes.at(node).line);
	if (!m_tabMode && !m_pinned)
		close();
}

void StateGraphView::activateCondition(int edgeIndex)
{
	if (edgeIndex < 0 || edgeIndex >= m_graph.edges.size())
		return;
	emit branchActivated(m_graph.edges.at(edgeIndex).line);
	// 弹窗跳到源码后让出位置；标签页里保留状态图。
	if (!m_tabMode && !m_pinned)
		close();
}

void StateGraphView::setTabMode(bool tabMode)
{
	if (m_tabMode == tabMode)
		return;
	m_tabMode = tabMode;
	installDismissFilter(false);
	if (m_pinButton)
		m_pinButton->setVisible(!tabMode);
	if (m_expandButton)
		m_expandButton->setVisible(!tabMode);
	if (m_closeButton)
		m_closeButton->setVisible(!tabMode);
	if (m_sizeGrip)
		m_sizeGrip->setVisible(!tabMode);
	if (m_titleRow)
		m_titleRow->setVisible(!tabMode);
	if (tabMode) {
		setWindowFlags(Qt::Widget);
		setMinimumSize(360, 220);
	}
	updateColors();
}

void StateGraphView::installDismissFilter(bool install)
{
	if (install == m_dismissFilter)
		return;
	if (install) {
		qApp->installEventFilter(this);
		m_dismissFilter = true;
	} else {
		qApp->removeEventFilter(this);
		m_dismissFilter = false;
	}
}

bool StateGraphView::eventFilter(QObject *watched, QEvent *event)
{
	if (watched == m_header || watched == m_titleRow || watched == m_metaRow) {
		auto *mouse = dynamic_cast<QMouseEvent *>(event);
		if (mouse && !m_tabMode) {
			if (event->type() == QEvent::MouseButtonPress && mouse->button() == Qt::LeftButton) {
				m_dragging = true;
				m_dragOffset = mouse->globalPos() - frameGeometry().topLeft();
				return true;
			}
			if (event->type() == QEvent::MouseMove && m_dragging) {
				move(mouse->globalPos() - m_dragOffset);
				return true;
			}
			if (event->type() == QEvent::MouseButtonRelease && m_dragging) {
				m_dragging = false;
				return true;
			}
		}
	}
	if (isVisible() && !m_tabMode) {
		if (event->type() == QEvent::KeyPress && isActiveWindow()) {
			auto *key = static_cast<QKeyEvent *>(event);
			if (key->key() == Qt::Key_F2) {
				setPinned(!m_pinned);
				return true;
			}
			if (key->key() == Qt::Key_Escape) {
				close();
				return true;
			}
		}
		if (event->type() == QEvent::MouseButtonPress && !m_pinned) {
			auto *mouse = static_cast<QMouseEvent *>(event);
			if (!frameGeometry().contains(mouse->globalPos())) {
				if (QWidget *popup = QApplication::activePopupWidget()) {
					if (popup->rect().contains(popup->mapFromGlobal(mouse->globalPos())))
						return false;
				}
				QWidget *target = qobject_cast<QWidget *>(watched);
				if (!target || !isAncestorOf(target)) {
					close();
					return false;
				}
			}
		}
	}
	return QWidget::eventFilter(watched, event);
}

void StateGraphView::keyPressEvent(QKeyEvent *event)
{
	if (event->key() == Qt::Key_F2) {
		setPinned(!m_pinned);
		event->accept();
		return;
	}
	if (event->key() == Qt::Key_Escape) {
		if (m_canvas && (m_canvas->focusNode() >= 0 || m_canvas->focusStep() > 0)) {
			m_canvas->resetNodeFocus();
			event->accept();
			return;
		}
		if (m_selectedCondition >= 0) {
			clearConditionSelection();
			event->accept();
			return;
		}
		close();
		event->accept();
		return;
	}
	QWidget::keyPressEvent(event);
}

void StateGraphView::resizeEvent(QResizeEvent *event)
{
	QWidget::resizeEvent(event);
	if (m_sizeGrip) {
		m_sizeGrip->move(width() - m_sizeGrip->width() - 2,
			height() - m_sizeGrip->height() - 2);
		m_sizeGrip->raise();
	}
}

void StateGraphView::closeEvent(QCloseEvent *event)
{
	installDismissFilter(false);
	emit closeRequested();
	QWidget::closeEvent(event);
}

} // namespace svedit::diagram

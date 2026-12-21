#include "curvewidget.h"

#include <QColor>
#include <QFontMetricsF>
#include <QLineF>
#include <QMouseEvent>
#include <QPainter>
#include <QPalette>
#include <QPen>
#include <QPolygonF>

#include <cmath>

namespace {

constexpr double kMinTemp = 30.0;
constexpr double kMaxTemp = 100.0;
constexpr double kTempSpan = kMaxTemp - kMinTemp;
constexpr int kTempCount = 6;
constexpr int kSpeedCount = 7;

const QColor kCpuColor(0x3b, 0x82, 0xf6); // blue
const QColor kGpuColor(0xf5, 0x9e, 0x0b); // orange

QVector<int> clampTemps(const QVector<int> &src)
{
    QVector<int> out;
    out.reserve(kTempCount);
    for (int i = 0; i < kTempCount; ++i) {
        const int v = i < src.size() ? src.at(i) : (50 + i * 8);
        out.append(qBound(30, v, 100));
    }
    return out;
}

QVector<int> clampSpeeds(const QVector<int> &src)
{
    QVector<int> out;
    out.reserve(kSpeedCount);
    for (int i = 0; i < kSpeedCount; ++i) {
        const int v = i < src.size() ? src.at(i) : 0;
        out.append(qBound(0, v, 100));
    }
    return out;
}

} // namespace

CurveWidget::CurveWidget(QWidget *parent)
    : QWidget(parent)
    , m_cpuTemps{45, 55, 65, 75, 85, 95}
    , m_cpuSpeeds{35, 40, 50, 60, 70, 80, 90}
    , m_gpuTemps{45, 55, 65, 75, 85, 95}
    , m_gpuSpeeds{0, 30, 40, 50, 60, 70, 80}
{
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setMouseTracking(false);
    setToolTip(QStringLiteral("拖动曲线上的圆点可调整对应转速"));
}

QSize CurveWidget::sizeHint() const
{
    return QSize(480, 270);
}

QSize CurveWidget::minimumSizeHint() const
{
    return QSize(320, 200);
}

void CurveWidget::setCurves(const QVector<int> &cpuTemps, const QVector<int> &cpuSpeeds,
                            const QVector<int> &gpuTemps, const QVector<int> &gpuSpeeds)
{
    if (cpuTemps.size() == kTempCount && cpuSpeeds.size() == kSpeedCount) {
        m_cpuTemps = clampTemps(cpuTemps);
        m_cpuSpeeds = clampSpeeds(cpuSpeeds);
    }
    if (gpuTemps.size() == kTempCount && gpuSpeeds.size() == kSpeedCount) {
        m_gpuTemps = clampTemps(gpuTemps);
        m_gpuSpeeds = clampSpeeds(gpuSpeeds);
    }
    update();
}

QRectF CurveWidget::plotRect() const
{
    constexpr qreal left = 46.0;
    constexpr qreal right = 16.0;
    constexpr qreal top = 30.0;
    constexpr qreal bottom = 30.0;
    const qreal w = qMax<qreal>(10.0, width() - left - right);
    const qreal h = qMax<qreal>(10.0, height() - top - bottom);
    return QRectF(left, top, w, h);
}

QPointF CurveWidget::mapPoint(double temp, double speed) const
{
    const QRectF r = plotRect();
    const double tx = qBound(0.0, (temp - kMinTemp) / kTempSpan, 1.0);
    const double ty = qBound(0.0, speed / 100.0, 1.0);
    return QPointF(r.left() + tx * r.width(), r.bottom() - ty * r.height());
}

QPointF CurveWidget::nodePoint(int path, int node) const
{
    const QVector<int> &temps = path == 0 ? m_cpuTemps : m_gpuTemps;
    const QVector<int> &speeds = path == 0 ? m_cpuSpeeds : m_gpuSpeeds;
    if (node <= 0) {
        return mapPoint(kMinTemp, speeds.value(0));
    }
    return mapPoint(temps.value(node - 1), speeds.value(node));
}

void CurveWidget::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);

    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);

    const QRectF plot = plotRect();
    const QColor base = palette().color(QPalette::Base);
    const QColor textColor = palette().color(QPalette::Text);
    const QColor gridColor = palette().color(QPalette::Mid);

    // Plot background.
    p.setPen(QPen(gridColor, 1.0));
    p.setBrush(base);
    p.drawRoundedRect(plot, 4.0, 4.0);

    QFont tickFont = font();
    tickFont.setPointSizeF(qMax(7.0, font().pointSizeF() - 1.0));
    p.setFont(tickFont);

    // Horizontal grid lines and speed labels.
    for (int s = 0; s <= 100; s += 10) {
        const QPointF a = mapPoint(kMinTemp, s);
        const QPointF b = mapPoint(kMaxTemp, s);
        QColor gc = gridColor;
        gc.setAlpha(s % 20 == 0 ? 140 : 60);
        p.setPen(QPen(gc, 1.0));
        p.drawLine(a, b);
        if (s % 20 == 0) {
            p.setPen(textColor);
            p.drawText(QRectF(0.0, a.y() - 9.0, plot.left() - 7.0, 18.0),
                       Qt::AlignRight | Qt::AlignVCenter, QString::number(s));
        }
    }

    // Vertical grid lines and temperature labels.
    for (int t = 30; t <= 100; t += 10) {
        const QPointF a = mapPoint(t, 0.0);
        const QPointF b = mapPoint(t, 100.0);
        QColor gc = gridColor;
        gc.setAlpha(t % 20 == 0 ? 140 : 80);
        p.setPen(QPen(gc, 1.0));
        p.drawLine(a, b);
        p.setPen(textColor);
        p.drawText(QRectF(a.x() - 16.0, plot.bottom() + 5.0, 32.0, 18.0),
                   Qt::AlignHCenter | Qt::AlignTop, QString::number(t));
    }

    // Legend and axis caption above the plot.
    const QFontMetricsF fm(tickFont);
    qreal lx = plot.left();
    const qreal ly = 15.0;
    auto drawLegend = [&](const QString &label, const QColor &color) {
        p.setPen(QPen(color, 2.5));
        p.drawLine(QPointF(lx, ly), QPointF(lx + 18.0, ly));
        p.setPen(textColor);
        p.drawText(QRectF(lx + 23.0, ly - 9.0, 120.0, 18.0),
                   Qt::AlignLeft | Qt::AlignVCenter, label);
        lx += 23.0 + fm.horizontalAdvance(label) + 18.0;
    };
    drawLegend(QStringLiteral("CPU"), kCpuColor);
    drawLegend(QStringLiteral("GPU"), kGpuColor);

    QColor muted = textColor;
    muted.setAlpha(170);
    p.setPen(muted);
    p.drawText(QRectF(plot.left(), 4.0, plot.width(), 22.0),
               Qt::AlignRight | Qt::AlignVCenter, QStringLiteral("温度 °C / 转速 %"));

    // Curves.
    auto drawCurve = [&](int path, const QVector<int> &temps, const QVector<int> &speeds,
                         const QColor &color) {
        if (temps.size() != kTempCount || speeds.size() != kSpeedCount) {
            return;
        }

        // Zone 0: 30..t0 = s0, zone i: t[i-1]..t[i] = s[i], zone 6: t5..100 = s6.
        QPolygonF line;
        line << mapPoint(kMinTemp, speeds.at(0));
        for (int i = 1; i <= kTempCount; ++i) {
            const double t = temps.at(i - 1);
            line << mapPoint(t, speeds.at(i - 1));
            line << mapPoint(t, speeds.at(i));
        }
        line << mapPoint(kMaxTemp, speeds.at(kSpeedCount - 1));

        QPolygonF fill = line;
        fill << mapPoint(kMaxTemp, 0.0) << mapPoint(kMinTemp, 0.0);
        QColor fillColor = color;
        fillColor.setAlpha(34);
        p.setPen(Qt::NoPen);
        p.setBrush(fillColor);
        p.drawPolygon(fill);

        QPen pen(color, 2.4);
        pen.setJoinStyle(Qt::MiterJoin);
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);
        p.drawPolyline(line);

        // Draggable speed nodes: node 0 at 30 °C = s0, node i at t[i-1] = s[i].
        for (int i = 0; i < kSpeedCount; ++i) {
            const QPointF pt = nodePoint(path, i);
            const bool active = (m_dragPath == path && m_dragNode == i);
            p.setPen(QPen(color, 1.6));
            p.setBrush(active ? color : base);
            p.drawEllipse(pt, active ? 5.0 : 3.6, active ? 5.0 : 3.6);
        }
    };

    drawCurve(0, m_cpuTemps, m_cpuSpeeds, kCpuColor);
    drawCurve(1, m_gpuTemps, m_gpuSpeeds, kGpuColor);
}

void CurveWidget::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton) {
        QWidget::mousePressEvent(event);
        return;
    }

    const QPointF pos = event->position();
    int bestPath = -1;
    int bestNode = -1;
    qreal bestDist = 13.0;
    for (int path = 0; path < 2; ++path) {
        for (int node = 0; node < kSpeedCount; ++node) {
            const QPointF np = nodePoint(path, node);
            const qreal d = std::hypot(pos.x() - np.x(), pos.y() - np.y());
            if (d < bestDist) {
                bestDist = d;
                bestPath = path;
                bestNode = node;
            }
        }
    }

    if (bestPath >= 0) {
        m_dragPath = bestPath;
        m_dragNode = bestNode;
        setCursor(Qt::SizeVerCursor);
        update();
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void CurveWidget::mouseMoveEvent(QMouseEvent *event)
{
    if (m_dragPath >= 0) {
        applyDrag(event->position());
        event->accept();
        return;
    }
    QWidget::mouseMoveEvent(event);
}

void CurveWidget::mouseReleaseEvent(QMouseEvent *event)
{
    if (m_dragPath >= 0 && event->button() == Qt::LeftButton) {
        m_dragPath = -1;
        m_dragNode = -1;
        unsetCursor();
        update();
        event->accept();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

void CurveWidget::applyDrag(const QPointF &pos)
{
    if (m_dragPath < 0 || m_dragNode < 0 || m_dragNode >= kSpeedCount) {
        return;
    }
    const QRectF r = plotRect();
    const double ratio = qBound(0.0, (r.bottom() - pos.y()) / r.height(), 1.0);
    const int speed = qRound(ratio * 100.0);

    QVector<int> &speeds = m_dragPath == 0 ? m_cpuSpeeds : m_gpuSpeeds;
    if (speeds.at(m_dragNode) == speed) {
        return;
    }
    speeds[m_dragNode] = speed;
    update();
    emit curvesChanged(m_cpuTemps, m_cpuSpeeds, m_gpuTemps, m_gpuSpeeds);
}

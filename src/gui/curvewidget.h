#pragma once

#include <QPointF>
#include <QRectF>
#include <QVector>
#include <QWidget>

class QMouseEvent;
class QPaintEvent;

// Draws the CPU and GPU fan curves as stepped lines over the 30..100 °C
// temperature range and 0..100 % speed range. Speed nodes can be dragged
// vertically; the widget emits curvesChanged() while dragging.
class CurveWidget : public QWidget {
    Q_OBJECT

public:
    explicit CurveWidget(QWidget *parent = nullptr);

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

    void setCurves(const QVector<int> &cpuTemps, const QVector<int> &cpuSpeeds,
                   const QVector<int> &gpuTemps, const QVector<int> &gpuSpeeds);

    const QVector<int> &cpuTemps() const { return m_cpuTemps; }
    const QVector<int> &cpuSpeeds() const { return m_cpuSpeeds; }
    const QVector<int> &gpuTemps() const { return m_gpuTemps; }
    const QVector<int> &gpuSpeeds() const { return m_gpuSpeeds; }

signals:
    void curvesChanged(const QVector<int> &cpuTemps, const QVector<int> &cpuSpeeds,
                       const QVector<int> &gpuTemps, const QVector<int> &gpuSpeeds);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    QRectF plotRect() const;
    QPointF mapPoint(double temp, double speed) const;
    QPointF nodePoint(int path, int node) const;
    void applyDrag(const QPointF &pos);

    QVector<int> m_cpuTemps;
    QVector<int> m_cpuSpeeds;
    QVector<int> m_gpuTemps;
    QVector<int> m_gpuSpeeds;
    int m_dragPath = -1; // 0 = CPU, 1 = GPU
    int m_dragNode = -1; // 0..6
};

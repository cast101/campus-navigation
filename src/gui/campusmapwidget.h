// campusmapwidget.h —— 自主绘制的校园平面图画布（G1）
// 底图是学校提供的校园平面图；道路、地点节点、名称标签、导航路径和封路状态
// 全部由本控件使用 QPainter 绘制，不依赖任何地图控件或地图服务。
#pragma once

#include <QImage>
#include <QPoint>
#include <QPointF>
#include <QSet>
#include <QWidget>

#include "core/algorithms.h"
#include "core/graph.h"

class QMouseEvent;
class QPainter;
class QResizeEvent;
class QWheelEvent;

// 自主绘制地图控件。
// 交互与状态：
//   - setCampus() 时绑定 Graph 指针与 QImage 底图，之后只读 graph_；
//   - showRoute()/clearRoute() 控制路径高亮；setEndpoints()/setStopMarkers() 控制起终点/景点外圈；
//   - zoom_/pan_ 控制缩放与平移，fitScale()/mapToWidget()/widgetToMap() 是坐标变换核心。
// 线程约束：仅 GUI 线程使用（Qt 控件不是线程安全的）。
class CampusMapWidget : public QWidget {
    Q_OBJECT
public:
    explicit CampusMapWidget(QWidget* parent = nullptr);

    // 绑定地图数据与底图（不取得所有权）；每次重新载入数据后调用。
    void setCampus(const cn::Graph* graph, const QImage& mapImage);
    // 清空/设置路径高亮；result 不可达时 showRoute 自动退化为 clearRoute。
    void clearRoute();
    void showRoute(const cn::PathResult& result);
    // 起终点下标（-1 表示无）与景点/途经点集合。
    void setEndpoints(int start, int end);
    void setStopMarkers(const QSet<int>& stops);

    // 视图控制：复位、以控件中心缩放；滚轮会以鼠标位置为锚点调用 zoomAt。
    void fitToView();
    void zoomBy(double factor);

    QSize minimumSizeHint() const override { return QSize(480, 360); }
    QSize sizeHint() const override { return QSize(760, 520); }

signals:
    // 单击地点标记时发出，globalPos 用于弹出“设为起点/终点/途经点”菜单。
    void placeClicked(int placeIndex, const QPoint& globalPos);

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    // ---- 坐标变换 ----
    // currentScale = fitScale * zoom_；origin = 居中默认原点 + pan_。
    // 所有绘制和命中测试都通过 mapToWidget 得到窗口坐标，避免坐标口径不统一。
    double  fitScale() const;
    QPointF defaultOrigin(double scale) const;
    QPointF mapToWidget(const QPointF& p) const;
    QPointF widgetToMap(const QPointF& p) const;
    QRectF  mapImageRect() const;
    int     hitTest(const QPointF& widgetPos) const;
    double  currentScale() const { return fitScale() * zoom_; }

    // 标签相对节点的屏幕偏移；按地点编号人工配置，只影响显示位置。
    QPointF labelOffsetFor(int placeId) const;
    void    drawLabel(QPainter& p, const QString& text, const QPointF& anchor, const QFont& font,
                      const QColor& color);
    void    drawBadge(QPainter& p, const QPointF& center, const QString& text, const QColor& color);
    void    drawEmptyState(QPainter& p) const;
    void    zoomAt(const QPointF& anchor, double factor);

    // graph_ 由 MainWindow 持有，本控件只读；mapImage_ 是拷贝自资源的底图。
    const cn::Graph* graph_ = nullptr;
    QImage           mapImage_;

    // zoom_ 相对 fitScale 的倍数（0.75~3.5）；pan_ 是相对居中位置的屏幕像素偏移。
    double  zoom_ = 1.0;
    QPointF pan_;

    // route_ 缓存最近一次可达路径；routeRoads_/routeNodes_ 便于 O(1) 判断高亮。
    bool             hasRoute_ = false;
    cn::PathResult   route_;
    QSet<int>        routeRoads_;
    QSet<int>        routeNodes_;
    QSet<int>        stopMarkers_;

    // 起终点与悬停节点下标（-1 表示无）。
    int start_ = -1;
    int end_   = -1;
    int hover_ = -1;

    bool   dragging_ = false;
    QPoint lastMouse_;
};

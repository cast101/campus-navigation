// campusmapwidget.cpp —— 平面图、路网、节点、标签、路径高亮与缩放交互
#include "campusmapwidget.h"

#include <QCursor>
#include <QFontMetricsF>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QResizeEvent>
#include <QToolTip>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

#include "theme.h"

// ============================================================================
// 自绘地图控件实现说明
// ----------------------------------------------------------------------------
// 坐标系统：
//   数据中的 x/y 是平面图像素坐标（1055×623）。控件维护两个变换参数：
//     zoom_  相对“适应窗口”的缩放倍数；
//     pan_   鼠标中键拖动造成的屏幕像素偏移。
//   mapToWidget() 负责数据坐标→窗口坐标，widgetToMap() 是逆变换；
//   所有命中测试、标签定位、缩放锚定都通过这两个函数，避免出现“缩放后点击错位”。
//
// 绘制顺序（paintEvent）：
//   底色/底图 → 普通道路（封路红色虚线）→ 路径高亮（白边 + 橙色主线）→
//   景点/途经点外圈 → 节点（类别色 + 白色外环 + 起终点环）→ 名称标签（白底贴纸）→
//   起/终小徽章 → 边框。
//   把道路放在节点下面、标签放在节点上面，是为了让点击优先命中节点且名字不被线条压住。
//
// 交互：
//   左键单击节点 → 回调 MainWindow 弹菜单；滚轮以鼠标位置为锚点缩放；
//   中键拖动平移；双击空白处适应窗口；悬停显示 tooltip。
// 说明：底图只是背景，所有道路/节点/标签/路径仍然由本控件程序化绘制，满足“自主绘制”的要求。
//
// ----------------------------------------------------------------------------
// 细节备忘（修改绘制代码前请先看）
// ----------------------------------------------------------------------------
// 1) 底图坐标以像素为单位，控件内的变换是“先减/加平移，再按比例缩放”的统一线性变换。
//    不要在某些绘制函数里直接用 p.x() 当屏幕坐标，必须先经过 mapToWidget()。
// 2) 路径高亮分三遍画：先白色宽边（盖住底图与普通道路），再橙色宽边，最后反白？
//    实际实现是“白色 9px 底边 + 橙色 4.8px 主线”。宽边让高亮在任何底图上都清晰。
// 3) 节点固定使用屏幕像素半径（约 7.4px），不随地图缩放而放大，保证小比例时也能点中。
// 4) 节点标签是屏幕像素 10px，白底贴纸而不是描边字；白底宽度由 QFontMetricsF 决定，
//    因此中文/英文混排时不会出现背景比文字短一截。
// 5) 标签偏移 labelOffsetFor() 是屏幕像素，和地图缩放无关；若以后改节点位置，
//    需要同步检查这些偏移，尤其是工科楼 A/B/C/D 与西北角几个密集点。
// 6) 悬停命中用“到节点的像素距离 < 15”判断；节点比视觉半径略大，适合触控/鼠标点选。
// 7) 封路用红色虚线（Qt::DashLine）；如果以后要加动画，可只在 paintEvent 里按时间偏移
//    dashOffset，不需要动数据结构。
// 8) 资源内嵌的图片是 1055×623 的 PNG，QPainter 会用平滑像素插值缩放；高 DPI 下
//    Windows 会输出 2 倍像素密度，UI 仍然按逻辑像素布局。
// 9) 鼠标事件用 event->pos()（Qt5/Qt6 均可）；滚轮事件用 event->position()，
//    在 Qt 6.5 中事件位置是 QPointF，可直接作为 zoomAt 的锚点。
// 10) 所有几何量都从 width()/height() 实时计算，不在 resizeEvent 里缓存旧尺寸，
//     因此窗口缩放、全屏切换不需要手动刷新 transform。
// 11) 本控件不主动 setFixedSize，最小尺寸由 minimumSizeHint 给出（480×360），
//     实际尺寸交给外层布局决定；地图会自动居中，不会拉伸变形。
// 12) paintEvent 中任何与 graph_ 相关的访问都先判空；loadData 前控件可能先被创建。
// 13) 若以后增加“地图路况热力”等图层，建议按“普通道路 → 附加图层 → 路线 → 节点 → 标签”
//     的顺序插入，保持节点和标签始终在最上层。
// 14) 坐标变换公式（请与实现对照）：
//     fitScale = min((w-36)/1055, (h-36)/623)
//     scale    = fitScale * zoom_
//     origin   = ((w-1055*scale)/2 + pan.x, (h-623*scale)/2 + pan.y)
//     screen   = origin + mapCoord * scale
//     反向：mapCoord = (screen - origin) / scale
// 15) 缩放锚定示例：鼠标在 (px,py)，旧地图点 P=(px-origin.x)/scale；
//     缩放后新 origin.x = px - P.x*scale'，即保持 P 仍在鼠标下。
// 16) 标签钳制：x 在 [6, w - textWidth - 6]，y 在 [4, h - textHeight - 4]，
//     所以靠近窗口边缘的“南门”“北门”标签不会被裁掉。
// 17) 高亮路径的“白边 + 橙线”是为了提升在地图浅色背景上的对比；底图本身的道路颜色偏灰蓝，
//     如果底图改成深色，应同步调整白边颜色为深色阴影。
// 18) 当前所有路网线段均按两端节点直线绘制（示意性）；若要完全贴合底图道路中心线，
//     可在数据里增加中间点并在这里使用 QPainterPath 的 secondary curves，但会显著增加数据量；
//     本项目优先保证算法可视化清晰和数据文件简洁。
// ============================================================================

namespace {

QString toQ(const std::string& s) { return QString::fromStdString(s); }

QString tooltipFor(const cn::Place& p) {
    return QStringLiteral("<div style='margin:4px'><b>%1</b> "
                          "<span style='color:#64748b'>%2</span><br/>%3</div>")
        .arg(toQ(p.name), toQ(p.category), toQ(p.intro).toHtmlEscaped());
}

}  // namespace

// 构造函数只做与数据无关的设置：开启鼠标跟踪（悬停提示需要）、允许键盘焦点。
// 不在这里读取地图或 Graph，真正的数据由 MainWindow::loadData() 通过 setCampus 传入。
CampusMapWidget::CampusMapWidget(QWidget* parent) : QWidget(parent) {
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_OpaquePaintEvent, false);
}

// 更换地图/图数据：保存图指针和底图，清空悬停状态并复位视角。
// 控件不持有 Graph 的所有权；Graph 是 MainWindow 的成员，生命周期覆盖整个界面。
void CampusMapWidget::setCampus(const cn::Graph* graph, const QImage& mapImage) {
    graph_    = graph;
    mapImage_ = mapImage;
    hover_    = -1;
    fitToView();
}

// 清除路径高亮及其经过的道路/节点集合；节点标记本身仍会绘制。
void CampusMapWidget::clearRoute() {
    hasRoute_ = false;
    route_    = cn::PathResult();
    routeRoads_.clear();
    routeNodes_.clear();
    update();
}

// 展示一条可达路径。不可达/空路径等价于清除高亮，避免在地图上画出不存在的路线。
// route_ 保存完整结果，paintEvent 只按 roadIds 画线；节点集合用于逻辑一致性检查。
void CampusMapWidget::showRoute(const cn::PathResult& result) {
    if (!result.reachable || result.nodes.empty() || result.roadIds.empty()) {
        clearRoute();
        return;
    }
    route_    = result;
    hasRoute_ = true;
    routeRoads_.clear();
    routeNodes_.clear();
    for (int rid : result.roadIds) routeRoads_.insert(rid);
    for (int n : result.nodes) routeNodes_.insert(n);
    update();
}

// 设置起点/终点（顶点下标，-1 表示无）。这两个值同时用于节点外环和“起/终”徽章，
// 即使还没有路径也会显示，给用户“我选的起终点在哪”的即时反馈。
void CampusMapWidget::setEndpoints(int start, int end) {
    start_ = start;
    end_   = end;
    update();
}

// 设置需要额外圈出的途经点/游览景点（QSet 自动去重）。
void CampusMapWidget::setStopMarkers(const QSet<int>& stops) {
    stopMarkers_ = stops;
    update();
}

// 计算“适应窗口”时的缩放比例：留 18 像素边距，取宽高比例的较小者，保证整图可见。
double CampusMapWidget::fitScale() const {
    if (mapImage_.isNull() || width() <= 0 || height() <= 0) return 1.0;
    const double margin = 18.0;
    const double sx = (width() - 2.0 * margin) / static_cast<double>(mapImage_.width());
    const double sy = (height() - 2.0 * margin) / static_cast<double>(mapImage_.height());
    return std::max(0.01, std::min(sx, sy));
}

// 给定缩放比例下，让地图在控件中居中时的左上角坐标（不含用户平移 pan_）。
QPointF CampusMapWidget::defaultOrigin(double scale) const {
    const double w = mapImage_.isNull() ? 1055.0 : static_cast<double>(mapImage_.width());
    const double h = mapImage_.isNull() ? 623.0 : static_cast<double>(mapImage_.height());
    return QPointF((width() - w * scale) / 2.0, (height() - h * scale) / 2.0);
}

// 底图在窗口坐标中的矩形（由 defaultOrigin + 缩放 + 用户平移决定）。
QRectF CampusMapWidget::mapImageRect() const {
    const QPointF o = defaultOrigin(currentScale()) + pan_;
    const double w = mapImage_.isNull() ? 1055.0 : static_cast<double>(mapImage_.width());
    const double h = mapImage_.isNull() ? 623.0 : static_cast<double>(mapImage_.height());
    return QRectF(o, QSizeF(w * currentScale(), h * currentScale()));
}

// 数据坐标 → 窗口坐标；绘制与点击命中都使用同一变换，缩放后仍能准确点击。
QPointF CampusMapWidget::mapToWidget(const QPointF& p) const {
    return defaultOrigin(currentScale()) + pan_ + p * currentScale();
}

// 窗口坐标 → 数据坐标（mapToWidget 的逆变换）。
QPointF CampusMapWidget::widgetToMap(const QPointF& p) const {
    const double s = currentScale();
    if (s <= 0.0) return QPointF();
    return (p - defaultOrigin(s) - pan_) / s;
}

// 恢复到完整地图视野：缩放倍数 1，平移量 0。
void CampusMapWidget::fitToView() {
    zoom_ = 1.0;
    pan_  = QPointF();
    update();
}

// 以 anchor（窗口坐标）为锚点缩放。做法：先记录锚点对应的地图坐标，改变 zoom_ 后
// 反推新的 pan_，使同一个地图点在屏幕上仍落在 anchor 下方；这样滚轮缩放不会“跳图”。
void CampusMapWidget::zoomAt(const QPointF& anchor, double factor) {
    if (mapImage_.isNull()) return;
    const QPointF mapPoint = widgetToMap(anchor);
    const double newZoom = std::max(0.75, std::min(3.5, zoom_ * factor));
    if (std::fabs(newZoom - zoom_) < 1e-6) return;

    zoom_ = newZoom;
    const double s = currentScale();
    const QPointF defaultPos = defaultOrigin(s);
    // 让鼠标指向的那一点在缩放后仍位于鼠标下方。
    pan_ = anchor - mapPoint * s - defaultPos;
    update();
}

// 以控件中心为锚点缩放（用于工具栏的 +/- 按钮）。
void CampusMapWidget::zoomBy(double factor) {
    zoomAt(QRectF(rect()).center(), factor);
}

void CampusMapWidget::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    // 不主动重置 pan_：窗口尺寸变化时保持用户当前的缩放视角。
    update();
}

// 滚轮缩放：向上放大、向下缩小，约 1.15 倍/格，并保留鼠标下的地图点。
void CampusMapWidget::wheelEvent(QWheelEvent* event) {
    if (mapImage_.isNull()) return;
    const double factor = event->angleDelta().y() > 0 ? 1.15 : 1.0 / 1.15;
    zoomAt(event->position(), factor);
    event->accept();
}

// 找到离鼠标最近且在 15 像素内的节点下标；没有则 -1。
// 15 像素略大于视觉半径（约 7~9），让用户更容易点中；缩放到很小时也不会过远误选。
int CampusMapWidget::hitTest(const QPointF& widgetPos) const {
    if (!graph_ || graph_->vertexCount() == 0) return -1;
    int    best     = -1;
    double bestDist = 15.0;
    for (int i = 0; i < graph_->vertexCount(); ++i) {
        const cn::Place& pl = graph_->placeAt(i);
        const QPointF    c  = mapToWidget(QPointF(pl.x, pl.y));
        const double     d  = std::hypot(c.x() - widgetPos.x(), c.y() - widgetPos.y());
        if (d < bestDist) {
            bestDist = d;
            best     = i;
        }
    }
    return best;
}

// 每个地点标签相对节点的偏移（屏幕像素）。
// 这些偏移只影响“标签放在哪”，不改地图数据；它们按图上节点/原印刷字的位置人工调过，
// 重点是让工科楼 A/B/C/D 和西北角几个密集点错开上下，避免名称互相遮挡。
QPointF CampusMapWidget::labelOffsetFor(int placeId) const {
    // 标签相对节点的像素偏移。图上节点很密，按“上/下/左”错开，避免长标签互相覆盖。
    switch (placeId) {
    case 1:  return QPointF(0, 20);    // 南门
    case 2:  return QPointF(0, -20);   // 北门
    case 3:  return QPointF(-8, -20);  // 西北门
    case 4:  return QPointF(0, -21);   // 19号学生公寓
    case 5:  return QPointF(-8, 19);   // 校医院
    case 6:  return QPointF(-8, 18);   // 游泳馆
    case 7:  return QPointF(0, 20);    // 体育馆
    case 8:  return QPointF(0, 18);    // 基础实验楼
    case 9:  return QPointF(0, 19);    // 图书馆
    case 10: return QPointF(0, 22);    // 新图书馆
    case 11: return QPointF(0, 19);    // 南教楼
    case 12: return QPointF(0, 19);    // 文理楼
    case 13: return QPointF(0, 19);    // 逸夫楼
    case 14: return QPointF(0, 19);    // 综合实验楼
    case 15: return QPointF(0, 19);    // 工科楼A座（与 B/C/D 交错上下，避免长标签重叠）
    case 16: return QPointF(0, -19);   // 工科楼B座
    case 17: return QPointF(0, 19);    // 工科楼C座
    case 18: return QPointF(0, -19);   // 工科楼D座
    case 19: return QPointF(0, 19);    // 工科楼E座
    case 20: return QPointF(0, -20);   // 讲堂群
    case 21: return QPointF(0, -20);   // 玉兰苑，上方避开荟萃苑
    case 22: return QPointF(0, 19);    // 荟萃苑
    case 23: return QPointF(0, 19);    // 唐岛湾餐厅
    case 24: return QPointF(0, 19);    // 创造太阳
    case 25: return QPointF(0, 19);    // 求索园
    case 26: return QPointF(0, 20);    // 小黄山
    case 27: return QPointF(-8, -20);  // 大学生活动中心
    case 28: return QPointF(0, 19);    // 子元广场
    default: return QPointF(0, 18);
    }
}

// 绘制带半透明白底的地点名称标签。
// 步骤：用 QFontMetricsF 算宽高 → 与控件边界做钳制 → 画圆角白底 → 画文本路径。
// 之所以用白底而不是粗白描边，是因为中文笔画在 10px 级别很细，粗描边会把字吞掉；
// 白底贴纸在缩小后的地图上仍然清晰。
void CampusMapWidget::drawLabel(QPainter& p, const QString& text, const QPointF& anchor,
                                const QFont& font, const QColor& color) {
    const QFontMetricsF fm(font);
    const QRectF        bounds = fm.boundingRect(text);
    double x = anchor.x() - bounds.width() / 2.0;
    double y = anchor.y() - bounds.height() / 2.0;
    x = std::max(6.0, std::min(x, static_cast<double>(width()) - bounds.width() - 6.0));
    y = std::max(4.0, std::min(y, static_cast<double>(height()) - bounds.height() - 4.0));

    // 地图本身已有一层印刷体标注，这里用半透明白色“标签贴纸”托底，
    // 再写程序生成的地点名称：既清晰可读，又不会被底图上的道路吃掉。
    const QRectF pill(x - 4.0, y - 1.2, bounds.width() + 8.0, bounds.height() + 2.4);
    p.setPen(QPen(QColor(214, 224, 239, 150), 0.7));
    p.setBrush(QColor(255, 255, 255, 212));
    p.drawRoundedRect(pill, 4.0, 4.0);

    QPainterPath path;
    path.addText(x, y + fm.ascent(), font, text);
    p.setPen(Qt::NoPen);
    p.setBrush(color);
    p.drawPath(path);
}

// 绘制“起/终/起终”小圆徽章；白边+彩色底，叠在节点右上方或左上方。
void CampusMapWidget::drawBadge(QPainter& p, const QPointF& center, const QString& text,
                                const QColor& color) {
    const double r = 9.0;
    p.setPen(QPen(QColor(255, 255, 255, 245), 2.0));
    p.setBrush(color);
    p.drawEllipse(center, r, r);

    QFont f(QStringLiteral("Microsoft YaHei UI"));
    f.setPixelSize(10);
    f.setBold(true);
    p.setFont(f);
    p.setPen(Qt::white);
    const QFontMetricsF fm(f);
    const double tw = fm.horizontalAdvance(text);
    const double th = fm.height();
    p.drawText(QPointF(center.x() - tw / 2.0, center.y() + (fm.ascent() - fm.descent()) / 2.0), text);
    (void)th;
}

// 无地图数据时的占位提示。
void CampusMapWidget::drawEmptyState(QPainter& p) const {
    p.setPen(QColor("#475569"));
    QFont f(QStringLiteral("Microsoft YaHei UI"));
    f.setPixelSize(16);
    f.setBold(true);
    p.setFont(f);
    p.drawText(rect(), Qt::AlignCenter, QStringLiteral("正在等待地图数据…"));
}

// 核心绘制函数。图层顺序见文件顶部说明：
// 底图 → 普通道路 → 路径（白边/橙色）→ 途经点外圈 → 节点 → 名称标签 → 起终点徽章 → 边框。
// 这里不直接依赖数据文件或算法，只读取 graph_ / mapImage_ / route_ 等已算好的状态，
// 因此重绘代价很小，鼠标移动、缩放、封路时都可以即时 update()。
void CampusMapWidget::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    // 画布底色与圆角裁剪
    p.fillRect(rect(), QColor("#F8FAFD"));
    QPainterPath clip;
    clip.addRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 12.0, 12.0);
    p.setClipPath(clip);

    if (!graph_ || graph_->vertexCount() == 0) {
        drawEmptyState(p);
        return;
    }

    const QRectF imageRect = mapImageRect();
    if (!mapImage_.isNull()) {
        // 底图略微淡化，让程序绘制的高亮路径和标签有更清楚的视觉层级。
        p.setOpacity(0.82);
        p.drawImage(imageRect, mapImage_);
        p.setOpacity(1.0);
        p.fillRect(imageRect, QColor(250, 252, 255, 18));
    } else {
        p.fillRect(rect(), QColor("#F1F5F9"));
    }

    // ---------- 1. 普通道路 ----------
    const std::vector<cn::Road>& roads = graph_->roads();
    const bool routeMode = hasRoute_;
    for (std::size_t i = 0; i < roads.size(); ++i) {
        if (routeMode && routeRoads_.contains(static_cast<int>(i))) continue;
        const cn::Road& rd = roads[i];
        const int       a  = graph_->indexOf(rd.u);
        const int       b  = graph_->indexOf(rd.v);
        if (a < 0 || b < 0) continue;
        const QPointF pa = mapToWidget(QPointF(graph_->placeAt(a).x, graph_->placeAt(a).y));
        const QPointF pb = mapToWidget(QPointF(graph_->placeAt(b).x, graph_->placeAt(b).y));

        QPen pen;
        if (graph_->isRoadBlocked(static_cast<int>(i))) {
            pen = QPen(QColor(225, 62, 75, 215), 1.9, Qt::DashLine, Qt::RoundCap);
        } else if (routeMode) {
            pen = QPen(QColor(82, 104, 139, 38), 1.0, Qt::SolidLine, Qt::RoundCap);
        } else {
            pen = QPen(QColor(82, 104, 139, 68), 1.1, Qt::SolidLine, Qt::RoundCap);
        }
        p.setPen(pen);
        p.drawLine(pa, pb);
    }

    // ---------- 2. 高亮路径：先画白色“影边”再画橙色主线 ----------
    if (routeMode) {
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(255, 255, 255, 225), 8.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        for (int rid : route_.roadIds) {
            if (rid < 0 || rid >= static_cast<int>(roads.size())) continue;
            const cn::Road& rd = roads[static_cast<std::size_t>(rid)];
            const int       a  = graph_->indexOf(rd.u);
            const int       b  = graph_->indexOf(rd.v);
            if (a < 0 || b < 0) continue;
            p.drawLine(mapToWidget(QPointF(graph_->placeAt(a).x, graph_->placeAt(a).y)),
                       mapToWidget(QPointF(graph_->placeAt(b).x, graph_->placeAt(b).y)));
        }
        p.setPen(QPen(QColor(255, 124, 30, 45), 15.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        for (int rid : route_.roadIds) {
            if (rid < 0 || rid >= static_cast<int>(roads.size())) continue;
            const cn::Road& rd = roads[static_cast<std::size_t>(rid)];
            const int       a  = graph_->indexOf(rd.u);
            const int       b  = graph_->indexOf(rd.v);
            if (a < 0 || b < 0) continue;
            p.drawLine(mapToWidget(QPointF(graph_->placeAt(a).x, graph_->placeAt(a).y)),
                       mapToWidget(QPointF(graph_->placeAt(b).x, graph_->placeAt(b).y)));
        }
        p.setPen(QPen(QColor("#1a76ff"), 4.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        for (int rid : route_.roadIds) {
            if (rid < 0 || rid >= static_cast<int>(roads.size())) continue;
            const cn::Road& rd = roads[static_cast<std::size_t>(rid)];
            const int       a  = graph_->indexOf(rd.u);
            const int       b  = graph_->indexOf(rd.v);
            if (a < 0 || b < 0) continue;
            p.drawLine(mapToWidget(QPointF(graph_->placeAt(a).x, graph_->placeAt(a).y)),
                       mapToWidget(QPointF(graph_->placeAt(b).x, graph_->placeAt(b).y)));
        }
    }

    // ---------- 3. 途经点/景点外圈 ----------
    for (int idx : stopMarkers_) {
        if (idx < 0 || idx >= graph_->vertexCount()) continue;
        const cn::Place& pl = graph_->placeAt(idx);
        const QPointF    c  = mapToWidget(QPointF(pl.x, pl.y));
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(255, 122, 26, 210), 1.8, Qt::DashLine));
        p.drawEllipse(c, 11.0, 11.0);
    }

    // ---------- 4. 地点节点 ----------
    for (int i = 0; i < graph_->vertexCount(); ++i) {
        const cn::Place& pl = graph_->placeAt(i);
        const QPointF    c  = mapToWidget(QPointF(pl.x, pl.y));
        const bool       isStart = (i == start_);
        const bool       isEnd   = (i == end_);
        const double     radius  = (i == hover_ ? 8.6 : 7.4);

        // 轻微阴影
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(15, 23, 42, 26));
        p.drawEllipse(c + QPointF(0.0, 1.2), radius + 2.0, radius + 2.0);
        // 白色外环 + 类别颜色
        p.setPen(QPen(QColor(255, 255, 255, 245), 2.2));
        p.setBrush(ui::categoryColor(pl.category));
        p.drawEllipse(c, radius, radius);

        if (isStart || isEnd) {
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(isStart ? QColor("#10B981") : QColor("#EF4444"), 2.4));
            p.drawEllipse(c, radius + 3.6, radius + 3.6);
        }
        if (i == hover_) {
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(QColor("#2563EB"), 2.0));
            p.drawEllipse(c, radius + 5.2, radius + 5.2);
        }
    }

    // ---------- 5. 地点名称标签 ----------
    QFont labelFont(QStringLiteral("Microsoft YaHei UI"));
    labelFont.setPixelSize(10);
    labelFont.setWeight(QFont::Medium);
    for (int i = 0; i < graph_->vertexCount(); ++i) {
        const cn::Place& pl = graph_->placeAt(i);
        const QPointF    c  = mapToWidget(QPointF(pl.x, pl.y));
        QFont            f  = labelFont;
        if (i == start_ || i == end_ || i == hover_) f.setBold(true);
        const QColor color = (i == start_) ? QColor("#047857")
                           : (i == end_)   ? QColor("#B91C1C")
                           : (i == 4)      ? QColor("#123B87")
                                           : QColor("#1F2D45");
        drawLabel(p, toQ(pl.name), c + labelOffsetFor(pl.id), f, color);
    }

    // ---------- 6. 起点/终点小徽章 ----------
    if (start_ >= 0 && start_ < graph_->vertexCount() && end_ >= 0 && end_ < graph_->vertexCount()) {
        const cn::Place& sp = graph_->placeAt(start_);
        const cn::Place& ep = graph_->placeAt(end_);
        if (start_ == end_) {
            drawBadge(p, mapToWidget(QPointF(sp.x, sp.y)) + QPointF(10, -12), QStringLiteral("起终"),
                      QColor("#2563EB"));
        } else {
            drawBadge(p, mapToWidget(QPointF(sp.x, sp.y)) + QPointF(10, -10), QStringLiteral("起"),
                      QColor("#10B981"));
            drawBadge(p, mapToWidget(QPointF(ep.x, ep.y)) + QPointF(-10, -10), QStringLiteral("终"),
                      QColor("#EF4444"));
        }
    }

    // 四周柔和边框
    p.setClipping(false);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor("#DCE6F2"), 1.0));
    p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 12.0, 12.0);
}

// 鼠标按下：中键开始拖动平移；左键命中节点时发出 placeClicked（由主窗口弹菜单）。
// 左键点到空白处不处理，保留父窗口事件；双击空白由 mouseDoubleClickEvent 复位视图。
void CampusMapWidget::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::MiddleButton) {
        dragging_  = true;
        lastMouse_ = event->pos();
        setCursor(Qt::ClosedHandCursor);
        QToolTip::hideText();
        event->accept();
        return;
    }
    if (event->button() == Qt::LeftButton) {
        const int hit = hitTest(event->pos());
        if (hit >= 0) {
            emit placeClicked(hit, mapToGlobal(event->pos()));
            event->accept();
            return;
        }
    }
    QWidget::mousePressEvent(event);
}

// 鼠标移动：拖动时更新 pan_；否则做悬停命中，切换手型光标并弹出简介 tooltip。
// tooltip 只在悬停节点变化时刷新，避免鼠标每动一像素都重建一次富文本。
void CampusMapWidget::mouseMoveEvent(QMouseEvent* event) {
    if (dragging_) {
        const QPoint delta = event->pos() - lastMouse_;
        lastMouse_ = event->pos();
        pan_ += QPointF(delta);
        update();
        event->accept();
        return;
    }

    const int hit = hitTest(event->pos());
    if (hit != hover_) {
        hover_ = hit;
        if (hover_ >= 0 && graph_) {
            QToolTip::showText(mapToGlobal(event->pos()) + QPoint(14, 14),
                               tooltipFor(graph_->placeAt(hover_)), this);
        } else {
            QToolTip::hideText();
        }
        setCursor(hover_ >= 0 ? Qt::PointingHandCursor : Qt::ArrowCursor);
        update();
    }
    QWidget::mouseMoveEvent(event);
}

// 中键松开：结束拖动，并根据当前悬停节点恢复光标。
void CampusMapWidget::mouseReleaseEvent(QMouseEvent* event) {
    if (event->button() == Qt::MiddleButton && dragging_) {
        dragging_ = false;
        setCursor(hover_ >= 0 ? Qt::PointingHandCursor : Qt::ArrowCursor);
        event->accept();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

// 双击空白处恢复适应窗口；双击节点不处理，避免误把“双击节点”当成复位。
void CampusMapWidget::mouseDoubleClickEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton && hitTest(event->pos()) < 0) {
        fitToView();
        event->accept();
        return;
    }
    QWidget::mouseDoubleClickEvent(event);
}

// 鼠标离开控件：如果不在拖动中，清除悬停高亮并隐藏 tooltip。
void CampusMapWidget::leaveEvent(QEvent* event) {
    if (!dragging_) {
        hover_ = -1;
        QToolTip::hideText();
        setCursor(Qt::ArrowCursor);
        update();
    }
    QWidget::leaveEvent(event);
}

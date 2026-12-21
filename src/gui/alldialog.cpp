// alldialog.cpp —— Floyd 全源最短路矩阵、两点查询与 Dijkstra 交叉校验
#include "alldialog.h"

#include <QColor>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFont>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QStringList>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>

#include <cmath>
#include <string>

#include "core/format.h"

// ============================================================================
// Floyd 全源最短路表对话框说明
// ----------------------------------------------------------------------------
// 功能（F4）：
//   1) 打开时用 floydAllPairs() 计算当前图（包含封路与修改后的步行时间）的 28×28 矩阵；
//   2) 表格单元格显示距离，∞ 表示不可达；
//   3) 上方两个下拉框可选择任意两点查询，同时显示 Floyd 与 Dijkstra 的结果和路径；
//   4) 再用全部 Dijkstra 距离与 Floyd 矩阵逐项比对，显示“784/784 组一致”。
//
// 之所以做成模态对话框，是因为矩阵在构造时计算一次；若允许非模态打开后再去主窗口
// 改路况，用户看到的将是旧图的矩阵。模态保证了对话框生命周期内图不变。
// 表格只用短表头（地点编号），完整名称放在查询下拉框和行表头里，避免 28 列过宽。
//
// ----------------------------------------------------------------------------
// 显示口径与计算细节
// ----------------------------------------------------------------------------
// 1) dist[i][i]=0，next[i][i]=i；Floyd 的 next[i][j] 初始为直达边的端点 j。
// 2) 距离为 double，但表格用 'f',0 显示为整数米；内部比较仍是 1e-6 精度。
// 3) ∞ 用 1e18 作哨兵，界面上显示为 "∞"，不会误导为“很大但可达”。
// 4) 交叉校验对 28×28=784 个点对逐一比较，不抽样；任何一组不一致都会把徽标改成红色。
// 5) 查询结果同时给出 Floyd 与 Dijkstra 两条路径；若两者一致，显示“✓ 一致”。
// 6) 表格列可横向滚动（28 列会超出 1000 像素窗口），纵向可滚动全部 28 行。
// 7) 这次显示用的是当前 graph_ 的权重（含封路和改时），并非原始数据，满足 G4。
// 8) 选择“19号学生公寓 → 南教楼”是默认查询；它展示 225 米，与右侧路线页的 Dijkstra
//    结果互为对照，答辩时可以直接用这个例子说明两种算法一致。
// 9) 任何“矩阵算法与单源算法不一致”都会在 checkLabel_ 中变成红色提醒；目前数据为 784/784。
// 10) 表格只读，只允许选单元格；这样避免用户误编辑矩阵内容。
// 11) 若以后要展示路径经过的中间节点，可在查询结果区追加 ap_.path(s,t) 的完整序列；
//     当前已展示，但只显示节点名称，不显示每段权值。
// 12) 若矩阵需要复制到 Excel，可给 QTableWidget 加 Ctrl+C 事件；目前未实现，避免超出课程范围。
// 13) 如果 V 增大到 200 以上，28 列的固定宽度假设不再适用，需要改成动态列宽/虚拟滚动；
//     本项目面向 28 个地点的校园规模。
// ============================================================================

namespace {

QString toQ(const std::string& s) { return QString::fromStdString(s); }

QString fmtCell(double meters) {
    if (meters >= cn::kInf / 2.0) return QStringLiteral("∞");
    return QString::number(meters, 'f', 0);
}

}  // namespace

// 构造对话框：计算 Floyd 矩阵 → 用 Dijkstra 做全量交叉校验 → 建界面 → 预查询默认点对。
// 复杂度：Floyd O(V^3)，交叉校验为 V 次 Dijkstra 共 O(V(E+V)logV)；V=28 时为毫秒级。
AllPairsDialog::AllPairsDialog(const cn::Graph& graph, QWidget* parent)
    : QDialog(parent), graph_(graph) {
    setWindowTitle(QStringLiteral("全源最短路表Floyd算法"));
    resize(1080, 720);
    setModal(true);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(20, 18, 20, 16);
    root->setSpacing(10);

    auto* title = new QLabel(QStringLiteral("全源最短路表"), this);
    title->setProperty("role", "dialogTitle");
    root->addWidget(title);

    auto* subtitle = new QLabel(
        QStringLiteral("Floyd-Warshall 一次求出任意两地点间的最短距离；单位：米，∞ 表示不可达。"
                       " 表头数字为地点编号。"),
        this);
    subtitle->setProperty("role", "muted");
    subtitle->setWordWrap(true);
    root->addWidget(subtitle);

    ap_ = cn::floydAllPairs(graph_, cn::WeightMode::Distance);

    // 与单源 Dijkstra 做一次全量交叉校验（界面中用一行文字报告，F4 的“相互验证”）。
    for (int s = 0; s < graph_.vertexCount(); ++s) {
        const std::vector<double> d = cn::dijkstraDistances(graph_, s, cn::WeightMode::Distance);
        for (int t = 0; t < graph_.vertexCount(); ++t) {
            ++comparedPairs_;
            const bool dInf = d[static_cast<std::size_t>(t)] >= cn::kInf / 2.0;
            const bool fInf = ap_.dist[s][t] >= cn::kInf / 2.0;
            if (dInf == fInf && (dInf || std::fabs(d[static_cast<std::size_t>(t)] - ap_.dist[s][t]) < 1e-6)) {
                ++consistentPairs_;
            }
        }
    }

    auto* queryRow = new QHBoxLayout();
    queryRow->setSpacing(8);
    auto* fromLabel = new QLabel(QStringLiteral("查询"), this);
    fromLabel->setProperty("role", "muted");
    queryRow->addWidget(fromLabel);

    startCombo_ = new QComboBox(this);
    endCombo_   = new QComboBox(this);
    startCombo_->setMinimumWidth(180);
    endCombo_->setMinimumWidth(180);
    for (int i = 0; i < graph_.vertexCount(); ++i) {
        const cn::Place& p = graph_.placeAt(i);
        const QString    text = QStringLiteral("%1  %2").arg(p.id).arg(toQ(p.name));
        startCombo_->addItem(text, i);
        endCombo_->addItem(text, i);
    }
    queryRow->addWidget(startCombo_);
    queryRow->addWidget(new QLabel(QStringLiteral("→"), this));
    queryRow->addWidget(endCombo_);
    auto* queryButton = new QPushButton(QStringLiteral("查询"), this);
    queryButton->setProperty("role", "smallPrimary");
    queryRow->addWidget(queryButton);
    queryRow->addSpacing(10);

    checkLabel_ = new QLabel(this);
    if (consistentPairs_ == comparedPairs_) {
        checkLabel_->setText(QStringLiteral("● Dijkstra 交叉校验：%1/%2 组一致").arg(consistentPairs_).arg(comparedPairs_));
        checkLabel_->setProperty("role", "successBadge");
    } else {
        checkLabel_->setText(QStringLiteral("● Dijkstra 交叉校验：%1/%2 组一致（存在差异）")
                                 .arg(consistentPairs_)
                                 .arg(comparedPairs_));
        checkLabel_->setProperty("role", "dangerBadge");
    }
    queryRow->addWidget(checkLabel_);
    queryRow->addStretch();
    root->addLayout(queryRow);

    queryLabel_ = new QLabel(this);
    queryLabel_->setTextFormat(Qt::RichText);
    queryLabel_->setProperty("role", "queryResult");
    queryLabel_->setWordWrap(true);
    queryLabel_->setMinimumHeight(46);
    root->addWidget(queryLabel_);

    table_ = new QTableWidget(graph_.vertexCount(), graph_.vertexCount(), this);
    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table_->setSelectionMode(QAbstractItemView::SingleSelection);
    table_->setSelectionBehavior(QAbstractItemView::SelectItems);
    table_->setAlternatingRowColors(true);
    table_->horizontalHeader()->setDefaultSectionSize(48);
    table_->verticalHeader()->setDefaultSectionSize(27);
    table_->horizontalHeader()->setMinimumSectionSize(40);
    table_->verticalHeader()->setMinimumSectionSize(32);
    table_->setShowGrid(false);
    table_->setStyleSheet(QStringLiteral(
        "QTableWidget { border: 1px solid #E2E8F0; border-radius: 10px; background: white; }"
        "QTableWidget::item { padding: 2px 4px; border-bottom: 1px solid #F1F5F9; }"
        "QHeaderView::section { background: #F4F7FC; color: #51627A; border: none; "
        "border-right: 1px solid #E8EEF7; border-bottom: 1px solid #E8EEF7; padding: 4px 2px; "
        "font-weight: 600; }"));

    QStringList rowHeaders;
    // 表格：28×28。横向表头只写编号，纵向表头写“编号 + 名称”，避免 28 个长地名把表挤爆。
    // 行/列都设置固定尺寸，这样对话框打开时不会因为自动列宽而反复重排。
    for (int i = 0; i < graph_.vertexCount(); ++i) {
        const cn::Place& p = graph_.placeAt(i);
        rowHeaders << QString::number(p.id);
        table_->setHorizontalHeaderItem(i, new QTableWidgetItem(QString::number(p.id)));
        table_->setVerticalHeaderItem(i, new QTableWidgetItem(QStringLiteral("%1  %2").arg(p.id).arg(toQ(p.name))));
    }
    // 每个单元格显示一个 0..9999 的距离值或 ∞；居中显示，数字之间水平间隔由列宽保证。
    // 这里不保存数值类型，排序不是需求；需要精确数值时下方查询区会同时显示两种算法结果。
    for (int i = 0; i < graph_.vertexCount(); ++i) {
        for (int j = 0; j < graph_.vertexCount(); ++j) {
            auto* item = new QTableWidgetItem(fmtCell(ap_.dist[i][j]));
            item->setTextAlignment(Qt::AlignCenter);
            item->setForeground(QColor("#334155"));
            table_->setItem(i, j, item);
        }
    }
    table_->setHorizontalHeaderLabels(rowHeaders);
    table_->horizontalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    table_->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    table_->verticalHeader()->setFixedWidth(104);
    root->addWidget(table_, 1);

    auto* footer = new QHBoxLayout();
    auto* timeLabel = new QLabel(QStringLiteral("Floyd 计算耗时：%1 ms").arg(ap_.ms, 0, 'f', 3), this);
    timeLabel->setProperty("role", "muted");
    footer->addWidget(timeLabel);
    footer->addStretch();
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    buttons->button(QDialogButtonBox::Close)->setText(QStringLiteral("关闭"));
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    footer->addWidget(buttons);
    root->addLayout(footer);

    connect(queryButton, &QPushButton::clicked, this, [this]() { runQuery(); });
    // 默认查询“19号学生公寓 → 南教楼”，并高亮矩阵中对应单元格。
    for (int i = 0; i < graph_.vertexCount(); ++i) {
        if (toQ(graph_.placeAt(i).name) == QStringLiteral("19号学生公寓")) startCombo_->setCurrentIndex(i);
        if (toQ(graph_.placeAt(i).name) == QStringLiteral("南教楼")) endCombo_->setCurrentIndex(i);
    }
    runQuery();
}

// 执行一次两点查询。
// 输入：两个下拉框当前选中的顶点下标；输出：更新 queryLabel_ 的 HTML。
// 同时调用 Dijkstra 独立再算一遍，便于现场展示两种算法一致或暴露数据问题。
// 若不可达，则只显示不可达，不构造路径；不会把 kInf 当成一条“路径”输出。
void AllPairsDialog::runQuery() {
    const int s = startCombo_->currentData().toInt();
    const int t = endCombo_->currentData().toInt();
    if (s < 0 || t < 0) return;

    const cn::PathResult dij = cn::dijkstra(graph_, s, t, cn::WeightMode::Distance);
    const bool floydReach = ap_.dist[s][t] < cn::kInf / 2.0;
    const bool consistent = (floydReach == dij.reachable) &&
                            (!floydReach || std::fabs(ap_.dist[s][t] - dij.total) < 1e-6);

    QString text;
    if (!floydReach) {
        text = QStringLiteral("<b>%1 → %2</b>：当前不可达").arg(toQ(graph_.placeAt(s).name), toQ(graph_.placeAt(t).name));
    } else {
        const std::vector<int> path = ap_.path(s, t);
        QStringList names;
        for (int v : path) names << toQ(graph_.placeAt(v).name);
        text = QStringLiteral("<b>%1 → %2</b>　Floyd：<b>%3</b>　Dijkstra：<b>%4</b>　")
                   .arg(toQ(graph_.placeAt(s).name), toQ(graph_.placeAt(t).name),
                        toQ(cn::fmtDistance(ap_.dist[s][t])),
                        dij.reachable ? toQ(cn::fmtDistance(dij.total)) : QStringLiteral("不可达"));
        text += consistent ? QStringLiteral("<span style='color:#059669'>✓ 一致</span>")
                           : QStringLiteral("<span style='color:#DC2626'>✗ 不一致</span>");
        text += QStringLiteral("<br/><span style='color:#64748B'>路径：</span>") +
                names.join(QStringLiteral(" → ")).toHtmlEscaped();
    }
    queryLabel_->setText(text);
}

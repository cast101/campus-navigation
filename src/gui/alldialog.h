// alldialog.h —— F4 全源最短路表（Floyd）查询对话框
#pragma once

#include <QDialog>

#include "core/algorithms.h"
#include "core/graph.h"

class QComboBox;
class QLabel;
class QTableWidget;

// Floyd 全源表对话框。
// 构造时按当前 graph 计算矩阵，同时用 V 次 Dijkstra 交叉核对；对话框存活期间不改变图，
// 因此不需要处理“打开后路况又变化”的刷新问题（它总是模态打开的）。
class AllPairsDialog : public QDialog {
public:
    explicit AllPairsDialog(const cn::Graph& graph, QWidget* parent = nullptr);

private:
    // 读取两个下拉框并刷新查询结果区。
    void runQuery();

    // graph_ 只读引用；ap_ 是构造时计算的 28×28 矩阵。
    // consistentPairs_/comparedPairs_ 用于顶部“784/784 组一致”的徽标文案。
    const cn::Graph& graph_;
    cn::AllPairs     ap_;
    int              consistentPairs_ = 0;
    int              comparedPairs_   = 0;

    QComboBox*    startCombo_ = nullptr;
    QComboBox*    endCombo_   = nullptr;
    QLabel*       queryLabel_ = nullptr;
    QLabel*       checkLabel_ = nullptr;
    QTableWidget* table_      = nullptr;
};

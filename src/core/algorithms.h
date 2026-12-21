// algorithms.h —— 路径计算模块（F3 / F4 / G2 / G3 的算法实现）
// 所有顶点参数统一使用"图上标号"Tindex（0..n-1），不是地点编号；
// 调用方用 Graph::indexOf(placeId) 转换，避免两套编号混用导致越界。
#pragma once

#include <vector>

#include "graph.h"

namespace cn
{

// 不可达的哨兵值：用 1e18 而不是 inf，避免多次相加后出现 nan
constexpr double kInf = 1e18;

struct SearchStats
{
    long long visited = 0;     // 出堆（被确定）的顶点数
    long long relaxations = 0; // 松弛次数
    double ms = 0.0;           // 计时（毫秒）
};

struct PathResult
{
    bool reachable = false;         // 是否可达
    double total = 0.0;             // 总权重（按所用策略是米或秒）
    std::vector<int> nodes;         // 途经顶点下标序列，含起点与终点
    std::vector<int> roadIds;       // 每段对应的道路下标
    std::vector<double> segWeights; // 每段的权重
    SearchStats stats;
};

// 单源最短路（Dijkstra + 自行实现的二叉堆）：F3 的核心,返回完整 PathResult
PathResult dijkstra(const Graph &g, int src, int dst, WeightMode mode);

// 只返回从 src 到所有顶点的距离数组，不构造路径序列。用途：Floyd 交叉验证、观光点两两距离矩阵复用。省掉路径回溯的开销
std::vector<double> dijkstraDistances(const Graph &g, int src, WeightMode mode);

// 全源最短路（Floyd-Warshall）：F4
struct AllPairs
{
    std::vector<std::vector<double>> dist;
    std::vector<std::vector<int>> next; // 下一跳顶点下标，-1 表示不可达
    double ms = 0.0;

    bool hasPath(int i, int j) const
    {
        return next[i][j] >= 0 || i == j;
    }
    std::vector<int> path(int i, int j) const;
};

AllPairs floydAllPairs(const Graph &g, WeightMode mode);

// 途经指定中间点（G2 策略③）：把分段最短路拼起来，顺序由调用方给定
PathResult viaWaypoints(const Graph &g, const std::vector<int> &stops, WeightMode mode);

// 观光路线规划（G3）
struct TourResult
{
    std::vector<int> order; // 访问顺序（顶点下标）
    double total = kInf;
    bool provenOptimal = false; // 穷举法得到的结果标记为"已证明最优"
};

// 贪心最近邻 + 2-opt 局部改进：近似解
TourResult greedyTour(const Graph &g, const std::vector<int> &points, WeightMode mode);
// 穷举全部访问顺序：仅用于 k 较小时给贪心解做对照（出报告用）
TourResult optimalTour(const Graph &g, const std::vector<int> &points, WeightMode mode);
// 按给定顺序走一圈的总权重
double tourLengthOfOrder(const Graph &g, const std::vector<int> &order, WeightMode mode);

} // namespace cn

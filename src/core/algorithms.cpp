// algorithms.cpp —— 路径计算模块实现
//
// 三个核心算法：
//   Dijkstra（二叉堆 + 惰性删除）        O((V+E) log V)   单源，F3
//   Floyd-Warshall                       O(V^3)           全源，F4
//   贪心最近邻 + 2-opt                    O(k^3) 级别      观光路线，G3
#include "algorithms.h"

#include <algorithm>
#include <chrono>
#include <numeric>

#include "heap.h"

// ============================================================================
// 算法实现总说明
// ----------------------------------------------------------------------------
// 本文件只做“图的路径计算”，不读取文件、不依赖 Qt，便于单元测试和复用。
// 对外接口使用顶点下标（0..n-1），不是地点编号；编号到下标的转换由 Graph 完成。
//
//   Dijkstra：二叉堆 + 惰性删除。每次弹出当前最短距离尚未确定的顶点 u，再对
//             所有未封路邻边进行松弛。使用自行实现的 BinaryHeap，复杂度
//             O((V+E) log V)（更准确地说是 O(E log E)，E<=V^2，与 O(E log V) 同阶）。
//   Floyd：   三重循环，dp[i][j] 逐步允许经过中转点 0..k；时间 O(V^3)，
//             空间 O(V^2)，同时保存 next 矩阵供还原路径。
//   途经点：  按给定顺序分段调用 Dijkstra 后拼接，段与段之间去掉重复起点。
//   游览规划：先用 Dijkstra 求 k 个景点两两之间的最短路，再在 k 点完全图上
//             求开放路径 TSP 的近似解；k<=9 时穷举 (k-1)! 个顺序作对照。
//
// 约定：
//   - 边权由 Graph::weight(e, mode) 决定，算法只认 double 权值；
//   - 距离与时间相互独立，因此同一个图可以用不同 mode 得到不同最优路径；
//   - 不可达用 kInf（1e18）表示，避免使用 infinity 后相加出现 NaN。
// ============================================================================
        
namespace cn
{
namespace
{

// 堆元素：把"当前最短距离"和"顶点"打包，按距离比较。
// 只存 {dist, vertex}，不存可行路径本身；路径通过 prevNode/prevRoad 回溯。
struct QNode
{
    double dist;
    int v;
};

// Compare(a,b)==true 表示 a 应排在 b 前面。搭配 BinaryHeap 就是小顶堆。
// 这里只比较 dist；相同距离时弹出顺序取决于堆内部顺序，不影响最短路权值。
struct QNodeGreater
{
    bool operator()(const QNode &a, const QNode &b) const
    {
        return a.dist < b.dist;
    }
};

// Dijkstra 主体：从 src 出发计算到所有顶点的最短路。
// 输入：g 图、src 源点下标、mode 权重口径。
// 输出：dist 距离数组、prevNode 前驱顶点、prevRoad 前驱道路下标、stats 统计。
// 算法：
//   1) dist[src]=0，其余 kInf(最大)，堆中压入 {0, src}；
//   2) 每次取出最小 dist 的顶点；若该值比 dist[u] 大，说明是旧堆项（惰性删除）；
//   3) 对每条未封路邻边做松弛，只有变短才更新并压堆；
//   4) 堆空后 dist/prev 即最终结果。
// 复杂度：每条有向邻接边最多压堆一次，O((V+E) log V)；本函数不提前停止，
// 因此顺便得到单源到所有点的距离，可复用于 Floyd 交叉验证和游览规划。
void runDijkstra(const Graph &g, int src, WeightMode mode, std::vector<double> &dist, std::vector<int> &prevNode,
                 std::vector<int> &prevRoad, SearchStats &stats)
{
    const int n = g.vertexCount();                    // 计算结点个数
    dist.assign(static_cast<std::size_t>(n), kInf);   // 全部初始化为 kInf
    prevNode.assign(static_cast<std::size_t>(n), -1); // 全部初始化为 -1
    prevRoad.assign(static_cast<std::size_t>(n), -1); // 全部初始化为 -1

    if (src < 0 || src >= n) // 越界检查
        return;

    dist[src] = 0.0;
    BinaryHeap<QNode, QNodeGreater> heap; // 创建最小堆heap
    heap.push(QNode{0.0, src});

    while (!heap.empty())
    {
        const QNode cur = heap.pop(); // 取出堆顶
        if (cur.dist > dist[cur.v])
            continue; // 惰性删除：过期的堆元素直接丢弃
        ++stats.visited;

        /*惰性删除：同一个顶点可能被多次压堆（每次松弛变短都压一次）。
        弹出时如果 cur.dist 比当前 dist[cur.v] 大，说明这是旧项，直接丢弃，不处理。
        这是不用 decrease-key 的代价与收益：堆可能比顶点数大，但实现简单。
        非过期项才 visited++，表示这个顶点的最短距离被"确定"了。
        Dijkstra 的正确性保证：非负权下，第一个以最小距离出堆的顶点，其距离就是最终最短距离。
        */

        //松弛邻边
        for (const Edge &e : g.neighbors(cur.v))
        {
            if (g.isRoadBlocked(e.roadId))
                continue; // 动态路况：封路即视作该边不存在
            const double w = g.weight(e, mode);
            if (w < 0.0)
                continue; // 防御：负权边不适合 Dijkstra
            const double cand = cur.dist + w;
            if (cand < dist[e.to])
            { // 找到更短的路径，松弛
                dist[e.to] = cand;
                prevNode[e.to] = cur.v;
                prevRoad[e.to] = e.roadId;
                heap.push(QNode{cand, e.to});
                ++stats.relaxations;
            }
            /*松弛：如果 cand < dist[e.to]，说明找到更短路径，
            更新 dist[e.to]、记录前驱 prevNode[e.to] = cur.v 和前驱道路 prevRoad[e.to] = e.roadId，
            把新距离压堆，relaxations++
            */
        }
    }
}

// 返回从 t0 到当前时刻的毫秒数，用于界面上的算法统计展示。
// 用 steady_clock（单调时钟，不受系统时间调整影响）算从 t0 到现在的毫秒数，转成 double 返回。
// 供 PathResult::stats.ms 和 AllPairs::ms 用。
double elapsedMs(std::chrono::steady_clock::time_point t0)
{
    const auto t1 = std::chrono::steady_clock::now();
    return std::chrono::duration<double, std::milli>(t1 - t0).count();
}

// 由 prevNode 数组从 dst 回溯到 src，再反转为正序路径。
// 用途：获取最短的结点路径组
// 防御：若 prev 链长度异常（数据错误/环路），返回空序列而不是死循环。
std::vector<int> reconstruct(const std::vector<int> &prevNode, int src, int dst)
{
    std::vector<int> rev;
    for (int v = dst; v != -1; v = prevNode[v])
    {
        rev.push_back(v);
        if (v == src)
            break;
        if (rev.size() > prevNode.size() + 1)
        {
            rev.clear();
            break;
        } // 防御死循环
    }
    std::reverse(rev.begin(), rev.end());
    if (rev.empty() || rev.front() != src)
        return {};
    return rev;
}

// 观光点两两距离矩阵（G3 用）：对 k 个点各跑一次单源最短路。
// 输入 points 中存的是顶点下标；输出 D[i][j] 的 i、j 是 points 中的位置。
// 注意这个区别：早期版本直接把列表位置当顶点下标，导致矩阵错位，
// 贪心解明显偏大；测试用例 10/14 专门覆盖了这一类下标混用的问题。
std::vector<std::vector<double>> pairDistances(const Graph &g, const std::vector<int> &points, WeightMode mode)
{
    std::vector<std::vector<double>> d(points.size(), std::vector<double>(points.size(), kInf));
    for (std::size_t i = 0; i < points.size(); ++i)
    {
        const std::vector<double> fromI = dijkstraDistances(g, points[i], mode);
        for (std::size_t j = 0; j < points.size(); ++j)
        {
            d[i][j] = fromI[static_cast<std::size_t>(points[j])];
        }
    }
    return d;
}

} // namespace

// 单源单目的最短路接口（F3）。
// 返回 PathResult：nodes 为顶点序列（含起终点），roadIds[k] 为第 k 段道路，
// segWeights 为每段权重。若不可达，reachable=false 且 nodes 为空。
PathResult dijkstra(const Graph &g, int src, int dst, WeightMode mode)
{
    // g为图，src为起点结点，dst为终点结点
    PathResult r;
    const int n = g.vertexCount();                  // 获取图的顶点个数
    if (src < 0 || src >= n || dst < 0 || dst >= n) // 越界直接返回
        return r;

    std::vector<double> dist;
    std::vector<int> prevNode, prevRoad;
    const auto t0 = std::chrono::steady_clock::now(); // 起始时间
    runDijkstra(g, src, mode, dist, prevNode, prevRoad, r.stats);
    r.stats.ms = elapsedMs(t0); // 计算找完之后花费的时间

    if (dist[dst] >= kInf / 2.0)
        return r; // 不可达

    r.reachable = true;
    r.total = dist[dst];                       // 走过的总长度
    r.nodes = reconstruct(prevNode, src, dst); // 经过的各个结点
    for (std::size_t i = 1; i < r.nodes.size(); ++i)
    {
        const int v = r.nodes[i];
        r.roadIds.push_back(prevRoad[v]);
        r.segWeights.push_back(dist[v] - dist[r.nodes[i - 1]]);
    }
    /*对路径上每一段（nodes[i-1] → nodes[i]）：
    roadIds 取 prevRoad[v]，即到达 v 的那条边的道路下标，界面层用它高亮边；
    segWeights 用 dist[v] - dist[nodes[i-1]] 算。
    因为最短路径上每段都满足 dist[v] = dist[prev] + w，差值就是这段边的权重。
    循环从 i = 1 开始，所以 roadIds/segWeights 比 nodes 少一个元素，长度对齐（边数 = 顶点数 - 1）。
    */
    return r;
}

// 只返回单源距离数组的轻量版本，供 Floyd 交叉验证与景点两两距离复用。
// 相比 dijkstra() 省去了路径回溯，复杂度仍为 O((V+E) log V)。
std::vector<double> dijkstraDistances(const Graph &g, int src, WeightMode mode)
{
    SearchStats stats;
    std::vector<double> dist;
    std::vector<int> prevNode, prevRoad;
    runDijkstra(g, src, mode, dist, prevNode, prevRoad, stats);
    return dist;
}

// Floyd-Warshall 全源最短路（F4）。
// 弗洛伊德算法
// 输入：图 g 与权重 mode；输出：dist[i][j] 与 next[i][j]。
// 初始化时跳过封路，保证矩阵与当前路况一致；循环按 k 逐步扩大中转点集合。
// 复杂度：三重循环 O(V^3)，空间 O(V^2)。V=28 时 21952 次内层运算，适合直接展示。
AllPairs floydAllPairs(const Graph &g, WeightMode mode)
{
    AllPairs ap;
    const int n = g.vertexCount(); //统计结点个数
    ap.dist.assign(static_cast<std::size_t>(n), std::vector<double>(static_cast<std::size_t>(n), kInf));
    ap.next.assign(static_cast<std::size_t>(n), std::vector<int>(static_cast<std::size_t>(n), -1));

    for (int i = 0; i < n; ++i)
    {
        ap.dist[i][i] = 0.0;
        ap.next[i][i] = i;
    }
    // 初始化：直达边（多条平行边取最短）
    for (int u = 0; u < n; ++u)
    {
        for (const Edge &e : g.neighbors(u))
        {
            if (g.isRoadBlocked(e.roadId))
                continue;
            const double w = g.weight(e, mode);
            if (w < ap.dist[u][e.to])
            {
                ap.dist[u][e.to] = w;
                ap.next[u][e.to] = e.to;
            }
        }
    }

    const auto t0 = std::chrono::steady_clock::now();
    // 三重循环：k 表示"允许经过的中转点集合"逐步扩大
    for (int k = 0; k < n; ++k)
    {
        for (int i = 0; i < n; ++i)
        {
            if (ap.dist[i][k] >= kInf / 2.0)
                continue; // 剪枝
            for (int j = 0; j < n; ++j)
            {
                const double cand = ap.dist[i][k] + ap.dist[k][j];
                if (cand < ap.dist[i][j])
                {
                    ap.dist[i][j] = cand;
                    ap.next[i][j] = ap.next[i][k];
                }
            }
        }
    }
    ap.ms = elapsedMs(t0);
    return ap;
}

// 使用 Floyd 的 next 矩阵还原 i->j 的路径（含两端）；不可达时返回空。
// 复杂度 O(path length)；若 next 形成异常环，限制长度并返回空以保证安全。
std::vector<int> AllPairs::path(int i, int j) const
{
    std::vector<int> out;
    const std::size_t n = next.size();
    if (i < 0 || j < 0 || static_cast<std::size_t>(i) >= n || static_cast<std::size_t>(j) >= n)
        return out;
    if (next[static_cast<std::size_t>(i)][static_cast<std::size_t>(j)] < 0)
        return out;

    int cur = i;
    out.push_back(cur);
    while (cur != j)
    {
        cur = next[static_cast<std::size_t>(cur)][static_cast<std::size_t>(j)];
        if (cur < 0 || out.size() > n + 1)
        {
            out.clear();
            return out;
        }
        out.push_back(cur);
    }
    return out;
}

// 途经点导航（G2③）：stops 按“起点、途经点1、…、终点”的顺序给出。
// 对相邻两站各调用一次 Dijkstra，再把各段拼接为一条完整的 PathResult。
// 复杂度：k 段 Dijkstra，总 O(k (V+E) log V)；只比顺序调用多个单源查询多一次拼接。
/*执行流程：
stops = [S, W1, W2, D]
         ↓
i=1: dijkstra(S → W1)   得到第1段
i=2: dijkstra(W1 → W2)  得到第2段
i=3: dijkstra(W2 → D)   得到第3段
         ↓
拼接成 S → … → W1 → … → W2 → … → D
*/
PathResult viaWaypoints(const Graph &g, const std::vector<int> &stops, WeightMode mode)
{
    PathResult r;
    if (stops.size() < 2)
        return r;

    for (std::size_t i = 1; i < stops.size(); ++i)
    {
        const PathResult seg = dijkstra(g, stops[i - 1], stops[i], mode);
        r.stats.visited += seg.stats.visited;
        r.stats.relaxations += seg.stats.relaxations;
        r.stats.ms += seg.stats.ms;
        if (!seg.reachable)
        {
            r.reachable = false;
            r.total = kInf;
            return r;
        }
        r.total += seg.total;
        if (i == 1)
        {
            r.nodes = seg.nodes;
            r.roadIds = seg.roadIds;
            r.segWeights = seg.segWeights;
        }
        else
        {
            // 拼接：跳过本段起点（它是上一段的终点），避免重复
            for (std::size_t k = 1; k < seg.nodes.size(); ++k)
                r.nodes.push_back(seg.nodes[k]);
            r.roadIds.insert(r.roadIds.end(), seg.roadIds.begin(), seg.roadIds.end());
            r.segWeights.insert(r.segWeights.end(), seg.segWeights.begin(), seg.segWeights.end());
        }
    }
    r.reachable = true;
    return r;
}

// 游览路线近似算法（G3）：最近邻贪心 + 2-opt 局部改进。
// 输入：points（k 个景点下标，第一个点固定为起点）。
// 输出：访问顺序与总路程；total=kInf 表示有景点不可达。
// 思路：
//   1) 先求 k 个景点两两最短路，作为 k 点完全图的边权；
//   2) 最近邻：从起点出发，每次访问离当前位置最近的未访问点；
//   3) 2-opt：枚举反转 i..j 的子路径，若两条边界边的长度之和变小就接受，
//      直到没有改进。开放路径不需要回到起点，因此边界 j==k-1 时只算一条边。
// 复杂度：两两 Dijkstra O(k(V+E)logV)；贪心 O(k^2)；2-opt 最坏 O(k^3)。
// 说明：这是启发式算法，不保证全局最优；k<=9 时用 optimalTour 给出现场对照。
TourResult greedyTour(const Graph &g, const std::vector<int> &points, WeightMode mode)
{
    TourResult tr;
    const std::size_t k = points.size();
    if (k == 0)
        return tr;
    if (k <= 2)
    {
        tr.order = points;
        tr.total = (k == 2) ? (dijkstraDistances(g, points[0], mode)[static_cast<std::size_t>(points[1])]) : 0.0;
        return tr;
    }

    const auto D = pairDistances(g, points, mode);

    // 第一步：最近邻贪心 —— 从第一个观光点出发，每次走"离当前位置最近"的未访问点
    std::vector<std::size_t> idx(k, 0);
    std::vector<char> used(k, 0);
    idx[0] = 0;
    used[0] = 1;
    double total = 0.0;
    for (std::size_t step = 1; step < k; ++step)
    {
        std::size_t best = static_cast<std::size_t>(-1);
        double bestD = kInf;
        for (std::size_t j = 0; j < k; ++j)
        {
            if (used[j])
                continue;
            const double d = D[idx[step - 1]][j];
            if (d < bestD)
            {
                bestD = d;
                best = j;
            }
        }
        if (best == static_cast<std::size_t>(-1) || bestD >= kInf / 2.0)
        {
            tr.total = kInf;
            return tr;
        }
        idx[step] = best;
        used[best] = 1;
        total += bestD;
    }

    // 第二步：2-opt 局部改进 —— 反转一段访问顺序，能变短就接受
    bool improved = true;
    int guard = 0;
    while (improved && guard++ < 2000)
    {
        improved = false;
        for (std::size_t i = 1; i + 1 < k; ++i)
        {
            for (std::size_t j = i + 1; j < k; ++j)
            {
                const double before = D[idx[i - 1]][idx[i]] + (j + 1 < k ? D[idx[j]][idx[j + 1]] : 0.0);
                const double after = D[idx[i - 1]][idx[j]] + (j + 1 < k ? D[idx[i]][idx[j + 1]] : 0.0);
                if (after + 1e-9 < before)
                {
                    std::reverse(idx.begin() + static_cast<std::ptrdiff_t>(i),
                                 idx.begin() + static_cast<std::ptrdiff_t>(j + 1));
                    total += after - before;
                    improved = true;
                }
            }
        }
    }

    tr.total = total;
    for (std::size_t i = 0; i < k; ++i)
        tr.order.push_back(points[idx[i]]);
    return tr;
}

// 穷举游览顺序（G3 对照，仅小规模使用）。
// 固定第一个景点为起点，枚举其余 (k-1)! 个排列，逐一计算路径长度并取最小。
// 复杂度：O(k! * k)，k=9 时约 36 万次比较，仍然是毫秒级；k>9 直接返回未证明最优。
TourResult optimalTour(const Graph &g, const std::vector<int> &points, WeightMode mode)
{
    TourResult tr;
    const std::size_t k = points.size();
    if (k == 0)
        return tr;
    if (k == 1)
    {
        tr.order = points;
        tr.total = 0.0;
        tr.provenOptimal = true;
        return tr;
    }
    if (k > 9)
        return tr; // 9! 已接近 36 万，超过就不穷举了

    const auto D = pairDistances(g, points, mode);

    std::vector<std::size_t> perm(k);
    std::iota(perm.begin(), perm.end(), 0); // 固定起点为第一个点，其余全排列
    double best = kInf;
    std::vector<std::size_t> bestPerm;

    do
    {
        double sum = 0.0;
        bool ok = true;
        for (std::size_t i = 1; i < k; ++i)
        {
            const double d = D[perm[i - 1]][perm[i]];
            if (d >= kInf / 2.0)
            {
                ok = false;
                break;
            }
            sum += d;
        }
        if (ok && sum < best)
        {
            best = sum;
            bestPerm = perm;
        }
    } while (std::next_permutation(perm.begin() + 1, perm.end()));

    if (best >= kInf / 2.0)
        return tr;
    tr.total = best;
    tr.provenOptimal = true;
    for (std::size_t i = 0; i < k; ++i)
        tr.order.push_back(points[bestPerm[i]]);
    return tr;
}

// 按给定顺序访问的总最短路长度，用于计算“输入顺序”的对照值。
// 注意这里不是把相邻景点按地图直线相加，而是用 Dijkstra 求出的最短路距离相加。
double tourLengthOfOrder(const Graph &g, const std::vector<int> &order, WeightMode mode)
{
    if (order.size() < 2)
        return 0.0;
    const auto D = pairDistances(g, order, mode);
    double sum = 0.0;
    for (std::size_t i = 1; i < order.size(); ++i)
    {
        const double d = D[i - 1][i];
        if (d >= kInf / 2.0)
            return kInf;
        sum += d;
    }
    return sum;
}

} // namespace cn
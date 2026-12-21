// graph.cpp —— 图建模实现
#include "graph.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <limits>

namespace cn {

// 根据 CampusData 构建无向图：
//   - 地点数组的顺序就是算法使用的顶点下标；
//   - 每条道路生成两条有向边（a->b、b->a），Edge 中保存距离、步行时间和骑行标记；
//   - 同时建立 idToIndex_ 映射，使界面/CLI 可以使用地点编号，而算法只使用下标。
// 复杂度 O(V+E)；build 会清空旧图的封路状态，因此“恢复初始路况”可以直接重建。
void Graph::build(const CampusData& data) {
    data_ = data;
    const int n = static_cast<int>(data_.places.size());
    adj_.assign(n, {});
    blocked_.assign(data_.roads.size(), 0);

    idToIndex_.assign(1, -1);
    int maxId = 0;
    for (const Place& p : data_.places) maxId = std::max(maxId, p.id);
    idToIndex_.assign(static_cast<std::size_t>(maxId) + 1, -1);
    for (int i = 0; i < n; ++i) {
        const int id = data_.places[i].id;
        if (id >= 0) idToIndex_[static_cast<std::size_t>(id)] = i;
    }

    for (int r = 0; r < static_cast<int>(data_.roads.size()); ++r) {
        const Road& rd = data_.roads[r];
        const int   a  = indexOf(rd.u);
        const int   b  = indexOf(rd.v);
        if (a < 0 || b < 0 || a == b) continue;  // 校验阶段已报错，这里保持健壮
        adj_[a].push_back(Edge{b, r, rd.distance, rd.walkTime, rd.canBike});
        adj_[b].push_back(Edge{a, r, rd.distance, rd.walkTime, rd.canBike});
    }
}

int Graph::indexOf(int placeId) const {
    if (placeId < 0 || placeId >= static_cast<int>(idToIndex_.size())) return -1;
    return idToIndex_[static_cast<std::size_t>(placeId)];
}

// 按策略返回一条边的非负权重，是“距离”和“时间”两套口径的唯一出口。
// Distance：米；WalkTime：仅步行秒数；MinTime：可骑行时取步行/骑行耗时较小者。
// 若数据中速度为 0，按原步行时间兜底，避免除以 0 得到无穷大。
double Graph::weight(const Edge& e, WeightMode mode) const {
    switch (mode) {
    case WeightMode::Distance:
        return e.distance;
    case WeightMode::WalkTime:
        return e.walkTime;
    case WeightMode::MinTime: {
        // 最少通行时间：可骑行的路段按骑行速度折算，与步行时间取较小值
        if (e.canBike && data_.meta.bikeSpeed > 0.0) {
            const double byBike = e.distance / data_.meta.bikeSpeed;
            return std::min(e.walkTime, byBike);
        }
        return e.walkTime;
    }
    }
    return std::numeric_limits<double>::infinity();
}

// 动态封路/开通（G4）：只改 blocked_ 标记，不重建邻接表。
// 之后所有 Dijkstra/Floyd 都会读取该标记并跳过被封闭的道路，因此立即生效。
bool Graph::setRoadBlocked(int roadId, bool blocked) {
    if (roadId < 0 || roadId >= static_cast<int>(blocked_.size())) return false;
    blocked_[static_cast<std::size_t>(roadId)] = blocked ? 1 : 0;
    return true;
}

bool Graph::isRoadBlocked(int roadId) const {
    if (roadId < 0 || roadId >= static_cast<int>(blocked_.size())) return false;
    return blocked_[static_cast<std::size_t>(roadId)] != 0;
}

// 修改某条道路的步行时间（G4 扩展）。
// 输入：道路下标与新的秒数；输出：是否成功。
// 注意 Edge.walkTime 是 road 数据的副本，邻接表与 data_.roads 必须同时更新，
// 否则会出现“表里已经改了，但导航仍按旧时间计算”的隐蔽 bug。
// 允许 0 秒（用于特殊演示），但拒绝负数/NaN/Inf。
bool Graph::setRoadWalkTime(int roadId, double seconds) {
    if (roadId < 0 || roadId >= static_cast<int>(data_.roads.size())) return false;
    if (!std::isfinite(seconds) || seconds < 0.0) return false;
    data_.roads[static_cast<std::size_t>(roadId)].walkTime = seconds;
    // 邻接表里的 Edge 是道路数据的副本，必须同步修改；否则下次导航仍用旧时间。
    for (std::vector<Edge>& list : adj_) {
        for (Edge& e : list) {
            if (e.roadId == roadId) e.walkTime = seconds;
        }
    }
    return true;
}

// 名称/类别模糊匹配（F2 的底层实现之一）。
// 不匹配简介，避免“简介里出现食堂/公寓”等造成大量无关命中。
// 空关键字返回全部；结果返回地点编号，调用方再用 indexOf 转下标。
std::vector<int> Graph::findByName(const std::string& keyword) const {
    std::vector<int> hits;
    if (keyword.empty()) {
        for (const Place& p : data_.places) hits.push_back(p.id);
        return hits;
    }
    // 关键字转小写，实现英文/数字的大小写不敏感；中文按 UTF-8 字节直接子串匹配
    std::string key = keyword;
    for (char& c : key) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    for (const Place& p : data_.places) {
        // 只在"名称 + 类别"里匹配：把简介也纳入会带来大量无关命中
        // （例如简介里提到"临近教师公寓"的北门会在搜索"公寓"时被命中）
        std::string hay = p.name + " " + p.category;
        for (char& c : hay) {
            if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        }
        if (hay.find(key) != std::string::npos) hits.push_back(p.id);
    }
    return hits;
}

// F2 综合检索：编号精确 + 名称/类别模糊，合并去重。
// 数字串先尝试按编号精确命中（如 19 -> 工科楼E座），再继续做文本子串匹配，
// 所以 "19" 也会命中名称里的 "19号学生公寓"；这正是“编号或名称”两种查法的并集。
// 复杂度 O(V * L)，V=28、L 为关键字长度，可忽略；空关键字返回全部。
std::vector<int> Graph::search(const std::string& keyword) const {
    // 先去掉首尾空白，避免用户从表格/输入框粘贴时带空格导致匹配失败。
    std::size_t b = 0;
    std::size_t e = keyword.size();
    while (b < e && std::isspace(static_cast<unsigned char>(keyword[b]))) ++b;
    while (e > b && std::isspace(static_cast<unsigned char>(keyword[e - 1]))) --e;
    const std::string key = keyword.substr(b, e - b);
    if (key.empty()) {
        std::vector<int> all;
        all.reserve(data_.places.size());
        for (const Place& p : data_.places) all.push_back(p.id);
        return all;
    }

    std::vector<int> hits;
    // 规则 1：纯数字时按编号精确命中。即使名称里出现 19 也要保留编号 19 的结果。
    bool numeric = true;
    for (char c : key) {
        if (!std::isdigit(static_cast<unsigned char>(c))) { numeric = false; break; }
    }
    if (numeric) {
        try {
            std::size_t used = 0;
            const int id = std::stoi(key, &used);
            if (used == key.size() && indexOf(id) >= 0) hits.push_back(id);
        } catch (...) {
            // 超出 int 范围的超长数字串按普通文本查询处理，不抛异常。
        }
    }

    // 规则 2：名称 + 类别做不区分大小写的子串匹配。
    std::string lowerKey = key;
    for (char& c : lowerKey) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    for (const Place& p : data_.places) {
        std::string hay = p.name + " " + p.category;
        for (char& c : hay) {
            if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        }
        if (hay.find(lowerKey) == std::string::npos) continue;
        if (std::find(hits.begin(), hits.end(), p.id) == hits.end()) hits.push_back(p.id);
    }
    return hits;
}

}  // namespace cn

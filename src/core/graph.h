// graph.h —— 图建模模块
// 把 CampusData（地点表 + 道路表）转换成邻接表形式的无向带权图。
// 关键设计：
//   1) 边的两种权重（距离 / 时间）分别保存在 Edge 上，weight() 按策略取值，
//      上层算法只认"边权"，不关心用的是哪一种口径；
//   2) 封路通过 blocked 标记实现，不需要重建图，天然支持 G4 的动态路况；
//   3) 图内部持有数据副本，调用方的 CampusData 可以随时被替换（重载地图）。
#pragma once

#include <string>
#include <vector>

#include "model.h"

// ============================================================================
// 图建模接口
// Graph 把 CampusData 转成临接表，并保存一份内部数据副本；它同时维护：
//   - 地点编号 → 顶点下标映射（算法只用下标）；
//   - 每条边的距离/步行时间/骑行标记；
//   - blocked_ 封路数组，支持运行时动态路况；
//   - search()/findByName() 查询。
// Graph 不负责文件解析，也不负责显示；所有路径计算在 algorithms.cpp。
// ============================================================================
namespace cn
{

// 邻接表中的一条有向边；与无向 Road 不同，这里记录的是“从当前顶点到 to”。
struct Edge
{
    int to = -1;     // 另一端顶点的下标（不是编号）
    int roadId = -1; // 对应 CampusData::roads 的下标，便于高亮与封路
    double distance = 0.0;
    double walkTime = 0.0;
    bool canBike = false;
};

class Graph
{
  public:
    void build(const CampusData &data);

    int vertexCount() const //返回顶点个数
    {
        return static_cast<int>(adj_.size());
    }
    const std::vector<Place> &places() const
    {
        return data_.places;
    }
    const std::vector<Road> &roads() const
    {
        return data_.roads;
    }
    const MapMeta &meta() const
    {
        return data_.meta;
    }
    double bikeSpeed() const
    {
        return data_.meta.bikeSpeed;
    }

    int indexOf(int placeId) const; // 编号 -> 下标，找不到为 -1
    const Place &placeAt(int index) const
    {
        return data_.places[index];
    }

    const std::vector<Edge> &neighbors(int index) const
    {
        return adj_[index];
    }
    int degree(int index) const
    {
        return static_cast<int>(adj_[index].size());
    }

    // 按策略计算一条边的权重（三种口径的唯一出口）
    double weight(const Edge &e, WeightMode mode) const;

    // 动态路况（G4）：返回 false 表示道路下标非法
    bool setRoadBlocked(int roadId, bool blocked);
    bool isRoadBlocked(int roadId) const;

    // 动态修改某条道路的步行时间（G4 扩展），同步更新图与底层数据副本。
    // 返回 false 表示道路下标非法或时间不是非负有限数。
    bool setRoadWalkTime(int roadId, double seconds);

    // 名称/类别模糊匹配（F2），返回地点编号列表；空关键字返回全部
    std::vector<int> findByName(const std::string &keyword) const;

    // F2 综合检索：编号精确匹配 + 名称/类别模糊匹配，结果合并去重。
    // 例如输入 "19" 会同时命中编号 19（工科楼E座）和名称含 "19" 的 19号学生公寓。
    // 空关键字返回全部地点。匹配不区分 ASCII 字母大小写。
    std::vector<int> search(const std::string &keyword) const;

  private:
    CampusData data_;
    std::vector<std::vector<Edge>> adj_;
    std::vector<int> idToIndex_;
    std::vector<unsigned char> blocked_;
};

} // namespace cn

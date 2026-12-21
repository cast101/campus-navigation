// model.h —— 校园导航系统的数据模型（纯 C++，不依赖 Qt）
// 约定：一个地点 = 图的顶点，一条道路 = 无向图的边；距离与时间两种权重独立存储。
// 本文件里只保存数据文件里有什么
#pragma once

#include <string>
#include <vector>

// ============================================================================
// 基础数据模型（纯 C++）
// Place/Road 对应数据文件里的一个 [place]/[road]；CampusData 是完整的图数据快照。
// 这一层不包含算法与校验，只定义“图里有什么”。
// ============================================================================
namespace cn
{

// 权重策略：同一张图，三种权重口径。
// 枚举名与界面文案通过 weightModeName() 统一映射，避免多处硬编码中文字符串。
enum class WeightMode
{
    Distance, // 最短距离（米）
    WalkTime, // 最少步行时间（秒）
    MinTime   // 最少通行时间：可骑行的路按骑行速度折算
};

inline const char *weightModeName(WeightMode m)
{
    switch (m)
    {
    case WeightMode::Distance:
        return "最短距离";
    case WeightMode::WalkTime:
        return "最少步行时间";
    case WeightMode::MinTime:
        return "最少通行时间";
    }
    return "未知";
}
/*inline 让这个函数可以定义在头文件里而不违反 ODR（单一定义规则）——多个 .cpp
包含这个头文件时，链接器会把它们合并成一份，不会报重复定义。 返回 const char* 而不是
std::string：这些是字符串字面量，生命周期是静态的，返回指针零拷贝、零分配。调用方需要 std::string 时再构造即可。
这个函数的作用是把枚举和中文文案集中在一处。界面层、日志层、导出层要显示"最短距离"时都调它，
而不是各自硬编码 "最短距离"。将来改文案（比如改成"距离最短"）只改这一处。
switch 没有 default 分支，末尾的 return "未知"; 是兜底。当前三个枚举值都覆盖了，编译器不会告警；但如果将来给 WeightMode
加第四个值， 这个 switch 不会提醒你补分支，会静默落到 "未知"。更稳的写法是加 default: 或编译时开 -Wswitch-enum
*/

// 地点（顶点）
struct Place
{
    int id = 0;           // 编号，从 1 开始，全局唯一
    std::string name;     // 名称，唯一
    std::string category; // 类别：教学楼 / 食堂 / 宿舍 / 图书馆 / 体育场馆 / 校门 ...
    std::string intro;    // 简介
    double x = 0.0;       // 平面坐标 X（像素），供图形化显示
    double y = 0.0;       // 平面坐标 Y（像素，向下为正）
    // 每个成员都有默认初始化（= 0、= 0.0），std::string 默认构造为空串。这样 Place p;
    // 得到的是一份确定状态的对象，不会读到垃圾值。
};

// 道路（边）
struct Road
{
    int u = 0;             // 端点 1 的地点编号
    int v = 0;             // 端点 2 的地点编号
    double distance = 0.0; // 实际距离（米）
    double walkTime = 0.0; // 步行时间（秒）
    bool canBike = false;  // 是否允许骑行
};

// 全局参数
struct MapMeta
{
    std::string name = "未命名校园";
    double walkSpeed = 1.2; // 步行速度 m/s
    double bikeSpeed = 4.0; // 骑行速度 m/s
};

// 一份完整的地图数据
struct CampusData
{
    MapMeta meta;
    std::vector<Place> places;
    std::vector<Road> roads;
};

} // namespace cn

// 本文件包含的内容：
/*1. 权重口径枚举 WeightMode
三个取值：Distance（最短距离）、WalkTime（最少步行时间）、MinTime（最少通行时间，可骑行按骑行速度折算）。
配套一个 weightModeName() 函数，把枚举映射成中文界面文案。

2. 地点 Place（图的顶点）
字段	含义
id	编号，从 1 开始，全局唯一
name	名称，唯一
category	类别（教学楼/食堂/宿舍/图书馆/体育场馆/校门…）
intro	简介
x, y	像素坐标，供图形化显示（Y 向下为正）

3. 道路 Road（无向图的边）
字段	含义
u, v	两个端点的地点编号
distance	实际距离（米）
walkTime	步行时间（秒）
canBike	是否允许骑行
注意：距离和步行时间独立存储，不是互相推导的；没有单独的 bikeTime 字段。

4. 全局参数 MapMeta
字段	含义
name	校园名称，默认 "未命名校园"
walkSpeed	步行速度，默认 1.2 m/s
bikeSpeed	骑行速度，默认 4.0 m/s

5. 完整数据快照 CampusData
聚合根，包含一个 MapMeta、一组 Place、一组 Road。
*/
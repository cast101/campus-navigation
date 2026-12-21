// theme.h —— 界面配色与类别短名的唯一入口。
// 只被 Qt 界面层引用；不要 include 进 campus_core（核心层不依赖 Qt）。
#pragma once

#include <QColor>
#include <QString>

#include <string>
#include <unordered_map>

namespace ui {

// 类别 → 标记颜色。
// 地图节点、搜索结果色点、游览勾选点、地图工具栏图例都从这里取色，
// 改配色只动这张表即可。
// 颜色明度统一，浅色底图上都能看清。
inline QColor categoryColor(const std::string& category) {
    // static const：只构造一次，避免每次调用都解析颜色字符串。
    static const std::unordered_map<std::string, QColor> table = {
        {"校门",     QColor("#64748B")},  // 灰蓝，起终点用
        {"宿舍",     QColor("#3B82F6")},  // 蓝
        {"食堂",     QColor("#F97316")},  // 橙
        {"图书馆",   QColor("#8B5CF6")},  // 紫
        {"教学楼",   QColor("#10B981")},  // 绿
        {"实验楼",   QColor("#06B6D4")},  // 青
        {"体育场馆", QColor("#EF4444")},  // 红
        {"景观",     QColor("#84CC16")},  // 草绿
        {"服务设施", QColor("#EC4899")},  // 粉
        {"文化设施", QColor("#D97706")},  // 深橙，比食堂橙暗一档，避免撞色
    };
    auto it = table.find(category);
    // 未知类别返回中性灰，地图上不抢眼。
    return it != table.end() ? it->second : QColor("#94A3B8");
}

// 图例用的类别短名。
// 规则：超过两字取前两字，否则原样返回。
// 目前所有类别都是 2~4 字，截断后不会撞名（校门/宿舍/食堂/图书/教学/实验/
// 体育/景观/服务/文化）。若将来加了"图书馆东馆"这类前两字相同的类别，
// 需要改回显式映射。
inline QString shortCategoryName(const QString& category) {
    return category.length() > 2 ? category.left(2) : category;
}

}  // namespace ui
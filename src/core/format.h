// format.h —— 数值显示格式（米 / 秒统一在这里转成人类可读文本，界面与命令行共用）
#pragma once

#include <cmath>
#include <cstdio>
#include <string>

#include "model.h"

// 数值显示格式化工具。
// 约定：核心层只产生 double，显示层统一用这三个函数；命令行、界面、报告共用相同口径，
// 不会出现“命令行显示 1 分 23 秒、界面显示 83 秒”的不一致。
namespace cn {

// 距离：一公里以内显示米，超过显示公里
inline std::string fmtDistance(double meters) {
    char buf[64];
    if (std::fabs(meters) >= 1000.0) std::snprintf(buf, sizeof(buf), "%.2f 公里", meters / 1000.0);
    else                             std::snprintf(buf, sizeof(buf), "%.0f 米", meters);
    return buf;
}

// 时间：一分钟以内显示秒，超过显示"X 分 Y 秒"
inline std::string fmtDuration(double seconds) {
    char buf[64];
    if (seconds < 0.0)              std::snprintf(buf, sizeof(buf), "--");
    else if (seconds < 60.0)        std::snprintf(buf, sizeof(buf), "%.0f 秒", seconds);
    else {
        const int total = static_cast<int>(std::lround(seconds));
        std::snprintf(buf, sizeof(buf), "%d 分 %d 秒", total / 60, total % 60);
    }
    return buf;
}

// 按策略选择显示口径：距离用米，时间用分秒
inline std::string fmtWeight(double w, WeightMode mode) {
    if (w >= 1e17) return "不可达";
    return mode == WeightMode::Distance ? fmtDistance(w) : fmtDuration(w);
}

}  // namespace cn

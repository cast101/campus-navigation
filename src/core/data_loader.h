// data_loader.h —— 数据读取模块（对应任务书 F1：地图载入与校验）
// 职责：把外部数据文件解析成 CampusData，并对不合理的数据给出明确、可定位的错误提示。
// 地图数据必须来自文件（禁止硬编码），本模块是唯一的入口。
#pragma once

#include <string>
#include <vector>

#include "model.h"

// ============================================================================
// 数据读取模块接口
// 界面/命令行在启动时调用 loadCampusFile()，得到 CampusData 与错误/提醒列表；
// 只有 result.ok() 为 true 才把数据交给 Graph。测试可以调用 parseCampusText()
// 直接构造内存数据，避免依赖磁盘文件。
// ============================================================================
namespace cn {

// 读取结果：errors 非空即视为载入失败；warnings 不影响运行但会提示。
// lineCount 是读入的物理行数，用于调试；界面通常只显示规模与提醒数量。
struct LoadResult {
    CampusData               data;
    std::vector<std::string> errors;    // 致命错误（无法继续运行）
    std::vector<std::string> warnings;  // 非致命问题（可运行但建议修正）
    int                      lineCount = 0;

    bool ok() const { return errors.empty(); }
};

// 从文件载入；文件不存在、无读权限也会转成 errors 中的一条，而不是抛异常
LoadResult loadCampusFile(const std::string& path);

// 从内存文本载入（测试用；sourceName 只用于错误信息里的定位）
LoadResult parseCampusText(const std::string& text, const std::string& sourceName);

}  // namespace cn

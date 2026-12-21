// data_loader.cpp —— 文本格式解析 + 校验（F1）
//
// 数据文件格式（campus.txt，UTF-8 编码，可写 # 或 // 开头的注释行）：
//
//   [map]
//   name        = 示例大学主校区
//   walk_speed  = 1.2          # 步行速度 m/s
//   bike_speed  = 4.0          # 骑行速度 m/s
//
//   [place]                    # 一个 [place] 块 = 一个地点
//   id          = 1
//   name        = 南门
//   category    = 校门
//   x           = 600          # 平面坐标，供图形化显示
//   y           = 790
//   intro       = 主入口，紧邻地铁站
//
//   [road]                     # 一个 [road] 块 = 一条道路
//   u           = 1
//   v           = 4
//   distance    = 260          # 米
//   walk_time   = 217          # 秒，缺省时按 distance / walk_speed 自动折算
//   bike        = 1            # 1 可骑行，0 不可骑行
//
// 设计说明：选择自有的分节 key=value 格式而不是 JSON，理由有三：
//   1) 不引入第三方解析库，核心层保持零依赖，便于单独编译与单元测试；
//   2) 字段带名字，答辩现场手改一个数字（如把某条 distance 改成 9999）非常直观；
//   3) 校验器可以精准指出"第几行、哪个字段"，满足 F1 的"明确错误提示"要求。

#include "data_loader.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>

#ifdef _WIN32
#include <filesystem>
#endif

// ============================================================================
// 数据读取与校验模块说明
// ----------------------------------------------------------------------------
// 本模块是运行时地图数据的唯一入口，满足“地图数据外置、禁止硬编码”的要求。
// 工作分为两步：
//   1) 解析：按 [section] 分节，收集 key=value，记录每个字段的行号；
//   2) 校验：检查全局一致性（编号唯一、名称唯一、端点存在、边权非负、规模、
//      连通性、重复道路），区分 errors（阻断）与 warnings（提示但可继续）。
//
// 错误信息里尽量附带“第几行、哪条记录、哪个字段”，这样答辩现场改坏一个数字时，
// 界面/命令行能直接指出位置，而不是只说“加载失败”。
//
// ----------------------------------------------------------------------------
// 校验清单（F1）
// ----------------------------------------------------------------------------
// 致命错误（阻断载入）：
//   1) 文件不存在/打不开，或没有任何 [place] / [road]；
//   2) 字段不是合法整数/浮点数，或缺少必填字段；
//   3) 地点编号 <=0、编号重复、名称为空/重复、类别为空；
//   4) 道路端点编号不存在、两端相同、距离为负、步行时间为负；
//   5) bike 不是 0/1/true/false/yes/no 等约定值。
// 警告（可继续，但界面/CLI 会提示）：
//   1) 地点数 < 15、道路数 < 25（课程任务书下限）；
//   2) 地图不连通（从第一个地点无法到达其余地点）；
//   3) 同一条无向道路重复出现（最短路会去重，取较短者）；
//   4) 步行时间与 distance / walk_speed 偏差超过 25%；
//   5) 某条道路距离为 0。
// 说明：
//   - [map] 可缺省，自动使用默认 walk_speed=1.2、bike_speed=4.0；
//   - 字段重复时保留最后一次并给出 warning；
//   - 读取文本时允许 UTF-8 BOM；空行与 #、// 注释忽略；
//   - 校验阶段会继续解析完所有记录，再统一返回全部错误，方便一次改完。
//
// ----------------------------------------------------------------------------
// 性能与边界
// ----------------------------------------------------------------------------
//   - 数据规模为 28 个地点 / 55 条道路，但校验代码按任意规模编写，没有写死 15/25；
//   - 解析使用 std::map 存字段，单条记录字段不超过 10 个，忽略不计；
//   - 全图连通性用栈做一次 O(V+E) 遍历；重复道路判断用 set，O(E log E)；
//   - 读取文件一次性读入内存，适合课程数据规模；若未来到百万级，应改流式读取；
//   - errors/warnings 用 vector<string> 返回，界面可直接遍历显示；没有异常抛出；
//   - 文件路径同时兼容 UTF-8 与 Windows 宽字符（filesystem::u8path 兜底）；
//   - 文本解析时若遇到未知节，会把错误绑到节头所在行，而不是丢弃数据；
//   - [map] 中速度范围为 walk 0.1~10 m/s、bike 0.1~30 m/s，超出则报错；
//   - 道路距离与步行时间允许为 0（warnings），但负值一律 errors；
//   - 未提供 walk_time 时按 distance / walk_speed 折算；提供时按给定值保留，
//     若偏离折算值超过 25% 只给 warning，不强制覆盖，便于演示“改时间”。
// ============================================================================

namespace cn {
namespace {

// 一个字段的值及它所在的行号；行号用于把错误精确指到源文件。
struct Field {
    std::string value;
    int         line = 0;
};
using Fields = std::map<std::string, Field>;

// 去掉首尾 ASCII 空白（空格、Tab、CR、LF），不修改字符串中间内容。
std::string trim(const std::string& s) {
    std::size_t b = 0;
    std::size_t e = s.size();
    while (b < e && (s[b] == ' ' || s[b] == '\t' || s[b] == '\r' || s[b] == '\n')) ++b;
    while (e > b && (s[e - 1] == ' ' || s[e - 1] == '\t' || s[e - 1] == '\r' || s[e - 1] == '\n')) --e;
    return s.substr(b, e - b);
}

std::string lowerAscii(std::string s) {
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return s;
}

// 解析器：持有源文件名与结果，负责把“第几行出了什么问题”写进 errors/warnings。
// 使用引用成员避免每次解析都复制整个 LoadResult（其中包含地点/道路数组）。
// loc()/err()/warn() 是统一的错误定位出口，保证所有校验消息格式一致。
struct Parser {
    const std::string& src;
    LoadResult&        r;

    std::string loc(int line) const {
        return src + " 第 " + std::to_string(line) + " 行：";
    }
    void err(int line, const std::string& msg) { r.errors.push_back(loc(line) + msg); }
    void warn(int line, const std::string& msg) { r.warnings.push_back(loc(line) + msg); }

    // 严格整数解析：必须整串都用完，避免 "12abc" 被当成 12 接受。
    static bool toInt(const std::string& s, int& out) {
        std::size_t i = 0;
        while (i < s.size() && (s[i] == ' ' || s[i] == '\t')) ++i;
        if (i >= s.size()) return false;
        char*  end = nullptr;
        long   v   = std::strtol(s.c_str() + i, &end, 10);
        if (end == s.c_str() + i || *end != '\0') return false;
        out = static_cast<int>(v);
        return true;
    }
    // 严格浮点解析：拒绝 NaN/Inf，并要求整串消费；坐标/距离/时间都走这里。
    static bool toDouble(const std::string& s, double& out) {
        std::size_t i = 0;
        while (i < s.size() && (s[i] == ' ' || s[i] == '\t')) ++i;
        if (i >= s.size()) return false;
        char* end = nullptr;
        double v  = std::strtod(s.c_str() + i, &end);
        if (end == s.c_str() + i || *end != '\0') return false;
        if (!std::isfinite(v)) return false;
        out = v;
        return true;
    }

    bool needInt(const Fields& f, const char* key, int line, int& out) {
        auto it = f.find(key);
        if (it == f.end()) {
            err(line, std::string("缺少必填字段 \"") + key + "\"");
            return false;
        }
        if (!toInt(it->second.value, out)) {
            err(it->second.line, std::string("字段 \"") + key + "\" 不是合法整数：" + it->second.value);
            return false;
        }
        return true;
    }

    bool needDouble(const Fields& f, const char* key, int line, double& out) {
        auto it = f.find(key);
        if (it == f.end()) {
            err(line, std::string("缺少必填字段 \"") + key + "\"");
            return false;
        }
        if (!toDouble(it->second.value, out)) {
            err(it->second.line, std::string("字段 \"") + key + "\" 不是合法数字：" + it->second.value);
            return false;
        }
        return true;
    }

    bool optDouble(const Fields& f, const char* key, double& out) {
        auto it = f.find(key);
        if (it == f.end()) return false;
        if (!toDouble(it->second.value, out)) {
            err(it->second.line, std::string("字段 \"") + key + "\" 不是合法数字：" + it->second.value);
            return false;
        }
        return true;
    }

    bool optBool(const Fields& f, const char* key, bool& out) {
        auto it = f.find(key);
        if (it == f.end()) return false;
        const std::string v = lowerAscii(it->second.value);
        if (v == "1" || v == "true" || v == "yes" || v == "y") { out = true;  return true; }
        if (v == "0" || v == "false"|| v == "no"  || v == "n") { out = false; return true; }
        err(it->second.line, std::string("字段 \"") + key + "\" 只能是 0 或 1，实际为：" + it->second.value);
        return false;
    }

    std::string optString(const Fields& f, const char* key) {
        auto it = f.find(key);
        return it == f.end() ? std::string() : it->second.value;
    }

    // 将一个 [place]/[road]/[map] 节的字段集合落成数据对象。
    // 缺字段、类型错误会累加到 errors；检查到问题也继续解析剩余记录，
    // 以便一次性把所有数据错误报给用户，而不是改一个再加载一次。
    void flush(const std::string& section, Fields& f, int line) {
        if (f.empty()) return;
        if (section == "map") {
            std::string name = optString(f, "name");
            if (!name.empty()) r.data.meta.name = name;
            double v = 0.0;
            if (optDouble(f, "walk_speed", v)) {
                if (v <= 0.1 || v > 10.0) err(f["walk_speed"].line, "walk_speed 应在 0.1~10 m/s 之间");
                else r.data.meta.walkSpeed = v;
            }
            if (optDouble(f, "bike_speed", v)) {
                if (v <= 0.1 || v > 30.0) err(f["bike_speed"].line, "bike_speed 应在 0.1~30 m/s 之间");
                else r.data.meta.bikeSpeed = v;
            }
        } else if (section == "place") {
            Place p;
            bool  okAll = true;
            okAll = needInt(f, "id", line, p.id) && okAll;
            p.name     = optString(f, "name");
            p.category = optString(f, "category");
            p.intro    = optString(f, "intro");
            okAll = needDouble(f, "x", line, p.x) && okAll;
            okAll = needDouble(f, "y", line, p.y) && okAll;
            if (p.name.empty())     { err(line, "地点缺少必填字段 \"name\"");     okAll = false; }
            if (p.category.empty()) { err(line, "地点缺少必填字段 \"category\""); okAll = false; }
            if (okAll) r.data.places.push_back(p);
        } else if (section == "road") {
            Road rd;
            bool okAll = true;
            okAll = needInt(f, "u", line, rd.u) && okAll;
            okAll = needInt(f, "v", line, rd.v) && okAll;
            okAll = needDouble(f, "distance", line, rd.distance) && okAll;
            if (!optDouble(f, "walk_time", rd.walkTime)) {
                // 缺省按步行速度折算，保证"时间"权重始终可用
                rd.walkTime = r.data.meta.walkSpeed > 0.0 ? rd.distance / r.data.meta.walkSpeed : 0.0;
            }
            optBool(f, "bike", rd.canBike);
            if (okAll) r.data.roads.push_back(rd);
        } else {
            err(line, "未知的数据节 \"" + section + "\"，只支持 [map] [place] [road]");
        }
        f.clear();
    }
};

}  // namespace

// 从内存文本解析地图数据，sourceName 仅用于错误定位（测试时可传 "small" 等）。
// 处理流程：去 BOM → 逐行读 → 跳过注释和空行 → 识别节头 → 收集字段 →
// 节结束时 flush → 做全局校验。对重复字段采取“保留最后一次”并给出提醒。
LoadResult parseCampusText(const std::string& text, const std::string& sourceName) {
    LoadResult r;
    Parser     p{sourceName, r};

    std::string section;
    Fields      fields;
    int         recordLine = 0;
    int         lineNo     = 0;

    std::string body = text;
    if (body.size() >= 3 && static_cast<unsigned char>(body[0]) == 0xEF &&
        static_cast<unsigned char>(body[1]) == 0xBB && static_cast<unsigned char>(body[2]) == 0xBF) {
        body.erase(0, 3);  // 去掉 UTF-8 BOM
    }

    std::istringstream in(body);
    std::string        raw;
    while (std::getline(in, raw)) {
        ++lineNo;
        std::string line = trim(raw);
        if (line.empty()) continue;
        if (line[0] == '#' || (line.size() >= 2 && line[0] == '/' && line[1] == '/')) continue;

        if (line.front() == '[') {
            if (line.back() != ']') {
                p.err(lineNo, "节的写法应为 [map] / [place] / [road]");
                continue;
            }
            p.flush(section, fields, recordLine);
            section    = lowerAscii(trim(line.substr(1, line.size() - 2)));
            recordLine = lineNo;
            continue;
        }

        const std::size_t eq = line.find('=');
        if (eq == std::string::npos) {
            p.err(lineNo, "无法识别的行，应为 key = value 形式：" + line);
            continue;
        }
        std::string key = lowerAscii(trim(line.substr(0, eq)));
        std::string val = trim(line.substr(eq + 1));
        if (key.empty()) {
            p.err(lineNo, "字段名为空");
            continue;
        }
        if (fields.empty()) recordLine = lineNo;
        if (fields.count(key)) {
            p.warn(lineNo, "字段 \"" + key + "\" 重复出现，以最后一次为准");
        }
        fields[key] = Field{val, lineNo};
    }
    p.flush(section, fields, recordLine);
    r.lineCount = lineNo;

    // ---------- 全局校验 ----------
    if (r.data.places.empty()) r.errors.push_back(sourceName + "：没有任何地点数据，请检查 [place] 节");
    if (r.data.roads.empty())  r.errors.push_back(sourceName + "：没有任何道路数据，请检查 [road] 节");

    std::map<int, int>    idToIndex;   // 地点编号 -> 下标
    std::map<std::string, int> nameToId;
    for (std::size_t i = 0; i < r.data.places.size(); ++i) {
        const Place& pl = r.data.places[i];
        if (pl.id <= 0) {
            r.errors.push_back(sourceName + "：地点编号必须为正整数，出现 " + std::to_string(pl.id));
            continue;
        }
        if (idToIndex.count(pl.id)) {
            r.errors.push_back(sourceName + "：地点编号重复 —— " + std::to_string(pl.id) + "（" + pl.name + "）");
            continue;
        }
        if (nameToId.count(pl.name)) {
            r.errors.push_back(sourceName + "：地点名称重复 —— " + pl.name);
            continue;
        }
        idToIndex[pl.id] = static_cast<int>(i);
        nameToId[pl.name] = pl.id;
    }

    std::set<std::pair<int, int>> seenRoads;
    for (std::size_t i = 0; i < r.data.roads.size(); ++i) {
        const Road& rd = r.data.roads[i];
        const std::string tag = "第 " + std::to_string(i + 1) + " 条道路（" +
                                std::to_string(rd.u) + " - " + std::to_string(rd.v) + "）";
        if (!idToIndex.count(rd.u)) r.errors.push_back(sourceName + "：" + tag + " 的起点编号 " + std::to_string(rd.u) + " 不存在");
        if (!idToIndex.count(rd.v)) r.errors.push_back(sourceName + "：" + tag + " 的终点编号 " + std::to_string(rd.v) + " 不存在");
        if (rd.u == rd.v)           r.errors.push_back(sourceName + "：" + tag + " 的两端是同一个地点");
        if (rd.distance < 0.0)      r.errors.push_back(sourceName + "：" + tag + " 的距离为负值（" + std::to_string(rd.distance) + "），边权必须非负");
        if (rd.distance == 0.0)     r.warnings.push_back(sourceName + "：" + tag + " 的距离为 0，请确认是否录入错误");
        if (rd.walkTime < 0.0)      r.errors.push_back(sourceName + "：" + tag + " 的步行时间为负值");
        if (rd.distance > 0.0) {
            const double speed  = r.data.meta.walkSpeed > 0 ? r.data.meta.walkSpeed : 1.2;
            const double expect = rd.distance / speed;
            if (rd.walkTime > 0.0 && std::fabs(rd.walkTime - expect) > expect * 0.25) {
                char speedText[32];
                std::snprintf(speedText, sizeof(speedText), "%.1f", speed);
                r.warnings.push_back(sourceName + "：" + tag + " 的步行时间 " + std::to_string(static_cast<int>(rd.walkTime)) +
                                     "s 与按 " + speedText + "m/s 折算的 " + std::to_string(static_cast<int>(expect)) + "s 偏差较大");
            }
        }
        std::pair<int, int> key(std::min(rd.u, rd.v), std::max(rd.u, rd.v));
        if (!seenRoads.insert(key).second) {
            r.warnings.push_back(sourceName + "：" + tag + " 与前面的道路重复，最短路会取其中较短的一条");
        }
    }

    if (r.data.places.size() < 15) {
        r.warnings.push_back(sourceName + "：地点只有 " + std::to_string(r.data.places.size()) + " 个，任务书要求不少于 15 个");
    }
    if (r.data.roads.size() < 25) {
        r.warnings.push_back(sourceName + "：道路只有 " + std::to_string(r.data.roads.size()) + " 条，任务书要求不少于 25 条");
    }

    // 连通性检查：给出孤立区域提示（不阻断运行，F5 要求非法输入不崩溃而非数据完美）
    if (r.data.places.size() > 1 && r.data.roads.size() > 0) {
        std::map<int, std::vector<int>> adj;
        for (const Road& rd : r.data.roads) {
            adj[rd.u].push_back(rd.v);
            adj[rd.v].push_back(rd.u);
        }
        std::set<int>        visited;
        std::vector<int>     stack;
        const int            start = r.data.places.front().id;
        stack.push_back(start);
        visited.insert(start);
        while (!stack.empty()) {
            const int cur = stack.back();
            stack.pop_back();
            for (int nb : adj[cur]) {
                if (visited.insert(nb).second) stack.push_back(nb);
            }
        }
        if (visited.size() != r.data.places.size()) {
            r.warnings.push_back(sourceName + "：地图不连通，有 " +
                                 std::to_string(r.data.places.size() - visited.size()) +
                                 " 个地点从起点区域无法到达（可在界面中做不可达演示）");
        }
    }

    return r;
}

// 从磁盘读取数据文件。不可读/不存在时返回一条 errors，而不是抛异常。
// 这样命令行和界面都能统一用 result.ok() 判断并展示错误，F5 的“非法输入不崩溃”也覆盖了文件级错误。
LoadResult loadCampusFile(const std::string& path) {
    // Windows 上 MinGW 的 ifstream 按 ANSI 代码页解释文件名，含中文的路径会直接失败。
    // 这里先按普通方式尝试，失败后再用 filesystem::u8path 转成宽字符路径重试一次。
    std::string content;
    bool        readOk = false;

    {
        std::ifstream in(path.c_str(), std::ios::binary);
        if (in) {
            std::ostringstream buf;
            buf << in.rdbuf();
            content = buf.str();
            readOk  = true;
        }
    }

#ifdef _WIN32
    if (!readOk) {
        try {
            const std::filesystem::path wpath = std::filesystem::u8path(path);
            std::ifstream in(wpath, std::ios::binary);
            if (in) {
                std::ostringstream buf;
                buf << in.rdbuf();
                content = buf.str();
                readOk  = true;
            }
        } catch (const std::exception&) {
            // 路径本身非法（例如含无法转换的字节），走下面的统一报错
        }
    }
#endif

    if (!readOk) {
        LoadResult r;
        r.errors.push_back("无法打开数据文件：" + path + "（请确认路径正确、文件存在且未被占用）");
        return r;
    }
    return parseCampusText(content, path);
}

}  // namespace cn
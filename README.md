
# 石大校园导航系统

  

**专业基础实训（2-2）综合程序设计** 课程项目

  

- 学校：中国石油大学（华东）· 唐岛湾校区

- 技术栈：C++17 + Qt 6 Widgets

- 数据规模：**28 个地点、55 条道路**（其中 9 条仅步行、46 条可骑行）

- 学生公寓因作者住在19号楼，故**只建模 19 号学生公寓**，并设为默认起点

- 核心算法：自实现二叉堆 + Dijkstra、Floyd-Warshall、途经点拼接、贪心最近邻 + 2-opt、穷举对照

  

> 地图数据存放在 `data/campus.txt`，程序运行时动态读取；底图、坐标、道路和地点都没有写死在 C++ 代码中。

  

---

  

## 1. 直接运行

  

双击 **`bin\CampusNav.exe`** 即可。Qt 运行库和地图数据都已放在 `bin\` 中，无需安装 Qt。

  

数据文件位于 `bin\data\campus.txt`。

  

也可以在命令行中一键进入演示状态：

  

```bat

bin\CampusNav.exe

bin\CampusNav.exe --from 19号学生公寓 --to 南教楼 --strategy distance

bin\CampusNav.exe --from 图书馆 --to 玉兰苑 --strategy mintime --tab route

bin\CampusNav.exe --tour "19号学生公寓,图书馆,南教楼,创造太阳"

bin\CampusNav.exe --from 19号学生公寓 --to 南教楼 --block "19号学生公寓|创造太阳"

bin\CampusNav.exe --from 19号学生公寓 --to 南教楼 --allpairs

bin\CampusNav.exe --from 19号学生公寓 --to 南教楼 --shot demo.png

```

  

常用参数：

  

| 参数 | 作用 |
|---|---|
| `--data 文件` | 指定地图数据文件 |
| `--from 名称 --to 名称` | 启动后直接导航 |
| `--via 名称` | 添加途经点，可重复 |
| `--strategy distance\|mintime\|walk` | 选择最短距离 / 最少通行时间（可骑行）/ 最少步行时间 |
| `--tour "A,B,C"` | 触发游览规划 |
| `--search 关键词` | 启动后填入搜索关键词 |
| `--block "A\|B"` | 封闭 A—B 道路 |
| `--tab route\|tour\|roads` | 切换到路线 / 游览 / 动态路况页签 |
| `--allpairs` | 打开 Floyd 全源最短路表 |
| `--no-auto-replan` | 关闭路况变化后的自动重规划 |
| `--size 宽x高` | 指定窗口大小 |
| `--shot 文件.png` | 延时截图后退出 |
  

  

## 2. 重新构建

  

实测环境：Windows 10/11 64 位、Qt 6.5.3（MinGW 64-bit）、MinGW-w64 GCC 11.2.0。

  

Qt 不在默认路径时先设置：

  

```bat

set QTDIR=D:\Qt\6.5.3\mingw_64

set MINGW_BIN=D:\Qt\Tools\mingw1120_64\bin

```

  

### qmake / build_gui.bat

  

```bat

build_gui.bat

```

  

生成 `build_gui\release\CampusNav.exe`。Qt Creator 可以直接打开 `campus-nav.pro`，选择 Qt 6.x MinGW 套件后运行。

  

### CMake

  

```bat

cmake -S . -B build_gui -G Ninja -DCMAKE_BUILD_TYPE=Release ^

-DCMAKE_PREFIX_PATH=D:/Qt/6.5.3/mingw_64 ^

-DCMAKE_CXX_COMPILER=D:/Qt/Tools/mingw1120_64/bin/g++.exe

cmake --build build_gui

```

  

构建后会生成 `CampusNav.exe`，并自动把 `data\` 复制到可执行文件旁边。

  

---

  

## 3. 功能一览

  

| 编号 | 功能 | 实现 |
|---|---|---|
| F1 | 地图载入与校验 | 解析 `data/campus.txt`，校验编号唯一、端点存在、边权非负等，错误定位到行并弹窗说明 |
| F2 | 地点信息查询 | 编号精确匹配 + 名称/类别模糊匹配（如 `19`、`图书馆`、`食堂`） |
| F3 | 最短路径导航 | 自实现二叉堆 + Dijkstra，高亮路线并显示分段明细 |
| F4 | 全源距离表 | Floyd-Warshall 计算 28×28 矩阵，并与 Dijkstra 全量交叉校验 |
| F5 | 菜单式交互 | Qt 界面连续操作，非法输入不崩溃 |
| G1 | 图形化地图 | `QPainter` 自绘底图、道路、节点、标签、路线、封路虚线和起终点徽章 |
| G2 | 三种策略与途经点 | 最短距离、最少通行时间（可骑行）、最少步行时间；支持多个途经点分段拼接 |
| G3 | 游览路线规划 | 勾选至少 4 个地点；贪心最近邻 + 2-opt，并与穷举最优对比 |
| G4 | 动态路况 | 封路/开通、修改步行时间、恢复初始；地图即时更新，可自动重规划当前路线 |

 

  

## 4. 现场演示流程

  

1. **启动**：`bin\CampusNav.exe`，默认起点 19 号学生公寓、终点图书馆，展示底图、28 个节点与图例。

2. **查询**：搜索 `食堂` → 3 个餐厅；搜索 `19` → 同时命中 19号学生公寓与工科楼E座；查看简介。

3. **导航**：19 号公寓 → 南教楼（最短距离）→ 225 米，3 个节点，地图橙色高亮。

4. **多策略**：图书馆 → 玉兰苑，切换“最少通行时间（可骑行）”：125 米、约 31 秒；对比“最短距离”：100 米、约 83 秒。

5. **途经点**：南门 → 图书馆 → 南教楼 → 工科楼E座，观察分段路线；双击途经点列表可移除。

6. **游览规划**：勾选 6 个地点生成路线，对比输入顺序、贪心 + 2-opt 与穷举最优。

7. **动态路况**：封闭 19 号公寓—创造太阳，当前路线自动绕行；封闭新图书馆—小黄山，路线显示“不可达”；重新开通后恢复。

8. **Floyd**：打开“全源表 · Floyd”，查询 19 号公寓 → 南教楼（225 米，与 Dijkstra 一致），顶部显示 784/784 组校验。

9. **数据文件**：修改 `data\campus.txt` 中某条道路的 `distance`，点“重新载入”后再导航，结果立即变化。

  

### 操作要点

  

- 左侧可输入编号、名称或类别实时过滤地点，选中后可设为起点/终点/途经点，也可直接点击地图节点。

- 地图滚轮缩放、中键拖动平移、双击空白处或点击“适应”恢复全图。

- “动态路况”页签中选中道路后可封闭/开通、修改步行时间、恢复初始。

- 默认勾选“路况变化后自动重新规划当前路线”。

  

---

  

## 5. 数据说明（`data/campus.txt`）

  

UTF-8 文本，采用分节 `key = value` 格式：

  

```ini

[map]

name = 中国石油大学（华东）唐岛湾校区

walk_speed = 1.2

bike_speed = 4.0

  

[place]

id = 4

name = 19号学生公寓

category = 宿舍

x = 330

y = 459

intro = 本科生公寓……

  

[road]

u = 4

v = 14

distance = 30

walk_time = 25

bike = 1

```

  

约定：

  

- 坐标原点在平面图左上角，x 向右、y 向下，单位为像素；

- 距离 = 图上像素距离 × 0.9 米/像素，四舍五入到 5 米；

- 步行时间 = 距离 ÷ 1.2 m/s；

- `bike = 1` 表示可骑行，`0` 表示仅步行；

- 学生公寓只保留 `19号学生公寓` 一个地点。

  

当前数据：28 个地点、55 条道路（仅步行 9 条、可骑行 46 条）。节点坐标与道路均来自该数据文件。

  

---

  

## 6. 算法与复杂度

  

| 算法 | 用途 | 实现位置 | 时间复杂度 |
|---|---|---|---|
| Dijkstra + 二叉堆（惰性删除） | 单源最短路，支持三种权重 | `src/core/algorithms.cpp` | `O((V+E) log V)` |
| Floyd-Warshall | 全源最短路矩阵，F4 交叉验证 | `src/core/algorithms.cpp` | `O(V³)` |
| 途经点拼接 | 按指定顺序逐段求最短路 | `src/core/algorithms.cpp` | `O(k (E+V) log V)` |
| 贪心最近邻 + 2-opt | 游览顺序近似 | `src/core/algorithms.cpp` | `O(k² + k (E+V) log V)`，2-opt 最坏 `O(k³)` |
| 穷举 | k≤9 的对照最优解 | `src/core/algorithms.cpp` | `O(k! · k)` |
  

三种权重：

  

- 最短距离：`w(e) = distance`

- 最少步行时间：`w(e) = walk_time`

- 最少通行时间：`w(e) = min(walk_time, distance / bike_speed)`（仅 `bike=1` 的道路），否则为 `walk_time`

  

核心层不依赖 Qt，二叉堆为自行实现，没有调用现成图算法库。

  

---

  

## 7. 目录结构

  

```text

校园导航系统修改版/

├─ CMakeLists.txt # CMake 工程

├─ README.md

├─ data/

│ └─ campus.txt # 28 个地点、55 条道路

├─ resources/

│ ├─ resources.qrc

│ ├─ style.qss # 界面样式

│ └─ images/campus_map.png # 校园底图

├─ src/

│ ├─ core/ # 数据读取、图建模、算法、二叉堆（纯 C++17）

│ └─ gui/ # 主窗口、自绘画布、Floyd 对话框、入口

└─ bin/ # 可直接运行的发布目录

├─ CampusNav.exe

├─ Qt6*.dll / MinGW 运行库 / 平台插件

└─ data/campus.txt

```
### 7.1 `src/core/` 文件职责（纯 C++17，不依赖 Qt）
| 文件 | 职责 | 对应功能 |
|---|---|---|
| `model.h` | 数据结构定义：`Place`（地点）、`Road`（道路）、权重类型枚举等 | 数据建模基础 |
| `graph.h` / `graph.cpp` | 图建模：邻接表、节点/边存取、按三种策略取边权、封路/开通状态 | F3、G2、G4 |
| `data_loader.h` / `data_loader.cpp` | 解析 `data/campus.txt`，校验编号唯一、端点存在、边权非负，错误定位到行 | F1 |
| `heap.h` | 自实现二叉堆（惰性删除），供 Dijkstra 使用，不调用现成图算法库 | F3 性能基础 |
| `algorithms.h` / `algorithms.cpp` | Dijkstra、Floyd-Warshall、途经点拼接、贪心最近邻 + 2-opt、穷举对照 | F3、F4、G2、G3 |
| `format.h` | 距离/时间文本格式化辅助（如米、秒、分秒转换） | 界面数值显示 |
### 7.2 `src/gui/` 文件职责（Qt 6 Widgets）
| 文件 | 职责 | 对应功能 |
|---|---|---|
| `main.cpp` | 程序入口：`QApplication`、样式加载、命令行参数解析（`--from`/`--to`/`--tour`/`--shot` 等）、启动主窗口 | 启动与演示参数 |
| `mainwindow.h` / `mainwindow.cpp` | 主窗口骨架：菜单/工具栏、搜索与地点列表、路线/游览/动态路况页签、状态栏、当前路线管理与自动重规划 | F2、F3、F5、G2、G3、G4 |
| `campusmapwidget.h` / `campusmapwidget.cpp` | `QPainter` 自绘地图画布：底图、道路、节点、标签、路线高亮、封路虚线、起终点徽章；滚轮缩放、中键平移、点击选点 | G1、G4 |
| `alldialog.h` / `alldialog.cpp` | “全源表 · Floyd” 对话框：28×28 距离矩阵展示，顶部显示与 Dijkstra 的 784/784 交叉校验结果 | F4 |
| `theme.h` | 类别→配色、类别短名；地图节点、搜索结果色点、游览勾选点、图例统一从这取色 | G1 配色统一 |
> 界面层只从 `core/` 取数据与路径结果，不负责算法；`core/` 不反向依赖 Qt。
---
 

  

## 8. 已知边界

  

- 贪心 + 2-opt 是近似算法，k 较大时不保证全局最优；目前 k≤9 提供穷举对照。

- 动态路况支持“变更后重算”，没有实现行进中途的 GPS 进度与“前方封路后从下一节点继续”的在线重算。

- 地图底图是学校提供的位图，节点坐标为人工标定；路线为示意性线段，不是逐条道路中心线。

- 只建模 19 号学生公寓是题目要求；若需扩展到全部公寓，只需在 `place` 段增加地点和道路，不需要改代码。

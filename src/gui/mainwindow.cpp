// mainwindow.cpp —— 校园导航主窗口：地图、地点查询、多策略导航、游览规划与动态路况
#include "mainwindow.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QFile>
#include <QFileInfo>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPixmap>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QStatusBar>
#include <QStyle>
#include <QTabBar>
#include <QTabWidget>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTextBrowser>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>
#include <cmath>
#include <string>

#include "alldialog.h"
#include "campusmapwidget.h"
#include "core/format.h"
#include "theme.h"

// ============================================================================
// 主窗口实现说明
// ----------------------------------------------------------------------------
// 界面采用三栏结构：
//   左栏：地点查询 + 路线规划（起点、终点、策略、多个途经点、开始导航）；
//   中栏：CampusMapWidget 自绘校园平面图（底图、路网、节点、标签、路径、封路）；
//   右栏：路线详情、游览规划、动态路况三个页签，加一个 Floyd 全源表对话框。
//
// 数据流：
//   loadData() 读文件 → data_（原始数据）+ graph_（工作图，带封路/改时状态）；
//   界面只调用 graph_ 与 cn::dijkstra/floydAllPairs/greedyTour 等纯算法接口；
//   路径结果写入 activeKind_/activeStart_/activeEnd_/activeVias_/activeMode_，
//   这样路况变化时可以在 route 和 tour 两种上下文下自动重规划。
//
// 关键交互状态：
//   activeKind_ = None          没有路线正在展示；
//   activeKind_ = PointToPoint  当前展示一条点到点（可含途经点）路线；
//   activeKind_ = Tour          当前展示一条游览路线。
//   一键导航会设置 PointToPoint，游览生成会设置 Tour；起点/终点/策略/途经点变化时
//   会调用 clearActiveDisplay() 清掉旧高亮，避免“输入变了但地图还显示旧路线”的错觉。
//
// 几个实现上的取舍：
//   - 为了让“路况变化→自动重算”成立，接口层保存的是“导航上下文”而不是一份不可变路径；
//   - 左侧栏放在 QScrollArea 中，窗口缩到较小尺寸时内容可通过滚动访问；
//   - 列表中的类别颜色点、地图节点颜色、工具栏图例共用 theme.h 中的同一套颜色；
//   - Floyd 对话框是模态的：矩阵在打开时按当前图计算，关闭前不可能遇到过期的缓存。
//
// 自动截图参数见 main.cpp 顶部注释；本文件的公开方法 navigateByNames/runTourDemo 等
// 只是把同样的按钮动作包装成可编程入口，不改变正常交互逻辑。
//
// ----------------------------------------------------------------------------
// 函数速查（便于答辩前快速定位）
// ----------------------------------------------------------------------------
// 搭建与初始化：
//   setupUi            组装顶部品牌栏 + 三栏主体，并集中连接所有信号槽。
//   buildLeftPanel     左侧滚动区，里面是地点查询卡与路线规划卡。
//   buildSearchCard    F2 的查询框/列表/简介/动作按钮。
//   buildRouteCard     F3/G2 的起终点、策略、途经点、导航按钮。
//   buildMapPanel      G1 地图面板：缩放按钮、图例、CampusMapWidget。
//   buildRightPanel    QTabWidget 外壳，内含下面三个页签。
//   buildRouteTab      路线摘要 + QStackedWidget（空状态 / 分段列表）。
//   buildTourTab       G3 勾选列表、输入顺序标签、生成按钮、结果 HTML。
//   buildRoadsTab      G4 路况表、封路/改时/恢复按钮、自动重规划开关。
//   makeMetricCard     摘要中的“大数字 + 小说明”卡片。
//   makeStepRow        分段列表的一行自定义控件。
//   makeViaContainer   途经点列表 + 清空按钮。
//   dotIcon            为列表项生成类别色点图标。
//
// 数据与刷新：
//   loadData           读文件、校验、重建全部控件并设置默认起点/终点。
//   refreshSearchResults / refreshPlaceInfo / updateSearchActionState  搜索区刷新。
//   refreshPlaceCombos / refreshViaCombo                             下拉框刷新。
//   refreshTourList / updateTourOrderLabel                           游览勾选区刷新。
//   refreshRoadTable / updateRoadActionState                         路况表刷新。
//   updateMapEndpoints 同步地图上的起/终标记。
//   placeIndexByName、currentStartIndex、currentEndIndex、currentMode、placeName、
//   currentViaIndices、modeDisplayName  等为数据访问小工具，避免界面各处重复强转。
//
// 交互：
//   onNavigate         校验输入 → 设置 PointToPoint 上下文 → showPointRoute。
//   onAddVia/addViaIndex/onClearVia/onSwapEndpoints/onRouteInputChanged  路线输入。
//   onSetStartFromSearch/onSetEndFromSearch/onSetViaFromSearch          搜索动作。
//   onMapPlaceClicked  地图节点右键菜单（设为起终点/途经/查看详情）。
//   onGenerateTour/onTourItemChanged                                   游览输入与生成。
//   onToggleRoad/onEditRoadTime/onResetRoads/applyRoadChange           动态路况。
//   onOpenAllPairs/onReloadClicked                                     全源表/重载。
//   recomputeAfterRoadChange  路况变化后自动重算。
//
// 展示：
//   showPointRoute       计算并展示点到点/途经点路线。
//   showTourRoute        计算并展示游览路线与三种口径的对比。
//   showRouteUnreachable 仅展示不可达态。
//   clearActiveDisplay   清空 active 状态与所有相关视觉元素。
//
// 演示/截图入口：
//   navigateByNames      设置下拉框与途经点后调用 onNavigate。
//   runTourDemo          设置勾选顺序后调用 onGenerateTour。
//   setCurrentTab / setSearchKeyword / setAutoReplan / toggleRoadByName / showAllPairsDialog。
//
// ----------------------------------------------------------------------------
// 样式角色（QSS）速查——resource/style.qss 按 role 属性匹配
// ----------------------------------------------------------------------------
// 容器：card、summaryCard、metricCard、stepRow、stepStack
// 标题：sectionTitle、subsectionTitle、dialogTitle、brandTitle、brandSubtitle
// 说明：muted、miniHint、fieldLabel、miniChip、legend、routeMeta、metricCaption、
//       stepDetail、tourOrder、miniHint
// 数值：metricValue、routeTitle、stepIndex、stepTitle、emptyState、queryResult
// 徽标：brandBadge、loadedBadge、errorBadge、successBadge、dangerBadge
// 按钮：primary、ghost、smallGhost、iconButton
// 文本：placeInfo、dialogTitle
// 注意：role 是动态属性，需在控件构造时 setProperty 且在首次 show/polish 前设置；
//      运行时修改 role 后要 unpolish/polish 才会生效（本文件只在 loadedBadge/errorBadge 切换时这样做）。
// 如果要新增样式，优先复用这些 role，不要为单个控件堆 setStyleSheet，避免风格散落。
//
// ----------------------------------------------------------------------------
// 已知取舍与扩展建议
// ----------------------------------------------------------------------------
//   - 游览规划默认使用最短距离；如果需要在时间维度上规划，可给 buildTourTab 增加策略下拉框，
//     并在 showTourRoute 中把 mode 从写死的 Distance 改成读取当前策略。
//   - 起点/终点相同被当作“无需导航”拒绝；若未来要支持“从宿舍出发绕一圈回宿舍”的闭合路径，
//     需要允许起终点相同并调整 viaWaypoints，明确是否允许重复访问节点。
//   - 修改时间只作用于步行时间，距离不变；如果要求“实时路况导致路程变化”，可再增加距离编辑，
//     并同步更新 Edge.distance 与 data_。
//   - 现在的自动重规划是“整条路线重算”，没有保存用户当前走到哪个节点；若要升级成真正在线，
//     可在地图上增加 currentPosition_，并把 activeStart_ 换成当前位置。
//   - 界面文案目前全部中文；若要做英文版，建议把 QSS 和界面文案抽出到翻译文件，而不是硬改。
//
// ----------------------------------------------------------------------------
// 调试与常见问题提示
// ----------------------------------------------------------------------------
// 1) 启动后地图是空白：先看状态栏/弹窗；常见原因是数据路径没找到。可带 --data 指定，
//    或确认 data/campus.txt 相对于 exe 的位置。底图在 QRC 中，空白一般不是底图问题。
// 2) 界面中文变成方块：通常发生在无中文字体的渲染环境；在 Windows 桌面运行不应出现。
//    本程序在 main.cpp 中显式设置 Microsoft YaHei UI 字体族。
// 3) 路线没有高亮但右侧有文字：检查 CampusMapWidget 的 graph_ 指针是否指向当前 graph_；
//    loadData() 中先 setCampus() 再刷新各面板，正是为了保证这一点。
// 4) 路况改了但路线没变：确认“自动重新规划当前路线”是否勾选；未勾选时会清空路线并
//    提示重新导航，而不是悄悄使用旧路线。
// 5) 路线页显示总计 225 米但地图高亮某条路没有经过预期节点：检查数据中该边是否被封路，
//    或是否使用了不同策略（MinTime 会绕行自行车道）。
// 6) Floyd 对话框数据与主界面不一致：Floyd 对话框是模态的，正常不会出现；如果通过改代码
//    把对话框改成非模态，需要在打开/显示前重新构造，或在图变化时关闭它。
// 7) 自动截图黑屏/无内容：先确保调用了 window.show()，然后延时至少 1 秒；本程序用 1200ms。
// 8) QSS 不生效：确认 resources.qrc 中包含 style.qss，并且 main.cpp 有读取并 setStyleSheet；
//    若是新增文件，重新运行 rcc/qmake 生成资源。
// 9) 在 Qt Creator 中运行找不到数据：把项目运行工作目录设为项目根目录，或把 data 复制到
//    构建输出目录；main.cpp 的 findDataPath() 也会向上查找若干级目录。
// 10) MSVC 编译中文乱码：qmake/CMake 都已加 /utf-8；若手工编译，需自行加该选项。
// 11) 程序退出后仍在后台：检查是否有模态 QMessageBox/Floyd 对话框未关闭；正常关主窗口即退出。
// 12) 若把地图底图替换成别的分辨率，节点坐标还是以相对像素写死的，需要重新按新图调整
//     data/campus.txt 的 x/y 以及 labelOffsetFor()，否则标记会错位。
// 13) 想观察某条道路的权值：在“动态路况”表格 tooltip 里有完整信息，或看 data/campus.txt。
// 14) 想测试“不可达”：封“新图书馆—小黄山”这一条唯一通道，路线页会给出不可达提示。
// 15) 想测试自动重规划：先导航 19号公寓→南教楼，再封“19号公寓—创造太阳”，应立即绕行。
// 16) 想测试改时间：修改图书馆—玉兰苑的步行时间，最快路径会在直达步行道与可骑行绕行间切换。
// 17) 截图测试建议使用 --from/--to/--tab 参数而不是模拟鼠标点击，避免焦点/DPI 导致的差异。
// 18) 如果只改 CSS 的大小/颜色，不需要改 C++，重新构建后验证即可；QSS 在资源里。
// 19) 若要增加新的地图类别，记得同时在 categoryColor() 和 legend 的 categories 列表里加，
//     否则新节点会退化为默认灰色。
// 20) 若要新增算法，建议先在核心层独立验证结果，再接界面；GUI 层只做展示。
// ============================================================================

namespace {

QString toQ(const std::string& s) { return QString::fromStdString(s); }

QString flagText(bool canBike) { return canBike ? QStringLiteral("可骑") : QStringLiteral("仅步行"); }

// 路况表第一列较窄，对长地点名做无歧义的短写；完整名称放在 tooltip 里。
QString shortRoadPlaceName(QString name) {
    if (name == QStringLiteral("19号学生公寓")) return QStringLiteral("19号公寓");
    if (name == QStringLiteral("大学生活动中心")) return QStringLiteral("活动中心");
    if (name == QStringLiteral("唐岛湾餐厅")) return QStringLiteral("唐岛湾");
    if (name == QStringLiteral("基础实验楼")) return QStringLiteral("基础实验");
    if (name == QStringLiteral("综合实验楼")) return QStringLiteral("综合实验");
    if (name.startsWith(QStringLiteral("工科楼"))) {
        name.remove(QStringLiteral("楼"));
        if (name.endsWith(QStringLiteral("座"))) name.chop(1);
    }
    return name;
}

QString htmlEscape(const QString& text) { return text.toHtmlEscaped(); }

QString seqHtml(const std::vector<int>& order, const cn::Graph& graph) {
    QStringList parts;
    for (int idx : order) {
        if (idx >= 0 && idx < graph.vertexCount()) parts << htmlEscape(toQ(graph.placeAt(idx).name));
    }
    return parts.join(QStringLiteral(" <span style='color:#94A3B8'>→</span> "));
}

}  // namespace

// ============================================================================
// 构造与界面搭建
// ============================================================================

// 构造主窗口。
// dataPath 由 main.cpp 自动探测得到：优先 exe 同级 data、向上若干级 data，再考虑当前工作目录。
// 底图通过 Qt 资源内嵌，即使单独拷贝 exe 也不会丢底图；地图数据仍然从外部文件读。
MainWindow::MainWindow(const QString& dataPath, QWidget* parent)
    : QMainWindow(parent), dataPath_(dataPath) {
    setWindowTitle(QStringLiteral("校园导航 · 中国石油大学（华东）唐岛湾校区"));
    setMinimumSize(1280, 760);
    resize(1500, 930);

    mapImage_.load(QStringLiteral(":/images/campus_map.png"));
    if (mapImage_.isNull()) mapImage_.load(QStringLiteral("data/campus_map.png"));

    setupUi();
    statusBar()->showMessage(QStringLiteral("正在载入地图数据…"));
    loadData(dataPath_);
}

// 搭建顶部品牌栏、三栏主体和全局信号连接。
// 所有控件先创建，再在 loadData() 中统一填数据；这样启动阶段不会因为空指针或空图崩溃。
// 信号连接集中在本函数，便于一眼看出交互入口（搜索、地图、路线、游览、路况）。
void MainWindow::setupUi() {
    auto* root = new QWidget(this);
    root->setObjectName(QStringLiteral("appRoot"));
    auto* rootLayout = new QVBoxLayout(root);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    // ---------- 顶部品牌栏 ----------
    // 左侧是“石”字方形徽标 + 两行标题；右侧是数据状态徽标、规模摘要、Floyd 按钮、重新载入按钮。
    // 品牌栏高度固定 74，避免不同 DPI 下因为字体高度差异导致整页布局跳动。
    auto* header = new QFrame(root);
    header->setObjectName(QStringLiteral("appHeader"));
    header->setFixedHeight(74);
    auto* headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(24, 10, 24, 10);
    headerLayout->setSpacing(12);

    auto* badge = new QLabel(QStringLiteral("石"), header);
    badge->setProperty("role", "brandBadge");
    badge->setAlignment(Qt::AlignCenter);
    badge->setFixedSize(42, 42);
    headerLayout->addWidget(badge);

    auto* brandBox = new QVBoxLayout();
    brandBox->setContentsMargins(0, 0, 0, 0);
    brandBox->setSpacing(0);
    auto* brandTitle = new QLabel(QStringLiteral("校园导航"), header);
    brandTitle->setProperty("role", "brandTitle");
    auto* brandSubtitle = new QLabel(QStringLiteral("中国石油大学（华东）· 唐岛湾校区"), header);
    brandSubtitle->setProperty("role", "brandSubtitle");
    brandBox->addWidget(brandTitle);
    brandBox->addWidget(brandSubtitle);
    headerLayout->addLayout(brandBox);
    headerLayout->addStretch(1);

    dataStatusLabel_ = new QLabel(QStringLiteral("● 正在载入地图"), header);
    dataStatusLabel_->setProperty("role", "loadedBadge");
    dataStatusLabel_->setAlignment(Qt::AlignCenter);
    headerLayout->addWidget(dataStatusLabel_);

    dataSummaryLabel_ = new QLabel(header);
    dataSummaryLabel_->setProperty("role", "muted");
    headerLayout->addWidget(dataSummaryLabel_);

    allPairsButton_ = new QPushButton(QStringLiteral("Floyd全源表"), header);
    allPairsButton_->setProperty("role", "ghost");
    allPairsButton_->setToolTip(QStringLiteral("查看任意两地点之间的 Floyd 全源最短距离矩阵"));
    headerLayout->addWidget(allPairsButton_);

    reloadButton_ = new QPushButton(QStringLiteral("重新载入"), header);
    reloadButton_->setProperty("role", "ghost");
    reloadButton_->setToolTip(QStringLiteral("重新读取数据文件（可在记事本中修改后现场演示）"));
    headerLayout->addWidget(reloadButton_);

    // ---------- 主体三栏 ----------
    // 左右栏宽度固定、中间地图自适应：窄窗口下仍保持输入区/详情区可用，地图至少保留 480 像素。
    // 左栏是 QScrollArea，所以 1366×768 等较矮屏幕上路线卡片不会被裁掉；右栏内容本身可滚动。
    auto* body = new QWidget(root);
    body->setObjectName(QStringLiteral("appBody"));
    auto* bodyLayout = new QHBoxLayout(body);
    bodyLayout->setContentsMargins(16, 14, 16, 10);
    bodyLayout->setSpacing(14);

    auto* left = buildLeftPanel();
    left->setFixedWidth(338);
    auto* mapPanel = buildMapPanel();
    auto* right = buildRightPanel();
    right->setFixedWidth(398);

    bodyLayout->addWidget(left);
    bodyLayout->addWidget(mapPanel, 1);
    bodyLayout->addWidget(right);

    rootLayout->addWidget(header);
    rootLayout->addWidget(body, 1);
    setCentralWidget(root);

    statusBar()->setSizeGripEnabled(false);
    statusBar()->setProperty("role", "appStatus");

    // ---------- 信号连接 ----------
    // 连接按“功能域”分组，便于排查：
    //   顶部按钮 → 重载 / Floyd；
    //   搜索区   → 文本过滤 / 选中项简介 / 设为起点、终点、途经；
    //   路线区   → 起终点/策略变化、添加/清空途经、交换、开始导航；
    //   地图     → 节点点击弹出快捷菜单；
    //   游览区   → 勾选变化、生成；
    //   路况区   → 选行变化、按钮动作、自动重规划开关。
    // 其中“起点/终点/策略”用 lambda 连接，是因为变化后需要同时做两件事：
    //   清掉旧路线，并把新的起终点同步到地图控件。
    connect(reloadButton_, &QPushButton::clicked, this, &MainWindow::onReloadClicked);
    connect(allPairsButton_, &QPushButton::clicked, this, &MainWindow::onOpenAllPairs);

    connect(searchEdit_, &QLineEdit::textChanged, this, [this]() { refreshSearchResults(); });
    connect(searchResults_, &QListWidget::currentItemChanged, this, [this]() { onSearchSelectionChanged(); });
    connect(searchStartButton_, &QPushButton::clicked, this, &MainWindow::onSetStartFromSearch);
    connect(searchEndButton_, &QPushButton::clicked, this, &MainWindow::onSetEndFromSearch);
    connect(searchViaButton_, &QPushButton::clicked, this, &MainWindow::onSetViaFromSearch);

    // QOverload<int>::of 兼容 Qt5/Qt6 中 currentIndexChanged 的重载签名；
    // lambda 无参数，Qt 会自动截断信号的 int 参数（这里用不到）。
    connect(startCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this]() { onRouteInputChanged(); updateMapEndpoints(); });
    connect(endCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this]() { onRouteInputChanged(); updateMapEndpoints(); });
    connect(strategyCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this]() { onRouteInputChanged(); });
    connect(addViaButton_, &QPushButton::clicked, this, &MainWindow::onAddVia);
    connect(swapButton_, &QPushButton::clicked, this, &MainWindow::onSwapEndpoints);
    connect(clearViaButton_, &QPushButton::clicked, this, &MainWindow::onClearVia);
    connect(navigateButton_, &QPushButton::clicked, this, &MainWindow::onNavigate);

    connect(viaList_, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* item) {
        if (!item) return;
        delete viaList_->takeItem(viaList_->row(item));
        viaContainer_->setVisible(viaList_->count() > 0);
        viaCombo_->setCurrentIndex(0);
        if (activeKind_ != ActiveKind::None) clearActiveDisplay(false);
        statusBar()->showMessage(QStringLiteral("已移除该途经点。"), 3000);
    });

    // 地图节点点击后由主窗口弹 QMenu；地图控件不直接改下拉框，保持“控件只发信号”的边界。
    connect(map_, &CampusMapWidget::placeClicked, this, &MainWindow::onMapPlaceClicked);
    // 游览复选框：itemChanged 在 setCheckState 时也会触发，所以刷新列表时用 suppress 标志屏蔽。
    connect(generateTourButton_, &QPushButton::clicked, this, &MainWindow::onGenerateTour);
    connect(tourList_, &QListWidget::itemChanged, this, &MainWindow::onTourItemChanged);

    // 路况表只连接“选中行变化”与三个按钮，不连接 cellChanged；
    // 因为表格是只读的，所有状态改变都必须经过按钮 → Graph，避免 UI 与图状态不一致。
    connect(roadTable_, &QTableWidget::itemSelectionChanged, this, [this]() { updateRoadActionState(); });
    connect(toggleRoadButton_, &QPushButton::clicked, this, &MainWindow::onToggleRoad);
    connect(editRoadTimeButton_, &QPushButton::clicked, this, &MainWindow::onEditRoadTime);
    connect(resetRoadsButton_, &QPushButton::clicked, this, &MainWindow::onResetRoads);
    connect(autoReplanCheck_, &QCheckBox::toggled, this, [this](bool on) {
        if (!loaded_) return;
        statusBar()->showMessage(on ? QStringLiteral("路况变化后将自动重新规划当前路线。")
                                    : QStringLiteral("自动重规划已关闭，路况变化后需要手动重新导航。"),
                                 3500);
    });
}

// 生成一个纯色圆点图标，给搜索结果和游览地点列表做类别色标。
// 纯用 QPainter 画，不依赖外部图片资源，也不会因为高 DPI 缩放而糊。
QIcon MainWindow::dotIcon(const std::string& category, int size) const {
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen(Qt::white, 1.0));
    p.setBrush(ui::categoryColor(category));
    p.drawEllipse(QRectF(1.2, 1.2, size - 2.4, size - 2.4));
    return QIcon(pm);
}

// 左栏放在滚动区里：窗口较矮时仍可滚动到“开始导航”和提示，不会被裁掉。
// 返回的是 QScrollArea；内部 content 使用透明背景，和外层浅灰蓝融在一起。
QWidget* MainWindow::buildLeftPanel() {
    auto* scroll = new QScrollArea(this);
    scroll->setObjectName(QStringLiteral("leftScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);

    auto* content = new QWidget;
    content->setObjectName(QStringLiteral("leftContent"));
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(0, 0, 4, 0);
    layout->setSpacing(12);
    layout->addWidget(buildSearchCard());
    layout->addWidget(buildRouteCard());
    layout->addStretch(1);

    scroll->setWidget(content);
    scroll->viewport()->setObjectName(QStringLiteral("leftViewport"));
    scroll->viewport()->setAutoFillBackground(false);
    return scroll;
}

// 左上“地点查询”卡片：输入框 + 结果列表 + 简介 + 三个动作按钮。
// 结果列表仅负责把点击交给 onSearchSelectionChanged；具体“设为起点/终点/途经”
// 由下方三个按钮完成，避免在列表里塞复杂的右键逻辑。
QWidget* MainWindow::buildSearchCard() {
    auto* card = new QFrame;
    card->setProperty("role", "card");
    auto* layout = new QVBoxLayout(card);
    layout->setContentsMargins(16, 14, 16, 14);
    layout->setSpacing(8);

    auto* titleRow = new QHBoxLayout();
    titleRow->setSpacing(6);
    auto* title = new QLabel(QStringLiteral("地点查询"), card);
    title->setProperty("role", "sectionTitle");
    titleRow->addWidget(title);
    titleRow->addStretch(1);
    auto* hint = new QLabel(QStringLiteral("编号 / 名称 / 类别"), card);
    hint->setProperty("role", "miniHint");
    titleRow->addWidget(hint);
    layout->addLayout(titleRow);

    searchEdit_ = new QLineEdit(card);
    searchEdit_->setPlaceholderText(QStringLiteral("搜索 19、图书馆、食堂…"));
    searchEdit_->setClearButtonEnabled(true);
    searchEdit_->setToolTip(QStringLiteral("输入地点编号（如 19）、名称（如 图书馆）或类别（如 食堂），支持模糊匹配。"));
    layout->addWidget(searchEdit_);

    searchResults_ = new QListWidget(card);
    searchResults_->setObjectName(QStringLiteral("searchResults"));
    searchResults_->setMinimumHeight(112);
    searchResults_->setMaximumHeight(142);
    searchResults_->setUniformItemSizes(true);
    searchResults_->setIconSize(QSize(12, 12));
    searchResults_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    searchResults_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    searchResults_->setSelectionMode(QAbstractItemView::SingleSelection);
    layout->addWidget(searchResults_);

    placeInfoLabel_ = new QLabel(card);
    placeInfoLabel_->setProperty("role", "placeInfo");
    placeInfoLabel_->setTextFormat(Qt::RichText);
    placeInfoLabel_->setWordWrap(true);
    placeInfoLabel_->setMinimumHeight(56);
    layout->addWidget(placeInfoLabel_);

    auto* actions = new QHBoxLayout();
    actions->setSpacing(6);
    searchStartButton_ = new QPushButton(QStringLiteral("设为起点"), card);
    searchEndButton_ = new QPushButton(QStringLiteral("设为终点"), card);
    searchViaButton_ = new QPushButton(QStringLiteral("加为途经"), card);
    for (QPushButton* b : {searchStartButton_, searchEndButton_, searchViaButton_}) {
        b->setProperty("role", "smallGhost");
        b->setMinimumHeight(30);
        actions->addWidget(b, 1);
    }
    layout->addLayout(actions);
    return card;
}

// 途经点列表容器：默认隐藏，有途经点时显示；双击某一项可单独移除。
// 这里用 QListWidget 而不是 QLabel 拼接，是为了让列表可滚动、可点击、可加 tooltip。
QWidget* MainWindow::makeViaContainer() {
    auto* container = new QWidget;
    container->setObjectName(QStringLiteral("viaContainer"));
    auto* layout = new QHBoxLayout(container);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(6);

    viaList_ = new QListWidget(container);
    viaList_->setObjectName(QStringLiteral("viaList"));
    viaList_->setMinimumHeight(42);
    viaList_->setMaximumHeight(62);
    viaList_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    viaList_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    viaList_->setSelectionMode(QAbstractItemView::SingleSelection);
    viaList_->setToolTip(QStringLiteral("双击某一项可单独移除该途经点"));
    layout->addWidget(viaList_, 1);

    clearViaButton_ = new QPushButton(QStringLiteral("清空"), container);
    clearViaButton_->setProperty("role", "smallGhost");
    clearViaButton_->setFixedWidth(58);
    clearViaButton_->setToolTip(QStringLiteral("清空全部途经点"));
    layout->addWidget(clearViaButton_);
    return container;
}

// 左下“路线规划”卡片：
//   起点（默认 19 号学生公寓）、终点、策略、可添加多个途经点、开始导航。
// 使用 QGridLayout 而不是逐行 VBox，是为了让“起点”行的交换按钮和“途经”行的加号
// 对齐在同一列；窄侧栏也能保持紧凑。
QWidget* MainWindow::buildRouteCard() {
    auto* card = new QFrame;
    card->setProperty("role", "card");
    auto* layout = new QVBoxLayout(card);
    layout->setContentsMargins(16, 14, 16, 14);
    layout->setSpacing(8);

    auto* titleRow = new QHBoxLayout();
    titleRow->setSpacing(6);
    auto* title = new QLabel(QStringLiteral("路线规划"), card);
    title->setProperty("role", "sectionTitle");
    titleRow->addWidget(title);
    titleRow->addStretch(1);
    auto* tag = new QLabel(QStringLiteral("Dijkstra"), card);
    tag->setProperty("role", "miniChip");
    titleRow->addWidget(tag);
    layout->addLayout(titleRow);

    auto* grid = new QGridLayout();
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setHorizontalSpacing(8);
    grid->setVerticalSpacing(8);
    grid->setColumnMinimumWidth(0, 38);
    grid->setColumnStretch(1, 1);

    auto makeFieldLabel = [card](const QString& text) {
        auto* l = new QLabel(text, card);
        l->setProperty("role", "fieldLabel");
        return l;
    };

    grid->addWidget(makeFieldLabel(QStringLiteral("起点")), 0, 0);
    startCombo_ = new QComboBox(card);
    grid->addWidget(startCombo_, 0, 1);
    swapButton_ = new QPushButton(QStringLiteral("⇄"), card);
    swapButton_->setProperty("role", "iconButton");
    swapButton_->setFixedSize(32, 32);
    swapButton_->setToolTip(QStringLiteral("交换起点和终点"));
    grid->addWidget(swapButton_, 0, 2);

    grid->addWidget(makeFieldLabel(QStringLiteral("终点")), 1, 0);
    endCombo_ = new QComboBox(card);
    grid->addWidget(endCombo_, 1, 1, 1, 2);

    grid->addWidget(makeFieldLabel(QStringLiteral("策略")), 2, 0);
    strategyCombo_ = new QComboBox(card);
    strategyCombo_->setToolTip(QStringLiteral("最短距离 / 最少通行时间（可骑行）/ 最少步行时间"));
    grid->addWidget(strategyCombo_, 2, 1, 1, 2);

    grid->addWidget(makeFieldLabel(QStringLiteral("途经")), 3, 0);
    viaCombo_ = new QComboBox(card);
    viaCombo_->setToolTip(QStringLiteral("选择后点击右侧“＋”添加中间点，可添加多个"));
    grid->addWidget(viaCombo_, 3, 1);
    addViaButton_ = new QPushButton(QStringLiteral("＋"), card);
    addViaButton_->setProperty("role", "iconButton");
    addViaButton_->setFixedSize(32, 32);
    addViaButton_->setToolTip(QStringLiteral("添加为途经点"));
    grid->addWidget(addViaButton_, 3, 2);

    viaContainer_ = makeViaContainer();
    viaContainer_->setVisible(false);
    grid->addWidget(viaContainer_, 4, 0, 1, 3);

    navigateButton_ = new QPushButton(QStringLiteral("开始导航  →"), card);
    navigateButton_->setProperty("role", "primary");
    navigateButton_->setMinimumHeight(42);
    grid->addWidget(navigateButton_, 5, 0, 1, 3);

    routeHintLabel_ = new QLabel(QStringLiteral("默认从 19号学生公寓 出发。单击地图节点也可以快速设置起点、终点或途经点。"), card);
    routeHintLabel_->setProperty("role", "miniHint");
    routeHintLabel_->setWordWrap(true);
    grid->addWidget(routeHintLabel_, 6, 0, 1, 3);

    layout->addLayout(grid);
    return card;
}

// 中栏地图面板：工具条（缩放/适应）、类别图例、CampusMapWidget。
// 图例与画布颜色都来自 ui::categoryColor()，避免“图例里宿舍是蓝色、地图上却是别的颜色”。
QWidget* MainWindow::buildMapPanel() {
    auto* card = new QFrame;
    card->setProperty("role", "card");
    auto* layout = new QVBoxLayout(card);
    layout->setContentsMargins(12, 10, 12, 10);
    layout->setSpacing(6);

    auto* toolbar = new QHBoxLayout();
    toolbar->setSpacing(8);
    auto* title = new QLabel(QStringLiteral("校园平面图"), card);
    title->setProperty("role", "sectionTitle");
    toolbar->addWidget(title);
    auto* hint = new QLabel(QStringLiteral("滚轮缩放 · 中键拖动 · 双击空白复位"), card);
    hint->setProperty("role", "miniHint");
    toolbar->addWidget(hint);
    toolbar->addStretch(1);

    auto* zoomOut = new QPushButton(QStringLiteral("−"), card);
    auto* zoomIn  = new QPushButton(QStringLiteral("+"), card);
    auto* fitView = new QPushButton(QStringLiteral("适应"), card);
    for (QPushButton* b : {zoomOut, zoomIn}) {
        b->setProperty("role", "iconButton");
        b->setFixedSize(30, 28);
    }
    zoomOut->setToolTip(QStringLiteral("缩小地图"));
    zoomIn->setToolTip(QStringLiteral("放大地图"));
    fitView->setProperty("role", "smallGhost");
    fitView->setToolTip(QStringLiteral("让整张地图适应窗口"));
    toolbar->addWidget(zoomOut);
    toolbar->addWidget(zoomIn);
    toolbar->addWidget(fitView);
    layout->addLayout(toolbar);

    // 类别颜色图例（与画布上的地点标记使用同一套配色）
    QString legend = QStringLiteral("<span style='color:#7B8AA1'>图例</span>&nbsp;&nbsp;");
    const QStringList categories = {
        QStringLiteral("校门"), QStringLiteral("宿舍"), QStringLiteral("食堂"), QStringLiteral("图书馆"),
        QStringLiteral("教学楼"), QStringLiteral("实验楼"), QStringLiteral("体育场馆"), QStringLiteral("景观"),
        QStringLiteral("服务设施"), QStringLiteral("文化设施")};
    for (const QString& c : categories) {
        const QColor color = ui::categoryColor(c.toStdString());
        legend += QStringLiteral("<span style='color:%1; font-size:14px;'>●</span>&nbsp;"
                                 "<span style='color:#5F7088;'>%2</span>&nbsp;&nbsp;")
                      .arg(color.name(), ui::shortCategoryName(c));
    }
    auto* legendLabel = new QLabel(legend, card);
    legendLabel->setProperty("role", "legend");
    legendLabel->setTextFormat(Qt::RichText);
    legendLabel->setWordWrap(true);
    layout->addWidget(legendLabel);

    map_ = new CampusMapWidget(card);
    map_->setObjectName(QStringLiteral("campusMap"));
    layout->addWidget(map_, 1);

    connect(zoomOut, &QPushButton::clicked, this, [this]() { map_->zoomBy(1.0 / 1.2); });
    connect(zoomIn, &QPushButton::clicked, this, [this]() { map_->zoomBy(1.2); });
    connect(fitView, &QPushButton::clicked, this, [this]() { map_->fitToView(); });
    return card;
}

// 路线摘要里的指标小卡片（大号数值 + 小号说明）。通过引用参数把数值/说明标签带出去，
// 后续 showPointRoute() 只需更新这两个 QLabel 的文本。
QWidget* MainWindow::makeMetricCard(QLabel*& valueLabel, QLabel*& captionLabel, const QString& caption) {
    auto* card = new QFrame;
    card->setProperty("role", "metricCard");
    auto* layout = new QVBoxLayout(card);
    layout->setContentsMargins(10, 8, 10, 8);
    layout->setSpacing(1);

    valueLabel = new QLabel(QStringLiteral("—"), card);
    valueLabel->setProperty("role", "metricValue");
    captionLabel = new QLabel(caption, card);
    captionLabel->setProperty("role", "metricCaption");
    layout->addWidget(valueLabel);
    layout->addWidget(captionLabel);
    return card;
}

// 右栏容器：一个卡片包一个 3 页签的 QTabWidget。
// tabBar 使用 expanding，让三个页签平分宽度；documentMode 去掉 pane 的边框，视觉更轻。
QWidget* MainWindow::buildRightPanel() {
    auto* card = new QFrame;
    card->setProperty("role", "card");
    auto* layout = new QVBoxLayout(card);
    layout->setContentsMargins(4, 4, 4, 4);
    layout->setSpacing(0);

    rightTabs_ = new QTabWidget(card);
    rightTabs_->setObjectName(QStringLiteral("rightTabs"));
    rightTabs_->setDocumentMode(true);
    rightTabs_->tabBar()->setExpanding(true);
    rightTabs_->tabBar()->setDrawBase(false);
    rightTabs_->tabBar()->setUsesScrollButtons(false);

    rightTabs_->addTab(buildRouteTab(), QStringLiteral("路线详情"));
    rightTabs_->addTab(buildTourTab(), QStringLiteral("游览规划"));
    rightTabs_->addTab(buildRoadsTab(), QStringLiteral("动态路况"));
    rightTabs_->setCurrentIndex(0);
    layout->addWidget(rightTabs_);
    return card;
}

// “路线详情”页签：摘要卡片 + 分段路线列表。
// 没有路线时显示空状态提示；有路线时把列表页放到 QStackedWidget 的第二页。
// 分段行使用自定义 QWidget（makeStepRow），而不是纯文本，保证序号、起终点、细节
// 三种字号和颜色能同时存在，截图和实际界面都更清楚。
QWidget* MainWindow::buildRouteTab() {
    auto* tab = new QWidget;
    tab->setObjectName(QStringLiteral("routeTab"));
    auto* layout = new QVBoxLayout(tab);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(10);

    auto* summary = new QFrame(tab);
    summary->setProperty("role", "summaryCard");
    auto* summaryLayout = new QVBoxLayout(summary);
    summaryLayout->setContentsMargins(14, 12, 14, 12);
    summaryLayout->setSpacing(4);

    routeTitleLabel_ = new QLabel(QStringLiteral("准备出发"), summary);
    routeTitleLabel_->setProperty("role", "routeTitle");
    routeTitleLabel_->setWordWrap(true);
    summaryLayout->addWidget(routeTitleLabel_);

    routeMetaLabel_ = new QLabel(summary);
    routeMetaLabel_->setProperty("role", "routeMeta");
    routeMetaLabel_->setWordWrap(true);
    summaryLayout->addWidget(routeMetaLabel_);

    auto* metrics = new QHBoxLayout();
    metrics->setSpacing(8);
    metrics->addWidget(makeMetricCard(routeDistanceValue_, routeDistanceCaption_, QStringLiteral("全程距离")));
    metrics->addWidget(makeMetricCard(routeTimeValue_, routeTimeCaption_, QStringLiteral("步行用时")));
    summaryLayout->addLayout(metrics);
    layout->addWidget(summary);

    auto* sectionRow = new QHBoxLayout();
    sectionRow->setContentsMargins(2, 0, 2, 0);
    auto* section = new QLabel(QStringLiteral("分段路线"), tab);
    section->setProperty("role", "subsectionTitle");
    routeSectionCountLabel_ = new QLabel(QStringLiteral("未开始"), tab);
    routeSectionCountLabel_->setProperty("role", "miniHint");
    sectionRow->addWidget(section);
    sectionRow->addStretch(1);
    sectionRow->addWidget(routeSectionCountLabel_);
    layout->addLayout(sectionRow);

    stepStack_ = new QStackedWidget(tab);
    stepStack_->setObjectName(QStringLiteral("stepStack"));
    routeEmptyLabel_ = new QLabel(stepStack_);
    routeEmptyLabel_->setProperty("role", "emptyState");
    routeEmptyLabel_->setTextFormat(Qt::RichText);
    routeEmptyLabel_->setAlignment(Qt::AlignCenter);
    routeEmptyLabel_->setWordWrap(true);
    routeEmptyLabel_->setMargin(20);
    stepStack_->addWidget(routeEmptyLabel_);

    stepList_ = new QListWidget(stepStack_);
    stepList_->setObjectName(QStringLiteral("stepList"));
    stepList_->setFrameShape(QFrame::NoFrame);
    stepList_->setSelectionMode(QAbstractItemView::NoSelection);
    stepList_->setFocusPolicy(Qt::NoFocus);
    stepList_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    stepList_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    stepList_->setSpacing(0);
    stepStack_->addWidget(stepList_);
    stepStack_->setCurrentWidget(routeEmptyLabel_);
    layout->addWidget(stepStack_, 1);

    routeEmptyLabel_->setText(initialRouteHtml());
    routeMetaLabel_->setText(QStringLiteral("从左侧选择起点和终点，点击“开始导航”。"));
    return tab;
}

// “游览规划”页签：带复选框的地点列表 + 勾选顺序 + 生成按钮 + 结果 HTML。
// 勾选顺序由 onTourItemChanged 维护在 tourOrder_ 中，用户不需要手动拖动排序；
// 地点按编号顺序列出，但“输入顺序”以实际勾选先后为准。
QWidget* MainWindow::buildTourTab() {
    auto* tab = new QWidget;
    tab->setObjectName(QStringLiteral("tourTab"));
    auto* layout = new QVBoxLayout(tab);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(8);

    tourHintLabel_ = new QLabel(
        QStringLiteral("勾选想去的景点（至少 4 个），勾选顺序就是“输入顺序”。系统用贪心 + 2-opt "
                       "规划访问顺序，并与输入顺序、穷举最优对比。"),
        tab);
    tourHintLabel_->setProperty("role", "miniHint");
    tourHintLabel_->setWordWrap(true);
    layout->addWidget(tourHintLabel_);

    tourList_ = new QListWidget(tab);
    tourList_->setObjectName(QStringLiteral("tourList"));
    tourList_->setIconSize(QSize(12, 12));
    tourList_->setUniformItemSizes(true);
    tourList_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    tourList_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    tourList_->setSelectionMode(QAbstractItemView::SingleSelection);
    layout->addWidget(tourList_, 1);

    tourOrderLabel_ = new QLabel(QStringLiteral("尚未选择地点"), tab);
    tourOrderLabel_->setProperty("role", "tourOrder");
    tourOrderLabel_->setWordWrap(true);
    layout->addWidget(tourOrderLabel_);

    generateTourButton_ = new QPushButton(QStringLiteral("生成游览路线"), tab);
    generateTourButton_->setProperty("role", "primary");
    generateTourButton_->setMinimumHeight(38);
    layout->addWidget(generateTourButton_);

    tourResult_ = new QTextBrowser(tab);
    tourResult_->setObjectName(QStringLiteral("tourResult"));
    tourResult_->setFrameShape(QFrame::NoFrame);
    tourResult_->setOpenLinks(false);
    tourResult_->setOpenExternalLinks(false);
    tourResult_->setMinimumHeight(152);
    tourResult_->setHtml(initialTourHtml());
    layout->addWidget(tourResult_, 1);
    return tab;
}

// “动态路况”页签：说明 + 55 条道路表 + 三个操作按钮 + 自动重规划开关。
// 表格只显示短名和紧凑数值，完整的道路/距离/时间/骑行信息放在 tooltip；
// 选中的道路行决定“封闭/开通”按钮的文案，防止用户在未选行时误操作。
QWidget* MainWindow::buildRoadsTab() {
    auto* tab = new QWidget;
    tab->setObjectName(QStringLiteral("roadsTab"));
    auto* layout = new QVBoxLayout(tab);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(8);

    roadHintLabel_ = new QLabel(
        QStringLiteral("道路状态修改后立即生效，无需重启。开启自动重规划时，当前路线会按新路况重新计算；"
                       "封闭小黄山唯一道路可演示“不可达”。表中距离单位为 m，步行时间为 s。"),
        tab);
    roadHintLabel_->setProperty("role", "miniHint");
    roadHintLabel_->setWordWrap(true);
    layout->addWidget(roadHintLabel_);

    roadTable_ = new QTableWidget(tab);
    roadTable_->setObjectName(QStringLiteral("roadTable"));
    roadTable_->setColumnCount(5);
    roadTable_->setHorizontalHeaderLabels({QStringLiteral("道路"), QStringLiteral("距离"), QStringLiteral("步行"),
                                           QStringLiteral("骑行"), QStringLiteral("状态")});
    roadTable_->verticalHeader()->setVisible(false);
    roadTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    roadTable_->setSelectionMode(QAbstractItemView::SingleSelection);
    roadTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    roadTable_->setShowGrid(false);
    roadTable_->setAlternatingRowColors(false);
    roadTable_->setWordWrap(false);
    roadTable_->setTextElideMode(Qt::ElideRight);
    roadTable_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    roadTable_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    roadTable_->setMinimumHeight(280);
    roadTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    for (int col : {1, 2, 3, 4}) roadTable_->horizontalHeader()->setSectionResizeMode(col, QHeaderView::Fixed);
    roadTable_->setColumnWidth(1, 52);
    roadTable_->setColumnWidth(2, 58);
    roadTable_->setColumnWidth(3, 48);
    roadTable_->setColumnWidth(4, 46);
    roadTable_->horizontalHeader()->setHighlightSections(false);
    layout->addWidget(roadTable_, 1);

    auto* buttons = new QHBoxLayout();
    buttons->setSpacing(6);
    toggleRoadButton_ = new QPushButton(QStringLiteral("封闭道路"), tab);
    editRoadTimeButton_ = new QPushButton(QStringLiteral("修改时间"), tab);
    resetRoadsButton_ = new QPushButton(QStringLiteral("恢复初始"), tab);
    for (QPushButton* b : {toggleRoadButton_, editRoadTimeButton_, resetRoadsButton_}) {
        b->setProperty("role", "smallGhost");
        buttons->addWidget(b, 1);
    }
    layout->addLayout(buttons);

    autoReplanCheck_ = new QCheckBox(QStringLiteral("路况变化后自动重新规划当前路线"), tab);
    autoReplanCheck_->setChecked(true);
    layout->addWidget(autoReplanCheck_);
    return tab;
}

// ============================================================================
// 数据载入与界面刷新
// ============================================================================

// 读取并载入地图数据。
// 输入：数据文件路径；输出：无（成功时更新 data_/graph_/地图控件与所有面板；失败时弹窗）。
// 设计：
//   - 优先用 QFile 读（Unicode 路径友好），失败再交给核心层 u8path 兜底；
//   - 失败时保留旧图（如果是重载失败），只把状态标签变成红色，避免现场演示时把可用地图清掉；
//   - 成功时整体重置路线/游览/路况交互状态，并重建下拉框、搜索结果、游览地点、路况表。
// 这样 F1 的“数据错误给明确提示”与“改完文件重新载入”都能在一处逻辑中体现。
void MainWindow::loadData(const QString& path) {
    cn::LoadResult result;
    {
        QFile file(path);
        if (file.open(QIODevice::ReadOnly)) {
            const QByteArray raw = file.readAll();
            file.close();
            std::string text(raw.constData(), static_cast<std::size_t>(raw.size()));
            result = cn::parseCampusText(text, path.toStdString());
        } else {
            result = cn::loadCampusFile(path.toStdString());
        }
    }

    if (!result.ok()) {
        QStringList lines;
        const int maxShow = 10;
        for (int i = 0; i < static_cast<int>(result.errors.size()) && i < maxShow; ++i) {
            lines << htmlEscape(toQ(result.errors[static_cast<std::size_t>(i)]));
        }
        if (static_cast<int>(result.errors.size()) > maxShow) {
            lines << QStringLiteral("……还有 %1 条错误").arg(static_cast<int>(result.errors.size()) - maxShow);
        }
        const QString msg = QStringLiteral("<b>地图数据文件有误，未能载入：</b><br/><br/>") +
                            lines.join(QStringLiteral("<br/>"));
        QMessageBox box(QMessageBox::Critical, QStringLiteral("地图载入失败"), msg, QMessageBox::Ok, this);
        box.setTextFormat(Qt::RichText);
        box.exec();

        dataStatusLabel_->setProperty("role", "errorBadge");
        dataStatusLabel_->style()->unpolish(dataStatusLabel_);
        dataStatusLabel_->style()->polish(dataStatusLabel_);
        dataStatusLabel_->setText(loaded_ ? QStringLiteral("● 重载失败，仍用旧图") : QStringLiteral("● 地图未载入"));
        if (!loaded_) {
            dataSummaryLabel_->setText(QStringLiteral("未载入"));
            map_->setCampus(nullptr, mapImage_);
            updateSearchActionState();
        }
        statusBar()->showMessage(QStringLiteral("载入失败：%1").arg(path), 6000);
        return;
    }

    data_ = result.data;
    graph_.build(data_);
    loaded_    = true;
    dataPath_  = path;

    dataStatusLabel_->setProperty("role", "loadedBadge");
    dataStatusLabel_->style()->unpolish(dataStatusLabel_);
    dataStatusLabel_->style()->polish(dataStatusLabel_);
    dataStatusLabel_->setText(QStringLiteral("● 地图已载入"));
    dataSummaryLabel_->setText(QStringLiteral("%1 个地点 · %2 条道路 · 仅 19 号学生公寓")
                                   .arg(static_cast<int>(data_.places.size()))
                                   .arg(static_cast<int>(data_.roads.size())));
    setWindowTitle(QStringLiteral("%1 · 石大校园导航").arg(toQ(data_.meta.name)));

    // 清理上一份数据的交互状态。
    // 重载地图等于“换了一整套图数据”，旧的 active 路线和途经点下标可能已经失效，
    // 必须先清空，再按新数据重建各个控件，否则可能出现越界下标或显示旧路线。
    activeKind_ = ActiveKind::None;
    activeStart_ = activeEnd_ = -1;
    activeVias_.clear();
    activeTourPoints_.clear();
    viaList_->clear();
    viaContainer_->setVisible(false);

    // 清空搜索框但屏蔽 textChanged：接着会由 refreshSearchResults 统一全量刷新一次。
    // 如果这里不屏蔽，会触发一次“空关键字查询”，然后又刷新一次，造成重复工作。
    {
        QSignalBlocker searchBlock(searchEdit_);
        searchEdit_->clear();
    }

    // 先把新图交给地图控件，再刷新各个面板；否则 refreshPlaceCombos 更新起终点时
    // 地图控件仍指向旧 Graph，会画出旧地图的起终点。
    map_->setCampus(&graph_, mapImage_);
    refreshPlaceCombos();
    refreshSearchResults();
    refreshTourList();
    refreshRoadTable();
    clearActiveDisplay(true);

    // 错误在弹窗里展示；警告只在状态栏提示条数，避免正常载入时被一堆“规模提醒”打断。
    // 若未来加入更多 warnings，可以再提供“查看详情”入口，而不是强行弹窗。
    QString warningNote;
    if (!result.warnings.empty()) {
        warningNote = QStringLiteral("（%1 条数据提醒）").arg(static_cast<int>(result.warnings.size()));
    }
    statusBar()->showMessage(QStringLiteral("地图载入成功：%1%2").arg(path, warningNote), 5000);
}

// 根据搜索框内容刷新结果列表（F2）。
// 输入：searchEdit_ 当前文本；输出：searchResults_ 列表与选中项。
// 规则：调用 Graph::search()（编号精确 + 名称/类别模糊，结果去重），
//       空关键字显示全部；默认优先选中 19 号学生公寓，否则选第一项。
// 用 QSignalBlocker 阻止 clear/addItem 过程中反复触发 currentItemChanged，最后统一调用一次刷新。
void MainWindow::refreshSearchResults() {
    if (!searchResults_ || !searchEdit_) return;

    if (!loaded_) {
        QSignalBlocker blocker(searchResults_);
        searchResults_->clear();
        placeInfoLabel_->setText(QStringLiteral("请先载入地图数据。"));
        updateSearchActionState();
        return;
    }

    const QString keyword = searchEdit_->text().trimmed();
    const std::vector<int> hits = graph_.search(keyword.toStdString());
    int selectRow = -1;

    {
        QSignalBlocker blocker(searchResults_);
        searchResults_->clear();
        for (int id : hits) {
            const int idx = graph_.indexOf(id);
            if (idx < 0) continue;
            const cn::Place& p = graph_.placeAt(idx);
            auto* item = new QListWidgetItem(dotIcon(p.category),
                                             QStringLiteral("%1  %2   ·   %3")
                                                 .arg(p.id, 2, 10, QChar('0'))
                                                 .arg(toQ(p.name), toQ(p.category)));
            item->setData(Qt::UserRole, idx);
            item->setToolTip(toQ(p.intro));
            searchResults_->addItem(item);
            if (keyword.isEmpty() && toQ(p.name) == QStringLiteral("19号学生公寓")) selectRow = searchResults_->count() - 1;
        }
        if (selectRow < 0 && searchResults_->count() > 0) selectRow = 0;
        if (selectRow >= 0) searchResults_->setCurrentRow(selectRow);
    }
    onSearchSelectionChanged();
}

// 把当前选中的查询结果渲染成简介（名称、类别、简介），并更新三个动作按钮的可用状态。
// 用富文本而不是多个 QLabel，是为了在一个小卡片内控制粗体/颜色/换行。
void MainWindow::refreshPlaceInfo() {
    if (!placeInfoLabel_ || !searchResults_) return;
    QListWidgetItem* item = searchResults_->currentItem();
    if (!item || !loaded_) {
        placeInfoLabel_->setText(QStringLiteral("未找到匹配地点。可以尝试输入编号（如 19）、名称（如 图书馆）或类别（如 食堂）。"));
        updateSearchActionState();
        return;
    }
    const int idx = item->data(Qt::UserRole).toInt();
    if (idx < 0 || idx >= graph_.vertexCount()) {
        placeInfoLabel_->setText(QStringLiteral("地点数据不可用。"));
        updateSearchActionState();
        return;
    }
    const cn::Place& p = graph_.placeAt(idx);
    placeInfoLabel_->setText(
        QStringLiteral("<b style='color:#14243D;font-size:14px;'>%1</b>"
                       "&nbsp;&nbsp;<span style='color:#2563EB;font-weight:600;'>%2</span>"
                       "<br/><span style='color:#65768E;'>%3</span>")
            .arg(htmlEscape(toQ(p.name)), htmlEscape(toQ(p.category)), htmlEscape(toQ(p.intro))));
    updateSearchActionState();
}

// 只有“地图已载入 + 列表有选中项”时，“设为起点/终点/加途经”按钮才可用。
// 放在这里统一判断，避免三个按钮各自写一遍条件导致状态不一致。
void MainWindow::updateSearchActionState() {
    const bool has = loaded_ && searchResults_ && searchResults_->currentItem() != nullptr;
    if (searchStartButton_) searchStartButton_->setEnabled(has);
    if (searchEndButton_) searchEndButton_->setEnabled(has);
    if (searchViaButton_) searchViaButton_->setEnabled(has);
}

// 重建“途经”下拉框：第 0 项是占位提示，data=-1；后续项对应每个地点下标。
// 每次重载地图后调用，确保下拉项和当前 Graph 的地点集合一致。
void MainWindow::refreshViaCombo() {
    if (!viaCombo_) return;
    QSignalBlocker blocker(viaCombo_);
    viaCombo_->clear();
    viaCombo_->addItem(QStringLiteral("添加途经点…"), -1);
    for (int i = 0; i < graph_.vertexCount(); ++i) {
        const cn::Place& p = graph_.placeAt(i);
        viaCombo_->addItem(QStringLiteral("%1  %2").arg(p.id).arg(toQ(p.name)), i);
    }
    viaCombo_->setCurrentIndex(0);
}

// 重建起点/终点/策略三个下拉框并设置默认值。
// 默认：起点 19号学生公寓、终点 图书馆、策略 最短距离；找不到地点时回退到第 0/1 项。
// 整个重建过程用 QSignalBlocker 包住：否则 clear() 会逐项触发 currentIndexChanged，
// 造成“起点被清空→清空旧路线→又设置回默认值”的一连串副作用和闪烁。
void MainWindow::refreshPlaceCombos() {
    if (!startCombo_ || !endCombo_ || !strategyCombo_) return;

    QSignalBlocker b1(startCombo_);
    QSignalBlocker b2(endCombo_);
    QSignalBlocker b3(strategyCombo_);

    startCombo_->clear();
    endCombo_->clear();
    for (int i = 0; i < graph_.vertexCount(); ++i) {
        const cn::Place& p = graph_.placeAt(i);
        const QString    name = QStringLiteral("%1  %2").arg(p.id).arg(toQ(p.name));
        startCombo_->addItem(name, i);
        endCombo_->addItem(name, i);
    }

    strategyCombo_->clear();
    strategyCombo_->addItem(QStringLiteral("最短距离（Dijkstra）"), static_cast<int>(cn::WeightMode::Distance));
    strategyCombo_->addItem(QStringLiteral("最少通行时间（可骑行）"), static_cast<int>(cn::WeightMode::MinTime));
    strategyCombo_->addItem(QStringLiteral("最少步行时间（仅步行）"), static_cast<int>(cn::WeightMode::WalkTime));

    int s = placeIndexByName(QStringLiteral("19号学生公寓"));
    int t = placeIndexByName(QStringLiteral("图书馆"));
    if (s < 0 && graph_.vertexCount() > 0) s = 0;
    if (t < 0 && graph_.vertexCount() > 1) t = 1;
    if (s >= 0) startCombo_->setCurrentIndex(s);
    if (t >= 0) endCombo_->setCurrentIndex(t);
    strategyCombo_->setCurrentIndex(0);

    refreshViaCombo();
    updateMapEndpoints();
}

// 显示“输入顺序”：tourOrder_ 是按勾选先后保存的顶点下标，不是按列表顺序。
void MainWindow::updateTourOrderLabel() {
    if (!tourOrderLabel_) return;
    if (tourOrder_.isEmpty()) {
        tourOrderLabel_->setText(QStringLiteral("尚未选择地点（至少勾选 4 个）"));
        return;
    }
    QStringList names;
    for (int idx : tourOrder_) names << placeName(idx);
    tourOrderLabel_->setText(QStringLiteral("输入顺序：") + names.join(QStringLiteral(" → ")));
}

// 重建游览地点列表并勾选默认的 6 个示例点。
// 输入：graph_ 的地点表；输出：tourList_ 的复选框状态与 tourOrder_。
// 为避免 setCheckState() 触发 itemChanged 造成重复插入，整个重建过程同时用
// QSignalBlocker 和 suppressTourSignals_ 双重保护；结束后再更新顺序标签。
void MainWindow::refreshTourList() {
    if (!tourList_) return;
    suppressTourSignals_ = true;
    {
        QSignalBlocker blocker(tourList_);
        tourList_->clear();
        tourOrder_.clear();

        for (int i = 0; i < graph_.vertexCount(); ++i) {
            const cn::Place& p = graph_.placeAt(i);
            auto* item = new QListWidgetItem(dotIcon(p.category),
                                             QStringLiteral("%1  %2   ·   %3")
                                                 .arg(p.id, 2, 10, QChar('0'))
                                                 .arg(toQ(p.name), toQ(p.category)));
            item->setData(Qt::UserRole, i);
            item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
            item->setCheckState(Qt::Unchecked);
            tourList_->addItem(item);
        }

        // 默认勾选一条 6 个地点的示例路线；勾选顺序即输入顺序。
        const QStringList defaults = {
            QStringLiteral("19号学生公寓"), QStringLiteral("图书馆"), QStringLiteral("南教楼"),
            QStringLiteral("玉兰苑"), QStringLiteral("新图书馆"), QStringLiteral("小黄山")};
        for (const QString& name : defaults) {
            const int idx = placeIndexByName(name);
            if (idx < 0 || idx >= tourList_->count()) continue;
            QListWidgetItem* item = tourList_->item(idx);
            if (!item || item->checkState() == Qt::Checked) continue;
            item->setCheckState(Qt::Checked);
            tourOrder_.append(idx);
        }
    }
    suppressTourSignals_ = false;
    updateTourOrderLabel();
    tourResult_->setHtml(initialTourHtml());
}

// 重建动态路况表（G4）。
// 输入：selectRoadId 为希望保持选中的道路下标（-1 表示保持原选中/默认选第一行）。
// 输出：55 行道路、状态、步行时间、封路标记全部刷新。
// 列说明：道路（短名，防窄列截断）、距离 m、步行 s、骑行可/禁、状态畅通/封路；
// 手动改过步行时间的单元格变橙色并加 *，tooltip 显示原始值。
// 注意：这里读取的是 graph_（带封路/改时状态），不是 data_；避免把运行时状态和文件数据混淆。
void MainWindow::refreshRoadTable(int selectRoadId) {
    if (!roadTable_) return;
    int keepRow = selectRoadId;
    if (keepRow < 0) keepRow = roadTable_->currentRow();

    QSignalBlocker blocker(roadTable_);
    const std::vector<cn::Road>& roads = graph_.roads();
    roadTable_->clearContents();
    roadTable_->setRowCount(static_cast<int>(roads.size()));
    for (int i = 0; i < static_cast<int>(roads.size()); ++i) {
        const cn::Road& rd = roads[static_cast<std::size_t>(i)];
        const int a = graph_.indexOf(rd.u);
        const int b = graph_.indexOf(rd.v);
        const QString aName = (a >= 0) ? toQ(graph_.placeAt(a).name) : QStringLiteral("?");
        const QString bName = (b >= 0) ? toQ(graph_.placeAt(b).name) : QStringLiteral("?");
        const bool blocked = graph_.isRoadBlocked(i);
        const double originalTime = data_.roads.empty() ? rd.walkTime
                                                        : data_.roads[static_cast<std::size_t>(i)].walkTime;
        const bool timeModified = !data_.roads.empty() && std::fabs(originalTime - rd.walkTime) > 0.5;

        // 第一列用“短名 — 短名”：例如 “19号公寓 — 综合实验”。
        // 第一列可伸缩，完整名称、距离、步行时间、骑行标记都在 tooltip 中。
        auto* nameItem = new QTableWidgetItem(
            QStringLiteral("%1 — %2").arg(shortRoadPlaceName(aName), shortRoadPlaceName(bName)));
        nameItem->setData(Qt::UserRole, aName + QStringLiteral("|") + bName);
        nameItem->setTextAlignment(Qt::AlignVCenter | Qt::AlignLeft);
        nameItem->setToolTip(QStringLiteral("道路 #%1：%2 — %3\n%4 / 步行 %5 / %6")
                                 .arg(i)
                                 .arg(aName, bName, toQ(cn::fmtDistance(rd.distance)),
                                      toQ(cn::fmtDuration(rd.walkTime)), flagText(rd.canBike)));

        // 数值列用 m/s 紧凑显示，宽度足够且不会因为“2 分 26 秒”这种长中文串换行。
        // 鼠标悬停可看到完整中文格式，兼顾紧凑性和可读性。
        auto* distItem = new QTableWidgetItem(QStringLiteral("%1m").arg(rd.distance, 0, 'f', 0));
        distItem->setTextAlignment(Qt::AlignCenter);
        distItem->setToolTip(toQ(cn::fmtDistance(rd.distance)));

        QString walkText = QStringLiteral("%1s").arg(rd.walkTime, 0, 'f', 0);
        if (timeModified) walkText += QStringLiteral("*");
        auto* walkItem = new QTableWidgetItem(walkText);
        walkItem->setTextAlignment(Qt::AlignCenter);
        walkItem->setToolTip(toQ(cn::fmtDuration(rd.walkTime)));
        if (timeModified) {
            walkItem->setForeground(QColor("#C27400"));
            walkItem->setToolTip(QStringLiteral("原始步行时间：%1（当前为手动修改值）")
                                     .arg(toQ(cn::fmtDuration(originalTime))));
        }

        // “禁骑”是“仅步行”的短写，避免 48 像素列内被截断；tooltip 给出完整解释。
        auto* bikeItem = new QTableWidgetItem(rd.canBike ? QStringLiteral("可骑") : QStringLiteral("禁骑"));
        bikeItem->setTextAlignment(Qt::AlignCenter);
        bikeItem->setToolTip(rd.canBike ? QStringLiteral("允许自行车通行") : QStringLiteral("仅允许步行"));
        auto* statusItem = new QTableWidgetItem(blocked ? QStringLiteral("封路") : QStringLiteral("畅通"));
        statusItem->setTextAlignment(Qt::AlignCenter);
        statusItem->setForeground(blocked ? QColor("#DC2626") : QColor("#059669"));

        for (QTableWidgetItem* item : {nameItem, distItem, walkItem, bikeItem, statusItem}) {
            item->setFlags(item->flags() & ~Qt::ItemIsEditable);
            if (blocked) item->setBackground(QColor("#FFF5F5"));
        }
        roadTable_->setItem(i, 0, nameItem);
        roadTable_->setItem(i, 1, distItem);
        roadTable_->setItem(i, 2, walkItem);
        roadTable_->setItem(i, 3, bikeItem);
        roadTable_->setItem(i, 4, statusItem);
        roadTable_->setRowHeight(i, 30);
    }

    // 保持选行：用户在修改某条路时，刷新表格后仍然选中同一条，避免连续操作时跳回第一行。
    if (keepRow >= 0 && keepRow < roadTable_->rowCount()) {
        roadTable_->selectRow(keepRow);
        roadTable_->scrollToItem(roadTable_->item(keepRow, 0));
    } else if (!roads.empty()) {
        roadTable_->selectRow(0);
    }
    updateRoadActionState();
}

// 根据当前选中行更新三个路况按钮：
//   - 无选中/未载入：禁用“封闭/修改”；
//   - 选中一条已封路道路：按钮文本变为“开通道路”；
//   - “恢复初始”只在确实存在封路或改时的情况下启用。
void MainWindow::updateRoadActionState() {
    if (!toggleRoadButton_ || !roadTable_) return;
    const int row = roadTable_->currentRow();
    const bool valid = loaded_ && row >= 0;
    toggleRoadButton_->setEnabled(valid);
    editRoadTimeButton_->setEnabled(valid);
    if (valid) {
        const bool blocked = graph_.isRoadBlocked(row);
        toggleRoadButton_->setText(blocked ? QStringLiteral("开通道路") : QStringLiteral("封闭道路"));
        toggleRoadButton_->setToolTip(blocked ? QStringLiteral("恢复这条道路的通行") : QStringLiteral("封闭这条道路"));
    } else {
        toggleRoadButton_->setText(QStringLiteral("封闭道路"));
    }

    bool changed = false;
    if (loaded_) {
        const std::vector<cn::Road>& roads = graph_.roads();
        for (int i = 0; i < static_cast<int>(roads.size()) && !changed; ++i) {
            if (graph_.isRoadBlocked(i)) changed = true;
            if (!data_.roads.empty() &&
                std::fabs(roads[static_cast<std::size_t>(i)].walkTime -
                          data_.roads[static_cast<std::size_t>(i)].walkTime) > 0.5) {
                changed = true;
            }
        }
    }
    resetRoadsButton_->setEnabled(changed);
}

// 把起点/终点下拉框的当前选择同步到地图控件（即使还没生成路线也显示起终点环）。
void MainWindow::updateMapEndpoints() {
    if (!map_) return;
    map_->setEndpoints(loaded_ ? currentStartIndex() : -1, loaded_ ? currentEndIndex() : -1);
}

// ============================================================================
// 数据访问/展示辅助
// ============================================================================

// 按精确名称找顶点下标；内部用 findByName（名称/类别模糊）再过滤精确相等。
// 之所以不直接遍历名字，是为了复用 Graph 的大小写/编号无关匹配规则；
// 返回值 -1 表示没有完全同名的地点（模糊命中的不算）。
int MainWindow::placeIndexByName(const QString& name) const {
    if (name.isEmpty()) return -1;
    const std::vector<int> hits = graph_.findByName(name.toStdString());
    for (int id : hits) {
        const int idx = graph_.indexOf(id);
        if (idx >= 0 && toQ(graph_.placeAt(idx).name) == name) return idx;
    }
    return -1;
}

// 以下五个 getter 把“下拉框/列表控件状态”转成核心层使用的下标/枚举。
// 界面不要直接用 currentIndex 当下标（下拉框默认从 0 开始，但为了容错统一取 currentData），
// 这样以后下拉框增删项时也不会错位。
int MainWindow::currentStartIndex() const {
    if (!startCombo_ || startCombo_->count() == 0) return -1;
    return startCombo_->currentData().toInt();
}

int MainWindow::currentEndIndex() const {
    if (!endCombo_ || endCombo_->count() == 0) return -1;
    return endCombo_->currentData().toInt();
}

// 返回策略下拉框的当前索引（0/1/2），仅用于需要按索引操作的场景。
int MainWindow::currentModeIndex() const {
    if (!strategyCombo_ || strategyCombo_->count() == 0) return 0;
    return strategyCombo_->currentIndex();
}

// 将策略下拉框的 item data 转成 WeightMode；未知值回退为最短距离。
cn::WeightMode MainWindow::currentMode() const {
    if (!strategyCombo_) return cn::WeightMode::Distance;
    switch (strategyCombo_->currentData().toInt()) {
    case static_cast<int>(cn::WeightMode::MinTime):  return cn::WeightMode::MinTime;
    case static_cast<int>(cn::WeightMode::WalkTime): return cn::WeightMode::WalkTime;
    default:                                         return cn::WeightMode::Distance;
    }
}

// 策略的界面显示名称（复用核心层的 weightModeName，防止两处中文叫法不一致）。
QString MainWindow::modeDisplayName(cn::WeightMode mode) const { return toQ(cn::weightModeName(mode)); }

// 安全获取地点名称；越界时返回 "?"，避免界面在坏数据下崩溃。
QString MainWindow::placeName(int index) const {
    if (index < 0 || index >= graph_.vertexCount()) return QStringLiteral("?");
    return toQ(graph_.placeAt(index).name);
}

// 把途经点列表中的每一项转成顶点下标；忽略已经不在当前图中的旧项。
std::vector<int> MainWindow::currentViaIndices() const {
    std::vector<int> out;
    if (!viaList_) return out;
    for (int i = 0; i < viaList_->count(); ++i) {
        if (QListWidgetItem* item = viaList_->item(i)) {
            const int idx = item->data(Qt::UserRole).toInt();
            if (idx >= 0 && idx < graph_.vertexCount()) out.push_back(idx);
        }
    }
    return out;
}

// 路线页初始占位内容（尚未导航时显示）。
QString MainWindow::initialRouteHtml() const {
    return QStringLiteral(
        "<div align='center' style='color:#72839A; line-height:150%;'>"
        "<span style='font-size:28px; color:#A8B8CF;'>◎</span><br/>"
        "<b style='color:#22395C; font-size:14px;'>准备出发</b><br/>"
        "在左侧选择起点和终点，再点击“开始导航”。<br/>"
        "也可以单击地图上的地点进行操作。</div>");
}

// 游览页初始占位内容。
QString MainWindow::initialTourHtml() const {
    return QStringLiteral(
        "<div style='color:#70839C; line-height:150%;'>"
        "<b style='color:#22395C;'>还没有规划游览路线</b><br/>"
        "勾选至少 4 个地点，点击“生成游览路线”。<br/>"
        "系统会对比按输入顺序、贪心 + 2-opt 与穷举最优。</div>");
}

// ============================================================================
// 路径展示
// ============================================================================

// 生成一行分段路线的自定义控件：
//   左边是圆形序号（01/02…），右边第一行“起点 → 终点”，第二行“距离 / 步行时间 / 骑行”。
// 行的宽度随列表变化，无需在代码里计算像素；is 选择 QFrame 是因为便于用 QSS 控制底边线。
QWidget* MainWindow::makeStepRow(int step, int fromIndex, int toIndex, const cn::Road& road) {
    auto* row = new QFrame;
    row->setProperty("role", "stepRow");
    row->setMinimumHeight(60);
    auto* layout = new QHBoxLayout(row);
    layout->setContentsMargins(4, 8, 4, 8);
    layout->setSpacing(10);

    auto* number = new QLabel(QStringLiteral("%1").arg(step, 2, 10, QChar('0')), row);
    number->setProperty("role", "stepIndex");
    number->setAlignment(Qt::AlignCenter);
    number->setFixedSize(28, 28);
    layout->addWidget(number);

    auto* texts = new QVBoxLayout();
    texts->setContentsMargins(0, 0, 0, 0);
    texts->setSpacing(2);

    auto* title = new QLabel(QStringLiteral("<b>%1</b> <span style='color:#94A3B8'>→</span> <b>%2</b>")
                                 .arg(htmlEscape(placeName(fromIndex)), htmlEscape(placeName(toIndex))),
                             row);
    title->setProperty("role", "stepTitle");
    title->setTextFormat(Qt::RichText);
    texts->addWidget(title);

    const QString detail = QStringLiteral("%1  ·  步行 %2  ·  %3")
                               .arg(toQ(cn::fmtDistance(road.distance)),
                                    toQ(cn::fmtDuration(road.walkTime)), flagText(road.canBike));
    auto* detailLabel = new QLabel(detail, row);
    detailLabel->setProperty("role", "stepDetail");
    texts->addWidget(detailLabel);
    layout->addLayout(texts, 1);
    return row;
}

// 按当前 active 上下文计算并展示一条点到点（可含途经点）路线。
// 输入：activeStart_/activeEnd_/activeVias_/activeMode_；输出：地图高亮、路线摘要、分段列表。
// 不使用起点/终点下拉框的实时值，而是用保存的 active 值，保证“路况变化触发自动重算”
// 时即使界面控件还没刷新，重算的仍是用户上一次点击导航时的起终点组合。
void MainWindow::showPointRoute() {
    if (!loaded_ || activeStart_ < 0 || activeEnd_ < 0) return;

    // 构造完整停靠序列：起点、若干途经点、终点。
    // 没有途经点时直接调 dijkstra（省去 viaWaypoints 的循环和统计累加）；
    // 有途经点时调 viaWaypoints（每段仍是最短路，拼接后得到完整 PathResult）。
    std::vector<int> stops;
    stops.push_back(activeStart_);
    for (int v : activeVias_) stops.push_back(v);
    stops.push_back(activeEnd_);

    const cn::PathResult r = activeVias_.empty() ? cn::dijkstra(graph_, activeStart_, activeEnd_, activeMode_)
                                                 : cn::viaWaypoints(graph_, stops, activeMode_);

    // 先设置起终点与途经点外圈：即使随后发现不可达，地图上仍能看到“想从哪到哪”。
    map_->setEndpoints(activeStart_, activeEnd_);
    QSet<int> stopSet;
    for (int v : activeVias_) stopSet.insert(v);
    map_->setStopMarkers(stopSet);

    const QString startName = placeName(activeStart_);
    const QString endName   = placeName(activeEnd_);
    const QString modeName  = modeDisplayName(activeMode_);

    if (!r.reachable) {
        // 不可达只清路径，不动起终点标记；Dijkstra/Floyd 均返回不可达时不会构造假路径。
        map_->clearRoute();
        showRouteUnreachable(startName, endName, activeMode_, QStringLiteral("当前路况下没有可行路径"));
        return;
    }

    map_->showRoute(r);

    // 路径高亮之外，还要给出“总距离、实际步行时间、策略目标值”三项。
    // 注意在 MinTime 策略下，r.total 是骑行折算后的通行时间而不是步行时间；
    // 因此这里分别累加 road.distance 与 road.walkTime，以免把三个概念混在一起。
    double totalDistance = 0.0;
    double totalWalkTime = 0.0;
    for (int rid : r.roadIds) {
        if (rid < 0 || rid >= static_cast<int>(graph_.roads().size())) continue;
        totalDistance += graph_.roads()[static_cast<std::size_t>(rid)].distance;
        totalWalkTime += graph_.roads()[static_cast<std::size_t>(rid)].walkTime;
    }

    routeTitleLabel_->setText(QStringLiteral("%1  →  %2").arg(startName, endName));
    QString meta = QStringLiteral("策略：%1").arg(modeName);
    if (!activeVias_.empty()) {
        meta += QStringLiteral(" · 途经 %1 个地点").arg(static_cast<int>(activeVias_.size()));
    }
    meta += QStringLiteral(" · %1 个节点 · 松弛 %2 次 · %3 ms")
                .arg(static_cast<int>(r.nodes.size()))
                .arg(r.stats.relaxations)
                .arg(r.stats.ms, 0, 'f', 3);
    routeMetaLabel_->setText(meta);

    // 两个指标卡的第二条说明文字随策略变化：
    //   最短距离 → 步行用时；最少通行时间 → 策略目标；最少步行时间 → 策略目标。
    // 这样用户可以看到“总距离”和“本次策略优化的对象”是两件不同的事。
    routeDistanceValue_->setText(toQ(cn::fmtDistance(totalDistance)));
    routeDistanceCaption_->setText(QStringLiteral("全程距离"));
    if (activeMode_ == cn::WeightMode::Distance) {
        routeTimeValue_->setText(toQ(cn::fmtDuration(totalWalkTime)));
        routeTimeCaption_->setText(QStringLiteral("步行用时"));
    } else if (activeMode_ == cn::WeightMode::MinTime) {
        routeTimeValue_->setText(toQ(cn::fmtDuration(r.total)));
        routeTimeCaption_->setText(QStringLiteral("最少通行时间"));
    } else {
        routeTimeValue_->setText(toQ(cn::fmtDuration(r.total)));
        routeTimeCaption_->setText(QStringLiteral("最少步行时间"));
    }

    // 逐段构造“序号 + 起终点 + 距离/步行/骑行”的行；用带自定义 widget 的 QListWidget，
    // 这样列表可以滚动而摘要区域保持固定，长路线（例如 7~8 段）不会撑破页签。
    // 注意这里用 roadIds 而不是 nodes 来编号分段：一段线路由一条道路决定，
    // 路段数应与 roadIds 长度一致；nodes 长度 = 路段数 + 1。
    routeSectionCountLabel_->setText(QStringLiteral("共 %1 段").arg(static_cast<int>(r.roadIds.size())));
    stepList_->clear();
    for (int i = 1; i < static_cast<int>(r.nodes.size()); ++i) {
        const int rid = r.roadIds[static_cast<std::size_t>(i - 1)];
        if (rid < 0 || rid >= static_cast<int>(graph_.roads().size())) continue;
        auto* item = new QListWidgetItem();
        QWidget* row = makeStepRow(i, r.nodes[static_cast<std::size_t>(i - 1)],
                                   r.nodes[static_cast<std::size_t>(i)],
                                   graph_.roads()[static_cast<std::size_t>(rid)]);
        item->setSizeHint(QSize(340, 64));
        stepList_->addItem(item);
        stepList_->setItemWidget(item, row);
    }
    stepStack_->setCurrentWidget(stepList_);
    stepList_->scrollToTop();
    statusBar()->showMessage(QStringLiteral("已生成路线：%1 个地点，%2 段。").arg(
                                 static_cast<int>(r.nodes.size()))
                                 .arg(static_cast<int>(r.roadIds.size())),
                             3500);
}

// 展示“不可达”状态：保留起终点和策略摘要，但清空分段列表，并给出红色原因与下一步提示。
// Floyd 与 Dijkstra 对不可达的判定一致，因此这里不区分是哪种算法判定的。
void MainWindow::showRouteUnreachable(const QString& startName, const QString& endName, cn::WeightMode mode,
                                      const QString& reason) {
    routeTitleLabel_->setText(QStringLiteral("%1  →  %2").arg(startName, endName));
    routeMetaLabel_->setText(QStringLiteral("策略：%1 · %2").arg(modeDisplayName(mode), reason));
    routeDistanceValue_->setText(QStringLiteral("不可达"));
    routeDistanceCaption_->setText(QStringLiteral("全程距离"));
    routeTimeValue_->setText(QStringLiteral("—"));
    if (mode == cn::WeightMode::Distance) routeTimeCaption_->setText(QStringLiteral("步行用时"));
    else if (mode == cn::WeightMode::MinTime) routeTimeCaption_->setText(QStringLiteral("最少通行时间"));
    else routeTimeCaption_->setText(QStringLiteral("最少步行时间"));
    routeSectionCountLabel_->setText(QStringLiteral("—"));
    routeEmptyLabel_->setText(
        QStringLiteral("<div align='center' style='color:#B42318; line-height:150%;'>"
                       "<b style='font-size:14px;'>当前不可达</b><br/>%1<br/>"
                       "可在“动态路况”中开通被封闭的道路，系统会自动重新规划。</div>")
            .arg(htmlEscape(reason)));
    stepList_->clear();
    stepStack_->setCurrentWidget(routeEmptyLabel_);
}

// 计算并展示游览路线（G3）。
// 输入：activeTourPoints_（按勾选顺序）；输出：地图高亮、tourResult_ 的对比 HTML。
// verbose=true 用于用户点击“生成”时（切到游览页并显示状态栏消息）；
// 路况变化触发的自动重算传 false，只更新结果不抢当前页签。
// 关键步骤：
//   1) greedyTour 得到规划顺序；
//   2) k<=9 时同时调用 optimalTour 做穷举对照；
//   3) tourLengthOfOrder 计算“按输入顺序”的总权值；
//   4) viaWaypoints 按规划顺序拼接完整路径，交给地图高亮。
// 注意这 4 步都用 Distance 模式；游览规划只比较总路程，不混用时间/自行车权重。
void MainWindow::showTourRoute(bool verbose) {
    const std::vector<int> points = activeTourPoints_;
    if (points.empty()) return;

    const cn::WeightMode mode = cn::WeightMode::Distance;
    const cn::TourResult greedy  = cn::greedyTour(graph_, points, mode);
    const cn::TourResult optimal = points.size() <= 9 ? cn::optimalTour(graph_, points, mode) : cn::TourResult();
    const double inputTotal = cn::tourLengthOfOrder(graph_, points, mode);

    // 如果封路导致某些景点之间不可达，贪心返回 kInf。此时不生成假路线，
    // 只把错误说明写进结果区，并保留景点外圈；用户开通道路后会自动重新规划。
    if (greedy.total >= cn::kInf / 2.0) {
        map_->clearRoute();
        map_->setEndpoints(points.front(), points.back());
        QSet<int> stops;
        for (int p : points) stops.insert(p);
        map_->setStopMarkers(stops);
        tourResult_->setHtml(QStringLiteral(
            "<div style='color:#B42318; line-height:150%;'><b>当前路况下无法完成游览</b><br/>"
            "部分地点之间不可达，请开通道路后重试。</div>"));
        statusBar()->showMessage(QStringLiteral("游览路线不可行：部分地点不可达。"), 5000);
        return;
    }

    const cn::PathResult path = cn::viaWaypoints(graph_, greedy.order, mode);
    map_->setEndpoints(greedy.order.front(), greedy.order.back());
    QSet<int> stops;
    for (int p : greedy.order) stops.insert(p);
    map_->setStopMarkers(stops);
    if (path.reachable) {
        map_->showRoute(path);
    } else {
        map_->clearRoute();
    }

    const double savedPct = inputTotal > 1e-9 ? (inputTotal - greedy.total) / inputTotal * 100.0 : 0.0;
    const QString inputValue = inputTotal >= cn::kInf / 2.0 ? QStringLiteral("不可达")
                                                            : toQ(cn::fmtDistance(inputTotal));
    const QString planValue  = toQ(cn::fmtDistance(greedy.total));

    QString html = QStringLiteral("<div style='color:#334155; font-size:12px;'>");
    html += QStringLiteral("<p style='margin:0 0 6px 0;'><b style='font-size:14px; color:#13213A;'>游览规划结果</b>"
                           " <span style='color:#7B8AA1;'>· %1 个地点 · 最短距离</span></p>")
                .arg(static_cast<int>(points.size()));
    html += QStringLiteral("<table width='100%' cellspacing='0' cellpadding='5'>");
    auto rowHtml = [](const QString& label, const QString& value, const QString& bg) {
        return QStringLiteral("<tr bgcolor='%1'><td style='color:#5F7088;'>%2</td>"
                              "<td align='right'><b>%3</b></td></tr>")
            .arg(bg, label, value);
    };
    html += rowHtml(QStringLiteral("按输入顺序"), inputValue, QStringLiteral("#FFFFFF"));
    html += rowHtml(QStringLiteral("贪心 + 2-opt"), planValue, QStringLiteral("#F0F6FF"));
    // k<=9 时 optimalTour 才会设置 provenOptimal=true；否则这里跳过该行，
    // 同时在下方用“地点数超过 9，已跳过穷举对照”明确说明，不假装有最优值。
    if (optimal.provenOptimal) {
        html += rowHtml(QStringLiteral("穷举最优（k≤9）"), toQ(cn::fmtDistance(optimal.total)), QStringLiteral("#FFFFFF"));
    }
    html += QStringLiteral("</table>");

    const double gapPct = optimal.provenOptimal && optimal.total > 1e-9
                              ? (greedy.total - optimal.total) / optimal.total * 100.0
                              : 0.0;
    if (savedPct > 0.05) {
        html += QStringLiteral("<p style='color:#059669; margin:6px 0 2px 0;'><b>规划后比输入顺序节省 %1%</b></p>")
                    .arg(savedPct, 0, 'f', 1);
    } else {
        html += QStringLiteral("<p style='color:#059669; margin:6px 0 2px 0;'><b>当前输入顺序已经较短</b></p>");
    }
    // 结果区用 HTML 表格呈现三种访问方式（输入顺序 / 贪心 / 最优），并给出节省百分比。
    // 这里用的是 QTextBrowser 的富文本渲染，颜色和表格是为了验收时投影也看得清。
    // 与“精确最优一致”和“高于最优 X%”两条说明二选一，避免让学生误以为贪心就是精确算法。
    if (optimal.provenOptimal) {
        if (gapPct > 0.05) {
            html += QStringLiteral("<p style='color:#B45309; margin:0 0 2px 0;'>与穷举最优的差距：%1%</p>")
                        .arg(gapPct, 0, 'f', 2);
        } else {
            html += QStringLiteral("<p style='color:#059669; margin:0 0 2px 0;'>与穷举最优一致。</p>");
        }
    } else {
        html += QStringLiteral("<p style='color:#B45309; margin:0 0 2px 0;'>地点数超过 9，已跳过穷举对照。</p>");
    }
    // 同时展示“输入顺序”和“规划顺序”：只看总数值不够，验收时需要看到访问顺序确实改变了。
    html += QStringLiteral("<p style='color:#64748B; margin:4px 0 2px 0;'>输入顺序：%1</p>")
                .arg(seqHtml(points, graph_));
    html += QStringLiteral("<p style='color:#64748B; margin:0;'>规划顺序：%1</p>")
                .arg(seqHtml(greedy.order, graph_));
    html += QStringLiteral("<p style='color:#8A99AE; margin:6px 0 0 0;'>固定首个勾选地点为起点，不要求返回起点；"
                           "k≤9 时穷举所有访问顺序作为对照。</p></div>");
    tourResult_->setHtml(html);
    if (verbose) {
        rightTabs_->setCurrentIndex(1);
        statusBar()->showMessage(QStringLiteral("已生成游览路线：%1 个地点，%2。").arg(
                                     static_cast<int>(points.size())).arg(planValue),
                                 5000);
    }
}

// 清空所有“正在展示”的上下文与视觉元素。
// resetTourText=false 时不动游览结果文本（例如只修改路线输入时，保留游览页旧文本方便截图对比）。
// 调用后 activeKind_=None，后续路况变化不会再触发自动重算，直到用户重新导航/生成。
void MainWindow::clearActiveDisplay(bool resetTourText) {
    activeKind_ = ActiveKind::None;
    activeStart_ = activeEnd_ = -1;
    activeVias_.clear();
    activeTourPoints_.clear();

    if (map_) {
        map_->clearRoute();
        map_->setStopMarkers(QSet<int>());
        updateMapEndpoints();
    }

    if (routeTitleLabel_) {
        routeTitleLabel_->setText(QStringLiteral("准备出发"));
        routeMetaLabel_->setText(QStringLiteral("从 %1 出发，选择目的地后点击“开始导航”。")
                                     .arg(placeName(currentStartIndex())));
        routeDistanceValue_->setText(QStringLiteral("—"));
        routeDistanceCaption_->setText(QStringLiteral("全程距离"));
        routeTimeValue_->setText(QStringLiteral("—"));
        routeTimeCaption_->setText(QStringLiteral("步行用时"));
        routeSectionCountLabel_->setText(QStringLiteral("未开始"));
        routeEmptyLabel_->setText(initialRouteHtml());
        stepList_->clear();
        stepStack_->setCurrentWidget(routeEmptyLabel_);
    }
    if (resetTourText && tourResult_) tourResult_->setHtml(initialTourHtml());
}

// 路况变化后根据 activeKind_ 自动重算：
//   PointToPoint → 重新执行 showPointRoute()；
//   Tour         → 按当前勾选顺序重新生成游览路线。
// 调用前由 applyRoadChange() 判断了“确实存在活动路线且用户开启了自动重规划”。
void MainWindow::recomputeAfterRoadChange() {
    if (activeKind_ == ActiveKind::PointToPoint) {
        showPointRoute();
        statusBar()->showMessage(QStringLiteral("路况已变化，已按新路况重新规划当前路线。"), 5000);
    } else if (activeKind_ == ActiveKind::Tour) {
        showTourRoute(false);
        statusBar()->showMessage(QStringLiteral("路况已变化，已重新计算游览路线。"), 5000);
    }
}

// ============================================================================
// 用户交互
// ============================================================================

// “开始导航”按钮（F3/G2）。
// 校验：地图已载入、起终点有效、起终点不同、途经点不与起终点重合；
// 然后把当前输入固化为 active 上下文并调用 showPointRoute()。
// 只要输入有一项不合法就弹出提示且不改变旧路线，满足“非法输入不崩溃并重新提示”的要求。
void MainWindow::onNavigate() {
    if (!loaded_ || startCombo_->count() == 0) {
        QMessageBox::information(this, QStringLiteral("提示"), QStringLiteral("请先载入地图数据。"));
        return;
    }
    const int s = currentStartIndex();
    const int t = currentEndIndex();
    if (s < 0 || t < 0) {
        QMessageBox::warning(this, QStringLiteral("无法导航"), QStringLiteral("请选择合法的起点和终点。"));
        return;
    }
    if (s == t) {
        QMessageBox::information(this, QStringLiteral("提示"),
                                 QStringLiteral("起点与终点相同，无需导航。请选择不同的终点。"));
        return;
    }
    const std::vector<int> vias = currentViaIndices();
    for (int v : vias) {
        if (v == s || v == t) {
            QMessageBox::warning(this, QStringLiteral("途经点无效"),
                                 QStringLiteral("途经点不能与起点或终点相同，请调整后再导航。"));
            return;
        }
    }

    activeKind_ = ActiveKind::PointToPoint;
    activeStart_ = s;
    activeEnd_ = t;
    activeVias_ = vias;
    activeMode_ = currentMode();
    showPointRoute();
    rightTabs_->setCurrentIndex(0);
}

// “＋”按钮：把途经下拉框当前选择加入 viaList_。
// 添加后重置下拉框到占位项，避免用户连续点击同一个地点造成“重复提示”。
void MainWindow::onAddVia() {
    if (!loaded_) return;
    const int idx = viaCombo_->currentData().toInt();
    if (idx < 0) {
        statusBar()->showMessage(QStringLiteral("请先在“途经”下拉框中选择一个地点。"), 3000);
        return;
    }
    if (!addViaIndex(idx, false)) return;
    if (activeKind_ != ActiveKind::None) clearActiveDisplay(false);
    viaCombo_->setCurrentIndex(0);
    statusBar()->showMessage(QStringLiteral("已添加途经点：%1").arg(placeName(idx)), 3000);
}

// 添加一个途经点的核心逻辑（按钮、搜索结果、地图菜单、演示接口共用）。
// 输入：地点下标；silent 为 true 时不弹对话框（自动演示用）。
// 校验：不能在当前起点/终点、不能已在列表中；返回是否真的加入成功。
bool MainWindow::addViaIndex(int index, bool silent) {
    if (!loaded_ || index < 0 || index >= graph_.vertexCount()) return false;
    if (index == currentStartIndex() || index == currentEndIndex()) {
        if (!silent) {
            QMessageBox::information(this, QStringLiteral("途经点无效"),
                                     QStringLiteral("途经点不能与起点或终点相同。"));
        }
        return false;
    }
    for (int i = 0; i < viaList_->count(); ++i) {
        if (viaList_->item(i)->data(Qt::UserRole).toInt() == index) {
            if (!silent) {
                QMessageBox::information(this, QStringLiteral("途经点重复"),
                                         QStringLiteral("该地点已经在途经点列表中。"));
            }
            return false;
        }
    }

    const cn::Place& p = graph_.placeAt(index);
    auto* item = new QListWidgetItem(dotIcon(p.category), toQ(p.name));
    item->setData(Qt::UserRole, index);
    item->setToolTip(QStringLiteral("双击可移除该途经点"));
    viaList_->addItem(item);
    viaList_->scrollToBottom();
    viaContainer_->setVisible(true);
    return true;
}

// “清空”按钮：删除全部途经点；如果当前有一条正在展示的点到点路线，同时清除它。
void MainWindow::onClearVia() {
    if (!viaList_) return;
    if (viaList_->count() == 0) return;
    viaList_->clear();
    viaContainer_->setVisible(false);
    viaCombo_->setCurrentIndex(0);
    if (activeKind_ != ActiveKind::None) clearActiveDisplay(false);
    statusBar()->showMessage(QStringLiteral("已清空途经点。"), 3000);
}

// 交换起点与终点。用 QSignalBlocker 抑制两个下拉框的事件，交换完成后再统一通知一次，
// 避免“先清一次路线、再清一次路线”的重复状态变化。
void MainWindow::onSwapEndpoints() {
    if (!loaded_) return;
    const int s = startCombo_->currentIndex();
    const int t = endCombo_->currentIndex();
    {
        QSignalBlocker b1(startCombo_);
        QSignalBlocker b2(endCombo_);
        startCombo_->setCurrentIndex(t);
        endCombo_->setCurrentIndex(s);
    }
    onRouteInputChanged();
    updateMapEndpoints();
}

// 起点/终点/策略变化时调用。只要当前有正在展示的路线（点到点或游览），就清除高亮和摘要，
// 提示用户重新导航。这样地图上的路线始终和界面选择的起终点/策略一致。
void MainWindow::onRouteInputChanged() {
    if (!loaded_) return;
    if (activeKind_ != ActiveKind::None) {
        clearActiveDisplay(true);
        statusBar()->showMessage(QStringLiteral("起点、终点或策略已改变，请重新点击“开始导航”。"), 3500);
    }
}

// 搜索结果列表的选中项变化时，只负责刷新简介区（真正改起终点由下方按钮触发）。
void MainWindow::onSearchSelectionChanged() {
    refreshPlaceInfo();
}

// “设为起点”：把搜索结果选中项写到起点下拉框。
// 不直接调用算法；下拉框的 currentIndexChanged 会负责清理旧路线并同步地图起终点。
void MainWindow::onSetStartFromSearch() {
    if (!loaded_ || !searchResults_->currentItem()) return;
    const int idx = searchResults_->currentItem()->data(Qt::UserRole).toInt();
    if (idx < 0) return;
    startCombo_->setCurrentIndex(idx);
    statusBar()->showMessage(QStringLiteral("起点已设为：%1").arg(placeName(idx)), 3000);
}

// “设为终点”：与 onSetStartFromSearch 对称。
void MainWindow::onSetEndFromSearch() {
    if (!loaded_ || !searchResults_->currentItem()) return;
    const int idx = searchResults_->currentItem()->data(Qt::UserRole).toInt();
    if (idx < 0) return;
    endCombo_->setCurrentIndex(idx);
    statusBar()->showMessage(QStringLiteral("终点已设为：%1").arg(placeName(idx)), 3000);
}

// “加为途经”：把搜索结果选中项加入途经列表；成功后清掉旧路线。
void MainWindow::onSetViaFromSearch() {
    if (!loaded_ || !searchResults_->currentItem()) return;
    const int idx = searchResults_->currentItem()->data(Qt::UserRole).toInt();
    if (idx < 0) return;
    if (addViaIndex(idx, false)) {
        if (activeKind_ != ActiveKind::None) clearActiveDisplay(false);
        statusBar()->showMessage(QStringLiteral("已添加途经点：%1").arg(placeName(idx)), 3000);
    }
}

// 地图节点单击回调：在鼠标位置弹出快捷菜单（设为起点/终点/途经、查看详情）。
// 这里复用与左侧按钮相同的 addViaIndex / 下拉框逻辑，保证两条操作路径行为完全一致。
void MainWindow::onMapPlaceClicked(int placeIndex, const QPoint& globalPos) {
    if (!loaded_ || placeIndex < 0 || placeIndex >= graph_.vertexCount()) return;
    QMenu menu(this);
    QAction* setStart = menu.addAction(QStringLiteral("设为起点"));
    QAction* setEnd   = menu.addAction(QStringLiteral("设为终点"));
    QAction* addVia   = menu.addAction(QStringLiteral("添加为途经点"));
    menu.addSeparator();
    QAction* details  = menu.addAction(QStringLiteral("查看详情"));
    QAction* chosen = menu.exec(globalPos);
    if (!chosen) return;

    if (chosen == setStart) {
        startCombo_->setCurrentIndex(placeIndex);
    } else if (chosen == setEnd) {
        endCombo_->setCurrentIndex(placeIndex);
    } else if (chosen == addVia) {
        if (addViaIndex(placeIndex, false) && activeKind_ != ActiveKind::None) {
            clearActiveDisplay(false);
        }
    } else if (chosen == details) {
        searchEdit_->setText(placeName(placeIndex));
        for (int i = 0; i < searchResults_->count(); ++i) {
            if (searchResults_->item(i)->data(Qt::UserRole).toInt() == placeIndex) {
                searchResults_->setCurrentRow(i);
                break;
            }
        }
    }
}

// “生成游览路线”按钮：检查至少 4 个地点，设置 Tour 上下文并调用 showTourRoute(true)。
// 游览页的“输入顺序”来自 tourOrder_（勾选先后），不是列表遍历顺序，这点需要向验收老师强调。
void MainWindow::onGenerateTour() {
    if (!loaded_) return;
    if (tourOrder_.size() < 4) {
        QMessageBox::information(this, QStringLiteral("至少 4 个地点"),
                                 QStringLiteral("游览路线需要至少勾选 4 个地点。"));
        return;
    }
    activeKind_ = ActiveKind::Tour;
    activeTourPoints_.assign(tourOrder_.begin(), tourOrder_.end());
    activeVias_.clear();
    activeStart_ = activeTourPoints_.front();
    activeEnd_ = activeTourPoints_.back();
    activeMode_ = cn::WeightMode::Distance;
    showTourRoute(true);
}

// 游览地点复选框变化：
//   - 勾选：按“何时被勾选”的顺序追加到 tourOrder_；
//   - 取消：从 tourOrder_ 移除；
// 然后刷新“输入顺序”标签，并清除当前地图上的旧路线（因为输入集合已经变了）。
void MainWindow::onTourItemChanged(QListWidgetItem* item) {
    if (suppressTourSignals_ || !item || !loaded_) return;
    const int idx = item->data(Qt::UserRole).toInt();
    if (idx < 0 || idx >= graph_.vertexCount()) return;

    if (item->checkState() == Qt::Checked) {
        if (!tourOrder_.contains(idx)) tourOrder_.append(idx);
    } else {
        tourOrder_.removeAll(idx);
    }
    updateTourOrderLabel();
    if (activeKind_ != ActiveKind::None) clearActiveDisplay(true);
}

// “封闭道路/开通道路”按钮：翻转选中道路的 blocked 标记。按钮文案在选行变化时已更新，
// 这里再以实际 blocked 状态取反，防止界面文本和状态不一致造成误操作。
void MainWindow::onToggleRoad() {
    if (!loaded_ || !roadTable_) return;
    const int row = roadTable_->currentRow();
    if (row < 0 || row >= static_cast<int>(graph_.roads().size())) return;
    const bool nowBlocked = !graph_.isRoadBlocked(row);
    graph_.setRoadBlocked(row, nowBlocked);
    applyRoadChange(row);
}

// 所有运行时路况修改的统一收尾口（G4）：
//   - 刷新地图与路况表（保留修改道路的选中行）；
//   - 没有活动路线：仅提示“已更新”；
//   - 有活动路线且关闭自动重规划：清空旧高亮并提示重新导航；
//   - 有活动路线且开启自动重规划：按 active 上下文重算。
// 封路、开通、改时间、恢复初始都走这里，保证行为一致。
void MainWindow::applyRoadChange(int roadId) {
    if (!map_) return;
    map_->update();
    refreshRoadTable(roadId);
    if (activeKind_ == ActiveKind::None) {
        statusBar()->showMessage(QStringLiteral("路况已更新。"), 3000);
        return;
    }
    if (!autoReplanCheck_->isChecked()) {
        clearActiveDisplay(true);
        statusBar()->showMessage(QStringLiteral("路况已变化；自动重规划已关闭，请重新导航。"), 6000);
        return;
    }
    recomputeAfterRoadChange();
}

// “修改时间”按钮：弹出 QInputDialog 获取新的步行秒数（1~7200），写入 Graph 并触发布局重算。
// 因为改的是 walkTime 而不是 distance，骑行时间（distance/bikeSpeed）保持不变，
// 这样能同时展示“步行时间”和“骑行折算”两种口径的独立影响。
void MainWindow::onEditRoadTime() {
    if (!loaded_ || !roadTable_) return;
    const int row = roadTable_->currentRow();
    if (row < 0 || row >= static_cast<int>(graph_.roads().size())) return;
    const cn::Road& rd = graph_.roads()[static_cast<std::size_t>(row)];
    bool ok = false;
    const double value = QInputDialog::getDouble(
        this, QStringLiteral("修改步行时间"),
        QStringLiteral("道路：%1 — %2\n新的步行时间（秒）：")
            .arg(placeName(graph_.indexOf(rd.u)), placeName(graph_.indexOf(rd.v))),
        rd.walkTime, 1.0, 7200.0, 0, &ok);
    if (!ok) return;
    if (!graph_.setRoadWalkTime(row, value)) {
        QMessageBox::warning(this, QStringLiteral("修改失败"), QStringLiteral("道路下标或时间不合法。"));
        return;
    }
    applyRoadChange(row);
}

// “恢复初始”按钮：用原始 data_ 重建工作图，清除全部封路与改时。
// 重建会重置 blocked_ 向量和所有 Edge 的 walkTime，因此不需要逐个恢复；
// 若此时有活动路线，仍按自动重规划开关决定“重算”或“清空+提示”。
void MainWindow::onResetRoads() {
    if (!loaded_) return;
    const auto answer = QMessageBox::question(
        this, QStringLiteral("恢复初始路况"),
        QStringLiteral("将清除全部封路状态，并把步行时间恢复为数据文件中的初始值。确定继续吗？"),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes) return;

    graph_.build(data_);  // 重建工作图：封路标记被清空，Edge 时间恢复为原始数据
    if (map_) map_->update();
    refreshRoadTable();
    if (activeKind_ == ActiveKind::None) {
        statusBar()->showMessage(QStringLiteral("已恢复初始路况。"), 4000);
        return;
    }
    if (!autoReplanCheck_->isChecked()) {
        clearActiveDisplay(true);
        statusBar()->showMessage(QStringLiteral("已恢复初始路况；自动重规划已关闭，请重新导航。"), 6000);
        return;
    }
    recomputeAfterRoadChange();
}

// “重新载入”按钮：重新读取当前 dataPath_，用于展示“现场改数据文件后立即生效”。
void MainWindow::onReloadClicked() {
    loadData(dataPath_);
}

// 打开 Floyd 全源表（F4）。模态执行，打开期间不能修改主窗口路况，保证矩阵与图一致。
void MainWindow::onOpenAllPairs() {
    if (!loaded_) {
        QMessageBox::information(this, QStringLiteral("提示"), QStringLiteral("请先载入地图数据。"));
        return;
    }
    // 模态对话框：矩阵基于当前图计算，关闭前不会受到路况修改的影响（避免显示过期结果）。
    AllPairsDialog dialog(graph_, this);
    dialog.exec();
}

// ============================================================================
// 供演示/截图使用的公开接口
// ============================================================================

// 公开演示接口：按地点名称触发一次完整导航（供命令行 --from/--to/--via 和截图使用）。
// 它与用户点击“开始导航”的行为等价：先阻塞下拉框事件设置输入，再调用 onNavigate()。
// 这样截图/演示逻辑不绕过真正的业务校验（例如起点==终点仍会被拒绝），便于回归测试。
void MainWindow::navigateByNames(const QString& from, const QString& to, cn::WeightMode mode,
                                 const QStringList& viaNames) {
    if (!loaded_) return;
    const int s = placeIndexByName(from);
    const int t = placeIndexByName(to);
    if (s < 0 || t < 0) return;

    clearActiveDisplay(true);
    {
        QSignalBlocker b1(startCombo_);
        QSignalBlocker b2(endCombo_);
        QSignalBlocker b3(strategyCombo_);
        startCombo_->setCurrentIndex(s);
        endCombo_->setCurrentIndex(t);
        const int modeRow = strategyCombo_->findData(static_cast<int>(mode));
        strategyCombo_->setCurrentIndex(modeRow >= 0 ? modeRow : 0);
        viaList_->clear();
        viaContainer_->setVisible(false);
        for (const QString& name : viaNames) {
            const int idx = placeIndexByName(name);
            if (idx >= 0 && idx != s && idx != t) addViaIndex(idx, true);
        }
        viaCombo_->setCurrentIndex(0);
    }
    updateMapEndpoints();
    onNavigate();
}

// 公开演示接口：按给定顺序勾选地点并触发生成游览路线（供 --tour 和截图使用）。
// 与用户手动勾选的区别只在于这里一次性设置 chooser 状态；真正计算仍走 onGenerateTour()。
void MainWindow::runTourDemo(const QStringList& names) {
    if (!loaded_) return;
    std::vector<int> order;
    for (const QString& name : names) {
        const int idx = placeIndexByName(name);
        if (idx >= 0 && std::find(order.begin(), order.end(), idx) == order.end()) order.push_back(idx);
    }
    if (order.size() < 4) return;

    suppressTourSignals_ = true;
    {
        QSignalBlocker blocker(tourList_);
        for (int i = 0; i < tourList_->count(); ++i) {
            tourList_->item(i)->setCheckState(Qt::Unchecked);
        }
        tourOrder_.clear();
        for (int idx : order) {
            if (idx < tourList_->count()) {
                tourList_->item(idx)->setCheckState(Qt::Checked);
                tourOrder_.append(idx);
            }
        }
    }
    suppressTourSignals_ = false;
    updateTourOrderLabel();
    onGenerateTour();
}

// 切换右栏页签（演示接口）；越界索引忽略。
void MainWindow::setCurrentTab(int index) {
    if (rightTabs_ && index >= 0 && index < rightTabs_->count()) rightTabs_->setCurrentIndex(index);
}

// 设置搜索关键字（演示接口）；textChanged 会自动触发结果刷新。
void MainWindow::setSearchKeyword(const QString& keyword) {
    if (!searchEdit_) return;
    searchEdit_->setText(keyword);
}

// 设置自动重规划开关（演示接口）。切换本身不重算当前路线，只影响下一次路况变化。
void MainWindow::setAutoReplan(bool enabled) {
    if (autoReplanCheck_) autoReplanCheck_->setChecked(enabled);
}

// 供自动演示打开 Floyd 对话框（等价于点击右上角“全源表 · Floyd”）。
void MainWindow::showAllPairsDialog() {
    onOpenAllPairs();
}

// 公开演示接口：按两端地点名称封路/开通（供 --block 使用），内部调用 applyRoadChange()，
// 因此同样会触发自动重规划。返回 false 表示找不到这条道路。
bool MainWindow::toggleRoadByName(const QString& a, const QString& b, bool blocked) {
    if (!loaded_) return false;
    const std::vector<cn::Road>& roads = graph_.roads();
    for (int i = 0; i < static_cast<int>(roads.size()); ++i) {
        const cn::Road& rd = roads[static_cast<std::size_t>(i)];
        const QString n1 = placeName(graph_.indexOf(rd.u));
        const QString n2 = placeName(graph_.indexOf(rd.v));
        if ((n1 == a && n2 == b) || (n1 == b && n2 == a)) {
            graph_.setRoadBlocked(i, blocked);
            applyRoadChange(i);
            return true;
        }
    }
    return false;
}

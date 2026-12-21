// mainwindow.h —— 校园导航主窗口
// 界面只做“收集输入、调用核心算法、展示结果”，全部图算法都在 core 中，
// 这样核心层可以单独测试，界面层只负责交互与可视化。
#pragma once

#include <QIcon>
#include <QImage>
#include <QMainWindow>
#include <QStringList>
#include <QVector>

#include "core/algorithms.h"
#include "core/data_loader.h"
#include "core/graph.h"

class QCheckBox;
class QComboBox;
class QFrame;
class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QPoint;
class QPushButton;
class QStackedWidget;
class QTableWidget;
class QTabWidget;
class QTextBrowser;
class QVBoxLayout;

class CampusMapWidget;

// 主窗口类。
// 职责边界：
//   - 持有原始地图数据 data_ 与工作图 graph_；
//   - 组织左/中/右三栏控件及信号槽；
//   - 维护“当前展示的路线上下文” activeKind_/activeStart_/...，以便路况变化时重算；
//   - 具体算法全部调用 core；本类不做图的数学计算。
// 生命周期：构造时读数据并建界面；关闭时 Qt 自动释放子控件。
class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    // dataPath 为地图数据文件路径；即使文件不存在也正常构造，loadData 会弹错误提示。
    explicit MainWindow(const QString& dataPath, QWidget* parent = nullptr);

    // 以下公开接口只用于自动演示/截图，不改变正常按钮交互的业务逻辑。
    // navigateByNames：按地点名称设置起终点/途经点并执行导航；
    // runTourDemo：按给定顺序勾选地点并生成游览路线；
    // setCurrentTab / setSearchKeyword / setAutoReplan：设置右栏页签/搜索词/自动重规划开关；
    // toggleRoadByName：按道路两端名称封路/开通；showAllPairsDialog：打开 Floyd 表。
    void navigateByNames(const QString& from, const QString& to, cn::WeightMode mode = cn::WeightMode::Distance,
                         const QStringList& viaNames = QStringList());
    void runTourDemo(const QStringList& names);
    void setCurrentTab(int index);
    void setSearchKeyword(const QString& keyword);
    void setAutoReplan(bool enabled);
    bool toggleRoadByName(const QString& a, const QString& b, bool blocked);
    void showAllPairsDialog();

private:
    // 当前地图上正在展示的路线种类；用于路况变化时决定如何重算。
    // None = 无路线；PointToPoint = 起终点/途经点路线；Tour = 游览路线。
    enum class ActiveKind { None, PointToPoint, Tour };

    // ---------- 界面搭建 ----------
    // 这些 build* 都只负责创建控件和布局，不读数据；控件初始内容为空或占位，
    // 由 loadData() → refresh*() 按当前 graph_ 填充。
    void setupUi();
    QWidget* buildLeftPanel();
    QWidget* buildSearchCard();
    QWidget* buildRouteCard();
    QWidget* buildMapPanel();
    QWidget* buildRightPanel();
    QWidget* buildRouteTab();
    QWidget* buildTourTab();
    QWidget* buildRoadsTab();
    QWidget* makeMetricCard(QLabel*& valueLabel, QLabel*& captionLabel, const QString& caption);
    QWidget* makeStepRow(int step, int fromIndex, int toIndex, const cn::Road& road);
    QWidget* makeViaContainer();
    QIcon    dotIcon(const std::string& category, int size = 12) const;

    // ---------- 数据与刷新 ----------
    // loadData 读文件并重建全部交互状态；refresh* 系列负责把 graph_/data_ 的变化映射到控件。
    // 所有 refresh 函数都不弹错误对话框，保持“数据层负责状态、交互层负责提示”的分工。
    void loadData(const QString& path);
    void refreshSearchResults();
    void refreshPlaceInfo();
    void refreshPlaceCombos();
    void refreshViaCombo();
    void refreshTourList();
    void refreshRoadTable(int selectRoadId = -1);
    void updateMapEndpoints();
    void updateSearchActionState();
    void updateRoadActionState();
    void updateTourOrderLabel();
    int  placeIndexByName(const QString& name) const;
    int  currentStartIndex() const;
    int  currentEndIndex() const;
    int  currentModeIndex() const;
    cn::WeightMode currentMode() const;
    QString modeDisplayName(cn::WeightMode mode) const;
    QString placeName(int index) const;
    std::vector<int> currentViaIndices() const;
    QString initialRouteHtml() const;
    QString initialTourHtml() const;

    // ---------- 交互 ----------
    // on* 为按钮/信号槽；onNavigate/onGenerateTour 是两条主要的“计算并展示”入口。
    // applyRoadChange 是所有路况修改的统一收尾；它会调用 recomputeAfterRoadChange()。
    void onNavigate();
    void onAddVia();
    void onClearVia();
    void onSwapEndpoints();
    void onRouteInputChanged();
    void onSearchSelectionChanged();
    void onSetStartFromSearch();
    void onSetEndFromSearch();
    void onSetViaFromSearch();
    void onMapPlaceClicked(int placeIndex, const QPoint& globalPos);
    void onGenerateTour();
    void onTourItemChanged(QListWidgetItem* item);
    void onToggleRoad();
    void onEditRoadTime();
    void onResetRoads();
    void onReloadClicked();
    void onOpenAllPairs();
    void applyRoadChange(int roadId);

    // ---------- 路径展示 ----------
    // showPointRoute/showTourRoute 根据 active* 状态重新计算并刷新界面；
    // clearActiveDisplay 清空路线上下文；showRouteUnreachable 只负责不可达态的界面表现。
    void showPointRoute();
    void showTourRoute(bool verbose);
    void clearActiveDisplay(bool resetTourText = true);
    void showRouteUnreachable(const QString& startName, const QString& endName, cn::WeightMode mode,
                              const QString& reason);
    void recomputeAfterRoadChange();
    bool addViaIndex(int index, bool silent = false);

    // ---------- 数据成员 ----------
    // dataPath_ 是最后一次成功载入的文件路径，供“重新载入”使用。
    // data_ 与 graph_ 分离：前者是原始文件内容，后者是带运行时路况修改的工作副本。
    // 例如恢复初始路况时直接 graph_ = Graph(); graph_.build(data_)，不需要逐条回滚。
    QString       dataPath_;
    cn::CampusData data_;
    cn::Graph     graph_;
    bool          loaded_ = false;      // 是否已有一份可用地图（决定按钮是否可点）
    QImage        mapImage_;            // 由 QRC 资源加载的底图，只在构造时读一次

    // active 上下文是“路况变化后自动重算”的关键：
    // 用户点击开始导航时把起终点/途经点/策略快照到这里；用户修改输入时清空。
    // 不能直接读下拉框，否则在用户改了输入但还没点“开始导航”时，路段变化会按半成品输入重算。

    // 当前正在地图上展示的上下文，用于 G4 路况变化后的自动重规划
    ActiveKind       activeKind_ = ActiveKind::None;
    int              activeStart_ = -1;
    int              activeEnd_ = -1;
    std::vector<int> activeVias_;
    cn::WeightMode   activeMode_ = cn::WeightMode::Distance;
    std::vector<int> activeTourPoints_;

    // tourOrder_ 是“勾选先后”的游览点下标，不是列表显示顺序；
    // suppressTourSignals_ 用于 refreshTourList 批量设置 checkState 时屏蔽 itemChanged。
    QVector<int> tourOrder_;
    bool         suppressTourSignals_ = false;
    bool         suppressSearchSignals_ = false;

    CampusMapWidget* map_ = nullptr;
    QLabel*          dataSummaryLabel_ = nullptr;
    QLabel*          dataStatusLabel_ = nullptr;
    QPushButton*     reloadButton_ = nullptr;
    QPushButton*     allPairsButton_ = nullptr;

    QLineEdit*   searchEdit_ = nullptr;
    QListWidget* searchResults_ = nullptr;
    QLabel*      placeInfoLabel_ = nullptr;
    QPushButton* searchStartButton_ = nullptr;
    QPushButton* searchEndButton_ = nullptr;
    QPushButton* searchViaButton_ = nullptr;

    QComboBox*   startCombo_ = nullptr;
    QComboBox*   endCombo_ = nullptr;
    QComboBox*   strategyCombo_ = nullptr;
    QComboBox*   viaCombo_ = nullptr;
    QPushButton* addViaButton_ = nullptr;
    QPushButton* swapButton_ = nullptr;
    QWidget*     viaContainer_ = nullptr;
    QListWidget* viaList_ = nullptr;
    QPushButton* clearViaButton_ = nullptr;
    QPushButton* navigateButton_ = nullptr;
    QLabel*      routeHintLabel_ = nullptr;

    QTabWidget* rightTabs_ = nullptr;

    QLabel*          routeTitleLabel_ = nullptr;
    QLabel*          routeMetaLabel_ = nullptr;
    QLabel*          routeDistanceValue_ = nullptr;
    QLabel*          routeDistanceCaption_ = nullptr;
    QLabel*          routeTimeValue_ = nullptr;
    QLabel*          routeTimeCaption_ = nullptr;
    QLabel*          routeSectionCountLabel_ = nullptr;
    QStackedWidget*  stepStack_ = nullptr;
    QLabel*          routeEmptyLabel_ = nullptr;
    QListWidget*     stepList_ = nullptr;

    QListWidget* tourList_ = nullptr;
    QLabel*      tourOrderLabel_ = nullptr;
    QPushButton* generateTourButton_ = nullptr;
    QTextBrowser* tourResult_ = nullptr;
    QLabel*      tourHintLabel_ = nullptr;

    QTableWidget* roadTable_ = nullptr;
    QPushButton*  toggleRoadButton_ = nullptr;
    QPushButton*  editRoadTimeButton_ = nullptr;
    QPushButton*  resetRoadsButton_ = nullptr;
    QCheckBox*    autoReplanCheck_ = nullptr;
    QLabel*       roadHintLabel_ = nullptr;
};

// main.cpp —— 图形界面入口
//
// 启动示例：
//   CampusNav.exe
//   CampusNav.exe data/campus.txt
//   CampusNav.exe --from 19号学生公寓 --to 南教楼 --strategy mintime --tab roads
//
// 下面还保留了一组供自动截图/验收演示使用的参数（--shot、--via、--tour、--block 等），
// 正常使用时不需要关心它们。
#include <QApplication>
#include <QCoreApplication>
#include <QFile> 
#include <QFileInfo>
#include <QFont> //设置全局字体
#include <QRegularExpression>
#include <QStringList>
#include <QTimer>

#include "alldialog.h"
#include "core/algorithms.h"
#include "core/graph.h"
#include "mainwindow.h"

// ============================================================================
// 命令行参数说明
// ----------------------------------------------------------------------------
// 正常使用：CampusNav.exe [地图数据文件]
// 地图数据路径的查找顺序（findDataPath）：
//   1) 显式 --data 或第一个位置参数；
//   2) exe 同级 data/、上一级/上两级/上三级 data/（覆盖 Qt Creator 影子构建和 bin 部署）；
//   3) 当前工作目录 data/、../data/；
//   4) 旧目录布局 campus-nav/data/。
// 这样“双击 bin\CampusNav.exe”和“在项目根目录直接运行”都能找到 data/campus.txt。
//
// 自动演示/截图参数（验收时不需要）：
//   --from / --to        直接触发一次导航
//   --via NAME           添加途经点，可重复
//   --strategy MODE      distance / mintime / walk
//   --tour "A,B,C,D"     触发游览规划；逗号/分号分隔
//   --block "A|B"        导航后封闭 A—B 道路，用来演示自动重规划
//   --tab route|tour|roads
//   --search KEYWORD     设置左侧搜索关键字
//   --allpairs           打开 Floyd 全源表
//   --no-auto-replan     关闭自动重规划
//   --size 1500x930      设置窗口初始大小
//   --shot FILE.png      延时抓图后退出（截图用）
// ============================================================================

namespace {

// 解析并选择可用的地图数据文件；都找不到时返回第一个候选，让主窗口显示明确的载入失败。
QString findDataPath(QStringList args) {
    const QString appDir = QCoreApplication::applicationDirPath();
    QStringList candidates;
    if (!args.isEmpty()) candidates << args.first();
    candidates << appDir + QStringLiteral("/data/campus.txt")
               << appDir + QStringLiteral("/../data/campus.txt")
               << appDir + QStringLiteral("/../../data/campus.txt")
               << appDir + QStringLiteral("/../../../data/campus.txt")
               << QStringLiteral("data/campus.txt")
               << QStringLiteral("../data/campus.txt")
               << QStringLiteral("campus-nav/data/campus.txt");
    for (const QString& c : candidates) {
        if (QFileInfo::exists(c)) return c;
    }
    return candidates.first();
}

// 把命令行策略字符串映射为 WeightMode；无法识别时回退到最短距离。
cn::WeightMode parseMode(const QString& text) {
    const QString v = text.trimmed().toLower();
    if (v == QLatin1String("mintime") || v == QLatin1String("time") || v == QLatin1String("bike")) {
        return cn::WeightMode::MinTime;
    }
    if (v == QLatin1String("walk") || v == QLatin1String("walktime") || v == QLatin1String("foot")) {
        return cn::WeightMode::WalkTime;
    }
    return cn::WeightMode::Distance;
}

// 把命令行页签字符串映射为索引；返回 -1 表示不切换。
int parseTab(const QString& text) {
    const QString v = text.trimmed().toLower();
    if (v == QLatin1String("route") || v == QLatin1String("0")) return 0;
    if (v == QLatin1String("tour") || v == QLatin1String("1")) return 1;
    if (v == QLatin1String("roads") || v == QLatin1String("road") || v == QLatin1String("2")) return 2;
    return -1;
}

// 游览规划参数支持英文逗号/分号、中文逗号/分号分隔，便于中文输入法下直接粘贴。
QStringList splitNames(const QString& text) {
    return text.split(QRegularExpression(QStringLiteral("[,，;；]")), Qt::SkipEmptyParts);
}

}  // namespace

// 程序入口。先设置 Fusion 样式和全局 QSS，再创建主窗口。
// Fusion 让 Windows 上也能稳定渲染自定义颜色/圆角，QSS 负责整体视觉规范。
int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    QApplication::setStyle(QStringLiteral("Fusion"));
    QApplication::setApplicationName(QStringLiteral("CampusNav"));
    QApplication::setApplicationDisplayName(QStringLiteral("石大校园导航"));
    QApplication::setOrganizationName(QStringLiteral("China University of Petroleum (East China)"));

    QFont appFont = app.font();
    appFont.setFamilies({QStringLiteral("Microsoft YaHei UI"), QStringLiteral("Microsoft YaHei"),
                         QStringLiteral("PingFang SC"), QStringLiteral("Noto Sans CJK SC"),
                         QStringLiteral("SimHei")});
    app.setFont(appFont);

    QFile styleFile(QStringLiteral(":/style.qss"));
    if (styleFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        app.setStyleSheet(QString::fromUtf8(styleFile.readAll()));
        styleFile.close();
    }

    const QStringList args = QCoreApplication::arguments();
    QString dataPath;
    QString fromName, toName, tourText, searchText, blockText, shotPath, tabText, strategyText;
    QString sizeText;
    QStringList viaNames;
    bool autoReplan = true;
    bool showAllPairs = false;

    for (int i = 1; i < args.size(); ++i) {
        const QString& a = args[i];
        if (a == QLatin1String("--data") && i + 1 < args.size()) dataPath = args[++i];
        else if (a == QLatin1String("--from") && i + 1 < args.size()) fromName = args[++i];
        else if (a == QLatin1String("--to") && i + 1 < args.size()) toName = args[++i];
        else if (a == QLatin1String("--via") && i + 1 < args.size()) viaNames << args[++i];
        else if (a == QLatin1String("--tour") && i + 1 < args.size()) tourText = args[++i];
        else if (a == QLatin1String("--search") && i + 1 < args.size()) searchText = args[++i];
        else if (a == QLatin1String("--block") && i + 1 < args.size()) blockText = args[++i];
        else if (a == QLatin1String("--shot") && i + 1 < args.size()) shotPath = args[++i];
        else if (a == QLatin1String("--tab") && i + 1 < args.size()) tabText = args[++i];
        else if (a == QLatin1String("--strategy") && i + 1 < args.size()) strategyText = args[++i];
        else if (a == QLatin1String("--size") && i + 1 < args.size()) sizeText = args[++i];
        else if (a == QLatin1String("--allpairs")) showAllPairs = true;
        else if (a == QLatin1String("--no-auto-replan")) autoReplan = false;
        else if (!a.startsWith(QStringLiteral("--")) && dataPath.isEmpty()) dataPath = a;
    }

    dataPath = findDataPath(dataPath.isEmpty() ? QStringList() : QStringList{dataPath});

    // 主窗口自己负责从文件读数据；dataPath 只是“候选文件”的解析结果。
    MainWindow window(dataPath);
    if (!sizeText.isEmpty()) {
        const QStringList wh = sizeText.toLower().split(QLatin1Char('x'));
        if (wh.size() == 2) {
            bool okW = false, okH = false;
            const int w = wh[0].toInt(&okW);
            const int h = wh[1].toInt(&okH);
            if (okW && okH && w >= 1100 && h >= 700) window.resize(w, h);
        }
    }
    window.setAutoReplan(autoReplan);
    window.show();

    // 命令行里的演示动作放在 show 之后，保证地图已经按窗口大小完成第一次布局。
    if (!tourText.isEmpty()) {
        window.runTourDemo(splitNames(tourText));
    } else if (!fromName.isEmpty() && !toName.isEmpty()) {
        window.navigateByNames(fromName, toName, parseMode(strategyText), viaNames);
    }
    if (!blockText.isEmpty()) {
        const QStringList pair = blockText.split(QLatin1Char('|'));
        if (pair.size() == 2) window.toggleRoadByName(pair[0], pair[1], true);
    }
    if (!searchText.isEmpty()) window.setSearchKeyword(searchText);
    const int tab = parseTab(tabText);
    if (tab >= 0) window.setCurrentTab(tab);
    if (showAllPairs) {
        QTimer::singleShot(180, &window, [&window]() { window.showAllPairsDialog(); });
    }

    // 截图延时：等第一次布局、地图 fit 和可选的 Floyd 对话框都完成后再抓图。
    // 若同时打开了模态 Floyd 对话框，则从顶层窗口中找到它并抓它；
    // 关闭对话框后退出，避免截图进程挂着不结束。
    if (!shotPath.isEmpty()) {
        QTimer::singleShot(1200, &window, [&window, shotPath, showAllPairs]() {
            QWidget* target = &window;
            if (showAllPairs) {
                // 非模态的 Floyd 对话框是独立顶层窗口，截图时优先抓它。
                for (QWidget* w : QApplication::topLevelWidgets()) {
                    if (dynamic_cast<AllPairsDialog*>(w) != nullptr) {
                        target = w;
                        break;
                    }
                }
            }
            target->grab().save(shotPath);
            if (target != &window) target->close();  // 结束模态对话框的嵌套事件循环
            QCoreApplication::quit();
        });
    }
    return app.exec();
}

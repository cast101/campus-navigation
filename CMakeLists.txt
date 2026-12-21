cmake_minimum_required(VERSION 3.16)
project(CampusNav LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON) # 自动对含 Q_OBJECT 的头文件运行 moc，生成元对象代码（信号槽必需）
set(CMAKE_AUTORCC ON) # 自动编译 .qrc 资源文件（图标、样式等）
set(CMAKE_AUTOUIC ON)

# ---------------------------------------------------------------------------
# 1. 核心层：纯 C++17，不依赖 Qt —— 数据读取 / 图建模 / 路径算法
#    单独编成静态库，供图形界面链接
# 分层的目的：
# 1.可测试/可复用：算法层可以单独写单元测试、命令行工具，甚至换 GUI 框架都不受影响。
# 2.编译解耦：改算法不用重新编译整个 Qt 界面工程（增量编译更快）。
# 3.依赖方向清晰：campus_gui → campus_core，单向依赖，核心层不知道 GUI 存在。
# ---------------------------------------------------------------------------
add_library(campus_core STATIC
    src/core/data_loader.cpp
    src/core/graph.cpp
    src/core/algorithms.cpp
)
target_include_directories(campus_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)

# ---------------------------------------------------------------------------
# 2. 图形界面
# ---------------------------------------------------------------------------
find_package(Qt6 COMPONENTS Widgets REQUIRED)

add_executable(campus_gui
    src/gui/main.cpp
    src/gui/mainwindow.cpp
    src/gui/mainwindow.h
    src/gui/campusmapwidget.cpp
    src/gui/campusmapwidget.h
    src/gui/alldialog.cpp
    src/gui/alldialog.h
    src/gui/theme.h
    resources/resources.qrc
)
target_link_libraries(campus_gui PRIVATE campus_core Qt6::Widgets)
set_target_properties(campus_gui PROPERTIES OUTPUT_NAME CampusNav)

if(MSVC)
    target_compile_options(campus_gui PRIVATE /utf-8 /W3)
endif()

if(WIN32)
    set_target_properties(campus_gui PROPERTIES WIN32_EXECUTABLE TRUE)
    if(TARGET Qt6::EntryPoint)
        target_link_libraries(campus_gui PRIVATE Qt6::EntryPoint)
    endif()
endif()

# 构建后把数据目录复制到 exe 旁边，双击即可运行。
add_custom_command(TARGET campus_gui POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${CMAKE_CURRENT_SOURCE_DIR}/data
            $<TARGET_FILE_DIR:campus_gui>/data
    COMMENT "复制地图数据到可执行文件目录")
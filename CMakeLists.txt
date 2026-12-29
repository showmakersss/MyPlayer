cmake_minimum_required(VERSION 3.21)
# 声明编译此项目至少需要 CMake 3.21 版本。
project(MyPlayer LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
#Qt 项目的核心开关！ 它让 CMake 自动扫描代码中的 Q_OBJECT 宏，并自动调用 Qt 的元对象编译器（moc）生成必要的底层代码，省去了手动配置的麻烦
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
# 指定编译出来的可执行文件统一存放在构建目录（build）下的 bin 文件夹中，保持工程目录整洁。

find_package(Qt5 REQUIRED COMPONENTS
    Widgets
    Multimedia
)
# 告诉 CMake 去系统中寻找 Qt5 库，并且明确要求必须包含 Widgets 模块（用于构建图形界面）。REQUIRED 表示如果找不到 Qt5，就直接报错终止构建。

# 播放器和测试都能通过这个目标引用 core 下的模板头文件。
add_library(PlayerCore INTERFACE)
# 创建了一个名为 PlayerCore 的接口库。接口库不会编译出任何 .a 或 .so 二进制文件，它纯粹是一个“配置容器”
target_include_directories(PlayerCore INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/core")
#将项目下的 core 目录（存放你的 FrameQueue 等模板头文件的地方）添加到接口库的头文件搜索路径中
add_executable(MyPlayer WIN32 app/main.cpp)
# 生成名为 MyPlayer 的可执行文件。WIN32 标志表示在 Windows 平台上编译为带图形界面的应用程序（而不是带黑框的控制台程序）
target_link_libraries(MyPlayer PRIVATE PlayerCore Qt5::Widgets PlayerDemux)
# 将主程序与依赖进行链接：
include(CTest)
# 引入 CMake 自带的测试框架 CTest。它会自动定义一个名为 BUILD_TESTING 的开关变量（默认是开启的）
find_package(PkgConfig REQUIRED)

pkg_check_modules(FFMPEG REQUIRED IMPORTED_TARGET
    libavformat
    libavcodec
    libavutil
    libswresample
    libswscale
)

add_library(PlayerDemux STATIC
    core/demuxthread.h
    core/demuxthread.cpp
)

target_link_libraries(PlayerDemux PUBLIC
    PlayerCore
    Qt5::Core
    PkgConfig::FFMPEG
)

add_library(PlayerAudio STATIC
    core/audiodecodethread.h
    core/audiodecodethread.cpp
    core/avsync.cpp
)

target_link_libraries(PlayerAudio PUBLIC
    PlayerCore
    Qt5::Core
    Qt5::Multimedia
    PkgConfig::FFMPEG
)

target_link_libraries(MyPlayer PRIVATE
    PlayerAudio
)

add_library(PlayerVideo STATIC
    core/videodecodethread.h
    core/videodecodethread.cpp
    core/videorenderer.h
    core/videorenderer.cpp
)

target_link_libraries(PlayerVideo PUBLIC
    PlayerCore
    PlayerAudio
    Qt5::Widgets
    PkgConfig::FFMPEG
)

target_link_libraries(MyPlayer PRIVATE
    PlayerVideo
)

add_library(PlayerController STATIC
    core/playercontroller.h
    core/playercontroller.cpp
)

target_link_libraries(PlayerController PUBLIC
    PlayerCore
    PlayerDemux
    PlayerAudio
    PlayerVideo
    Qt5::Core
    Qt5::Widgets
)

target_link_libraries(MyPlayer PRIVATE
    PlayerController
)

if(BUILD_TESTING)
    add_subdirectory(test)
endif()
# 这段 CMakeLists.txt 结构非常清晰，采用了“核心逻辑（接口库） -> 主程序 -> 测试程序”的分层解耦设计。
# 它既保证了主程序和测试代码能够无缝共享 core 目录下的模板类，又通过 CTest 实现了测试模块的灵活开关，是一个非常优秀的 C++/Qt 工程构建模板。

#CmakeLists.txt 文件的作用是告诉 CMake 如何构建你的项目。它定义了项目的名称、所需的 CMake 版本、C++ 标准、Qt 模块依赖，以及如何组织源代码和头文件。通过这个文件，CMake 能够生成适用于不同平台的构建系统（如 Makefile 或 Visual Studio 工程），从而简化编译和链接过程。
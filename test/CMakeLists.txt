find_package(Qt5 REQUIRED COMPONENTS Test)

# 每个测试文件有自己的 main()，分别生成可执行文件并注册到 CTest。
function(add_qt_test name source)
    add_executable(${name} ${source})
    target_link_libraries(${name} PRIVATE PlayerCore Qt5::Test)
    add_test(NAME ${name} COMMAND ${name})
endfunction()

add_qt_test(PlayerTest tst_basic.cpp)

add_qt_test(FrameQueueTest tst_framequeue.cpp)

add_qt_test(AVSyncTest tst_avsync.cpp)

target_sources(AVSyncTest PRIVATE
    ../core/avsync.cpp
)

# 解复用测试
add_qt_test(AVDemuxthreadTest tst_demuxthread.cpp)

target_link_libraries(AVDemuxthreadTest PRIVATE
    PlayerDemux
)

# 设置解复用测试的运行工作目录为项目根目录
set_tests_properties(AVDemuxthreadTest PROPERTIES
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
)

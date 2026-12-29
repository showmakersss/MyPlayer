# 使用QT模块
QT += widgets gui core

# widgets 创建QApplication，创建一个窗口
# core 使用基本字符串和对象
# gui 图形窗口显示


# 指定使用的C++版本
CONFIG += C++17

# 工程类型是：可执行程序
TEMPLATE = app

# 最终生成的程序名称
TARGET = MyPlayer

# 添加源文件
SOURCES += main.cpp

# 设置输出目录
CONFIG(debug, debug|release) {
    DESTDIR = $$PWD/../bin/debug
} else {
    DESTDIR = $$PWD/../bin/release
}
# $$PWD相当于D:/MyPlayer/app，而“..”相当于返回上一级目录


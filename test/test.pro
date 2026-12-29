QT += core testlib

CONFIG += console \
          testcase

TEMPLATE = app

TARGET  = PlayerTest

SOURCES += tst_basic.cpp

CONFIG(debug, debug|release) {
    DESTDIR = $$PWD/../bin/debug
} else {
    DESTDIR = $$PWD/../bin/release
}
# $$PWD相当于D:/MyPlayer/app，而“..”相当于返回上一级目录


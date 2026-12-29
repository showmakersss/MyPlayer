# 采用qmake的subdirs结构

# 指定当前项目为多子项目工程,template指定当前qmake的工程类型
TEMPLATE = subdirs

SUBDIRS += app \
           test


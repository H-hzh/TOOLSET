QT += core gui widgets

CONFIG += c++17
TEMPLATE = app
TARGET = Toolset

DESTDIR = bin

INCLUDEPATH += \
    $$PWD/src \
    $$PWD/src/common \
    $$PWD/src/core \
    $$PWD/src/ui

SOURCES += \
    src/main.cpp \
    src/core/copyservice.cpp \
    src/core/copyworker.cpp \
    src/ui/historydetaildialog.cpp \
    src/ui/listpanel.cpp \
    src/ui/mainwindow.cpp \
    src/ui/progressdialog.cpp

HEADERS += \
    src/common/pathutils.h \
    src/core/copyplan.h \
    src/core/copyservice.h \
    src/core/copyworker.h \
    src/ui/historydetaildialog.h \
    src/ui/listpanel.h \
    src/ui/mainwindow.h \
    src/ui/progressdialog.h
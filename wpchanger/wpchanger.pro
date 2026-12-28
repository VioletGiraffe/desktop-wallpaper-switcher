TEMPLATE = lib
TARGET   = wpchanger
CONFIG  += staticlib

QT = core gui

include(../global.pri)

INCLUDEPATH += \
	../image/src \
	../qtutils \
	../cpputils \
	../cpp-template-utils

HEADERS += $$files(src/*.h)
SOURCES += $$files(src/*.cpp)

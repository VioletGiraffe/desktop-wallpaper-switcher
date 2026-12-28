TEMPLATE = lib
TARGET   = image
CONFIG  += staticlib

QT = core gui

include(../global.pri)

INCLUDEPATH += \
	../cpputils \
	../cpp-template-utils

HEADERS += $$files(src/*.h)
SOURCES += $$files(src/*.cpp)

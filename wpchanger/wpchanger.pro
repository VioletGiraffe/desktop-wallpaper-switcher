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

mac* {
	SOURCES -= src/desktopwallpaper.cpp
	OBJECTIVE_SOURCES += src/desktopwallpaper_mac.mm
}

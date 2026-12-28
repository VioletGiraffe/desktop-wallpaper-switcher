# Everything of the app except main(), as a library for the app and the tests

TEMPLATE = lib
TARGET   = wpchanger_ui
CONFIG  += staticlib

QT = core gui widgets
QT += core-private # qtutils' theme/cthemeiconhandler.h

include(../global.pri)

UI_SOURCES = ../wpchanger_app/src/qt

INCLUDEPATH += \
	$${UI_SOURCES} \
	../image/src \
	../wpchanger/src \
	../qtutils \
	../cpputils \
	../cpp-template-utils

HEADERS += \
	$$files($${UI_SOURCES}/*.h) \
	$$files($${UI_SOURCES}/imagelist/*.h) \
	$$files($${UI_SOURCES}/thumbnailwidget/*.h)

SOURCES += \
	$$files($${UI_SOURCES}/*.cpp) \
	$$files($${UI_SOURCES}/imagelist/*.cpp) \
	$$files($${UI_SOURCES}/thumbnailwidget/*.cpp)

FORMS += \
	$$files($${UI_SOURCES}/*.ui) \
	$$files($${UI_SOURCES}/imagelist/*.ui)

RESOURCES += $${UI_SOURCES}/resource.qrc

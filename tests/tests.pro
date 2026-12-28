TEMPLATE = app
TARGET   = WallpaperSwitcherTests

QT = core gui widgets svg
QT += core-private # qtutils' theme/cthemeiconhandler.h
linux*: QT += dbus # qtutils' utils/filemanager.cpp

CONFIG += console
CONFIG -= app_bundle

include(../global.pri)

APP_SOURCES = ../wpchanger_app/src/qt

INCLUDEPATH += \
	$${APP_SOURCES} \
	../image/src \
	../wpchanger/src \
	../qtutils \
	../cpputils \
	../cpp-template-utils

# The app's own sources are compiled in: they are not in a library
HEADERS += \
	$$files(*.h) \
	$$files($${APP_SOURCES}/*.h) \
	$$files($${APP_SOURCES}/imagelist/*.h) \
	$$files($${APP_SOURCES}/thumbnailwidget/*.h)

SOURCES += \
	$$files(*.cpp) \
	$$files($${APP_SOURCES}/*.cpp) \
	$$files($${APP_SOURCES}/imagelist/*.cpp) \
	$$files($${APP_SOURCES}/thumbnailwidget/*.cpp)
SOURCES -= $${APP_SOURCES}/main.cpp

FORMS += \
	$$files($${APP_SOURCES}/*.ui) \
	$$files($${APP_SOURCES}/imagelist/*.ui)

RESOURCES += $${APP_SOURCES}/resource.qrc

# GNU ld resolves left to right: each library precedes the ones it uses
LIBS += -L$${DESTDIR} -lwpchanger -limage -lqtutils -lcpputils
# Unix only: MSBuild tracks link inputs itself
mac* | linux*: PRE_TARGETDEPS += $${DESTDIR}/libwpchanger.a $${DESTDIR}/libimage.a $${DESTDIR}/libqtutils.a $${DESTDIR}/libcpputils.a
include(../cpputils/dependencies.pri)
include(../cpp-template-utils/3rdparty/catch2/catch2.pri)

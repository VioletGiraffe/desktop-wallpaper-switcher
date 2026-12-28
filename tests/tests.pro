TEMPLATE = app
TARGET   = WallpaperSwitcherTests

QT = core gui widgets svg
linux*: QT += dbus # qtutils' utils/filemanager.cpp

CONFIG += console
CONFIG -= app_bundle

include(../global.pri)

INCLUDEPATH += \
	../wpchanger_app/src/qt \
	../image/src \
	../wpchanger/src \
	../qtutils \
	../cpputils \
	../cpp-template-utils

HEADERS += $$files(*.h)
SOURCES += $$files(*.cpp)

# GNU ld resolves left to right: each library precedes the ones it uses
LIBS += -L$${DESTDIR} -lwpchanger_ui -lwpchanger -limage -lqtutils -lcpputils
# Unix only: MSBuild tracks link inputs itself
mac* | linux*: PRE_TARGETDEPS += $${DESTDIR}/libwpchanger_ui.a $${DESTDIR}/libwpchanger.a $${DESTDIR}/libimage.a $${DESTDIR}/libqtutils.a $${DESTDIR}/libcpputils.a
include(../cpputils/dependencies.pri)
include(../cpp-template-utils/3rdparty/catch2/catch2.pri)

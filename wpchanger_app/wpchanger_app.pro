TEMPLATE = app
TARGET   = WallpaperSwitcher

# The only place that states the version: the executable's properties, the installer and the About dialog take it from here
VERSION  = 2.0.0
DEFINES += WALLPAPER_SWITCHER_VERSION=$$VERSION

RC_ICONS = src/qt/resources/app-icon.ico

QMAKE_TARGET_PRODUCT     = Wallpaper Switcher
QMAKE_TARGET_DESCRIPTION = Wallpaper Switcher
QMAKE_TARGET_COMPANY     = VioletGiraffe
QMAKE_TARGET_COPYRIGHT   = VioletGiraffe

QT = core gui widgets svg
QT += core-private # qtutils' theme/cthemeiconhandler.h
linux*: QT += dbus # qtutils' utils/filemanager.cpp

include(../global.pri)

INCLUDEPATH += \
	src/qt \
	../image/src \
	../wpchanger/src \
	../qtutils \
	../cpputils \
	../cpp-template-utils

HEADERS += \
	$$files(src/qt/*.h) \
	$$files(src/qt/imagelist/*.h) \
	$$files(src/qt/thumbnailwidget/*.h)

SOURCES += \
	$$files(src/qt/*.cpp) \
	$$files(src/qt/imagelist/*.cpp) \
	$$files(src/qt/thumbnailwidget/*.cpp)

FORMS += \
	$$files(src/qt/*.ui) \
	$$files(src/qt/imagelist/*.ui)

RESOURCES += src/qt/resource.qrc

# GNU ld resolves left to right: each library precedes the ones it uses
LIBS += -L$${DESTDIR} -lwpchanger -limage -lqtutils -lcpputils
# Unix only: MSBuild tracks link inputs itself
mac* | linux*: PRE_TARGETDEPS += $${DESTDIR}/libwpchanger.a $${DESTDIR}/libimage.a $${DESTDIR}/libqtutils.a $${DESTDIR}/libcpputils.a
include(../cpputils/dependencies.pri)

TEMPLATE = app
TARGET   = WallpaperShuffler

# The only place that states the version: the executable's properties, Info.plist, the installer and the About dialog take it from here
VERSION  = 2.0.0
DEFINES += WALLPAPER_SHUFFLER_VERSION=$$VERSION

RC_ICONS = src/qt/resources/app-icon.ico
mac*: ICON = src/qt/resources/app-icon.icns
mac*: QMAKE_INFO_PLIST = Info.plist

QMAKE_TARGET_PRODUCT     = "Giraffe's Wallpaper Shuffler"
QMAKE_TARGET_DESCRIPTION = "Giraffe's Wallpaper Shuffler"
QMAKE_TARGET_COMPANY     = VioletGiraffe
QMAKE_TARGET_COPYRIGHT   = VioletGiraffe

QT = core gui widgets svg
linux*: QT += dbus # qtutils' utils/filemanager.cpp

include(../global.pri)

INCLUDEPATH += \
	src/qt \
	../image/src \
	../wpchanger/src \
	../qtutils \
	../cpputils \
	../cpp-template-utils

# wpchanger_ui builds the sources in src/qt
SOURCES += src/main.cpp

# GNU ld resolves left to right: each library precedes the ones it uses
LIBS += -L$${DESTDIR} -lwpchanger_ui -lwpchanger -limage -lqtutils -lcpputils
mac*: LIBS += -framework AppKit # desktopwallpaper_mac.mm
# Unix only: MSBuild tracks link inputs itself
mac* | linux*: PRE_TARGETDEPS += $${DESTDIR}/libwpchanger_ui.a $${DESTDIR}/libwpchanger.a $${DESTDIR}/libimage.a $${DESTDIR}/libqtutils.a $${DESTDIR}/libcpputils.a
include(../cpputils/dependencies.pri)

TEMPLATE = app
TARGET   = WallpaperSwitcher

QT = core gui widgets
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

# Build settings shared by all projects. cpputils and qtutils include this file too.
# Must be included after TARGET is set, and before anything adds to QMAKE_CXXFLAGS_WARN_ON: the warning levels below replace qmake's defaults.

CONFIG += c++2b strict_c++

# The Release and Debug scopes depend on this outside Windows
mac* | linux* {
	CONFIG(release, debug|release):CONFIG *= Release optimize_full
	CONFIG(debug, debug|release):CONFIG *= Debug
}

Release:OUTPUT_DIR = release
Debug:OUTPUT_DIR = debug

DESTDIR     = $$PWD/bin/$${OUTPUT_DIR}
OBJECTS_DIR = $$PWD/build/$${OUTPUT_DIR}/$${TARGET}
MOC_DIR     = $${OBJECTS_DIR}
UI_DIR      = $${OBJECTS_DIR}
RCC_DIR     = $${OBJECTS_DIR}

win* {
	QMAKE_CXXFLAGS += /MP /FS /std:c++latest /permissive- /Zc:__cplusplus /utf-8 /wd4251
	QMAKE_CXXFLAGS_WARN_ON = /W4
	DEFINES += WIN32_LEAN_AND_MEAN NOMINMAX

	# Makes qmake emit /Fd into OBJECTS_DIR in release too: cl drops vc140.pdb next to the .pro otherwise
	CONFIG += force_debug_info
	Debug:QMAKE_LFLAGS += /DEBUG:FASTLINK /INCREMENTAL
	Release:QMAKE_LFLAGS += /OPT:REF /OPT:ICF
}

mac* | linux* {
	QMAKE_CXXFLAGS_WARN_ON = -Wall -Wextra
	Release:DEFINES += NDEBUG=1
	Debug:DEFINES += _DEBUG
}

mac* {
	QMAKE_MACOSX_DEPLOYMENT_TARGET = 14.4 # What the Qt kit's own libraries are built for

	# Qt frameworks as system headers: moc output includes them outside DISABLE_COMPILER_WARNINGS
	QMAKE_CXXFLAGS += -iframework $$[QT_INSTALL_LIBS]
	# Qt headers use ARM ACLE intrinsics without including arm_acle.h
	contains(QMAKE_HOST.arch, arm64): QMAKE_CXXFLAGS += -include arm_acle.h
}

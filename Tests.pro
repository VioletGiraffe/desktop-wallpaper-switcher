TEMPLATE = subdirs

# Separate from WallpaperSwitcher.pro, so that building the app does not build the tests
SUBDIRS = tests wpchanger image qtutils cpputils catch2

catch2.subdir = cpp-template-utils/3rdparty/catch2

qtutils.depends = cpputils

wpchanger.depends = image qtutils

tests.depends = image wpchanger qtutils cpputils catch2

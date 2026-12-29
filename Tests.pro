TEMPLATE = subdirs

# Separate from WallpaperShuffler.pro, so that building the app does not build the tests
SUBDIRS = tests wpchanger_ui wpchanger image qtutils cpputils catch2

catch2.subdir = cpp-template-utils/3rdparty/catch2

qtutils.depends = cpputils

wpchanger.depends = image qtutils

wpchanger_ui.depends = image wpchanger qtutils

tests.depends = image wpchanger wpchanger_ui qtutils cpputils catch2

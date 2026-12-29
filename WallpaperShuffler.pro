TEMPLATE = subdirs

SUBDIRS = wpchanger_app wpchanger_ui wpchanger image qtutils cpputils cpp-template-utils

qtutils.depends = cpputils

wpchanger.depends = image qtutils

wpchanger_ui.depends = image wpchanger qtutils

wpchanger_app.depends = image wpchanger wpchanger_ui qtutils

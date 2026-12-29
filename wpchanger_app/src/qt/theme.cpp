#include "theme.h"

#include "theme/cbasepalette.h"
#include "theme/colorutils.h"
#include "theme/cstylesheettokens.h"
#include "theme/cthemeiconhandler.h"
#include "theme/ctintedsvgiconengine.h"

DISABLE_COMPILER_WARNINGS
#include <QAccessibilityHints>
#include <QApplication>
#include <QColor>
#include <QPalette>
#include <QString>
#include <QStyleHints>
#include <QtResource>
RESTORE_COMPILER_WARNINGS

namespace {

struct Theme
{
	CBasePalette palette;
	QColor toolBarBg;
};

// On the accent color, which marks checked buttons. Not in QPalette. Invalid: the system's colors are in use, which have no such mark.
QColor s_checkedIconColor;

} // namespace

static QColor c(QRgb rgb) { return QColor::fromRgb(rgb); }

static Theme lightTheme()
{
	return {
		.palette = {
			.windowBg = c(0xf1ebf5), .surface = c(0xfffdfb), .surfaceAlt = c(0xf6f1f8),
			.text = c(0x2b2138), .textDim = c(0x6c5c80),
			.button = c(0xfffdfb),
			.accent = c(0xc4551c),
			.selectionBg = c(0xdcc9f0), .selectionFg = c(0x2b2138),
			.border = c(0xd9cde4),
			.accentFg = c(0xffffff), .accentText = c(0xab4512),
			.buttonBorder = c(0xcfc0dd),
		},
		.toolBarBg = c(0xe8dff0)
	};
}

static Theme darkTheme()
{
	return {
		.palette = {
			.windowBg = c(0x150f1e), .surface = c(0x0c0812), .surfaceAlt = c(0x120d1a),
			.text = c(0xece6f5), .textDim = c(0xa598bd),
			.button = c(0x281e3b),
			.accent = c(0xf4a261),
			.selectionBg = c(0x4b3570), .selectionFg = c(0xffffff),
			.border = c(0x2a203d),
			.accentFg = c(0x2b1605), .accentText = c(0xf7b27c),
			.buttonBorder = c(0x3d3157),
		},
		.toolBarBg = c(0x1b1428)
	};
}

// The @name@ placeholders are the fields of CBasePalette and the tokens added in buildStyleSheet().
// The rows of the image list, the tiles of the image browser and parts of the duplicates window are painted by their delegates.
static const QString styleSheetTemplate = QStringLiteral(R"(
QToolTip { background: @surfaceAlt@; color: @text@; border: 1px solid @border@; padding: 3px 5px; }

QMenuBar { background: @windowBg@; color: @text@; }
QMenuBar::item { background: transparent; padding: 4px 10px; border-radius: 6px; }
QMenuBar::item:selected, QMenuBar::item:pressed { background: @selectionBg@; color: @selectionFg@; }
QMenu { background: @surface@; color: @text@; border: 1px solid @border@; padding: 4px; }
QMenu::item { padding: 5px 24px 5px 12px; border-radius: 6px; }
QMenu::icon { left: 7px; }
QMenu::icon:checked { background: @accent@; border-radius: 4px; }
QMenu::item:selected { background: @selectionBg@; color: @selectionFg@; }
QMenu::item:disabled { background: transparent; color: @textDisabled@; }
QMenu::separator { height: 1px; background: @border@; margin: 4px 6px; }

QToolBar { background: @toolBarBg@; border-top: 1px solid @border@; border-bottom: 1px solid @border@; padding: 5px 8px; spacing: 6px; }
QToolBar::separator { background: @border@; width: 1px; margin: 5px 4px; }
QToolButton { background: @button@; border: 1px solid @buttonBorder@; border-radius: 8px; padding: 5px; }
QToolButton:hover { background: @buttonHover@; }
QToolButton:pressed { background: @buttonPressed@; }
QToolButton:checked { background: @accent@; border-color: @accent@; }
QToolButton:checked:hover { background: @accentHover@; }

QStatusBar { background: @windowBg@; border-top: 1px solid @border@; }
QStatusBar::item { border: none; }
QLabel#timeToSwitchLabel { color: @accentText@; }
QToolButton#cancelSearchButton { border-radius: 6px; padding: 0px 5px; }

/* The padding keeps the square viewport inside the rounded frame */
QTreeView, QListWidget {
	background: @surface@; color: @text@; border: 1px solid @border@; border-radius: 10px; padding: 3px;
	show-decoration-selected: 0;
}
QHeaderView { background: @surface@; }
QHeaderView::section { background: @surface@; color: @textDim@; border: none; border-bottom: 1px solid @border@; padding: 5px 6px; }
QHeaderView::section:hover { color: @text@; }
QSplitter::handle { background: transparent; }

QGroupBox { background: @surface@; border: 1px solid @border@; border-radius: 10px; margin-top: 1.3em; }
QGroupBox::title { subcontrol-origin: margin; subcontrol-position: top left; left: 4px; color: @textDim@; }

QPushButton { background: @button@; color: @text@; border: 1px solid @buttonBorder@; border-radius: 8px; padding: 5px 16px; min-width: 56px; }
QPushButton:hover { background: @buttonHover@; }
QPushButton:pressed { background: @buttonPressed@; }
QPushButton:focus { border-color: @accent@; }
QPushButton:default { background: @accent@; color: @accentFg@; border-color: @accent@; }
QPushButton:default:hover { background: @accentHover@; }
QPushButton:default:focus { border-color: @text@; }
QPushButton::menu-indicator { image: url(@arrowDownIcon@); width: 8px; height: 8px; subcontrol-position: right center; right: 6px; }
QPushButton:disabled { background: @surfaceAlt@; color: @textDisabled@; border-color: @border@; }

QLineEdit, QAbstractSpinBox, QPlainTextEdit, QTextEdit {
	background: @surface@; color: @text@; border: 1px solid @buttonBorder@; border-radius: 8px; padding: 3px 6px;
	selection-background-color: @selectionBg@; selection-color: @selectionFg@;
}
QComboBox { background: @button@; color: @text@; border: 1px solid @buttonBorder@; border-radius: 8px; padding: 3px 10px; combobox-popup: 0; }
QComboBox:hover { background: @buttonHover@; }
QLineEdit:focus, QAbstractSpinBox:focus, QPlainTextEdit:focus, QTextEdit:focus, QComboBox:focus { border-color: @accent@; }
QLineEdit:disabled, QAbstractSpinBox:disabled, QComboBox:disabled { background: @surfaceAlt@; color: @textDisabled@; border-color: @border@; }
QComboBox::drop-down { border: none; width: 22px; }
QComboBox::down-arrow { image: url(@arrowDownIcon@); width: 8px; height: 8px; }
QComboBox QAbstractItemView {
	background: @surface@; color: @text@; border: 1px solid @border@; outline: none;
	selection-background-color: @selectionBg@; selection-color: @selectionFg@;
}
QAbstractSpinBox::up-button, QAbstractSpinBox::down-button { subcontrol-origin: border; width: 20px; background: transparent; border: none; }
QAbstractSpinBox::up-button { subcontrol-position: top right; }
QAbstractSpinBox::down-button { subcontrol-position: bottom right; }
QAbstractSpinBox::up-arrow { image: url(@arrowUpIcon@); width: 8px; height: 8px; }
QAbstractSpinBox::down-arrow { image: url(@arrowDownIcon@); width: 8px; height: 8px; }

QCheckBox { spacing: 8px; }
QCheckBox::indicator, QTreeView::indicator { width: 15px; height: 15px; background: @button@; border: 1px solid @buttonBorder@; border-radius: 4px; }
QCheckBox::indicator:hover, QCheckBox::indicator:focus, QTreeView::indicator:hover { border-color: @accent@; }
QCheckBox::indicator:checked, QTreeView::indicator:checked { background: @accent@; border-color: @accent@; image: url(@checkIcon@); }

QProgressBar { background: @surface@; color: @text@; border: 1px solid @border@; border-radius: 6px; text-align: center; }
QProgressBar::chunk { background: @selectionBg@; border-radius: 5px; }

QScrollBar { background: transparent; }
QScrollBar:vertical { width: 12px; }
QScrollBar:horizontal { height: 12px; }
QScrollBar::handle { background: @buttonBorder@; border-radius: 3px; }
QScrollBar::handle:hover { background: @textDim@; }
QScrollBar::handle:vertical { min-height: 30px; margin: 2px 3px; }
QScrollBar::handle:horizontal { min-width: 30px; margin: 3px 2px; }
QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }
QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }
)");

static QString buildStyleSheet(const Theme& theme)
{
	const CBasePalette& palette = theme.palette;

	CStyleSheetTokens tokens;
	tokens.addPalette(palette);
	tokens.add("toolBarBg", theme.toolBarBg);
	tokens.add("buttonHover", ColorUtils::mix(palette.button, palette.text, 0.08f));
	tokens.add("buttonPressed", ColorUtils::mix(palette.button, palette.text, 0.16f));
	tokens.add("accentHover", ColorUtils::mix(palette.accent, palette.text, 0.12f));
	tokens.add("arrowDownIcon", themeIconUrl("arrow-down", palette.textDim));
	tokens.add("arrowUpIcon", themeIconUrl("arrow-up", palette.textDim));
	tokens.add("checkIcon", themeIconUrl("check", palette.accentFg));
	return tokens.expanded(styleSheetTemplate);
}

void applyTheme(bool dark)
{
	Theme theme = dark ? darkTheme() : lightTheme();
	theme.palette = resolvedPalette(theme.palette);
	s_checkedIconColor = theme.palette.accentFg;

	qApp->setPalette(qtPaletteFor(theme.palette));
	// After the palette: a widget under a stylesheet gets a new palette only when the stylesheet is applied
	qApp->setStyleSheet(buildStyleSheet(theme));
}

static void applySystemTheme()
{
	const QStyleHints* hints = QGuiApplication::styleHints();
	if (hints->accessibility()->contrastPreference() == Qt::ContrastPreference::HighContrast)
	{
		// The colours are the user's own then
		s_checkedIconColor = {};
		qApp->setPalette(QPalette());
		qApp->setStyleSheet({});
	}
	else
		applyTheme(hints->colorScheme() == Qt::ColorScheme::Dark);
}

QIcon themeIcon(const QString& name)
{
	const auto color = [] { return QApplication::palette().color(QPalette::ButtonText); };
	return tintedSvgIcon(":/theme/" + name + ".svg", color, [color] { return s_checkedIconColor.isValid() ? s_checkedIconColor : color(); });
}

void installTheme()
{
	// Registers resource.qrc: the linker leaves out resources in a static library that nothing refers to
	Q_INIT_RESOURCE(resource);

	// Serves the icons in the stylesheet, as long as the application runs
	static const CThemeIconHandler iconHandler(":/theme");

	QApplication::setStyle("Fusion");

	const QStyleHints* hints = QGuiApplication::styleHints();
	QObject::connect(hints, &QStyleHints::colorSchemeChanged, qApp, &applySystemTheme);
	QObject::connect(hints->accessibility(), &QAccessibilityHints::contrastPreferenceChanged, qApp, &applySystemTheme);
	applySystemTheme();
}

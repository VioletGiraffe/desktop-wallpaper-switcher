#include "appfixture.h"
#include "imagebrowserwindow.h"
#include "theme.h"

#include "theme/colorutils.h"

DISABLE_COMPILER_WARNINGS
#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QColor>
#include <QCoreApplication>
#include <QFile>
#include <QIcon>
#include <QImage>
#include <QListWidget>
#include <QPalette>
#include <QPixmap>
#include <QPoint>
#include <QRect>
#include <QSize>
#include <QTreeWidget>
RESTORE_COMPILER_WARNINGS

#include <algorithm>

namespace {

class ThemeFixture : public AppFixture
{
protected:
	~ThemeFixture() { applyTheme(false); }

	QTreeWidget* list() { return window().findChild<QTreeWidget*>("_imageList"); }

	QColor rowBackground(int row)
	{
		const QImage pixels = cellPixels(row, 0);
		return pixels.pixelColor(pixels.width() - 2, 1); // To the right of the number
	}

	// The contrast to the row's background of the pixel that differs most from it
	double textContrast(int row)
	{
		const QImage pixels = cellPixels(row, 1);
		const QColor background = rowBackground(row);
		double highest = 0;
		for (int y = 0; y < pixels.height(); ++y)
			for (int x = 0; x < pixels.width(); ++x)
				highest = std::max(highest, ColorUtils::contrastRatio(pixels.pixelColor(x, y), background));
		return highest;
	}

	static QColor paintedColor(const QAbstractItemView& view, QPoint position)
	{
		return view.viewport()->grab(QRect(position, QSize(1, 1))).toImage().pixelColor(0, 0);
	}

private:
	// The inner part of a cell, without the rounded ends of the row
	QImage cellPixels(int row, int column)
	{
		const QRect cell = list()->visualRect(list()->model()->index(row, column));
		return list()->viewport()->grab(cell.adjusted(6, 4, -6, -4)).toImage();
	}
};

} // namespace

TEST_CASE_METHOD(ThemeFixture, "Open windows follow a change between the light and the dark theme", "[theme]")
{
	addImages({ "a", "missing", "missing2", "selected" });
	REQUIRE(QFile::remove(imagePath("missing")));
	REQUIRE(QFile::remove(imagePath("missing2")));
	saveAsActiveList();
	restartApp();
	window().show();
	ImageBrowserWindow browser(changer());
	browser.show();
	const auto* tiles = browser.findChild<QListWidget*>("_thumbnailBrowser");
	list()->topLevelItem(2)->setSelected(true);
	list()->topLevelItem(3)->setSelected(true);

	for (const bool dark : { false, true, false })
	{
		applyTheme(dark);
		QCoreApplication::processEvents();
		CAPTURE(dark);

		const QColor background = rowBackground(0);
		CHECK(background == QApplication::palette().color(QPalette::Base));
		CHECK((background.lightness() < 128) == dark);
		CHECK(paintedColor(*tiles, tiles->viewport()->rect().bottomRight()) == background);

		CHECK(rowBackground(3) == QApplication::palette().color(QPalette::Highlight));

		// Reddish, and more so if selected
		const QColor missing = rowBackground(1);
		const QColor missingSelected = rowBackground(2);
		CHECK(missing.red() > missing.green() + 5);
		CHECK(missingSelected.red() - missingSelected.green() > missing.red() - missing.green());
		CHECK(missingSelected != rowBackground(3));

		for (int row = 0; row < 4; ++row)
			CHECK(textContrast(row) >= 4.5);
	}
}

TEST_CASE_METHOD(ThemeFixture, "The row of the current wallpaper is painted in the accent color", "[theme]")
{
	addImages({ "a", "b" });
	window().show();
	const auto showsAccent = [this](int row) {
		const QTreeWidgetItem* item = list()->topLevelItem(row);
		const QImage pixels = list()->viewport()->grab(list()->visualItemRect(item)).toImage();
		const QColor accentText = QApplication::palette().color(QPalette::Link);
		for (int y = 0; y < pixels.height(); ++y)
			for (int x = 0; x < pixels.width(); ++x)
				if (pixels.pixelColor(x, y) == accentText)
					return true;
		return false;
	};

	for (const bool dark : { false, true })
	{
		applyTheme(dark);
		CAPTURE(dark);
		REQUIRE(changer().setWallpaper(idOf("a")));
		CHECK(showsAccent(0));
		CHECK_FALSE(showsAccent(1));
		REQUIRE(changer().setWallpaper(idOf("b")));
		CHECK_FALSE(showsAccent(0));
		CHECK(showsAccent(1));
	}
}

// The color of the icon's lines. Invalid if nothing is drawn.
static QColor iconColor(const QIcon& icon, QIcon::State state)
{
	const QImage pixels = icon.pixmap(QSize(48, 48), QIcon::Normal, state).toImage();
	for (int y = 0; y < pixels.height(); ++y)
		for (int x = 0; x < pixels.width(); ++x)
			if (pixels.pixelColor(x, y).alpha() == 255)
				return pixels.pixelColor(x, y);
	return {};
}

TEST_CASE_METHOD(ThemeFixture, "The icons of actions have the text color and follow a change of the theme", "[theme]")
{
	for (const bool dark : { false, true })
	{
		applyTheme(dark);
		CAPTURE(dark);

		int numIcons = 0;
		for (const QAction* action : window().findChildren<QAction*>())
		{
			if (action->icon().isNull())
				continue;

			++numIcons;
			CAPTURE(action->objectName());
			CHECK(iconColor(action->icon(), QIcon::Off) == QApplication::palette().color(QPalette::ButtonText));
		}
		CHECK(numIcons == 7);

		// On the accent color of a checked button
		const QColor checkedColor = iconColor(window().findChild<QAction*>("actionStart_switching")->icon(), QIcon::On);
		CHECK(ColorUtils::contrastRatio(checkedColor, QApplication::palette().color(QPalette::Accent)) >= 4.4);
	}
}

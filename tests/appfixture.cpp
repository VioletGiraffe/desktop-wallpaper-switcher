#include "appfixture.h"
#include "desktopwallpaper.h"
#include "imagelist/qtimagelistitem.h"
#include "settings.h"

DISABLE_COMPILER_WARNINGS
#include <QApplication>
#include <QCoreApplication>
#include <QDropEvent>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QKeyEvent>
#include <QMenu>
#include <QMimeData>
#include <QRandomGenerator>
#include <QSettings>
#include <QThread>
#include <QTimer>
#include <QTreeWidget>
#include <QUrl>
RESTORE_COMPILER_WARNINGS

#include <algorithm>
#include <optional>
#include <utility>
#include <vector>

static QStringList setAttempts;
static WPOPTIONS lastSetMode = CENTERED;

static QString imageName(const QString& path)
{
	return QFileInfo(path).completeBaseName();
}

// Replaces the function of the wpchanger library: the linker only takes desktopwallpaper.cpp from there for a symbol that is still undefined.
// Another function in that file, once used, would bring in both definitions, and linking the tests would fail.
bool setDesktopWallpaper(const QString& imagePath, WPOPTIONS displayMode)
{
	const QString name = imageName(imagePath);
	setAttempts.push_back(name);
	lastSetMode = displayMode;
	return !name.startsWith("unsettable");
}

bool waitUntil(const std::function<bool()>& condition)
{
	static constexpr qint64 TimeoutMs = 10'000;

	QElapsedTimer timer;
	timer.start();
	while (!condition())
	{
		if (timer.elapsed() > TimeoutMs)
			return false;
		QCoreApplication::processEvents();
		QThread::msleep(1);
	}
	return true;
}

void chooseInNextMenu(const QString& itemText)
{
	QTimer::singleShot(0, qApp, [itemText] {
		auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget());
		CHECK(menu);
		if (!menu)
			return;

		const QList<QAction*> items = menu->actions();
		const auto item = std::ranges::find(items, itemText, &QAction::text);
		CAPTURE(itemText);
		CHECK(item != items.end());
		if (item == items.end())
		{
			menu->close();
			return;
		}

		menu->setActiveAction(*item);
		QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
		QCoreApplication::sendEvent(menu, &enter);
	});
}

QImage noise(QSize size, quint32 seed)
{
	QImage image(size, QImage::Format_RGB32);
	QRandomGenerator generator(seed);
	for (int y = 0; y < size.height(); ++y)
		for (int x = 0; x < size.width(); ++x)
			image.setPixel(x, y, 0xff000000 | generator.generate());
	return image;
}

AppFixture::AppFixture()
{
	REQUIRE(_directory.isValid());

	QSettings settings;
	settings.clear();
	settings.setValue(SETTINGS_RANDOMIZE, false);
	settings.setValue(SETTINGS_START_SWITCHING_ON_STARTUP, false);

	setAttempts.clear();
	restartApp();
}

AppFixture::~AppFixture()
{
	INFO("A message box that the test did not expect");
	CHECK(dialogs.takeNumMessageBoxes() == 0);
}

void AppFixture::restartApp()
{
	_window.reset();
	_changer.reset();

	_changer = std::make_unique<WallpaperChanger>();
	_window = std::make_unique<MainWindow>(*_changer);
}

QString AppFixture::path(const QString& fileName) const
{
	return _directory.filePath(fileName);
}

QString AppFixture::imagePath(const QString& name) const
{
	return path(name + ".png");
}

void AppFixture::addImages(const QStringList& names, QSize size)
{
	// Encoded once and copied, because encoding large images is slow
	QString createdFile;
	for (const QString& name : names)
	{
		const QString filePath = imagePath(name);
		if (!QFileInfo::exists(filePath))
		{
			if (createdFile.isEmpty())
			{
				QImage image(size, QImage::Format_RGB32);
				image.fill(Qt::darkCyan);
				REQUIRE(image.save(filePath));
				createdFile = filePath;
			}
			else
				REQUIRE(QFile::copy(createdFile, filePath));
		}
		REQUIRE(changer().addImage(filePath));
	}
}

void AppFixture::removeImages(const QStringList& names)
{
	std::vector<ImageId> ids;
	for (const QString& name : names)
		ids.push_back(idOf(name));
	changer().removeImages(ids);
}

QStringList AppFixture::listedImages() const
{
	QStringList names;
	for (const auto& [id, image] : _changer->images())
		names.push_back(imageName(image.imageFilePath()));
	return names;
}

ImageId AppFixture::idOf(const QString& name) const
{
	const auto index = listedImages().indexOf(name);
	REQUIRE(index >= 0);
	return idAt(static_cast<size_t>(index));
}

ImageId AppFixture::idAt(size_t index) const
{
	REQUIRE(index < _changer->numImages());
	return _changer->images()[index].id;
}

const Image& AppFixture::imageAt(size_t index) const
{
	return _changer->image(idAt(index));
}

void AppFixture::saveAsActiveList()
{
	const QString listPath = path("active.wil");
	REQUIRE(changer().saveList(listPath));
	QSettings().setValue(SETTINGS_IMAGE_LIST_FILE, listPath);
}

void AppFixture::dropOnWindow(const QString& filePath)
{
	QMimeData mimeData;
	mimeData.setUrls({ QUrl::fromLocalFile(filePath) });
	QDropEvent event(QPointF(5, 5), Qt::CopyAction, &mimeData, Qt::LeftButton, Qt::NoModifier);
	// Not through QApplication, which delivers a drop only to a widget that has accepted a drag
	static_cast<QObject&>(window()).event(&event);
	// The window opens a dropped list later, from the event loop
	QCoreApplication::processEvents();
}

QString AppFixture::currentImage() const
{
	const std::optional<ImageId> id = _changer->currentWallpaper();
	return id ? imageName(_changer->image(*id).imageFilePath()) : QString();
}

QStringList AppFixture::highlightedImages() const
{
	const auto* rows = _window->findChild<QTreeWidget*>("_imageList");
	REQUIRE(rows);

	QStringList names;
	for (int i = 0; i < rows->topLevelItemCount(); ++i)
		if (rows->topLevelItem(i)->data(0, CurrentWallpaperRole).toBool())
			names.push_back(imageName(rows->topLevelItem(i)->text(FileNameColumn)));
	return names;
}

QStringList AppFixture::switchToNext(int times)
{
	QStringList names;
	for (int i = 0; i < times; ++i)
	{
		changer().nextWallpaper();
		names.push_back(currentImage());
	}
	return names;
}

QStringList AppFixture::takeSetAttempts()
{
	return std::exchange(setAttempts, {});
}

WPOPTIONS AppFixture::lastDisplayMode() const
{
	return lastSetMode;
}

QAction* AppFixture::action(const char* name) const
{
	auto* found = _window->findChild<QAction*>(name);
	REQUIRE(found);
	return found;
}

bool AppFixture::titleShowsUnsavedMark() const
{
	return _window->windowTitle().startsWith("*");
}

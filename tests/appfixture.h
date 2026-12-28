#pragma once

#include "dialoganswers.h"
#include "mainwindow.h"
#include "wallpaperchanger.h"
#include "compiler/compiler_warnings_control.h"

DISABLE_COMPILER_WARNINGS
#include "3rdparty/catch2/catch.hpp"

#include <QAction>
#include <QImage>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QTemporaryDir>
RESTORE_COMPILER_WARNINGS

#include <functional>
#include <memory>
#include <string>

namespace Catch {
	template <> struct StringMaker<QString> {
		static std::string convert(const QString& s) { return '"' + s.toStdString() + '"'; }
	};
	template <> struct StringMaker<QSize> {
		static std::string convert(const QSize& size) { return std::to_string(size.width()) + 'x' + std::to_string(size.height()); }
	};
}

// Processes events until the condition holds. False if it still does not after 10 seconds.
[[nodiscard]] bool waitUntil(const std::function<bool()>& condition);

// An image of random pixels, in which any resampling shows
[[nodiscard]] QImage noise(QSize size, quint32 seed);

// The running app for one test, with an empty image list, its own folder and default settings, except that it switches in order and only on request.
// The desktop wallpaper is never set. Images are referred to by their file names without the extension;
// setting a wallpaper fails if its name starts with "unsettable".
class AppFixture
{
protected:
	AppFixture();
	~AppFixture();

	[[nodiscard]] WallpaperChanger& changer() { return *_changer; }
	[[nodiscard]] MainWindow& window() { return *_window; }

	// Ends the app without asking to save the list, and starts it again. Only the files and the settings stay.
	void restartApp();

	// The path of a file in the test's folder
	[[nodiscard]] QString path(const QString& fileName) const;
	[[nodiscard]] QString imagePath(const QString& name) const;

	// Creates the image files that do not exist yet
	void addImages(const QStringList& names, QSize size = QSize(8, 8));
	// Only from the list, the files stay
	void removeImages(const QStringList& names);
	[[nodiscard]] QStringList listedImages() const;
	// These require an image in the list. index: in the order for switching.
	[[nodiscard]] ImageId idOf(const QString& name) const;
	[[nodiscard]] ImageId idAt(size_t index) const;
	[[nodiscard]] const Image& imageAt(size_t index) const;

	// Saves the list to a file that the app opens at the next start
	void saveAsActiveList();
	// As if the file was dragged onto the main window and dropped there
	void dropOnWindow(const QString& filePath);

	// Empty if there is none
	[[nodiscard]] QString currentImage() const;
	// The images whose rows in the main window have the mark of the current wallpaper
	[[nodiscard]] QStringList markedImages() const;
	// The images that were current after each switch
	QStringList switchToNext(int times);
	// The images for which setting the wallpaper was attempted since the last call
	QStringList takeSetAttempts();
	// The mode with which the wallpaper was last set
	[[nodiscard]] WPOPTIONS lastDisplayMode() const;

	[[nodiscard]] QAction* action(const char* name) const;
	[[nodiscard]] bool titleShowsUnsavedMark() const;

protected:
	DialogAnswers dialogs;

private:
	const QTemporaryDir _directory;
	std::unique_ptr<WallpaperChanger> _changer;
	std::unique_ptr<MainWindow> _window;
};

#include "desktopwallpaper.h"
#include "filereadablebysystem.h"

DISABLE_COMPILER_WARNINGS
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QUrl>
RESTORE_COMPILER_WARNINGS

#import <AppKit/AppKit.h>

static NSDictionary<NSWorkspaceDesktopImageOptionKey, id>* wallpaperOptions(WPOPTIONS displayMode)
{
	NSImageScaling scaling = NSImageScaleProportionallyUpOrDown;
	switch (displayModeOnThisSystem(displayMode))
	{
	case CENTERED:
	case TILED: // Never the mode on macOS
		scaling = NSImageScaleNone;
		break;
	case STRETCHED:
		scaling = NSImageScaleAxesIndependently;
		break;
	case FILL: // Together with NSWorkspaceDesktopImageAllowClippingKey
	case FIT:
		break;
	}
	return @{
		NSWorkspaceDesktopImageScalingKey: @(scaling),
		NSWorkspaceDesktopImageAllowClippingKey: @(displayMode == FILL),
		NSWorkspaceDesktopImageFillColorKey: NSColor.blackColor
	};
}

static bool isWallpaperOfAnyScreen(const QString& filePath)
{
	for (NSScreen* screen in NSScreen.screens)
		if (NSURL* url = [NSWorkspace.sharedWorkspace desktopImageURLForScreen:screen])
			if (QFileInfo(QUrl::fromNSURL(url).toLocalFile()) == QFileInfo(filePath))
				return true;
	return false;
}

bool setDesktopWallpaper(const QString& imagePath, WPOPTIONS displayMode)
{
	@autoreleasepool
	{
		// macOS may ignore new contents or options for the path of the current wallpaper, or show the default wallpaper instead.
		// Every copy therefore has a new name.
		static const QString copyPrefix = "Wallpaper ";
		const QDir copyDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation));
		const QString copyPath = copyDir.filePath(copyPrefix + QString::number(QDateTime::currentMSecsSinceEpoch()));

		QString filePath = fileReadableBySystem(imagePath, copyPath + ".jpg", sizeCoveringEveryScreen(), displayMode);
		if (filePath.isEmpty())
			return false;

		if (filePath == imagePath && isWallpaperOfAnyScreen(imagePath))
		{
			filePath = copyPath + '.' + QFileInfo(imagePath).suffix();
			if (!copyDir.mkpath(".") || !QFile::copy(imagePath, filePath))
				return false;
		}

		NSURL* url = [NSURL fileURLWithPath:filePath.toNSString()];
		NSDictionary* options = wallpaperOptions(displayMode);
		bool success = NSScreen.screens.count > 0;
		for (NSScreen* screen in NSScreen.screens)
		{
			NSError* error = nil;
			if (![NSWorkspace.sharedWorkspace setDesktopImageURL:url forScreen:screen options:options error:&error])
			{
				qWarning() << "Failed to set the wallpaper of a screen:" << QString::fromNSString(error.localizedDescription);
				success = false;
			}
		}
		if (!success)
			return false;

		// The copies of earlier wallpapers
		const QString currentFileName = QFileInfo(filePath).fileName();
		for (const QString& fileName : copyDir.entryList({ copyPrefix + '*' }, QDir::Files))
			if (fileName != currentFileName)
				QFile::remove(copyDir.filePath(fileName));
		return true;
	}
}

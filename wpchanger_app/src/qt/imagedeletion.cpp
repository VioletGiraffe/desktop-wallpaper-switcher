#include "imagedeletion.h"
#include "wallpaperchanger.h"
#include "utils/scoped_cursor.h"

DISABLE_COMPILER_WARNINGS
#include <QDir>
#include <QMessageBox>
#include <QString>
#include <QStringList>
RESTORE_COMPILER_WARNINGS

static std::vector<qulonglong> deleteWithWaitCursor(const std::vector<qulonglong>& imageIds, DeletionMode mode)
{
	ScopedWaitCursor waitCursor;
	return WallpaperChanger::instance().deleteImagesFromDisk(imageIds, mode);
}

static QString pathListForMessage(const std::vector<qulonglong>& imageIds)
{
	static constexpr size_t MaxPaths = 10;

	const WallpaperChanger& wpChanger = WallpaperChanger::instance();
	QStringList lines;
	for (size_t i = 0; i < imageIds.size() && i < MaxPaths; ++i)
		lines.push_back(QDir::toNativeSeparators(wpChanger.image(wpChanger.indexByID(imageIds[i])).imageFilePath()));
	if (imageIds.size() > MaxPaths)
		lines.push_back(QString("... and %1 more").arg(imageIds.size() - MaxPaths));
	return lines.join('\n');
}

void moveImagesToTrashInteractive(const std::vector<qulonglong>& imageIds, QWidget* dialogParent)
{
	const WallpaperChanger& wpChanger = WallpaperChanger::instance();
	std::vector<qulonglong> existingIds, missingIds;
	for (const qulonglong id : imageIds)
	{
		// The list may have changed while the caller asked for confirmation
		if (wpChanger.containsImage(id))
			(wpChanger.imageExists(wpChanger.indexByID(id)) ? existingIds : missingIds).push_back(id);
	}

	if (!missingIds.empty())
		QMessageBox::warning(dialogParent, "Files not found", "The files of these images were not found. The images stay in the list:\n\n" + pathListForMessage(missingIds));

	const std::vector<qulonglong> notTrashedIds = deleteWithWaitCursor(existingIds, DeletionMode::Trash);
	if (notTrashedIds.empty())
		return;

	const QString question = "These images could not be moved to Trash:\n\n" + pathListForMessage(notTrashedIds) + "\n\nDelete them permanently?";
	if (QMessageBox::warning(dialogParent, "Could not move to Trash", question, QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
		return;

	const std::vector<qulonglong> notDeletedIds = deleteWithWaitCursor(notTrashedIds, DeletionMode::Permanent);
	if (!notDeletedIds.empty())
		QMessageBox::critical(dialogParent, "Could not delete", "These images could not be deleted:\n\n" + pathListForMessage(notDeletedIds));
}

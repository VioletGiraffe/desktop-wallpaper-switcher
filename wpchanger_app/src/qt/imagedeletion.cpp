#include "imagedeletion.h"
#include "wallpaperchanger.h"
#include "qtcore_helpers/displayformatting.hpp"
#include "utils/scoped_cursor.h"

DISABLE_COMPILER_WARNINGS
#include <QDir>
#include <QMessageBox>
#include <QString>
#include <QStringList>
RESTORE_COMPILER_WARNINGS

static std::vector<ImageId> deleteWithWaitCursor(WallpaperChanger& wpChanger, const std::vector<ImageId>& imageIds, DeletionMode mode)
{
	ScopedWaitCursor waitCursor;
	return wpChanger.deleteImagesFromDisk(imageIds, mode);
}

static QString pathListForMessage(const WallpaperChanger& wpChanger, const std::vector<ImageId>& imageIds)
{
	static constexpr size_t MaxPaths = 10;

	QStringList lines;
	for (size_t i = 0; i < imageIds.size() && i < MaxPaths; ++i)
		lines.push_back(QDir::toNativeSeparators(wpChanger.image(imageIds[i]).imageFilePath()));
	if (imageIds.size() > MaxPaths)
		lines.push_back(QString("... and %1 more").arg(imageIds.size() - MaxPaths));
	return lines.join('\n');
}

void moveImagesToTrashInteractive(WallpaperChanger& wpChanger, const std::vector<ImageId>& imageIds, QWidget* dialogParent)
{
	std::vector<ImageId> existingIds, missingIds;
	for (const ImageId id : imageIds)
	{
		// The list may have changed while the caller asked for confirmation
		if (wpChanger.containsImage(id))
			(wpChanger.imageExists(id) ? existingIds : missingIds).push_back(id);
	}

	if (!missingIds.empty())
		QMessageBox::warning(dialogParent, "Files not found", "The files of these images were not found. The images stay in the list:\n\n" + pathListForMessage(wpChanger, missingIds));

	const std::vector<ImageId> notTrashedIds = deleteWithWaitCursor(wpChanger, existingIds, DeletionMode::Trash);
	if (notTrashedIds.empty())
		return;

	const QString question = "These images could not be moved to the " + trashName() + ":\n\n" + pathListForMessage(wpChanger, notTrashedIds) + "\n\nDelete them permanently?";
	if (QMessageBox::warning(dialogParent, "Could not move to the " + trashName(), question, QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
		return;

	const std::vector<ImageId> notDeletedIds = deleteWithWaitCursor(wpChanger, notTrashedIds, DeletionMode::Permanent);
	if (!notDeletedIds.empty())
		QMessageBox::critical(dialogParent, "Could not delete", "These images could not be deleted:\n\n" + pathListForMessage(wpChanger, notDeletedIds));
}

#pragma once

#include "compiler/compiler_warnings_control.h"

DISABLE_COMPILER_WARNINGS
#include <QStyledItemDelegate>
RESTORE_COMPILER_WARNINGS

// Paints the rows of the image list: the selection, the row under the mouse, the current wallpaper and the images whose files are missing.
// For a QTreeView that selects whole rows.
class ImageListDelegate final : public QStyledItemDelegate
{
public:
	using QStyledItemDelegate::QStyledItemDelegate;

	QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override;
	void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override;

protected:
	void initStyleOption(QStyleOptionViewItem* option, const QModelIndex& index) const override;
};

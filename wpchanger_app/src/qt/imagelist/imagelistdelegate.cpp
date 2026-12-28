#include "imagelistdelegate.h"
#include "qtimagelistitem.h"

#include "theme/cbasepalette.h"
#include "theme/colorutils.h"

DISABLE_COMPILER_WARNINGS
#include <QColor>
#include <QPainter>
#include <QPainterStateGuard>
#include <QPalette>
#include <QStyle>
#include <QWidget>
RESTORE_COMPILER_WARNINGS

using ColorUtils::mix;

namespace {

struct RowColors
{
	QColor background; // Invalid: none
	QColor text;
};

} // namespace

static RowColors rowColors(const QStyleOptionViewItem& cell, const QModelIndex& index)
{
	const QColor base = cell.palette.color(QPalette::Base);
	const QColor text = cell.palette.color(QPalette::Text);
	const QColor highlight = cell.palette.color(QPalette::Highlight);
	const bool selected = cell.state & QStyle::State_Selected;
	const QModelIndex rowData = index.siblingAtColumn(0);

	if (rowData.data(FileMissingRole).toBool())
	{
		const QColor error = defaultErrorText(base, text);
		if (selected)
			return { mix(base, error, 0.45f), text };
		return { mix(base, error, 0.15f), mix(error, text, 0.25f) };
	}

	if (selected)
		return { highlight, cell.palette.color(QPalette::HighlightedText) };

	return {
		cell.state & QStyle::State_MouseOver ? mix(base, highlight, 0.35f) : QColor(),
		rowData.data(CurrentWallpaperRole).toBool() ? cell.palette.color(QPalette::Link) : text // Link: text in the accent color
	};
}

// The part of the row's rounded background that is in this cell
static void paintRowBackground(QPainter* painter, const QStyleOptionViewItem& cell, const QColor& color)
{
	static constexpr int Radius = 6;

	// Beyond the cell on the sides where the row continues, and clipped there
	QRect rowPart = cell.rect.adjusted(0, 1, 0, -1);
	if (cell.viewItemPosition == QStyleOptionViewItem::Middle || cell.viewItemPosition == QStyleOptionViewItem::End)
		rowPart.setLeft(rowPart.left() - 2 * Radius);
	if (cell.viewItemPosition == QStyleOptionViewItem::Beginning || cell.viewItemPosition == QStyleOptionViewItem::Middle)
		rowPart.setRight(rowPart.right() + 2 * Radius);

	const QPainterStateGuard painterStateGuard(painter);
	painter->setClipRect(cell.rect, Qt::IntersectClip);
	painter->setRenderHint(QPainter::Antialiasing);
	painter->setPen(Qt::NoPen);
	painter->setBrush(color);
	painter->drawRoundedRect(rowPart, Radius, Radius);
}

QSize ImageListDelegate::sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const
{
	return QStyledItemDelegate::sizeHint(option, index) + QSize(0, 6);
}

void ImageListDelegate::initStyleOption(QStyleOptionViewItem* option, const QModelIndex& index) const
{
	QStyledItemDelegate::initStyleOption(option, index);
	if (index.column() == FileNameColumn && index.siblingAtColumn(0).data(CurrentWallpaperRole).toBool())
		option->font.setBold(true);
}

void ImageListDelegate::paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const
{
	QStyleOptionViewItem cell = option;
	initStyleOption(&cell, index);

	const RowColors colors = rowColors(cell, index);
	if (colors.background.isValid())
		paintRowBackground(painter, cell, colors.background);

	// The style only adds the text
	cell.state &= ~(QStyle::State_Selected | QStyle::State_MouseOver);
	cell.palette.setColor(QPalette::Text, colors.text);
	cell.widget->style()->drawControl(QStyle::CE_ItemViewItem, &cell, painter, cell.widget);
}

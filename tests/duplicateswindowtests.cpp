#include "appfixture.h"
#include "duplicateswindow.h"

DISABLE_COMPILER_WARNINGS
#include <QAction>
#include <QApplication>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QRect>
#include <QStatusBar>
#include <QThread>
#include <QToolButton>
#include <QTreeWidget>
RESTORE_COMPILER_WARNINGS

#include <algorithm>
#include <memory>
#include <vector>

namespace {

class DuplicatesWindowFixture : public AppFixture
{
protected:
	// The names of one call get files with the same contents
	void addCopies(const QStringList& names, int size)
	{
		REQUIRE(QDir().mkpath(path("sorted/deep")));
		addImages(names, QSize(size, size));
		// Images of a single color can have the same file size with different dimensions
		for (const QString& name : names)
			REQUIRE(QFile::resize(imagePath(name), 10'000 - size));
	}

	void findDuplicates()
	{
		action("actionFind_duplicate_files_on_disk")->trigger();
		REQUIRE(waitUntil([this] { return !statusText().startsWith("Searching"); }));
	}

	QString statusText() { return window().findChild<QStatusBar*>()->findChild<QLabel*>()->text(); }

	DuplicatesWindow* duplicatesWindow()
	{
		for (QWidget* widget : QApplication::topLevelWidgets())
			if (auto* found = dynamic_cast<DuplicatesWindow*>(widget))
				return found;
		return nullptr;
	}

	template <class T>
	T* child(const char* name)
	{
		auto* found = duplicatesWindow()->findChild<T*>(name);
		REQUIRE(found);
		return found;
	}

	QTreeWidget* sets() { return child<QTreeWidget>("_setList"); }
	QTreeWidgetItem* set(int index) { return sets()->topLevelItem(index); }
	void click(const char* buttonName) { child<QPushButton>(buttonName)->click(); }

	void chooseKeepRule(const QString& text)
	{
		const QList<QAction*> rules = child<QPushButton>("_keepRuleButton")->menu()->actions();
		const auto rule = std::ranges::find(rules, text, &QAction::text);
		REQUIRE(rule != rules.end());
		(*rule)->trigger();
	}

	// The file names of the set, the files to keep marked with a star
	QStringList files(int setIndex)
	{
		QStringList names;
		for (int i = 0; i < set(setIndex)->childCount(); ++i)
		{
			const QTreeWidgetItem* file = set(setIndex)->child(i);
			names.push_back(QFileInfo(file->text(0)).completeBaseName() + (file->checkState(0) == Qt::Checked ? "*" : ""));
		}
		return names;
	}
};

} // namespace

TEST_CASE_METHOD(DuplicatesWindowFixture, "The duplicates window shows the sets with their first files kept and the largest files first", "[duplicateswindow]")
{
	addCopies({ "a1", "a2", "a3" }, 20);
	addCopies({ "single" }, 30);
	addCopies({ "b1", "b2" }, 10);
	const auto* rows = window().findChild<QTreeWidget*>("_imageList");
	const auto selectedBefore = rows->selectedItems();

	findDuplicates();
	REQUIRE(duplicatesWindow()->isVisible());
	CHECK(action("actionFind_duplicate_list_entries")->isEnabled());
	REQUIRE(sets()->topLevelItemCount() == 2);
	CHECK(files(0) == QStringList{ "b1*", "b2" });
	CHECK(files(1) == QStringList{ "a1*", "a2", "a3" });
	CHECK(set(0)->text(0).startsWith("10x10"));
	CHECK(set(1)->text(0).endsWith("3 files"));
	CHECK(rows->selectedItems() == selectedBefore);
	CHECK(statusText().isEmpty());
	CHECK(window().findChild<QProgressBar*>()->isHidden());

	duplicatesWindow()->close();
	CHECK_FALSE(duplicatesWindow()->isVisible());
	CHECK(sets()->topLevelItemCount() == 0);
	CHECK(listedImages().size() == 6);
}

TEST_CASE_METHOD(DuplicatesWindowFixture, "Without duplicates the status bar says so and no window opens", "[duplicateswindow]")
{
	addCopies({ "a" }, 10);
	addCopies({ "b" }, 20);
	findDuplicates();
	CHECK(statusText() == "No duplicate images found");
	CHECK_FALSE(duplicatesWindow()->isVisible());
}

TEST_CASE_METHOD(DuplicatesWindowFixture, "The button in the status bar cancels a search for duplicates", "[duplicateswindow]")
{
	addCopies({ "a1", "a2" }, 10);
	auto* cancelButton = window().findChild<QToolButton*>("cancelSearchButton");
	REQUIRE(cancelButton);
	CHECK(cancelButton->isHidden());

	action("actionFind_duplicate_files_on_disk")->trigger();
	CHECK_FALSE(cancelButton->isHidden());
	// Until the results are on their way: they must not open the window any more
	QThread::msleep(50);
	cancelButton->click();
	CHECK(cancelButton->isHidden());
	CHECK(statusText() == "Search cancelled");
	CHECK(action("actionFind_duplicate_list_entries")->isEnabled());
	QCoreApplication::processEvents();
	CHECK_FALSE(duplicatesWindow()->isVisible());

	findDuplicates();
	CHECK(duplicatesWindow()->isVisible());
	CHECK(cancelButton->isHidden());
}

TEST_CASE_METHOD(DuplicatesWindowFixture, "Files that are in the list more than once are shown with the display modes of their entries", "[duplicateswindow]")
{
	addCopies({ "a", "copy of a" }, 10);
	action("actionFind_duplicate_list_entries")->trigger();
	CHECK_FALSE(duplicatesWindow()->isVisible());
	CHECK(statusText() == "No duplicate list entries found");

	addImages({ "b", "a", "b", "b" });
	const ImageId firstEntryOfB = idAt(2), secondEntryOfB = idAt(4);
	changer().setStretchMode(secondEntryOfB, STRETCHED);
	REQUIRE(QFile::remove(imagePath("a"))); // Also works for a missing file
	action("actionFind_duplicate_list_entries")->trigger();
	REQUIRE(duplicatesWindow()->isVisible());
	CHECK(statusText().isEmpty());
	REQUIRE(sets()->topLevelItemCount() == 2);
	CHECK(files(0) == QStringList{ "a*", "a" });
	CHECK(files(1) == QStringList{ "b*", "b", "b" });
	CHECK(set(1)->text(0).endsWith("3 entries"));
	CHECK(set(1)->child(0)->text(2) == "Fit");
	CHECK(set(1)->child(1)->text(2) == "Stretch");
	// Every entry has the same file, so none may be deleted
	CHECK_FALSE(child<QPushButton>("_moveToTrashButton")->isVisible());
	CHECK_FALSE(child<QPushButton>("_keepRuleButton")->isVisible());

	set(1)->child(1)->setCheckState(0, Qt::Checked);
	click("_removeFromListButton");
	CHECK_FALSE(duplicatesWindow()->isVisible());
	CHECK(listedImages() == QStringList{ "a", "copy of a", "b" });
	CHECK(changer().containsImage(secondEntryOfB));
	CHECK_FALSE(changer().containsImage(firstEntryOfB));

	// The window shows files again
	addCopies({ "c1", "c2" }, 20);
	findDuplicates();
	REQUIRE(duplicatesWindow()->isVisible());
	CHECK(child<QPushButton>("_moveToTrashButton")->isVisible());
	CHECK(child<QPushButton>("_keepRuleButton")->isVisible());
}

TEST_CASE_METHOD(DuplicatesWindowFixture, "A file that is in the list under different paths counts as a duplicate entry", "[duplicateswindow]")
{
	addCopies({ "a", "sorted/a" }, 10); // The same name in another folder is another file
	action("actionFind_duplicate_list_entries")->trigger();
	CHECK_FALSE(duplicatesWindow()->isVisible());

	REQUIRE(changer().addImage(path("sorted/../a.png")));
#ifdef Q_OS_WIN
	REQUIRE(changer().addImage(path("SORTED/A.PNG")));
	const int numSets = 2;
#else
	const int numSets = 1;
#endif
	action("actionFind_duplicate_list_entries")->trigger();
	REQUIRE(duplicatesWindow()->isVisible());
	REQUIRE(sets()->topLevelItemCount() == numSets);
	CHECK(files(0) == QStringList{ "a*", "a" });

	click("_removeFromListButton");
	CHECK(listedImages() == QStringList{ "a", "a" });
	CHECK(imageAt(0).imageFilePath() == imagePath("a"));
	CHECK(imageAt(1).imageFilePath() == imagePath("sorted/a"));
	CHECK(QFile::exists(imagePath("a")));
	CHECK(QFile::exists(imagePath("sorted/a")));
}

TEST_CASE_METHOD(DuplicatesWindowFixture, "Exactly one file of a set is kept whatever the user clicks", "[duplicateswindow]")
{
	addCopies({ "a1", "a2", "a3" }, 10);
	findDuplicates();
	set(0)->child(2)->setCheckState(0, Qt::Checked);
	CHECK(files(0) == QStringList{ "a1", "a2", "a3*" });
	set(0)->child(2)->setCheckState(0, Qt::Unchecked);
	CHECK(files(0) == QStringList{ "a1", "a2", "a3*" });
}

TEST_CASE_METHOD(DuplicatesWindowFixture, "Remove from List removes the extra copies of the ticked sets", "[duplicateswindow]")
{
	addCopies({ "a1", "a2", "a3", "a3" }, 10);
	addCopies({ "b1", "b2" }, 20);
	findDuplicates();
	set(0)->child(1)->setCheckState(0, Qt::Checked);
	set(1)->setCheckState(0, Qt::Unchecked);

	click("_removeFromListButton");
	CHECK(listedImages() == QStringList{ "a2", "b1", "b2" });
	REQUIRE(sets()->topLevelItemCount() == 1);
	CHECK(files(0) == QStringList{ "b1*", "b2" });
	CHECK_FALSE(child<QPushButton>("_removeFromListButton")->isEnabled());
	CHECK_FALSE(child<QPushButton>("_moveToTrashButton")->isEnabled());

	set(0)->setCheckState(0, Qt::Checked);
	click("_removeFromListButton");
	CHECK(listedImages() == QStringList{ "a2", "b1" });
	CHECK_FALSE(duplicatesWindow()->isVisible());
	for (const char* name : { "a1", "a2", "a3", "b1", "b2" })
		CHECK(QFile::exists(imagePath(name)));
}

TEST_CASE_METHOD(DuplicatesWindowFixture, "The oldest files can be kept in all sets except those the user has unticked", "[duplicateswindow]")
{
	addCopies({ "a1", "a2", "a3" }, 10);
	addCopies({ "b1", "b2" }, 20);
	const auto setAge = [this](const QString& name, int days) {
		QFile file(imagePath(name));
		REQUIRE(file.open(QIODevice::ReadWrite));
		REQUIRE(file.setFileTime(QDateTime::currentDateTime().addDays(-days), QFileDevice::FileModificationTime));
	};
	setAge("a2", 1);
	setAge("a3", 2);
	setAge("b1", 1);

	findDuplicates();
	set(1)->setCheckState(0, Qt::Unchecked);
	chooseKeepRule("Oldest");
	CHECK(files(0) == QStringList{ "a1", "a2", "a3*" });
	CHECK(set(0)->checkState(0) == Qt::Checked);
	CHECK(files(1) == QStringList{ "b1*", "b2" });
	CHECK(set(1)->checkState(0) == Qt::Unchecked);

	chooseKeepRule("First Added to the List");
	CHECK(files(0) == QStringList{ "a1*", "a2", "a3" });
	CHECK(set(1)->checkState(0) == Qt::Unchecked);
}

TEST_CASE_METHOD(DuplicatesWindowFixture, "The files in a folder can be kept and sets without one there are unticked", "[duplicateswindow]")
{
	REQUIRE(QDir().mkpath(path("sorted 2")));
	addCopies({ "a1", "sorted 2/a2", "sorted/deep/a3" }, 10);
	addCopies({ "b1", "b2" }, 20);
	findDuplicates();
	set(1)->child(1)->setCheckState(0, Qt::Checked);

	SECTION("A folder is chosen")
	{
		dialogs.chooseFile(path("sorted"));
		chooseKeepRule("In a Folder...");
		CHECK(files(0) == QStringList{ "a1", "a2", "a3*" });
		CHECK(set(0)->checkState(0) == Qt::Checked);
		CHECK(set(1)->checkState(0) == Qt::Unchecked);
		CHECK(files(1) == QStringList{ "b1", "b2*" });

		// The rule has unticked it, not the user
		chooseKeepRule("Oldest");
		CHECK(set(1)->checkState(0) == Qt::Checked);
	}
	SECTION("The user cancels")
	{
		chooseKeepRule("In a Folder...");
		CHECK(files(0) == QStringList{ "a1*", "a2", "a3" });
		CHECK(files(1) == QStringList{ "b1", "b2*" });
		CHECK(set(1)->checkState(0) == Qt::Checked);
	}
}

TEST_CASE_METHOD(DuplicatesWindowFixture, "Nothing is moved to Trash without a confirmation", "[duplicateswindow][deletion]")
{
	addCopies({ "a1", "a2" }, 10);
	findDuplicates();
	dialogs.answer({ QMessageBox::No });
	click("_moveToTrashButton");
	CHECK(dialogs.takeNumMessageBoxes() == 1);
	CHECK(listedImages() == QStringList{ "a1", "a2" });
	CHECK(QFile::exists(imagePath("a2")));
	CHECK(duplicatesWindow()->isVisible());
}

TEST_CASE_METHOD(DuplicatesWindowFixture, "Nothing is removed from a set with a file that has changed since the search", "[duplicateswindow][deletion]")
{
	addCopies({ "a1", "a2" }, 10);
	findDuplicates();

	SECTION("A file is edited")
	{
		const QString name = GENERATE(as<QString>{}, "a1", "a2");
		QFile file(imagePath(name));
		REQUIRE(file.open(QIODevice::ReadWrite));
		REQUIRE(file.write("x") == 1);
		REQUIRE(file.flush());
		REQUIRE(file.setFileTime(QDateTime::currentDateTime().addSecs(60), QFileDevice::FileModificationTime));
		file.close();
		dialogs.answer({ QMessageBox::Yes, QMessageBox::Ok });
		click("_moveToTrashButton");
		CHECK(dialogs.takeNumMessageBoxes() == 2);
		CHECK(QFile::exists(imagePath("a1")));
	}
	SECTION("The file to keep is deleted before the user removes the copies from the list")
	{
		REQUIRE(QFile::remove(imagePath("a1")));
		dialogs.answer({ QMessageBox::Ok });
		click("_removeFromListButton");
		CHECK(dialogs.takeNumMessageBoxes() == 1);
	}
	SECTION("The file to keep is deleted while the question about moving the copies to Trash is open")
	{
		dialogs.setCallbackDuringMessageBox([this] { CHECK(QFile::remove(imagePath("a1"))); });
		dialogs.answer({ QMessageBox::Yes, QMessageBox::Ok });
		click("_moveToTrashButton");
		CHECK(dialogs.takeNumMessageBoxes() == 2);
	}
	CHECK(listedImages() == QStringList{ "a1", "a2" });
	CHECK(QFile::exists(imagePath("a2")));
}

#ifdef Q_OS_WIN // Elsewhere an open file can be moved and deleted
TEST_CASE_METHOD(DuplicatesWindowFixture, "Only the extra copies of the ticked sets are moved to Trash", "[duplicateswindow][deletion]")
{
	addCopies({ "a1", "a2", "a3" }, 10);
	addCopies({ "b1", "b2" }, 20);
	findDuplicates();
	set(0)->child(1)->setCheckState(0, Qt::Checked);
	set(1)->setCheckState(0, Qt::Unchecked);

	// None of the files must get into the real Trash, also if the app picks a wrong one
	std::vector<std::unique_ptr<QFile>> openFiles;
	for (const char* name : { "a1", "a2", "a3", "b1", "b2" })
	{
		openFiles.push_back(std::make_unique<QFile>(imagePath(name)));
		REQUIRE(openFiles.back()->open(QIODevice::ReadOnly));
	}
	dialogs.answer({ QMessageBox::Yes, QMessageBox::No });
	click("_moveToTrashButton");
	CHECK(dialogs.takeNumMessageBoxes() == 2);
	// The question whether to delete the files that Trash did not take
	CHECK(dialogs.lastMessage().contains("a1.png"));
	CHECK(dialogs.lastMessage().contains("a3.png"));
	for (const char* keptFile : { "a2.png", "b1.png", "b2.png" })
		CHECK_FALSE(dialogs.lastMessage().contains(keptFile));
	CHECK(files(0) == QStringList{ "a1", "a2*", "a3" });
	CHECK(listedImages().size() == 5);
}
#endif

TEST_CASE_METHOD(DuplicatesWindowFixture, "The duplicates window opens without delay for many sets", "[duplicateswindow]")
{
	std::vector<DuplicateSet> manySets;
	addCopies({ "a1", "a2" }, 10);
	for (int i = 0; i < 1000; ++i)
	{
		DuplicateSet files;
		for (const char* name : { "a1", "a2" })
			files.push_back({ .path = imagePath(name), .size = 1000, .modified = QDateTime::currentDateTime(), .imageIds = { idOf(name) } });
		manySets.push_back(files);
	}

	// Quadratic time would be a minute or so
	QElapsedTimer timer;
	timer.start();
	duplicatesWindow()->showDuplicateFiles(manySets);
	QCoreApplication::processEvents();
	CHECK(timer.elapsed() < 5000);
	CHECK(sets()->topLevelItemCount() == 1000);

	sets()->setCurrentItem(set(999));
	timer.start();
	removeImages({ "a1" });
	CHECK(timer.elapsed() < 5000);
	CHECK(waitUntil([this] { return !duplicatesWindow()->isVisible(); }));
}

TEST_CASE_METHOD(DuplicatesWindowFixture, "The duplicates window follows changes of the list", "[duplicateswindow]")
{
	addCopies({ "a1", "a2", "a3" }, 10);
	addCopies({ "b1", "b2" }, 20);
	findDuplicates();
	set(0)->child(1)->setCheckState(0, Qt::Checked);

	removeImages({ "a3" });
	CHECK(files(0) == QStringList{ "a1", "a2*" });
	CHECK(set(0)->text(0).endsWith("2 files"));
	removeImages({ "b1" });
	CHECK(sets()->topLevelItemCount() == 1);

	SECTION("The file to keep leaves the list")
	{
		addCopies({ "c1", "c2", "c3" }, 30);
		duplicatesWindow()->close();
		findDuplicates();
		set(1)->child(1)->setCheckState(0, Qt::Checked);
		removeImages({ "c2" });
		CHECK(files(1) == QStringList{ "c1*", "c3" });
	}
	SECTION("Another list is loaded")
	{
		REQUIRE(changer().saveList(path("list.wil")));
		REQUIRE(changer().loadList(path("list.wil")));
		CHECK(sets()->topLevelItemCount() == 0);
		CHECK(waitUntil([this] { return !duplicatesWindow()->isVisible(); }));
	}
	SECTION("The last set disappears")
	{
		removeImages({ "a1" });
		CHECK(waitUntil([this] { return !duplicatesWindow()->isVisible(); }));
	}
}

TEST_CASE_METHOD(DuplicatesWindowFixture, "The duplicates window shows a preview of each set", "[duplicateswindow]")
{
	addCopies({ "a1", "a2", "a3" }, 10);
	addCopies({ "b1", "b2" }, 20);
	findDuplicates();
	const auto showsPreview = [this](int setIndex) {
		const QImage row = sets()->viewport()->grab(sets()->visualItemRect(set(setIndex))).toImage();
		for (int x = 0; x < row.width(); ++x)
			if (row.pixelColor(x, row.height() / 2) == QColor(Qt::darkCyan)) // The color of the images that addImages() creates
				return true;
		return false;
	};
	CHECK(waitUntil([&] { return showsPreview(0) && showsPreview(1); }));

	// The preview comes from another file then
	removeImages({ "a1" });
	CHECK(waitUntil([&] { return showsPreview(0); }));
}

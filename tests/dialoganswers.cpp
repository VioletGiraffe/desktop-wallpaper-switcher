#include "dialoganswers.h"
#include "qtcore_helpers/catch_qt.hpp"

DISABLE_COMPILER_WARNINGS
#include <QAbstractButton>
#include <QApplication>
#include <QFileDialog>
RESTORE_COMPILER_WARNINGS

#include <utility>

DialogAnswers::DialogAnswers()
{
	_timer.setSingleShot(true);
	_timer.setInterval(10);
	QObject::connect(&_timer, &QTimer::timeout, &_timer, [this] { closeOpenDialog(); });
	_timer.start();
}

void DialogAnswers::answer(std::deque<QMessageBox::StandardButton> buttons)
{
	_answers = std::move(buttons);
}

void DialogAnswers::chooseFile(const QString& path)
{
	_fileToChoose = path;
}

void DialogAnswers::setCallbackDuringMessageBox(std::function<void()> callback)
{
	_callbackDuringMessageBox = std::move(callback);
}

int DialogAnswers::takeNumMessageBoxes()
{
	return std::exchange(_numMessageBoxes, 0);
}

void DialogAnswers::closeOpenDialog()
{
	// First, because the code below can open another dialog, which then has to be closed before this function returns
	_timer.start();

	QWidget* dialog = QApplication::activeModalWidget();
	if (auto* messageBox = qobject_cast<QMessageBox*>(dialog))
	{
		if (_callbackDuringMessageBox)
		{
			std::exchange(_callbackDuringMessageBox, nullptr)();
			return;
		}

		++_numMessageBoxes;
		_lastMessage = messageBox->text();
		QAbstractButton* button = nullptr;
		if (!_answers.empty())
		{
			INFO("Message box: " << messageBox->text());
			button = messageBox->button(_answers.front());
			CHECK(button);
			_answers.pop_front();
		}

		if (button)
			button->click();
		else
			messageBox->close();
	}
	else if (auto* fileDialog = qobject_cast<QFileDialog*>(dialog))
	{
		if (_fileToChoose.isEmpty())
			fileDialog->reject();
		else
		{
			// selectFile() keeps the entered name while its input field has the focus
			fileDialog->setFocus();
			fileDialog->selectFile(std::exchange(_fileToChoose, {}));
			QMetaObject::invokeMethod(fileDialog, "accept"); // Not public in QFileDialog
		}
	}
}

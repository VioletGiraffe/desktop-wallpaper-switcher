#pragma once

#include "compiler/compiler_warnings_control.h"

DISABLE_COMPILER_WARNINGS
#include <QMessageBox>
#include <QString>
#include <QTimer>
RESTORE_COMPILER_WARNINGS

#include <deque>
#include <functional>

// Closes every message box and file dialog that opens while this object exists, so that none blocks a test
class DialogAnswers
{
public:
	DialogAnswers();

	// The buttons to press in the next message boxes, in this order. A message box without an answer is closed by its window's Close button.
	void answer(std::deque<QMessageBox::StandardButton> buttons);
	// The file to choose in the next file dialog. A file dialog without a file is cancelled.
	void chooseFile(const QString& path);
	// Called once, while the next message box is open
	void setCallbackDuringMessageBox(std::function<void()> callback);

	// The number of message boxes closed since the last call
	[[nodiscard]] int takeNumMessageBoxes();
	// The text of the message box that was closed last
	[[nodiscard]] QString lastMessage() const { return _lastMessage; }

private:
	void closeOpenDialog();

private:
	QTimer _timer;
	std::deque<QMessageBox::StandardButton> _answers;
	QString _fileToChoose;
	std::function<void()> _callbackDuringMessageBox;
	int _numMessageBoxes = 0;
	QString _lastMessage;
};

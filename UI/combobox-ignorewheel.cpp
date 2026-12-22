#include "combobox-ignorewheel.hpp"

#include <QAbstractItemView>

ComboBoxIgnoreScroll::ComboBoxIgnoreScroll(QWidget *parent) : QComboBox(parent)
{
	setFocusPolicy(Qt::StrongFocus);
}

void ComboBoxIgnoreScroll::wheelEvent(QWheelEvent *event)
{
	if (!hasFocus())
		event->ignore();
	else
		QComboBox::wheelEvent(event);
}

SettingsComboBox::SettingsComboBox(QWidget *parent) : QComboBox(parent)
{
	setFocusPolicy(Qt::StrongFocus);
	view()->installEventFilter(this);
	view()->viewport()->installEventFilter(this);
}

void SettingsComboBox::wheelEvent(QWheelEvent *event)
{
	event->ignore();
}

bool SettingsComboBox::eventFilter(QObject *watched, QEvent *event)
{
	if ((watched == view() || watched == view()->viewport()) &&
	    event->type() == QEvent::Wheel) {
		event->ignore();
		return true;
	}

	return QComboBox::eventFilter(watched, event);
}

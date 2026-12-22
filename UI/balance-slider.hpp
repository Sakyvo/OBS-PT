#pragma once

#include <QMouseEvent>
#include "slider-ignorewheel.hpp"

class BalanceSlider : public SliderIgnoreScroll {
	Q_OBJECT

public:
	inline BalanceSlider(QWidget *parent = 0) : SliderIgnoreScroll(parent) {}

signals:
	void doubleClicked();

protected:
	void mouseDoubleClickEvent(QMouseEvent *event)
	{
		emit doubleClicked();
		event->accept();
	}
};

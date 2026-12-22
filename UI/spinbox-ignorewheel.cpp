#include "spinbox-ignorewheel.hpp"

SpinBoxIgnoreScroll::SpinBoxIgnoreScroll(QWidget *parent) : QSpinBox(parent)
{
	setFocusPolicy(Qt::StrongFocus);
}

void SpinBoxIgnoreScroll::wheelEvent(QWheelEvent *event)
{
	event->ignore();
}

DoubleSpinBoxIgnoreScroll::DoubleSpinBoxIgnoreScroll(QWidget *parent)
	: QDoubleSpinBox(parent)
{
	setFocusPolicy(Qt::StrongFocus);
}

void DoubleSpinBoxIgnoreScroll::wheelEvent(QWheelEvent *event)
{
	event->ignore();
}

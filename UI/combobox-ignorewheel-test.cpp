#include "combobox-ignorewheel.hpp"
#include "spinbox-ignorewheel.hpp"
#include "slider-ignorewheel.hpp"

#include <QApplication>
#include <QKeyEvent>
#include <QListView>
#include <QScrollBar>
#include <QSlider>
#include <QSpinBox>
#include <QDoubleSpinBox>
#include <QWheelEvent>
#include <QtTest/QTest>
#include <iostream>

namespace {

bool SendWheel(QWidget *widget)
{
	QWheelEvent event(QPointF(2, 2), QPointF(widget->mapToGlobal(QPoint(2, 2))),
			  QPoint(), QPoint(0, -120), Qt::NoButton,
			  Qt::NoModifier, Qt::NoScrollPhase, false);
	return QApplication::sendEvent(widget, &event);
}

}

int main(int argc, char **argv)
{
	QApplication app(argc, argv);
	SettingsComboBox combo;
	combo.addItems({QStringLiteral("one"), QStringLiteral("two"),
			QStringLiteral("three")});
	combo.setCurrentIndex(1);
	combo.show();
	combo.setFocus();
	QApplication::processEvents();
	const bool focused = combo.hasFocus();
	QComboBox baselineCombo;
	const bool usesDefaultView =
		QString::fromLatin1(combo.view()->metaObject()->className()) ==
		QString::fromLatin1(
			baselineCombo.view()->metaObject()->className());

	SendWheel(&combo);
	const bool closedStable = focused && combo.currentIndex() == 1;

	combo.showPopup();
	QApplication::processEvents();
	QWidget *popupViewport = combo.view()->viewport();
	combo.view()->setCurrentIndex(combo.model()->index(1, 0));
	const int initialScroll = combo.view()->verticalScrollBar()->value();
	SendWheel(combo.view());
	SendWheel(popupViewport);
	const bool popupStable = combo.currentIndex() == 1 &&
				 combo.view()->currentIndex().row() == 1 &&
				 combo.view()->verticalScrollBar()->value() == initialScroll;
	QKeyEvent down(QEvent::KeyPress, Qt::Key_Down, Qt::NoModifier);
	QApplication::sendEvent(combo.view(), &down);
	const bool keyboardSelectionWorks =
		combo.view()->currentIndex().row() == 2;
	const QPoint clickPosition(
			10,
			combo.view()->visualRect(combo.model()->index(2, 0)).center().y());
	QTest::mouseClick(combo.view()->viewport(), Qt::LeftButton,
			  Qt::NoModifier, clickPosition);
	const bool clickSelectionWorks = combo.currentIndex() == 2;
	combo.hidePopup();

	ComboBoxIgnoreScroll propertyCombo;
	propertyCombo.addItems({QStringLiteral("one"), QStringLiteral("two"),
				QStringLiteral("three")});
	propertyCombo.setCurrentIndex(1);
	propertyCombo.show();
	propertyCombo.clearFocus();
	SendWheel(&propertyCombo);
	const bool propertyComboIgnoresUnfocusedWheel =
		propertyCombo.currentIndex() == 1;
	propertyCombo.setFocus();
	QApplication::processEvents();
	SendWheel(&propertyCombo);
	const bool propertyComboAllowsFocusedWheel =
		propertyCombo.currentIndex() == 2;

	SpinBoxIgnoreScroll spinBox;
	spinBox.setRange(0, 10);
	spinBox.setValue(5);
	spinBox.show();
	spinBox.setFocus();
	QApplication::processEvents();
	SendWheel(&spinBox);
	const bool spinBoxStable = spinBox.value() == 5;

	DoubleSpinBoxIgnoreScroll doubleSpinBox;
	doubleSpinBox.setRange(0.0, 10.0);
	doubleSpinBox.setSingleStep(0.1);
	doubleSpinBox.setValue(5.0);
	doubleSpinBox.show();
	doubleSpinBox.setFocus();
	QApplication::processEvents();
	SendWheel(&doubleSpinBox);
	const bool doubleSpinBoxStable = doubleSpinBox.value() == 5.0;

	SliderIgnoreScroll slider(Qt::Horizontal);
	slider.setRange(0, 10);
	slider.setValue(5);
	slider.show();
	slider.setFocus();
	QApplication::processEvents();
	SendWheel(&slider);
	const bool sliderStable = slider.value() == 5;

	SpinBoxIgnoreScroll unfocusedSpinBox;
	unfocusedSpinBox.setRange(0, 10);
	unfocusedSpinBox.setValue(5);
	unfocusedSpinBox.show();
	unfocusedSpinBox.clearFocus();
	SendWheel(&unfocusedSpinBox);
	const bool unfocusedSpinBoxStable = unfocusedSpinBox.value() == 5;

	SliderIgnoreScroll unfocusedSlider(Qt::Horizontal);
	unfocusedSlider.setRange(0, 10);
	unfocusedSlider.setValue(5);
	unfocusedSlider.show();
	unfocusedSlider.clearFocus();
	SendWheel(&unfocusedSlider);
	const bool unfocusedSliderStable = unfocusedSlider.value() == 5;

	if (!usesDefaultView)
		std::cerr << "FAIL: settings dropdown replaced the default view\n";
	if (!closedStable)
		std::cerr << "FAIL: wheel changed a focused closed dropdown\n";
	if (!popupStable)
		std::cerr << "FAIL: wheel changed an open dropdown\n";
	if (!keyboardSelectionWorks)
		std::cerr << "FAIL: keyboard navigation stopped working\n";
	if (!clickSelectionWorks)
		std::cerr << "FAIL: clicking a dropdown option stopped working\n";
	if (!propertyComboIgnoresUnfocusedWheel ||
	    !propertyComboAllowsFocusedWheel)
		std::cerr << "FAIL: source-properties combo behavior changed\n";
	if (!spinBoxStable || !doubleSpinBoxStable || !sliderStable ||
	    !unfocusedSpinBoxStable || !unfocusedSliderStable)
		std::cerr << "FAIL: numeric control wheel isolation contract changed\n";
	return usesDefaultView && closedStable && popupStable && keyboardSelectionWorks &&
		       clickSelectionWorks && propertyComboIgnoresUnfocusedWheel &&
		       propertyComboAllowsFocusedWheel && spinBoxStable &&
		       doubleSpinBoxStable && sliderStable && unfocusedSpinBoxStable &&
		       unfocusedSliderStable
		       ? 0
		       : 1;
}

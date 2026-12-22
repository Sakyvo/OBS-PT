#pragma once

#include <QComboBox>
#include <QInputEvent>
#include <QtCore/QObject>

class ComboBoxIgnoreScroll : public QComboBox {
	Q_OBJECT

public:
	ComboBoxIgnoreScroll(QWidget *parent = nullptr);

protected:
	void wheelEvent(QWheelEvent *event) override;
};

class SettingsComboBox : public QComboBox {
	Q_OBJECT

public:
	SettingsComboBox(QWidget *parent = nullptr);

protected:
	void wheelEvent(QWheelEvent *event) override;
	bool eventFilter(QObject *watched, QEvent *event) override;
};

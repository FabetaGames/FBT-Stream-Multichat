#pragma once

#include "settings.hpp"

#include <QDialog>

class QCheckBox;
class QComboBox;
class QGroupBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QSpinBox;

namespace uc {

class SettingsDialog : public QDialog {
	Q_OBJECT

public:
	SettingsDialog(const PluginSettings &settings, QWidget *parent = nullptr);
	PluginSettings result() const { return settings_; }

private:
	void refreshList();
	void loadEditor();
	void storeEditor();
	void updateUrls();
	QString itemText(const SourceConfig &c) const;

	PluginSettings settings_;
	int current_ = -1;
	bool loading_ = false;

	QListWidget *list_;
	QWidget *editor_;
	QCheckBox *enabled_;
	QComboBox *platform_;
	QLineEdit *target_;
	QLineEdit *label_;
	QLabel *preview_;
	QGroupBox *custom_;
	QLineEdit *customRow_;
	QLineEdit *customName_;
	QLineEdit *customText_;
	QLineEdit *customAvatar_;
	QSpinBox *port_;
	QSpinBox *history_;
	QLineEdit *dockUrl_;
	QLineEdit *overlayUrl_;
	QLineEdit *overlayCleanUrl_;
};

} // namespace uc

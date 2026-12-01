#include "ui/settings-dialog.hpp"
#include "platforms.hpp"

#include <obs-module.h>

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

#include <algorithm>

namespace uc {

namespace {
QString T(const char *key)
{
	return QString::fromUtf8(obs_module_text(key));
}

QWidget *urlRow(QLineEdit *edit, QWidget *parent)
{
	auto *w = new QWidget(parent);
	auto *h = new QHBoxLayout(w);
	h->setContentsMargins(0, 0, 0, 0);
	edit->setReadOnly(true);
	h->addWidget(edit, 1);
	auto *copy = new QPushButton(T("Settings.Copy"), w);
	QObject::connect(copy, &QPushButton::clicked, w,
			 [edit]() { QApplication::clipboard()->setText(edit->text()); });
	h->addWidget(copy);
	return w;
}
} // namespace

SettingsDialog::SettingsDialog(const PluginSettings &settings, QWidget *parent) : QDialog(parent), settings_(settings)
{
	setWindowTitle(T("Settings.Title"));
	resize(760, 560);

	auto *root = new QVBoxLayout(this);

	/* --- Sources --- */
	auto *sourcesBox = new QGroupBox(T("Settings.Sources"), this);
	auto *sourcesLayout = new QHBoxLayout(sourcesBox);

	auto *left = new QVBoxLayout();
	list_ = new QListWidget(sourcesBox);
	list_->setMinimumWidth(240);
	left->addWidget(list_, 1);
	auto *buttons = new QHBoxLayout();
	auto *add = new QPushButton(T("Settings.Add"), sourcesBox);
	auto *remove = new QPushButton(T("Settings.Remove"), sourcesBox);
	buttons->addWidget(add);
	buttons->addWidget(remove);
	left->addLayout(buttons);
	sourcesLayout->addLayout(left);

	editor_ = new QWidget(sourcesBox);
	auto *form = new QFormLayout(editor_);
	enabled_ = new QCheckBox(T("Settings.Enabled"), editor_);
	platform_ = new QComboBox(editor_);
	for (const auto &p : platforms())
		platform_->addItem(QString::fromUtf8(p.name.c_str()), QString::fromStdString(p.id));
	target_ = new QLineEdit(editor_);
	label_ = new QLineEdit(editor_);
	label_->setPlaceholderText(T("Settings.LabelPlaceholder"));
	preview_ = new QLabel(editor_);
	preview_->setWordWrap(true);
	preview_->setTextInteractionFlags(Qt::TextSelectableByMouse);
	preview_->setStyleSheet("color: palette(mid); font-size: 11px;");

	form->addRow(enabled_);
	form->addRow(T("Settings.Platform"), platform_);
	form->addRow(T("Settings.Target"), target_);
	form->addRow(T("Settings.Label"), label_);
	form->addRow(preview_);

	custom_ = new QGroupBox(T("Settings.Custom"), editor_);
	auto *customForm = new QFormLayout(custom_);
	customRow_ = new QLineEdit(custom_);
	customName_ = new QLineEdit(custom_);
	customText_ = new QLineEdit(custom_);
	customAvatar_ = new QLineEdit(custom_);
	customRow_->setPlaceholderText(".chat-message");
	customName_->setPlaceholderText(".author");
	customText_->setPlaceholderText(".text");
	customAvatar_->setPlaceholderText("img.avatar");
	customForm->addRow(T("Settings.CustomRow"), customRow_);
	customForm->addRow(T("Settings.CustomName"), customName_);
	customForm->addRow(T("Settings.CustomText"), customText_);
	customForm->addRow(T("Settings.CustomAvatar"), customAvatar_);
	form->addRow(custom_);
	sourcesLayout->addWidget(editor_, 1);
	root->addWidget(sourcesBox, 1);

	/* --- Output --- */
	auto *outBox = new QGroupBox(T("Settings.Output"), this);
	auto *outForm = new QFormLayout(outBox);
	port_ = new QSpinBox(outBox);
	port_->setRange(1024, 65535);
	port_->setValue(settings_.port);
	history_ = new QSpinBox(outBox);
	history_->setRange(0, 1000);
	history_->setValue(settings_.history);
	dockUrl_ = new QLineEdit(outBox);
	overlayUrl_ = new QLineEdit(outBox);
	overlayCleanUrl_ = new QLineEdit(outBox);
	outForm->addRow(T("Settings.Port"), port_);
	outForm->addRow(T("Settings.History"), history_);
	outForm->addRow(T("Settings.OverlayUrl"), urlRow(overlayUrl_, outBox));
	outForm->addRow(T("Settings.OverlayCleanUrl"), urlRow(overlayCleanUrl_, outBox));
	outForm->addRow(T("Settings.DockUrl"), urlRow(dockUrl_, outBox));
	auto *tip = new QLabel(T("Settings.OverlayTip"), outBox);
	tip->setWordWrap(true);
	tip->setStyleSheet("color: palette(mid); font-size: 11px;");
	outForm->addRow(tip);
	root->addWidget(outBox);

	auto *box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
	root->addWidget(box);

	connect(box, &QDialogButtonBox::accepted, this, [this]() {
		storeEditor();
		settings_.port = port_->value();
		settings_.history = history_->value();
		accept();
	});
	connect(box, &QDialogButtonBox::rejected, this, &QDialog::reject);

	connect(add, &QPushButton::clicked, this, [this]() {
		storeEditor();
		SourceConfig c;
		c.id = new_source_id();
		c.platform = "youtube";
		settings_.sources.push_back(c);
		current_ = (int)settings_.sources.size() - 1;
		refreshList();
		target_->setFocus();
	});
	connect(remove, &QPushButton::clicked, this, [this]() {
		if (current_ < 0 || current_ >= (int)settings_.sources.size())
			return;
		settings_.sources.erase(settings_.sources.begin() + current_);
		current_ = std::min(current_, (int)settings_.sources.size() - 1);
		refreshList();
	});
	connect(list_, &QListWidget::currentRowChanged, this, [this](int row) {
		if (loading_)
			return;
		storeEditor();
		current_ = row;
		loadEditor();
	});

	auto onEdit = [this]() {
		if (loading_)
			return;
		storeEditor();
		if (current_ >= 0 && list_->item(current_))
			list_->item(current_)->setText(itemText(settings_.sources[(size_t)current_]));
		loadEditor();
	};
	connect(enabled_, &QCheckBox::toggled, this, onEdit);
	connect(platform_, &QComboBox::currentIndexChanged, this, onEdit);
	connect(target_, &QLineEdit::textEdited, this, onEdit);
	connect(label_, &QLineEdit::textEdited, this, onEdit);
	connect(port_, &QSpinBox::valueChanged, this, [this]() { updateUrls(); });

	current_ = settings_.sources.empty() ? -1 : 0;
	refreshList();
	updateUrls();
}

QString SettingsDialog::itemText(const SourceConfig &c) const
{
	const PlatformInfo *p = find_platform(c.platform);
	QString name = p ? QString::fromUtf8(p->name.c_str()) : QString::fromStdString(c.platform);
	QString what = QString::fromStdString(c.label.empty() ? c.target : c.label);
	return QString(c.enabled ? "✔ " : "✖ ") + name + (what.isEmpty() ? "" : "  —  " + what);
}

void SettingsDialog::refreshList()
{
	loading_ = true;
	list_->clear();
	for (const auto &c : settings_.sources)
		list_->addItem(itemText(c));
	if (current_ >= 0)
		list_->setCurrentRow(current_);
	loading_ = false;
	loadEditor();
}

void SettingsDialog::loadEditor()
{
	bool has = current_ >= 0 && current_ < (int)settings_.sources.size();
	editor_->setEnabled(has);
	if (!has) {
		custom_->hide();
		preview_->setText(T("Settings.NoSources"));
		return;
	}
	loading_ = true;
	const SourceConfig &c = settings_.sources[(size_t)current_];
	const PlatformInfo *p = find_platform(c.platform);

	enabled_->setChecked(c.enabled);
	int idx = platform_->findData(QString::fromStdString(c.platform));
	platform_->setCurrentIndex(idx < 0 ? 0 : idx);
	if (target_->text().toStdString() != c.target)
		target_->setText(QString::fromStdString(c.target));
	if (label_->text().toStdString() != c.label)
		label_->setText(QString::fromStdString(c.label));
	target_->setPlaceholderText(p ? QString::fromUtf8(p->hint.c_str()) : QString());
	customRow_->setText(QString::fromStdString(c.custom_row));
	customName_->setText(QString::fromStdString(c.custom_name));
	customText_->setText(QString::fromStdString(c.custom_text));
	customAvatar_->setText(QString::fromStdString(c.custom_avatar));
	custom_->setVisible(c.platform == "custom");

	QString info;
	if (p && p->native) {
		info = T("Settings.NativeInfo");
	} else {
		std::string url = collector_url(c.platform, c.target);
		info = url.empty() ? T("Settings.NeedInput")
				   : T("Settings.WillOpen") + " " + QString::fromStdString(url);
		if (p && p->needs_login)
			info += "\n" + T("Settings.LoginInfo");
	}
	preview_->setText(info);
	loading_ = false;
}

void SettingsDialog::storeEditor()
{
	if (current_ < 0 || current_ >= (int)settings_.sources.size())
		return;
	SourceConfig &c = settings_.sources[(size_t)current_];
	c.enabled = enabled_->isChecked();
	c.platform = platform_->currentData().toString().toStdString();
	c.target = target_->text().trimmed().toStdString();
	c.label = label_->text().trimmed().toStdString();
	c.custom_row = customRow_->text().trimmed().toStdString();
	c.custom_name = customName_->text().trimmed().toStdString();
	c.custom_text = customText_->text().trimmed().toStdString();
	c.custom_avatar = customAvatar_->text().trimmed().toStdString();
}

void SettingsDialog::updateUrls()
{
	QString base = QString("http://127.0.0.1:%1/").arg(port_->value());
	dockUrl_->setText(base + "dock.html");
	overlayUrl_->setText(base + "overlay.html?style=bubble");
	overlayCleanUrl_->setText(base + "overlay.html?style=clean");
}

} // namespace uc
